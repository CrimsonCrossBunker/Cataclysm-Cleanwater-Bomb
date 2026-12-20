#include "game.h" // IWYU pragma: associated
#include "domains/game/sim_world.h"
#include "domains/character/player_session_state.h"
#include "domains/combat/combat_internal.h"

#include "domains/systems/coordinates.h"
#include "domains/creatures/creature.h"
#include "domains/systems/enums.h"
#include "domains/map/map_scale_constants.h"
#include "domains/systems/memory_fast.h"
#include "domains/character/pimpl.h"
#include <algorithm>
#include <chrono>
#include <list>
#include <map>
#include <optional>
#include <random>
#include <string>
#include <utility>

#include "domains/game/action.h"
#include "core/android_ui_mode.h" // IWYU pragma: keep
#include "avatar.h"
#include "domains/character/avatar_action.h"
#include "domains/systems/cached_options.h"
#include "domains/systems/calendar.h"
#include "domains/systems/catacharset.h"
#include "domains/systems/color.h"
#include "domains/creatures/creature_tracker.h"
#include "domains/systems/debug.h"
#include "domains/game/do_turn.h"
#include "domains/game/world_ops.h"
#include "domains/systems/game_constants.h"
#include "domains/items/game_inventory.h"
#include "legacy_frontends/menus/game_ui.h"
#include "domains/game/gamemode.h"
#include "domains/items/gunmod_ui.h"
#include "legacy_frontends/input/input_context.h"
#include "domains/systems/input_enums.h"
#include "legacy_frontends/frontend_lifecycle.h"
#include "legacy_frontends/menus/choice_spec_ui.h"
#include "legacy_frontends/tileset_bridge.h"
#include "sim/world/world_runtime.h"
#include "domains/map/level_cache.h"
#include "legacy_frontends/game_windows.h"
#include "legacy_frontends/menus/live_view.h"
#include "legacy_frontends/legacy_world_globals.h"
#include "domains/systems/magic.h"
#include "domains/map/map.h"
#include "domains/systems/messages.h"
#include "domains/systems/options.h"
#include "legacy_frontends/output.h"
#include "activities/player_activity.h"
#include "domains/map/point.h"
#include "domains/systems/profiling.h"
#include "domains/systems/string_formatter.h"
#include "domains/systems/translations.h"
#include "legacy_frontends/uistate.h"
#include "domains/worldgen/weather.h"
#include "domains/worldgen/weather_type.h"
#include "sim/prompts/vehicle_map_prompt_port.h"
#include "sim/prompts/gameplay_bridge_port.h"
#include "sim/prompts/gameplay_prompt_port.h"
#include "sim/session/sim_ui_marshal_port.h"
#include "sim/session/viewport_presentation_port.h"

#if defined(TILES)
    #include "legacy_frontends/sdl/frame_profiler.h"
    #include "legacy_frontends/sdl/sdl_gamepad.h"
#endif

#define MP_ENABLED
#include "session/multiplayer/mp_client_conn.h"
#include "session/multiplayer/mp_gamestate.h"
#include "session/multiplayer/mp_world_session.h"
#include "domains/character/char_movement_ops.h"
#include "domains/map/map_vision_ops.h"

#if defined(__ANDROID__)
    #include <jni.h>

    #include "legacy_frontends/menus/android_native_ui.h"
    #include "legacy_frontends/sdl/sdl_wrappers.h"
#endif

#include "legacy_frontends/turn_timing.h"

#define dbg(x) DebugLog((x),D_GAME) << __FILE__ << ":" << __LINE__ << ": "

namespace
{

using ccb::legacy_frontends::scoped_sim_turn_phase;

bool is_hot_sim_only_action( const action_id act ) noexcept
{
    switch( act ) {
        case ACTION_MOVE_FORTH:
        case ACTION_MOVE_FORTH_RIGHT:
        case ACTION_MOVE_RIGHT:
        case ACTION_MOVE_BACK_RIGHT:
        case ACTION_MOVE_BACK:
        case ACTION_MOVE_BACK_LEFT:
        case ACTION_MOVE_LEFT:
        case ACTION_MOVE_FORTH_LEFT:
        case ACTION_MOVE_DOWN:
        case ACTION_MOVE_UP:
        case ACTION_PAUSE:
        case ACTION_TIMEOUT:
        case ACTION_QUICKSAVE:
        case ACTION_CYCLE_MOVE:
        case ACTION_CYCLE_MOVE_REVERSE:
        case ACTION_RESET_MOVE:
        case ACTION_TOGGLE_RUN:
        case ACTION_TOGGLE_CROUCH:
        case ACTION_TOGGLE_PRONE:
        case ACTION_TOGGLE_AUTO_TRAVEL_MODE:
            return true;
        default:
            return false;
    }
}

} // namespace

#if defined(__ANDROID__)
extern std::map<std::string, std::list<input_event>> quick_shortcuts_map;
extern bool add_best_key_for_action_to_quick_shortcuts( action_id action,
        const std::string &category, bool back );
extern bool add_key_to_quick_shortcuts( int key, const std::string &category, bool back );
#endif

static void log_unknown_command( input_context &ctxt )
{
    const input_event &&evt = ctxt.get_raw_input();
    if( evt.type == input_event_t::mouse &&
        evt.get_first_input() == static_cast<int>( MouseInput::RightButtonPressed ) ) {
        // Right-click actions trigger on MouseInput::RightButtonReleased via SEC_SELECT;
        // suppress the unbound press event so every right-click doesn't warn about it.
        return;
    }
    if( !evt.sequence.empty() ) {
        const int ch = evt.get_first_input();
        if( !get_option<bool>( "NO_UNKNOWN_COMMAND_MSG" ) ) {
            std::string msg = string_format( _( "Unknown command: \"%s\" (%ld)" ), evt.long_description(), ch );
            if( const std::optional<std::string> hint =
                    press_x_if_bound( ACTION_KEYBINDINGS ) ) {
                msg = string_format( "%s\n%s", msg,
                                     string_format( _( "%s at any time to see and edit keybindings relevant to "
                                                       "the current context." ),
                                                    *hint ) );
            }
            add_msg( m_info, msg );
        }
    }
}

static bool handle_pending_world_or_menu_turn( game &g_inst, avatar &player_character,
        action_id &act, input_context &ctxt, std::string &action )
{
    flush_pending_world_ui_requests_to_uistate( g_inst.runtime() );
    if( g_inst.runtime().activity_choices().has_pending_choice() ) {
        if( std::optional<ccb::protocol::ChoiceSpec> spec =
                g_inst.runtime().activity_choices().take_pending_choice() ) {
            g_inst.runtime().activity_choices().push_answer(
                ccb::legacy_frontends::menus::present_choice_spec( *spec ) );
        }
        return false;
    }
    if( cata_mp::is_client_mode() && player_character.is_auto_moving() &&
        ( cata_mp::is_client_waiting_for_ack() || player_character.get_moves() <= 0 ||
          g_inst.multiplayer_session().client_inventory_activity.active ) ) {
        ::handle_key_blocking_activity();
        return false;
    }
    if( player_character.has_destination() ) {
        ::handle_key_blocking_activity();
        if( !player_character.has_destination() ) {
            return false;
        }
        act = ccb::domains::character::get_next_auto_move_direction( player_character );
#ifdef MP_ENABLED
        if( cata_mp::is_client_mode() ) {
            cata_mp::mp_log( std::string( "[cdda-mp] HA-AUTOMOVE: dest=on next=" ) +
                             action_ident( act ) );
        }
#endif
        if( act == ACTION_NULL ) {
            add_msg( m_info, _( "Auto-move canceled" ) );
            ccb::domains::character::abort_automove( player_character );
            return false;
        }
        return true;
    }
    if( player_character.has_destination_activity() ) {
        ccb::domains::character::start_destination_activity( player_character );
        return false;
    }
    if( uistate.open_menu ) {
        std::optional<std::function<void()>> open_menu_tmp = std::nullopt;
        std::swap( uistate.open_menu, open_menu_tmp );
        open_menu_tmp.value()();
        flush_pending_world_ui_requests_to_uistate( g_inst.runtime() );
        if( uistate.reopen_consume_menu ) {
            uistate.reopen_consume_menu = false;
            item_location consume_loc = game_menus::inv::consume(
                                            uistate.consume_uistate.consume_menu_comestype );
            ccb::legacy_frontends::menus::run_with_interactive_choices( g_inst.runtime(), [&]() {
                avatar_action::eat_or_use( player_character, consume_loc );
            } );
        }
        return false;
    }
    if( uistate.reopen_consume_menu ) {
        uistate.reopen_consume_menu = false;
        item_location consume_loc = game_menus::inv::consume(
                                        uistate.consume_uistate.consume_menu_comestype );
        ccb::legacy_frontends::menus::run_with_interactive_choices( g_inst.runtime(), [&]() {
            avatar_action::eat_or_use( player_character, consume_loc );
        } );
        return false;
    }
    if( uistate.reopen_gunmod_loc ) {
        item_location gun_loc = std::move( uistate.reopen_gunmod_loc );
        const bool wait_flag = uistate.reopen_gunmod_wait;
        uistate.reopen_gunmod_loc = item_location::nowhere;
        uistate.reopen_gunmod_wait = false;
        gunmod_ui::show( player_character, gun_loc, wait_flag );
        return false;
    }
    if( player_character.is_auto_moving() ) {
        ccb::domains::character::abort_automove( player_character );
    }
    ctxt = g_inst.get_player_input( action );
    return true;
}

static bool resolve_menu_and_mouse_action( game &g_inst, map &here, avatar &player_character,
        input_context &ctxt, action_id &act, std::optional<tripoint_bub_ms> &mouse_target,
        const std::string &action )
{
    act = look_up_action( action );
    if( act == ACTION_KEYBINDINGS ) {
        return false;
    }
    if( act == ACTION_MAIN_MENU ) {
        if( g_inst.sim_world().uquit == QUIT_WATCH ) {
            return false;
        }
        ccb::domains::character::clear_destination( player_character );
        g_inst.destination_preview.clear();
#ifdef MP_ENABLED
        cata_mp::mp_log( "[cdda-mp] MAIN-MENU: enter" );
#endif
        act = ccb::sim::prompts::handle_main_menu_ui();
#ifdef MP_ENABLED
        cata_mp::mp_log( "[cdda-mp] MAIN-MENU: exit, act=" + std::to_string( static_cast<int>( act ) ) );
#endif
        if( act == ACTION_NULL ) {
            return false;
        }
#ifdef MP_ENABLED
        if( cata_mp::is_hosting() && player_character.get_moves() <= 0 &&
            !ccb::internal::combat_split::is_host_ui_action( act ) ) {
            add_msg( m_info, _( "Waiting for partner — can't do that yet." ) );
            return false;
        }
#endif
    }

#if defined(TILES)
    if( gamepad::is_active() ) {
        const gamepad::direction dir = gamepad::get_left_stick_direction();
        if( dir != gamepad::direction::NONE &&
            ( act == ACTION_INTERACT || act == ACTION_SMASH || act == ACTION_GRAB ||
              act == ACTION_PEEK || act == ACTION_UNLOAD_CONTAINER || act == ACTION_DIR_DROP ||
              act == ACTION_EXAMINE || act == ACTION_EXAMINE_AND_PICKUP ||
              act == ACTION_PICKUP || act == ACTION_PICKUP_ALL || act == ACTION_CONTROL_VEHICLE ) ) {
            const tripoint offset = gamepad::direction_to_offset( dir );
            mouse_target = player_character.pos_bub() + tripoint_rel_ms( offset.x, offset.y, 0 );
        }
    }
#endif

    if( act == ACTION_ACTIONMENU ) {
        if( g_inst.sim_world().uquit == QUIT_WATCH ) {
            return false;
        }
        ccb::domains::character::clear_destination( player_character );
        g_inst.destination_preview.clear();
        act = ccb::sim::prompts::handle_action_menu_ui( here );
        if( act == ACTION_NULL ) {
            return false;
        }
#if defined(__ANDROID__)
        if( get_option<bool>( "ANDROID_ACTIONMENU_AUTOADD" ) && ctxt.get_category() == "DEFAULTMODE" ) {
            add_best_key_for_action_to_quick_shortcuts( act, ctxt.get_category(), false );
        }
#endif
    }

    if( act == ACTION_INTERACT ) {
        if( !mouse_target ) {
            mouse_target = player_character.pos_bub();
        }
        act = ccb::sim::prompts::handle_interact_menu_ui(
                  here, { mouse_target->x(), mouse_target->y(), mouse_target->z() } );
        if( act == ACTION_NULL ) {
            return false;
        }
    }

    if( act == ACTION_KEYBINDINGS ) {
        ccb::domains::character::clear_destination( player_character );
        g_inst.destination_preview.clear();
        act = ctxt.display_menu( true );
        if( act == ACTION_NULL ) {
            return false;
        }
    }
    if( can_action_change_worldstate( act ) ) {
        g_inst.runtime().increment_user_action_counter();
    }
    if( act == ACTION_CLICK_AND_DRAG ) {
        return false;
    }

    const bool veh_ctrl = ccb::internal::combat_split::has_vehicle_control( player_character );
    if( act == ACTION_SELECT || act == ACTION_SEC_SELECT ) {
        if( veh_ctrl || player_character.is_dead_state() ) {
            return false;
        }
        const std::optional<tripoint_bub_ms> mouse_pos =
            ccb::legacy_frontends::menus::get_terrain_mouse_coordinates(
                g_inst, ctxt, g_inst.ter_view_p.raw().xy(), true );
        if( !mouse_pos || !player_character.sees( here, *mouse_pos ) ) {
            return false;
        }
        mouse_target = mouse_pos;
        if( act == ACTION_SELECT ) {
            return g_inst.try_get_left_click_action( act, *mouse_target );
        }
        return g_inst.try_get_right_click_action( act, *mouse_target );
    }
    if( act != ACTION_TIMEOUT ) {
        ccb::domains::character::clear_destination( player_character );
        g_inst.destination_preview.clear();
    }
    return true;
}

bool game::handle_action()
{
    map &here = get_map();

    std::string action;
    input_context ctxt;
    action_id act = ACTION_NULL;
    ccb::internal::combat_split::user_turn current_turn( &runtime() );
    avatar &player_character = sim_world().u;
    if( !ccb::sim::session::marshal_to_ui_if_on_sim( [&]() {
        return handle_pending_world_or_menu_turn( *this, player_character, act, ctxt, action );
    } ) ) {
        return false;
    }

    if( cata_mp::is_client_mode() && sim_world().uquit != QUIT_NO ) {
        return false;
    }

#ifdef MP_ENABLED
    if( cata_mp::is_client_mode() && action != "TIMEOUT" ) {
        cata_mp::mp_log( "[cdda-mp] HA-ACTION: action=\"" + action +
                         "\" moves=" + std::to_string( player_character.get_moves() ) );
    }
#endif

    // Remove asynchronous animations if any action taken before the input timeout
    // Otherwise repeated input can cause animations to accumulate as the timeout is never reached
    if( !ccb::sim::session::on_sim_thread() ) {
        void_async_anim_curses();
        if( ccb::legacy_frontends::is_tileset_build_enabled() ) {
            ccb::legacy_frontends::void_tileset_async_anim_bridge();
        } else {
            // Curses does not redraw itself so do it here
            invalidate_main_ui_adaptor();
        }
    } else if( ccb::legacy_frontends::is_tileset_build_enabled() ) {
        ccb::sim::session::void_tileset_async_anim();
    }

    std::optional<tripoint_bub_ms> mouse_target;
    if( sim_world().uquit == QUIT_WATCH && action == "QUIT" ) {
        ccb::domains::game::finalize_avatar_quit( runtime(), QUIT_DIED, false );
        return false;
    }

    if( act == ACTION_NULL ) {
        const action_id peeked = look_up_action( action );
        if( ccb::sim::session::on_sim_thread() && is_hot_sim_only_action( peeked ) ) {
            act = peeked;
            if( can_action_change_worldstate( act ) ) {
                runtime().increment_user_action_counter();
            }
            if( act != ACTION_TIMEOUT ) {
                ccb::domains::character::clear_destination( player_character );
                destination_preview.clear();
            }
        } else if( !ccb::sim::session::marshal_to_ui_if_on_sim( [&]() {
            return resolve_menu_and_mouse_action( *this, here, player_character, ctxt, act,
                                                  mouse_target, action );
        } ) ) {
            return false;
        }
    }

    if( act == ACTION_NULL ) {
        ccb::sim::session::marshal_to_ui_if_on_sim( [&]() {
            log_unknown_command( ctxt );
        } );
        return false;
    }

    // Start after input and action resolution so idle waiting is not action work.
    // Some commands can still open interactive menus during execution.
    CATA_PROFILE_SCOPE_NAMED( "game.action_execute" );
    CATA_PROFILE_TEXT( action.data(), action.size() );
    CATA_PROFILE_PLOT( "game.action_id", static_cast<int64_t>( act ) );
    scoped_sim_turn_phase prof_action( runtime() );

    // This has no action unless we're in a special game mode.
    sim_world().gamemode->pre_action( act, &runtime() );

    const int before_action_moves = player_character.get_moves();

    // These actions are allowed while deathcam is active. Registered in game::get_player_input
    if( sim_world().uquit == QUIT_WATCH || !player_character.is_dead_state() ) {
        ccb::internal::combat_split::do_deathcam_action( act, player_character );
    }

    // actions allowed only while alive
    if( !player_character.is_dead_state() ) {
        const bool ok = is_hot_sim_only_action( act )
                        ? do_regular_action( act, player_character, mouse_target )
                        : ccb::sim::session::marshal_to_ui_if_on_sim( [&]() {
                              return do_regular_action( act, player_character, mouse_target );
                          } );
        if( !ok ) {
            return false;
        }
    }
    const bool alive_after = ccb::domains::game::finalize_avatar_action_turn(
        runtime(), act, before_action_moves,
        act != ACTION_TIMEOUT ? current_turn.moves_elapsed() : 0 );
    dbg( D_INFO ) << string_format( "%s: [%d] %d - %d = %d", action_ident( act ),
                                    to_turn<int>( calendar::turn ), before_action_moves,
                                    ccb::domains::character::movecounter( player_character ),
                                    player_character.get_moves() );
    return alive_after;
}
