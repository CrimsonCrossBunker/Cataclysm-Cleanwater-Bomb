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
#include "sim/scripting/domain_script_port.h"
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
#include "domains/character/char_inventory_ops.h"
#include "domains/character/char_mutations_ops.h"
#include "domains/character/char_progression_social_ops.h"
#include "domains/items/item_armor_ops.h"
#include "domains/items/item_combat_ops.h"
#include "domains/items/item_firearm_ops.h"
#include "domains/items/item_pockets_ops.h"
#include "domains/character/player_control.h"
#include "sim/world/world_runtime.h"

static const bionic_id bio_cqb( "bio_cqb" );
static const bionic_id bio_heat_absorb( "bio_heat_absorb" );
static const bionic_id bio_shock( "bio_shock" );
static const damage_type_id damage_bash( "bash" );
static const damage_type_id damage_cold( "cold" );
static const damage_type_id damage_cut( "cut" );
static const damage_type_id damage_electric( "electric" );
static const damage_type_id damage_heat( "heat" );
static const efftype_id effect_fearparalyze( "fearparalyze" );
static const efftype_id effect_narcosis( "narcosis" );
static const efftype_id effect_winded( "winded" );
static const json_character_flag json_flag_BLOCK_HUGE_ATTACKS( "BLOCK_HUGE_ATTACKS" );
static const limb_score_id limb_score_block( "block" );
static const limb_score_id limb_score_reaction( "reaction" );
static const matec_id WBLOCK_1( "WBLOCK_1" );
static const matec_id WBLOCK_2( "WBLOCK_2" );
static const matec_id WBLOCK_3( "WBLOCK_3" );
static const material_id material_glass( "glass" );
static const skill_id skill_melee( "melee" );
static const skill_id skill_unarmed( "unarmed" );
static const trait_id trait_ARM_TENTACLES( "ARM_TENTACLES" );
static const trait_id trait_ARM_TENTACLES_4( "ARM_TENTACLES_4" );
static const trait_id trait_ARM_TENTACLES_8( "ARM_TENTACLES_8" );
static const trait_id trait_CLAWS_TENTACLE( "CLAWS_TENTACLE" );
static const std::string player_base_stamina_burn_rate( "PLAYER_BASE_STAMINA_BURN_RATE" );

using ccb::internal::combat_split::player_hit_message;

int melee::blocking_ability( const item &shield )
{
    int block_bonus = 0;
    if( ccb::domains::items::has_technique( shield,  WBLOCK_3 ) ) {
        block_bonus = 10;
    } else if( ccb::domains::items::has_technique( shield,  WBLOCK_2 ) ) {
        block_bonus = 6;
    } else if( ccb::domains::items::has_technique( shield,  WBLOCK_1 ) ) {
        block_bonus = 4;
    } else if( shield.has_flag( flag_BLOCK_WHILE_WORN ) ) {
        block_bonus = 2;
    }
    return block_bonus;
}

item_location ccb::domains::character::best_shield( Character &char_self )
{
    // Note: wielded weapon, not one used for attacks
    int best_value = melee::blocking_ability( char_self.inventory_state().weapon );
    // "BLOCK_WHILE_WORN" without a blocking tech need to be worn for the bonus
    best_value = best_value == 2 ? 0 : best_value;
    item_location best = best_value > 0 ? char_self.get_wielded_item() : item_location();
    item *best_worn = char_self.inventory_state().worn.best_shield();
    if( best_worn && melee::blocking_ability( *best_worn ) >= best_value ) {
        best = item_location( char_self, best_worn );
    }

    return best;
}

static std::string describe_blocked_damage_ratio( const float total_damage,
        const float damage_blocked )
{
    float blocked_ratio = 0.0f;
    if( total_damage > std::numeric_limits<float>::epsilon() ) {
        blocked_ratio = ( total_damage - damage_blocked ) / total_damage;
    }
    if( blocked_ratio < std::numeric_limits<float>::epsilon() ) {
        //~ Adjective in "You block <adjective> of the damage with your <weapon>.
        return _( "all" );
    } else if( blocked_ratio < 0.2 ) {
        return _( "nearly all" );
    } else if( blocked_ratio < 0.4 ) {
        return _( "most" );
    } else if( blocked_ratio < 0.6 ) {
        return _( "a lot" );
    } else if( blocked_ratio < 0.8 ) {
        return _( "some" );
    } else if( blocked_ratio > std::numeric_limits<float>::epsilon() ) {
        return _( "a little" );
    }
    return _( "none" );
}

static float apply_block_damage_mitigation( Character &defender, damage_instance &dam,
        const int block_score, float total_phys_block, const bool item_blocking,
        const bool conductive_shield, const std::string &thing_blocked_with )
{
    const float physical_block_multiplier = logarithmic_range( 0, 40, block_score );
    add_msg_debug( debugmode::DF_MELEE, "Physical block multiplier %.1f", physical_block_multiplier );
    float total_damage = 0.0f;
    float damage_blocked = 0.0f;

    for( damage_unit &elem : dam.damage_units ) {
        total_damage += elem.amount;

        // block physical damage "normally"
        if( elem.type->physical && elem.type->melee_only ) {
            float block_amount = std::min( total_phys_block, elem.amount );
            total_phys_block -= block_amount;
            elem.amount -= block_amount;
            damage_blocked += block_amount;

            if( elem.amount <= std::numeric_limits<float>::epsilon() ) {
                continue;
            }

            const float previous_amount = elem.amount;
            elem.amount *= physical_block_multiplier;
            damage_blocked += previous_amount - elem.amount;
        } else if( !elem.type->physical && !elem.type->no_resist ) {
            const bool can_block = elem.type == damage_electric ? !conductive_shield : true;
            if( item_blocking && can_block ) {
                const float previous_amount = elem.amount;
                elem.amount /= 5;
                damage_blocked += previous_amount - elem.amount;
            }
        }
    }

    const std::string damage_blocked_description =
        describe_blocked_damage_ratio( total_damage, damage_blocked );
    defender.add_msg_player_or_npc( _( "You block %1$s of the damage with your %2$s!" ),
                                    _( "<npcname> blocks %1$s of the damage with their %2$s!" ),
                                    damage_blocked_description, thing_blocked_with );
    add_msg_debug( debugmode::DF_MELEE, "Blocked damage %.1f / %.1f", total_damage, damage_blocked );
    return damage_blocked;
}

static void finalize_block_hit_effects( Character &defender, Creature *source,
                                        character_martial_arts &ma_data, const item &wielded_weapon,
                                        const item_location &shield, const float damage_blocked )
{
    const int base_burn_rate = options_manager::get_option<int>( ( defender.world() != nullptr ?
        defender.world()->options() : nullptr ),
        player_base_stamina_burn_rate );
    const float block_skill_modifier = ( 20.0f - defender.get_skill_level( skill_melee ) ) / 20.0f;
    const float block_stamina_cost = static_cast<float>( base_burn_rate ) * 6.0f *
                                     block_skill_modifier;
    ccb::domains::character::burn_energy_legs( defender, -block_stamina_cost );
    ccb::domains::character::set_activity_level( defender, EXTRA_EXERCISE );
    add_msg_debug( debugmode::DF_MELEE, "Blocking stamina cost %.1f", block_stamina_cost );

    ma_data.ma_onblock_effects( defender );
    ccb::sim::scripting::domain_script_port( defender.world() ).dispatch_native_hook(
    "on_creature_blocked", {
        { "creature", static_cast<const Character *>( &defender ) },
        { "source", static_cast<const Creature *>( source ) },
        { "damage_blocked", static_cast<double>( damage_blocked ) }
    } );

    const matec_id tec = std::get<0>( defender.pick_technique( *source, shield, false, false, true ) );
    if( tec != tec_none && !defender.is_dead_state() ) {
        const int twenty_percent = std::round( ( 20 * wielded_weapon.type->mat_portion_total ) / 100.0f );
        if( defender.get_stamina() < defender.get_stamina_max() / 3 ) {
            ccb::sim::messages::push( ( source != nullptr ? source->world() : nullptr ),  m_bad,
                                      _( "You try to counterattack, but you are too exhausted!" ) );
        } else if( wielded_weapon.made_of( material_glass ) > twenty_percent ) {
            ccb::sim::messages::push( ( source != nullptr ? source->world() : nullptr ),  m_bad,
                                      _( "The item you are wielding is too fragile to counterattack with!" ) );
        } else {
            defender.melee_attack( *source, false, tec );
        }
    }
}

bool Character::block_hit( Creature *source, bodypart_id &bp_hit, damage_instance &dam )
{
    // Shouldn't block if player is asleep or winded
    if( in_sleep_state() || has_effect( effect_narcosis ) ||
        has_effect( effect_winded ) || has_effect( effect_fearparalyze ) || is_driving() ) {
        return false;
    }

    // fire martial arts on-getting-hit-triggered effects even if blocked
    progression_.martial_arts_data->ma_ongethit_effects( *this );
    progression_.magic->break_channeling( *this );

    if( body_state_.blocks_left < 1 ) {
        return false;
    }
    if( get_stamina() < 2000 ) {
        add_msg_if_player( m_warning,
                           _( "You're close to exhaustion and cannot block effectively." ) );
        return false;
    }
    if( ( get_size() + 1 < source->get_size() ) && !has_flag( json_flag_BLOCK_HUGE_ATTACKS ) ) {
        return false;
    }

    const float melee_skill = ccb::domains::character::has_active_bionic( *this, bio_cqb ) ? 5 :
                              get_skill_level( skill_melee );
    if( !ccb::sim::random::ratio( ( source != nullptr ? source->world() : nullptr ),
                                  melee_skill * 20.0 * get_limb_score( limb_score_reaction ), 100 ) ) {
        add_msg_debug( debugmode::DF_MELEE, "Block roll failed" );
        return false;
    }

    body_state_.blocks_left--;
    const float total_phys_block = mabuff_block_bonus();
    item_location shield = ccb::domains::character::best_shield( *this );

    const bool has_shield = !!shield;
    const bool worn_shield = has_shield && shield->has_flag( flag_BLOCK_WHILE_WORN );
    bool conductive_shield = false;
    const bool unarmed = !is_armed();
    const bool force_unarmed = progression_.martial_arts_data->is_force_unarmed();
    const bool allow_weapon_blocking = progression_.martial_arts_data->can_weapon_block();
    const bool armed_body_block = inventory_.weapon.has_flag( flag_ALLOWS_BODY_BLOCK );
    const bool item_blocking = allow_weapon_blocking && has_shield && !unarmed && !armed_body_block;

    bool arm_block = false;
    bool leg_block = false;
    bool nonstandard_block = false;
    const int unarmed_skill = round( get_skill_level( skill_unarmed ) );
    int block_score = 1;

    if( has_shield ) {
        block_bonus = melee::blocking_ability( *shield );
        conductive_shield = ccb::domains::items::conductive( *shield );
    }

    if( unarmed || force_unarmed || worn_shield || armed_body_block || ( has_shield &&
            !allow_weapon_blocking ) ) {
        arm_block = progression_.martial_arts_data->can_arm_block( *this );
        leg_block = progression_.martial_arts_data->can_leg_block( *this );
        nonstandard_block = progression_.martial_arts_data->can_nonstandard_block( *this );
        if( arm_block || leg_block || nonstandard_block ) {
            block_score = ccb::domains::character::get_arm_str( *this ) + unarmed_skill;
        } else {
            return false;
        }
    } else if( has_shield ) {
        block_score = ccb::domains::character::get_arm_str( *this ) + block_bonus + melee_skill;
    } else {
        return false;
    }

    block_score += mabuff_block_effectiveness_bonus();

    std::string thing_blocked_with;
    if( !( unarmed || force_unarmed || worn_shield || armed_body_block ) && allow_weapon_blocking ) {
        thing_blocked_with = shield->tname();
        const float wear_modifier = ( source != nullptr && source->is_hallucination() ) ? 0.0f : 0.5f;
        ccb::domains::character::handle_melee_wear( *this, shield, wear_modifier );
    } else {
        bp_hit = select_blocking_part( arm_block, leg_block, nonstandard_block );
        block_score *= get_part( bp_hit )->get_limb_score( *this, limb_score_block );
        add_msg_debug( debugmode::DF_MELEE, "Block score after multiplier %d", block_score );
        if( worn_shield && ccb::domains::items::covers( *shield, bp_hit ) ) {
            thing_blocked_with = shield->tname();
            if( source != nullptr && !source->is_hallucination() ) {
                for( damage_unit &du : dam.damage_units ) {
                    ccb::domains::items::damage_armor_durability( *shield, du, du, bp_hit,
                            calculate_by_enchantment( 1, enchant_vals::mod::EQUIPMENT_DAMAGE_CHANCE ), this );
                }
            }
            block_score += block_bonus;
        } else {
            thing_blocked_with = body_part_name( bp_hit );
        }
    }

    const float damage_blocked = apply_block_damage_mitigation(
                                     *this, dam, block_score, total_phys_block, item_blocking,
                                     conductive_shield, thing_blocked_with );
    finalize_block_hit_effects( *this, source, *progression_.martial_arts_data, inventory_.weapon,
                                shield, damage_blocked );
    return true;
}

void ccb::domains::character::perform_special_attacks( Character &char_self,  Creature &t, dealt_damage_instance &dealt_dam )
{
    std::vector<special_attack> special_attacks = ccb::domains::character::mutation_attacks( char_self,  t );

    bool practiced = false;
    for( const special_attack &att : special_attacks ) {
        if( t.is_dead_state() ) {
            break;
        }
        //TODO: Add flags to distinct mutation attack that can be triggered by reach attack (or just use ranged_mutation to fire fake gun.)
        if( !char_self.is_adjacent( &t, true ) ) {
            break;
        }

        // TODO: Make this hit roll use unarmed skill, not weapon skill + weapon to_hit
        int hit_spread = t.deal_melee_attack( (&char_self), char_self.hit_roll() * 0.8 );
        if( hit_spread >= 0 ) {
            weakpoint_attack attack;
            t.deal_melee_hit( (&char_self), hit_spread, false, att.damage, dealt_dam, attack );
            if( !practiced ) {
                // Practice unarmed, at most once per combo
                practiced = true;
                char_self.practice( skill_unarmed, ccb::sim::random::range( char_self.world(),  0, 10 ) );
            }
        }
        int dam = dealt_dam.total_damage();
        if( dam > 0 ) {
            player_hit_message( (&char_self), att.text, t, dam );
        }
    }
}

std::string ccb::domains::character::melee_special_effects( Character &char_self,  Creature &t, damage_instance &d, item &weap )
{
    std::string dump;

    std::string target = t.disp_name();

    if( ccb::domains::character::has_active_bionic( char_self,  bio_shock ) && char_self.get_power_level() >= bio_shock->power_trigger &&
        ( weap.is_null() || ccb::domains::items::conductive( weap ) || ccb::domains::items::conductive( char_self.inventory_state().weapon ) ) ) {
        ccb::domains::character::mod_power_level( char_self,  -bio_shock->power_trigger );
        d.add_damage( damage_electric, ccb::sim::random::range( char_self.world(),  2, 10 ) );

        if( ( char_self.world() != nullptr &&
              char_self.world()->controls() != nullptr ? char_self.world()->controls()->controlled(
                  char_self ) : char_self.has_native_player_control() ) ) {
            dump += string_format( _( "You shock %s!" ), target ) + "\n";
        } else {
            char_self.add_msg_if_npc( _( "<npcname> shocks %s!" ), target );
        }
    }

    if( ccb::domains::character::has_active_bionic( char_self,  bio_heat_absorb ) && weap.is_null() && t.is_warm() ) {
        ccb::domains::character::mod_power_level( char_self,  bio_heat_absorb->power_trigger );
        d.add_damage( damage_cold, 3 );
        if( ( char_self.world() != nullptr &&
              char_self.world()->controls() != nullptr ? char_self.world()->controls()->controlled(
                  char_self ) : char_self.has_native_player_control() ) ) {
            dump += string_format( _( "You drain %s's body heat." ), target ) + "\n";
        } else {
            char_self.add_msg_if_npc( _( "<npcname> drains %s's body heat!" ), target );
        }
    }

    if( weap.has_flag( flag_FLAMING ) ) {
        d.add_damage( damage_heat, ccb::sim::random::range( char_self.world(),  1, 8 ) );

        if( ( char_self.world() != nullptr &&
              char_self.world()->controls() != nullptr ? char_self.world()->controls()->controlled(
                  char_self ) : char_self.has_native_player_control() ) ) {
            dump += string_format( _( "You burn %s." ), target ) + "\n";
        } else {
            char_self.add_msg_player_or_npc( _( "<npcname> burns %s." ), target );
        }
    }

    //Hurting the wielder from poorly-chosen weapons
    if( weap.has_flag( flag_HURT_WHEN_WIELDED ) &&
        ccb::sim::random::ratio( char_self.world(),  2, 3 ) ) {
        char_self.add_msg_if_player( m_bad, _( "The %s cuts your hand!" ), weap.tname() );
        damage_instance di = damage_instance();
        di.add_damage( damage_cut, ccb::domains::items::damage_melee( weap,  damage_cut ) );
        char_self.deal_damage( nullptr, bodypart_id( "hand_r" ), di );
        if( ccb::domains::items::is_two_handed( weap,  char_self ) ) { // Hurt left hand too, if it was big
            char_self.deal_damage( nullptr, bodypart_id( "hand_l" ), di );
        }
    }

    // Glass weapons shatter sometimes
    const int glass_portion = weap.made_of( material_glass );
    float glass_fraction = glass_portion / static_cast<float>( weap.type->mat_portion_total );
    if( std::isnan( glass_fraction ) || glass_fraction > 1.f ) {
        glass_fraction = 0.f;
    }
    // only consider portion of weapon made of glass
    const int vol = weap.volume() * glass_fraction / 250_ml;
    if( glass_portion &&
        /** @ARM_STR increases chance of breaking glass weapons (NEGATIVE) */
        rng_float( char_self.world(),  0.0f,
                   vol + 8 ) < vol + ccb::domains::character::get_arm_str( char_self ) ) {
        if( ( char_self.world() != nullptr &&
              char_self.world()->controls() != nullptr ? char_self.world()->controls()->controlled(
                  char_self ) : char_self.has_native_player_control() ) ) {
            dump += string_format( _( "Your %s shatters!" ), weap.tname() ) + "\n";
        } else {
            char_self.add_msg_player_or_npc( m_bad, _( "Your %s shatters!" ),
                                   _( "<npcname>'s %s shatters!" ),
                                   weap.tname() );
        }

        sounds::sound( char_self.world(), char_self.pos_bub(), 16, sounds::sound_t::combat, "Crack!", true,
                       "smash_success", "smash_glass_contents" );
        // Dump its contents on the ground
        if( char_self.world() != nullptr && char_self.world()->active_map_context() != nullptr ) {
            ccb::domains::items::spill_contents( weap, &char_self.world()->current_map(),
                                                 char_self.pos_bub() );
        }
        // Take damage
        damage_instance di = damage_instance();
        di.add_damage( damage_cut, std::clamp( ccb::sim::random::range( char_self.world(),  0, vol * 2 ), 0,
                                               7 ) );
        char_self.deal_damage( nullptr, bodypart_id( "arm_r" ), di );
        if( ccb::domains::items::is_two_handed( weap,  char_self ) ) { // Hurt left arm too, if it was big
            //redeclare shatter_dam because deal_damage mutates it
            char_self.deal_damage( nullptr, bodypart_id( "arm_l" ), di );
        }
        d.add_damage( damage_cut, ccb::sim::random::range( char_self.world(),  0,
                      5 + static_cast<int>( vol * 1.5 ) ) ); // Hurt the monster extra
        char_self.remove_weapon();
    }

    // on-hit effects for martial arts
    char_self.progression().martial_arts_data->ma_onhit_effects( char_self );

    return dump;
}

static damage_instance hardcoded_mutation_attack( const Character &u, const trait_id &id )
{
    if( id == trait_ARM_TENTACLES || id == trait_ARM_TENTACLES_4 || id == trait_ARM_TENTACLES_8 ) {
        int num_attacks = 1;
        if( id == trait_ARM_TENTACLES_4 ) {
            num_attacks = 3;
        } else if( id == trait_ARM_TENTACLES_8 ) {
            num_attacks = 7;
        }
        // Note: we're counting arms, so we want wielded item here, not weapon used for attack
        if( ( u.get_wielded_item() && ccb::domains::items::is_two_handed( *(u.get_wielded_item()),  u ) ) ||
            !ccb::domains::character::has_two_arms_lifting( u ) || u.worn_with_flag( flag_RESTRICT_HANDS ) ) {
            num_attacks--;
        }

        if( num_attacks <= 0 ) {
            return damage_instance();
        }

        const bool rake = u.has_trait( trait_CLAWS_TENTACLE );

        /** @EFFECT_STR increases damage with ARM_TENTACLES* */
        damage_instance ret;
        if( rake ) {
            ret.add_damage( damage_cut, u.get_str() / 2.0f + 1.0f, 0, 1.0f, num_attacks );
        } else {
            ret.add_damage( damage_bash, u.get_str() / 3.0f + 1.0f, 0, 1.0f, num_attacks );
        }

        return ret;
    }

    debugmsg( "Invalid hardcoded mutation id: %s", id.c_str() );
    return damage_instance();
}

std::vector<special_attack> ccb::domains::character::mutation_attacks( const Character &char_self,  Creature &t )
{
    std::vector<special_attack> ret;

    std::string target = t.disp_name();

    const body_part_set usable_body_parts = ccb::domains::character::exclusive_flag_coverage( char_self,  flag_ALLOWS_NATURAL_ATTACKS );
    const int unarmed = char_self.get_skill_level( skill_unarmed );

    for( const trait_id &pr : ccb::domains::character::get_functioning_mutations( char_self ) ) {
        const mutation_branch &branch = pr.obj();
        for( const mut_attack &mut_atk : branch.attacks_granted ) {
            // Covered body part
            if( !mut_atk.bp.is_empty() && !usable_body_parts.test( mut_atk.bp ) ) {
                continue;
            }

            /** @EFFECT_UNARMED increases chance of attacking with mutated body parts */
            /** @EFFECT_DEX increases chance of attacking with mutated body parts */

            // Calculate actor ability value to be compared against mutation attack difficulty and add debug message
            const int proc_value = char_self.get_dex() + unarmed;
            add_msg_debug( debugmode::DF_MELEE, "%s proc chance: %d in %d", pr.c_str(), proc_value,
                           mut_atk.chance );
            // If the mutation attack fails to proc, bail out
            if( !ccb::sim::random::ratio( char_self.world(),  proc_value, mut_atk.chance ) ) {
                continue;
            }

            // If player has any blocker, bail out
            if( std::any_of( mut_atk.blocker_mutations.begin(), mut_atk.blocker_mutations.end(),
            [&char_self]( const trait_id & blocker ) {
            return char_self.has_trait( blocker );
            } ) ) {
                add_msg_debug( debugmode::DF_MELEE, "%s not procing: blocked", pr.c_str() );
                continue;
            }

            // Player must have all needed traits
            if( !std::all_of( mut_atk.required_mutations.begin(), mut_atk.required_mutations.end(),
            [&char_self]( const trait_id & need ) {
            return char_self.has_trait( need );
            } ) ) {
                add_msg_debug( debugmode::DF_MELEE, "%s not procing: unmet req", pr.c_str() );
                continue;
            }

            special_attack tmp;
            // Ugly special case: player's strings have only 1 variable, NPC have 2
            // Can't use <npcname> here
            // TODO: Fix
            if( ( char_self.world() != nullptr &&
                  char_self.world()->controls() != nullptr ? char_self.world()->controls()->controlled(
                      char_self ) : char_self.has_native_player_control() ) ) {
                tmp.text = string_format( mut_atk.attack_text_u.translated(), target );
            } else {
                tmp.text = string_format( mut_atk.attack_text_npc.translated(), char_self.get_name(), target );
            }

            // Attack starts here
            if( mut_atk.hardcoded_effect ) {
                tmp.damage = hardcoded_mutation_attack( char_self, pr );
            } else {
                damage_instance dam = mut_atk.base_damage;
                damage_instance scaled = mut_atk.strength_damage;
                scaled.mult_damage( std::min<float>( 15.0f, char_self.get_str() ), true );
                dam.add( scaled );

                tmp.damage = dam;
            }

            if( tmp.damage.total_damage() > 0.0f ) {
                ret.emplace_back( tmp );
            } else {
                add_msg_debug( debugmode::DF_MELEE, "%s not procing: zero damage", pr.c_str() );
            }
        }
    }

    return ret;
}

