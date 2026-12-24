
#include "domains/combat/combat_internal.h"
#include "game.h"
#include "legacy_frontends/legacy_world_globals.h"

#include "domains/systems/coordinates.h"
#include "domains/creatures/creature.h"
#include "domains/systems/enums.h"
#include "domains/items/item_location.h"
#include "domains/items/item_source.h"
#include "domains/map/map_scale_constants.h"
#include "domains/systems/memory_fast.h"
#include "domains/character/pimpl.h"
#include "domains/systems/safe_reference.h"
#include "domains/systems/type_id.h"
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

#include "domains/game/action.h"
#include "activities/actor_defs_wait_service.h"
#include "core/android_ui_mode.h" // IWYU pragma: keep
#include "domains/systems/auto_note.h"
#include "domains/items/auto_pickup.h"
#include "avatar.h"
#include "domains/character/avatar_action.h"
#include "domains/character/bionics.h"
#include "domains/character/bodygraph.h"
#include "domains/character/bodypart.h"
#include "domains/systems/cached_options.h"
#include "domains/systems/calendar.h"
#include "domains/systems/catacharset.h"
#include "domains/character/character_action_guard.h"
#include "domains/character/character_attire.h"
#include "domains/character/character_martial_arts.h"
#include "domains/map/clzones.h"
#include "domains/systems/color.h"
#include "domains/crafting/construction.h"
#include "domains/creatures/creature_tracker.h"
#include "domains/systems/debug.h"
#include "domains/character/diary.h"
#include "domains/systems/distraction_manager.h"
#include "domains/game/do_turn.h"
#include "domains/systems/event.h"
#include "domains/systems/event_bus.h"
#include "domains/npc/faction.h"
#include "domains/items/flag.h"
#include "domains/systems/game_constants.h"
#include "domains/items/game_inventory.h"
#include "domains/game/gamemode.h"
#include "domains/movement/grab.h"
#include "domains/items/gun_mode.h"
#include "domains/items/hauling.h"
#include "domains/systems/help.h"
#include "domains/systems/input_enums.h"
#include "domains/items/itype.h"
#include "domains/iuse/iuse.h"
#include "sim/prompts/combat_prompt_port.h"
#include "legacy_frontends/legacy_world_globals.h"
#include "domains/map/level_cache.h"
#include "domains/systems/magic.h"
#include "domains/systems/magic_enchantment.h"
#include "domains/systems/magic_type.h"
#include "domains/map/map_iterator.h"
#include "domains/map/mapdata.h"
#include "domains/combat/melee.h"
#include "domains/map/mapsharing.h"
#include "domains/systems/math_parser_diag_value.h"
#include "domains/systems/mdarray.h"
#include "domains/systems/messages.h"
#include "domains/movement/move_mode.h"
#include "session/multiplayer/mp_inventory_activity.h"
#include "session/multiplayer/mp_world_session.h"
#include "domains/creatures/mtype.h"
#include "domains/character/mutation.h"
#include "domains/systems/options.h"
#include "legacy_frontends/output.h"
#include "domains/worldgen/overmap_ui.h"
#include "domains/map/pathfinding.h"
#include "activities/player_activity.h"
#include "domains/systems/ret_val.h"
#include "domains/map/point.h"
#include "domains/systems/profiling.h"
#include "domains/vehicles/radio_car_control.h"
#include "domains/combat/ranged.h"
#include "domains/systems/rng.h"
#include "domains/systems/safemode_ui.h"
#include "domains/vehicles/vehicle_control.h"
#include "domains/movement/vertical_movement.h"
#include "domains/movement/walking.h"
#include "domains/character/sleep.h"
#include "domains/combat/sling.h"
#include "domains/systems/sounds.h"
#include "domains/systems/string_formatter.h"
#include "domains/systems/timed_event.h"
#include "domains/systems/translation.h"
#include "domains/systems/translations.h"
#include "legacy_frontends/uistate.h"
#include "domains/systems/units.h"
#include "domains/systems/value_ptr.h"
#include "domains/vehicles/veh_type.h"
#include "domains/vehicles/vpart_position.h"
#include "domains/worldgen/weather.h"
#include "domains/worldgen/weather_type.h"
#include "domains/game/worldfactory.h"

#include "session/multiplayer/mp_client_conn.h"
#include "session/multiplayer/mp_equipment.h"
#include "session/multiplayer/mp_gamestate.h"
#include "session/multiplayer/mp_melee.h"
#include "domains/character/char_bionics_ops.h"
#include "domains/character/char_progression_social_ops.h"
#include "domains/items/item_firearm_ops.h"
#include "domains/character/char_inventory_ops.h"
#include "domains/map/map.h"

enum class direction : unsigned int;

static const efftype_id effect_alarm_clock( "alarm_clock" );
static const json_character_flag json_flag_ALARMCLOCK( "ALARMCLOCK" );
static const json_character_flag json_flag_BIONIC_SLEEP_FRIENDLY( "BIONIC_SLEEP_FRIENDLY" );
static const trait_id trait_HIBERNATE( "HIBERNATE" );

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

    const std::vector<ccb::sim::prompts::PromptMenuOption> options = {
        { 0, "wait", keep_label, true, 'w' },
        { 1, "alarm", set_label, true, 'a' },
    };
    ccb::sim::prompts::PromptMenuConfig cfg;
    cfg.text = prompt_text;
    cfg.allow_cancel = true;
    return ccb::sim::prompts::choose_combat_menu( "handle_action", cfg, options );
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
        ccb::sim::prompts::notify_combat_popup(
            "handle_action", _( "You can't pass time while controlling a moving vehicle." ) );
        return;
    }

    if( ccb::domains::character::has_alarm_clock( player_character ) ) {
        int alarm_query = try_set_alarm();
        if( !lifetime || !context ||
            alarm_query == ccb::sim::prompts::PROMPT_CANCEL ) {
            return;
        }
        setting_alarm = alarm_query == 1;
    }

    const bool has_watch = ccb::domains::character::has_watch( player_character ) || setting_alarm;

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

    std::vector<ccb::sim::prompts::PromptMenuOption> options;
    options.reserve( menu_entries.size() );
    for( const wait_menu_entry &entry : menu_entries ) {
        options.emplace_back( entry.retval, entry.id, entry.text, true, entry.hotkey );
    }
    ccb::sim::prompts::PromptMenuConfig cfg;
    cfg.text = prompt_text;
    cfg.allow_cancel = true;
    const int selected_ret = ccb::sim::prompts::choose_combat_menu(
                                 "handle_action", cfg, options );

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
        if( it->has_flag( flag_LITCIG ) || ( it->active &&
                                             ccb::domains::items::ammo_sufficient( *( it ),  &player_character ) &&
                                             it->is_tool() && !it->has_flag( flag_SLEEP_IGNORE ) ) ) {
            active.push_back( it->tname() );
        }
    }
    for( int i = 0; i < player_character.num_bionics(); i++ ) {
        const bionic &bio = ccb::domains::character::bionic_at_index( player_character,  i );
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
    for( auto &mut : ccb::domains::character::get_functioning_mutations( player_character ) ) {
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

    const bool force_yn = get_option<bool>( "FORCE_CAPITAL_YN" );
    const std::vector<ccb::sim::prompts::PromptMenuOption> sleep_options = {
        { 0, "yes", _( "Yes." ), true, force_yn ? 'Y' : 'y' },
        { 1, "yes_and_save", _( "Yes, and save game before sleeping." ), can_save_before_sleep, force_yn ? 'S' : 's' },
        { 2, "no", _( "No." ), true, force_yn ? 'N' : 'n' },
    };
    ccb::sim::prompts::PromptMenuConfig sleep_cfg;
    sleep_cfg.title = _( "Are you sure you want to sleep?" );
    sleep_cfg.allow_cancel = true;
    if( !active.empty() ) {
        sleep_cfg.initial_selected = 2;
        sleep_cfg.text = data.str();
    }
    const int sleep_ret = ccb::sim::prompts::choose_combat_menu(
                              "handle_action", sleep_cfg, sleep_options );

    if( !lifetime || !context || sleep_ret == 2 || sleep_ret < 0 ) {
        return;
    }
    choice.save_before_sleep = sleep_ret == 1;
    if( sleep_uses_private_property( player_character, here ) ) {
        const std::string warning = g->local_faction_action_warning( player_character, true );
        if( !warning.empty() ) {
            if( !ccb::sim::prompts::confirm_combat_yn( "handle_action", warning ) ||
                !lifetime || !context ) {
                return;
            }
            choice.allow_faction_offense = true;
        }
    }

    std::string deaf_text;
    if( player_character.is_deaf() && !player_character.has_flag( json_flag_ALARMCLOCK ) ) {
        deaf_text = _( "<color_c_red> (DEAF!)</color>" );
    }
    if( ccb::domains::character::has_alarm_clock( player_character ) ) {
        /* Ask player whether they want to set an alarm. */
        bool can_hibernate = player_character.get_hunger() < -60 &&
                             player_character.has_active_mutation( trait_HIBERNATE );

        std::string alarm_text = can_hibernate ?
                                 _( "You're engorged to hibernate.  The alarm would only attract attention.  "
                                    "Set an alarm anyway?" ) :
                                 _( "You have an alarm clock.  Set an alarm?" );
        alarm_text += deaf_text;

        std::vector<ccb::sim::prompts::PromptMenuOption> alarm_options;
        alarm_options.reserve( 8 );
        alarm_options.emplace_back( 0, "no_alarm", _( "No, don't set an alarm." ), true,
                                    force_yn ? 'N' : 'n' );
        for( int i = 3; i <= 9; ++i ) {
            alarm_options.emplace_back(
                i,
                string_format( "alarm_%d", i ),
                string_format( _( "Set alarm to wake up in %i hours." ), i ) + deaf_text,
                true,
                '0' + i
            );
        }
        ccb::sim::prompts::PromptMenuConfig alarm_cfg;
        alarm_cfg.text = alarm_text;
        alarm_cfg.allow_cancel = true;
        const int alarm_ret = ccb::sim::prompts::choose_combat_menu(
                                  "handle_action", alarm_cfg, alarm_options );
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
