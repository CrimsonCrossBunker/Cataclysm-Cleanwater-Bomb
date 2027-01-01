#include "domains/vehicles/vehicle.h" // IWYU pragma: associated

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <functional>
#include <map>
#include <optional>
#include <string>
#include <unordered_set>
#include <utility>

#include "domains/systems/coordinates.h"
#include "domains/creatures/creature_tracker.h"
#include "domains/map/cuboid_rectangle.h"
#include "domains/systems/debug.h"
#include "domains/map/field.h" // IWYU pragma: keep
#include "domains/map/map_iterator.h"
#include "domains/map/mapdata.h"
#include "domains/systems/mdarray.h"
#include "domains/map/point.h"
#include "sim/world/world_runtime.h"
#include "domains/character/character.h"
#include "domains/map/tileray.h"
#include "domains/systems/translations.h"
#include "domains/systems/units.h"
#include "domains/vehicles/veh_type.h"
#include "domains/vehicles/vpart_position.h"
#include "domains/map/map_fields_scent_ops.h"
#include "domains/map/map_pathfinding_ops.h"
#include "domains/vehicles/vehicle_kinematics.h"
#include "domains/vehicles/vehicle_subtile.h"
#include "domains/vehicles/vehicle_topology_ops.h"
#include "domains/vehicles/vehicle_autodrive_internal.h"

/*
 * This file contains code that allows a vehicle to be driven by an in-game character (most
 * likely the player character) to some remote destination, following a path of adjacent overmap
 * tile (OMT) coordinates, while avoiding any obstacles along the way.
 *
 * The main entry point is do_autodrive(), which is intended to be called from the do_turn() of
 * a long-running activity. This will cause the driver character to perform one or more driving
 * actions (as long as they have enough moves), which could be steering and/or changing the
 * desired speed. The driver may also do nothing if the vehicle is going in the right
 * direction.
 *
 * Most of the logic is inside the private implementation class autodrive_controller, which is
 * instantiated at the beginning of an autodrive activity and cleaned up at the end. This class
 * caches information about the vehicle, driver and the local terrain in order to minimize the
 * amount of computation required on each invocation of do_autodrive().
 *
 * Upon reaching a new overmap tile, as well as once initially, the autodrive algorithm will
 * try to find a path that takes the vehicle from its current position through the current
 * and next OMT in order to reach the 2nd next OMT in the overall path to destination (which
 * is obtained from driver.omt_path). Thus we always plan ahead 2 OMTs worth of navigation,
 * but we only follow the first half of the route, then recompute a new route for the next
 * 2 OMTs. This ensures that we don't drive up to the edge of an OMT only to get stuck due
 * to a large obstacle that can't be driven around from that position (a dead end) and instead
 * we always choose to cross OMT boundaries in a position from which we are guaranteed to be
 * able to continue onward.
 *
 * The pathfinding algorithm being employed is A*. The graph being searched is made up of nodes
 * denoted by x and y coordinates as well as a direction of travel. Since steering changes the
 * vehicle's direction in increments of 15 degrees there are 360/15 possible orientations. By
 * limiting navigation to 2 OMTs at a time we have a maximum search space of 2*24*24*24 nodes.
 * In practice, A* finds a good path after visiting fewer than 50 nodes due to the heuristic
 * function that estimates which nodes are most likely to lead to the destination (which is
 * based on proximity to the "exit zone" leading to the next OMT and whether the vehicle is
 * pointing towards the middle of that zone). Although there can be many paths that we could
 * take to get through to the next OMT, we just take the first one we find since it tends to
 * be the most direct and is usually near-optimal. When the way is blocked we'll either give
 * up after exhausting the search space or after we hit a limit on the search length.
 *
 * In order to build the search graph for A*, we consider every possible map tile and orientation
 * in the search zone and we figure out whether the vehicle's pivot point could be placed there
 * without the vehicle overlapping some obstacle (a collision-free placement). The pivot point
 * is the part of the vehicle that moves the least while steering and is usually between the
 * wheels of the vehicle, closer to the non-steerable ones. The pathfinding problem reduces to
 * finding a path for the pivot point to follow through the set of possible positions and
 * orientations (nodes). In order to figure out the possible connections between nodes (the
 * edges of the graph) we consider a limited set of actions that the driver can perform at
 * each location: nothing, steer left or steer right (possibly more than once). Given a current
 * node, current speed and amount of steering we can predict where the vehicle's pivot point
 * will end up in 1 turn and connect the 2 nodes.
 *
 * In order to keep the search space small we only consider paths traveled at constant speed
 * (otherwise we'd have to add speed as an extra attribute in every node). When we need to
 * compute a new path we first try to use the maximum safe autodrive speed (which is typically
 * much less than the vehicle's max speed). If we can't find a path we cut the speed in half and
 * try again, repeating until we succeed or reach the minimum speed. When the target speed is
 * different from the current speed of the vehicle we try to estimate how long it will take to
 * reach that speed and take that into account when simulating the first few edges (they'll be
 * shorter or longer than the rest).
 *
 * Once we have generated a sequence of nodes to follow, we do not invoke A* again until we reach
 * the next OMT. We simply cache the path and on every subsequent call to do_autodrive() we
 * check where we are on that path, what node we're supposed to reach next and what action we
 * should use to get there. However, sometimes the simplified simulation used to compute the
 * search graph fails to accurately predict where the vehicle will end up. This could be because
 * there was too much error in an approximation (such as time to accelerate) or the driving
 * conditions changed (ran over a mound of dirt that interfered with steering). When such a
 * discrepancy is detected, autodrive will fall back to "safe mode", cutting the speed to the
 * minimum (1 tile per second) and recomputing the path.
 *
 * Since the navigation graph is cached and not updated in response to dynamic obstacles (such
 * as animals) autodrive will also perform collision detection at every turn, before taking
 * any action that may end the turn. If a possible collision is detected autodrive will enter
 * "safe mode", reducing speed and recomputing. If the speed is already at minimum it will
 * abort instead with a warning message.
 *
 * In most cases when autodrive aborts it will not automatically stop the vehicle. Stopping
 * may be undesirable since nearby enemies could get into the vehicle. It is up to the player
 * to either stop or continue driving manually for a while. However, when aborting due to a
 * collision (which happened despite collision detection, i.e. there was a simulation discrepancy
 * near an obstacle) the brakes will be engaged.
 *
 * In order to prevent exploiting the system to navigate in the dark, autodrive will also
 * perform visibility checks. Not being able to see anything in front of the vehicle will
 * immediately cancel (or fail to start) autodrive. If the driver has only partial visibility
 * of the front of the vehicle, safe mode will engage limiting the speed. Furthermore, the
 * driver needs to either see or have map memory for the map tiles in the current OMT; all
 * unseen tiles will be treated as obstacles during pathfinding. In practice, this means
 * that driving at night should only be possible through familiar terrain with limited
 * lights / night vision or through unfamiliar terrain but with good headlights / excellent
 * night vision.
 *
 * In order to keep the memory footprint small and constant, this implementation uses a different
 * coordinate system for the navigation caches than on the game map. The "nav map" is always
 * allocated to the size of two OMTs wide and one OMT high. Picture it like having one OMT `a` on
 * the left and one OMT `b` on the right. The coordinates of the nav map are translated and
 * rotated so that `a` is always the current OMT and `b` is the next OMT we are trying to reach.
 * So even if, for example, we are planning a route south, the nav map is still allocated as two
 * OMTs wide, but its coordinates are instead rotated when we want to deal with actual game map
 * coordinates.
 *
 * Additional greedy optimization has been added to the main A* algorithm to increase autodrive
 * maximum speed whenever possible. If the path calculated by A* does not contain any turns,
 * we can increase the vehicle speed for this segment. This is mostly applicable when the car
 * is traversing via roads across long distances.
 */

namespace vehicle_autodrive_detail
{
bool air_autodrive_allows( map &here, const tripoint_bub_ms &pt )
{
    if( ccb::domains::maps::is_open_air( here,  pt ) ) {
        return true;
    }
    // Treetops are sparse support terrain above ground; flying vehicles can pass over them.
    if( pt.z() <= 0 ||
        !here.has_flag_ter( ter_furn_flag::TFLAG_TRANSPARENT, pt ) ||
        !here.has_flag_ter( ter_furn_flag::TFLAG_UNSTABLE, pt ) ||
        !here.has_flag_ter( ter_furn_flag::TFLAG_SINGLE_SUPPORT, pt ) ) {
        return false;
    }

    if( ccb::domains::maps::get_impassable_field_at( here,  pt ).has_value() ||
        ccb::domains::maps::impassable_ter_furn( here,  pt ) ) {
        return false;
    }

    return !here.is_bashable_ter_furn( pt, false ) ||
           ccb::domains::maps::move_cost_ter_furn( here,  pt ) == 2 ||
           here.has_flag_ter_or_furn( ter_furn_flag::TFLAG_NOCOLLIDE, pt );
}

const std::array<orientation, NUM_ORIENTATIONS> &all_orientations()
{
    static const auto orientations_array = [] {
        std::array<orientation, NUM_ORIENTATIONS> ret;
        for( int i = 0; i < NUM_ORIENTATIONS; i++ )
        {
            ret[i] = static_cast<orientation>( i );
        }
        return ret;
    }();
    return orientations_array;
}

/*
 * Normalize an orientation value to the range [0, NUM_ORIENTATIONS-1] using modular arithmetic.
 */
orientation normalize_orientation( int steering_turns )
{
    steering_turns %= NUM_ORIENTATIONS;
    // beware that x % N < 0 when x < 0
    if( steering_turns < 0 ) {
        steering_turns += NUM_ORIENTATIONS;
    }
    return static_cast<orientation>( steering_turns );
}

orientation to_orientation( units::angle angle )
{
    return normalize_orientation( std::lround( units::to_degrees(
                                      angle ) / TURNING_INCREMENT ) );
}

std::string to_string( orientation dir )
{
    return std::to_string( static_cast<int>( dir ) );
}

orientation operator- ( const orientation &dir )
{
    return static_cast<orientation>( ( NUM_ORIENTATIONS - static_cast<int>
                                       ( dir ) ) % NUM_ORIENTATIONS );
}

orientation operator+ ( const orientation &dir1, const orientation &dir2 )
{
    return static_cast<orientation>( ( static_cast<int>( dir1 ) + static_cast<int>
                                       ( dir2 ) ) % NUM_ORIENTATIONS );
}

orientation operator- ( const orientation &dir1, const orientation &dir2 )
{
    return dir1 + -dir2;
}

orientation operator+ ( const orientation &dir, int steering_turns )
{
    return dir + normalize_orientation( steering_turns );
}

quad_rotation operator- ( const quad_rotation &rot )
{
    return static_cast<quad_rotation>( ( 4 - static_cast<int>( rot ) ) % 4 );
}

quad_rotation operator+ ( const quad_rotation &rot1, const quad_rotation &rot2 )
{
    return static_cast<quad_rotation>( ( static_cast<int>( rot1 ) + static_cast<int>( rot2 ) ) % 4 );
}

quad_rotation operator- ( const quad_rotation &rot1, const quad_rotation &rot2 )
{
    return rot1 + -rot2;
}

orientation operator+ ( const orientation &dir, const quad_rotation &rot )
{
    return dir + static_cast<orientation>( static_cast<int>( rot ) *  NUM_ORIENTATIONS / 4 );
}

orientation &operator+= ( orientation &dir, const quad_rotation &rot )
{
    return dir = dir + rot;
}

units::angle to_angle( const orientation &dir )
{
    return units::from_degrees( static_cast<int>( dir ) * TURNING_INCREMENT );
}

/*
 * Returns the difference between two orientation values, normalized to the range
 * [-NUM_ORIENTATIONS/2, NUM_ORIENTATIONS/2) via modular arithmetic.
 */
int orientation_diff( const orientation &dir1, const orientation &dir2 )
{
    return static_cast<int>( dir1 - dir2 + quad_rotation::d180 ) - NUM_ORIENTATIONS / 2;
}

/*
 * Returns the angle of the given point, which must lie on either axis
 */
quad_rotation to_quad_rotation( const point &pt )
{
    if( pt.x > 0 ) {
        return quad_rotation::d0;
    } else if( pt.x < 0 ) {
        return quad_rotation::d180;
    } else if( pt.y > 0 ) {
        return quad_rotation::d90;
    } else {
        return quad_rotation::d270;
    }
}

node_address make_node_address( point pos, orientation dir )
{
    return { static_cast<int16_t>( pos.x ), static_cast<int16_t>( pos.y ), dir };
}

/*
 * Computes atan2(dy, dx) in "orientation" units. Optimized to use only integer
 * arithmetic and table lookups since it's used in the inner loop of A*.
 */
// NOLINTNEXTLINE(cata-xy)
orientation approx_orientation( int dx, int dy )
{
    orientation ret = orientation::d0;
    if( dy < 0 ) {
        dx *= -1;
        dy *= -1;
        ret += quad_rotation::d180;
    }
    if( dx < 0 ) {
        std::swap( dx, dy );
        dy *= -1;
        ret += quad_rotation::d90;
    }
    if( dy > dx ) {
        ret = ret + quad_rotation::d90 - approx_orientation( dy, dx );
    } else if( dy > 0 ) {
        static const auto atan_table = [] {
            constexpr int table_size = 101;
            std::array<orientation, table_size> table;
            for( int i = 0; i <  table_size; i++ )
            {
                table[i] = to_orientation( units::from_radians( std::atan( 1.0 * i /
                                           ( table_size - 1 ) ) ) );
            }
            return table;
        }();
        ret = ret + atan_table[ dy * 100 / dx ];
    }
    return ret;
}

point rotate( point p, quad_rotation rotation )
{
    switch( rotation ) {
        case quad_rotation::d0:
            return p;
        case quad_rotation::d90:
            return { -p.y - 1, p.x };
        case quad_rotation::d180:
            return { -p.x - 1, -p.y - 1 };  // NOLINT(cata-use-point-arithmetic)
        case quad_rotation::d270:
            return { p.y, -p.x - 1 };
    }
    return p;
}

point coord_transformation::transform( const point &p ) const
{
    return rotate( p - pre_offset, rotation ) + post_offset;
}

tripoint coord_transformation::transform( const point &p, int z ) const
{
    return tripoint( transform( p ), z );
}

orientation coord_transformation::transform( orientation dir ) const
{
    return dir + rotation;
}

node_address coord_transformation::transform( const point &p, orientation dir ) const
{
    return make_node_address( transform( p ), transform( dir ) );
}

coord_transformation coord_transformation::inverse() const
{
    return { post_offset, -rotation, pre_offset };
}

int signum( int val )
{
    return ( 0 < val ) - ( val < 0 );
}

navigation_node make_start_node( const node_address &start, const vehicle &driven_veh )
{
    navigation_node ret;
    ret.prev = start;
    ret.cost = 0;
    ret.tileray_steps = driven_veh.face.get_steps();
    ret.speed = driven_veh.velocity;
    ret.target_speed_tps = 0;
    ret.last_steer = 0;
    ret.is_goal = false;
    return ret;
}

namespace
{
struct deck_hull_obb {
    int mount_level = 0;
    ccb::domains::vehicles::subtile::obb_2d box;
};

std::vector<deck_hull_obb> compute_subtile_hull_obbs( const vehicle &veh,
        const point_rel_ms &pivot, const units::angle &dir, const point &world_base )
{
    struct deck_bounds {
        double min_x = 0.0;
        double max_x = 0.0;
        double min_y = 0.0;
        double max_y = 0.0;
        bool initialized = false;
    };
    const double inv_scale = 1.0 / std::max( 1, veh.grid_scale );
    std::map<int, deck_bounds> by_level;
    for( const vehicle_part &part : veh.parts ) {
        if( part.removed || part.is_fake || part.info().has_flag( VPFLAG_ROTOR ) ) {
            continue;
        }
        const point eff_sz = veh.effective_sub_size( part );
        const double cx = static_cast<double>( part.mount.x() ) * inv_scale;
        const double cy = static_cast<double>( part.mount.y() ) * inv_scale;
        const double hx = 0.5 * std::max( 1, eff_sz.x ) * inv_scale;
        const double hy = 0.5 * std::max( 1, eff_sz.y ) * inv_scale;
        deck_bounds &b = by_level[part.mount_level];
        if( !b.initialized ) {
            b = { cx - hx, cx + hx, cy - hy, cy + hy, true };
        } else {
            b.min_x = std::min( b.min_x, cx - hx );
            b.max_x = std::max( b.max_x, cx + hx );
            b.min_y = std::min( b.min_y, cy - hy );
            b.max_y = std::max( b.max_y, cy + hy );
        }
    }
    const double cos_a = units::cos( dir );
    const double sin_a = units::sin( dir );
    std::vector<deck_hull_obb> out;
    for( const auto &[level, b] : by_level ) {
        if( !b.initialized ) {
            continue;
        }
        const double lcx = 0.5 * ( b.min_x + b.max_x ) - static_cast<double>( pivot.x() ) * inv_scale;
        const double lcy = 0.5 * ( b.min_y + b.max_y ) - static_cast<double>( pivot.y() ) * inv_scale;
        out.push_back( { level, { static_cast<double>( world_base.x ) + lcx * cos_a - lcy * sin_a,
                                  static_cast<double>( world_base.y ) + lcx * sin_a + lcy * cos_a,
                                  cos_a, sin_a, -sin_a, cos_a,
                                  0.5 * ( b.max_x - b.min_x ), 0.5 * ( b.max_y - b.min_y )
                                } } );
    }
    return out;
}
} // namespace

std::vector<point_rel_ms> collect_subtile_hull_tiles( const vehicle &veh,
        const point_rel_ms &pivot, const units::angle &dir )
{
    std::unordered_set<point_rel_ms> unique_tiles;
    for( const deck_hull_obb &hull : compute_subtile_hull_obbs( veh, pivot, dir, point::zero ) ) {
        const auto &box = hull.box;
        const double ex = std::abs( box.ux ) * box.hx + std::abs( box.vx ) * box.hy;
        const double ey = std::abs( box.uy ) * box.hx + std::abs( box.vy ) * box.hy;
        const int tx_min = static_cast<int>( std::floor( box.cx - ex - 0.5 ) );
        const int tx_max = static_cast<int>( std::ceil( box.cx + ex + 0.5 ) );
        const int ty_min = static_cast<int>( std::floor( box.cy - ey - 0.5 ) );
        const int ty_max = static_cast<int>( std::ceil( box.cy + ey + 0.5 ) );
        for( int ty = ty_min; ty <= ty_max; ++ty ) {
            for( int tx = tx_min; tx <= tx_max; ++tx ) {
                if( ccb::domains::vehicles::subtile::obb_overlaps_tile( box, tripoint_abs_ms( tx, ty, 0 ) ) ) {
                    unique_tiles.emplace( tx, ty );
                }
            }
        }
    }
    const tileray tdir( dir );
    for( int part_num : veh.rotors ) {
        const vehicle_part &part = veh.part( part_num );
        const int radius = ( part.info().rotor_info->rotor_diameter + 1 ) / 2;
        if( radius <= 0 ) {
            continue;
        }
        tripoint_rel_ms pos;
        ccb::domains::vehicles::topology::coord_translate( veh, tdir, pivot, part.mount, pos );
        for( tripoint_rel_ms pt : points_in_radius( pos, radius ) ) {
            unique_tiles.insert( pt.xy() );
        }
    }
    return { unique_tiles.begin(), unique_tiles.end() };
}

point_rel_ms compute_subtile_turn_shift( const vehicle &veh, map &here,
        orientation turn_dir, point_rel_ms &out_next_pivot )
{
    const units::angle cur_rot = veh.pivot_rotation[0];
    const units::angle next_dir = to_angle( turn_dir );
    out_next_pivot = ( next_dir == cur_rot )
                     ? veh.pivot_anchor[0]
                     : ccb::domains::vehicles::kinematics::pivot_point( veh, here );
    tripoint_rel_ms pivot_disp;
    ccb::domains::vehicles::topology::coord_translate(
        veh, cur_rot, out_next_pivot, veh.pivot_anchor[0], pivot_disp );
    return pivot_disp.xy();
}

int choose_safe_lane_target_y( const std::vector<int> &ys, int mid_y, bool right_lane_bias )
{
    if( ys.empty() ) {
        return mid_y;
    }
    struct lane_acc {
        int sum = 0;
        int cnt = 0;
        void add( int y ) {
            sum += y;
            ++cnt;
        }
    };
    const std::unordered_set<int> y_set( ys.begin(), ys.end() );
    std::array<lane_acc, 6> acc{}; // [0]=r_int_strict, [1]=r_int, [2]=r_strict, [3]=r, [4]=l_int, [5]=l
    for( int y : ys ) {
        const bool inner = y_set.count( y - 1 ) != 0 && y_set.count( y + 1 ) != 0;
        if( y >= mid_y ) {
            acc[3].add( y );
            if( inner ) {
                acc[1].add( y );
            }
            if( y > mid_y ) {
                acc[2].add( y );
                if( inner ) {
                    acc[0].add( y );
                }
            }
        } else {
            acc[5].add( y );
            if( inner ) {
                acc[4].add( y );
            }
        }
    }
    const std::array<int, 6> order = right_lane_bias
                                     ? std::array<int, 6> { 0, 1, 2, 3, 4, 5 }
                                     :
                                     std::array<int, 6> { 4, 5, 1, 3, 0, 2 };
    for( int idx : order ) {
        if( acc[idx].cnt > 0 ) {
            return acc[idx].sum / acc[idx].cnt;
        }
    }
    return mid_y;
}

bool should_align_omt_seam( map &here, const tripoint_abs_ms &veh_pos,
                            const tripoint_abs_omt &current_omt,
                            const tripoint_rel_omt &lat_diff,
                            const tripoint_rel_omt &fwd_diff,
                            const std::function<bool( map &, const tripoint_bub_ms & )> &is_paved )
{
    const bool lat_cardinal = ( std::abs( lat_diff.x() ) + std::abs( lat_diff.y() ) ) == 1;
    const bool fwd_cardinal = ( std::abs( fwd_diff.x() ) + std::abs( fwd_diff.y() ) ) == 1;
    if( !lat_cardinal || !fwd_cardinal ||
        ( lat_diff.x() * fwd_diff.x() + lat_diff.y() * fwd_diff.y() ) != 0 ) {
        return false;
    }
    const bool lat_x = lat_diff.x() != 0;
    const int edge = lat_x
                     ? ( lat_diff.x() > 0 ? ( current_omt.x() + 1 ) * OMT_SIZE
                         : current_omt.x() * OMT_SIZE - 1 )
                     : ( lat_diff.y() > 0 ? ( current_omt.y() + 1 ) * OMT_SIZE
                         : current_omt.y() * OMT_SIZE - 1 );
    const int veh_lat = lat_x ? veh_pos.x() : veh_pos.y();
    const int dist_to_seam = std::abs( edge - veh_lat );
    if( dist_to_seam > 8 ) {
        return false;
    }
    const point fwd_step( fwd_diff.x(), fwd_diff.y() );
    const point lat_step( lat_diff.x(), lat_diff.y() );
    const point base_pt = lat_x ? point( edge, veh_pos.y() ) : point( veh_pos.x(), edge );
    int paved_both_sides = 0;
    for( int fwd_off : {
             0, OMT_SIZE / 2, OMT_SIZE
         } ) {
        bool cur_side = false;
        bool next_side = false;
        for( int lat_off = 0; lat_off <= 6; ++lat_off ) {
            const point cur_p = base_pt + fwd_step * fwd_off - lat_step * ( lat_off + 1 );
            const point nxt_p = base_pt + fwd_step * fwd_off + lat_step * lat_off;
            const tripoint_bub_ms cur_b = here.get_bub( tripoint_abs_ms( cur_p.x, cur_p.y, veh_pos.z() ) );
            const tripoint_bub_ms nxt_b = here.get_bub( tripoint_abs_ms( nxt_p.x, nxt_p.y, veh_pos.z() ) );
            if( here.inbounds( cur_b ) && is_paved( here, cur_b ) ) {
                cur_side = true;
            }
            if( here.inbounds( nxt_b ) && is_paved( here, nxt_b ) ) {
                next_side = true;
            }
        }
        if( cur_side && next_side ) {
            ++paved_both_sides;
        }
    }
    return paved_both_sides >= 2;
}

int compute_paved_corridor_lateral_shift(
    map &here, const tripoint_abs_ms &veh_pos, const tripoint_abs_omt &current_omt,
    const tripoint_rel_omt &fwd_diff,
    const std::function<bool( map &, const tripoint_bub_ms & )> &is_paved )
{
    if( std::abs( fwd_diff.x() ) + std::abs( fwd_diff.y() ) != 1 ) {
        return 0;
    }
    const point fwd_step( fwd_diff.x(), fwd_diff.y() );
    // Perpendicular unit axis matching nav_to_map lateral direction.
    const point lat_step( -fwd_diff.y(), fwd_diff.x() );
    const point mid_pt = project_to<coords::ms>( current_omt ).raw().xy() +
                         point( OMT_SIZE / 2, OMT_SIZE / 2 );
    const point veh_rel = veh_pos.raw().xy() - mid_pt;
    const int veh_lat_rel = veh_rel.x * lat_step.x + veh_rel.y * lat_step.y;
    int shifted_sum = 0;
    int shifted_hits = 0;
    int shifted_rows = 0;
    constexpr int scan_radius = OMT_SIZE + OMT_SIZE / 3;
    for( int fwd_off : {
             0, OMT_SIZE / 2, OMT_SIZE, OMT_SIZE + OMT_SIZE / 2
         } ) {
        int best_start = 0;
        int best_end = -1;
        int best_dist = scan_radius * 2;
        int run_start = 0;
        bool in_run = false;
        for( int lat = -scan_radius; lat <= scan_radius + 1; ++lat ) {
            const point p = mid_pt + fwd_step * fwd_off + lat_step * lat;
            const tripoint_bub_ms bub = here.get_bub( tripoint_abs_ms( p.x, p.y, veh_pos.z() ) );
            const bool paved = lat <= scan_radius && here.inbounds( bub ) && is_paved( here, bub );
            if( paved && !in_run ) {
                run_start = lat;
                in_run = true;
            } else if( !paved && in_run ) {
                const int run_end = lat - 1;
                const int dist = veh_lat_rel < run_start ? run_start - veh_lat_rel :
                                 ( veh_lat_rel > run_end ? veh_lat_rel - run_end : 0 );
                if( ( run_end - run_start + 1 ) >= 2 &&
                    ( dist < best_dist || ( dist == best_dist &&
                                            ( run_end - run_start ) > ( best_end - best_start ) ) ) ) {
                    best_start = run_start;
                    best_end = run_end;
                    best_dist = dist;
                }
                in_run = false;
            }
        }
        if( best_end >= best_start ) {
            shifted_sum += ( best_start + best_end );
            shifted_hits += 2;
            ++shifted_rows;
        }
    }
    if( shifted_hits < 4 || shifted_rows < 2 ) {
        return 0;
    }
    const int road_shift = static_cast<int>( std::lround(
                               static_cast<double>( shifted_sum ) / shifted_hits ) );
    if( std::abs( road_shift ) <= 4 ) {
        return 0;
    }
    constexpr int max_veh_margin = OMT_SIZE / 2 - 2;
    return std::clamp( road_shift, veh_lat_rel - max_veh_margin, veh_lat_rel + max_veh_margin );
}

void mark_other_vehicle_hulls( map &here, const vehicle &driven_veh, auto_navigation_data &data )
{
    for( const wrapped_vehicle &entry : here.get_vehicles() ) {
        const vehicle *other = entry.v;
        if( other == nullptr || other == &driven_veh || !other->is_subtile() ) {
            continue;
        }
        const tripoint_abs_ms other_pos = other->pos_abs();
        const bool moving = other->velocity != 0;
        for( const point_rel_ms &rel : collect_subtile_hull_tiles(
                 *other, other->pivot_anchor[0], other->pivot_rotation[0] ) ) {
            const point view_pt = data.to_view( other_pos + rel );
            if( !data.view_bounds.contains( view_pt ) || other_pos.z() != data.ground_z[view_pt] ) {
                continue;
            }
            data.is_obstacle[view_pt] = true;
            if( moving ) {
                data.is_dynamic_hazard[view_pt] = true;
            } else {
                data.is_static_obstacle[view_pt] = true;
            }
        }
    }
}

bool collides_other_subtile_vehicle( map &here, const vehicle &driven_veh,
                                     const point_rel_ms &next_pivot,
                                     const units::angle &next_dir,
                                     const point_rel_ms &step_offset )
{
    const tripoint_abs_ms self_pos = driven_veh.pos_abs();
    const point self_next_base = self_pos.raw().xy() + step_offset.raw();
    const auto self_hulls = compute_subtile_hull_obbs(
                                driven_veh, next_pivot, next_dir, self_next_base );
    if( self_hulls.empty() ) {
        return false;
    }
    for( const wrapped_vehicle &entry : here.get_vehicles() ) {
        const vehicle *other = entry.v;
        if( other == nullptr || other == &driven_veh || !other->is_subtile() ) {
            continue;
        }
        const tripoint_abs_ms other_pos = other->pos_abs();
        if( square_dist( other_pos.raw().xy(), self_next_base ) > 12 * 12 ) {
            continue;
        }
        const auto other_hulls = compute_subtile_hull_obbs(
                                     *other, other->pivot_anchor[0], other->pivot_rotation[0],
                                     other_pos.raw().xy() );
        for( const deck_hull_obb &a : self_hulls ) {
            for( const deck_hull_obb &b : other_hulls ) {
                if( self_pos.z() + a.mount_level == other_pos.z() + b.mount_level &&
                    ccb::domains::vehicles::subtile::obbs_overlap( a.box, b.box ) ) {
                    return true;
                }
            }
        }
    }
    return false;
}

tripoint_bub_ms auto_navigation_data::adjust_z( map &here, const tripoint_bub_ms &p ) const
{
    if( !land_ok ) {
        return p;
    }
    const point pt_view = to_view( here, p );
    if( !view_bounds.contains( pt_view ) ) {
        debugmsg( "Autodrive tried to adjust zlevel on out-of-bounds point p=%s", p.to_string() );
        return p; // shouldn't happen, but who knows.
    }
    return { p.xy(), ground_z[pt_view] };
}

tripoint_abs_ms auto_navigation_data::adjust_z( const tripoint_abs_ms &p ) const
{
    if( !land_ok ) {
        return p;
    }
    const point pt_view = to_view( p );
    if( !view_bounds.contains( pt_view ) ) {
        debugmsg( "Autodrive tried to adjust zlevel on out-of-bounds point p=%s", p.to_string() );
        return p; // shouldn't happen, but who knows.
    }
    return { p.xy(), ground_z[pt_view] };
}
} // namespace vehicle_autodrive_detail

bool vehicle::autodrive_controller::record_progress_or_check_stall( const vehicle &veh )
{
    const tripoint_abs_ms cur_pos = veh.pos_abs();
    if( cur_pos != last_stall_pos ) {
        zero_speed_turns = 0;
        last_stall_pos = cur_pos;
        return false;
    }
    ++zero_speed_turns;
    return ( veh.cruise_velocity == 0 && zero_speed_turns >= 6 ) || zero_speed_turns >= 12;
}

bool vehicle::autodrive_controller::has_creature_hazard_near(
    map &here, const tripoint_bub_ms &center, const int radius ) const
{
    if( here.world() == nullptr || here.world()->creatures() == nullptr ) {
        return false;
    }
    const creature_tracker &creatures = *here.world()->creatures();
    for( int ox = -radius; ox <= radius; ++ox ) {
        for( int oy = -radius; oy <= radius; ++oy ) {
            const tripoint_bub_ms adj = center + point_rel_ms( ox, oy );
            const Creature *critter = creatures.creature_at( adj, true );
            if( critter != nullptr && critter != &driver &&
                critter->get_size() != creature_size::tiny && driver.sees( here, *critter ) ) {
                return true;
            }
        }
    }
    return false;
}

bool vehicle::autodrive_controller::has_untracked_creature_ahead( map &here ) const
{
    if( here.world() == nullptr || here.world()->creatures() == nullptr ||
        data.view_bounds.p_max.x <= data.view_bounds.p_min.x ) {
        return false;
    }
    const tripoint_bub_ms veh_pos = driven_veh.pos_bub( here );
    const creature_tracker &creatures = *here.world()->creatures();
    constexpr int scan_radius = 24;
    for( int ox = -scan_radius; ox <= scan_radius; ++ox ) {
        for( int oy = -scan_radius; oy <= scan_radius; ++oy ) {
            const tripoint_bub_ms raw_p = veh_pos + point_rel_ms( ox, oy );
            const point view_pt = data.to_view( here, raw_p );
            if( !data.view_bounds.contains( view_pt ) || data.is_dynamic_hazard[view_pt] ) {
                continue;
            }
            const tripoint_bub_ms p = data.adjust_z( here, raw_p );
            const Creature *critter = creatures.creature_at( p, true );
            if( critter != nullptr && critter != &driver &&
                critter->get_size() != creature_size::tiny && driver.sees( here, *critter ) ) {
                return true;
            }
        }
    }
    return false;
}
