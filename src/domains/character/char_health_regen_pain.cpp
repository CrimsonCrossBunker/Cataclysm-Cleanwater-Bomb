
#include <algorithm>
#include <climits>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <functional>
#include <limits>
#include <list>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <unordered_set>
#include <utility>
#include <vector>

#include "domains/game/action.h"
#include "activities/activity_tracker.h"
#include "domains/character/addiction.h"
#include "domains/character/bionics.h"
#include "domains/character/bodypart.h"
#include "domains/systems/calendar.h"
#include "domains/systems/cata_assert.h"
#include "domains/systems/cata_utility.h"
#include "domains/character/character.h"
#include "domains/character/character_attire.h"
#include "domains/character/character_action_guard.h"
#include "domains/systems/color.h"
#include "domains/systems/coordinates.h"
#include "domains/creatures/creature.h"
#include "domains/combat/damage.h"
#include "domains/systems/debug.h"
#include "domains/character/disease.h"
#include "domains/character/char_movement_ops.h"
#include "domains/character/effect.h"
#include "domains/character/effect_source.h"
#include "domains/systems/enums.h"
#include "domains/systems/event.h"
#include "domains/systems/event_bus.h"
#include "domains/map/field_type.h"
#include "domains/items/flag.h"
#include "domains/creatures/fungal_effects.h"
#include "domains/systems/game_constants.h"
#include "domains/character/player_control.h"
#include "sim/world/world_runtime.h"
#include "domains/items/inventory.h"
#include "domains/items/item_location.h"
#include "domains/items/itype.h"
#include "domains/map/line.h"
#include "domains/systems/magic_enchantment.h"
#include "domains/map/map_query_ops.h"
#include "domains/map/map_iterator.h"
#include "domains/map/mapdata.h"
#include "domains/systems/math_parser_diag_value.h"
#include "domains/systems/messages.h"
#include "domains/missions/mission.h"
#include "domains/creatures/monster.h"
#include "domains/character/morale.h"
#include "domains/movement/move_mode.h"
#include "domains/character/mutation.h"
#include "domains/systems/options.h"
#include "domains/systems/output_text.h"
#include "domains/character/pimpl.h"
#include "activities/player_activity.h"
#include "domains/map/point.h"
#include "domains/systems/ret_val.h"
#include "domains/systems/rng.h"
#include "domains/character/skill.h"
#include "domains/character/sleep.h"
#include "domains/systems/sounds.h"
#include "domains/character/stomach.h"
#include "domains/systems/string_formatter.h"
#include "domains/systems/text_snippets.h"
#include "domains/systems/translation.h"
#include "domains/systems/translations.h"
#include "domains/systems/type_id.h"
#include "domains/systems/units.h"
#include "domains/systems/value_ptr.h"
#include "domains/game/viewer.h"
#include "domains/character/vitamin.h"
#include "domains/vehicles/vpart_position.h"
#include "domains/worldgen/weather.h"
#include "domains/worldgen/weather_type.h"
#include "domains/systems/weighted_list.h"
#include "domains/character/wound.h"
#include "domains/character/char_combat_ops.h"
#include "domains/character/char_health_ops.h"


static const efftype_id effect_adrenaline( "adrenaline" );
static const efftype_id effect_bandaged( "bandaged" );
static const efftype_id effect_disinfected( "disinfected" );
static const efftype_id effect_narcosis( "narcosis" );
static const efftype_id effect_sleep( "sleep" );
static const json_character_flag json_flag_ALWAYS_HEAL( "ALWAYS_HEAL" );
static const json_character_flag json_flag_BIONIC_LIMB( "BIONIC_LIMB" );
static const json_character_flag json_flag_HEAL_OVERRIDE( "HEAL_OVERRIDE" );
static const json_character_flag json_flag_NO_RADIATION( "NO_RADIATION" );
static const json_character_flag json_flag_PAIN_IMMUNE( "PAIN_IMMUNE" );
static const json_character_flag json_flag_PARTIAL_BIONIC_LIMB( "PARTIAL_BIONIC_LIMB" );
static const morale_type morale_cold( "morale_cold" );
static const morale_type morale_hot( "morale_hot" );

int ccb::domains::character::get_max_healthy( const Character &char_self )
{
    const float bmi = char_self.get_bmi_fat();
    int over_factor = std::round( std::max( 0.0f,
                                            25 * ( bmi - character_weight_category::overweight ) ) );
    int under_factor = std::round( std::max( 0.0f,
        200 * ( character_weight_category::normal - bmi ) ) );
    return std::max( 200 - over_factor - under_factor, -200 );
}

void ccb::domains::character::regen( Character &char_self,  int rate_multiplier )
{
    int pain_ticks = std::max( 1, roll_remainder( char_self.world(),
                               char_self.enchantment_cache->modify_value(
                                   enchant_vals::mod::PAIN_REMOVE, rate_multiplier ) ) );
    while( char_self.get_pain() > 0 && pain_ticks-- > 0 ) {
        char_self.mod_pain( -roll_remainder( char_self.world(),  0.2f + char_self.get_pain() / 50.0f ) );
    }

    float rest = ccb::domains::character::rest_quality( char_self );
    float heal_rate = ccb::domains::character::healing_rate( char_self,  rest ) * to_turns<int>( 5_minutes );
    if( heal_rate > 0.0f ) {
        int healing_apply = roll_remainder( char_self.world(),  rate_multiplier * heal_rate );
        if( healing_apply > 0 ) {
            for( const bodypart_id &healed_part : char_self.get_all_body_parts() ) {
                int part_healing = std::min( healing_apply,
                                             char_self.get_part_hp_max( healed_part ) - char_self.get_part_hp_cur( healed_part ) );
                if( part_healing > 0 ) {
                    char_self.mod_part_healed_total( healed_part, part_healing );
                    char_self.heal( healed_part, part_healing );
                    // Consume 1 "health" for every Hit Point healed via non-medicine healing.
                    // Using medicine reduces the ratio of health consumed to damage healed.
                    char_self.mod_daily_health( -part_healing, -200 );
                }
            }
        }
    } else if( heal_rate < 0.0f ) {
        int rot_rate = roll_remainder( char_self.world(),  rate_multiplier * -heal_rate );
        // Has to be in loop because some effects depend on rounding
        while( rot_rate-- > 0 ) {
            char_self.hurtall( 1, nullptr, false );
        }
    }

    // include healing effects
    for( const bodypart_id &bp : char_self.get_all_body_parts( get_body_part_flags::only_main ) ) {
        float healing = char_self.healing_rate_medicine( rest, bp ) * to_turns<int>( 5_minutes );
        int healing_apply = roll_remainder( char_self.world(),  healing );
        char_self.mod_part_healed_total( bp, healing_apply );
        char_self.heal( bp, healing_apply );
        if( char_self.get_part_damage_bandaged( bp ) > 0 ) {
            char_self.mod_part_damage_bandaged( bp, -healing_apply );
            if( char_self.get_part_damage_bandaged( bp ) <= 0 ) {
                char_self.set_part_damage_bandaged( bp, 0 );
                char_self.remove_effect( effect_bandaged, bp );
                char_self.add_msg_if_player( _( "Bandaged wounds on your %s healed." ), body_part_name( bp ) );
            }
        }
        if( char_self.get_part_damage_disinfected( bp ) > 0 ) {
            char_self.mod_part_damage_disinfected( bp, -healing_apply );
            if( char_self.get_part_damage_disinfected( bp ) <= 0 ) {
                char_self.set_part_damage_disinfected( bp, 0 );
                char_self.remove_effect( effect_disinfected, bp );
                char_self.add_msg_if_player( _( "Disinfected wounds on your %s healed." ), body_part_name( bp ) );
            }
        }

        // remove effects if the limb was healed by other way
        if( char_self.has_effect( effect_bandaged, bp.id() ) && char_self.is_part_at_max_hp( bp ) ) {
            char_self.set_part_damage_bandaged( bp, 0 );
            char_self.remove_effect( effect_bandaged, bp );
            char_self.add_msg_if_player( _( "Bandaged wounds on your %s healed." ), body_part_name( bp ) );
        }
        if( char_self.has_effect( effect_disinfected, bp.id() ) && char_self.is_part_at_max_hp( bp ) ) {
            char_self.set_part_damage_disinfected( bp, 0 );
            char_self.remove_effect( effect_disinfected, bp );
            char_self.add_msg_if_player( _( "Disinfected wounds on your %s healed." ), body_part_name( bp ) );
        }
    }

    if( char_self.get_rad() > 0 ) {
        char_self.mod_rad( -roll_remainder( char_self.world(),  rate_multiplier / 50.0f ) );
    }
}

void Character::update_health()
{
    // Limit daily_health to [-200, 200].
    // This also sets approximate bounds for the character's health.
    if( get_daily_health() > 200 ) {
        set_daily_health( 200 );
    } else if( get_daily_health() < -200 ) {
        set_daily_health( -200 );
    }

    // Active leukocyte breeder will keep your mean health_tally near 100
    int effective_daily_health = enchantment_cache->modify_value(
                                     enchant_vals::mod::EFFECTIVE_HEALTH_MOD, 0 );
    if( effective_daily_health == 0 ) {
        effective_daily_health = get_daily_health();
    }

    if( calendar::once_every( world(), 1_days ) ) {
        mod_health_tally( effective_daily_health );
        int mean_daily_health = get_health_tally() / 7;
        mod_livestyle( mean_daily_health );
        mod_health_tally( -mean_daily_health );
        set_daily_health( 0 );
    }
    add_msg_debug( debugmode::DF_CHAR_HEALTH, "Lifestyle: %d, Daily health: %d", get_lifestyle(),
                   get_daily_health() );
}


float ccb::domains::character::rest_quality( const Character &char_self )
{
    map &here = char_self.active_map();
    const tripoint_bub_ms your_pos = char_self.pos_bub();
    float rest = 0.0f;
    const float ur_act_level = ccb::domains::character::instantaneous_activity_level( char_self );
    // Negative morales are penalties
    int cold_penalty = -char_self.has_morale( morale_cold );
    int heat_penalty = -char_self.has_morale( morale_hot );
    if( cold_penalty > 0 || heat_penalty > 0 ) {
        // Extreme temperatures have the body working harder to fight them, with less energy dedicated to healing, even just laying around will have you shivering or sweating.
        rest -= cold_penalty / 10.0f;
        rest -= heat_penalty / 10.0f;
    }

    if( char_self.has_effect( effect_sleep ) ) {
        // Beds should normally have a maximum of 2C warmth, rest == 1.0 on a pristine bed. Less comfortable beds provide less rest quality.
        // Cannot be lower than 0, even though some beds(like *the bare ground*) have negative floor_bedding_warmth. Maybe this should change?
        rest += ( std::max( units::to_kelvin_delta( ccb::domains::character::floor_bedding_warmth( here, your_pos ) ),
                            0.0f ) / 2.0f ) ;
        return std::max( rest, 0.0f );
    }
    const optional_vpart_position veh_part = ccb::domains::maps::veh_at( here, your_pos );
    bool has_vehicle_seat = !!veh_part.part_with_feature( "SEAT", true );
    if( ur_act_level <= LIGHT_EXERCISE ) {
        rest += 0.1f;
        if( ccb::domains::maps::has_flag_ter_or_furn( here, "CAN_SIT", your_pos ) || has_vehicle_seat ) {
            // If not performing any real exercise (not even moving around), chairs allow you to rest a little bit.
            rest += 0.2f;
        } else if( ccb::domains::character::floor_bedding_warmth( here, your_pos ) > 0_C_delta ) {
            // Any comfortable bed can substitute for a chair, but only if you don't have one.
            rest += 0.2f * ( units::to_celsius_delta( ccb::domains::character::floor_bedding_warmth( here, your_pos ) ) / 2.0f );
        }
        if( ur_act_level <= NO_EXERCISE ) {
            rest += 0.2f;
        }
    }
    // These stack!
    if( ur_act_level >= BRISK_EXERCISE ) {
        rest -= 0.1f;
    }
    if( ur_act_level >= ACTIVE_EXERCISE ) {
        rest -= 0.2f;
    }
    if( ur_act_level >= EXTRA_EXERCISE ) {
        rest -= 0.3f;
    }
    add_msg_debug( debugmode::DF_CHAR_HEALTH, "%s resting quality: %.6f", char_self.get_name(), rest );
    return rest;
}

namespace
{
float _hp_modified_rate( Character const &who, float rate )
{
    float const primary_hp_mod = who.enchantment_cache->get_value_multiply( enchant_vals::mod::MAX_HP );
    if( primary_hp_mod < 0.0f ) {
        cata_assert( primary_hp_mod >= -1.0f );
        return rate * ( 1.0f + primary_hp_mod );
    }

    return rate;
}
} // namespace

float ccb::domains::character::healing_rate( const Character &char_self,  float at_rest_quality )
{
    float const rest = clamp( at_rest_quality, 0.0f, 1.0f );
    // TODO: Cache
    const bool controlled = char_self.world() != nullptr && char_self.world()->controls() != nullptr ?
                            char_self.world()->controls()->controlled( char_self ) :
                            char_self.has_native_player_control();
    const options_manager *const opts = char_self.world() != nullptr ? char_self.world()->options() : nullptr;
    float const base_heal_rate = controlled ?
                                 options_manager::get_option<float>( opts, "PLAYER_HEALING_RATE" ) :
                                 options_manager::get_option<float>( opts, "NPC_HEALING_RATE" );
    float const heal_rate = char_self.enchantment_cache->modify_value( enchant_vals::mod::REGEN_HP,
        base_heal_rate );
    float awake_rate = ( 1.0f - rest ) * heal_rate;
    awake_rate *= char_self.enchantment_cache->modify_value( enchant_vals::mod::REGEN_HP_AWAKE,
        1 ) - 1;
    float const asleep_rate = rest * heal_rate * ( 1.0f + char_self.get_lifestyle() / 200.0f );
    float final_rate = awake_rate + asleep_rate;
    // Most common case: awake player with no regenerative abilities
    // ~7e-5 is 1 hp per day, anything less than that is totally negligible
    static constexpr float eps = 0.000007f;
    add_msg_debug( debugmode::DF_CHAR_HEALTH, "%s healing: %.6f", char_self.get_name(), final_rate );
    if( std::abs( final_rate ) < eps ) {
        return 0.0f;
    }

    return final_rate;
}

float Character::healing_rate_medicine( float at_rest_quality, const bodypart_id &bp ) const
{
    float rate_medicine = 0.0f;

    for( const auto &elem : *effects ) {
        for( const std::pair<const bodypart_id, effect> &i : elem.second ) {
            if( i.first != bp ) {
                continue;
            }
            const effect &eff = i.second;
            float tmp_rate = static_cast<float>( eff.get_amount( "HEAL_RATE" ) ) / to_turns<int>
                             ( 24_hours );

            if( bp == body_part_head ) {
                tmp_rate *= eff.get_amount( "HEAL_HEAD" ) / 100.0f;
            }
            if( bp == body_part_torso ) {
                tmp_rate *= eff.get_amount( "HEAL_TORSO" ) / 100.0f;
            }
            rate_medicine += tmp_rate;
        }
    }

    rate_medicine = enchantment_cache->modify_value( enchant_vals::mod::REGEN_HP,
        rate_medicine );
    // Sufficiently negative rest quality can completely eliminate your healing, but never turn it negative.
    rate_medicine *= 1.0f + std::max( at_rest_quality, -1.0f );

    // Increase healing if character has both effects on this body part.
    if( has_effect( effect_bandaged, bp ) && has_effect( effect_disinfected, bp ) ) {
        rate_medicine *= 1.25;
    }

    if( get_lifestyle() > 0.0f ) {
        rate_medicine *= 1.0f + get_lifestyle() / 200.0f;
    } else {
        rate_medicine *= 1.0f + get_lifestyle() / 400.0f;
    }
    return _hp_modified_rate( *this, rate_medicine );
}


int Character::get_rad() const
{
    return metabolism_.radiation;
}

void Character::set_rad( int new_rad )
{
    if( metabolism_.radiation != new_rad ) {
        metabolism_.radiation = new_rad;
        on_stat_change( "radiation", metabolism_.radiation );
    }
}

void Character::mod_rad( int mod )
{
    if( mod > 0 && has_flag( json_flag_NO_RADIATION ) ) {
        return;
    }
    set_rad( std::max( 0, get_rad() + mod ) );
}

void ccb::domains::character::calculate_leak_level( Character &char_self )
{
    float ret = 0.0f;
    // This is bad way to calculate radiation and should be rewritten some day.
    for( const item_location &item_loc : const_cast<Character *>( (&char_self) )->all_items_loc() ) {
        const item *it = item_loc.get_item();
        if( it->has_flag( flag_RADIOACTIVE ) ) {
            if( it->has_flag( flag_LEAK_ALWAYS ) ) {
                ret += to_gram( it->weight() ) / 250.0f;
            } else if( it->has_flag( flag_LEAK_DAM ) ) {
                ret += it->damage_level();
            }
        }
    }
    char_self.inventory_state().leak_level_dirty = false;
    char_self.inventory_state().leak_level = ret;
}

float ccb::domains::character::get_leak_level( const Character &char_self )
{
    return char_self.inventory_state().leak_level;
}

void ccb::domains::character::invalidate_leak_level_cache( Character &char_self )
{
    char_self.inventory_state().leak_level_dirty = true;
}

int ccb::domains::character::reduce_healing_effect( Character &char_self,  const efftype_id &eff_id, int remove_med,
                                      const bodypart_id &hurt )
{
    effect &e = char_self.get_effect( eff_id, hurt );
    int intensity = e.get_intensity();
    if( remove_med < intensity ) {
        if( eff_id == effect_bandaged ) {
            char_self.add_msg_if_player( m_bad, _( "Bandages on your %s were damaged!" ), body_part_name( hurt ) );
        } else if( eff_id == effect_disinfected ) {
            char_self.add_msg_if_player( m_bad, _( "You got some filth on your disinfected %s!" ),
                               body_part_name( hurt ) );
        }
    } else {
        if( eff_id == effect_bandaged ) {
            char_self.add_msg_if_player( m_bad, _( "Bandages on your %s were destroyed!" ),
                               body_part_name( hurt ) );
        } else if( eff_id == effect_disinfected ) {
            char_self.add_msg_if_player( m_bad, _( "Your %s is no longer disinfected!" ), body_part_name( hurt ) );
        }
    }
    e.mod_duration( -6_hours * remove_med );
    return intensity;
}

void Character::heal_bp( bodypart_id bp, int dam )
{
    heal( bp, dam );
}

void Character::heal( const bodypart_id &healed, int dam )
{
    if( ( !is_limb_broken( healed ) || healed->has_flag( json_flag_BIONIC_LIMB ) ||
          healed->has_flag( json_flag_PARTIAL_BIONIC_LIMB ) ) && ( dam != 0 ||
                  healed->has_flag( json_flag_ALWAYS_HEAL ) ) ) {
        add_msg_debug( debugmode::DF_CHAR_HEALTH, "Base healing of %s = %d", body_part_name( healed ),
                       dam );
        if( healed->has_flag( json_flag_HEAL_OVERRIDE ) ) {
            dam = healed->heal_bonus;
            add_msg_debug( debugmode::DF_CHAR_HEALTH, "Heal override, new healing %d", dam );
        } else {
            dam += healed->heal_bonus;
            add_msg_debug( debugmode::DF_CHAR_HEALTH, "Healing after bodypart heal bonus %d", dam );
        }
        int effective_heal = std::min( dam,
                                       get_part_hp_max( healed ) - get_part_hp_cur( healed ) ) ;
        mod_part_hp_cur( healed, effective_heal );
        add_msg_debug( debugmode::DF_CHAR_HEALTH, "Final healing of %s = %d", body_part_name( healed ),
                       dam );
        if( world() != nullptr && world()->events() != nullptr ) {
            world()->events()->send<event_type::character_heals_damage>( getID(), effective_heal );
        }
    }
}

void Character::healall( int dam )
{
    for( const bodypart_id &bp : get_all_body_parts() ) {
        heal( bp, dam );
        mod_part_healed_total( bp, dam );
    }
}

void Character::mod_painkiller( int npkill )
{
    set_painkiller( metabolism_.pkill + npkill );
}

void Character::set_painkiller( int npkill )
{
    npkill = std::max( npkill, 0 );
    if( metabolism_.pkill != npkill ) {
        const int prev_pain = get_perceived_pain();
        metabolism_.pkill = npkill;
        on_stat_change( "pkill", metabolism_.pkill );
        const int cur_pain = get_perceived_pain();

        if( cur_pain != prev_pain ) {
            ccb::domains::character::react_to_felt_pain( *this,  cur_pain - prev_pain );
            on_stat_change( "perceived_pain", cur_pain );
        }
    }
}

int Character::get_painkiller() const
{
    return metabolism_.pkill;
}

stat_mod ccb::domains::character::get_pain_penalty( const Character &char_self )
{
    stat_mod ret;
    int pain = char_self.get_perceived_pain();
    // if less than 10 pain, do not apply any penalties
    if( pain <= 10 ) {
        return ret;
    }

    const options_manager *const opts = char_self.world() != nullptr ? char_self.world()->options() : nullptr;
    float penalty_str = pain * options_manager::get_option<float>( opts, "PAIN_PENALTY_MOD_STR" );
    float penalty_dex = pain * options_manager::get_option<float>( opts, "PAIN_PENALTY_MOD_DEX" );
    float penalty_int = pain * options_manager::get_option<float>( opts, "PAIN_PENALTY_MOD_INT" );
    float penalty_per = pain * options_manager::get_option<float>( opts, "PAIN_PENALTY_MOD_PER" );


    ret.strength = char_self.enchantment_cache->modify_value( enchant_vals::mod::PAIN_PENALTY_MOD_STR,
        char_self.get_str() * penalty_str );

    ret.dexterity = char_self.enchantment_cache->modify_value( enchant_vals::mod::PAIN_PENALTY_MOD_DEX,
        char_self.get_dex() * penalty_dex );

    ret.intelligence = char_self.enchantment_cache->modify_value( enchant_vals::mod::PAIN_PENALTY_MOD_INT,
        char_self.get_int() * penalty_int );

    ret.perception = char_self.enchantment_cache->modify_value( enchant_vals::mod::PAIN_PENALTY_MOD_PER,
        char_self.get_per() * penalty_per );


    // Prevent negative penalties, there is better ways to give bonuses for pain
    // Also not make character has 0 stats
    ret.strength = char_self.get_str() > 2 ? std::clamp( ret.strength, 1, char_self.get_str() - 1 ) :
                   std::max( 0, char_self.get_str() - 1 );
    ret.dexterity = char_self.get_dex() > 2 ? std::clamp( ret.dexterity, 1, char_self.get_dex() - 1 ) :
                    std::max( 0, char_self.get_dex() - 1 );
    ret.intelligence = char_self.get_int() > 2 ? std::clamp( ret.intelligence, 1, char_self.get_int() - 1 ) :
                       std::max( 0, char_self.get_int() - 1 );
    ret.perception = char_self.get_per() > 2 ? std::clamp( ret.perception, 1, char_self.get_per() - 1 ) :
                     std::max( 0, char_self.get_per() - 1 );


    int speed_penalty = std::pow( pain, 0.7f );

    ret.speed = std::max( char_self.enchantment_cache->modify_value( enchant_vals::mod::PAIN_PENALTY_MOD_SPEED,
        speed_penalty ), 0.0 );

    ret.speed = std::min( ret.speed, 50 );
    return ret;
}

stat_mod ccb::domains::character::read_pain_penalty( const Character &char_self )
{
    stat_mod ret;
    ret.strength = char_self.body_state().ppen_str;
    ret.dexterity = char_self.body_state().ppen_dex;
    ret.intelligence = char_self.body_state().ppen_int;
    ret.perception = char_self.body_state().ppen_per;
    ret.speed = char_self.body_state().ppen_spd;
    return ret;
}

void ccb::domains::character::add_pain_msg( const Character &char_self,  int val, const bodypart_id &bp )
{
    if( char_self.has_flag( json_flag_PAIN_IMMUNE ) ) {
        return;
    }
    if( bp == bodypart_str_id::NULL_ID() ) {
        if( val > 20 ) {
            char_self.add_msg_if_player( _( "Your body is wracked with excruciating pain!" ) );
        } else if( val > 10 ) {
            char_self.add_msg_if_player( _( "Your body is wracked with terrible pain!" ) );
        } else if( val > 5 ) {
            char_self.add_msg_if_player( _( "Your body is wracked with pain!" ) );
        } else if( val > 1 ) {
            char_self.add_msg_if_player( _( "Your body pains you!" ) );
        } else {
            char_self.add_msg_if_player( _( "Your body aches." ) );
        }
    } else {
        if( val > 20 ) {
            char_self.add_msg_if_player( _( "Your %s is wracked with excruciating pain!" ),
                               body_part_name_accusative( bp ) );
        } else if( val > 10 ) {
            char_self.add_msg_if_player( _( "Your %s is wracked with terrible pain!" ),
                               body_part_name_accusative( bp ) );
        } else if( val > 5 ) {
            char_self.add_msg_if_player( _( "Your %s is wracked with pain!" ),
                               body_part_name_accusative( bp ) );
        } else if( val > 1 ) {
            char_self.add_msg_if_player( _( "Your %s pains you!" ),
                               body_part_name_accusative( bp ) );
        } else {
            char_self.add_msg_if_player( _( "Your %s aches." ),
                               body_part_name_accusative( bp ) );
        }
    }
}

int Character::get_pain() const
{
    int p = 0;
    for( const std::pair<const bodypart_str_id, bodypart> &bp : get_body() ) {
        for( const wound &wd : bp.second.get_wounds() ) {
            p += wd.get_pain();
        }
    }

    return p + Creature::get_pain();
}

int Character::mod_pain( int npain, const bodypart_id bp )
{
    if( npain > 0 ) {
        double mult = enchantment_cache->get_value_multiply( enchant_vals::mod::PAIN );
        if( has_flag( json_flag_PAIN_IMMUNE ) || has_effect( effect_narcosis ) ) {
            return 0;
        }
        // if there is a positive multiplier we always want to add at least 1 pain
        if( mult > 0 ) {
            npain += std::max( 1, roll_remainder( world(),  npain * mult ) );
        }
        if( mult < 0 ) {
            npain = roll_remainder( world(),  npain * ( 1 + mult ) );
        }
        npain += enchantment_cache->get_value_add( enchant_vals::mod::PAIN );

        npain *= bp->pain_mod;

        // Sensitivity scales the pain actually gained.
        npain = roll_remainder( world(),
                                npain * ccb::domains::character::sensitive_pain_multiplier( *this ) );

        // no matter how powerful the enchantment if we are gaining pain we don't lose any
        npain = std::max( 0, npain );
    }
    Creature::mod_pain( npain );
    return npain;
}

double ccb::domains::character::sensitive_pain_multiplier( const Character &char_self )
{
    const int s = ccb::domains::character::get_sensitive( char_self );

    // Numbness: linear between -75% at 0, -25% at 50, -5% at 80, neutral at 95.
    if( s < 50 ) {
        return 0.25 + s / 50.0 * 0.50;
    }
    if( s < 80 ) {
        return 0.75 + ( s - 50 ) / 30.0 * 0.20;
    }
    if( s < 95 ) {
        return 0.95 + ( s - 80 ) / 15.0 * 0.05;
    }
    // Neutral band, then ramp to +50% at 200 and +150% at 500, capped above.
    if( s <= 120 ) {
        return 1.0;
    }
    if( s <= 200 ) {
        return 1.0 + ( s - 120 ) / 80.0 * 0.50;
    }
    if( s <= 500 ) {
        return 1.50 + ( s - 200 ) / 300.0 * 1.00;
    }
    return 2.50;
}

void Character::set_pain( int npain )
{
    const int prev_pain = get_perceived_pain();
    Creature::set_pain( npain );
    const int cur_pain = get_perceived_pain();

    if( cur_pain != prev_pain ) {
        ccb::domains::character::react_to_felt_pain( *this,  cur_pain - prev_pain );
        on_stat_change( "perceived_pain", cur_pain );
    }
}

int Character::get_perceived_pain() const
{
    if( get_effect_int( effect_adrenaline ) > 1 ) {
        return 0;
    }

    return std::max( get_pain() - get_painkiller(), 0 );
}
