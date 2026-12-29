#include "game.h" // IWYU pragma: associated
#include "domains/game/sim_world.h"
#include "legacy_frontends/input/pending_teleport.h"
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
#include <cstdlib>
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
#include "domains/savegame/async_save_writer.h"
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
#include "legacy_frontends/input/input_subtile.h"
#include "domains/systems/input_enums.h"
#include "legacy_frontends/frontend_lifecycle.h"
#include "legacy_frontends/menus/choice_spec_ui.h"
#include "legacy_frontends/menus/ui_manager.h"
#include "legacy_frontends/tileset_bridge.h"
#include "legacy_frontends/ui_prompt_hook.h"
#include "session/dev_bridge.h"
#include "session/input_replay.h"
#include "sim/world/world_runtime.h"
#include "domains/map/level_cache.h"
#include "legacy_frontends/game_windows.h"
#include "legacy_frontends/menus/live_view.h"
#include "legacy_frontends/legacy_world_globals.h"
#include "domains/systems/magic.h"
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
    #include "legacy_frontends/sdl/sdltiles_android_async.h"
#endif

#define MP_ENABLED
#include "session/multiplayer/mp_client_conn.h"
#include "session/multiplayer/mp_gamestate.h"
#include "session/multiplayer/mp_world_session.h"
#include "domains/character/char_movement_ops.h"
#include "domains/map/map.h"
#include "domains/map/map_vision_ops.h"

#if defined(__ANDROID__)
    #include <jni.h>

    #include "legacy_frontends/menus/android_native_ui.h"
    #include "legacy_frontends/sdl/sdl_wrappers.h"
#endif

#include "legacy_frontends/turn_timing.h"

#define dbg(x) DebugLog((x),D_GAME) << __FILE__ << ":" << __LINE__ << ": "

static void log_unknown_command( input_context &ctxt );
static bool resolve_menu_and_mouse_action( game &g_inst, map &here, avatar &player_character,
        input_context &ctxt, action_id &act, std::optional<tripoint_bub_ms> &mouse_target,
        const std::string &action );

namespace
{
using ccb::legacy_frontends::scoped_sim_turn_phase;

struct scoped_ui_input_context {
    std::optional<input_context> value;
    ~scoped_ui_input_context() {
        reset();
    }
    void reset() {
        if( value.has_value() ) {
            ccb::sim::session::marshal_to_ui_if_on_sim( [this]() {
                value.reset();
            } );
        }
    }
};

input_event decode_queued_gameplay_input( const ccb::sim::session::QueuedGameplayInput &q )
{
    input_event evt;
    evt.type = static_cast<input_event_t>( q.event_type );
    if( q.modifiers_mask & 1U ) {
        evt.modifiers.emplace( keymod_t::ctrl );
    }
    if( q.modifiers_mask & 2U ) {
        evt.modifiers.emplace( keymod_t::alt );
    }
    if( q.modifiers_mask & 4U ) {
        evt.modifiers.emplace( keymod_t::shift );
    }
    evt.sequence = q.sequence;
    evt.mouse_pos = point( q.mouse_x, q.mouse_y );
    evt.text = q.text;
    return evt;
}

bool can_use_async_top_level_input( game &g_inst, const avatar &player_character )
{
    if( !ccb::sim::session::on_sim_thread() ||
        !ccb::legacy_frontends::is_tileset_render_active() ||
        test_mode || g_inst.sim_world().is_looking ||
        g_inst.sim_world().uquit != QUIT_NO ||
        input_replay::is_replaying() || input_replay::is_recording() ||
        ccb::core::has_active_ui_prompt_hook() ) {
        return false;
    }
#ifdef MP_ENABLED
    if( cata_mp::is_client_mode() || cata_mp::is_host_mode() ||
        cata_mp::is_session_active( g_inst.multiplayer_session() ) ) {
        return false;
    }
#endif
    flush_pending_world_ui_requests_to_uistate( g_inst.runtime() );
    if( g_inst.runtime().activity_choices().has_pending_choice() ||
        player_character.has_destination() ||
        ccb::domains::character::has_destination_activity( player_character ) ||
        uistate.open_menu ||
        uistate.reopen_consume_menu ||
        uistate.reopen_gunmod_loc ) {
        return false;
    }
    return true;
}

bool handle_android_top_level_sentinel(
    game &g_inst, avatar &player_character, map &here,
    const ccb::sim::session::QueuedGameplayInput &out_item )
{
    if( out_item.action == "__ANDROID_QUICKSAVE__" ) {
        if( g_inst.sim_world().uquit == QUIT_NO ) {
            g_inst.quicksave( true );
        }
        return true;
    }
    if( out_item.action.rfind( "__ANDROID_SET_ZOOM__:", 0 ) == 0 ) {
        const int target_zoom = std::atoi( out_item.action.c_str() + 21 );
        if( target_zoom > 0 ) {
            ccb::sim::session::marshal_to_ui_if_on_sim( [&g_inst, target_zoom]() {
                g_inst.set_zoom( target_zoom );
            } );
#if defined(TILES)
            sdltiles_shared::publish_android_top_level_sim_state(
                g_inst, player_character, here );
#endif
            g_inst.publish_gameplay_render_snapshot(
                /*map_cache_ready=*/true, /*refresh_sidebar=*/false );
            ccb::sim::session::request_viewport_invalidation_from_sim();
        }
        return true;
    }
    return false;
}

bool acquire_top_level_input_on_sim_thread(
    game &g_inst, map &here, avatar &player_character,
    ccb::internal::combat_split::user_turn &current_turn,
    ccb::sim::session::QueuedGameplayInput &out_item, bool &quit_requested )
{
    if( player_character.is_auto_moving() ) {
        ccb::domains::character::abort_automove( player_character );
    }
    here.update_visibility_cache( player_character.pos_bub( here ).z() );

    const auto finish_quit = [&]() {
        ccb::sim::session::set_top_level_input_state( false, false );
        ( void )ccb::domains::savegame::flush_async_saves( &g_inst.runtime() );
        g_inst.sim_world().uquit = QUIT_NOSAVED;
        quit_requested = true;
        return false;
    };
    while( true ) {
        if( ccb::sim::session::is_process_quit_requested() ) {
            return finish_quit();
        }
        // Always drain any already-queued input BEFORE re-enabling top-level forwarding
        // so a non-hot key that paused forwarding never lets follow-up menu keys be stolen.
        if( !ccb::sim::session::try_pop_gameplay_input_from_sim( out_item ) ) {
            if( ccb::sim::session::consume_snapshot_refresh_from_sim() ) {
                g_inst.publish_gameplay_render_snapshot(
                    /*map_cache_ready=*/true, /*refresh_sidebar=*/false );
                ccb::sim::session::request_viewport_invalidation_from_sim();
            } else {
                g_inst.flush_throttled_render_snapshot_if_pending();
            }
            if( dev_bridge::is_active() && dev_bridge::has_ready_settle_waiters() &&
                ccb::sim::session::gameplay_input_queue_empty() ) {
                ccb::sim::session::set_top_level_input_state( false, false );
                ccb::sim::session::marshal_to_ui_if_on_sim( []() {
                    dev_bridge::on_wait_poll_boundary();
                } );
            }
            if( !can_use_async_top_level_input( g_inst, player_character ) ) {
                ccb::sim::session::set_top_level_input_state( false, false );
                return false;
            }
            const bool driving = player_character.body_state().controlling_vehicle;
            get_default_mode_input_context_for_mode( driving ).publish_named_actions_if_needed();
#if defined(TILES)
            sdltiles_shared::publish_android_top_level_sim_state( g_inst, player_character, here );
#endif
            ccb::sim::session::set_top_level_input_state( true, driving );

            observe_sim_frontier_position( g_inst );
            const bool leading_pending = !is_sim_leading_frontier_complete( g_inst );
            const bool anim_on = get_option<bool>( "ANIMATIONS" );
            const bool rain_active = anim_on && get_option<bool>( "ANIMATION_RAIN" ) &&
                                     g_inst.sim_world().weather.weather_id->weather_animation.symbol != NULL_UNICODE;
            const bool sct_active = anim_on && get_option<bool>( "ANIMATION_SCT" ) && !SCT.vSCT.empty();
            const bool periodic = rain_active || sct_active ||
                                  get_option<float>( "TURN_DURATION" ) > 0.005f ||
                                  !is_sim_idle_frontier_complete( g_inst );
            const int leading_wait_ms = driving ? 45 : 4;
            const int wait_ms = dev_bridge::is_active() ? 25 :
                                ( leading_pending ? leading_wait_ms : ( periodic ? 125 : 250 ) );
            if( !ccb::sim::session::wait_for_gameplay_input_from_sim(
                    out_item, std::chrono::milliseconds( wait_ms ) ) ) {
                ccb::legacy_frontends::flush_deferred_options_save( false );
                if( current_turn.has_timeout_elapsed() ) {
                    out_item = {};
                    out_item.action = "TIMEOUT";
                    out_item.requires_ui_sync = false;
                    return true;
                }
                if( sct_active ) {
                    ccb::internal::combat_split::advance_sct_animations(
                        here, get_creature_tracker(), player_character );
                }
                if( ccb::sim::session::consume_snapshot_refresh_from_sim() ) {
                    g_inst.publish_gameplay_render_snapshot(
                        /*map_cache_ready=*/true, /*refresh_sidebar=*/false );
                    ccb::sim::session::request_viewport_invalidation_from_sim();
                } else if( rain_active ) {
                    g_inst.publish_gameplay_render_snapshot(
                        /*map_cache_ready=*/true, /*refresh_sidebar=*/false );
                }
                if( leading_pending ) {
                    step_sim_leading_frontier_pregen( g_inst );
                } else {
                    step_sim_idle_frontier_pregen( g_inst );
                }
                continue;
            }
        }

        if( out_item.action == "__DEV_BRIDGE_PUMP__" ) {
            ccb::sim::session::set_top_level_input_state( false, false );
            ccb::sim::session::marshal_to_ui_if_on_sim( []() {
                dev_bridge::pump_main_thread();
            } );
            if( !can_use_async_top_level_input( g_inst, player_character ) ) {
                return false;
            }
            continue;
        }
        if( out_item.action == "__UI_FALLBACK__" ) {
            ccb::sim::session::set_top_level_input_state( false, false );
            return false;
        }
        if( out_item.action == "__QUIT__" ) {
            ccb::legacy_frontends::clear_pending_overmap_teleport();
            ccb::sim::session::request_process_quit();
            return finish_quit();
        }
        if( handle_android_top_level_sentinel( g_inst, player_character, here, out_item ) ) {
            continue;
        }
        if( out_item.requires_ui_sync ) {
#if defined(TILES)
            sdltiles_shared::flush_android_pending_shortcut_mutations_on_sim();
#endif
            ccb::sim::session::set_top_level_input_state( false, false );
        }
        return true;
    }
}

bool resolve_synced_queued_ui_event(
    game &g_inst, map &here, avatar &player_character,
    const ccb::sim::session::QueuedGameplayInput &queued,
    action_id &act, std::optional<tripoint_bub_ms> &mouse_target,
    std::string &action )
{
    const input_event evt = decode_queued_gameplay_input( queued );
    input_context local_ctxt = get_default_mode_input_context();
    local_ctxt.set_raw_input( evt );
    if( action == "toggle_language_to_en" ) {
        g_inst.toggle_language_to_en();
        ui_manager::invalidate_all_ui_adaptors();
        ui_manager::redraw_invalidated();
        return false;
    }
    if( action == "HELP_KEYBINDINGS" ) {
        local_ctxt.display_menu();
        return false;
    }
    if( action == "MOUSE_MOVE" ) {
        const std::optional<std::pair<tripoint_bub_ms, point>> mouse_sub =
                    local_ctxt.get_subtile_coordinates( game_windows( g_inst ).w_terrain,
                            g_inst.ter_view_p.raw().xy(), true );
        bool changed = false;
        if( mouse_sub ) {
            const tripoint_bub_ms pos = mouse_sub->first;
            const std::optional<point> sub =
                ccb::legacy_frontends::input_subtile::has_subtile_vehicle_at(
                    here, pos, mouse_sub->second )
                ? std::optional<point>( mouse_sub->second )
                : std::nullopt;
            changed = game_windows( g_inst ).liveview->show( pos.raw(), sub );
        } else {
            changed = game_windows( g_inst ).liveview->hide();
        }
        if( changed ) {
            g_inst.bump_render_state_revision();
            ui_manager::redraw();
        }
        return false;
    }
    if( game_windows( g_inst ).liveview->hide() ) {
        g_inst.bump_render_state_revision();
    }
    if( action == "ERROR" ) {
        action = "ANY_INPUT";
    }
    const bool ok = resolve_menu_and_mouse_action(
                        g_inst, here, player_character, local_ctxt, act, mouse_target, action );
    if( ok && act == ACTION_NULL ) {
        log_unknown_command( local_ctxt );
        return false;
    }
    return ok;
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
        action_id &act, std::optional<input_context> &ctxt, std::string &action )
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
    if( ccb::domains::character::has_destination_activity( player_character ) ) {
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
    ctxt.emplace( g_inst.get_player_input( action ) );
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

namespace
{
bool resolve_handle_action_id(
    game &g_inst, map &here, avatar &player_character,
    const bool used_async_top_level_input,
    const ccb::sim::session::QueuedGameplayInput &queued_input,
    scoped_ui_input_context &ctxt, action_id &act,
    std::optional<tripoint_bub_ms> &mouse_target, std::string &action )
{
    if( act == ACTION_NULL ) {
        const action_id peeked = look_up_action( action );
        if( used_async_top_level_input && queued_input.requires_ui_sync ) {
            g_inst.flush_throttled_render_snapshot_if_pending();
            if( !ccb::sim::session::marshal_to_ui_if_on_sim( [&]() {
            return resolve_synced_queued_ui_event(
                       g_inst, here, player_character, queued_input, act,
                       mouse_target, action );
            } ) ) {
                return false;
            }
        } else if( ccb::sim::session::on_sim_thread() &&
                   is_nonmodal_instant_gameplay_action( peeked ) ) {
            act = peeked;
            if( can_action_change_worldstate( act ) ) {
                g_inst.runtime().increment_user_action_counter();
            }
            if( act != ACTION_TIMEOUT ) {
                ccb::domains::character::clear_destination( player_character );
                g_inst.destination_preview.clear();
            }
            ctxt.reset();
        } else {
            g_inst.flush_throttled_render_snapshot_if_pending();
            const bool resolved = ccb::sim::session::marshal_to_ui_if_on_sim( [&]() {
                if( !ctxt.value.has_value() ) {
                    ctxt.value.emplace( get_default_mode_input_context() );
                }
                bool ok = resolve_menu_and_mouse_action(
                              g_inst, here, player_character, *ctxt.value, act,
                              mouse_target, action );
                if( ok && act == ACTION_NULL ) {
                    log_unknown_command( *ctxt.value );
                    ok = false;
                }
                ctxt.value.reset();
                return ok;
            } );
            if( !resolved ) {
                return false;
            }
        }
    }
    return act != ACTION_NULL;
}

template<typename ActionFn>
bool execute_regular_player_action(
    game &g_inst, const action_id act, avatar &player_character, ActionFn &&run_action )
{
    const bool is_hot_action = is_hot_sim_only_gameplay_action( act );
    if( !is_hot_action ) {
        g_inst.flush_throttled_render_snapshot_if_pending();
    }
    bool ran_ok = false;
    if( is_hot_action ) {
        ran_ok = run_action();
    } else {
        ccb::sim::session::marshal_to_ui_if_on_sim( [&]() {
            ran_ok = run_action();
        } );
    }
    if( const auto pending_tp = ccb::legacy_frontends::consume_pending_overmap_teleport() ) {
        if( !player_character.is_dead_state() && g_inst.sim_world().uquit == QUIT_NO ) {
            g_inst.place_player_overmap( pending_tp->dest, pending_tp->force, pending_tp->auto_safe );
        }
    }
    return ran_ok;
}
} // namespace

bool game::handle_action()
{
    map &here = get_map();

    std::string action;
    scoped_ui_input_context ctxt;
    action_id act = ACTION_NULL;
    ccb::internal::combat_split::user_turn current_turn( &runtime() );
    avatar &player_character = sim_world().u;
    bool used_async_top_level_input = false;
    ccb::sim::session::QueuedGameplayInput queued_input;
    if( can_use_async_top_level_input( *this, player_character ) ) {
        bool quit_requested = false;
        used_async_top_level_input = acquire_top_level_input_on_sim_thread(
                                         *this, here, player_character, current_turn,
                                         queued_input, quit_requested );
        if( quit_requested ) {
            return false;
        }
        if( used_async_top_level_input ) {
            action = queued_input.action;
            ccb::sim::session::clear_cancel_and_interrupt_from_ui();
        }
    }
    if( !used_async_top_level_input ) {
        flush_throttled_render_snapshot_if_pending();
        if( !ccb::sim::session::marshal_to_ui_if_on_sim( [&]() {
        return handle_pending_world_or_menu_turn(
                   *this, player_character, act, ctxt.value, action );
        } ) ) {
            return false;
        }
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
    } else if( ccb::legacy_frontends::is_tileset_render_active() ) {
        ccb::sim::session::void_tileset_async_anim();
    } else {
        ccb::sim::session::marshal_to_ui_if_on_sim( [this]() {
            invalidate_main_ui_adaptor();
        } );
    }

    std::optional<tripoint_bub_ms> mouse_target;
    if( sim_world().uquit == QUIT_WATCH && action == "QUIT" ) {
        ccb::domains::game::finalize_avatar_quit( runtime(), QUIT_DIED, false );
        return false;
    }

    if( !resolve_handle_action_id( *this, here, player_character, used_async_top_level_input,
                                   queued_input, ctxt, act, mouse_target, action ) ) {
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
        if( !execute_regular_player_action( *this, act, player_character, [&]() {
        return do_regular_action( act, player_character, mouse_target );
        } ) ) {
            return false;
        }
    } else {
        ccb::legacy_frontends::clear_pending_overmap_teleport();
    }
    if( sim_world().uquit != QUIT_NO ) {
        ccb::legacy_frontends::clear_pending_overmap_teleport();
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
