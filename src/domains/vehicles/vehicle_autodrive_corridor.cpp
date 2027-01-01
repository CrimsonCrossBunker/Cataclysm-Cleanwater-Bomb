#include "domains/vehicles/vehicle_autodrive_internal.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <functional>
#include <vector>

#include "domains/map/map.h"
#include "domains/map/point.h"
#include "domains/systems/coordinates.h"
#include "domains/systems/units.h"

namespace vehicle_autodrive_detail
{
namespace
{
bool has_straight_paved_run(
    map &here, const tripoint_abs_ms &veh_pos, const point &fwd,
    const std::function<bool( map &, const tripoint_bub_ms & )> &is_paved )
{
    const point lat( -fwd.y, fwd.x );
    int hits = 0;
    bool far_hit = false;
    for( int fo : {
             12, 24, 36, 44
         } ) {
        int row_cnt = 0;
        for( int lo = -12; lo <= 12; ++lo ) {
            const point p = veh_pos.raw().xy() + fwd * fo + lat * lo;
            const tripoint_bub_ms bub = here.get_bub( tripoint_abs_ms( p.x, p.y, veh_pos.z() ) );
            if( here.inbounds( bub ) && is_paved( here, bub ) ) {
                ++row_cnt;
            }
        }
        if( row_cnt >= 2 ) {
            ++hits;
            far_hit |= fo >= 36;
        }
    }
    return hits >= 3 && far_hit;
}

point cardinal_from_delta(
    map &here, const tripoint_abs_ms &veh_pos, const point &delta, const units::angle &veh_face,
    const std::function<bool( map &, const tripoint_bub_ms & )> &is_paved )
{
    if( std::abs( delta.x ) > std::abs( delta.y ) ) {
        return { delta.x > 0 ? 1 : -1, 0 };
    }
    if( std::abs( delta.y ) > std::abs( delta.x ) ) {
        return { 0, delta.y > 0 ? 1 : -1 };
    }
    const double cos_f = units::cos( veh_face );
    const double sin_f = units::sin( veh_face );
    if( delta.x == 0 && delta.y == 0 ) {
        return std::abs( cos_f ) >= std::abs( sin_f )
               ? point( cos_f >= 0.0 ? 1 : -1, 0 ) : point( 0, sin_f >= 0.0 ? 1 : -1 );
    }
    const point cx( delta.x > 0 ? 1 : -1, 0 );
    const point cy( 0, delta.y > 0 ? 1 : -1 );
    const bool px = has_straight_paved_run( here, veh_pos, cx, is_paved );
    const bool py = has_straight_paved_run( here, veh_pos, cy, is_paved );
    if( px != py ) {
        return px ? cx : cy;
    }
    return cos_f * cx.x >= sin_f * cy.y ? cx : cy;
}

bool find_nearest_paved_run_mid(
    map &here, const tripoint_abs_ms &veh_pos, const point &fwd, const point &lat, int fwd_off,
    const std::function<bool( map &, const tripoint_bub_ms & )> &is_paved, int &out_twice_mid )
{
    constexpr int scan_r = OMT_SIZE + OMT_SIZE / 2;
    int best_start = 0;
    int best_end = -1;
    int best_dist = scan_r * 2;
    int run_start = 0;
    bool in_run = false;
    for( int l = -scan_r; l <= scan_r + 1; ++l ) {
        const point p = veh_pos.raw().xy() + fwd * fwd_off + lat * l;
        const tripoint_bub_ms bub = here.get_bub( tripoint_abs_ms( p.x, p.y, veh_pos.z() ) );
        const bool paved = l <= scan_r && here.inbounds( bub ) && is_paved( here, bub );
        if( paved && !in_run ) {
            run_start = l;
            in_run = true;
        } else if( !paved && in_run ) {
            const int run_end = l - 1;
            const int dist = 0 < run_start ? run_start : ( 0 > run_end ? -run_end : 0 );
            if( run_end - run_start + 1 >= 2 &&
                ( dist < best_dist || ( dist == best_dist &&
                                        run_end - run_start > best_end - best_start ) ) ) {
                best_start = run_start;
                best_end = run_end;
                best_dist = dist;
            }
            in_run = false;
        }
    }
    if( best_end < best_start ) {
        return false;
    }
    out_twice_mid = best_start + best_end;
    return true;
}
} // namespace

nav_frame_decision resolve_nav_corridor_direction(
    map &here, const tripoint_abs_ms &veh_pos, const tripoint_abs_omt &current_omt,
    const std::vector<tripoint_abs_omt> &omt_path, const units::angle &veh_face,
    const std::function<bool( map &, const tripoint_bub_ms & )> &is_paved )
{
    const tripoint_abs_omt next_omt = omt_path.back();
    const point od = ( next_omt - current_omt ).raw().xy();
    const std::size_t n = omt_path.size();
    const std::size_t look_idx = n >= 5 ? n - 5 : 0;
    point macro = ( omt_path[look_idx] - current_omt ).raw().xy();
    if( macro.x == 0 && macro.y == 0 ) {
        macro = od;
    }
    const point macro_card = cardinal_from_delta( here, veh_pos, macro, veh_face, is_paved );
    const bool od_card = std::abs( od.x ) + std::abs( od.y ) == 1;
    nav_frame_decision out;
    if( ( od_card && macro_card == od ) || !od_card ||
        has_straight_paved_run( here, veh_pos, macro_card, is_paved ) ) {
        out.fwd = macro_card;
    } else {
        out.fwd = od;
    }
    if( n < 2 ) {
        return out;
    }
    const point fd = ( omt_path[n - 2] - next_omt ).raw().xy();
    if( fd.x == 0 && fd.y == 0 ) {
        return out;
    }
    const point fd_card = cardinal_from_delta( here, veh_pos, fd, veh_face, is_paved );
    if( fd_card.x * out.fwd.x + fd_card.y * out.fwd.y != 0 ) {
        return out;
    }
    bool reverts = false;
    for( std::size_t k = 2; k <= std::min<std::size_t>( n, 5 ) && k + 1 <= n; ++k ) {
        const point dk = ( omt_path[n - k - 1] - omt_path[n - k] ).raw().xy();
        if( dk == out.fwd ) {
            reverts = true;
            break;
        }
    }
    if( !reverts && !has_straight_paved_run( here, veh_pos, out.fwd, is_paved ) ) {
        out.has_turn_goal = true;
        out.goal_rot = to_quad_rotation( fd_card ) - to_quad_rotation( out.fwd );
    }
    return out;
}

int compute_corridor_lateral_shift(
    map &here, const tripoint_abs_ms &veh_pos, const point &fwd,
    const std::function<bool( map &, const tripoint_bub_ms & )> &is_paved )
{
    const point lat( -fwd.y, fwd.x );
    int sum = 0;
    int hits = 0;
    for( int fo : {
             0, 10, 20, 30, 40
         } ) {
        int twice_mid = 0;
        if( find_nearest_paved_run_mid( here, veh_pos, fwd, lat, fo, is_paved, twice_mid ) ) {
            sum += twice_mid;
            hits += 2;
        }
    }
    if( hits < 4 ) {
        return 0;
    }
    constexpr int max_shift = NAV_MAP_SIZE_Y / 2 - 5;
    const int shift = static_cast<int>( std::lround( static_cast<double>( sum ) / hits ) );
    return std::clamp( shift, -max_shift, max_shift );
}
} // namespace vehicle_autodrive_detail
