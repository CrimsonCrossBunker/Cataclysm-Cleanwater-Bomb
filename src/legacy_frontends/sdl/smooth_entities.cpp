#include "legacy_frontends/sdl/smooth_entities.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <optional>
#include <unordered_map>

#include "domains/systems/cached_options.h"
#include "legacy_frontends/legacy_world_globals.h"
#include "legacy_frontends/sdl/frame_clock.h"

namespace
{

struct smooth_actor_track {
    double cur_x = 0.0;
    double cur_y = 0.0;
    int last_z = 0;
    uint64_t last_frame_id = 0;
    int64_t last_seen_ms = 0;
    point cached_offset_px;
    bool active = false;
};

struct smooth_angle_track {
    double cur_deg = 0.0;
    uint64_t last_frame_id = 0;
    int64_t last_seen_ms = 0;
    double cached_deg = 0.0;
    bool active = false;
};

struct smooth_entities_state {
    std::unordered_map<std::uintptr_t, smooth_actor_track> creatures;
    std::unordered_map<std::uintptr_t, smooth_actor_track> vehicles;
    std::unordered_map<std::uintptr_t, smooth_angle_track> vehicle_angles;
    uint64_t frame_id = 0;
    int64_t now_ms = 0;
    int64_t dt_ms = 0;
    double alpha = 0.0;
    double cam_dx = 0.0;
    double cam_dy = 0.0;
    double cam_total_dx = 0.0;
    double cam_total_dy = 0.0;
    point cam_pan_px;
    point cam_motion_pan_px;
    int tile_w = 0;
    int tile_h = 0;
    bool iso = false;
    bool any_active = false;
    std::optional<int64_t> independent_last_ms;
};

smooth_entities_state g_entities;

template<typename TrackMap>
void prune_stale_tracks( TrackMap &tracks, const int64_t now_ms )
{
    for( auto it = tracks.begin(); it != tracks.end(); ) {
        if( now_ms - it->second.last_seen_ms > 350 ) {
            it = tracks.erase( it );
        } else {
            ++it;
        }
    }
}

double wrap_angle_delta_deg( const double delta )
{
    double d = std::fmod( delta + 180.0, 360.0 );
    if( d < 0.0 ) {
        d += 360.0;
    }
    return d - 180.0;
}

double normalize_angle_360( const double deg )
{
    double d = std::fmod( deg, 360.0 );
    if( d < 0.0 ) {
        d += 360.0;
    }
    return d;
}

point offset_tiles_to_px( const double ex, const double ey, const int tile_w,
                          const int tile_h, const bool iso, bool &out_settled )
{
    const double px = iso ? ( ex + ey ) * tile_w * 0.5 : ex * tile_w;
    const double py = iso ? ( ey - ex ) * tile_w * 0.25 : ey * tile_h;
    if( std::abs( px ) < 0.45 && std::abs( py ) < 0.45 ) {
        out_settled = true;
        return point::zero;
    }
    out_settled = false;
    return point( static_cast<int>( std::lround( px ) ),
                  static_cast<int>( std::lround( py ) ) );
}

point advance_actor_track_with_base(
    std::unordered_map<std::uintptr_t, smooth_actor_track> &tracks,
    const std::uintptr_t key, const double base_x, const double base_y,
    const double tx, const double ty, const int target_z,
    const double snap_dist_tiles, const bool lock_to_camera,
    const bool has_prev, const double prev_x, const double prev_y, const int prev_z )
{
    if( g_entities.tile_w <= 0 || g_entities.tile_h <= 0 ) {
        return point::zero;
    }
    const auto resolve_display_offset = [&]( const double rel_x, const double rel_y ) -> point {
        if( lock_to_camera && g_entities.cam_pan_px != point::zero &&
            std::abs( rel_x + g_entities.cam_total_dx ) < 0.02 &&
            std::abs( rel_y + g_entities.cam_total_dy ) < 0.02 )
        {
            return -g_entities.cam_pan_px;
        }
        bool unused_settled = false;
        return offset_tiles_to_px(
            rel_x, rel_y, g_entities.tile_w, g_entities.tile_h, g_entities.iso,
            unused_settled );
    };
    if( !smooth_entities_enabled() || key == 0 ) {
        return resolve_display_offset( tx - base_x, ty - base_y );
    }
    smooth_actor_track &track = tracks[key];
    if( track.last_frame_id == g_entities.frame_id ) {
        return track.cached_offset_px;
    }
    const bool first_seen = track.last_frame_id == 0;
    const bool prev_differs = has_prev && prev_z == target_z &&
                              ( std::abs( prev_x - tx ) > 1e-6 || std::abs( prev_y - ty ) > 1e-6 );
    if( first_seen && prev_differs ) {
        if( std::hypot( tx - prev_x, ty - prev_y ) <= snap_dist_tiles ) {
            track.cur_x = prev_x;
            track.cur_y = prev_y;
            track.last_z = prev_z;
        } else {
            track.cur_x = tx;
            track.cur_y = ty;
            track.last_z = target_z;
        }
    }
    const bool need_snap = ( first_seen && !prev_differs ) ||
                           target_z != track.last_z ||
                           std::hypot( tx - track.cur_x, ty - track.cur_y ) > snap_dist_tiles;
    track.last_frame_id = g_entities.frame_id;
    track.last_seen_ms = g_entities.now_ms;
    track.last_z = target_z;
    if( need_snap ) {
        track.cur_x = tx;
        track.cur_y = ty;
        track.active = false;
        track.cached_offset_px = resolve_display_offset( tx - base_x, ty - base_y );
        return track.cached_offset_px;
    }

    const ccb::frame_clock::vec2d lerped = ccb::frame_clock::lerp_vec2d(
    { track.cur_x, track.cur_y }, { tx, ty }, g_entities.alpha );
    track.cur_x = lerped.x;
    track.cur_y = lerped.y;
    bool settled = false;
    ( void )offset_tiles_to_px(
        track.cur_x - tx, track.cur_y - ty, g_entities.tile_w, g_entities.tile_h, g_entities.iso,
        settled );
    if( settled ) {
        track.cur_x = tx;
        track.cur_y = ty;
        track.active = false;
        track.cached_offset_px = resolve_display_offset( tx - base_x, ty - base_y );
        return track.cached_offset_px;
    }
    track.active = true;
    track.cached_offset_px = resolve_display_offset( track.cur_x - base_x, track.cur_y - base_y );
    g_entities.any_active = true;
    return track.cached_offset_px;
}

point advance_actor_track_exact(
    std::unordered_map<std::uintptr_t, smooth_actor_track> &tracks,
    const std::uintptr_t key, const double tx, const double ty, const int target_z,
    const double snap_dist_tiles, const bool lock_to_camera,
    const bool has_prev, const double prev_x, const double prev_y, const int prev_z )
{
    if( !smooth_entities_enabled() || key == 0 ||
        g_entities.tile_w <= 0 || g_entities.tile_h <= 0 ) {
        return point::zero;
    }
    smooth_actor_track &track = tracks[key];
    if( track.last_frame_id == g_entities.frame_id ) {
        return track.cached_offset_px;
    }
    const bool first_seen = track.last_frame_id == 0;
    const bool prev_differs = has_prev && prev_z == target_z &&
                              ( std::abs( prev_x - tx ) > 1e-6 || std::abs( prev_y - ty ) > 1e-6 );
    if( first_seen && prev_differs ) {
        if( std::hypot( tx - prev_x, ty - prev_y ) <= snap_dist_tiles ) {
            track.cur_x = prev_x;
            track.cur_y = prev_y;
            track.last_z = prev_z;
        } else {
            track.cur_x = tx;
            track.cur_y = ty;
            track.last_z = target_z;
        }
    }
    const bool need_snap = ( first_seen && !prev_differs ) ||
                           target_z != track.last_z ||
                           std::hypot( tx - track.cur_x, ty - track.cur_y ) > snap_dist_tiles;
    track.last_frame_id = g_entities.frame_id;
    track.last_seen_ms = g_entities.now_ms;
    track.last_z = target_z;
    if( need_snap ) {
        track.cur_x = tx;
        track.cur_y = ty;
        track.active = false;
        track.cached_offset_px = point::zero;
        return point::zero;
    }

    const ccb::frame_clock::vec2d lerped = ccb::frame_clock::lerp_vec2d(
    { track.cur_x, track.cur_y }, { tx, ty }, g_entities.alpha );
    track.cur_x = lerped.x;
    track.cur_y = lerped.y;
    const double ex = track.cur_x - tx;
    const double ey = track.cur_y - ty;

    // Exact cancellation with smooth camera motion pan prevents 1px rounding shimmer
    // on @ and the driven vehicle while both advance from the same clock and anchor.
    if( lock_to_camera && g_entities.cam_motion_pan_px != point::zero &&
        std::abs( ex + g_entities.cam_dx ) < 0.02 &&
        std::abs( ey + g_entities.cam_dy ) < 0.02 ) {
        track.active = true;
        track.cached_offset_px = -g_entities.cam_motion_pan_px;
        g_entities.any_active = true;
        return track.cached_offset_px;
    }

    bool settled = false;
    const point px_off = offset_tiles_to_px(
                             ex, ey, g_entities.tile_w, g_entities.tile_h, g_entities.iso, settled );
    if( settled ) {
        track.cur_x = tx;
        track.cur_y = ty;
        track.active = false;
        track.cached_offset_px = point::zero;
        return point::zero;
    }
    track.active = true;
    track.cached_offset_px = px_off;
    g_entities.any_active = true;
    return track.cached_offset_px;
}

point advance_actor_track(
    std::unordered_map<std::uintptr_t, smooth_actor_track> &tracks,
    const std::uintptr_t key, const tripoint_abs_ms &target_abs,
    const double snap_dist_tiles, const bool lock_to_camera,
    const std::optional<tripoint_abs_ms> &prev_abs = std::nullopt )
{
    return advance_actor_track_exact(
               tracks, key,
               static_cast<double>( target_abs.x() ), static_cast<double>( target_abs.y() ),
               target_abs.z(), snap_dist_tiles, lock_to_camera,
               prev_abs.has_value(),
               prev_abs ? static_cast<double>( prev_abs->x() ) : 0.0,
               prev_abs ? static_cast<double>( prev_abs->y() ) : 0.0,
               prev_abs ? prev_abs->z() : target_abs.z() );
}

} // namespace

bool smooth_entities_enabled()
{
    return !test_mode && get_option<bool>( "ANIMATIONS" ) &&
           get_option<bool>( "SMOOTH_ENTITIES" );
}

void smooth_entities_begin_frame(
    const smooth_camera_frame_info &cam_frame, const int tile_w, const int tile_h, const bool iso )
{
    if( !smooth_entities_enabled() ) {
        reset_smooth_entities();
        return;
    }
    ++g_entities.frame_id;
    if( g_entities.frame_id == 0 ) {
        g_entities.frame_id = 1;
    }
    const int64_t now_ms = cam_frame.now_ms > 0 ? cam_frame.now_ms : ccb::frame_clock::now_ms();
    g_entities.now_ms = now_ms;
    g_entities.tile_w = tile_w;
    g_entities.tile_h = tile_h;
    g_entities.iso = iso;
    g_entities.cam_dx = cam_frame.cam_dx;
    g_entities.cam_dy = cam_frame.cam_dy;
    g_entities.cam_total_dx = cam_frame.total_cam_dx;
    g_entities.cam_total_dy = cam_frame.total_cam_dy;
    g_entities.cam_pan_px = cam_frame.pan_px;
    g_entities.cam_motion_pan_px = cam_frame.motion_pan_px;

    int64_t dt_ms = 0;
    if( cam_frame.pan_active ) {
        dt_ms = cam_frame.dt_ms;
        g_entities.independent_last_ms = now_ms;
    } else if( g_entities.any_active ) {
        if( g_entities.independent_last_ms ) {
            dt_ms = std::clamp<int64_t>( now_ms - *g_entities.independent_last_ms, 0, 50 );
        }
        g_entities.independent_last_ms = now_ms;
    } else {
        g_entities.independent_last_ms = now_ms;
    }
    g_entities.dt_ms = dt_ms;
    const double tau = std::max( 10.0, static_cast<double>( get_option<int>( "SMOOTH_CAMERA_TIME" ) ) );
    g_entities.alpha = dt_ms > 0 ? ( 1.0 - std::exp( -static_cast<double>( dt_ms ) / tau ) ) : 0.0;
    g_entities.any_active = false;

    prune_stale_tracks( g_entities.creatures, g_entities.now_ms );
    prune_stale_tracks( g_entities.vehicles, g_entities.now_ms );
    prune_stale_tracks( g_entities.vehicle_angles, g_entities.now_ms );
}

point smooth_subtile_offset_px(
    const double dx, const double dy, const int tile_w, const int tile_h, const bool iso )
{
    if( tile_w <= 0 || tile_h <= 0 ) {
        return point::zero;
    }
    bool unused_settled = false;
    return offset_tiles_to_px( dx, dy, tile_w, tile_h, iso, unused_settled );
}

point smooth_subtile_offset_px( const double dx, const double dy )
{
    return smooth_subtile_offset_px( dx, dy, g_entities.tile_w, g_entities.tile_h, g_entities.iso );
}

point smooth_creature_offset_px(
    const std::uintptr_t key, const tripoint_abs_ms &target_abs, const bool is_camera_target )
{
    return advance_actor_track(
               g_entities.creatures, key, target_abs, 8.0, is_camera_target );
}

point smooth_creature_offset_px_snapshot(
    const std::uint64_t stable_id, const tripoint_abs_ms &prev_abs,
    const tripoint_abs_ms &target_abs, const bool is_camera_target )
{
    return advance_actor_track(
               g_entities.creatures, static_cast<std::uintptr_t>( stable_id ), target_abs, 8.0,
               is_camera_target, prev_abs );
}

point smooth_creature_offset_px_exact(
    const std::uint64_t stable_id, const tripoint_abs_ms &prev_abs,
    const double prev_subtile_dx, const double prev_subtile_dy,
    const tripoint_abs_ms &target_abs,
    const double subtile_dx, const double subtile_dy, const bool is_camera_target )
{
    const double base_x = static_cast<double>( target_abs.x() );
    const double base_y = static_cast<double>( target_abs.y() );
    return advance_actor_track_with_base(
               g_entities.creatures, static_cast<std::uintptr_t>( stable_id ),
               base_x, base_y,
               base_x + subtile_dx, base_y + subtile_dy, target_abs.z(),
               8.0, is_camera_target, true,
               static_cast<double>( prev_abs.x() ) + prev_subtile_dx,
               static_cast<double>( prev_abs.y() ) + prev_subtile_dy,
               prev_abs.z() );
}

void smooth_creature_snap_to_exact( const std::uintptr_t key, const double x, const double y,
                                    const int z )
{
    if( key == 0 || !smooth_entities_enabled() ) {
        return;
    }
    smooth_actor_track &track = g_entities.creatures[key];
    track.cur_x = x;
    track.cur_y = y;
    track.last_z = z;
    track.last_frame_id = g_entities.frame_id;
    track.last_seen_ms = g_entities.now_ms;
    track.cached_offset_px = point::zero;
    track.active = false;
}

void smooth_creature_snap_to( const std::uintptr_t key, const tripoint_abs_ms &target_abs )
{
    smooth_creature_snap_to_exact(
        key, static_cast<double>( target_abs.x() ), static_cast<double>( target_abs.y() ),
        target_abs.z() );
}

point smooth_vehicle_offset_px(
    const std::uintptr_t key, const tripoint_abs_ms &target_abs, const bool is_player_vehicle )
{
    return advance_actor_track(
               g_entities.vehicles, key, target_abs, 10.0, is_player_vehicle );
}

point smooth_vehicle_offset_px_snapshot(
    const std::uint64_t stable_id, const tripoint_abs_ms &prev_abs,
    const tripoint_abs_ms &target_abs, const bool is_player_vehicle )
{
    return advance_actor_track(
               g_entities.vehicles, static_cast<std::uintptr_t>( stable_id ), target_abs, 10.0,
               is_player_vehicle, prev_abs );
}

point smooth_vehicle_offset_px_exact(
    const std::uint64_t stable_id, const double prev_x, const double prev_y,
    const double target_x, const double target_y, const int target_z,
    const bool is_player_vehicle )
{
    return advance_actor_track_exact(
               g_entities.vehicles, static_cast<std::uintptr_t>( stable_id ),
               target_x, target_y, target_z, 10.0, is_player_vehicle,
               true, prev_x, prev_y, target_z );
}

double smooth_vehicle_angle_deg_exact(
    const std::uint64_t stable_id, const double prev_face_deg, const double face_deg,
    const bool is_player_vehicle )
{
    ( void )is_player_vehicle;
    const double target_deg = normalize_angle_360( face_deg );
    if( !smooth_entities_enabled() || stable_id == 0 ) {
        return target_deg;
    }
    const std::uintptr_t key = static_cast<std::uintptr_t>( stable_id );
    smooth_angle_track &track = g_entities.vehicle_angles[key];
    if( track.last_frame_id == g_entities.frame_id ) {
        return track.cached_deg;
    }
    const bool first_seen = track.last_frame_id == 0;
    const double prev_norm = normalize_angle_360( prev_face_deg );
    const double init_delta = wrap_angle_delta_deg( target_deg - prev_norm );
    const bool prev_differs = std::abs( init_delta ) > 1e-4 && std::abs( init_delta ) <= 179.0;
    if( first_seen ) {
        track.cur_deg = prev_differs ? prev_norm : target_deg;
    }
    track.last_frame_id = g_entities.frame_id;
    track.last_seen_ms = g_entities.now_ms;

    if( first_seen && !prev_differs ) {
        track.cur_deg = target_deg;
        track.cached_deg = target_deg;
        track.active = false;
        return target_deg;
    }

    const double shortest_delta = wrap_angle_delta_deg( target_deg - track.cur_deg );
    track.cur_deg = normalize_angle_360( track.cur_deg + shortest_delta * g_entities.alpha );
    const double remaining = wrap_angle_delta_deg( target_deg - track.cur_deg );
    if( std::abs( remaining ) < 0.08 ) {
        track.cur_deg = target_deg;
        track.cached_deg = target_deg;
        track.active = false;
        return target_deg;
    }
    track.active = true;
    track.cached_deg = track.cur_deg;
    g_entities.any_active = true;
    return track.cached_deg;
}

bool smooth_entities_active()
{
    return smooth_entities_enabled() && g_entities.any_active;
}

void smooth_entities_snap_all()
{
    g_entities.creatures.clear();
    g_entities.vehicles.clear();
    g_entities.vehicle_angles.clear();
    g_entities.any_active = false;
    g_entities.independent_last_ms.reset();
}

void reset_smooth_entities()
{
    smooth_entities_snap_all();
    g_entities.frame_id = 0;
}
