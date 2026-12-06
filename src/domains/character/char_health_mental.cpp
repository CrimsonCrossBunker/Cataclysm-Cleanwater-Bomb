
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
#include "domains/character/effect.h"
#include "domains/character/effect_source.h"
#include "domains/systems/enums.h"
#include "domains/systems/event.h"
#include "domains/systems/event_bus.h"
#include "domains/map/field_type.h"
#include "domains/items/flag.h"
#include "domains/creatures/fungal_effects.h"
#include "domains/systems/game_constants.h"
#include "domains/items/inventory.h"
#include "domains/items/item_location.h"
#include "sim/world/world_runtime.h"
#include "domains/items/itype.h"
#include "domains/map/line.h"
#include "domains/systems/magic_enchantment.h"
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
#include "domains/character/char_health_ops.h"
#include "domains/character/char_progression_social_ops.h"


static const activity_id ACT_READ( "ACT_READ" );
static const addiction_id addiction_cannabis( "cannabis" );
static const efftype_id effect_chafing( "chafing" );
static const efftype_id effect_dulled_senses( "dulled_senses" );
static const efftype_id effect_heightened_senses( "heightened_senses" );
static const efftype_id effect_took_thorazine( "took_thorazine" );
static const json_character_flag json_flag_CANNIBAL( "CANNIBAL" );
static const json_character_flag json_flag_INSENSITIVITY( "INSENSITIVITY" );
static const json_character_flag json_flag_NUMB( "NUMB" );
static const json_character_flag json_flag_PSYCHOPATH( "PSYCHOPATH" );
static const json_character_flag json_flag_SAPIOVORE( "SAPIOVORE" );
static const json_character_flag json_flag_SPIRITUAL( "SPIRITUAL" );
static const morale_type morale_killed_innocent( "morale_killed_innocent" );
static const morale_type morale_killer_has_killed( "morale_killer_has_killed" );
static const morale_type morale_pyromania_nofire( "morale_pyromania_nofire" );
static const morale_type morale_pyromania_startfire( "morale_pyromania_startfire" );
static const trait_id trait_CENOBITE( "CENOBITE" );
static const trait_id trait_MASOCHIST( "MASOCHIST" );
static const trait_id trait_PACIFIST( "PACIFIST" );
static const trait_id trait_PYROMANIA( "PYROMANIA" );
static const trait_id trait_SCHIZOPHRENIC( "SCHIZOPHRENIC" );

void Character::prevent_death()
{
    for( const bodypart_id &bp : get_all_body_parts( get_body_part_flags::only_main ) ) {
        if( bp->is_vital ) {
            if( get_part_hp_cur( bp ) <= 0 ) {
                set_part_hp_cur( bp, 1 );
            }
        }
    }
    body_state_.cached_dead_state.reset();
}

int ccb::domains::character::focus_equilibrium_sleepiness_cap( const Character &char_self,  int equilibrium )
{
    if( char_self.get_sleepiness() >= sleepiness_levels::MASSIVE_SLEEPINESS && equilibrium > 20 ) {
        return 20;
    } else if( char_self.get_sleepiness() >= sleepiness_levels::EXHAUSTED && equilibrium > 40 ) {
        return 40;
    } else if( char_self.get_sleepiness() >= sleepiness_levels::DEAD_TIRED && equilibrium > 60 ) {
        return 60;
    } else if( char_self.get_sleepiness() >= sleepiness_levels::TIRED && equilibrium > 80 ) {
        return 80;
    }
    return equilibrium;
}

int ccb::domains::character::calc_focus_equilibrium( const Character &char_self,  bool ignore_pain )
{
    int focus_equilibrium = 100;

    if( char_self.mind().activity.id() == ACT_READ ) {
        const item_location book = char_self.mind().activity.targets[0];
        if( book && book->is_book() ) {
            const cata::value_ptr<islot_book> &bt = book->type->book;
            // apply a penalty when we're actually learning something
            const SkillLevel &skill_level = char_self.get_skill_level_object( bt->skill );
            if( skill_level.can_train() && skill_level < bt->level ) {
                focus_equilibrium -= 50;
            }
        }
    }

    int eff_morale = char_self.get_morale_level();
    // Factor in perceived pain, since it's harder to rest your mind while your body hurts.
    // Cenobites don't mind, though
    if( !ignore_pain && !char_self.has_trait( trait_CENOBITE ) ) {
        int perceived_pain = char_self.get_perceived_pain();
        if( char_self.has_trait( trait_MASOCHIST ) ) {
            if( perceived_pain > 20 ) {
                eff_morale = eff_morale - ( perceived_pain - 20 );
            }
        } else {
            eff_morale = eff_morale - perceived_pain;
        }
    }

    if( eff_morale < -99 ) {
        // At very low morale, focus is at it's minimum
        focus_equilibrium = 1;
    } else if( eff_morale <= 50 ) {
        // At -99 to +50 morale, each point of morale gives or takes 1 point of focus
        focus_equilibrium += eff_morale;
    } else {
        /* Above 50 morale, we apply strong diminishing returns.
        * Each block of 50 takes twice as many morale points as the previous one:
        * 150 focus at 50 morale (as before)
        * 200 focus at 150 morale (100 more morale)
        * 250 focus at 350 morale (200 more morale)
        * ...
        * Cap out at 400% focus gain with 3,150+ morale, mostly as a sanity check.
        */

        int block_multiplier = 1;
        int morale_left = eff_morale;
        while( focus_equilibrium < 400 ) {
            if( morale_left > 50 * block_multiplier ) {
                // We can afford the entire block.  Get it and continue.
                morale_left -= 50 * block_multiplier;
                focus_equilibrium += 50;
                block_multiplier *= 2;
            } else {
                // We can't afford the entire block.  Each block_multiplier morale
                // points give 1 focus, and then we're done.
                focus_equilibrium += morale_left / block_multiplier;
                break;
            }
        }
    }

    // This should be redundant, but just in case...
    if( focus_equilibrium < 1 ) {
        focus_equilibrium = 1;
    } else if( focus_equilibrium > 400 ) {
        focus_equilibrium = 400;
    }
    return focus_equilibrium;
}

int ccb::domains::character::calc_focus_change( const Character &char_self )
{
    return ccb::domains::character::focus_equilibrium_sleepiness_cap( char_self,  ccb::domains::character::calc_focus_equilibrium( char_self ) ) - char_self.get_focus();
}

void ccb::domains::character::update_mental_focus( Character &char_self )
{
    // calc_focus_change() returns percentile focus, applying it directly
    // to focus pool is an implicit / 100.
    int focus_change = ccb::domains::character::calc_focus_change( char_self );
    if( focus_change > 0 ) {
        // Base focus regen multiplier is 1.0.  Both add and multiply stack on top of that.
        const double multiplier =
            ( 1.0 + char_self.enchantment_cache->get_value_add( enchant_vals::mod::FOCUS_REGEN ) ) *
            ( 1.0 + char_self.enchantment_cache->get_value_multiply( enchant_vals::mod::FOCUS_REGEN ) );

        // Low sensitivity dulls focus recovery down to -25%, high sensitivity up to +25%.
        double sens_mod = 1.0;
        const int s = ccb::domains::character::get_sensitive( char_self );
        if( s < 75 ) {
            sens_mod -= std::min( 0.25, 0.25 * std::log( 1.0 + ( 75.0 - s ) / 75.0 ) /
                                  std::log( 2.0 ) );
        } else if( s > 125 ) {
            sens_mod += std::min( 0.25, 0.25 * std::log( s / 125.0 ) / std::log( 4.0 ) );
        }

        focus_change = static_cast<int>( focus_change * multiplier * sens_mod );
    }
    char_self.mind().focus_pool += 10 * focus_change;
}

void ccb::domains::character::calc_discomfort( Character &char_self )
{
    // clear all instances of discomfort
    char_self.remove_effect( effect_chafing );
    for( const bodypart_id &bp : char_self.inventory_state().worn.where_discomfort( char_self ) ) {
        if( bp->feels_discomfort ) {
            char_self.add_effect( effect_chafing, 1_turns, bp, true, 1 );
        }
    }
}

void ccb::domains::character::apply_murder_penalties( Character &char_self,  Creature *victim )
{
    cata_assert( char_self.world() != nullptr && ( &char_self ) == char_self.world()->primary_character() );
    if( char_self.world() == nullptr || char_self.world()->primary_character() == nullptr ) {
        return;
    }
    Character &player_character = *char_self.world()->primary_character();
    // Currently no support for handling anyone else's murdering
    if( !victim || !victim->is_dead_state() || victim->get_killer() != &player_character ) {
        return; // Nothing to do here
    }
    if( player_character.has_trait( trait_PACIFIST ) ) {
        ccb::sim::messages::push( player_character.world(),
                                  _( "A cold shock of guilt washes over you." ) );
        player_character.add_morale( morale_killer_has_killed, -15, 0, 1_days, 1_hours );
    }
    if( victim->counts_for_kill_morale() ) {
        if( victim->was_hit_by_player() ) {
            ccb::domains::character::record_mental_metric_guilt_kill( player_character );
        }
        int morale_effect = -90;
        // Just because you like eating people doesn't mean you love killing innocents
        if( player_character.has_flag( json_flag_CANNIBAL ) && morale_effect < 0 ) {
            morale_effect = std::min( 0, morale_effect + 50 );
        } // Pacifists double dip on penalties if they kill an innocent
        if( player_character.has_trait( trait_PACIFIST ) ) {
            morale_effect -= 15;
        }
        if( player_character.has_flag( json_flag_PSYCHOPATH ) ||
            player_character.has_flag( json_flag_SAPIOVORE ) ||
            player_character.has_flag( json_flag_NUMB ) ||
            player_character.has_flag( json_flag_INSENSITIVITY ) ) {
            morale_effect = 0;
        } // only god can juge me
        if( player_character.has_flag( json_flag_SPIRITUAL ) &&
            !player_character.has_flag( json_flag_PSYCHOPATH ) &&
            !player_character.has_flag( json_flag_SAPIOVORE ) &&
            !player_character.has_flag( json_flag_NUMB ) &&
            !player_character.has_flag( json_flag_INSENSITIVITY ) ) {
            ccb::sim::messages::push( player_character.world(),  _( "You feel ashamed of your actions." ) );
            morale_effect -= 10;
        }
        cata_assert( morale_effect <= 0 );
        if( morale_effect == 0 ) {
            // No morale effect
        } else if( morale_effect <= -50 ) {
            player_character.add_morale( morale_killed_innocent, morale_effect, 0, 10_days, 5_days );
        } else if( morale_effect > -50 && morale_effect < 0 ) {
            player_character.add_morale( morale_killed_innocent, morale_effect, 0, 7_days, 5_days );
        }
    }
}

void ccb::domains::character::update_sensitive( Character &char_self )
{
    const int gap = ccb::domains::character::get_sensitive_mod_total( char_self ) - char_self.metabolism().sensitive;
    if( gap == 0 ) {
        return;
    }

    double rate = 0.05; // fraction of the remaining gap closed per 1 minute
    rate = char_self.enchantment_cache->modify_value( enchant_vals::mod::SENSITIVE_RATE, rate );
    if( gap > 0 ) {
        rate = char_self.enchantment_cache->modify_value( enchant_vals::mod::SENSITIVE_RATE_UP, rate );
        // Sensitivity rebounds faster during cannabis withdrawal (receptor upregulation).
        for( const addiction &add : char_self.metabolism().addictions ) {
            if( add.type == addiction_cannabis && add.sated < 0_turns &&
                add.intensity >= MIN_ADDICTION_LEVEL ) {
                rate *= 2;
                break;
            }
        }
    } else {
        rate = char_self.enchantment_cache->modify_value( enchant_vals::mod::SENSITIVE_RATE_DOWN, rate );
    }

    int change = roll_remainder( char_self.world(),  gap * rate );
    if( change == 0 || ( gap > 0 ) != ( change > 0 ) ) {
        change = gap > 0 ? 1 : -1;
    }
    ccb::domains::character::mod_sensitive( char_self,  change );
}

void ccb::domains::character::update_sensitive_per_effects( Character &char_self )
{
    const int s = ccb::domains::character::get_sensitive( char_self );

    const int want_dulled = s < 50 ? 2 : ( s < 75 ? 1 : 0 );
    if( want_dulled == 0 ) {
        char_self.remove_effect( effect_dulled_senses );
    } else {
        if( !char_self.has_effect( effect_dulled_senses ) ) {
            char_self.add_effect( effect_dulled_senses, 1_minutes, bodypart_str_id::NULL_ID(), true,
                        want_dulled );
        }
        effect &eff = char_self.get_effect( effect_dulled_senses );
        if( eff.get_int_dur_factor() > 0_turns ) {
            eff.set_duration( eff.get_int_dur_factor() * want_dulled );
        }
    }

    const int want_heightened = s > 400 ? 2 : ( s > 200 ? 1 : 0 );
    if( want_heightened == 0 ) {
        char_self.remove_effect( effect_heightened_senses );
    } else {
        if( !char_self.has_effect( effect_heightened_senses ) ) {
            char_self.add_effect( effect_heightened_senses, 1_minutes, bodypart_str_id::NULL_ID(), true,
                        want_heightened );
        }
        effect &eff = char_self.get_effect( effect_heightened_senses );
        if( eff.get_int_dur_factor() > 0_turns ) {
            eff.set_duration( eff.get_int_dur_factor() * want_heightened );
        }
    }
}

int Character::get_stim() const
{
    return metabolism_.stim;
}

void Character::set_stim( int new_stim )
{
    metabolism_.stim = new_stim;
}

void Character::mod_stim( int mod )
{
    metabolism_.stim += mod;
}

void ccb::domains::character::set_sensitive( Character &char_self,  int nsensitive )
{
    nsensitive = clamp( nsensitive, 0, INT_MAX );
    if( char_self.metabolism().sensitive != nsensitive ) {
        char_self.metabolism().sensitive = nsensitive;
        char_self.on_stat_change( "sensitive", char_self.metabolism().sensitive );
    }
}

void ccb::domains::character::mod_sensitive( Character &char_self,  int mod )
{
    const long long next = static_cast<long long>( char_self.metabolism().sensitive ) + mod;
    ccb::domains::character::set_sensitive( char_self,  static_cast<int>( clamp( next, 0LL, static_cast<long long>( INT_MAX ) ) ) );
}

int ccb::domains::character::get_sensitive( const Character &char_self )
{
    return char_self.metabolism().sensitive;
}

void ccb::domains::character::set_sensitive_mod( Character &char_self,  int nsensitive_mod )
{
    nsensitive_mod = clamp( nsensitive_mod, 0, 500 );
    if( char_self.metabolism().sensitive_mod != nsensitive_mod ) {
        char_self.metabolism().sensitive_mod = nsensitive_mod;
        char_self.on_stat_change( "sensitive_mod", char_self.metabolism().sensitive_mod );
    }
}

void ccb::domains::character::mod_sensitive_mod( Character &char_self,  int mod )
{
    const long long next = static_cast<long long>( char_self.metabolism().sensitive_mod ) + mod;
    ccb::domains::character::set_sensitive_mod( char_self,  static_cast<int>( clamp( next, 0LL, 500LL ) ) );
}

int ccb::domains::character::get_sensitive_mod( const Character &char_self )
{
    return char_self.metabolism().sensitive_mod;
}

int ccb::domains::character::get_sensitive_mod_total( const Character &char_self )
{
    const double base = 100.0;

    // Stimulants raise equilibrium sensitivity, depressants lower it.
    double stim_effect = 25.0 * std::copysign( std::log( 1.0 + std::abs( char_self.metabolism().stim ) / 25.0 ),
        char_self.metabolism().stim );

    // Painkillers dull sensitivity, saturating at -15 around 200 pkill.
    double pkill_effect = -std::min( 15.0, 18.0 * std::log( 1.0 + char_self.get_painkiller() / 150.0 ) );

    // When both dull sensitivity, only half of the weaker effect stacks.
    if( stim_effect < 0 && pkill_effect < 0 ) {
        const double stronger = std::max( stim_effect, pkill_effect );
        const double weaker = std::min( stim_effect, pkill_effect );
        stim_effect = stronger;
        pkill_effect = weaker / 2;
    }

    // Sleep deprivation dulls sensitivity, saturating at -10.
    const double sleep_effect = -10.0 * std::min( 1.0, std::log( 1.0 + char_self.get_sleep_deprivation() /
        1000.0 ) / std::log( 21.0 ) );

    double total = char_self.metabolism().sensitive_mod + stim_effect + pkill_effect + sleep_effect;

    // Enchantment multipliers scale the deviation from baseline; additions apply after.
    total += ( total - base ) * char_self.enchantment_cache->get_value_multiply(
                 enchant_vals::mod::SENSITIVE_MOD );
    total += char_self.enchantment_cache->get_value_add( enchant_vals::mod::SENSITIVE_MOD );

    return clamp( static_cast<int>( std::round( total ) ), 0, 500 );
}

int Character::get_effective_focus() const
{
    int effective_focus = get_focus();
    effective_focus = enchantment_cache->modify_value( enchant_vals::mod::LEARNING_FOCUS,
        effective_focus );
    const options_manager *const opts = world() != nullptr ? world()->options() : nullptr;
    effective_focus *= 1.0 + ( 0.01f * ( get_int() -
                                         options_manager::get_option<int>( opts, "INT_BASED_LEARNING_BASE_VALUE" ) ) *
                               options_manager::get_option<int>( opts, "INT_BASED_LEARNING_FOCUS_ADJUSTMENT" ) );
    return std::max( effective_focus, 1 );
}

float ccb::domains::character::adjust_for_focus( const Character &char_self,  float amount )
{
    return amount * ( char_self.get_effective_focus() / 100.0f );
}


bool ccb::domains::character::has_unfulfilled_pyromania( const Character &char_self )
{
    return char_self.has_trait( trait_PYROMANIA ) && !char_self.has_morale( morale_pyromania_startfire );
}

void ccb::domains::character::fulfill_pyromania( Character &char_self,  int bonus, int max_bonus,
                                   const time_duration &duration, const time_duration &decay_start )
{
    char_self.add_morale( morale_pyromania_startfire, bonus, max_bonus, duration, decay_start );
    char_self.rem_morale( morale_pyromania_nofire );
}

void ccb::domains::character::fulfill_pyromania_msg( Character &char_self,  const std::string &message, int bonus, int max_bonus,
                                       const time_duration &duration, const time_duration &decay_start )
{
    char_self.add_msg_if_player( m_good, message );
    ccb::domains::character::fulfill_pyromania( char_self,  bonus, max_bonus, duration, decay_start );
}

void ccb::domains::character::fulfill_pyromania_msg_std( Character &char_self,  const std::string &target_name, int bonus, int max_bonus,
        const time_duration &duration, const time_duration &decay_start )
{
    if( target_name.empty() ) {
        ccb::domains::character::fulfill_pyromania_msg( char_self,  _( "You feel a surge of euphoria as flames burst out!" ), bonus, max_bonus,
                               duration, decay_start );
    } else {
        ccb::domains::character::fulfill_pyromania_msg( char_self,  string_format( _( "You feel a surge of euphoria as flame engulfs %s!" ),
                                              target_name ), bonus, max_bonus, duration, decay_start );
    }
}

bool ccb::domains::character::fulfill_pyromania_sees( Character &char_self,  const map &here, const Creature &target,
                                        int bonus, int max_bonus,
                                        const time_duration &duration, const time_duration &decay_start )
{
    if( char_self.sees( here, target ) ) {
        ccb::domains::character::fulfill_pyromania_msg_std( char_self,  target.get_name(), bonus, max_bonus, duration, decay_start );
        return true;
    }
    return false;
}

bool ccb::domains::character::fulfill_pyromania_sees( Character &char_self,  const map &here, const tripoint_bub_ms &target,
                                        const std::string &target_str, bool std_msg, int bonus, int max_bonus,
                                        const time_duration &duration, const time_duration &decay_start )
{
    if( char_self.sees( here, target ) ) {
        if( std_msg ) {
            ccb::domains::character::fulfill_pyromania_msg_std( char_self,  target_str, bonus, max_bonus, duration, decay_start );
        } else {
            ccb::domains::character::fulfill_pyromania_msg( char_self,  target_str, bonus, max_bonus, duration, decay_start );
        }
        return true;
    }
    return false;
}

bool ccb::domains::character::schizo_symptoms( const Character &char_self,  int chance )
{
    return char_self.has_trait( trait_SCHIZOPHRENIC ) &&
           !char_self.has_effect( effect_took_thorazine ) &&
           ccb::sim::random::chance( char_self.world(),  chance );
}
