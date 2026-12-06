#include "domains/vehicles/vehicle.h" // IWYU pragma: associated

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <queue>
#include <string>
#include <unordered_set>
#include <utility>
#include <vector>

#include "domains/systems/coordinates.h"
#include "domains/creatures/creature_tracker.h"
#include "domains/map/cuboid_rectangle.h"
#include "domains/systems/debug.h"
#include "domains/systems/enums.h"
#include "domains/map/field.h"
#include "domains/map/flood_fill.h"
#include "domains/systems/hash_utils.h"
#include "domains/map/line.h"
#include "domains/map/map_iterator.h"
#include "domains/map/map_memory.h"
#include "domains/map/map_scale_constants.h"
#include "domains/map/mapdata.h"
#include "domains/systems/mdarray.h"
#include "domains/map/point.h"
#include "sim/world/world_runtime.h"
#include "domains/map/tileray.h"
#include "domains/systems/translations.h"
#include "domains/systems/type_id.h"
#include "domains/systems/units.h"
#include "domains/vehicles/veh_type.h"
#include "domains/vehicles/vpart_position.h"
#include "domains/map/map_fields_scent_ops.h"
#include "domains/map/map_pathfinding_ops.h"
#include "domains/vehicles/vehicle_autopilot_planner.h"
#include "domains/vehicles/vehicle_kinematics.h"
#include "domains/vehicles/vehicle_topology_ops.h"
#include "domains/vehicles/vehicle_autodrive_split_internal.h"

using namespace vehicle_autodrive_detail;

void vehicle::autodrive_controller::compute_coordinates()
{
    data.view_bounds = { point::zero, {NAV_VIEW_SIZE_X, NAV_VIEW_SIZE_Y} };
    data.nav_bounds = { point::zero, {NAV_MAP_SIZE_X, NAV_MAP_SIZE_Y} };
    data.next_omt_bounds = { {OMT_SIZE, 0}, {OMT_SIZE * 2, OMT_SIZE} };

    const tripoint_rel_omt omt_diff = data.next_omt - data.current_omt;
    quad_rotation next_dir = to_quad_rotation( omt_diff.raw().xy() );
    point mid_omt( OMT_SIZE / 2, OMT_SIZE / 2 );
    const tripoint_abs_ms abs_mid_omt = project_to<coords::ms>( data.current_omt ) + mid_omt;

    data.nav_to_view = { point::zero, quad_rotation::d0, {NAV_VIEW_PADDING, NAV_VIEW_PADDING} } ;
    data.nav_to_map = { mid_omt, next_dir, abs_mid_omt.raw().xy() };
    data.view_to_map = data.nav_to_map;
    data.view_to_map.pre_offset += data.nav_to_view.post_offset;
}

vehicle_profile vehicle::autodrive_controller::compute_profile( map &here,
        orientation facing ) const
{
    vehicle_profile ret;
    tileray tdir( to_angle( facing ) );
    ret.tdir = tdir;
    std::map<int, std::pair<int, int>> extent_map;
    const point_rel_ms pivot = ccb::domains::vehicles::kinematics::pivot_point( driven_veh,  here );
    for( const vehicle_part &part : driven_veh.parts ) {
        if( part.removed ) {
            continue;
        }
        tripoint_rel_ms pos;
        ccb::domains::vehicles::topology::coord_translate( driven_veh,  tdir, pivot, part.mount, pos );
        if( extent_map.find( pos.y() ) == extent_map.end() ) {
            extent_map[pos.y()] = {pos.x(), pos.x()};
        } else {
            auto &extent = extent_map[pos.y()];
            extent.first = std::min( extent.first, pos.x() );
            extent.second = std::max( extent.second, pos.x() );
        }
    }
    for( const auto &extent : extent_map ) {
        const int y = extent.first;
        const int x_min = extent.second.first;
        const int x_max = extent.second.second;
        for( int x = x_min; x <= x_max; x++ ) {
            ret.occupied_zone.emplace_back( x, y );
        }
    }
    for( int part_num : driven_veh.rotors ) {
        const vehicle_part &part = driven_veh.part( part_num );
        const int diameter = part.info().rotor_info->rotor_diameter;
        const int radius = ( diameter + 1 ) / 2;
        if( radius > 0 ) {
            tripoint_rel_ms pos;
            ccb::domains::vehicles::topology::coord_translate( driven_veh,  tdir, pivot, part.mount, pos );
            for( tripoint_rel_ms pt : points_in_radius( pos, radius ) ) {
                ret.occupied_zone.emplace_back( pt.xy().raw() );
            }
        }
    }
    // figure out the maximum amount of displacement that can happen from advancing the
    // tileray a single step by advancing it a bunch of times and reducing the x and y
    // components of the displacement to at most 1
    constexpr int far_advance = 100;
    tdir.advance( far_advance );
    const point increment( signum( tdir.dx() ), signum( tdir.dy() ) );
    // compute the subset of vehicle points that would move to previously unoccupied spots
    // (a.k.a. "moving first") when the vehicle moves one step; these are the only points
    // we need to check for collision when the vehicle is moving in this direction
    const std::unordered_set<point_rel_ms> occupied_set( ret.occupied_zone.begin(),
            ret.occupied_zone.end() );
    for( const point_rel_ms &pt : ret.occupied_zone ) {
        if( occupied_set.find( pt + increment ) == occupied_set.end() ) {
            ret.collision_points.emplace_back( pt );
        }
    }
    return ret;
}

// Return true if the map tile at the given position (in map coordinates)
// can be driven on (not an obstacle).
// The logic should match what is in vehicle::part_collision().
bool vehicle::autodrive_controller::check_drivable( map &here, const tripoint_bub_ms &pt ) const
{
    // check if another vehicle is there; tiles occupied by the current
    // vehicle are evidently drivable
    const optional_vpart_position ovp = here.veh_at( pt );
    if( ovp ) {
        // Known corner case: some furniture can be driven over, but will collide with
        // wheel parts; if the vehicle starts over such a furniture we'll mark that tile
        // as safe and may collide with it by turning; however if we mark it unsafe
        // we'll have no viable paths away from the starting point.
        return &ovp->vehicle() == &driven_veh;
    }

    const tripoint_abs_ms pt_abs = here.get_abs( pt );
    const tripoint_abs_omt pt_omt = project_to<coords::omt>( pt_abs );
    // only check visibility for the current OMT, we'll check other OMTs when
    // we reach them
    if( pt_omt == data.current_omt ) {
        // driver must see the tile or have seen it before in order to plan a route over it
        if( !driver.sees( here, pt ) ) {
            if( driver.world() == nullptr || &driver != &driver.world()->u() ) {
                return false;
            }
            if( !driver.is_map_memory_valid() ) {
                debugmsg( "autodrive querying uninitialized map memory at %s", pt_abs.to_string() );
                return false;
            }
            if( !driver.is_tile_memorized( pt_abs ) ) {
                // Some air-drivable tiles don't get memorized, so pretend they are visible
                // or flying vehicles can't plan through open air or treetops.
                if( !( data.air_ok && air_autodrive_allows( here, pt ) ) ) {
                    return false;
                }
            }
        }
    }

    // check for creatures
    // TODO: padding around monsters
    Creature *critter = ( here.world() != nullptr && here.world()->creatures() != nullptr )
                        ? here.world()->creatures()->creature_at( pt, true )
                        : nullptr;
    if( critter && driver.sees( here, *critter ) ) {
        return false;
    }

    // don't drive over visible traps
    if( here.can_see_trap_at( pt, driver ) ) {
        return false;
    }

    // don't drive over junk which could damage our wheels, the player must always manually do that.
    if( here.has_items( pt ) ) {
        return false;
    }

    // check for furniture that hinders movement; furniture with 0 move cost
    // can be driven on
    const furn_id &furniture = here.furn( pt );
    if( furniture != furn_str_id::NULL_ID() && furniture.obj().movecost != 0 ) {
        return false;
    }

    const ter_id &terrain = here.ter( pt );
    if( terrain == ter_str_id::NULL_ID() ) {
        return false;
    }
    // Open air and treetops are obstacles to non-flying vehicles, but not to flying vehicles.
    if( data.air_ok && air_autodrive_allows( here, pt ) ) {
        return true;
    }
    if( ccb::domains::maps::is_open_air( here,  pt ) ) {
        return false;
    }
    const ter_t &terrain_type = terrain.obj();
    // watercraft can drive on water
    if( data.water_ok && terrain_type.has_flag( ter_furn_flag::TFLAG_SWIMMABLE ) ) {
        return true;
    }
    // remaining checks are for land-based navigation
    if( !data.land_ok ) {
        return false;
    }
    // NOLINTNEXTLINE(bugprone-branch-clone)
    if( terrain_type.movecost <= 0 ) {
        // walls and other impassable terrain
        return false;
    } else if( terrain_type.movecost == 2 || terrain_type.has_flag( ter_furn_flag::TFLAG_NOCOLLIDE ) ) {
        // terrain with neutral move cost or tagged with NOCOLLIDE will never cause
        // collisions
        return true;
    } else if( terrain_type.is_smashable() ) {
        // bashable terrain (but not bashable floors) will cause collisions
        return false;
    } else if( terrain_type.has_flag( ter_furn_flag::TFLAG_LIQUID ) ) {
        // water and lava
        return false;
    }
    return true;
}

void vehicle::autodrive_controller::compute_obstacles( map &here )
{
    const int z = data.current_omt.z();
    point_queue ramp_points;
    for( int dx = 0; dx < NAV_VIEW_SIZE_X; dx++ ) {
        for( int dy = 0; dy < NAV_VIEW_SIZE_Y; dy++ ) {
            const tripoint_abs_ms abs_map_pt( data.view_to_map.transform( point( dx, dy ), z ) );
            const tripoint_bub_ms p = here.get_bub( abs_map_pt );
            data.is_obstacle[dx][dy] = !check_drivable( here, p );
            data.ground_z[dx][dy] = z;
            enqueue_if_ramp( ramp_points, here, p );
        }
    }
    compute_obstacles_from_enqueued_ramp_points( ramp_points, here );
}

// Checks whether `p` is a drivable ramp up or down,
// and if so adds the ramp's destination tripoint to `ramp_points`
void vehicle::autodrive_controller::enqueue_if_ramp( point_queue &ramp_points,
        const map &here, const tripoint_bub_ms &p ) const
{
    if( !data.land_ok ) {
        return;
    }
    ramp_points.visited.emplace( p );
    if( p.z() < OVERMAP_HEIGHT && here.has_flag( ter_furn_flag::TFLAG_RAMP_UP, p ) ) {
        ramp_points.enqueue( p + tripoint::above );
    }
    if( p.z() > -OVERMAP_DEPTH && here.has_flag( ter_furn_flag::TFLAG_RAMP_DOWN, p ) ) {
        ramp_points.enqueue( p + tripoint::below );
    }
}

// Flood-fills from all enqueued points of up or down ramps. For each connected point, we
// set `is_obstacle` and `ground_z` again, based on whether they are an obstacle or not on
// this zlevel.
void vehicle::autodrive_controller::compute_obstacles_from_enqueued_ramp_points(
    point_queue &ramp_points, map &here )
{
    auto is_drivable = [this, &here]( const tripoint_bub_ms & p ) {
        return here.inbounds( p ) && check_drivable( here, p );
    };
    while( !ramp_points.to_check.empty() ) {
        const tripoint_bub_ms ramp_point = ramp_points.to_check.front();
        ramp_points.to_check.pop();
        for( const tripoint_bub_ms &p : ff::point_flood_fill_4_connected<std::vector>( ramp_point,
                ramp_points.visited, is_drivable ) ) {
            const point pt_view = data.to_view( here, p );
            if( !data.view_bounds.contains( pt_view ) ) {
                continue;
            }
            // We now know that point p is drivable (and not an obstacle) on this zlevel, since
            // it passed the is_drivable check.
            if( data.is_obstacle[pt_view] ) {
                // We have examined this point previously on a different zlevel but conluded
                // that it was an obstacle at that zlevel. But on this zlevel it is apparently
                // not an obstacle, so this must be our groundlevel.
                data.ground_z[pt_view] = p.z();
            } else {
                data.ground_z[pt_view] = std::min( data.ground_z[pt_view], p.z() );
            }
            data.is_obstacle[pt_view] = false;
            enqueue_if_ramp( ramp_points, here, p );
        }
    };
}

void vehicle::autodrive_controller::compute_valid_positions()
{
    const coord_transformation veh_rot = { point::zero, -data.nav_to_map.rotation, point::zero };
    for( orientation facing : all_orientations() ) {
        const vehicle_profile &profile = data.profile( data.nav_to_map.transform( facing ) );
        for( int mx = 0; mx < NAV_MAP_SIZE_X; mx++ ) {
            for( int my = 0; my < NAV_MAP_SIZE_Y; my++ ) {
                const point nav_pt( mx, my );
                bool valid = true;
                for( const point_rel_ms &veh_pt : profile.occupied_zone ) {
                    const point view_pt = data.nav_to_view.transform( nav_pt ) + veh_rot.transform(
                                              veh_pt.raw() ) - veh_rot.transform( point::zero );
                    if( !data.view_bounds.contains( view_pt ) || data.is_obstacle[view_pt.x][view_pt.y] ) {
                        valid = false;
                        break;
                    }
                }
                data.valid_position( facing, nav_pt ) = valid;
            }
        }
    }
}

void vehicle::autodrive_controller::compute_goal_zone()
{
    data.goal_zone.clear();
    coord_transformation goal_transform;
    if( data.next_next_omt.xy() != data.next_omt.xy() ) {
        // set the goal at the edge of next_omt and next_next_omt (in next_omt
        // space, pointing towards next_next_omt)
        const point next_omt_middle( OMT_SIZE + OMT_SIZE / 2, OMT_SIZE / 2 );
        const tripoint_rel_omt omt_diff = data.next_next_omt - data.next_omt;
        const quad_rotation rotation = to_quad_rotation( omt_diff.raw().xy() ) - data.nav_to_map.rotation;
        goal_transform = {next_omt_middle, rotation, next_omt_middle};
    } else {
        // set the goal at the edge of cur_omt and next_omt (in next_omt space,
        // pointing away from cur_omt)
        goal_transform = { point( OMT_SIZE - 1, 0 ), quad_rotation::d0, point::zero };
    }
    constexpr int max_turns = NUM_ORIENTATIONS / 8 + 1;
    const int x = 2 * OMT_SIZE - 1;
    for( int turns = -max_turns; turns <= max_turns; turns++ ) {
        const orientation dir = orientation::d0 + turns;
        static_assert( NAV_MAP_SIZE_Y == OMT_SIZE, "Unexpected nav map size" );
        for( int y = 0; y < OMT_SIZE; y++ ) {
            const point pt( x, y );
            const node_address addr = goal_transform.transform( pt, dir );
            if( data.valid_position( addr ) ) {
                data.goal_zone.insert( addr );
            }
        }
    }
    data.goal_points[0] = point( OMT_SIZE, OMT_SIZE / 2 - 1 );
    data.goal_points[1] = goal_transform.transform( point( x, OMT_SIZE / 2 - 1 ) );
}

void vehicle::autodrive_controller::precompute_data( map &here )
{
    const tripoint_abs_omt current_omt = driven_veh.pos_abs_omt();
    const tripoint_abs_omt next_omt = driver.mind().omt_path.back();
    const tripoint_abs_omt next_next_omt = driver.mind().omt_path.size() >= 2 ?
                                           driver.mind().omt_path[driver.mind().omt_path.size() - 2] : next_omt;
    if( current_omt != data.current_omt || next_omt != data.next_omt ||
        next_next_omt != data.next_next_omt ) {
        data.current_omt = current_omt;
        data.next_omt = next_omt;
        data.next_next_omt = next_next_omt;

        // initialize car and driver properties
        data.land_ok = ccb::domains::vehicles::kinematics::valid_wheel_config( driven_veh,  here );
        data.water_ok = driven_veh.can_float( here );
        data.is_flying = ccb::domains::vehicles::kinematics::is_aircraft( driven_veh,  here ) && driven_veh.is_flying_in_air();
        data.air_ok = data.is_flying;
        data.max_cautious_speed_tps = std::min(
                                          data.is_flying ? MAX_AIR_SPEED_TPS : MAX_CAUTIOUS_SPEED_TPS,
                                          driven_veh.safe_velocity( here ) / VMIPH_PER_TPS
                                      );
        data.max_greedy_speed_tps = std::min(
                                        MAX_GREEDY_SPEED_TPS,
                                        driven_veh.safe_velocity( here ) / VMIPH_PER_TPS
                                    );
        data.acceleration.resize( data.max_cautious_speed_tps );
        for( int speed_tps = 0; speed_tps < data.max_cautious_speed_tps; speed_tps++ ) {
            data.acceleration[speed_tps] = driven_veh.acceleration( here, true, speed_tps * VMIPH_PER_TPS );
        }
        // TODO: compute from driver's skill and speed stat
        // TODO: change it during simulation based on vehicle speed and terrain
        // or maybe just keep track of player moves?
        data.max_steer = 1;
        for( orientation dir : all_orientations() ) {
            data.profile( dir ) = compute_profile( here, dir );
        }

        // initialize navigation data
        compute_coordinates();
        compute_obstacles( here );
        compute_valid_positions();
        compute_goal_zone();
        data.path.clear();
    }
}
