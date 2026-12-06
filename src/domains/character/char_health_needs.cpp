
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
#include "sim/world/world_runtime.h"
#include "domains/character/character_attire.h"
#include "domains/character/character_action_guard.h"
#include "domains/systems/color.h"
#include "domains/systems/coordinates.h"
#include "domains/creatures/creature.h"
#include "domains/combat/damage.h"
#include "domains/systems/debug.h"
#include "domains/character/disease.h"
#include "domains/game/world_ops.h"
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
#include "domains/character/char_movement_ops.h"


static const activity_id ACT_TREE_COMMUNION( "ACT_TREE_COMMUNION" );
static const activity_id ACT_TRY_SLEEP( "ACT_TRY_SLEEP" );
static const efftype_id effect_adrenaline( "adrenaline" );
static const efftype_id effect_disrupted_sleep( "disrupted_sleep" );
static const efftype_id effect_drunk( "drunk" );
static const efftype_id effect_jetinjector( "jetinjector" );
static const efftype_id effect_lack_sleep( "lack_sleep" );
static const efftype_id effect_lying_down( "lying_down" );
static const efftype_id effect_melatonin( "melatonin" );
static const efftype_id effect_melatonin_sleep( "melatonin_sleep" );
static const efftype_id effect_sleep( "sleep" );
static const json_character_flag json_flag_CANNOT_SLEEP( "CANNOT_SLEEP" );
static const json_character_flag json_flag_PAIN_IMMUNE( "PAIN_IMMUNE" );
static const json_character_flag json_flag_STOP_SLEEP_DEPRIVATION( "STOP_SLEEP_DEPRIVATION" );
static const trait_id trait_CHLOROMORPH( "CHLOROMORPH" );
static const trait_id trait_DEBUG_LS( "DEBUG_LS" );
static const trait_id trait_HIBERNATE( "HIBERNATE" );
static const trait_id trait_NPC_STASIS( "NPC_STASIS" );
static const trait_id trait_ROOTS2( "ROOTS2" );
static const trait_id trait_ROOTS3( "ROOTS3" );
static const trait_id trait_TRANSPIRATION( "TRANSPIRATION" );
static const trait_id trait_UNDINE_SLEEP_WATER( "UNDINE_SLEEP_WATER" );
static const trait_id trait_WATERSLEEP( "WATERSLEEP" );

bool ccb::domains::character::needs_food( const Character &char_self )
{
    return !( char_self.respects_npc_needs_option() &&
              options_manager::get_option<bool>( char_self.world() != nullptr ? char_self.world()->options() : nullptr,
                      "NO_NPC_FOOD" ) );
}



namespace
{

void apply_asleep_needs_recovery( Character &char_self, effect &sleep, const needs_rates &rates,
                                  int rate_multiplier )
{
    if( rates.recovery > 0.0f ) {
        int recovered = roll_remainder( char_self.world(),  rates.recovery * rate_multiplier );
        const bool melatonin_sleep = char_self.get_effect_dur( effect_melatonin_sleep ) > 0_turns &&
                                     calendar::now( char_self.world() ) - sleep.get_start_time() < 30_minutes;
        if( char_self.get_sleepiness() - recovered < 0 && !melatonin_sleep ) {
            // Should be wake up, but that could prevent some retroactive regeneration
            sleep.set_duration( 1_turns );
            char_self.mod_sleepiness( -25 );
        } else {
            if( char_self.has_effect( effect_disrupted_sleep ) ) {
                if( recovered > 0 ) {
                    recovered = static_cast<int>( recovered * 0.5f );
                }
            }
            // REDUCE SLEEPINESS
            // A full night's sleep should always leave it at or close to 0, because even if
            // you slept badly, you can't just immediately knock out for 8 more hours when you wake up.
            float sleepiness_multiplier = 1.0f;
            // rest_modifier is for sleep deprivation.
            float rest_modifier = 1.0f;
            const int comfort = ccb::domains::character::get_comfort_at( char_self,
                                char_self.pos_bub() ).comfort;
            if( comfort >= comfort_data::COMFORT_VERY_COMFORTABLE ) {
                rest_modifier *= 3;
                if( ccb::sim::random::chance( char_self.world(),  8 ) ) {
                    sleepiness_multiplier += 0.75f;
                }
            } else if( comfort >= comfort_data::COMFORT_COMFORTABLE ) {
                rest_modifier *= 2.5;
                if( ccb::sim::random::chance( char_self.world(),  16 ) ) {
                    sleepiness_multiplier += 0.75f;
                }
            } else if( comfort >= comfort_data::COMFORT_SLIGHTLY_COMFORTABLE ) {
                rest_modifier *= 2;
                if( ccb::sim::random::chance( char_self.world(),  32 ) ) {
                    sleepiness_multiplier += 0.75f;
                }
            }
            const float comfort_bonus = comfort <= 10 ? comfort * 0.025f
                                        : 0.25f + 0.125f * std::log1p( ( static_cast<float>( comfort ) - 10.0f ) / 5.0f );
            sleepiness_multiplier += std::min( 1.0f, comfort_bonus );
            if( comfort >= 5 ) {
                const float deprivation_bonus = comfort <= 35 ? ( comfort - 5 ) * 0.025f
                                                : 0.75f + 0.125f * std::log1p( ( static_cast<float>( comfort ) - 35.0f ) / 5.0f );
                rest_modifier += std::min( 1.5f, deprivation_bonus );
            }
            int current_sleepiness = char_self.get_sleepiness();
            if( current_sleepiness >= sleepiness_levels::TIRED ) {
                if( current_sleepiness >= sleepiness_levels::EXHAUSTED ) {
                    sleepiness_multiplier += 8.0f;
                } else if( current_sleepiness >= sleepiness_levels::DEAD_TIRED ) {
                    sleepiness_multiplier += 4.0f;
                } else {
                    sleepiness_multiplier += 1.0f;
                }
            }
            int sleepiness_recovered = roll_remainder( char_self.world(),  recovered * sleepiness_multiplier );
            char_self.mod_sleepiness( -sleepiness_recovered );

            // REDUCE SLEEP DEPRIVATION
            // Sleep deprivation represents our sleep hygiene. This is more heavily affected by sleep
            // conditions, and we should not expect it to be nearly zero after a full night's sleep
            // if we did not sleep well or we are not sleeping consistently.

            if( char_self.has_flag( json_flag_STOP_SLEEP_DEPRIVATION ) ) {
                rest_modifier *= 3.0f;
            }
            // Melatonin supplements also add a flat bonus to recovery speed.
            if( char_self.has_effect( effect_melatonin ) ) {
                rest_modifier += 1;
            }

            // If we're just tired, we'll get a decent boost to our sleep quality.
            // The opposite is true for very tired characters.
            if( char_self.get_sleepiness() < sleepiness_levels::DEAD_TIRED ) {
                rest_modifier += 2;
            } else if( char_self.get_sleepiness() >= sleepiness_levels::EXHAUSTED ) {
                rest_modifier = ( rest_modifier > 2 ) ? rest_modifier - 2 : 1;
            }

            // Recovered is multiplied by 2 as well, since we spend 1/3 of the day sleeping
            char_self.mod_sleep_deprivation( -roll_remainder( char_self.world(),
                                             rest_modifier * ( recovered * 2 ) ) );
        }
    }
    if( calendar::once_every( char_self.world(), 10_minutes ) &&
        ( char_self.has_trait( trait_WATERSLEEP ) || char_self.has_trait( trait_UNDINE_SLEEP_WATER ) ) ) {
        char_self.mod_sleepiness( -3 ); // Fish sleep less in water
    }
}

void check_overdose_and_starvation_extremes( Character &char_self )
{
    // Check if we've overdosed... in any deadly way.
    if( char_self.get_stim() > 250 ) {
        char_self.add_msg_player_or_npc( m_bad,
                                         _( "You have a sudden heart attack!" ),
                                         _( "<npcname> has a sudden heart attack!" ) );
        if( char_self.world() != nullptr && char_self.world()->events() != nullptr ) {
            char_self.world()->events()->send<event_type::dies_from_drug_overdose>( char_self.getID(),
                    efftype_id() );
        }
        char_self.set_part_hp_cur( body_part_torso, 0 );
    } else if( char_self.get_stim() < -200 || char_self.get_painkiller() > 240 ) {
        char_self.add_msg_player_or_npc( m_bad,
                                         _( "Your breathing stops completely." ),
                                         _( "<npcname>'s breathing stops completely." ) );
        if( char_self.world() != nullptr && char_self.world()->events() != nullptr ) {
            char_self.world()->events()->send<event_type::dies_from_drug_overdose>( char_self.getID(),
                    efftype_id() );
        }
        char_self.set_part_hp_cur( body_part_torso, 0 );
    } else if( char_self.has_effect( effect_jetinjector ) &&
               char_self.get_effect_dur( effect_jetinjector ) > 40_minutes ) {
        if( !char_self.has_flag( json_flag_PAIN_IMMUNE ) ) {
            char_self.add_msg_player_or_npc( m_bad,
                                             _( "Your heart spasms painfully and stops." ),
                                             _( "<npcname>'s heart spasms painfully and stops." ) );
        } else {
            char_self.add_msg_player_or_npc( _( "Your heart spasms and stops." ),
                                             _( "<npcname>'s heart spasms and stops." ) );
        }
        if( char_self.world() != nullptr && char_self.world()->events() != nullptr ) {
            char_self.world()->events()->send<event_type::dies_from_drug_overdose>( char_self.getID(),
                    effect_jetinjector );
        }
        char_self.set_part_hp_cur( body_part_torso, 0 );
    } else if( char_self.get_effect_dur( effect_adrenaline ) > 50_minutes ) {
        char_self.add_msg_player_or_npc( m_bad,
                                         _( "Your heart spasms and stops." ),
                                         _( "<npcname>'s heart spasms and stops." ) );
        if( char_self.world() != nullptr && char_self.world()->events() != nullptr ) {
            char_self.world()->events()->send<event_type::dies_from_drug_overdose>( char_self.getID(),
                    effect_adrenaline );
        }
        char_self.set_part_hp_cur( body_part_torso, 0 );
    } else if( char_self.get_effect_int( effect_drunk ) > 4 ) {
        char_self.add_msg_player_or_npc( m_bad,
                                         _( "Your breathing slows down to a stop." ),
                                         _( "<npcname>'s breathing slows down to a stop." ) );
        if( char_self.world() != nullptr && char_self.world()->events() != nullptr ) {
            char_self.world()->events()->send<event_type::dies_from_drug_overdose>( char_self.getID(),
                    effect_drunk );
        }
        char_self.set_part_hp_cur( body_part_torso, 0 );
    }

    // check if we've starved
    if( ccb::domains::character::needs_food( char_self ) ) {
        if( char_self.get_stored_kcal() <= 0 ) {
            char_self.add_msg_if_player( m_bad, _( "You have starved to death." ) );
            if( char_self.world() != nullptr && char_self.world()->events() != nullptr ) {
                char_self.world()->events()->send<event_type::dies_of_starvation>( char_self.getID() );
            }
            char_self.set_part_hp_cur( body_part_torso, 0 );
        } else if( calendar::once_every( char_self.world(), 12_hours ) ) {
            std::string category;
            if( char_self.metabolism().stomach.contains() <=
                char_self.metabolism().stomach.capacity( char_self ) / 4 ) {
                if( char_self.get_kcal_percent() < 0.1f ) {
                    category = "starving";
                } else if( char_self.get_kcal_percent() < 0.25f ) {
                    category = "emaciated";
                } else if( char_self.get_kcal_percent() < 0.5f ) {
                    category = "malnutrition";
                } else if( char_self.get_kcal_percent() < 0.8f ) {
                    category = "low_cal";
                }
            } else {
                if( char_self.get_kcal_percent() < 0.1f ) {
                    category = "empty_starving";
                } else if( char_self.get_kcal_percent() < 0.25f ) {
                    category = "empty_emaciated";
                } else if( char_self.get_kcal_percent() < 0.5f ) {
                    category = "empty_malnutrition";
                } else if( char_self.get_kcal_percent() < 0.8f ) {
                    category = "empty_low_cal";
                }
            }
            if( !category.empty() ) {
                const translation message = SNIPPET.random_from_category( category,
                                            char_self.world() ).value_or( translation() );
                char_self.add_msg_if_player( m_warning, message );
            }
        }
    }

    // Check if we're dying of thirst
    if( ccb::domains::character::needs_food( char_self ) && char_self.get_thirst() >= 600 &&
        ( char_self.metabolism().stomach.get_water() == 0_ml ||
          char_self.metabolism().guts.get_water() == 0_ml ) ) {
        if( char_self.get_thirst() >= 1200 ) {
            char_self.add_msg_if_player( m_bad, _( "You have died of dehydration." ) );
            if( char_self.world() != nullptr && char_self.world()->events() != nullptr ) {
                char_self.world()->events()->send<event_type::dies_of_thirst>( char_self.getID() );
            }
            char_self.set_part_hp_cur( body_part_torso, 0 );
        } else if( char_self.get_thirst() >= 1000 &&
                   calendar::once_every( char_self.world(), 30_minutes ) ) {
            char_self.add_msg_if_player( m_warning, _( "Even your eyes feel dry…" ) );
        } else if( char_self.get_thirst() >= 800 &&
                   calendar::once_every( char_self.world(), 30_minutes ) ) {
            char_self.add_msg_if_player( m_warning, _( "You are THIRSTY!" ) );
        } else if( calendar::once_every( char_self.world(), 30_minutes ) ) {
            char_self.add_msg_if_player( m_warning, _( "Your mouth feels so dry…" ) );
        }
    }
}

void check_sleep_deprivation_extremes( Character &char_self )
{
    // Sleep deprivation kicks in if lack of sleep is avoided with stimulants or otherwise for long periods of time
    int sleep_deprivation = char_self.get_sleep_deprivation();
    float sleep_deprivation_pct = sleep_deprivation / static_cast<float>( SLEEP_DEPRIVATION_MASSIVE );

    if( sleep_deprivation < SLEEP_DEPRIVATION_HARMLESS || char_self.in_sleep_state() ||
        !calendar::once_every( char_self.world(), 60_minutes ) ) {
        return;
    }

    if( sleep_deprivation < SLEEP_DEPRIVATION_MINOR ) {
        char_self.add_msg_if_player( m_warning,
                                     _( "Your mind feels tired.  It's been a while since you've slept well." ) );
        char_self.mod_sleepiness( 1 );
    } else if( sleep_deprivation < SLEEP_DEPRIVATION_SERIOUS ) {
        char_self.add_msg_if_player( m_bad,
                                     _( "Your mind feels foggy from a lack of good sleep, and your eyes keep trying to close against your will." ) );
        char_self.mod_sleepiness( 5 );

        if( ccb::sim::random::chance( char_self.world(),  10 ) ) {
            char_self.mod_daily_health( -1, -10 );
        }
    } else if( sleep_deprivation < SLEEP_DEPRIVATION_MAJOR ) {
        char_self.add_msg_if_player( m_bad,
                                     _( "Your mind feels weary, and you dread every wakeful minute that passes.  You crave sleep, and feel like you're about to collapse." ) );
        char_self.mod_sleepiness( 10 );

        if( ccb::sim::random::chance( char_self.world(),  5 ) ) {
            char_self.mod_daily_health( -2, -10 );
        }
    } else if( sleep_deprivation < SLEEP_DEPRIVATION_MASSIVE ) {
        char_self.add_msg_if_player( m_bad,
                                     _( "You haven't slept decently for so long that your whole body is screaming for mercy.  It's a miracle that you're still awake, but it feels more like a curse now." ) );
        char_self.mod_sleepiness( 40 );

        char_self.mod_daily_health( -5, -10 );
    }
    // else you pass out for 20 hours, guaranteed

    // Microsleeps are slightly worse if you're sleep deprived, but not by much. (chance: 1 in (75 + get_int()) at lethal sleep deprivation)
    // Note: these can coexist with sleepiness-related microsleeps
    /** @EFFECT_INT slightly decreases occurrence of short naps when sleep deprived */
    if( ccb::sim::random::chance( char_self.world(),
                                  static_cast<int>( sleep_deprivation_pct * 75 ) + char_self.get_int() ) &&
        !char_self.has_flag( json_flag_CANNOT_SLEEP ) ) {
        char_self.fall_asleep( 30_seconds );
    }

    // Stimulants can be used to stay awake a while longer, but after a while you'll just collapse.
    bool can_pass_out = ( ( char_self.get_stim() < 30 && sleep_deprivation >= SLEEP_DEPRIVATION_MINOR ) ||
                          sleep_deprivation >= SLEEP_DEPRIVATION_MAJOR ) &&
                        !char_self.has_flag( json_flag_CANNOT_SLEEP );

    if( can_pass_out && calendar::once_every( char_self.world(), 10_minutes ) ) {
        /** @EFFECT_PER slightly increases resilience against passing out from sleep deprivation */
        if( ccb::sim::random::chance( char_self.world(),
                                      static_cast<int>( ( 1 - sleep_deprivation_pct ) * 100 ) + char_self.get_per() ) ||
            sleep_deprivation >= SLEEP_DEPRIVATION_MASSIVE ) {
            char_self.add_msg_player_or_npc( m_bad,
                                             _( "Your body collapses due to sleep deprivation, your neglected fatigue rushing back all at once, and you pass out on the spot." ),
                                             _( "<npcname> collapses to the ground from exhaustion." ) );
            if( char_self.get_sleepiness() < sleepiness_levels::EXHAUSTED ) {
                char_self.set_sleepiness( sleepiness_levels::EXHAUSTED );
            }

            if( sleep_deprivation >= SLEEP_DEPRIVATION_MAJOR ) {
                char_self.fall_asleep( 20_hours );
            } else if( sleep_deprivation >= SLEEP_DEPRIVATION_SERIOUS ) {
                char_self.fall_asleep( 16_hours );
            } else {
                char_self.fall_asleep( 12_hours );
            }
        }
    }
}

} // namespace

void ccb::domains::character::update_needs( Character &char_self,  int rate_multiplier )
{
    // Stasis NPCs don't accumulate any needs.
    if( char_self.has_trait( trait_NPC_STASIS ) ) {
        return;
    }
    const int current_stim = char_self.get_stim();
    // Hunger, thirst, & sleepiness up every 5 minutes
    effect &sleep = char_self.get_effect( effect_sleep );
    // No food/thirst/sleepiness clock at all
    const bool debug_ls = char_self.has_trait( trait_DEBUG_LS );
    // No food/thirst, capped sleepiness clock (only up to tired)
    const bool asleep = !sleep.is_null();
    const bool lying = asleep || char_self.has_effect( effect_lying_down ) ||
                       char_self.mind().activity.id() == ACT_TRY_SLEEP;

    needs_rates rates = ccb::domains::character::calc_needs_rates( char_self );

    const bool wasnt_sleepinessd = char_self.get_sleepiness() <= sleepiness_levels::DEAD_TIRED;
    // NO_NPC_FOOD disables hunger, thirst, and sleep/fatigue for NPCs.
    if( !ccb::domains::character::needs_food( char_self ) ) {
        char_self.set_sleepiness( 0 );
        char_self.set_sleep_deprivation( 0 );
        if( asleep ) {
            char_self.remove_effect( effect_sleep );
        }
        char_self.remove_effect( effect_lying_down );
        if( char_self.mind().activity.id() == ACT_TRY_SLEEP ) {
            char_self.mind().activity.set_to_null();
        }
    } else if( char_self.get_sleepiness() < 1050 && !asleep && !debug_ls ) {
        if( rates.sleepiness > 0.0f ) {
            int sleepiness_roll = roll_remainder( char_self.world(),  rates.sleepiness * rate_multiplier );
            char_self.mod_sleepiness( sleepiness_roll );

            // Synaptic regen bionic stops SD while awake and boosts it while sleeping
            if( !char_self.has_flag( json_flag_STOP_SLEEP_DEPRIVATION ) ) {
                // sleepiness_roll should be around 1 - so the counter increases by 1 every minute on average,
                // but characters who need less sleep will also get less sleep deprived, and vice-versa.

                // Note: Since needs are updated in 5-minute increments, we have to multiply the roll again by
                // 5. If rate_multiplier is > 1, sleepiness_roll will be higher and this will work out.
                const float sleepiness_modifier = char_self.enchantment_cache->modify_value(
                                                      enchant_vals::mod::SLEEPINESS, 1.0f );
                const float deprivation_modifier = 1.0f - std::clamp(
                                                       ( 1.0f - sleepiness_modifier ) * 0.25f, 0.0f, 0.25f );
                char_self.mod_sleep_deprivation( roll_remainder( char_self.world(),
                                                 sleepiness_roll * 5 * deprivation_modifier ) );
            }
        }
    } else if( asleep ) {
        apply_asleep_needs_recovery( char_self, sleep, rates, rate_multiplier );
    }

    if( !char_self.respects_npc_needs_option() && wasnt_sleepinessd &&
        char_self.get_sleepiness() > sleepiness_levels::DEAD_TIRED && !lying ) {
        if( !char_self.mind().activity ) {
            char_self.add_msg_if_player( m_warning, _( "You're feeling tired.  %s to lie down for sleep." ),
                                         press_x( ACTION_SLEEP ) );
        } else if( char_self.world() != nullptr && char_self.world()->primary_character() == &char_self ) {
            ccb::domains::game::cancel_activity_query( *char_self.world(), _( "You're feeling tired." ) );
        }
    }
    if( current_stim < 0 ) {
        char_self.set_stim( std::min( current_stim + rate_multiplier, 0 ) );
    } else if( current_stim > 0 ) {
        char_self.set_stim( std::max( current_stim - rate_multiplier, 0 ) );
    }

    if( char_self.get_painkiller() > 0 ) {
        char_self.mod_painkiller( -std::min( char_self.get_painkiller(), rate_multiplier ) );
    }

    if( ccb::domains::character::get_bp_effect_mod( char_self ) > 0 ) {
        ccb::domains::character::modify_bp_effect_mod( char_self,
                -std::min( ccb::domains::character::get_bp_effect_mod( char_self ), rate_multiplier ) );
    } else if( ccb::domains::character::get_bp_effect_mod( char_self ) < 0 ) {
        ccb::domains::character::modify_bp_effect_mod( char_self,
                std::min( -ccb::domains::character::get_bp_effect_mod( char_self ), rate_multiplier ) );
    }

    if( ccb::domains::character::get_heartrate_effect_mod( char_self ) > 0 ) {
        ccb::domains::character::modify_heartrate_effect_mod( char_self,
                -std::min( ccb::domains::character::get_heartrate_effect_mod( char_self ), rate_multiplier ) );
    } else if( ccb::domains::character::get_heartrate_effect_mod( char_self ) < 0 ) {
        ccb::domains::character::modify_heartrate_effect_mod( char_self,
                std::min( -ccb::domains::character::get_heartrate_effect_mod( char_self ), rate_multiplier ) );
    }

    if( ccb::domains::character::get_respiration_effect_mod( char_self ) > 0 ) {
        ccb::domains::character::modify_respiration_effect_mod( char_self,
                -std::min( ccb::domains::character::get_respiration_effect_mod( char_self ), rate_multiplier ) );
    } else if( ccb::domains::character::get_respiration_effect_mod( char_self ) < 0 ) {
        ccb::domains::character::modify_respiration_effect_mod( char_self,
                std::min( -ccb::domains::character::get_respiration_effect_mod( char_self ), rate_multiplier ) );
    }
}

needs_rates ccb::domains::character::calc_needs_rates( const Character &char_self )
{
    const effect &sleep = char_self.get_effect( effect_sleep );
    const bool asleep = !sleep.is_null();

    needs_rates rates;
    rates.hunger = ccb::domains::character::metabolic_rate( char_self );

    rates.kcal = ccb::domains::character::get_bmr( char_self );

    add_msg_debug_if( char_self.world() != nullptr && char_self.world()->primary_character() == &char_self,
                      debugmode::DF_CHAR_CALORIES, "Metabolic rate: %.2f", rates.hunger );

    static const std::string player_thirst_rate( "PLAYER_THIRST_RATE" );
    rates.thirst = options_manager::get_option<float>( char_self.world() != nullptr ?
        char_self.world()->options() : nullptr, player_thirst_rate );

    static const std::string player_sleepiness_rate( "PLAYER_SLEEPINESS_RATE" );
    rates.sleepiness = options_manager::get_option<float>( char_self.world() != nullptr ?
        char_self.world()->options() : nullptr, player_sleepiness_rate );

    if( asleep ) {
        ccb::domains::character::calc_sleep_recovery_rate( char_self,  rates );
    } else {
        rates.recovery = 0;
    }

    if( char_self.has_activity( ACT_TREE_COMMUNION ) ) {
        // Much of the body's needs are taken care of by the trees.
        // Hair Roots don't provide any bodily needs.
        if( char_self.has_trait( trait_ROOTS2 ) || char_self.has_trait( trait_ROOTS3 ) || char_self.has_trait( trait_CHLOROMORPH ) ) {
            rates.hunger *= 0.5f;
            rates.thirst *= 0.5f;
            rates.sleepiness *= 0.5f;
        }
    }

    if( char_self.has_trait( trait_TRANSPIRATION ) && char_self.world() != nullptr &&
        char_self.world()->weather() != nullptr ) {
        // Transpiration, the act of moving nutrients with evaporating water, can take a very heavy toll on your thirst when it's really hot.
        rates.thirst *= ( ( units::to_fahrenheit( char_self.world()->weather()->get_temperature(
            char_self.pos_bub() ) ) - 32.5f ) / 40.0f );
    }

    rates.hunger = char_self.enchantment_cache->modify_value( enchant_vals::mod::HUNGER, rates.hunger );
    rates.sleepiness = char_self.enchantment_cache->modify_value( enchant_vals::mod::SLEEPINESS,
        rates.sleepiness );
    rates.thirst = char_self.enchantment_cache->modify_value( enchant_vals::mod::THIRST, rates.thirst );

    return rates;
}

void ccb::domains::character::calc_sleep_recovery_rate( const Character &char_self,  needs_rates &rates )
{
    const effect &sleep = char_self.get_effect( effect_sleep );
    rates.recovery = char_self.enchantment_cache->modify_value( enchant_vals::mod::SLEEPINESS_REGEN, 1 );

    // -5% sleep recovery rate for every main part below cold
    float temp_mod = 0.0f;
    for( const bodypart_id &bp : char_self.get_all_body_parts( get_body_part_flags::only_main ) ) {
        if( char_self.get_part_temp_cur( bp ) <= BODYTEMP_COLD ) {
            temp_mod -= 0.05f;
        }
    }
    rates.recovery += temp_mod;

    if( !ccb::domains::character::is_hibernating( char_self ) ) {
        // Hunger and thirst advance more slowly while we sleep. This is the standard rate.
        rates.hunger *= 0.5f;
        rates.thirst *= 0.5f;
        const int intense = sleep.is_null() ? 0 : sleep.get_intensity();
        // Accelerated recovery capped to 2x over 2 hours
        // After 16 hours of activity, equal to 7.25 hours of rest
        const int accelerated_recovery_chance = 24 - intense + 1;
        const float accelerated_recovery_rate = 1.0f / accelerated_recovery_chance;
        rates.recovery += accelerated_recovery_rate;
    } else {
        // Hunger and thirst advance *much* more slowly whilst we hibernate.
        rates.hunger *= ( 2.0f / 7.0f );
        rates.thirst *= ( 2.0f / 7.0f );
    }
    rates.recovery -= static_cast<float>( char_self.get_perceived_pain() ) / 60;
}

void ccb::domains::character::check_needs_extremes( Character &char_self )
{
    check_overdose_and_starvation_extremes( char_self );

    // Check if we're falling asleep, unless we're sleeping
    if( char_self.get_sleepiness() >= sleepiness_levels::EXHAUSTED + 25 &&
        !char_self.in_sleep_state() ) {
        if( char_self.get_sleepiness() >= sleepiness_levels::MASSIVE_SLEEPINESS &&
            !char_self.has_flag( json_flag_CANNOT_SLEEP ) ) {
            char_self.add_msg_if_player( m_bad, _( "Survivor sleep now." ) );
            if( char_self.world() != nullptr && char_self.world()->events() != nullptr ) {
                char_self.world()->events()->send<event_type::falls_asleep_from_exhaustion>( char_self.getID() );
            }
            char_self.mod_sleepiness( -10 );
            char_self.fall_asleep();
        } else if( char_self.get_sleepiness() >= 800 &&
                   calendar::once_every( char_self.world(), 30_minutes ) ) {
            char_self.add_msg_if_player( m_warning, _( "Anywhere would be a good place to sleep…" ) );
        } else if( calendar::once_every( char_self.world(), 30_minutes ) ) {
            char_self.add_msg_if_player( m_warning, _( "You feel like you haven't slept in days." ) );
        }
    }

    // Even if we're not Exhausted, we really should be feeling lack/sleep earlier
    // Penalties start at Dead Tired and go from there
    if( char_self.get_sleepiness() >= sleepiness_levels::DEAD_TIRED && !char_self.in_sleep_state() ) {
        if( char_self.get_sleepiness() >= 700 ) {
            if( calendar::once_every( char_self.world(), 30_minutes ) ) {
                char_self.add_msg_if_player( m_warning, _( "You're too physically tired to stop yawning." ) );
                char_self.add_effect( effect_lack_sleep, 30_minutes + 1_turns );
            }
            /** @EFFECT_INT slightly decreases occurrence of short naps when dead tired */
            if( ccb::sim::random::chance( char_self.world(),  50 + char_self.get_int() ) ) {
                // Rivet's idea: look out for microsleeps!
                char_self.fall_asleep( 30_seconds );
            }
        } else if( char_self.get_sleepiness() >= sleepiness_levels::EXHAUSTED ) {
            if( calendar::once_every( char_self.world(), 30_minutes ) ) {
                char_self.add_msg_if_player( m_warning, _( "How much longer until bedtime?" ) );
                char_self.add_effect( effect_lack_sleep, 30_minutes + 1_turns );
            }
            /** @EFFECT_INT slightly decreases occurrence of short naps when exhausted */
            if( ccb::sim::random::chance( char_self.world(),  100 + char_self.get_int() ) &&
                !char_self.has_flag( json_flag_CANNOT_SLEEP ) ) {
                char_self.fall_asleep( 30_seconds );
            }
        } else if( char_self.get_sleepiness() >= sleepiness_levels::DEAD_TIRED &&
                   calendar::once_every( char_self.world(), 30_minutes ) ) {
            char_self.add_msg_if_player( m_warning, _( "*yawn* You should really get some sleep." ) );
            char_self.add_effect( effect_lack_sleep, 30_minutes + 1_turns );
        }
    }

    check_sleep_deprivation_extremes( char_self );
}



bool ccb::domains::character::is_hibernating( const Character &char_self )
{
    // Hibernating only kicks in whilst Engorged; separate tracking for hunger/thirst here
    // as a safety catch.  One test subject managed to get two Colds during hibernation;
    // since those add sleepiness and dry out the character, the subject went for the full 10 days plus
    // a little, and came out of it well into Parched.  Hibernating shouldn't endanger your
    // life like that--but since there's much less fluid reserve than food reserve,
    // simply using the same numbers won't work.
    return char_self.has_effect( effect_sleep ) && char_self.get_kcal_percent() > 0.8f &&
           char_self.get_thirst() <= 80 && char_self.has_active_mutation( trait_HIBERNATE );
}



int Character::thirst_speed_penalty( int thirst )
{
    // We die at 1200 thirst
    // Start by dropping speed really fast, but then level it off a bit
    static const std::vector<std::pair<float, float>> thirst_thresholds = {{
            std::make_pair( 40.0f, 0.0f ),
            std::make_pair( 300.0f, -25.0f ),
            std::make_pair( 600.0f, -50.0f ),
            std::make_pair( 1200.0f, -75.0f )
        }
    };
    return static_cast<int>( multi_lerp( thirst_thresholds, thirst ) );
}
