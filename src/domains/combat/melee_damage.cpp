#include "melee.h"

#include "combat_internal.h"

#include <mounted_charge.h>
#include <algorithm>
#include <array>
#include <climits>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <functional>
#include <initializer_list>
#include <limits>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <tuple>
#include <utility>
#include <vector>

#include "activity_actor_definitions.h"
#include "anatomy.h"
#include "avatar.h"
#include "bionics.h"
#include "body_part_set.h"
#include "bodypart.h"
#include "cached_options.h"
#include "calendar.h"
#include "cata_scope_helpers.h"
#include "cata_utility.h"
#include "character.h"
#include "character_action_guard.h"
#include "character_attire.h"
#include "character_id.h"
#include "character_martial_arts.h"
#include "color.h"
#include "coordinates.h"
#include "core/ui_prompt_hook.h"
#include "creature.h"
#include "creature_tracker.h"
#include "damage.h"
#include "debug.h"
#include "dialogue.h"
#include "effect.h"
#include "effect_on_condition.h"
#include "effect_source.h"
#include "enums.h"
#include "event.h"
#include "event_bus.h"
#include "field.h"
#include "field_type.h"
#include "flag.h"
#include "game.h"
#include "game_constants.h"
#include "game_inventory.h"
#include "item.h"
#include "item_components.h"
#include "item_contents.h"
#include "item_group.h"
#include "item_location.h"
#include "itype.h"
#include "line.h"
#include "lua_platform_hooks.h"
#include "lua_platform_runtime.h"
#include "magic.h"
#include "magic_enchantment.h"
#include "map.h"
#include "map_iterator.h"
#include "mapdata.h"
#include "martialarts.h"
#include "messages.h"
#include "monattack.h"
#include "monster.h"
#include "move_mode.h"
#include "mtype.h"
#include "mutation.h"
#include "npc.h"
#include "options.h"
#include "output.h"
#include "pimpl.h"
#include "player_activity.h"
#include "pocket_type.h"
#include "point.h"
#include "popup.h"
#include "proficiency.h"
#include "projectile.h"
#include "ret_val.h"
#include "riding_config.h"
#include "rng.h"
#include "sounds.h"
#include "string_formatter.h"
#include "subbodypart.h"
#include "translation.h"
#include "translations.h"
#include "type_id.h"
#include "units.h"
#include "value_ptr.h"
#include "vehicle.h"
#include "vpart_position.h"
#include "weakpoint.h"
#include "weighted_list.h"

static const anatomy_id anatomy_human_anatomy( "human_anatomy" );
static const bionic_id bio_cqb( "bio_cqb" );
static const character_modifier_id
character_modifier_limb_dodge_mod( "limb_dodge_mod" );
static const damage_type_id damage_bash( "bash" );
static const damage_type_id damage_cut( "cut" );
static const damage_type_id damage_stab( "stab" );
static const efftype_id effect_beartrap( "beartrap" );
static const efftype_id effect_heavysnare( "heavysnare" );
static const efftype_id effect_lightsnare( "lightsnare" );
static const json_character_flag json_flag_HARDTOHIT( "HARDTOHIT" );
static const limb_score_id limb_score_reaction( "reaction" );
static const skill_id skill_melee( "melee" );
static const skill_id skill_spellcraft( "spellcraft" );
static const skill_id skill_unarmed( "unarmed" );
static const trait_id trait_PROF_SKATER( "PROF_SKATER" );

using ccb::internal::combat_split::mounted_damage_proficiencies;

void Character::roll_all_damage( bool crit, damage_instance &di, bool average,
                                 const item &weap, const attack_vector_id &attack_vector, const sub_bodypart_str_id &contact,
                                 const Creature *target,
                                 const bodypart_id &bp ) const
{
    float crit_mod = 1.f;
    if( target != nullptr ) {
        crit_mod = target->get_crit_factor( bp );
    }
    const float target_cut_armor = target ?
                                   target->get_armor_type( damage_cut, bp ) : 0.0f;
    for( const damage_type &dt : damage_type::get_all() ) {
        roll_damage( dt.id, crit, di, average, weap, attack_vector, contact, crit_mod,
                     target_cut_armor );
    }
    if( is_mounted() && get_steed_type() == steed_type::ANIMAL ) {
        const riding_config &config = get_riding_config();
        const double equipment_multiplier = mounted_creature->pet_equipment_melee_damage_multiplier();
        for( damage_unit &unit : di.damage_units ) {
            double multiplier = equipment_multiplier;
            for( const auto &[damage_type, proficiency] : mounted_damage_proficiencies() ) {
                if( unit.type == damage_type && has_proficiency( proficiency ) ) {
                    multiplier *= 1.0 + config.mounted_melee_proficiency_damage_bonus;
                    break;
                }
            }
            unit.amount *= multiplier;
        }
    }
}

void Character::set_mounted_charge_damage_multiplier( const damage_type_id &damage_type,
        const float multiplier )
{
    mounted_charge_damage_type_ = damage_type;
    mounted_charge_stab_multiplier_ = std::clamp( multiplier, 1.0f, 2.0f );
}

void Character::set_mounted_charge_stab_multiplier( const float multiplier )
{
    set_mounted_charge_damage_multiplier( damage_stab, multiplier );
}

void Character::clear_mounted_charge_stab_multiplier()
{
    mounted_charge_stab_multiplier_ = 1.0f;
    mounted_charge_damage_type_ = damage_type_id::NULL_ID();
}


bool Character::scored_crit( float target_dodge, const item &weap ) const
{
    return rng_float( 0, 1.0 ) < crit_chance( hit_roll(), target_dodge, weap );
}

/**
 * Limits a probability to be between 0.0 and 1.0
 */
static double limit_probability( double unbounded_probability )
{
    return std::max( std::min( unbounded_probability, 1.0 ), 0.0 );
}

double Character::crit_chance( float roll_hit, float target_dodge, const item &weap ) const
{
    // Martial arts buff bonuses
    double ma_buff_crit_chance = mabuff_critical_hit_chance_bonus() / 100;

    // Weapon to-hit roll
    double weapon_crit_chance = 0.5;
    if( weap.is_null() ) {
        // Unarmed attack: 1/2 of unarmed skill is to-hit
        /** @EFFECT_UNARMED increases critical chance */
        weapon_crit_chance = 0.5 + 0.05 * get_skill_level( skill_unarmed );
    }
    if( weap.get_to_hit() > 0 ) {
        weapon_crit_chance = std::max( weapon_crit_chance, 0.5 + 0.1 * weap.get_to_hit() );
    } else if( weap.get_to_hit() < 0 ) {
        weapon_crit_chance += 0.1 * weap.get_to_hit();
    }
    weapon_crit_chance = limit_probability( weapon_crit_chance );

    // Dexterity and perception
    /** @EFFECT_DEX increases chance for critical hits */

    /** @EFFECT_PER increases chance for critical hits */
    const double stat_crit_chance = limit_probability( 0.25 + 0.01 * get_dex() + ( 0.02 * get_per() ) );

    /** @EFFECT_BASHING increases critical chance with bashing weapons */
    /** @EFFECT_CUTTING increases critical chance with cutting weapons */
    /** @EFFECT_STABBING increases critical chance with piercing weapons */
    /** @EFFECT_UNARMED increases critical chance with unarmed weapons */
    float sk = get_skill_level( weap.melee_skill() );
    if( has_active_bionic( bio_cqb ) ) {
        sk = std::max( sk, static_cast<float>( BIO_CQB_LEVEL ) );
    }

    /** @EFFECT_MELEE slightly increases critical chance with any item */
    sk += get_skill_level( skill_melee ) / 2.5;

    const double skill_crit_chance = limit_probability( 0.25 + sk * 0.025 );

    // Examples (survivor stats/chances of each critical):
    // Fresh (skill-less) 8/8/8/8, unarmed:
    //  50%, 49%, 25%; ~1/16 guaranteed critical + ~1/8 if roll>dodge*1.5
    // Expert (skills 10) 10/10/10/10, unarmed:
    //  100%, 55%, 60%; ~1/3 guaranteed critical + ~4/10 if roll>dodge*1.5
    // Godlike with combat CBM 20/20/20/20, pipe (+1 accuracy):
    //  60%, 100%, 42%; ~1/4 guaranteed critical + ~3/8 if roll>dodge*1.5

    // Note: the formulas below are only valid if none of the 3 critical chance values go above 1.0
    // It is therefore important to limit them to between 0.0 and 1.0

    // Chance to get all 3 criticals (a guaranteed critical regardless of hit/dodge)
    const double chance_triple = weapon_crit_chance * stat_crit_chance * skill_crit_chance;
    // Only check double critical (one that requires hit/dodge comparison) if we have good
    // hit vs dodge
    if( roll_hit > target_dodge * 3 / 2 ) {
        const double chance_double = 0.5 * (
                                         weapon_crit_chance * stat_crit_chance +
                                         stat_crit_chance * skill_crit_chance +
                                         weapon_crit_chance * skill_crit_chance -
                                         ( 3 * chance_triple ) );
        // Because chance_double already removed the triples with -( 3 * chance_triple ),
        // chance_triple and chance_double are mutually exclusive probabilities and can just
        // be added together.
        melee::melee_stats.double_crit_count += 1;
        melee::melee_stats.double_crit_chance += chance_double + chance_triple + ma_buff_crit_chance;
        return chance_triple + chance_double + ma_buff_crit_chance;
    }
    melee::melee_stats.crit_count += 1;
    melee::melee_stats.crit_chance += chance_triple + ma_buff_crit_chance;
    return chance_triple + ma_buff_crit_chance;
}

int Character::get_spell_resist() const
{
    return round( get_skill_level( skill_spellcraft ) );
}

float Character::get_dodge() const
{
    if( !can_try_dodge().success() ) {
        return 0.0f;
    }

    float ret = Creature::get_dodge();
    add_msg_debug( debugmode::DF_MELEE, "Base dodge %.1f", ret );

    // Chop in half if we are unable to move
    if( has_effect( effect_beartrap ) || has_effect( effect_lightsnare ) ||
        has_effect( effect_heavysnare ) ) {
        ret /= 2;
        add_msg_debug( debugmode::DF_MELEE, "Dodge after trapped penalty %.1f", ret );
    }

    if( worn_with_flag( flag_ROLLER_INLINE ) ||
        worn_with_flag( flag_ROLLER_QUAD ) ||
        worn_with_flag( flag_ROLLER_ONE ) ) {
        ret /= has_trait( trait_PROF_SKATER ) ? 2 : 5;
        add_msg_debug( debugmode::DF_MELEE, "Dodge after skate penalty %.1f", ret );
    }

    // Speed below 100 linearly decreases dodge effectiveness
    int speed_stat = get_speed();
    if( speed_stat < 100 ) {
        ret *= speed_stat / 100.0f;
        add_msg_debug( debugmode::DF_MELEE, "Dodge after speed penalty %.1f", ret );
    }

    //Dodge decreases logisticaly with stamina.
    const double stamina_logistic = get_stamina_dodge_modifier();
    ret *= stamina_logistic;

    add_msg_debug( debugmode::DF_MELEE, "Dodge after stamina penalty %.1f", ret );

    // Reaction score of limbs influences dodge chances
    ret *= get_limb_score( limb_score_reaction );
    add_msg_debug( debugmode::DF_MELEE, "Dodge after reaction score %.1f", ret );

    // Somatic limb dodge multiplier is applied after reaction score
    ret *= get_modifier( character_modifier_limb_dodge_mod );
    add_msg_debug( debugmode::DF_MELEE, "Dodge after limb score modifier %.1f", ret );

    // Modify by how much bigger/smaller we got from our limbs
    ret /= anatomy( get_all_body_parts() ).get_size_ratio( anatomy_human_anatomy );
    add_msg_debug( debugmode::DF_MELEE, "Dodge after bodysize modifier %.1f", ret );

    // Sensitivity weakly shifts dodging, ±5% across 0..250.
    ret *= clamp( 1.0 + 0.05 * std::log( std::clamp( get_sensitive(), 1, 250 ) / 100.0 ) /
                  std::log( 2.5 ), 0.95, 1.05 );

    return std::max( 0.0f, ret );
}

float Character::dodge_roll() const
{
    // if your character has evasion then try rolling that first
    double evasion = enchantment_cache->modify_value( enchant_vals::mod::EVASION, 0.0 );
    if( rng( 0, 99 ) < evasion * 100.0 ) {
        // arbitrarily high number without being max float
        return 999999.0f;
    }

    if( has_flag( json_flag_HARDTOHIT ) ) {
        // two chances at rng!
        return std::max( get_dodge(), get_dodge() ) * 5;
    }
    return get_dodge() * 5;
}

float Character::bonus_damage( bool random ) const
{
    /** @ARM_STR increases bashing damage */
    if( random ) {
        return rng_float( get_arm_str() / 2.0f, get_arm_str() );
    }

    return get_arm_str() * 0.75f;
}

static void roll_melee_damage_internal( const Character &u, const damage_type_id &dt, bool crit,
                                        damage_instance &di, bool average, const item &weap,
                                        const attack_vector_id &attack_vector, const sub_bodypart_str_id &contact, float crit_mod,
                                        float target_cut_armor, float weapon_damage_multiplier )
{
    float dmg = u.mabuff_damage_bonus( dt ) +
                weap.damage_melee( dt ) * weapon_damage_multiplier;
    float dmg_mul = 1.0f;
    bool unarmed = !attack_vector->weapon;
    int arpen = 0;

    float skill = u.get_skill_level( unarmed ? skill_unarmed : dt->skill );

    if( u.has_active_bionic( bio_cqb ) ) {
        skill = BIO_CQB_LEVEL;
    }

    // FIXME: Hardcoded damage type effects (bash)
    if( dt == damage_bash ) {
        /** @ARM_STR increases bashing damage */
        /** @EFFECT_STR increases bashing damage */
        dmg += u.bonus_damage( !average );
        /** @EFFECT_BASHING caps bash damage with bashing weapons */
        float bash_cap = 2 * u.get_arm_str() + 2 * skill;

        /** Martial arts can increase bash cap by melee skill. */
        if( u.is_melee_bash_damage_cap_bonus() ) {
            bash_cap += u.get_skill_level( skill_melee );
        }
        if( bash_cap < dmg && !weap.is_null() ) {
            // If damage goes over cap due to low stats/skills,
            // scale the post-armor damage down halfway between damage and cap
            dmg_mul *= ( 1.0f + ( bash_cap / dmg ) ) / 2.0f;
        }

        /** @ARM_STR boosts low cap on bashing damage */
        const float low_cap = std::min( 1.0f, u.get_arm_str() / 20.0f );
        const float bash_min = low_cap * dmg;
        dmg = average ? ( bash_min + dmg ) * 0.5f : rng_float( bash_min, dmg );
    }

    if( unarmed && !u.natural_attack_restricted_on( contact ) ) {
        // Add contact/parent damage bonuses to unarmed
        dmg += contact->unarmed_damage.type_damage( dt );
        arpen += contact->unarmed_damage.type_arpen( dt );
        if( !u.natural_attack_restricted_on( contact->parent ) ) {

            dmg += contact->parent->unarmed_damage( dt );
            arpen += contact->parent->unarmed_arpen( dt );
        }
    }

    if( dmg <= 0 ) {
        return; // No negative damage!
    }

    // FIXME: Hardcoded damage type effects (stab)
    if( !dt->skill.is_null() ) {
        if( dt == damage_stab ) {
            // 66%, 76%, 86%, 96%, 106%, 116%, 122%, 128%, 134%, 140%
            /** @EFFECT_STABBING increases stabbing damage multiplier */
            if( skill <= 5 ) {
                dmg_mul = 0.66 + 0.1 * skill;
            } else {
                dmg_mul = 0.86 + 0.06 * skill;
            }
        } else {
            // 80%, 88%, 96%, 104%, 112%, 116%, 120%, 124%, 128%, 132%
            if( skill < 5 ) {
                dmg_mul *= 0.8 + 0.08 * skill;
            } else {
                dmg_mul *= 0.96 + 0.04 * skill;
            }
        }
    }

    dmg_mul *= u.mabuff_damage_mult( dt );
    arpen += u.mabuff_arpen_bonus( dt );

    float armor_mult = 1.0f;
    if( crit ) {
        float crit_dmg = dt->melee_crit_dmg_mult;
        if( !dt->skill.is_null() ) {
            crit_dmg += dt->melee_crit_dmg_mult_per_skill * skill;
        }
        // Cut criticals against poorly-armored targets gain a stat-scaled bonus zone:
        // triggers when raw damage reaches 250% of the target's cut armor (0 armor
        // always qualifies); ramp is logistic from sum 16 to sum 56, capped at +50%.
        if( dt == damage_cut && dmg >= 2.5f * target_cut_armor &&
            u.get_str() > 8 && u.get_dex() > 8 ) {
            const int str_val = std::min( u.get_str(), 40 );
            const int dex_val = std::min( u.get_dex(), 40 );
            const float zone = 0.5f *
                               ( 1.0f - logarithmic_range( 16, 56, str_val + dex_val ) );
            dmg *= 1.0f + zone;
        }
        dmg_mul *= 1.0f + crit_dmg * crit_mod;
        armor_mult = 1.0f - ( 1.0f - dt->melee_crit_armor_mult ) * crit_mod;
        arpen += static_cast<int>( dt->melee_crit_armor_penetration * crit_mod );
    }

    di.add_damage( dt, dmg, arpen, armor_mult, dmg_mul );
}

void Character::roll_damage( const damage_type_id &dt, bool crit, damage_instance &di, bool average,
                             const item &weap, const attack_vector_id &attack_vector, const sub_bodypart_str_id &contact,
                             float crit_mod, float target_cut_armor ) const
{
    // For handling melee damage types, and physical damage types during melee attacks
    if( dt->melee_only || dt->physical ) {
        const float weapon_damage_multiplier = is_mounted() &&
                                               get_steed_type() == steed_type::ANIMAL &&
                                               dt == mounted_charge_damage_type_ ?
                                               mounted_charge_stab_multiplier_ : 1.0f;
        roll_melee_damage_internal( *this, dt, crit, di, average, weap, attack_vector, contact, crit_mod,
                                    target_cut_armor, weapon_damage_multiplier );
        return;
    }

    float other_dam = mabuff_damage_bonus( dt ) + weap.damage_melee( dt );
    float arpen = 0.0f;
    bool unarmed = !attack_vector->weapon;
    if( unarmed && !this->natural_attack_restricted_on( contact ) ) {
        // Add contact/parent damage bonuses to unarmed
        other_dam += contact->unarmed_damage.type_damage( dt );
        arpen += contact->unarmed_damage.type_arpen( dt );
        if( !this->natural_attack_restricted_on( contact->parent ) ) {
            other_dam += contact->parent->unarmed_damage( dt );
            arpen += contact->parent->unarmed_arpen( dt );
        }
    }

    // No negative damage!
    if( other_dam > 0 ) {
        float other_mul = 1.0f * mabuff_damage_mult( dt );
        float armor_mult = 1.0f;

        di.add_damage( dt, other_dam, arpen, armor_mult, other_mul );
    }
}
