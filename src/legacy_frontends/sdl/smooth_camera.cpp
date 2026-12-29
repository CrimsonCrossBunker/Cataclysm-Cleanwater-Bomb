#include "legacy_frontends/sdl/smooth_camera.h"

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <optional>

#include "domains/systems/cached_options.h"
#include "domains/systems/options.h"
#include "legacy_frontends/legacy_world_globals.h"
#include "legacy_frontends/sdl/frame_clock.h"

namespace
{

constexpr std::array<int, 12> kSmoothZoomLevels = {
    4, 6, 8, 10, 12, 16, 20, 24, 32, 40, 48, 64
};
constexpr int kDefaultZoomScale = 16;
constexpr int64_t kStaleGlideGapMs = 350;

int64_t now_steady_ms()
{
    return ccb::frame_clock::now_ms();
}

int64_t next_capped_dt_ms( std::optional<int64_t> &last_ms, int64_t &out_now_ms )
{
    out_now_ms = now_steady_ms();
    if( !last_ms ) {
        last_ms = out_now_ms;
        return 0;
    }
    const int64_t dt_raw = out_now_ms - *last_ms;
    last_ms = out_now_ms;
    return std::clamp<int64_t>( dt_raw, 0, 50 );
}

int64_t next_capped_dt_ms( std::optional<int64_t> &last_ms )
{
    int64_t dummy_now = 0;
    return next_capped_dt_ms( last_ms, dummy_now );
}

struct smooth_pan_channel {
    bool initialized = false;
    double cur_x = 0.0;
    double cur_y = 0.0;
    int last_z = 0;
    bool active = false;
    std::optional<int64_t> last_ms;
    smooth_camera_frame_info last_frame;

    void reset() {
        initialized = false;
        active = false;
        last_ms.reset();
        last_frame = {};
    }

    point advance( const double center_x, const double center_y, const int target_z,
                   const double snap_dist_tiles, const int tile_w, const int tile_h,
                   const bool iso, const double subtile_dx = 0.0, const double subtile_dy = 0.0 ) {
        const int64_t now_ms = now_steady_ms();
        const double target_x = center_x + subtile_dx;
        const double target_y = center_y + subtile_dy;
        const auto project_px = [tile_w, tile_h, iso]( const double dx, const double dy ) {
            const double px = iso ? ( dx + dy ) * tile_w * 0.5 : dx * tile_w;
            const double py = iso ? ( dy - dx ) * tile_w * 0.25 : dy * tile_h;
            return std::pair<double, double> { px, py };
        };
        if( test_mode || !get_option<bool>( "ANIMATIONS" ) ||
            !get_option<bool>( "SMOOTH_CAMERA" ) || tile_w <= 0 || tile_h <= 0 ) {
            cur_x = center_x;
            cur_y = center_y;
            last_z = target_z;
            initialized = true;
            active = false;
            last_ms.reset();
            last_frame = { now_ms, 0, false, 0.0, 0.0, 0.0, 0.0, point::zero, point::zero };
            return point::zero;
        }
        const double raw_dx = target_x - cur_x;
        const double raw_dy = target_y - cur_y;
        const bool stale_glide_gap = last_ms.has_value() && ( now_ms - *last_ms > kStaleGlideGapMs );
        const bool need_snap = !initialized || target_z != last_z || stale_glide_gap ||
                               std::hypot( raw_dx, raw_dy ) > snap_dist_tiles;
        if( need_snap ) {
            cur_x = target_x;
            cur_y = target_y;
            last_z = target_z;
            initialized = true;
            active = false;
            last_ms.reset();
            const double total_dx = center_x - cur_x;
            const double total_dy = center_y - cur_y;
            const auto [spx, spy] = project_px( total_dx, total_dy );
            const point steady_pan( static_cast<int>( std::lround( spx ) ),
                                    static_cast<int>( std::lround( spy ) ) );
            last_frame = {
                now_ms, 0, false, 0.0, 0.0, total_dx, total_dy, steady_pan, point::zero
            };
            return steady_pan;
        }
        const bool starting_glide = !last_ms.has_value();
        int64_t measured_now = now_ms;
        int64_t dt_ms = next_capped_dt_ms( last_ms, measured_now );
        if( starting_glide && ( std::abs( raw_dx ) > 1e-6 || std::abs( raw_dy ) > 1e-6 ) ) {
            const int64_t period_us = ccb::frame_clock::instance().atomic_frame_period_us();
            dt_ms = period_us > 0
                    ? std::clamp<int64_t>( ( period_us + 500 ) / 1000, 4, 17 )
                    : 16;
        }
        const double tau = std::max( 10.0, static_cast<double>( get_option<int>( "SMOOTH_CAMERA_TIME" ) ) );
        const double alpha = dt_ms > 0 ? ( 1.0 - std::exp( -static_cast<double>( dt_ms ) / tau ) ) : 0.0;
        cur_x += ( target_x - cur_x ) * alpha;
        cur_y += ( target_y - cur_y ) * alpha;

        const double motion_dx = target_x - cur_x;
        const double motion_dy = target_y - cur_y;
        const auto [mpx, mpy] = project_px( motion_dx, motion_dy );
        if( std::abs( mpx ) < 0.45 && std::abs( mpy ) < 0.45 ) {
            cur_x = target_x;
            cur_y = target_y;
            active = false;
            last_ms.reset();
            const double total_dx = center_x - cur_x;
            const double total_dy = center_y - cur_y;
            const auto [spx, spy] = project_px( total_dx, total_dy );
            const point steady_pan( static_cast<int>( std::lround( spx ) ),
                                    static_cast<int>( std::lround( spy ) ) );
            last_frame = {
                measured_now, dt_ms, false, 0.0, 0.0, total_dx, total_dy, steady_pan, point::zero
            };
            return steady_pan;
        }
        active = true;
        const double total_dx = center_x - cur_x;
        const double total_dy = center_y - cur_y;
        const auto [tpx, tpy] = project_px( total_dx, total_dy );
        const point total_pan( static_cast<int>( std::lround( tpx ) ),
                               static_cast<int>( std::lround( tpy ) ) );
        const point motion_pan( static_cast<int>( std::lround( mpx ) ),
                                static_cast<int>( std::lround( mpy ) ) );
        last_frame = {
            measured_now, dt_ms, true, motion_dx, motion_dy,
            total_dx, total_dy, total_pan, motion_pan
        };
        return total_pan;
    }
};

struct smooth_zoom_channel {
    bool initialized = false;
    double cur_scale = static_cast<double>( kDefaultZoomScale );
    int target_scale = kDefaultZoomScale;
    double start_scale = static_cast<double>( kDefaultZoomScale );
    bool animating = false;
    std::optional<int64_t> last_ms;
    bool anchor_valid = false;
    double anchor_x = 0.0;
    double anchor_y = 0.0;
    double last_cx = 0.0;
    double last_cy = 0.0;

    void reset() {
        initialized = false;
        animating = false;
        last_ms.reset();
        anchor_valid = false;
    }

    void set_target( const int new_target, const bool snap ) {
        const int clamped_target = std::max( 1, new_target );
        if( snap || !initialized ) {
            initialized = true;
            cur_scale = static_cast<double>( clamped_target );
            target_scale = clamped_target;
            start_scale = cur_scale;
            animating = false;
            last_ms.reset();
            anchor_valid = false;
            return;
        }
        if( target_scale == clamped_target && ( animating ||
                                                std::abs( cur_scale - clamped_target ) < 0.05 ) ) {
            return;
        }
        if( animating && anchor_valid ) {
            start_scale = cur_scale;
            anchor_x = last_cx;
            anchor_y = last_cy;
        } else {
            start_scale = cur_scale;
            anchor_valid = false;
        }
        target_scale = clamped_target;
        animating = std::abs( target_scale - cur_scale ) >= 0.05;
        if( !animating ) {
            cur_scale = static_cast<double>( target_scale );
            last_ms.reset();
            anchor_valid = false;
        }
    }

    smooth_zoom_step advance( const int base_tile_w, const int base_tile_h, const int pixelscale ) {
        if( !initialized ) {
            initialized = true;
            cur_scale = static_cast<double>( target_scale );
            start_scale = cur_scale;
            animating = false;
            return smooth_zoom_step{ cur_scale, start_scale, target_scale, false, false, 1.0 };
        }
        if( test_mode || !get_option<bool>( "ANIMATIONS" ) ||
            !get_option<bool>( "SMOOTH_ZOOM" ) ) {
            const bool was_animating = animating;
            cur_scale = static_cast<double>( target_scale );
            start_scale = cur_scale;
            animating = false;
            last_ms.reset();
            anchor_valid = false;
            return smooth_zoom_step{ cur_scale, start_scale, target_scale, false, was_animating, 1.0 };
        }
        if( !animating ) {
            return smooth_zoom_step{ cur_scale, start_scale, target_scale, false, false, 1.0 };
        }

        const bool starting_zoom = !last_ms.has_value();
        int64_t dt_ms = next_capped_dt_ms( last_ms );
        if( starting_zoom ) {
            const int64_t period_us = ccb::frame_clock::instance().atomic_frame_period_us();
            dt_ms = period_us > 0
                    ? std::clamp<int64_t>( ( period_us + 500 ) / 1000, 4, 17 )
                    : 16;
        }
        const double tau = std::max( 10.0, static_cast<double>( get_option<int>( "SMOOTH_ZOOM_TIME" ) ) );
        const double alpha = dt_ms > 0 ? ( 1.0 - std::exp( -static_cast<double>( dt_ms ) / tau ) ) : 0.0;
        cur_scale += ( static_cast<double>( target_scale ) - cur_scale ) * alpha;

        const double cur_w = base_tile_w * pixelscale * cur_scale / 16.0;
        const double cur_h = base_tile_h * pixelscale * cur_scale / 16.0;
        const double tgt_w = base_tile_w * pixelscale * static_cast<double>( target_scale ) / 16.0;
        const double tgt_h = base_tile_h * pixelscale * static_cast<double>( target_scale ) / 16.0;
        if( std::abs( static_cast<double>( target_scale ) - cur_scale ) < 0.05 &&
            std::abs( cur_w - tgt_w ) < 0.45 && std::abs( cur_h - tgt_h ) < 0.45 ) {
            cur_scale = static_cast<double>( target_scale );
            start_scale = cur_scale;
            animating = false;
            last_ms.reset();
            anchor_valid = false;
            return smooth_zoom_step{ cur_scale, start_scale, target_scale, false, true, 1.0 };
        }

        const double denom = static_cast<double>( target_scale ) - start_scale;
        const double progress = std::abs( denom ) > 1e-6
                                ? std::clamp( ( cur_scale - start_scale ) / denom, 0.0, 1.0 )
                                : 1.0;
        return smooth_zoom_step{ cur_scale, start_scale, target_scale, true, false, progress };
    }

    point center_offset( const smooth_zoom_step &step, const point &cur_center_px,
                         const point &final_center_px, const point *const anchor_init_px = nullptr ) {
        if( !step.animating ) {
            anchor_valid = false;
            return point::zero;
        }
        if( !anchor_valid ) {
            const point &init = anchor_init_px != nullptr ? *anchor_init_px : cur_center_px;
            anchor_x = static_cast<double>( init.x );
            anchor_y = static_cast<double>( init.y );
            anchor_valid = true;
        }
        const double desired_x = anchor_x + ( static_cast<double>( final_center_px.x ) - anchor_x ) *
                                 step.progress;
        const double desired_y = anchor_y + ( static_cast<double>( final_center_px.y ) - anchor_y ) *
                                 step.progress;
        last_cx = desired_x;
        last_cy = desired_y;
        return point( static_cast<int>( std::lround( desired_x ) ) - cur_center_px.x,
                      static_cast<int>( std::lround( desired_y ) ) - cur_center_px.y );
    }
};

smooth_pan_channel g_terrain_pan;
smooth_zoom_channel g_terrain_zoom;
smooth_pan_channel g_overmap_pan;
smooth_zoom_channel g_overmap_zoom;

} // namespace

int next_smooth_zoom_in( const int current )
{
    for( const int level : kSmoothZoomLevels ) {
        if( level > current ) {
            return level;
        }
    }
    return kSmoothZoomLevels.back();
}

int next_smooth_zoom_out( const int current )
{
    for( auto it = kSmoothZoomLevels.rbegin(); it != kSmoothZoomLevels.rend(); ++it ) {
        if( *it < current ) {
            return *it;
        }
    }
    return kSmoothZoomLevels.front();
}

void smooth_terrain_zoom_set_target( const int target_scale, const bool snap )
{
    g_terrain_zoom.set_target( target_scale, snap );
}

bool smooth_terrain_zoom_initialized()
{
    return g_terrain_zoom.initialized;
}

double smooth_terrain_zoom_current()
{
    return g_terrain_zoom.cur_scale;
}

smooth_zoom_step advance_smooth_terrain_zoom( const int base_tile_w, const int base_tile_h,
        const int pixelscale )
{
    return g_terrain_zoom.advance( base_tile_w, base_tile_h, pixelscale );
}

point compute_smooth_terrain_zoom_center_offset(
    const smooth_zoom_step &step, const point &cur_center_px, const point &final_center_px,
    const point *const anchor_init_px )
{
    return g_terrain_zoom.center_offset( step, cur_center_px, final_center_px, anchor_init_px );
}

point advance_smooth_terrain_pan(
    const tripoint_abs_ms &target_abs, const int tile_w, const int tile_h, const bool iso )
{
    return g_terrain_pan.advance(
               static_cast<double>( target_abs.x() ), static_cast<double>( target_abs.y() ),
               target_abs.z(), 16.0, tile_w, tile_h, iso );
}

point advance_smooth_terrain_pan_exact(
    const tripoint_abs_ms &center_abs, const double subtile_dx, const double subtile_dy,
    const int tile_w, const int tile_h, const bool iso )
{
    return g_terrain_pan.advance(
               static_cast<double>( center_abs.x() ), static_cast<double>( center_abs.y() ),
               center_abs.z(), 16.0, tile_w, tile_h, iso, subtile_dx, subtile_dy );
}

void smooth_overmap_zoom_set_target( const int target_scale, const bool snap )
{
    g_overmap_zoom.set_target( target_scale, snap );
}

bool smooth_overmap_zoom_initialized()
{
    return g_overmap_zoom.initialized;
}

double smooth_overmap_zoom_current()
{
    return g_overmap_zoom.cur_scale;
}

smooth_zoom_step advance_smooth_overmap_zoom( const int base_tile_w, const int base_tile_h,
        const int pixelscale )
{
    return g_overmap_zoom.advance( base_tile_w, base_tile_h, pixelscale );
}

point compute_smooth_overmap_zoom_center_offset(
    const smooth_zoom_step &step, const point &cur_center_px, const point &final_center_px )
{
    return g_overmap_zoom.center_offset( step, cur_center_px, final_center_px );
}

point advance_smooth_overmap_pan(
    const tripoint_abs_omt &target_omt, const int tile_w, const int tile_h )
{
    return g_overmap_pan.advance(
               static_cast<double>( target_omt.x() ), static_cast<double>( target_omt.y() ),
               target_omt.z(), 32.0, tile_w, tile_h, false );
}

bool smooth_terrain_camera_active()
{
    if( test_mode || !get_option<bool>( "ANIMATIONS" ) ) {
        return false;
    }
    const bool pan_on = get_option<bool>( "SMOOTH_CAMERA" ) && g_terrain_pan.active;
    const bool zoom_on = get_option<bool>( "SMOOTH_ZOOM" ) && g_terrain_zoom.animating;
    return pan_on || zoom_on;
}

bool smooth_overmap_camera_active()
{
    if( test_mode || !get_option<bool>( "ANIMATIONS" ) ) {
        return false;
    }
    const bool pan_on = get_option<bool>( "SMOOTH_CAMERA" ) && g_overmap_pan.active;
    const bool zoom_on = get_option<bool>( "SMOOTH_ZOOM" ) && g_overmap_zoom.animating;
    return pan_on || zoom_on;
}

smooth_camera_frame_info smooth_terrain_last_frame_info()
{
    return g_terrain_pan.last_frame;
}

void snap_smooth_terrain_camera()
{
    g_terrain_pan.reset();
}

void reset_smooth_terrain_camera()
{
    g_terrain_pan.reset();
    g_terrain_zoom.reset();
}

void reset_smooth_overmap_camera( const bool reset_zoom )
{
    g_overmap_pan.reset();
    if( reset_zoom ) {
        g_overmap_zoom.reset();
    } else if( g_overmap_zoom.initialized ) {
        g_overmap_zoom.set_target( g_overmap_zoom.target_scale, /*snap=*/true );
    }
}

void compute_camera_overscan_pad(
    const point &op_shift, const int tile_w, const int tile_h, const bool iso,
    const bool smooth_enabled, const int max_pad, point &out_min_pad, point &out_max_pad )
{
    if( !smooth_enabled && op_shift == point::zero ) {
        out_min_pad = point::zero;
        out_max_pad = point::zero;
        return;
    }
    const int tw = std::max( 1, tile_w );
    const int th = std::max( 1, tile_h );
    const int base_x = smooth_enabled ? ( iso ? 4 : 2 ) : 0;
    const int base_y = smooth_enabled ? ( iso ? 4 : 2 ) : 0;
    auto ceil_div = []( const int num, const int den ) {
        return ( num + den - 1 ) / den;
    };
    const int extra_left = op_shift.x > 0
                           ? ( iso ? ceil_div( op_shift.x * 2, tw ) + 2 : ceil_div( op_shift.x, tw ) + 1 )
                           : 0;
    const int extra_right = op_shift.x < 0
                            ? ( iso ? ceil_div( -op_shift.x * 2, tw ) + 2 : ceil_div( -op_shift.x, tw ) + 1 )
                            : 0;
    const int extra_top = op_shift.y > 0
                          ? ( iso ? ceil_div( op_shift.y * 4, tw ) + 2 : ceil_div( op_shift.y, th ) + 1 )
                          : 0;
    const int extra_bottom = op_shift.y < 0
                             ? ( iso ? ceil_div( -op_shift.y * 4, tw ) + 2 : ceil_div( -op_shift.y, th ) + 1 )
                             : 0;
    out_min_pad.x = std::clamp( std::max( base_x, extra_left ), 0, max_pad );
    out_max_pad.x = std::clamp( std::max( base_x, extra_right ), 0, max_pad );
    out_min_pad.y = std::clamp( std::max( base_y, extra_top ), 0, max_pad );
    out_max_pad.y = std::clamp( std::max( base_y, extra_bottom ), 0, max_pad );
}
