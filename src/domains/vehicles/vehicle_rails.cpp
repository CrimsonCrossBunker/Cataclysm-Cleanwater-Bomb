// Adapted from Cataclysm: Bright Nights PR #1634 (6df28dd845d38f4a2476cdaa86cd30ed213641fc),
// PR #2112 (ba9c7bb24140a15dda82a7b390df94ab36111410) by @olanti-p (CC-BY-SA-3.0),
// and CBN main z-level ramp rail check (has_rail_at_vehicle_z).

#include "domains/vehicles/vehicle_rails.h"

#include <algorithm>
#include <cmath>
#include <cstddef>

#include "domains/map/map.h"
#include "domains/map/mapdata.h"
#include "domains/map/point.h"
#include "domains/map/tileray.h"
#include "domains/systems/units_utility.h"
#include "domains/vehicles/vehicle.h"

namespace ccb::domains::vehicles::rails
{
namespace
{

int normalize_degrees( const units::angle &angle )
{
    int deg = static_cast<int>( std::lround( units::to_degrees( angle ) ) ) % 360;
    if( deg < 0 ) {
        deg += 360;
    }
    return deg;
}

int get_num_cw_rots_of_ray_delta( const point &v )
{
    if( v == point::north_east ) {
        return 0;
    }
    if( v == point::south_east ) {
        return 1;
    }
    if( v == point::south_west ) {
        return 2;
    }
    return 3;
}

int rail_y_offset( const vehicle &veh, int rail_y )
{
    // Match bub_part_pos/coord_translate, which anchor vehicle parts to pivot_anchor[0].
    const int pivot_y = veh.pivot_anchor[0].y();
    const int scale = std::max( 1, veh.grid_scale );
    return static_cast<int>( std::lround( static_cast<double>( rail_y - pivot_y ) / scale ) );
}

bool has_rail_at_vehicle_z( map &m, const tripoint_bub_ms &p )
{
    if( !m.inbounds( p ) ) {
        return false;
    }
    if( m.has_flag_ter_or_furn( ter_furn_flag::TFLAG_RAIL, p ) ) {
        return true;
    }
    if( !m.has_flag_ter_or_furn( ter_furn_flag::TFLAG_NO_FLOOR, p ) ) {
        return false;
    }
    const tripoint_bub_ms above = p + tripoint_rel_ms( 0, 0, 1 );
    if( m.inbounds( above ) && m.has_flag_ter_or_furn( ter_furn_flag::TFLAG_RAIL, above ) ) {
        return true;
    }
    const tripoint_bub_ms below = p + tripoint_rel_ms( 0, 0, -1 );
    return m.inbounds( below ) && m.has_flag_ter_or_furn( ter_furn_flag::TFLAG_RAIL, below );
}

bool scan_rails_from_veh_internal( map &m, const vehicle &veh,
                                   const tripoint_bub_ms &scan_initial_pos,
                                   const point &veh_plus_y_vec,
                                   const point &scan_vec )
{
    if( veh.rail_profile.empty() ) {
        return false;
    }
    for( const int rail_y : veh.rail_profile ) {
        const int y_rel = rail_y_offset( veh, rail_y );
        const tripoint_bub_ms scan_pos = scan_initial_pos + veh_plus_y_vec * y_rel;
        for( int step = 0; step < 3; ++step ) {
            const tripoint_bub_ms p = scan_pos + scan_vec * step;
            if( !has_rail_at_vehicle_z( m, p ) ) {
                return false;
            }
        }
    }
    return true;
}

bool scan_rails_at_shift( map &m, const vehicle &veh, const tripoint_bub_ms &origin,
                          int velocity_sign, const units::angle &dir, int shift_sign,
                          tripoint_rel_ms *shift_amt = nullptr )
{
    tileray ray( dir );
    ray.advance( 1 );
    const point ray_delta( ray.dx(), ray.dy() );
    const point scan_vec = ray_delta * velocity_sign;

    if( ray_delta.x != 0 && ray_delta.y != 0 ) {
        // Diagonally oriented vehicles cannot map cleanly to rail turns; check both skews.
        const int num_cw_rots = get_num_cw_rots_of_ray_delta( ray_delta );
        const point rd_l = point::north.rotate( num_cw_rots );
        const point rd_r = point::east.rotate( num_cw_rots );
        const point vyp_l = point::east.rotate( num_cw_rots );
        const point vyp_r = point::south.rotate( num_cw_rots );

        tripoint_bub_ms scan_start = origin;
        if( shift_sign > 0 ) {
            scan_start = scan_start + rd_r * velocity_sign;
        } else if( shift_sign < 0 ) {
            scan_start = scan_start + rd_l * velocity_sign;
        }

        const bool scan_res_l = scan_rails_from_veh_internal( m, veh, scan_start, vyp_l, scan_vec );
        const bool scan_res_r = scan_rails_from_veh_internal( m, veh, scan_start, vyp_r, scan_vec );
        if( scan_res_l || scan_res_r ) {
            if( shift_amt != nullptr ) {
                *shift_amt = scan_start - origin;
            }
            return true;
        }
        return false;
    }

    const point veh_plus_y_vec = ray_delta.rotate( 1 );
    tripoint_bub_ms scan_start = origin;
    if( shift_sign != 0 ) {
        scan_start = scan_start + ( scan_vec + veh_plus_y_vec * shift_sign );
    }
    if( scan_rails_from_veh_internal( m, veh, scan_start, veh_plus_y_vec, scan_vec ) ) {
        if( shift_amt != nullptr ) {
            *shift_amt = scan_start - origin;
        }
        return true;
    }
    return false;
}

rail_processing_result make_turn( const units::angle &angle )
{
    rail_processing_result res;
    res.do_turn = true;
    res.turn_dir = angle;
    return res;
}

rail_processing_result make_shift( const tripoint_rel_ms &dp )
{
    rail_processing_result res;
    res.do_shift = true;
    res.shift_amount = dp;
    return res;
}

struct rail_options {
    bool can_straight = false;
    bool can_turn_left = false;
    bool can_turn_right = false;
    bool can_shift_left = false;
    bool can_shift_right = false;
    units::angle dir_left = 0_degrees;
    units::angle dir_right = 0_degrees;
    tripoint_rel_ms shift_left = tripoint_rel_ms::zero;
    tripoint_rel_ms shift_right = tripoint_rel_ms::zero;
};

rail_processing_result select_auto_rail_action( const rail_options &opts )
{
    if( opts.can_straight ) {
        return {};
    }
    if( opts.can_turn_left ) {
        return make_turn( opts.dir_left );
    }
    if( opts.can_shift_left ) {
        return make_shift( opts.shift_left );
    }
    if( opts.can_turn_right ) {
        return make_turn( opts.dir_right );
    }
    if( opts.can_shift_right ) {
        return make_shift( opts.shift_right );
    }
    return {};
}

rail_processing_result select_manual_rail_action( const rail_options &opts, bool turn_right )
{
    if( turn_right ) {
        if( opts.can_turn_right ) {
            return make_turn( opts.dir_right );
        }
        if( opts.can_shift_right ) {
            return make_shift( opts.shift_right );
        }
        if( opts.can_straight ) {
            return {};
        }
        if( opts.can_turn_left ) {
            return make_turn( opts.dir_left );
        }
        if( opts.can_shift_left ) {
            return make_shift( opts.shift_left );
        }
        return {};
    }
    if( opts.can_turn_left ) {
        return make_turn( opts.dir_left );
    }
    if( opts.can_shift_left ) {
        return make_shift( opts.shift_left );
    }
    if( opts.can_straight ) {
        return {};
    }
    if( opts.can_turn_right ) {
        return make_turn( opts.dir_right );
    }
    if( opts.can_shift_right ) {
        return make_shift( opts.shift_right );
    }
    return {};
}

} // namespace

bool can_use_rails( const vehicle &veh )
{
    return !veh.rail_wheelcache.empty() && veh.wheelcache.size() == veh.rail_wheelcache.size();
}

rail_processing_result process_movement_on_rails( map &m, const vehicle &veh )
{
    const int face_dir_degrees = normalize_degrees( veh.face.dir() );
    const int face_dir_snapped = ( face_dir_degrees / 45 ) * 45;

    const units::angle dir_straight = normalize( units::from_degrees( face_dir_snapped ) );
    const tripoint_bub_ms origin = veh.pos_bub( m );
    const int vel_sign = veh.velocity >= 0 ? 1 : -1;

    rail_options opts;
    opts.dir_left = normalize( dir_straight - 45_degrees );
    opts.dir_right = normalize( dir_straight + 45_degrees );
    opts.can_straight = scan_rails_at_shift( m, veh, origin, vel_sign, dir_straight, 0 );
    opts.can_turn_left = scan_rails_at_shift( m, veh, origin, vel_sign, opts.dir_left, 0 );
    opts.can_turn_right = scan_rails_at_shift( m, veh, origin, vel_sign, opts.dir_right, 0 );
    const bool can_backwards = scan_rails_at_shift( m, veh, origin, -vel_sign, dir_straight, 0 );
    opts.can_shift_right = scan_rails_at_shift( m, veh, origin, vel_sign, dir_straight, vel_sign,
                           &opts.shift_right );
    opts.can_shift_left = scan_rails_at_shift( m, veh, origin, vel_sign, dir_straight, -vel_sign,
                          &opts.shift_left );

    const bool aligned_on_rails = face_dir_degrees == face_dir_snapped &&
                                  ( opts.can_straight || can_backwards );
    if( !aligned_on_rails ) {
        return opts.can_straight ? make_turn( dir_straight ) : rail_processing_result{};
    }
    if( veh.face.dir() == veh.turn_dir ) {
        return select_auto_rail_action( opts );
    }
    const units::angle dir_delta = normalize( veh.turn_dir - veh.face.dir() );
    return select_manual_rail_action( opts, dir_delta < 180_degrees );
}

bool is_on_rails( map &m, const vehicle &veh )
{
    return is_on_rails( m, veh, veh.pos_bub( m ) );
}

bool is_on_rails( map &m, const vehicle &veh, const tripoint_bub_ms &at_origin )
{
    if( !can_use_rails( veh ) || veh.rail_profile.empty() ) {
        return false;
    }
    const int face_dir_degrees = normalize_degrees( veh.face.dir() );
    const int face_dir_snapped = ( face_dir_degrees / 45 ) * 45;
    if( face_dir_degrees != face_dir_snapped ) {
        return false;
    }
    const units::angle dir_straight = normalize( units::from_degrees( face_dir_snapped ) );
    return scan_rails_at_shift( m, veh, at_origin, 1, dir_straight, 0 ) ||
           scan_rails_at_shift( m, veh, at_origin, -1, dir_straight, 0 );
}

} // namespace ccb::domains::vehicles::rails
