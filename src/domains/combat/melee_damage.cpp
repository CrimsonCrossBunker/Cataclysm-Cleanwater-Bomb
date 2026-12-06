#include "domains/combat/melee.h"

#include "combat_internal.h"

#include "domains/creatures/mounted_charge.h"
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

#include "activities/activity_actor_definitions.h"
#include "domains/character/anatomy.h"
#include "domains/character/bionics.h"
#include "domains/character/body_part_set.h"
#include "domains/character/bodypart.h"
#include "domains/systems/cached_options.h"
#include "domains/systems/calendar.h"
#include "domains/systems/cata_scope_helpers.h"
#include "domains/systems/cata_utility.h"
#include "domains/character/character_action_guard.h"
#include "domains/character/character_attire.h"
#include "domains/character/character_id.h"
#include "domains/character/character_martial_arts.h"
#include "domains/systems/color.h"
#include "domains/systems/coordinates.h"
#include "domains/creatures/creature.h"
#include "domains/creatures/creature_tracker.h"
#include "domains/combat/damage.h"
#include "domains/systems/debug.h"
#include "domains/dialogue/dialogue.h"
#include "domains/character/effect.h"
#include "domains/character/effect_source.h"
#include "domains/systems/enums.h"
#include "domains/systems/event.h"
#include "domains/systems/event_bus.h"
#include "domains/map/field.h"
#include "domains/map/field_type.h"
#include "domains/items/flag.h"
#include "domains/systems/game_constants.h"
#include "domains/items/game_inventory.h"
#include "domains/items/item_components.h"
#include "domains/items/item_contents.h"
#include "domains/items/item_group.h"
#include "domains/items/item_location.h"
#include "domains/items/itype.h"
#include "domains/map/line.h"
#include "domains/systems/magic.h"
#include "domains/systems/magic_enchantment.h"
#include "domains/map/map_iterator.h"
#include "domains/map/mapdata.h"
#include "domains/character/martialarts.h"
#include "domains/systems/messages.h"
#include "domains/creatures/monattack.h"
#include "domains/creatures/monster.h"
#include "domains/movement/move_mode.h"
#include "domains/creatures/mtype.h"
#include "domains/character/mutation.h"
#include "domains/systems/options.h"
#include "domains/systems/output_text.h"
#include "domains/character/pimpl.h"
#include "activities/player_activity.h"
#include "domains/items/pocket_type.h"
#include "domains/map/point.h"
#include "sim/stats/modifier_stack.h"
#include "domains/character/proficiency.h"
#include "domains/combat/projectile.h"
#include "domains/systems/ret_val.h"
#include "domains/creatures/riding_config.h"
#include "domains/systems/rng.h"
#include "domains/systems/sounds.h"
#include "domains/systems/string_formatter.h"
#include "domains/character/subbodypart.h"
#include "domains/systems/translation.h"
#include "domains/systems/translations.h"
#include "domains/systems/type_id.h"
#include "domains/systems/units.h"
#include "domains/systems/value_ptr.h"
#include "domains/vehicles/vpart_position.h"
#include "domains/combat/weakpoint.h"
#include "domains/systems/weighted_list.h"
#include "domains/character/char_bionics_ops.h"
#include "domains/character/char_combat_ops.h"
#include "domains/character/char_health_ops.h"
#include "domains/character/char_inventory_ops.h"
#include "domains/character/char_progression_social_ops.h"
#include "domains/items/item_firearm_ops.h"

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

void ccb::domains::character::roll_all_damage( const Character &char_self,  bool crit, damage_instance &di, bool average,
                                 const item &weap, const attack_vector_id &attack_vector, const sub_bodypart_str_id &contact,
                                 const Creature *target,
                                 const bodypart_id &bp )
{
    float crit_mod = 1.f;
    if( target != nullptr ) {
        crit_mod = target->get_crit_factor( bp );
    }
    const float target_cut_armor = target ?
                                   target->get_armor_type( damage_cut, bp ) : 0.0f;
    for( const damage_type &dt : damage_type::get_all() ) {
        ccb::domains::character::roll_damage( char_self,  dt.id, crit, di, average, weap, attack_vector, contact, crit_mod,
                     target_cut_armor );
    }
    if( char_self.is_mounted() && char_self.get_steed_type() == steed_type::ANIMAL ) {
        const riding_config &config = get_riding_config();
        const double equipment_multiplier = char_self.body_state().mounted_creature->pet_equipment_melee_damage_multiplier();
        for( damage_unit &unit : di.damage_units ) {
            double multiplier = equipment_multiplier;
            for( const auto &[damage_type, proficiency] : mounted_damage_proficiencies() ) {
                if( unit.type == damage_type && char_self.has_proficiency( proficiency ) ) {
                    multiplier *= 1.0 + config.mounted_melee_proficiency_damage_bonus;
                    break;
                }
            }
            unit.amount *= multiplier;
        }
    }
}

void ccb::domains::character::set_mounted_charge_damage_multiplier( Character &char_self,  const damage_type_id &damage_type,
        const float multiplier )
{
    char_self.body_state().mounted_charge_damage_type_ = damage_type;
    char_self.body_state().mounted_charge_stab_multiplier_ = std::clamp( multiplier, 1.0f, 2.0f );
}

void ccb::domains::character::set_mounted_charge_stab_multiplier( Character &char_self,  const float multiplier )
{
    ccb::domains::character::set_mounted_charge_damage_multiplier( char_self,  damage_stab, multiplier );
}

void ccb::domains::character::clear_mounted_charge_stab_multiplier( Character &char_self )
{
    char_self.body_state().mounted_charge_stab_multiplier_ = 1.0f;
    char_self.body_state().mounted_charge_damage_type_ = damage_type_id::NULL_ID();
}


bool ccb::domains::character::scored_crit( const Character &char_self,  float target_dodge, const item &weap )
{
    return rng_float( char_self.world(),  0, 1.0 ) < ccb::domains::character::crit_chance( char_self,
            char_self.hit_roll(), target_dodge, weap );
}

/**
 * Limits a probability to be between 0.0 and 1.0
 */
static double limit_probability( double unbounded_probability )
{
    return std::max( std::min( unbounded_probability, 1.0 ), 0.0 );
}

double ccb::domains::character::crit_chance( const Character &char_self,  float roll_hit, float target_dodge, const item &weap )
{
    // Martial arts buff bonuses
    double ma_buff_crit_chance = char_self.mabuff_critical_hit_chance_bonus() / 100;

    // Weapon to-hit roll
    double weapon_crit_chance = 0.5;
    if( weap.is_null() ) {
        // Unarmed attack: 1/2 of unarmed skill is to-hit
        /** @EFFECT_UNARMED increases critical chance */
        weapon_crit_chance = 0.5 + 0.05 * char_self.get_skill_level( skill_unarmed );
    }
    if( ccb::domains::items::get_to_hit( weap ) > 0 ) {
        weapon_crit_chance = std::max( weapon_crit_chance, 0.5 + 0.1 * ccb::domains::items::get_to_hit( weap ) );
    } else if( ccb::domains::items::get_to_hit( weap ) < 0 ) {
        weapon_crit_chance += 0.1 * ccb::domains::items::get_to_hit( weap );
    }
    weapon_crit_chance = limit_probability( weapon_crit_chance );

    // Dexterity and perception
    /** @EFFECT_DEX increases chance for critical hits */

    /** @EFFECT_PER increases chance for critical hits */
    const double stat_crit_chance = limit_probability( 0.25 + 0.01 * char_self.get_dex() + ( 0.02 * char_self.get_per() ) );

    /** @EFFECT_BASHING increases critical chance with bashing weapons */
    /** @EFFECT_CUTTING increases critical chance with cutting weapons */
    /** @EFFECT_STABBING increases critical chance with piercing weapons */
    /** @EFFECT_UNARMED increases critical chance with unarmed weapons */
    float sk = char_self.get_skill_level( ccb::domains::items::melee_skill( weap ) );
    if( ccb::domains::character::has_active_bionic( char_self,  bio_cqb ) ) {
        sk = std::max( sk, static_cast<float>( BIO_CQB_LEVEL ) );
    }

    /** @EFFECT_MELEE slightly increases critical chance with any item */
    sk += char_self.get_skill_level( skill_melee ) / 2.5;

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
    if( !ccb::domains::character::can_try_dodge( *this ).success() ) {
        return 0.0f;
    }

    ccb::sim::ModifierStack stack;
    using Op = ccb::sim::ModifierOp;
    stack.set_base( ccb::sim::StatId::dodge, static_cast<double>( get_dodge_base() ) );
    stack.add_source( { "dodge_bonus", "Dodge Bonus", ccb::sim::StatId::dodge, Op::flat_add,
                        static_cast<double>( get_dodge_bonus() ), 0 } );

    if( has_effect( effect_beartrap ) || has_effect( effect_lightsnare ) ||
        has_effect( effect_heavysnare ) ) {
        stack.add_source( { "trapped", "Trapped", ccb::sim::StatId::dodge, Op::post_flat_divide, 2.0, 10 } );
    }
    if( worn_with_flag( flag_ROLLER_INLINE ) || worn_with_flag( flag_ROLLER_QUAD ) ||
        worn_with_flag( flag_ROLLER_ONE ) ) {
        const double denom = has_trait( trait_PROF_SKATER ) ? 2.0 : 5.0;
        stack.add_source( { "skates", "Skates", ccb::sim::StatId::dodge, Op::post_flat_divide, denom, 20 } );
    }
    const int speed_stat = get_speed();
    if( speed_stat < 100 ) {
        stack.add_source( { "speed", "Speed", ccb::sim::StatId::dodge, Op::post_flat_multiply,
                            speed_stat / 100.0, 30 } );
    }
    stack.add_source( { "stamina", "Stamina", ccb::sim::StatId::dodge, Op::post_flat_multiply,
                        static_cast<double>( ccb::domains::character::get_stamina_dodge_modifier( *this ) ), 40 } );
    stack.add_source( { "reaction", "Reaction", ccb::sim::StatId::dodge, Op::post_flat_multiply,
                        static_cast<double>( get_limb_score( limb_score_reaction ) ), 50 } );
    stack.add_source( { "limb_dodge", "Limb Mod", ccb::sim::StatId::dodge, Op::post_flat_multiply,
                        static_cast<double>( ccb::domains::character::get_modifier( *this,  character_modifier_limb_dodge_mod ) ), 60 } );
    stack.add_source( { "bodysize", "Body Size", ccb::sim::StatId::dodge, Op::post_flat_divide,
                        static_cast<double>( anatomy( get_all_body_parts() ).get_size_ratio( anatomy_human_anatomy ) ),
                        70 } );
    const double sens_mult = clamp(
                                 1.0 + 0.05 * std::log( std::clamp( ccb::domains::character::get_sensitive( *this ), 1, 250 ) / 100.0 ) / std::log( 2.5 ),
                                 0.95, 1.05 );
    stack.add_source( { "sensitivity", "Sensitivity", ccb::sim::StatId::dodge, Op::post_flat_multiply,
                        sens_mult, 80 } );
    stack.add_source( { "non_negative", "Floor", ccb::sim::StatId::dodge, Op::min_clamp, 0.0, 100 } );

    const float ret = static_cast<float>( stack.evaluate( ccb::sim::StatId::dodge ) );
    add_msg_debug( debugmode::DF_MELEE, "ModifierStack evaluated dodge %.1f", ret );
    return ret;
}

float Character::dodge_roll() const
{
    // if your character has evasion then try rolling that first
    double evasion = enchantment_cache->modify_value( enchant_vals::mod::EVASION, 0.0 );
    if( ccb::sim::random::range( world(),  0, 99 ) < evasion * 100.0 ) {
        // arbitrarily high number without being max float
        return 999999.0f;
    }

    if( has_flag( json_flag_HARDTOHIT ) ) {
        // two chances at rng!
        return std::max( get_dodge(), get_dodge() ) * 5;
    }
    return get_dodge() * 5;
}

float ccb::domains::character::bonus_damage( const Character &char_self,  bool random )
{
    /** @ARM_STR increases bashing damage */
    if( random ) {
        return rng_float( char_self.world(),  ccb::domains::character::get_arm_str( char_self ) / 2.0f,
                          ccb::domains::character::get_arm_str( char_self ) );
    }

    return ccb::domains::character::get_arm_str( char_self ) * 0.75f;
}

static void roll_melee_damage_internal( const Character &u, const damage_type_id &dt, bool crit,
                                        damage_instance &di, bool average, const item &weap,
                                        const attack_vector_id &attack_vector, const sub_bodypart_str_id &contact, float crit_mod,
                                        float target_cut_armor, float weapon_damage_multiplier )
{
    float dmg = u.mabuff_damage_bonus( dt ) +
                ccb::domains::items::damage_melee( weap,  dt ) * weapon_damage_multiplier;
    float dmg_mul = 1.0f;
    bool unarmed = !attack_vector->weapon;
    int arpen = 0;

    float skill = u.get_skill_level( unarmed ? skill_unarmed : dt->skill );

    if( ccb::domains::character::has_active_bionic( u,  bio_cqb ) ) {
        skill = BIO_CQB_LEVEL;
    }

    // FIXME: Hardcoded damage type effects (bash)
    if( dt == damage_bash ) {
        /** @ARM_STR increases bashing damage */
        /** @EFFECT_STR increases bashing damage */
        dmg += ccb::domains::character::bonus_damage( u,  !average );
        /** @EFFECT_BASHING caps bash damage with bashing weapons */
        float bash_cap = 2 * ccb::domains::character::get_arm_str( u ) + 2 * skill;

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
        const float low_cap = std::min( 1.0f, ccb::domains::character::get_arm_str( u ) / 20.0f );
        const float bash_min = low_cap * dmg;
        dmg = average ? ( bash_min + dmg ) * 0.5f : rng_float( u.world(),  bash_min, dmg );
    }

    if( unarmed && !ccb::domains::character::natural_attack_restricted_on( u,  contact ) ) {
        // Add contact/parent damage bonuses to unarmed
        dmg += contact->unarmed_damage.type_damage( dt );
        arpen += contact->unarmed_damage.type_arpen( dt );
        if( !ccb::domains::character::natural_attack_restricted_on( u,  contact->parent ) ) {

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

void ccb::domains::character::roll_damage( const Character &char_self,  const damage_type_id &dt, bool crit, damage_instance &di, bool average,
                             const item &weap, const attack_vector_id &attack_vector, const sub_bodypart_str_id &contact,
                             float crit_mod, float target_cut_armor )
{
    // For handling melee damage types, and physical damage types during melee attacks
    if( dt->melee_only || dt->physical ) {
        const float weapon_damage_multiplier = char_self.is_mounted() &&
                                               char_self.get_steed_type() == steed_type::ANIMAL &&
                                               dt == char_self.body_state().mounted_charge_damage_type_ ?
                                               char_self.body_state().mounted_charge_stab_multiplier_ : 1.0f;
        roll_melee_damage_internal( char_self, dt, crit, di, average, weap, attack_vector, contact, crit_mod,
                                    target_cut_armor, weapon_damage_multiplier );
        return;
    }

    float other_dam = char_self.mabuff_damage_bonus( dt ) + ccb::domains::items::damage_melee( weap,  dt );
    float arpen = 0.0f;
    bool unarmed = !attack_vector->weapon;
    if( unarmed && !ccb::domains::character::natural_attack_restricted_on( char_self,  contact ) ) {
        // Add contact/parent damage bonuses to unarmed
        other_dam += contact->unarmed_damage.type_damage( dt );
        arpen += contact->unarmed_damage.type_arpen( dt );
        if( !ccb::domains::character::natural_attack_restricted_on( char_self,  contact->parent ) ) {
            other_dam += contact->parent->unarmed_damage( dt );
            arpen += contact->parent->unarmed_arpen( dt );
        }
    }

    // No negative damage!
    if( other_dam > 0 ) {
        float other_mul = 1.0f * char_self.mabuff_damage_mult( dt );
        float armor_mult = 1.0f;

        di.add_damage( dt, other_dam, arpen, armor_mult, other_mul );
    }
}
