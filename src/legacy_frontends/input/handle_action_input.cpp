#include "game.h" // IWYU pragma: associated
#include "domains/game/sim_world.h"
#include "domains/character/player_session_state.h"
#include "domains/combat/combat_internal.h"

#include "domains/systems/coordinates.h"
#include "domains/creatures/creature.h"
#include "domains/map/map_scale_constants.h"
#include "domains/systems/memory_fast.h"
#include "domains/character/pimpl.h"
#include <algorithm>
#include <chrono>
#include <cstdint>
#include <list>
#include <map>
#include <optional>
#include <random>
#include <string>
#include <utility>

#include "domains/game/action.h"
#include "avatar.h"
#include "domains/systems/cached_options.h"
#include "domains/systems/color.h"
#include "domains/creatures/creature_tracker.h"
#include "domains/map/level_cache.h"
#include "domains/map/map.h"
#include "domains/map/map_frontier_pregen.h"
#include "domains/map/mapdata.h"
#include "domains/map/map_vision_ops.h"
#include "domains/map/point.h"
#include "domains/systems/cached_options.h"
#include "domains/systems/options.h"
#include "domains/systems/output_text.h"
#include "domains/systems/profiling.h"
#include "domains/systems/string_formatter.h"
#include "domains/systems/translations.h"
#include "domains/worldgen/weather.h"
#include "domains/worldgen/weather_type.h"
#include "legacy_frontends/frontend_lifecycle.h"
#include "legacy_frontends/game_windows.h"
#include "legacy_frontends/input/input_context.h"
#include "legacy_frontends/legacy_world_globals.h"
#include "legacy_frontends/menus/live_view.h"
#include "legacy_frontends/output.h"
#include "legacy_frontends/tileset_bridge.h"
#if defined(TILES)
    #include "legacy_frontends/sdl/frame_clock.h"
    #include "legacy_frontends/sdl/frame_profiler.h"
#endif
#include "session/input_replay.h"
#include "sim/prompts/gameplay_prompt_port.h"
#include "sim/session/sim_ui_marshal_port.h"
#include "sim/session/viewport_presentation_port.h"

#define MP_ENABLED
#include "session/multiplayer/mp_client_conn.h"
#include "session/multiplayer/mp_gamestate.h"
#include "session/multiplayer/mp_world_session.h"

namespace
{

struct idle_frontier_state {
    tripoint_abs_ms last_avatar_pos = tripoint_abs_ms::invalid;
    int hint_dx = 0;
    int hint_dy = 0;
    std::optional<point_abs_sm> completed_abs_sub;
    struct leading_key {
        point_abs_sm abs_sub;
        int sx = 0;
        int sy = 0;
        bool operator==( const leading_key &rhs ) const noexcept {
            return abs_sub == rhs.abs_sub && sx == rhs.sx && sy == rhs.sy;
        }
    };
    std::optional<leading_key> leading_completed_key;
    std::chrono::steady_clock::time_point last_step_at;
    bool has_stepped = false;

    static int dir_sign( const int v ) noexcept {
        return ( v > 0 ) - ( v < 0 );
    }

    bool can_run_frontier_pregen( game &g_inst ) const {
        if( test_mode || g_inst.sim_world().uquit != QUIT_NO ||
            input_replay::is_recording() || input_replay::is_replaying() ) {
            return false;
        }
#ifdef MP_ENABLED
        if( cata_mp::is_client_mode() || cata_mp::is_host_mode() ||
            cata_mp::is_session_active( g_inst.multiplayer_session() ) ) {
            return false;
        }
#endif
        return g_inst.runtime().current_map().is_reality_bubble();
    }

    void observe_position( const game &g_inst ) {
        const tripoint_abs_ms cur_pos = g_inst.sim_world().u.pos_abs();
        if( last_avatar_pos != tripoint_abs_ms::invalid && cur_pos != last_avatar_pos &&
            cur_pos.z() == last_avatar_pos.z() ) {
            const int dx = cur_pos.x() - last_avatar_pos.x();
            const int dy = cur_pos.y() - last_avatar_pos.y();
            if( std::max( std::abs( dx ), std::abs( dy ) ) <= 12 ) {
                hint_dx = dx;
                hint_dy = dy;
            }
        }
        last_avatar_pos = cur_pos;
    }

    bool is_leading_complete( game &g_inst ) const {
        if( !can_run_frontier_pregen( g_inst ) ) {
            return true;
        }
        const int sx = dir_sign( hint_dx );
        const int sy = dir_sign( hint_dy );
        if( sx == 0 && sy == 0 ) {
            return true;
        }
        const point_abs_sm cur_sub = g_inst.runtime().current_map().get_abs_sub().xy();
        return leading_completed_key.has_value() &&
               *leading_completed_key == leading_key{ cur_sub, sx, sy };
    }

    void maybe_pregen_leading( game &g_inst ) {
        observe_position( g_inst );
        if( !can_run_frontier_pregen( g_inst ) ||
            ccb::sim::session::has_queued_hot_gameplay_input() ) {
            return;
        }
        const int sx = dir_sign( hint_dx );
        const int sy = dir_sign( hint_dy );
        if( sx == 0 && sy == 0 ) {
            return;
        }
        const point_abs_sm cur_sub = g_inst.runtime().current_map().get_abs_sub().xy();
        const leading_key key{ cur_sub, sx, sy };
        if( leading_completed_key && *leading_completed_key == key ) {
            return;
        }
#if defined(TILES)
        ccb::frame_profiler::scoped_phase prof_pregen(
            ccb::frame_profiler::frame_phase::map_shift_gen, /*out_of_turn=*/true );
#endif
        const int generated = ccb::domains::maps::pregenerate_frontier_omts(
                                  g_inst.runtime(), hint_dx, hint_dy,
                                  /*leading_edge_only=*/true, 1, 12.0 );
        if( generated == 0 ) {
            leading_completed_key = key;
        } else {
            leading_completed_key.reset();
            completed_abs_sub.reset();
        }
    }

    bool is_idle_complete( game &g_inst ) const {
        if( !can_run_frontier_pregen( g_inst ) ) {
            return true;
        }
        const point_abs_sm cur_sub = g_inst.runtime().current_map().get_abs_sub().xy();
        return completed_abs_sub.has_value() && *completed_abs_sub == cur_sub;
    }

    void maybe_pregen_idle( game &g_inst, const bool is_gliding ) {
        observe_position( g_inst );
        if( is_gliding || !can_run_frontier_pregen( g_inst ) ||
            ccb::sim::session::has_queued_hot_gameplay_input() ) {
            return;
        }
        const point_abs_sm cur_sub = g_inst.runtime().current_map().get_abs_sub().xy();
        if( completed_abs_sub && *completed_abs_sub == cur_sub ) {
            return;
        }
        const auto now = std::chrono::steady_clock::now();
        if( has_stepped &&
            std::chrono::duration_cast<std::chrono::milliseconds>( now - last_step_at ).count() < 110 ) {
            return;
        }
        last_step_at = now;
        has_stepped = true;
#if defined(TILES)
        ccb::frame_profiler::scoped_phase prof_pregen(
            ccb::frame_profiler::frame_phase::map_shift_gen, /*out_of_turn=*/true );
#endif
        const int generated = ccb::domains::maps::pregenerate_frontier_omts(
                                  g_inst.runtime(), hint_dx, hint_dy,
                                  /*leading_edge_only=*/false, 1, 22.0 );
        if( generated == 0 ) {
            completed_abs_sub = cur_sub;
        } else {
            completed_abs_sub.reset();
        }
    }
};

idle_frontier_state g_idle_frontier;

void register_deathcam_actions( input_context &ctxt )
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

struct weather_anim_bounds {
    point iStart;
    point iEnd;
    point offset;
    bool bWeatherEffect = false;
    int dropCount = 0;
    weather_printable wPrint;
};

weather_anim_bounds init_weather_anim_bounds( const game &g_inst, const map &here,
        const tripoint_bub_ms &pos )
{
    const int TOTAL_VIEW = MAX_VIEW_DISTANCE * 2 + 1;
    weather_anim_bounds b;
    b.iStart = point(
                   ( TERRAIN_WINDOW_WIDTH > TOTAL_VIEW ) ? ( TERRAIN_WINDOW_WIDTH - TOTAL_VIEW ) / 2 : 0,
                   ( TERRAIN_WINDOW_HEIGHT > TOTAL_VIEW ) ? ( TERRAIN_WINDOW_HEIGHT - TOTAL_VIEW ) / 2 : 0 );
    b.iEnd = point(
                 ( TERRAIN_WINDOW_WIDTH > TOTAL_VIEW )
                 ? TERRAIN_WINDOW_WIDTH - ( TERRAIN_WINDOW_WIDTH - TOTAL_VIEW ) / 2
                 : TERRAIN_WINDOW_WIDTH,
                 ( TERRAIN_WINDOW_HEIGHT > TOTAL_VIEW )
                 ? TERRAIN_WINDOW_HEIGHT - ( TERRAIN_WINDOW_HEIGHT - TOTAL_VIEW ) / 2
                 : TERRAIN_WINDOW_HEIGHT );
    if( g_inst.fullscreen ) {
        b.iStart = point::zero;
        b.iEnd = point( TERMX, TERMY );
    }

    const weather_animation_t weather_info =
        g_inst.sim_world().weather.weather_id->weather_animation;
    const point terrain_dims = ccb::legacy_frontends::menus::gameplay_terrain_window_dims();
    b.offset = g_inst.sim_world().u.mind().view_offset.xy().raw() +
               point( -terrain_dims.x / 2 + pos.x(), -terrain_dims.y / 2 + pos.y() );
#if defined(TILES)
    if( g_inst.is_tileset_isometric() ) {
        b.iStart = point::zero;
        b.iEnd = point( MAPSIZE_X, MAPSIZE_Y );
        b.offset = point::zero;
    }
#endif
    ( void )here;
    b.bWeatherEffect = weather_info.symbol != NULL_UNICODE;
    b.dropCount = static_cast<int>( b.iEnd.x * b.iEnd.y * weather_info.factor );
    b.wPrint.colGlyph = weather_info.color;
    b.wPrint.cGlyph = weather_info.symbol;
    b.wPrint.wtype = g_inst.sim_world().weather.weather_id;
    b.wPrint.vdrops.clear();
    return b;
}

void update_weather_drops( game &g_inst, const map &here, const tripoint_bub_ms &pos,
                           const visibility_variables &cache, const level_cache &map_cache,
                           creature_tracker &creatures, weather_anim_bounds &b )
{
    if( !b.bWeatherEffect || !get_option<bool>( "ANIMATION_RAIN" ) ) {
        return;
    }
    const auto &visibility_cache = map_cache.visibility_cache;
    const bool had_weather_animation = !b.wPrint.vdrops.empty();
    b.wPrint.vdrops.clear();

    // Cosmetic only: must not consume the simulation RNG stream.
    thread_local std::mt19937 weather_anim_rng( 0x5eed1234u );
    const auto cosmetic_rng = []( int lo, int hi ) {
        if( lo > hi ) {
            std::swap( lo, hi );
        }
        return std::uniform_int_distribution<int>( lo, hi )( weather_anim_rng );
    };

    for( int i = 0; i < b.dropCount; i++ ) {
        const point iRand( cosmetic_rng( b.iStart.x, b.iEnd.x - 1 ),
                           cosmetic_rng( b.iStart.y, b.iEnd.y - 1 ) );
        const point map_pt( iRand + b.offset );
        const tripoint_bub_ms mapp( map_pt.x, map_pt.y, pos.z() );
        const bool no_roof_above = here.has_flag( ter_furn_flag::TFLAG_NO_FLOOR, mapp + tripoint::above );
        if( here.inbounds( mapp ) && here.is_outside( mapp ) && no_roof_above &&
            ccb::domains::maps::get_visibility( here, visibility_cache[mapp.x()][mapp.y()], cache ) ==
            visibility_type::CLEAR &&
            !creatures.creature_at( mapp, true ) ) {
            // Suppress if a critter is there
            b.wPrint.vdrops.emplace_back( iRand.x, iRand.y );
        }
    }
    if( had_weather_animation || !b.wPrint.vdrops.empty() ) {
        g_inst.invalidate_main_ui_viewport_only();
    }
}

int64_t input_loop_now_ms()
{
#if defined(TILES)
    return ccb::frame_clock::monotonic_now_ms();
#else
    return std::chrono::duration_cast<std::chrono::milliseconds>(
               std::chrono::steady_clock::now().time_since_epoch() ).count();
#endif
}

void configure_animated_input_timeout( game &g_inst, const weather_anim_bounds &b,
                                       input_context &ctxt )
{
    if( ccb::legacy_frontends::has_gliding_or_shake_anim_bridge() ) {
#if defined(TILES)
        ctxt.set_timeout( ccb::frame_clock::next_frame_wait_ms() );
#else
        const int fps = std::clamp( get_option<int>( "CREATURE_MOVE_ANIM_FPS" ), 15, 144 );
        ctxt.set_timeout( std::max( 1, 1000 / fps ) );
#endif
        return;
    }
#if defined(TILES)
    ccb::frame_clock::instance().reset_anim_pacing();
#endif
#ifdef MP_ENABLED
    if( cata_mp::is_client_mode() || cata_mp::is_host_mode() ||
        cata_mp::is_session_active( g_inst.multiplayer_session() ) ) {
        ctxt.set_timeout( 30 );
        return;
    }
#endif
    const bool allow_ui_frontier_pregen = !ccb::sim::session::is_in_sim_ui_sync_call();
    const bool has_periodic_work =
        ( b.bWeatherEffect && get_option<bool>( "ANIMATION_RAIN" ) ) ||
        ( g_inst.sim_world().uquit != QUIT_WATCH &&
          get_option<bool>( "ANIMATION_SCT" ) && !SCT.vSCT.empty() ) ||
        g_inst.has_blink_curses() || g_inst.has_async_anim_curses() ||
        ccb::legacy_frontends::has_tileset_pending_hit_or_async_anim_bridge() ||
        ccb::legacy_frontends::has_animated_tiles_bridge() ||
        ( pixel_minimap_option && ccb::legacy_frontends::menus::has_gameplay_pixel_minimap() &&
          ccb::legacy_frontends::has_blinking_minimap_bridge() ) ||
        get_option<float>( "TURN_DURATION" ) > 0.005f ||
        ( allow_ui_frontier_pregen &&
          ( !g_idle_frontier.is_leading_complete( g_inst ) ||
            !g_idle_frontier.is_idle_complete( g_inst ) ) );
    if( has_periodic_work ) {
        ctxt.set_timeout( 125 );
    } else {
        ctxt.reset_timeout();
    }
}

void configure_plain_input_timeout( game &g_inst, input_context &ctxt )
{
#ifdef MP_ENABLED
    if( cata_mp::is_client_mode() || cata_mp::is_host_mode() ||
        cata_mp::is_session_active( g_inst.multiplayer_session() ) ) {
        ctxt.set_timeout( 30 );
        return;
    }
#endif
    const bool allow_ui_frontier_pregen = !ccb::sim::session::is_in_sim_ui_sync_call();
    const bool need_poll =
        get_option<float>( "TURN_DURATION" ) > 0.005f ||
        ( allow_ui_frontier_pregen &&
          ( !g_idle_frontier.is_leading_complete( g_inst ) ||
            !g_idle_frontier.is_idle_complete( g_inst ) ) );
    if( need_poll ) {
        ctxt.set_timeout( 125 );
    } else {
        ctxt.reset_timeout();
    }
}

void step_input_frame_animations( game &g_inst, map &here, const tripoint_bub_ms &pos,
                                  const visibility_variables &cache, const level_cache &map_cache,
                                  creature_tracker &creatures,
                                  ccb::internal::combat_split::user_turn &current_turn,
                                  weather_anim_bounds &b,
                                  int64_t &last_discrete_step_ms )
{
    const bool gliding = ccb::legacy_frontends::has_gliding_or_shake_anim_bridge();
    bool do_discrete_step = true;
    if( gliding ) {
        const int64_t now_ms = input_loop_now_ms();
        if( ( now_ms - last_discrete_step_ms ) >= 125 ) {
            last_discrete_step_ms = now_ms;
        } else {
            do_discrete_step = false;
        }
    }
    if( do_discrete_step ) {
        update_weather_drops( g_inst, here, pos, cache, map_cache, creatures, b );
    }
    if( do_discrete_step && g_inst.sim_world().uquit != QUIT_WATCH &&
        get_option<bool>( "ANIMATION_SCT" ) && !SCT.vSCT.empty() ) {
        ccb::internal::combat_split::advance_sct_animations( here, creatures, g_inst.sim_world().u );
    }
    if( pixel_minimap_option && ccb::legacy_frontends::menus::has_gameplay_pixel_minimap() ) {
        if( game_windows( g_inst ).liveview->is_enabled() ) {
            g_inst.invalidate_main_ui_adaptor();
        } else {
            ccb::legacy_frontends::menus::refresh_gameplay_pixel_minimap(
                ccb::legacy_frontends::has_blinking_minimap_bridge() );
        }
    }
    if( current_turn.async_anim_timeout() ) {
        bool cleared = g_inst.void_async_anim_curses();
        cleared |= ccb::legacy_frontends::void_tileset_async_anim_bridge();
        if( cleared ) {
            g_inst.invalidate_main_ui_viewport_only();
        }
    }
    if( ccb::legacy_frontends::expire_tileset_hit_animations_bridge() ||
        ccb::legacy_frontends::has_animated_tiles_bridge() || gliding ) {
        g_inst.invalidate_main_ui_viewport_only();
    }
    if( g_inst.has_blink_curses() && current_turn.blink_timeout() ) {
        g_inst.blink_active_phase = !g_inst.blink_active_phase;
        g_inst.invalidate_main_ui_viewport_only();
    }
}

bool pump_mp_input_poll( game &g_inst, const std::string &action, bool is_anim_loop )
{
#ifdef MP_ENABLED
    if( cata_mp::is_hosting() ) {
        cata_mp::process_mp_events();
        if( !is_anim_loop && cata_mp::is_host_waiting_for_client() &&
            cata_mp::client_acted_this_turn() ) {
            return true;
        }
    }
    if( cata_mp::is_client_mode() && action == "TIMEOUT" ) {
        cata_mp::client_process_incoming();
        if( g_inst.sim_world().uquit != QUIT_NO ) {
            return true;
        }
        g_inst.invalidate_main_ui_adaptor();
    }
    if( is_anim_loop ) {
        CATA_PROFILE_SCOPE_NAMED( "game.input_redraw" );
        ccb::sim::prompts::redraw_invalidated_gameplay_ui();
    }
    if( cata_mp::is_client_mode() && action == "TIMEOUT" && g_inst.sim_world().u.mind().activity ) {
        return true;
    }
    if( is_anim_loop && cata_mp::is_hosting() && action == "TIMEOUT" &&
        cata_mp::is_host_waiting_for_client() &&
        ( cata_mp::client_acted_this_turn() || cata_mp::partner_in_interactive_activity() ) ) {
        return true;
    }
#else
    ( void )action;
    if( is_anim_loop ) {
        CATA_PROFILE_SCOPE_NAMED( "game.input_redraw" );
        ccb::sim::prompts::redraw_invalidated_gameplay_ui();
    }
    ( void )g_inst;
#endif
    return false;
}

void run_animated_input_loop( game &g_inst, map &here, const tripoint_bub_ms &pos,
                              const visibility_variables &cache, const level_cache &map_cache,
                              input_context &ctxt, std::string &action,
                              ccb::internal::combat_split::user_turn &current_turn )
{
    weather_anim_bounds b = init_weather_anim_bounds( g_inst, here, pos );
    shared_ptr_fast<game::draw_callback_t> animation_cb =
    make_shared_fast<game::draw_callback_t>( [&]() {
        g_inst.draw_weather( b.wPrint );
        if( g_inst.sim_world().uquit != QUIT_WATCH ) {
            g_inst.draw_sct();
        }
    } );
    g_inst.add_draw_callback( animation_cb );

    creature_tracker &creatures = get_creature_tracker();
    int64_t last_discrete_step_ms = input_loop_now_ms();
    g_idle_frontier.observe_position( g_inst );
    do {
        step_input_frame_animations( g_inst, here, pos, cache, map_cache, creatures,
                                     current_turn, b, last_discrete_step_ms );
        std::optional<ccb::sim::prompts::ScopedGameplayDeathcamPopup> deathcam_msg_popup;
        if( g_inst.sim_world().uquit == QUIT_WATCH ) {
            deathcam_msg_popup.emplace(
                string_format( _( "Press %s to accept your fate…" ), ctxt.get_desc( "QUIT" ) ) );
        }
        if( pump_mp_input_poll( g_inst, action, true ) ) {
            break;
        }
#if defined(TILES)
        if( !ccb::sim::session::on_sim_thread() &&
            ccb::legacy_frontends::is_tileset_render_active() &&
            ccb::legacy_frontends::has_gliding_or_shake_anim_bridge() ) {
            ccb::sim::session::refresh_display();
        }
#endif
        configure_animated_input_timeout( g_inst, b, ctxt );
        if( !g_inst.handle_mouseview( ctxt, action ) || g_inst.sim_world().uquit == QUIT_WATCH ) {
            break;
        }
        if( action == "TIMEOUT" ) {
            ccb::legacy_frontends::flush_deferred_options_save( false );
            if( current_turn.has_timeout_elapsed() ) {
                break;
            }
            const bool is_gliding = ccb::legacy_frontends::has_gliding_or_shake_anim_bridge();
            if( !is_gliding && !ccb::sim::session::is_in_sim_ui_sync_call() ) {
                if( !g_idle_frontier.is_leading_complete( g_inst ) ) {
                    g_idle_frontier.maybe_pregen_leading( g_inst );
                } else {
                    g_idle_frontier.maybe_pregen_idle( g_inst, false );
                }
            }
        }
    } while( true );
    ctxt.reset_timeout();
}

void run_plain_input_loop( game &g_inst, input_context &ctxt, std::string &action,
                           ccb::internal::combat_split::user_turn &current_turn )
{
    g_idle_frontier.observe_position( g_inst );
    while( true ) {
        configure_plain_input_timeout( g_inst, ctxt );
        if( !g_inst.handle_mouseview( ctxt, action ) ) {
            break;
        }
        if( action == "TIMEOUT" ) {
            ccb::legacy_frontends::flush_deferred_options_save( false );
            if( current_turn.has_timeout_elapsed() || pump_mp_input_poll( g_inst, action, false ) ) {
                break;
            }
            if( !ccb::sim::session::is_in_sim_ui_sync_call() ) {
                if( !g_idle_frontier.is_leading_complete( g_inst ) ) {
                    g_idle_frontier.maybe_pregen_leading( g_inst );
                } else {
                    g_idle_frontier.maybe_pregen_idle(
                        g_inst, ccb::legacy_frontends::has_gliding_or_shake_anim_bridge() );
                }
            }
        }
    }
    ctxt.reset_timeout();
}

} // namespace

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
    // Mark cata_tiles draw caches as dirty
    ccb::legacy_frontends::mark_tileset_draw_cache_dirty_bridge();

    ccb::internal::combat_split::user_turn current_turn( g != nullptr ? &g->runtime() : nullptr );
    if( get_option<bool>( "ANIMATIONS" ) ) {
        run_animated_input_loop( *this, here, pos, cache, map_cache,
                                 ctxt, action, current_turn );
    } else {
        run_plain_input_loop( *this, ctxt, action, current_turn );
    }
    ccb::sim::session::clear_cancel_and_interrupt_from_ui();
    return ctxt;
}

void observe_sim_frontier_position( game &g_inst )
{
    g_idle_frontier.observe_position( g_inst );
}

void step_sim_idle_frontier_pregen( game &g_inst )
{
    g_idle_frontier.maybe_pregen_idle( g_inst, false );
}

void step_sim_leading_frontier_pregen( game &g_inst )
{
    g_idle_frontier.maybe_pregen_leading( g_inst );
}

bool is_sim_idle_frontier_complete( game &g_inst )
{
    return g_idle_frontier.is_idle_complete( g_inst );
}

bool is_sim_leading_frontier_complete( game &g_inst )
{
    return g_idle_frontier.is_leading_complete( g_inst );
}
