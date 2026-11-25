#define MP_ENABLED

#include "game.h"

#include "combat_internal.h"

#include <coordinates.h>
#include <creature.h>
#include <enums.h>
#include <item_location.h>
#include <item_source.h>
#include <map_scale_constants.h>
#include <memory_fast.h>
#include <pimpl.h>
#include <safe_reference.h>
#include <type_id.h>
#include <algorithm>
#include <chrono>
#include <cmath>
#include <initializer_list>
#include <list>
#include <map>
#include <sstream>
#include <string>
#include <string_view>
#include <utility>

#include "action.h"
#include "activity_actor_definitions.h"
#include "advanced_inv.h"
#include "android_ui_mode.h" // IWYU pragma: keep
#include "auto_note.h"
#include "auto_pickup.h"
#include "avatar.h"
#include "avatar_action.h"
#include "bionics.h"
#include "bodygraph.h"
#include "bodypart.h"
#include "cached_options.h"
#include "calendar.h"
#include "catacharset.h"
#include "character.h"
#include "character_action_guard.h"
#include "character_attire.h"
#include "character_martial_arts.h"
#include "clzones.h"
#include "color.h"
#include "construction.h"
#include "core/ui_prompt_hook.h"
#include "creature_tracker.h"
#include "debug.h"
#include "debug_menu.h"
#include "diary.h"
#include "distraction_manager.h"
#include "do_turn.h"
#include "event.h"
#include "event_bus.h"
#include "faction.h"
#include "flag.h"
#include "game_constants.h"
#include "game_inventory.h"
#include "gamemode.h"
#include "grab.h"
#include "gun_mode.h"
#include "hauling.h"
#include "help.h"
#include "input_context.h"
#include "input_enums.h"
#include "input_popup.h"
#include "inventory_ui.h"
#include "item.h"
#include "itype.h"
#include "iuse.h"
#include "level_cache.h"
#include "live_view.h"
#include "magic.h"
#include "magic_enchantment.h"
#include "magic_type.h"
#include "map.h"
#include "map_iterator.h"
#include "mapdata.h"
#include "melee.h"
#include "mapsharing.h"
#include "math_parser_diag_value.h"
#include "mdarray.h"
#include "messages.h"
#include "monster.h"
#include "move_mode.h"
#include "mp_inventory_activity.h"
#include "mp_world_session.h"
#include "mtype.h"
#include "mutation.h"
#include "options.h"
#include "output.h"
#include "overmap_ui.h"
#include "panels.h"
#include "pathfinding.h"
#include "player_activity.h"
#include "ret_val.h"
#include "point.h"
#include "popup.h"
#include "profiling.h"
#include "radio_car_control.h"
#include "ranged.h"
#include "rng.h"
#include "safemode_ui.h"
#include "vehicle_control.h"
#include "vertical_movement.h"
#include "walking.h"
#include "sleep.h"
#include "sling.h"
#include "sounds.h"
#include "string_formatter.h"
#include "timed_event.h"
#include "translation.h"
#include "translations.h"
#include "ui_manager.h"
#include "uilist.h"
#include "uistate.h"
#include "units.h"
#include "value_ptr.h"
#include "veh_type.h"
#include "vehicle.h"
#include "vpart_position.h"
#include "weather.h"
#include "weather_type.h"
#include "worldfactory.h"

#include "mp_client_conn.h"
#include "mp_equipment.h"
#include "mp_gamestate.h"
#include "mp_melee.h"
#include "npc.h"

enum class direction : unsigned int;

static const efftype_id effect_alarm_clock( "alarm_clock" );
static const json_character_flag json_flag_ALARMCLOCK( "ALARMCLOCK" );
static const json_character_flag json_flag_BIONIC_SLEEP_FRIENDLY( "BIONIC_SLEEP_FRIENDLY" );
static const trait_id trait_HIBERNATE( "HIBERNATE" );

using ccb::internal::combat_split::resolve_headless_choice;

static int try_set_alarm()
{
    const bool already_set = get_player_character().has_effect( effect_alarm_clock );

    const std::string prompt_text = already_set ?
                                    _( "You already have an alarm set.  What do you want to do?" ) :
                                    _( "You have an alarm clock.  What do you want to do?" );
    const std::string keep_label = already_set ?
                                   _( "Keep the alarm and wait a while" ) :
                                   _( "Wait a while" );
    const std::string set_label = already_set ?
                                  _( "Change your alarm" ) :
                                  _( "Set an alarm for later" );

    if( ccb::core::has_active_ui_prompt_hook() ) {
        const std::vector<ccb::core::ui_prompt_option> options = {
            { 0, "wait", keep_label, true },
            { 1, "alarm", set_label, true },
        };
        return resolve_headless_choice(
                   ccb::core::try_headless_choose( "handle_action", prompt_text, options, true ),
                   options );
    }

    uilist as_m;
    as_m.text = prompt_text;
    as_m.entries.emplace_back( 0, true, 'w', keep_label );
    as_m.entries.emplace_back( 1, true, 'a', set_label );
    as_m.query();

    return as_m.ret;
}

namespace ccb::internal::combat_split
{

void action_wait()
{
    std::map<int, wait_selection> choices;
    Character &player_character = get_player_character();
    const character_action_guard lifetime( player_character );
    bool setting_alarm = false;
    map &here = get_map();
    const auto context = here.get_context_reference();
    const tripoint_abs_ms origin = player_character.pos_abs();

    if( !can_wait_here( player_character, here ) ) {
        const std::string msg = _( "You can't pass time while controlling a moving vehicle." );
        if( ccb::core::try_headless_notify_popup( "handle_action", msg ) ) {
            add_msg( m_info, "%s", msg );
        } else {
            popup( msg );
        }
        return;
    }

    if( player_character.has_alarm_clock() ) {
        int alarm_query = try_set_alarm();
        if( !lifetime || !context || alarm_query == UILIST_CANCEL ) {
            return;
        }
        setting_alarm = alarm_query == 1;
    }

    const bool has_watch = player_character.has_watch() || setting_alarm;

    struct wait_menu_entry {
        int retval;
        int hotkey;
        std::string id;
        std::string text;
    };
    std::vector<wait_menu_entry> menu_entries;

    const auto add_menu_item = [&]( int retval, int hotkey, const std::string &caption = "",
                                    time_duration duration = 0_turns,
    const std::string &target = "duration" ) {
        std::string text( caption );
        if( has_watch && ( duration > 0_turns || target == "cancel" ) ) {
            const std::string dur_str( to_string( duration ) );
            text += ( text.empty() ? dur_str : string_format( " (%s)", dur_str ) );
        }
        const std::string opt_id = target == "duration"
                                   ? string_format( "%s_%d", setting_alarm ? "alarm" : "wait", retval )
                                   : target;
        menu_entries.push_back( { retval, hotkey, opt_id, text } );
        choices.emplace( retval, wait_selection{ origin, target,
                target == "duration" ? duration : 0_turns, setting_alarm } );
    };

    if( setting_alarm ) {

        add_menu_item( 0, '0', "", 30_minutes );

        for( int i = 1; i <= 9; ++i ) {
            add_menu_item( i, '0' + i, "", i * 1_hours );
        }

    } else {
        if( player_character.get_stamina() < player_character.get_stamina_max() ) {
            add_menu_item( 14, 'w', _( "Wait until you catch your breath" ), 0_turns, "stamina" );
        }
        if( !wait_followers_activity_actor::get_absent_followers( player_character ).empty() ) {
            add_menu_item( 15, 'f', _( "Wait for followers to catch up" ), 0_turns, "followers" );
        }
        add_menu_item( 1, '1', !has_watch ? _( "Wait 20 heartbeats" ) : "", 20_seconds );
        add_menu_item( 2, '2', !has_watch ? _( "Wait 60 heartbeats" ) : "", 1_minutes );
        add_menu_item( 3, '3', !has_watch ? _( "Wait 300 heartbeats" ) : "", 5_minutes );
        add_menu_item( 4, '4', !has_watch ? _( "Wait 1800 heartbeats" ) : "", 30_minutes );

        if( has_watch ) {
            add_menu_item( 5, '5', "", 1_hours );
            add_menu_item( 6, '6', "", 2_hours );
            add_menu_item( 7, '7', "", 3_hours );
            add_menu_item( 8, '8', "", 6_hours );
        }
    }

    if( player_character.posz() >= 0 || has_watch ) {
        const auto add_time_of_day = [&]( int id, int key, const std::string & caption,
        const std::string & target ) {
            add_menu_item( id, key, caption, wait_time_until( target, calendar::turn ), target );
        };
        add_time_of_day( 9, 'd', setting_alarm ? _( "Set alarm for dawn" ) :
                         _( "Wait till daylight" ), "daylight" );
        add_time_of_day( 10, 'n', setting_alarm ? _( "Set alarm for noon" ) :
                         _( "Wait till noon" ), "noon" );
        add_time_of_day( 11, 'k', setting_alarm ? _( "Set alarm for dusk" ) :
                         _( "Wait till night" ), "night" );
        add_time_of_day( 12, 'm', setting_alarm ? _( "Set alarm for midnight" ) :
                         _( "Wait till midnight" ), "midnight" );
        if( setting_alarm ) {
            if( player_character.has_effect( effect_alarm_clock ) ) {
                add_menu_item( 13, 'x', _( "Cancel the currently set alarm." ), 0_turns, "cancel" );
            }
        } else {
            add_menu_item( 13, 'W', _( "Wait till weather changes" ), 0_turns, "weather" );
        }
    }

    // NOLINTNEXTLINE(cata-text-style): spaces required for concatenation
    std::string prompt_text = has_watch ? string_format( _( "It's %s now.  " ),
        to_string_time_of_day( calendar::turn ) ) : "";
    prompt_text += setting_alarm ? _( "Set alarm for when?" ) : _( "Wait for how long?" );

    int selected_ret = UILIST_CANCEL;
    if( ccb::core::has_active_ui_prompt_hook() ) {
        std::vector<ccb::core::ui_prompt_option> options;
        options.reserve( menu_entries.size() );
        for( const wait_menu_entry &entry : menu_entries ) {
            options.push_back( { entry.retval, entry.id, entry.text, true } );
        }
        selected_ret = resolve_headless_choice(
                           ccb::core::try_headless_choose( "handle_action", prompt_text, options, true ),
                           options );
    } else {
        uilist as_m;
        as_m.text = prompt_text;
        for( const wait_menu_entry &entry : menu_entries ) {
            as_m.addentry( entry.retval, true, entry.hotkey, entry.text );
        }
        as_m.query(); /* calculate key and window variables, generate window, and loop until we get a valid answer */
        selected_ret = as_m.ret;
    }

    const auto selected = choices.find( selected_ret );
    if( !lifetime || !context || selected == choices.end() ) {
        return;
    }
    if( cata_mp::is_client_mode() ) {
        cata_mp::client_start_wait( selected->second );
    } else {
        start_wait( player_character, here, selected->second, activity_execution::local );
    }
}

void action_sleep()
{
    avatar &player_character = get_avatar();
    map &here = get_map();
    const character_action_guard lifetime( player_character );
    const auto context = here.get_context_reference();
    const auto allowed = can_start_sleep( player_character, here );
    if( !allowed.success() ) {
        if( !allowed.str().empty() ) {
            add_msg( m_info, allowed.str() );
        }
        return;
    }
    const bool client = cata_mp::is_client_mode();
    sleep_selection choice;
    choice.origin = player_character.pos_abs();

    const bool can_save_before_sleep = client || g->get_moves_since_last_save();

    // List all active items, bionics or mutations so player can deactivate them
    std::vector<std::string> active;
    for( item_location &it : player_character.all_items_loc() ) {
        if( it->has_flag( flag_LITCIG ) || ( it->active && it->ammo_sufficient( &player_character ) &&
                                             it->is_tool() && !it->has_flag( flag_SLEEP_IGNORE ) ) ) {
            active.push_back( it->tname() );
        }
    }
    for( int i = 0; i < player_character.num_bionics(); i++ ) {
        const bionic &bio = player_character.bionic_at_index( i );
        if( !bio.powered ) {
            continue;
        }

        // some bionics
        // bio_alarm is useful for waking up during sleeping
        if( bio.info().has_flag( json_flag_BIONIC_SLEEP_FRIENDLY ) ) {
            continue;
        }

        const bionic_data &info = bio.info();
        if( info.power_over_time > 0_kJ ) {
            active.push_back( info.name.translated() );
        }
    }
    for( auto &mut : player_character.get_functioning_mutations() ) {
        const mutation_branch &mdata = mut.obj();
        if( mdata.cost > 0 && player_character.has_active_mutation( mut ) ) {
            active.push_back( player_character.mutation_name( mut ) );
        }
    }

    // ask for deactivation
    std::stringstream data;
    if( !active.empty() ) {
        data << _( "You may want to extinguish or turn off:" ) << std::endl;
        for( auto &a : active ) {
            data << "<color_red>" << a << "</color>" << std::endl;
        }
    }

    std::optional<uilist> as_m;
    int sleep_ret = UILIST_CANCEL;
    if( ccb::core::has_active_ui_prompt_hook() ) {
        const std::string prompt_title = data.str().empty()
                                         ? _( "Are you sure you want to sleep?" )
                                         : string_format( "%s\n%s", _( "Are you sure you want to sleep?" ), data.str() );
        const std::vector<ccb::core::ui_prompt_option> options = {
            { 0, "yes", _( "Yes." ), true },
            { 1, "yes_and_save", _( "Yes, and save game before sleeping." ), can_save_before_sleep },
            { 2, "no", _( "No." ), true },
        };
        sleep_ret = resolve_headless_choice(
                        ccb::core::try_headless_choose( "handle_action", prompt_title, options, true ),
                        options );
    } else {
        as_m.emplace();
        as_m->title = _( "Are you sure you want to sleep?" );
        // (Y)es/(S)ave before sleeping/(N)o
        as_m->entries.emplace_back( 0, true,
                                    get_option<bool>( "FORCE_CAPITAL_YN" ) ? 'Y' : 'y',
                                    _( "Yes." ) );
        as_m->entries.emplace_back( 1, can_save_before_sleep,
                                    get_option<bool>( "FORCE_CAPITAL_YN" ) ? 'S' : 's',
                                    _( "Yes, and save game before sleeping." ) );
        as_m->entries.emplace_back( 2, true,
                                    get_option<bool>( "FORCE_CAPITAL_YN" ) ? 'N' : 'n',
                                    _( "No." ) );

        if( !active.empty() ) {
            as_m->selected = 2;
            as_m->text = data.str();
        }

        /* Calculate key and window variables, generate window,
           and loop until we get a valid answer. */
        as_m->query();
        sleep_ret = as_m->ret;
    }

    if( !lifetime || !context || sleep_ret == 2 || sleep_ret < 0 ) {
        return;
    }
    choice.save_before_sleep = sleep_ret == 1;
    if( sleep_uses_private_property( player_character, here ) ) {
        const std::string warning = g->local_faction_action_warning( player_character, true );
        if( !warning.empty() ) {
            const std::optional<bool> ans = ccb::core::try_headless_confirm_yn(
                                                "handle_action", warning );
            if( ( ans ? !*ans : !player_character.query_yn( warning ) ) || !lifetime || !context ) {
                return;
            }
            choice.allow_faction_offense = true;
        }
    }

    std::string deaf_text;
    if( player_character.is_deaf() && !player_character.has_flag( json_flag_ALARMCLOCK ) ) {
        deaf_text = _( "<color_c_red> (DEAF!)</color>" );
    }
    if( player_character.has_alarm_clock() ) {
        /* Ask player whether they want to set an alarm. */
        bool can_hibernate = player_character.get_hunger() < -60 &&
                             player_character.has_active_mutation( trait_HIBERNATE );

        std::string alarm_text = can_hibernate ?
                                 _( "You're engorged to hibernate.  The alarm would only attract attention.  "
           "Set an alarm anyway?" ) :
                                 _( "You have an alarm clock.  Set an alarm?" );
        alarm_text += deaf_text;

        int alarm_ret = UILIST_CANCEL;
        if( ccb::core::has_active_ui_prompt_hook() ) {
            std::vector<ccb::core::ui_prompt_option> options;
            options.reserve( 8 );
            options.push_back( { 0, "no_alarm", _( "No, don't set an alarm." ), true } );
            for( int i = 3; i <= 9; ++i ) {
                options.push_back( {
                    i,
                    string_format( "alarm_%d", i ),
                    string_format( _( "Set alarm to wake up in %i hours." ), i ) + deaf_text,
                    true
                } );
            }
            alarm_ret = resolve_headless_choice(
                            ccb::core::try_headless_choose( "handle_action", alarm_text, options, true ),
                            options );
        } else {
            if( !as_m ) {
                as_m.emplace();
            } else {
                as_m->reset();
            }
            as_m->text = alarm_text;

            as_m->entries.emplace_back( 0, true,
                                        get_option<bool>( "FORCE_CAPITAL_YN" ) ? 'N' : 'n',
                                        _( "No, don't set an alarm." ) );

            for( int i = 3; i <= 9; ++i ) {
                as_m->entries.emplace_back( i, true, '0' + i,
                                            string_format( _( "Set alarm to wake up in %i hours." ), i ) + deaf_text );
            }

            as_m->query();
            alarm_ret = as_m->ret;
        }
        if( !lifetime || !context || alarm_ret < 0 ) {
            return;
        }
        choice.alarm_hours = alarm_ret;
    }

    if( client ) {
        cata_mp::client_start_sleep( choice );
    } else {
        start_sleep( player_character, here, choice, activity_execution::local );
    }
}

} // namespace ccb::internal::combat_split
