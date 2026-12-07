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

#if defined(TILES)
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

#define dbg(x) DebugLog((x),D_GAME) << __FILE__ << ":" << __LINE__ << ": "

#if defined(__ANDROID__)
extern std::map<std::string, std::list<input_event>> quick_shortcuts_map;
extern bool add_best_key_for_action_to_quick_shortcuts( action_id action,
        const std::string &category, bool back );
extern bool add_key_to_quick_shortcuts( int key, const std::string &category, bool back );
#endif

static void register_deathcam_actions( input_context &ctxt )
{
    // *INDENT-OFF*
    for( const action_id id : {
        ACTION_CENTER,
        ACTION_SHIFT_N,
        ACTION_SHIFT_NE,
        ACTION_SHIFT_E,
        ACTION_SHIFT_SE,
        ACTION_SHIFT_S,
        ACTION_SHIFT_SW,
        ACTION_SHIFT_W,
        ACTION_SHIFT_NW,
        ACTION_LOOK,
        ACTION_KEYBINDINGS,
    } ) {
        ctxt.register_action( action_ident( id ) );
    }
    // *INDENT-ON*
    ctxt.register_action( "QUIT", to_translation( "Accept your fate" ) );
}

static void log_unknown_command( input_context &ctxt )
{
    const input_event &&evt = ctxt.get_raw_input();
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

input_context game::get_player_input( std::string &action )
{
    // Includes input waiting, animations, redraws and multiplayer polling.
    CATA_PROFILE_SCOPE_NAMED( "input.acquire" );
    map &here = get_map();

    const tripoint_bub_ms pos = sim_world().u.pos_bub( here );

    input_context ctxt;
    if( sim_world().uquit == QUIT_WATCH ) {
        ctxt = input_context( "DEFAULTMODE", keyboard_mode::keycode );
        ctxt.set_iso( true );
        // The list of allowed actions in death-cam mode in game::handle_action
        register_deathcam_actions( ctxt );
        ctxt.register_action( "QUIT", to_translation( "Accept your fate" ) );
    } else {
        ctxt = get_default_mode_input_context();
    }

    here.update_visibility_cache( pos.z() );
    const visibility_variables &cache = here.get_visibility_variables_cache();
    const level_cache &map_cache = here.get_cache_ref( pos.z() );
    const auto &visibility_cache = map_cache.visibility_cache;
    // Mark cata_tiles draw caches as dirty
    ccb::legacy_frontends::mark_tileset_draw_cache_dirty_bridge();

    ccb::internal::combat_split::user_turn current_turn( g != nullptr ? &g->runtime() : nullptr );

    if( get_option<bool>( "ANIMATIONS" ) ) {
        const int TOTAL_VIEW = MAX_VIEW_DISTANCE * 2 + 1;
        point iStart( ( TERRAIN_WINDOW_WIDTH > TOTAL_VIEW ) ? ( TERRAIN_WINDOW_WIDTH - TOTAL_VIEW ) / 2 : 0,
                      ( TERRAIN_WINDOW_HEIGHT > TOTAL_VIEW ) ? ( TERRAIN_WINDOW_HEIGHT - TOTAL_VIEW ) / 2 :
                      0 );
        point iEnd( ( TERRAIN_WINDOW_WIDTH > TOTAL_VIEW ) ? TERRAIN_WINDOW_WIDTH -
                    ( TERRAIN_WINDOW_WIDTH - TOTAL_VIEW ) /
                    2 :
                    TERRAIN_WINDOW_WIDTH, ( TERRAIN_WINDOW_HEIGHT > TOTAL_VIEW ) ? TERRAIN_WINDOW_HEIGHT -
                    ( TERRAIN_WINDOW_HEIGHT - TOTAL_VIEW ) /
                    2 : TERRAIN_WINDOW_HEIGHT );

        if( fullscreen ) {
            iStart.x = 0;
            iStart.y = 0;
            iEnd.x = TERMX;
            iEnd.y = TERMY;
        }

        //x% of the Viewport, only shown on visible areas
        const weather_animation_t weather_info = sim_world().weather.weather_id->weather_animation;
        const ccb::sim::prompts::ScreenDims2D td = ccb::sim::prompts::gameplay_terrain_window_dims();
        const point terrain_dims( td.width, td.height );
        point offset( sim_world().u.mind().view_offset.xy().raw() + point( -terrain_dims.x / 2 + pos.x(),
                -terrain_dims.y / 2 + pos.y() ) );

#if defined(TILES)
        if( is_tileset_isometric() ) {
            iStart.x = 0;
            iStart.y = 0;
            iEnd.x = MAPSIZE_X;
            iEnd.y = MAPSIZE_Y;
            offset.x = 0;
            offset.y = 0;
        }
#endif //TILES

        // TODO: Move the weather calculations out of here.
        const bool bWeatherEffect = weather_info.symbol != NULL_UNICODE;
        const int dropCount = static_cast<int>( iEnd.x * iEnd.y * weather_info.factor );

        weather_printable wPrint;
        wPrint.colGlyph = weather_info.color;
        wPrint.cGlyph = weather_info.symbol;
        wPrint.wtype = sim_world().weather.weather_id;
        wPrint.vdrops.clear();

        // MP: BOTH sides poll on input TIMEOUT — the client to process the
        // host's grant and ack, the host (via wait_for_client_action's
        // mp_poll_input) to DETECT that ack. At 125ms each lockstep turn waited
        // up to ~125ms on BOTH legs (~195ms median measured) -> red turn-signal
        // flicker past the 400ms hysteresis and host activities paced to the
        // round-trip. 30ms for either MP role keeps the per-turn wait well under
        // 400ms. SP stays 125ms; animations are time-based (ANIMATION_DELAY) so
        // faster polling doesn't speed them up.
        // MP-HOOK: verify - CCB has gliding/FPS animation code, MP doesn't;
        // placed before the gliding dynamic timeout adjustment.
#ifdef MP_ENABLED
        ctxt.set_timeout( ( cata_mp::is_client_mode() || cata_mp::is_host_mode() ) ? 30 : 125 );
#else
        ctxt.set_timeout( 125 );
#endif

        shared_ptr_fast<game::draw_callback_t> animation_cb =
        make_shared_fast<game::draw_callback_t>( [&]() {
            draw_weather( wPrint );

            if( sim_world().uquit != QUIT_WATCH ) {
                draw_sct();
            }
        } );
        add_draw_callback( animation_cb );

        creature_tracker &creatures = get_creature_tracker();
        // Discrete step-based animations (weather drops, SCT) advance once per
        // ~125ms regardless of how fast we redraw, so raising the redraw rate for
        // a smooth creature glide does not speed them up. Tracks the last step time.
        std::chrono::steady_clock::time_point last_discrete_step =
            std::chrono::steady_clock::now();
        do {
            const bool gliding = ccb::legacy_frontends::has_gliding_or_shake_anim_bridge();
            // While a creature is gliding, an explosion light is playing, or the
            // screen is shaking, redraw at the configured framerate so the motion
            // looks smooth instead of stepping at 8 FPS.
            if( gliding ) {
                const int fps = std::clamp( get_option<int>( "CREATURE_MOVE_ANIM_FPS" ), 15, 144 );
                ctxt.set_timeout( std::max( 1, 1000 / fps ) );
            } else {
#ifdef MP_ENABLED
                ctxt.set_timeout( ( cata_mp::is_client_mode() || cata_mp::is_host_mode() ) ? 30 : 125 );
#else
                ctxt.set_timeout( 125 );
#endif
            }
            // Gate the discrete step-based animations to their original cadence.
            bool do_discrete_step = true;
            if( gliding ) {
                const std::chrono::steady_clock::time_point now =
                    std::chrono::steady_clock::now();
                if( std::chrono::duration_cast<std::chrono::milliseconds>(
                        now - last_discrete_step ).count() >= 125 ) {
                    last_discrete_step = now;
                } else {
                    do_discrete_step = false;
                }
            }
            if( do_discrete_step && bWeatherEffect && get_option<bool>( "ANIMATION_RAIN" ) ) {
                /*
                Location to add rain drop animation bits! Since it refreshes w_terrain it can be added to the animation section easily
                Get tile information from above's weather information:
                WEATHER_DRIZZLE | WEATHER_LIGHT_DRIZZLE | WEATHER_RAINY | WEATHER_RAINSTORM | WEATHER_THUNDER | WEATHER_LIGHTNING = "weather_rain_drop"
                WEATHER_FLURRIES | WEATHER_SNOW | WEATHER_SNOWSTORM = "weather_snowflake"
                */
                const bool had_weather_animation = !wPrint.vdrops.empty();
                wPrint.vdrops.clear();

                // Cosmetic only: must not consume the simulation RNG stream.
                static std::mt19937 weather_anim_rng( 0x5eed1234u );
                const auto cosmetic_rng = []( int lo, int hi ) {
                    if( lo > hi ) {
                        std::swap( lo, hi );
                    }
                    return std::uniform_int_distribution<int>( lo, hi )( weather_anim_rng );
                };

                for( int i = 0; i < dropCount; i++ ) {
                    const point iRand( cosmetic_rng( iStart.x, iEnd.x - 1 ),
                                       cosmetic_rng( iStart.y, iEnd.y - 1 ) );
                    const point map( iRand + offset );

                    const tripoint_bub_ms mapp( map.x, map.y, pos.z() );
                    const bool no_roof_above = here.has_flag( ter_furn_flag::TFLAG_NO_FLOOR, mapp + tripoint::above );
                    if( here.inbounds( mapp ) && here.is_outside( mapp ) &&
                        no_roof_above &&
                        ccb::domains::maps::get_visibility( here,  visibility_cache[mapp.x()][mapp.y()], cache ) ==
                        visibility_type::CLEAR &&
                        !creatures.creature_at( mapp, true ) ) {
                        // Suppress if a critter is there
                        wPrint.vdrops.emplace_back( iRand.x, iRand.y );
                    }
                }
                if( had_weather_animation || !wPrint.vdrops.empty() ) {
                    invalidate_main_ui_adaptor();
                }
            }
            // don't bother calculating SCT if we won't show it
            if( do_discrete_step && sim_world().uquit != QUIT_WATCH && get_option<bool>( "ANIMATION_SCT" ) &&
                !SCT.vSCT.empty() ) {
                ccb::internal::combat_split::advance_sct_animations( here, creatures, sim_world().u );
            }

            if( pixel_minimap_option && ccb::sim::prompts::has_gameplay_pixel_minimap() ) {
                if( game_windows( *this ).liveview->is_enabled() ) {
                    // Mouse View overlaps the minimap; a direct wnoutrefresh
                    // ignores ui_adaptor z-order and paints over it.
                    invalidate_main_ui_adaptor();
                } else {
                    // Mark minimap dirty so beacon colors keep cycling
                    ccb::sim::prompts::refresh_gameplay_pixel_minimap(
                        ccb::legacy_frontends::has_blinking_minimap_bridge() );
                }
            }

            std::optional<ccb::sim::prompts::ScopedGameplayDeathcamPopup> deathcam_msg_popup;
            if( sim_world().uquit == QUIT_WATCH ) {
                deathcam_msg_popup.emplace(
                    string_format( _( "Press %s to accept your fate…" ), ctxt.get_desc( "QUIT" ) ) );
            }

            // Remove asynchronous animations after animation delay if no input
            if( current_turn.async_anim_timeout() ) {
                bool cleared = void_async_anim_curses();
                cleared |= ccb::legacy_frontends::void_tileset_async_anim_bridge();
                if( cleared ) {
                    invalidate_main_ui_adaptor();
                }
            }

            // Expire stale hit-animation overlays between draws
            if( ccb::legacy_frontends::expire_tileset_hit_animations_bridge() ) {
                invalidate_main_ui_adaptor();
            }

            // Animated tiles need periodic redraws to cycle frames
            if( ccb::legacy_frontends::has_animated_tiles_bridge() ) {
                invalidate_main_ui_adaptor();
            }
            // A gliding creature must keep redrawing even when its sprite is
            // currently off-screen (it may scroll back into view mid-glide).
            if( gliding ) {
                invalidate_main_ui_adaptor();
            }

            if( has_blink_curses() && current_turn.blink_timeout() ) {
                // Toggle blink phase and redraw
                blink_active_phase = !blink_active_phase;
                invalidate_main_ui_adaptor();
            }

            // MP-HOOK: verify - MP process_mp_events/client_process_incoming hooks
            // placed before redraw_invalidated; MP version had simpler animation loop.
#ifdef MP_ENABLED
            // Host: process queued client actions on every animation frame so
            // the client gets combat feedback within ~125 ms instead of waiting
            // for the host's next keypress.
            if( cata_mp::is_hosting() ) {
                cata_mp::process_mp_events();
            }
            // Client: pull server monster/position updates on every frame so
            // monsters move visually without advancing local game time.
            if( cata_mp::is_client_mode() && action == "TIMEOUT" ) {
                cata_mp::client_process_incoming();
                if( sim_world().uquit != QUIT_NO ) {
                    break;
                }
                invalidate_main_ui_adaptor();
            }
#endif

            {
                CATA_PROFILE_SCOPE_NAMED( "game.input_redraw" );
                ccb::sim::prompts::redraw_invalidated_gameplay_ui();
            }
#ifdef MP_ENABLED
            // Client: when the avatar has an active multi-turn activity,
            // exit the input poll on TIMEOUT regardless of TURN_DURATION so
            // the do_turn loop ticks the activity and dispatches a wait.
            if( cata_mp::is_client_mode() && action == "TIMEOUT" &&
                sim_world().u.mind().activity ) {
                break;
            }
            // Host symmetric escape: when wait_for_client_action() called us
            // via mp_poll_input() and the partner has already acked this turn,
            // unblock immediately instead of sitting on a host keypress.
            if( cata_mp::is_hosting() && action == "TIMEOUT" &&
                cata_mp::is_host_waiting_for_client() &&
                ( cata_mp::client_acted_this_turn() ||
                  cata_mp::partner_in_interactive_activity() ) ) {
                break;
            }
#endif
        } while( handle_mouseview( ctxt, action ) && sim_world().uquit != QUIT_WATCH
                 && ( action != "TIMEOUT" || !current_turn.has_timeout_elapsed() ) );
        ctxt.reset_timeout();
    } else {
#ifdef MP_ENABLED
        ctxt.set_timeout( ( cata_mp::is_client_mode() || cata_mp::is_host_mode() ) ? 30 : 125 );
#else
        ctxt.set_timeout( 125 );
#endif
        while( handle_mouseview( ctxt, action ) ) {
            if( action == "TIMEOUT" ) {
                if( current_turn.has_timeout_elapsed() ) {
                    break;
                }
#ifdef MP_ENABLED
                if( cata_mp::is_hosting() ) {
                    cata_mp::process_mp_events();
                    if( cata_mp::is_host_waiting_for_client() &&
                        cata_mp::client_acted_this_turn() ) {
                        break;
                    }
                }
                if( cata_mp::is_client_mode() ) {
                    cata_mp::client_process_incoming();
                    if( sim_world().uquit != QUIT_NO ) {
                        break;
                    }
                    invalidate_main_ui_adaptor();
                    if( sim_world().u.mind().activity ) {
                        break;
                    }
                }
#endif
            }
        }
        ctxt.reset_timeout();
    }

    return ctxt;
}

bool game::handle_action()
{
    map &here = get_map();

    std::string action;
    input_context ctxt;
    action_id act = ACTION_NULL;
    ccb::internal::combat_split::user_turn current_turn( &runtime() );
    avatar &player_character = sim_world().u;
    flush_pending_world_ui_requests_to_uistate( runtime() );
    if( runtime().activity_choices().has_pending_choice() ) {
        if( std::optional<ccb::protocol::ChoiceSpec> spec =
                runtime().activity_choices().take_pending_choice() ) {
            runtime().activity_choices().push_answer(
                ccb::legacy_frontends::menus::present_choice_spec( *spec ) );
        }
        return false;
    }
    if( cata_mp::is_client_mode() &&
        player_character.is_auto_moving() &&
        ( cata_mp::is_client_waiting_for_ack() || player_character.get_moves() <= 0 ||
          multiplayer_session().client_inventory_activity.active ) ) {
        handle_key_blocking_activity();
        return false;
    }
    // Check if we have an auto-move destination
    if( player_character.has_destination() ) {
        // Poll before consuming a route step: cancellation can clear the route,
        // and consuming its last step first would skip interruption polling.
        handle_key_blocking_activity();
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
    } else if( player_character.has_destination_activity() ) {
        // starts destination activity after the player successfully reached his destination
        ccb::domains::character::start_destination_activity( player_character );
        return false;
    } else if( uistate.open_menu ) {
        // make a copy so that uistate.open_menu can be assigned a new function
        // during the execution of the copied old function
        std::optional<std::function<void()>> open_menu_tmp = std::nullopt;
        std::swap( uistate.open_menu, open_menu_tmp );
        open_menu_tmp.value()();
        flush_pending_world_ui_requests_to_uistate( runtime() );
        if( uistate.reopen_consume_menu ) {
            uistate.reopen_consume_menu = false;
            item_location consume_loc = game_menus::inv::consume(
                                            uistate.consume_uistate.consume_menu_comestype );
            ccb::legacy_frontends::menus::run_with_interactive_choices( runtime(), [&]() {
                avatar_action::eat_or_use( player_character, consume_loc );
            } );
        }
        return false;
    } else if( uistate.reopen_consume_menu ) {
        uistate.reopen_consume_menu = false;
        item_location consume_loc = game_menus::inv::consume(
                                        uistate.consume_uistate.consume_menu_comestype );
        ccb::legacy_frontends::menus::run_with_interactive_choices( runtime(), [&]() {
            avatar_action::eat_or_use( player_character, consume_loc );
        } );
        return false;
    } else if( uistate.reopen_gunmod_loc ) {
        item_location gun_loc = std::move( uistate.reopen_gunmod_loc );
        const bool wait_flag = uistate.reopen_gunmod_wait;
        uistate.reopen_gunmod_loc = item_location::nowhere;
        uistate.reopen_gunmod_wait = false;
        gunmod_ui::show( player_character, gun_loc, wait_flag );
        return false;
    } else {
        // A consumed final step is not proof of arrival. With no pending
        // authoritative reply, retire an exhausted route before manual input.
        if( player_character.is_auto_moving() ) {
            ccb::domains::character::abort_automove( player_character );
        }
        ctxt = get_player_input( action );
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
    void_async_anim_curses();
    if( ccb::legacy_frontends::is_tileset_build_enabled() ) {
        ccb::legacy_frontends::void_tileset_async_anim_bridge();
    } else {
        // Curses does not redraw itself so do it here
        invalidate_main_ui_adaptor();
    }

    bool veh_ctrl = ccb::internal::combat_split::has_vehicle_control( player_character );

    // If performing an action with right mouse button, co-ordinates
    // of location clicked.
    std::optional<tripoint_bub_ms> mouse_target;

    if( sim_world().uquit == QUIT_WATCH && action == "QUIT" ) {
        ccb::domains::game::finalize_avatar_quit( runtime(), QUIT_DIED, false );
        return false;
    }

    if( act == ACTION_NULL ) {
        act = look_up_action( action );

        if( act == ACTION_KEYBINDINGS ) {
            // already handled by input context
            return false;
        }

        if( act == ACTION_MAIN_MENU ) {
            if( sim_world().uquit == QUIT_WATCH ) {
                return false;
            }
            // No auto-move actions have or can be set at this point.
            ccb::domains::character::clear_destination( player_character );
            destination_preview.clear();
#ifdef MP_ENABLED
            cata_mp::mp_log( "[cdda-mp] MAIN-MENU: enter" );
#endif
            act = ccb::sim::prompts::handle_main_menu_ui();
#ifdef MP_ENABLED
            cata_mp::mp_log( "[cdda-mp] MAIN-MENU: exit, act=" + std::to_string( static_cast<int>( act ) ) );
#endif
            if( act == ACTION_NULL ) {
#ifdef MP_ENABLED
                cata_mp::mp_log( "[cdda-mp] MAIN-MENU: dismissed (ACTION_NULL), returning false" );
#endif
                return false;
            }
#ifdef MP_ENABLED
            // Re-gate: handle_main_menu may return an AP-costing action.
            // If the host is locked, block it.
            if( cata_mp::is_hosting() && player_character.get_moves() <= 0 &&
                !ccb::internal::combat_split::is_host_ui_action( act ) ) {
                add_msg( m_info, _( "Waiting for partner — can't do that yet." ) );
                return false;
            }
#endif
        }

#if defined(TILES)
        if( gamepad::is_active() ) {
            gamepad::direction dir = gamepad::get_left_stick_direction();
            if( dir != gamepad::direction::NONE ) {
                // List of actions that can use the directional cursor
                if( act == ACTION_INTERACT || act == ACTION_SMASH || act == ACTION_GRAB ||
                    act == ACTION_PEEK || act == ACTION_UNLOAD_CONTAINER || act == ACTION_DIR_DROP ||
                    act == ACTION_EXAMINE || act == ACTION_EXAMINE_AND_PICKUP ||
                    act == ACTION_PICKUP || act == ACTION_PICKUP_ALL || act == ACTION_CONTROL_VEHICLE ) {
                    tripoint offset = gamepad::direction_to_offset( dir );
                    mouse_target = player_character.pos_bub() + tripoint_rel_ms( offset.x, offset.y, 0 );
                }
            }
        }
#endif

        if( act == ACTION_ACTIONMENU ) {
            if( sim_world().uquit == QUIT_WATCH ) {
                return false;
            }
            // No auto-move actions have or can be set at this point.
            ccb::domains::character::clear_destination( player_character );
            destination_preview.clear();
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
            act = ccb::sim::prompts::handle_interact_menu_ui( here, { mouse_target->x(), mouse_target->y(), mouse_target->z() } );
            if( act == ACTION_NULL ) {
                return false;
            }
        }

        if( act == ACTION_KEYBINDINGS ) {
            ccb::domains::character::clear_destination( player_character );
            destination_preview.clear();
            act = ctxt.display_menu( true );
            if( act == ACTION_NULL ) {
                return false;
            }
        }

        if( can_action_change_worldstate( act ) ) {
            runtime().increment_user_action_counter();
        }

        if( act == ACTION_CLICK_AND_DRAG ) {
            // Need to return false to avoid disrupting actions like character mouse movement that require two clicks
            return false;
        }

        if( act == ACTION_SELECT || act == ACTION_SEC_SELECT ) {
            // Mouse button click
            if( veh_ctrl ) {
                // No mouse use in vehicle
                return false;
            }

            if( player_character.is_dead_state() ) {
                // do not allow mouse actions while dead
                return false;
            }

            const std::optional<tripoint_bub_ms> mouse_pos =
                ccb::legacy_frontends::menus::get_terrain_mouse_coordinates(
                    *this, ctxt, ter_view_p.raw().xy(), true );
            if( !mouse_pos ) {
                return false;
            }
            if( !player_character.sees( here, *mouse_pos ) ) {
                // Not clicked in visible terrain
                return false;
            }
            mouse_target = mouse_pos;

            if( act == ACTION_SELECT ) {
                // Note: The following has the potential side effect of
                // setting auto-move destination state in addition to setting
                // act.
                if( !try_get_left_click_action( act, *mouse_target ) ) {
                    return false;
                }
            } else if( act == ACTION_SEC_SELECT ) {
                if( !try_get_right_click_action( act, *mouse_target ) ) {
                    return false;
                }
            }
        } else if( act != ACTION_TIMEOUT ) {
            // act has not been set for an auto-move, so clearing possible
            // auto-move destinations. Since initializing an auto-move with
            // the mouse may span across multiple actions, we do not clear the
            // auto-move destination if the action is only a timeout, as this
            // would require the user to double click quicker than the
            // timeout delay.
            ccb::domains::character::clear_destination( player_character );
            destination_preview.clear();
        }
    }

    if( act == ACTION_NULL ) {
        log_unknown_command( ctxt );
        return false;
    }

    // Start after input and action resolution so idle waiting is not action work.
    // Some commands can still open interactive menus during execution.
    CATA_PROFILE_SCOPE_NAMED( "game.action_execute" );
    CATA_PROFILE_TEXT( action.data(), action.size() );
    CATA_PROFILE_PLOT( "game.action_id", static_cast<int64_t>( act ) );

    // This has no action unless we're in a special game mode.
    sim_world().gamemode->pre_action( act, &runtime() );

    int before_action_moves = player_character.get_moves();

    // These actions are allowed while deathcam is active. Registered in game::get_player_input
    if( sim_world().uquit == QUIT_WATCH || !player_character.is_dead_state() ) {
        ccb::internal::combat_split::do_deathcam_action( act, player_character );
    }

    // actions allowed only while alive
    if( !player_character.is_dead_state() ) {
        if( !do_regular_action( act, player_character, mouse_target ) ) {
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
