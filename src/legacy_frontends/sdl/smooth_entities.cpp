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

struct smooth_entities_state {
    std::unordered_map<std::uintptr_t, smooth_actor_track> creatures;
    std::unordered_map<std::uintptr_t, smooth_actor_track> vehicles;
    uint64_t frame_id = 0;
    int64_t now_ms = 0;
    int64_t dt_ms = 0;
    double alpha = 0.0;
    double cam_dx = 0.0;
    double cam_dy = 0.0;
    point cam_pan_px;
    int tile_w = 0;
    int tile_h = 0;
    bool iso = false;
    bool any_active = false;
    std::optional<int64_t> independent_last_ms;
};

smooth_entities_state g_entities;

void prune_stale_tracks( std::unordered_map<std::uintptr_t, smooth_actor_track> &tracks,
                         const int64_t now_ms )
{
    for( auto it = tracks.begin(); it != tracks.end(); ) {
        if( now_ms - it->second.last_seen_ms > 350 ) {
            it = tracks.erase( it );
        } else {
            ++it;
        }
    }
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

point advance_actor_track(
    std::unordered_map<std::uintptr_t, smooth_actor_track> &tracks,
    const std::uintptr_t key, const tripoint_abs_ms &target_abs,
    const double snap_dist_tiles, const bool lock_to_camera,
    const std::optional<tripoint_abs_ms> &prev_abs = std::nullopt )
{
    if( !smooth_entities_enabled() || key == 0 ||
        g_entities.tile_w <= 0 || g_entities.tile_h <= 0 ) {
        return point::zero;
    }
    smooth_actor_track &track = tracks[key];
    if( track.last_frame_id == g_entities.frame_id ) {
        return track.cached_offset_px;
    }
    const double tx = static_cast<double>( target_abs.x() );
    const double ty = static_cast<double>( target_abs.y() );
    const bool first_seen = track.last_frame_id == 0;
    if( first_seen && prev_abs && *prev_abs != target_abs && prev_abs->z() == target_abs.z() ) {
        const double px = static_cast<double>( prev_abs->x() );
        const double py = static_cast<double>( prev_abs->y() );
        if( std::hypot( tx - px, ty - py ) <= snap_dist_tiles ) {
            track.cur_x = px;
            track.cur_y = py;
            track.last_z = prev_abs->z();
        } else {
            track.cur_x = tx;
            track.cur_y = ty;
            track.last_z = target_abs.z();
        }
    }
    const bool need_snap = ( first_seen && ( !prev_abs || *prev_abs == target_abs ) ) ||
                           target_abs.z() != track.last_z ||
                           std::hypot( tx - track.cur_x, ty - track.cur_y ) > snap_dist_tiles;
    track.last_frame_id = g_entities.frame_id;
    track.last_seen_ms = g_entities.now_ms;
    track.last_z = target_abs.z();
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

    // Exact cancellation with smooth camera pan prevents 1px rounding shimmer
    // on @ and the driven vehicle while both advance from the same clock.
    if( lock_to_camera && g_entities.cam_pan_px != point::zero &&
        std::abs( ex + g_entities.cam_dx ) < 0.02 &&
        std::abs( ey + g_entities.cam_dy ) < 0.02 ) {
        track.active = true;
        track.cached_offset_px = -g_entities.cam_pan_px;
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
    g_entities.cam_pan_px = cam_frame.pan_px;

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

void smooth_creature_snap_to( const std::uintptr_t key, const tripoint_abs_ms &target_abs )
{
    if( key == 0 || !smooth_entities_enabled() ) {
        return;
    }
    smooth_actor_track &track = g_entities.creatures[key];
    track.cur_x = static_cast<double>( target_abs.x() );
    track.cur_y = static_cast<double>( target_abs.y() );
    track.last_z = target_abs.z();
    track.last_frame_id = g_entities.frame_id;
    track.last_seen_ms = g_entities.now_ms;
    track.cached_offset_px = point::zero;
    track.active = false;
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

bool smooth_entities_active()
{
    return smooth_entities_enabled() && g_entities.any_active;
}

void smooth_entities_snap_all()
{
    g_entities.creatures.clear();
    g_entities.vehicles.clear();
    g_entities.any_active = false;
    g_entities.independent_last_ms.reset();
}

void reset_smooth_entities()
{
    smooth_entities_snap_all();
    g_entities.frame_id = 0;
}
