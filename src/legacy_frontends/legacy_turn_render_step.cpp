#include "legacy_frontends/game.h"

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <cstdlib>
#include <memory>
#include <random>
#include <tuple>
#include <utility>

#include "domains/character/char_movement_ops.h"
#include "domains/character/character.h"
#include "domains/character/player_session_state.h"
#include "domains/creatures/creature_tracker.h"
#include "domains/game/sim_world.h"
#include "domains/game/world_ops.h"
#include "domains/map/level_cache.h"
#include "domains/map/map.h"
#include "domains/map/map_scale_constants.h"
#include "domains/map/map_vision_ops.h"
#include "domains/systems/calendar.h"
#include "domains/systems/cata_scope_helpers.h"
#include "domains/systems/debug.h"
#include "domains/systems/messages.h"
#include "domains/systems/options.h"
#include "domains/systems/output_text.h"
#include "domains/systems/profiling.h"
#include "domains/systems/sounds.h"
#include "domains/vehicles/vehicle.h"
#include "domains/vehicles/vpart_position.h"
#include "domains/worldgen/weather.h"
#include "domains/worldgen/weather_type.h"
#include "legacy_frontends/game_windows.h"
#include "legacy_frontends/menus/live_view.h"
#include "legacy_frontends/tileset_bridge.h"
#include "legacy_frontends/uistate.h"
#include "session/input_replay.h"
#include "session/multiplayer/mp_client_conn.h"
#include "session/multiplayer/mp_gamestate.h"
#include "session/multiplayer/mp_world_session.h"
#include "sim/prompts/gameplay_bridge_port.h"
#include "sim/prompts/gameplay_prompt_port.h"
#include "sim/session/sim_ui_marshal_port.h"
#include "sim/session/viewport_presentation_port.h"
#include "sim/world/world_runtime.h"
#if defined(TILES)
    #include "core/android_ui_mode.h"
    #include "legacy_frontends/imgui/android_hud.h"
    #include "legacy_frontends/sdl/cata_tiles.h"
    #include "legacy_frontends/sdl/sdltiles.h"
    #include "legacy_frontends/sdl/sdltiles_android_async.h"
    #include "session/render_snapshot_types.h"
#endif

struct game_mid_step_render_key {
    int turn_ticks = 0;
    int moves = 0;
    tripoint_abs_ms u_abs;
    tripoint_rel_ms view_offset;
    tripoint_bub_ms ter_view_p;
    bool controlling_vehicle = false;
    bool vehicle_guidance = false;
    bool is_looking = false;
    int pos_z = 0;
    std::uint64_t seen_gen = 0;
    std::uint64_t vis_gen = 0;
    std::uint64_t light_gen = 0;
    bool trans_dirty = false;
    bool seen_dirty = false;
    bool light_dirty = false;
    bool floor_dirty = false;
    move_mode_id move_mode;
    int safe_mode = 0;
    bool auto_pickup = false;
    int veh_velocity = 0;
    int veh_cruise_velocity = 0;
    units::angle veh_turn_dir = 0_degrees;
    bool veh_has_turning_arc = false;
    std::uint64_t msg_rev = 0;
    bool has_undisplayed_msgs = false;
    std::size_t sct_size = 0;
    std::size_t footsteps_size = 0;
    bool has_open_menu = false;
    bool zones_open = false;
    int overlay_id = -1;
    int lighting_cond = 0;
    int tileset_zoom = 0;
    int vp_tile_w = 0;
    int vp_tile_h = 0;
    int vp_width = 0;
    int vp_height = 0;
    std::uint64_t render_rev = 0;

    bool operator==( const game_mid_step_render_key &rhs ) const noexcept {
        return std::tie( turn_ticks, moves, u_abs, view_offset, ter_view_p, controlling_vehicle,
                         vehicle_guidance, is_looking, pos_z, seen_gen, vis_gen, light_gen,
                         trans_dirty, seen_dirty, light_dirty, floor_dirty,
                         move_mode, safe_mode, auto_pickup, veh_velocity, veh_cruise_velocity,
                         veh_turn_dir, veh_has_turning_arc,
                         msg_rev, has_undisplayed_msgs, sct_size, footsteps_size, has_open_menu,
                         zones_open, overlay_id, lighting_cond,
                         tileset_zoom, vp_tile_w, vp_tile_h, vp_width, vp_height, render_rev ) ==
               std::tie( rhs.turn_ticks, rhs.moves, rhs.u_abs, rhs.view_offset, rhs.ter_view_p,
                         rhs.controlling_vehicle, rhs.vehicle_guidance, rhs.is_looking, rhs.pos_z,
                         rhs.seen_gen, rhs.vis_gen, rhs.light_gen,
                         rhs.trans_dirty, rhs.seen_dirty, rhs.light_dirty, rhs.floor_dirty,
                         rhs.move_mode, rhs.safe_mode, rhs.auto_pickup,
                         rhs.veh_velocity, rhs.veh_cruise_velocity,
                         rhs.veh_turn_dir, rhs.veh_has_turning_arc,
                         rhs.msg_rev, rhs.has_undisplayed_msgs, rhs.sct_size, rhs.footsteps_size,
                         rhs.has_open_menu, rhs.zones_open, rhs.overlay_id, rhs.lighting_cond,
                         rhs.tileset_zoom, rhs.vp_tile_w, rhs.vp_tile_h, rhs.vp_width,
                         rhs.vp_height, rhs.render_rev );
    }
};

struct game_mid_step_render_state {
    bool has_last_key = false;
    game_mid_step_render_key last_key;
    bool sidebar_throttled_pending = false;
    std::chrono::steady_clock::time_point last_sidebar_snapshot_pub{};
};

void delete_game_mid_step_render_state( game_mid_step_render_state *const state ) noexcept
{
    delete state;
}

namespace
{

double mid_step_slow_threshold_ms()
{
    static const double threshold = []() {
        const char *const raw = std::getenv( "CCB_SLOW_TURN_MS" );
        char *end = nullptr;
        const double val = ( raw != nullptr && raw[0] != '\0' ) ? std::strtod( raw, &end ) : 0.0;
        return ( end != raw && val > 0.0 ) ? val : 0.0;
    }
    ();
    return threshold;
}

game_mid_step_render_key build_mid_step_render_key(
    const game &g_inst, const Character &u, const map &m )
{
    const ccb::sim::WorldRuntime &rt = g_inst.runtime();
    const level_cache &ch = m.access_cache( u.posz() );
    game_mid_step_render_key key;
    key.turn_ticks = to_turn<int>( calendar::now( &rt ) );
    key.moves = u.get_moves();
    key.u_abs = u.pos_abs();
    key.view_offset = u.mind().view_offset;
    key.ter_view_p = g_inst.ter_view_p;
    key.controlling_vehicle = u.body_state().controlling_vehicle;
    key.vehicle_guidance = rt.sim_world()->vehicle_guidance;
    key.is_looking = rt.sim_world()->is_looking;
    key.pos_z = u.posz();
    key.seen_gen = m.seen_generation();
    key.vis_gen = ch.visibility_generation;
    key.light_gen = ch.lightmap_generation;
    key.trans_dirty = ch.transparency_cache_dirty.any();
    key.seen_dirty = ch.seen_cache_dirty;
    key.light_dirty = ch.lightmap_dirty;
    key.floor_dirty = ch.floor_cache_dirty;
    key.move_mode = u.current_movement_mode();
    key.safe_mode = static_cast<int>( rt.sim_world()->safe_mode );
    key.auto_pickup = options_manager::get_option<bool>( rt.options(), "AUTO_PICKUP" );
    if( key.controlling_vehicle ) {
        if( const optional_vpart_position vp = m.veh_at( u.pos_bub( m ) ) ) {
            const vehicle &veh = vp->vehicle();
            key.veh_velocity = veh.velocity;
            key.veh_cruise_velocity = veh.cruise_velocity;
            key.veh_turn_dir = veh.turn_dir;
            key.veh_has_turning_arc = veh.turning_arc.has_value();
        }
    }
    key.msg_rev = ccb::sim::messages::revision( &rt );
    key.has_undisplayed_msgs = ccb::sim::messages::has_undisplayed( &rt );
    key.sct_size = SCT.vSCT.size();
    key.footsteps_size = sounds::get_footstep_markers().size();
    key.has_open_menu = static_cast<bool>( uistate.open_menu );
    key.zones_open = rt.sim_world()->zones_manager_open;
    key.overlay_id = g_inst.displaying_overlays.has_value()
                     ? static_cast<int>( *g_inst.displaying_overlays )
                     : -1;
    key.lighting_cond = g_inst.displaying_lighting_condition;
#if defined(TILES)
    key.tileset_zoom = uistate.tileset_zoom;
    if( const std::shared_ptr<cata_tiles> ctx = load_tilecontext_safe() ) {
        const ccb::session::RenderViewportGeometry vp = ctx->latest_viewport_geometry();
        key.vp_tile_w = vp.tile_w;
        key.vp_tile_h = vp.tile_h;
        key.vp_width = vp.width;
        key.vp_height = vp.height;
    }
#endif
    key.render_rev = g_inst.render_state_revision();
    return key;
}

#if defined(TILES)
std::shared_ptr<const ccb::session::RenderWeatherSnapshot> capture_weather_overlay_snapshot(
    game &g_inst, map &here, avatar &u )
{
    if( !get_option<bool>( "ANIMATIONS" ) || !get_option<bool>( "ANIMATION_RAIN" ) ) {
        return nullptr;
    }
    const weather_type_id wid = g_inst.sim_world().weather.weather_id;
    const weather_animation_t &winfo = wid->weather_animation;
    if( winfo.symbol == NULL_UNICODE ) {
        return nullptr;
    }
    static thread_local std::shared_ptr<const ccb::session::RenderWeatherSnapshot> s_weather_cache;
    static thread_local std::chrono::steady_clock::time_point s_weather_last{};
    static thread_local weather_type_id s_weather_last_id;
    static thread_local int s_weather_last_z = 0;
    static thread_local std::mt19937 s_weather_rng( 0x5eed1234u );
    const auto now = std::chrono::steady_clock::now();
    const int weather_interval_ms = ccb::sim::session::is_activity_progress_active() ? 45 : 125;
    const bool due = !s_weather_cache || s_weather_last_id != wid ||
                     s_weather_last_z != g_inst.ter_view_p.z() ||
                     std::chrono::duration_cast<std::chrono::milliseconds>(
                         now - s_weather_last ).count() >= weather_interval_ms;
    if( !due ) {
        return s_weather_cache;
    }
    auto next_w = std::make_shared<ccb::session::RenderWeatherSnapshot>();
    next_w->anim_name = wid->tiles_animation;
    const ccb::sim::prompts::ScreenDims2D tdims =
        ccb::sim::prompts::gameplay_terrain_window_dims();
    const int tw_w = std::max( 1, tdims.width );
    const int tw_h = std::max( 1, tdims.height );
    const int total_view = MAX_VIEW_DISTANCE * 2 + 1;
    point iStart( tw_w > total_view ? ( tw_w - total_view ) / 2 : 0,
                  tw_h > total_view ? ( tw_h - total_view ) / 2 : 0 );
    point iEnd( tw_w > total_view ? tw_w - ( tw_w - total_view ) / 2 : tw_w,
                tw_h > total_view ? tw_h - ( tw_h - total_view ) / 2 : tw_h );
    if( g_inst.fullscreen ) {
        iStart = point::zero;
        iEnd = point( tw_w, tw_h );
    }
    const tripoint_bub_ms pos = u.pos_bub( here );
    point offset = u.mind().view_offset.xy().raw() +
                   point( -tw_w / 2 + pos.x(), -tw_h / 2 + pos.y() );
    if( ccb::sim::session::is_tileset_isometric() ) {
        iStart = point::zero;
        iEnd = point( MAPSIZE_X, MAPSIZE_Y );
        offset = point::zero;
    }
    const int drop_count = ( iEnd.x > iStart.x && iEnd.y > iStart.y )
                           ? static_cast<int>( iEnd.x * iEnd.y * winfo.factor )
                           : 0;
    const visibility_variables &vcache = here.get_visibility_variables_cache();
    const auto &vis = here.get_cache_ref( pos.z() ).visibility_cache;
    creature_tracker &creatures = get_creature_tracker();
    const auto roll = [&]( int lo, int hi ) {
        if( lo > hi ) {
            std::swap( lo, hi );
        }
        return std::uniform_int_distribution<int>( lo, hi )( s_weather_rng );
    };
    for( int i = 0; i < drop_count; ++i ) {
        const point rpt( roll( iStart.x, iEnd.x - 1 ), roll( iStart.y, iEnd.y - 1 ) );
        const point mpt( rpt + offset );
        const tripoint_bub_ms mp( mpt.x, mpt.y, pos.z() );
        if( here.inbounds( mp ) && here.is_outside( mp ) &&
            here.has_flag( ter_furn_flag::TFLAG_NO_FLOOR, mp + tripoint::above ) &&
            ccb::domains::maps::get_visibility( here, vis[mp.x()][mp.y()], vcache ) ==
            visibility_type::CLEAR && !creatures.creature_at( mp, true ) ) {
            next_w->vdrops.emplace_back( rpt.x, rpt.y );
        }
    }
    s_weather_cache = std::move( next_w );
    s_weather_last = now;
    s_weather_last_id = wid;
    s_weather_last_z = g_inst.ter_view_p.z();
    return s_weather_cache;
}
#endif

} // namespace

bool game::should_skip_mid_step_render( const Character &u, const map &m ) const
{
    if( snapshot_throttled_pending_ || queue_screenshot || !mid_step_render_state_ ||
        mid_step_render_state_->sidebar_throttled_pending ||
        !mid_step_render_state_->has_last_key ) {
        return false;
    }
    return build_mid_step_render_key( *this, u, m ) == mid_step_render_state_->last_key;
}

void game::flush_throttled_render_snapshot_if_pending()
{
    const bool sidebar_ready_to_flush =
        mid_step_render_state_ && mid_step_render_state_->sidebar_throttled_pending &&
        ( ccb::sim::session::is_top_level_input_ready() ||
          mid_step_render_state_->last_sidebar_snapshot_pub.time_since_epoch().count() == 0 ||
          std::chrono::duration_cast<std::chrono::milliseconds>(
              std::chrono::steady_clock::now() -
              mid_step_render_state_->last_sidebar_snapshot_pub ).count() >= 64 );
    if( skip_mid_step_render ) {
        snapshot_throttled_pending_ = false;
        if( mid_step_render_state_ ) {
            mid_step_render_state_->sidebar_throttled_pending = false;
        }
        return;
    }
    if( !snapshot_throttled_pending_ && !sidebar_ready_to_flush ) {
        return;
    }
    snapshot_throttled_pending_ = false;
    if( mid_step_render_state_ ) {
        mid_step_render_state_->sidebar_throttled_pending = false;
    }
    if( ccb::sim::session::on_sim_thread() &&
        ccb::legacy_frontends::is_tileset_render_active() ) {
        map &here = runtime().current_map();
        ccb::domains::maps::build_map_cache( here, sim_world().u.posz() );
        here.update_visibility_cache( sim_world().u.posz() );
        if( game_windows( *this ).liveview ) {
            game_windows( *this ).liveview->refresh_if_enabled( here );
        }
        publish_gameplay_render_snapshot( /*map_cache_ready=*/true, /*refresh_sidebar=*/true );
        ccb::sim::session::request_viewport_invalidation_from_sim();
    }
}

void game::publish_gameplay_render_snapshot( const bool map_cache_ready,
        const bool refresh_sidebar )
{
#if defined(TILES)
    if( test_mode || !use_tiles || !tilecontext ) {
        snapshot_throttled_pending_ = false;
        return;
    }
    map &here = runtime().current_map();
    avatar &u = sim_world().u;
    const double slow_ms = mid_step_slow_threshold_ms();
    const auto t0 = slow_ms > 0.0 ? std::chrono::steady_clock::now()
                    : std::chrono::steady_clock::time_point{};
    auto stage = t0;
    auto mark = [&]( double & slot ) {
        if( slow_ms > 0.0 ) {
            const auto now = std::chrono::steady_clock::now();
            slot += std::chrono::duration<double, std::milli>( now - stage ).count();
            stage = now;
        }
    };
    double cache_ms = 0.0;
    double sidebar_ms = 0.0;
    double weather_ms = 0.0;
    double snap_ms = 0.0;
    try_activate_zone_sort_viewport();
    const restore_on_out_of_scope restore_view_offset( u.mind().view_offset );
    const ccb::domains::character::zone_sort_viewport_t &zone_viewport =
        ccb::domains::character::player_session( u ).zone_sort_viewport;
    if( zone_viewport.active ) {
        u.mind().view_offset = here.get_bub( zone_viewport.center ) - u.pos_bub( here );
    }
    const int prev_z = u.posz();
    ter_view_p = u.pos_bub( here ) + u.mind().view_offset;
    ter_view_p.z() = std::clamp( ter_view_p.z(), here.min_z(), here.max_z() );
    if( !map_cache_ready || ter_view_p.z() != prev_z ) {
        ccb::domains::maps::build_map_cache( here, ter_view_p.z() );
        here.update_visibility_cache( ter_view_p.z() );
    }
    mark( cache_ms );
    std::shared_ptr<ccb::session::RenderSidebarSnapshot> sidebar;
    if( refresh_sidebar ) {
#if defined(__ANDROID__)
        if( android_ui_mode::is_new_ui_build() ) {
            android_hud::publish_snapshot( u, static_cast<int>( sim_world().safe_mode ) );
        } else {
            sidebar = std::make_shared<ccb::session::RenderSidebarSnapshot>();
            ScopedSidebarCapture cap( *sidebar );
            draw_panels( true );
        }
#else
        sidebar = std::make_shared<ccb::session::RenderSidebarSnapshot>();
        ScopedSidebarCapture cap( *sidebar );
        draw_panels( true );
#endif
        if( !mid_step_render_state_ ) {
            mid_step_render_state_.reset( new game_mid_step_render_state() );
        }
        mid_step_render_state_->sidebar_throttled_pending = false;
        mid_step_render_state_->last_sidebar_snapshot_pub = std::chrono::steady_clock::now();
    }
    sdltiles_shared::publish_android_top_level_sim_state( *this, u, here );
    mark( sidebar_ms );
    std::shared_ptr<const ccb::session::RenderWeatherSnapshot> weather_snap =
        capture_weather_overlay_snapshot( *this, here, u );
    mark( weather_ms );
    if( const std::shared_ptr<cata_tiles> ctx = load_tilecontext_safe() ) {
        ctx->capture_sim_snapshot_async(
            ter_view_p, std::move( sidebar ), std::move( weather_snap ) );
    }
    mark( snap_ms );
    if( slow_ms > 0.0 ) {
        const double total_ms = cache_ms + sidebar_ms + weather_ms + snap_ms;
        if( total_ms >= slow_ms ) {
            DebugLog( D_WARNING, D_MAIN )
                    << "slow render_mid_step_detail: total_ms=" << total_ms
                    << " cache_ms=" << cache_ms
                    << " sidebar_ms=" << sidebar_ms
                    << " weather_ms=" << weather_ms
                    << " snap_ms=" << snap_ms;
        }
    }
    snapshot_throttled_pending_ = false;
    last_mid_step_snapshot_pub_ = std::chrono::steady_clock::now();
#else
    ( void )map_cache_ready;
    ( void )refresh_sidebar;
    snapshot_throttled_pending_ = false;
#endif
}

void game::render_mid_step( Character &u, map &m, tripoint_bub_ms &last_memorized_pos )
{
    CATA_PROFILE_SCOPE_NAMED( "game.mid_step" );
    observe_sim_frontier_position( *this );
    flush_pending_world_ui_requests_to_uistate( runtime() );
    ccb::domains::maps::build_map_cache( m, u.posz() );

    const bool slowed_time = sim_world().uquit == QUIT_NO &&
                             std::max( u.get_speed(), 100 ) * 2 < u.get_moves();
    ccb::sim::session::set_time_slowed_hint( slowed_time );

    const bool skip_snapshot = skip_mid_step_render || should_skip_mid_step_render( u, m );
    bool throttled = false;
    const auto refresh_vis_and_liveview = [&]() {
        m.update_visibility_cache( u.posz() );
        if( game_windows( *this ).liveview ) {
            game_windows( *this ).liveview->refresh_if_enabled( m );
        }
    };
    if( !skip_snapshot ) {
        wait_popup_reset();
        const bool on_sim = ccb::sim::session::on_sim_thread();
        const bool tileset_active = on_sim && ccb::legacy_frontends::is_tileset_render_active();
        const bool allow_throttle =
            tileset_active && !input_replay::is_recording() && !input_replay::is_replaying();
        const bool within_budget =
            last_mid_step_snapshot_pub_.time_since_epoch().count() != 0 &&
            std::chrono::duration_cast<std::chrono::milliseconds>(
                std::chrono::steady_clock::now() - last_mid_step_snapshot_pub_ ).count() < 16;
        const bool hot_input_pending =
            ccb::sim::session::has_queued_hot_gameplay_input() ||
            ccb::sim::session::peek_key_interrupt_from_sim();
        if( allow_throttle && hot_input_pending && !queue_screenshot && within_budget ) {
            snapshot_throttled_pending_ = true;
            throttled = true;
        } else if( tileset_active ) {
            refresh_vis_and_liveview();
            const bool burst_driving_or_input =
                allow_throttle && !queue_screenshot &&
                ( hot_input_pending || u.body_state().controlling_vehicle );
            const bool sidebar_within_budget =
                burst_driving_or_input && mid_step_render_state_ &&
                mid_step_render_state_->last_sidebar_snapshot_pub.time_since_epoch().count() != 0 &&
                std::chrono::duration_cast<std::chrono::milliseconds>(
                    std::chrono::steady_clock::now() -
                    mid_step_render_state_->last_sidebar_snapshot_pub ).count() < 64;
            if( sidebar_within_budget ) {
                mid_step_render_state_->sidebar_throttled_pending = true;
            }
            publish_gameplay_render_snapshot( /*map_cache_ready=*/true, !sidebar_within_budget );
            ccb::sim::session::request_viewport_invalidation_from_sim();
        } else if( on_sim ) {
            refresh_vis_and_liveview();
            ccb::sim::prompts::redraw_gameplay_ui();
        } else {
            refresh_vis_and_liveview();
            const bool input_owns_redraw = options_manager::get_option<bool>( runtime().options(),
                                           "ANIMATIONS" ) &&
                                           !u.has_destination() &&
                                           !ccb::domains::character::has_destination_activity( u ) &&
                                           !uistate.open_menu &&
                                           !cata_mp::is_hosting( *runtime().multiplayer_session() ) &&
                                           !cata_mp::is_client_mode( *runtime().multiplayer_session() );
            if( input_owns_redraw && !queue_screenshot ) {
                ccb::sim::session::invalidate_main_ui();
            } else {
                ccb::sim::prompts::redraw_gameplay_ui();
            }
        }
    } else {
        refresh_vis_and_liveview();
    }

    const tripoint_bub_ms mem_pos = u.pos_bub( m );
    if( mem_pos != last_memorized_pos ) {
        ccb::domains::maps::update_map_memory( m, u );
        last_memorized_pos = mem_pos;
    }

    if( !throttled && !skip_snapshot ) {
        if( !mid_step_render_state_ ) {
            mid_step_render_state_.reset( new game_mid_step_render_state() );
        }
        mid_step_render_state_->last_key = build_mid_step_render_key( *this, u, m );
        mid_step_render_state_->has_last_key = true;
    } else if( throttled && mid_step_render_state_ ) {
        mid_step_render_state_->has_last_key = false;
    }
}
