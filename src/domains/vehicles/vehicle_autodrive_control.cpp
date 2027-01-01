#include "domains/vehicles/vehicle.h" // IWYU pragma: associated

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdlib>
#include <functional>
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
#include "domains/map/line.h"
#include "domains/map/mapdata.h"
#include "domains/systems/mdarray.h"
#include "domains/map/point.h"
#include "sim/world/world_runtime.h"
#include "domains/map/tileray.h"
#include "domains/systems/translations.h"
#include "domains/systems/units.h"
#include "domains/vehicles/veh_type.h"
#include "domains/vehicles/vpart_position.h"
#include "domains/map/map_fields_scent_ops.h"
#include "domains/map/map_pathfinding_ops.h"
#include "domains/vehicles/vehicle_autopilot_planner.h"
#include "domains/vehicles/vehicle_kinematics.h"
#include "domains/vehicles/vehicle_autodrive_internal.h"
#include "domains/character/character.h"
#include "domains/worldgen/overmap_travel_path.h"

using namespace vehicle_autodrive_detail;

scored_address vehicle::autodrive_controller::compute_node_score( const node_address &addr,
        const navigation_node &node ) const
{
    constexpr int cost_mult = 1;
    constexpr int forward_dist_mult = 10;
    constexpr int side_dist_mult = 8;
    constexpr int angle_mult = 2;
    constexpr int oncoming_lane_penalty = 4;
    constexpr int off_road_heuristic_penalty = 48;
    scored_address ret{ addr, 0, node.cost };
    ret.score += cost_mult * node.cost;
    if( node.is_goal ) {
        return ret;
    }
    const point view_pt = data.nav_to_view.transform( addr.get_point() );
    if( data.view_bounds.contains( view_pt ) ) {
        ret.score += data.clearance_penalty[view_pt];
        if( data.has_paved_road_corridor && !data.is_paved_surface[view_pt] ) {
            ret.score += off_road_heuristic_penalty;
        }
        if( data.right_lane_bias && data.is_paved_surface[view_pt] && addr.y < data.road_center_y ) {
            ret.score += oncoming_lane_penalty;
        }
    }
    const int omt_index = std::min( std::max( addr.x / OMT_SIZE, 0 ),
                                    static_cast<int>( data.goal_points.size() ) - 1 );
    const point waypoint_delta = data.goal_points[omt_index] - addr.get_point();
    const point goal_delta = data.goal_points.back() - addr.get_point();
    const orientation waypoint_dir = approx_orientation( waypoint_delta.x, waypoint_delta.y );
    ret.score += forward_dist_mult * std::abs( goal_delta.x );
    ret.score += side_dist_mult * std::abs( goal_delta.y );
    if( waypoint_delta.x > OMT_SIZE / 4 ) {
        ret.score += angle_mult * std::abs( orientation_diff( addr.facing_dir, waypoint_dir ) );
    }
    return ret;
}

void vehicle::autodrive_controller::compute_next_nodes( const node_address &addr,
        const navigation_node &node, int target_speed_tps,
        std::vector<std::pair<node_address, navigation_node>> &next_nodes )
const
{
    constexpr int move_cost = 10;
    constexpr int reversal_cost = 14;
    const int sign = target_speed_tps > 0 ? 1 : -1;
    const int target_speed = target_speed_tps * VMIPH_PER_TPS;
    const int cur_omt = addr.x / OMT_SIZE;
    int next_speed = target_speed;
    int num_tiles_to_move = std::abs( target_speed_tps );
    if( target_speed_tps > 1 && node.speed < target_speed && !data.acceleration.empty() ) {
        const int cur_tps = std::min( std::max( node.speed / VMIPH_PER_TPS, 0 ),
                                      static_cast<int>( data.acceleration.size() ) - 1 );
        next_speed = std::min( std::max<int>( node.speed, 0 ) + data.acceleration[cur_tps], target_speed );
        num_tiles_to_move = next_speed / VMIPH_PER_TPS;
    }
    const int cur_err = std::abs( orientation_diff( addr.facing_dir, orientation::d0 ) );
    for( int steer = -data.max_steer; steer <= data.max_steer; steer++ ) {
        node_address next_addr = addr;
        next_addr.facing_dir = addr.facing_dir + steer;
        const int next_err = std::abs( orientation_diff( next_addr.facing_dir, orientation::d0 ) );
        // Prevent 360-degree repositioning donuts inside a corridor (still allows straightening out).
        if( next_err > 7 && next_err >= cur_err ) {
            continue;
        }
        tileray tdir = data.profile( next_addr.facing_dir ).tdir;
        if( steer == 0 ) {
            tdir.advance( node.tileray_steps );
        }
        bool ok = true;
        bool goal_found = false;
        for( int i = 0; i < num_tiles_to_move && ok; i++ ) {
            tdir.advance( sign );
            next_addr.x += tdir.dx();
            next_addr.y += tdir.dy();
            if( !data.nav_bounds.contains( next_addr.get_point() ) ) {
                // it's ok to go out of bounds only from the "next" omt and only
                // after crossing the goal zone
                if( cur_omt == 0 || !goal_found ) {
                    ok = false;
                }
            } else if( !data.valid_position( next_addr ) ) {
                ok = false;
            } else if( !goal_found && data.goal_zone.find( next_addr ) != data.goal_zone.end() ) {
                goal_found = true;
            }
        }
        if( !ok ) {
            continue;
        }
        const int next_omt = next_addr.x / OMT_SIZE;
        if( next_omt < cur_omt ) {
            // no going back to a previous omt
            continue;
        }
        navigation_node next_node;
        next_node.prev = addr;
        next_node.tileray_steps = num_tiles_to_move + ( !steer ? node.tileray_steps : 0 );
        const point view_next = data.nav_to_view.transform( next_addr.get_point() );
        const bool in_view = data.view_bounds.contains( view_next );
        const int step_clearance = in_view ?
                                   static_cast<int>( data.clearance_penalty[view_next] ) / 2 : 0;
        const bool off_road = data.has_paved_road_corridor && in_view &&
                              !data.is_paved_surface[view_next];
        bool footprint_off_road = false;
        if( data.has_paved_road_corridor && in_view && !off_road ) {
            const coord_transformation veh_rot = { point::zero, -data.nav_to_map.rotation, point::zero };
            const point zero_rot = veh_rot.transform( point::zero );
            const vehicle_profile &next_prof = data.profile( data.nav_to_map.transform(
                                                   next_addr.facing_dir ) );
            for( const point_rel_ms &vp : next_prof.occupied_zone ) {
                const point fp_view = view_next + veh_rot.transform( vp.raw() ) - zero_rot;
                if( data.view_bounds.contains( fp_view ) && !data.is_paved_surface[fp_view] ) {
                    footprint_off_road = true;
                    break;
                }
            }
        }
        const int off_road_cost = off_road ? 64 * num_tiles_to_move :
                                  ( footprint_off_road ? 18 * num_tiles_to_move : 0 );
        const int lane_cost = ( data.right_lane_bias && in_view && data.is_paved_surface[view_next] &&
                                next_addr.y < data.road_center_y ) ? 4 : 0;
        const int abs_steer = std::abs( steer );
        const int steer_cost = abs_steer == 0 ? 0 : abs_steer == 1 ? 6 : abs_steer == 2 ? 16 : 30;
        const int wobble_cost = ( node.last_steer != 0 && steer != 0 &&
                                  signum( node.last_steer ) != signum( steer ) ) ? reversal_cost : 0;
        next_node.cost = node.cost + move_cost * num_tiles_to_move + steer_cost + wobble_cost +
                         step_clearance + off_road_cost + lane_cost;
        next_node.speed = next_speed;
        next_node.target_speed_tps = target_speed_tps;
        next_node.last_steer = static_cast<int8_t>( steer );
        next_node.is_goal = goal_found;
        next_nodes.emplace_back( next_addr, next_node );
    }
}

std::optional<std::vector<navigation_step>> vehicle::autodrive_controller::compute_path(
            int speed_tps ) const
{
    if( speed_tps == 0 || speed_tps < -1 ) {
        return std::nullopt;
    }
    constexpr int max_search_count = 25000;
    std::vector<navigation_step> ret;
    std::unordered_map<node_address, navigation_node, node_address_hasher> known_nodes;
    std::priority_queue<scored_address, std::vector<scored_address>, std::greater<>>
            open_set;
    const tripoint_abs_ms veh_pos = driven_veh.pos_abs();
    const node_address start = data.nav_to_map.inverse().transform(
                                   veh_pos.raw().xy(), to_orientation( driven_veh.face.dir() ) );
    known_nodes.emplace( start, make_start_node( start, driven_veh ) );
    open_set.push( scored_address{ start, 0, 0 } );
    std::vector<std::pair<node_address, navigation_node>> next_nodes;
    while( !open_set.empty() ) {
        const scored_address top_entry = open_set.top();
        const node_address cur_addr = top_entry.addr;
        open_set.pop();
        const navigation_node &cur_node = known_nodes[cur_addr];
        if( top_entry.g_cost > cur_node.cost ) {
            continue;
        }
        if( cur_node.is_goal ) {
            node_address addr = cur_addr;
            while( !( addr == start ) ) {
                const navigation_node &node = known_nodes.at( addr );
                const node_address &prev = node.prev;
                const tripoint_abs_ms prev_loc( data.nav_to_map.transform( prev.get_point(),
                                                data.current_omt.z() ) );
                ret.emplace_back( navigation_step{
                    data.adjust_z( prev_loc ),
                    data.nav_to_map.transform( addr.facing_dir ),
                    node.target_speed_tps
                } );
                addr = prev;
            }
            return ret;
        }
        next_nodes.clear();
        compute_next_nodes( cur_addr, cur_node, speed_tps, next_nodes );
        for( const auto &next : next_nodes ) {
            const node_address &next_addr = next.first;
            const navigation_node &next_node = next.second;
            auto iter = known_nodes.find( next_addr );
            if( iter == known_nodes.end() ) {
                if( known_nodes.size() < max_search_count ) {
                    known_nodes[next_addr] = next_node;
                    open_set.push( compute_node_score( next_addr, next_node ) );
                }
                continue;
            }
            const navigation_node &other_node = iter->second;
            if( next_node.cost >= other_node.cost ) {
                continue;
            }
            iter->second = next_node;
            open_set.push( compute_node_score( next_addr, next_node ) );
        }
    }
    return std::nullopt;
}

vehicle::autodrive_controller::autodrive_controller( const vehicle &driven_veh,
        const Character &driver ) : driven_veh( driven_veh ), driver( driver )
{
    data.clear();
}

void vehicle::autodrive_controller::check_safe_speed( map &here )
{
    const int safe_speed_tps = std::max( MIN_SPEED_TPS,
                                         driven_veh.safe_velocity( here ) / VMIPH_PER_TPS );
    if( data.base_cautious_speed_tps > safe_speed_tps ) {
        data.base_cautious_speed_tps = safe_speed_tps;
    }
    if( data.max_cautious_speed_tps > safe_speed_tps ) {
        data.max_cautious_speed_tps = safe_speed_tps;
    }
    if( data.max_greedy_speed_tps > safe_speed_tps ) {
        data.max_greedy_speed_tps = safe_speed_tps;
    }
}

bool vehicle::autodrive_controller::is_lookahead_hazard(
    map &here, const tripoint_bub_ms &veh_pos, const point_rel_ms &p,
    const bool check_adjacent_creatures ) const
{
    const tripoint_bub_ms next = data.adjust_z( here, veh_pos + p );
    if( !data.is_flying && !driver.sees( here, next ) ) {
        return true;
    }
    if( !check_drivable( here, next ) ) {
        return true;
    }
    if( !check_adjacent_creatures ) {
        return false;
    }
    return has_creature_hazard_near( here, next, 1 );
}

collision_check_result vehicle::autodrive_controller::check_collision_zone( map &here,
        orientation turn_dir, const bool check_adjacent_creatures )
{
    const tripoint_bub_ms veh_pos = driven_veh.pos_bub( here );

    // first check if we have any visibility in front, to prevent blind driving
    tileray face_dir = driven_veh.face;
    face_dir.advance();
    const point forward_offset( face_dir.dx(), face_dir.dy() );
    bool changed_zlevel = false;
    bool blind = true;
    for( const point_rel_ms &p : data.profile( to_orientation( face_dir.dir() ) ).collision_points ) {
        const tripoint_bub_ms next = data.adjust_z( here, veh_pos + forward_offset + p );
        if( driver.sees( here, next ) ) {
            blind = false;
        }
        // Known quirk: the player does not always see points above or below when driving
        // up or down ramps, which makes this check think that we should stop pathfinding.
        // So here we allow having no visibility in case the path changes zlevel.
        // Checks further down below in this method will make sure that we instead slow down.
        changed_zlevel |= ( next.z() != veh_pos.z() );
    }
    if( blind && !changed_zlevel ) {
        return collision_check_result::no_visibility;
    }

    // now check the area we're about to move into in 1 step, anything there
    // should force us to stop
    const orientation cur_face = to_orientation( driven_veh.face.dir() );
    const bool is_subtile = driven_veh.is_subtile();
    const int speed = std::min( driven_veh.velocity +
                                ccb::domains::vehicles::kinematics::current_acceleration( driven_veh, here ),
                                driven_veh.cruise_velocity );
    const int speed_tps = speed / VMIPH_PER_TPS;
    std::unordered_set<point_rel_ms> collision_zone;
    bool subtile_veh_hit = false;
    auto insert_step_hull = [&]( orientation step_dir, point_rel_ms & out_offset ) {
        const vehicle_profile &step_prof = data.profile( step_dir );
        tileray step_ray = step_dir == cur_face ? driven_veh.face : step_prof.tdir;
        step_ray.advance();
        out_offset = point_rel_ms( step_ray.dx(), step_ray.dy() );
        std::vector<point_rel_ms> subtile_tiles;
        if( is_subtile ) {
            point_rel_ms next_pivot;
            out_offset -= compute_subtile_turn_shift( driven_veh, here, step_dir, next_pivot );
            const units::angle step_angle = to_angle( step_dir );
            subtile_veh_hit |= collides_other_subtile_vehicle(
                                   here, driven_veh, next_pivot, step_angle, out_offset );
            subtile_tiles = collect_subtile_hull_tiles( driven_veh, next_pivot, step_angle );
        }
        for( const point_rel_ms &p : is_subtile ? subtile_tiles : step_prof.occupied_zone ) {
            collision_zone.insert( p + out_offset );
        }
    };
    point_rel_ms offset;
    insert_step_hull( turn_dir, offset );
    const int turn_delta = orientation_diff( turn_dir, cur_face );
    for( int step = 1; step < std::abs( turn_delta ); ++step ) {
        // Also guard intermediate steering steps in case driver moves run out mid-turn.
        point_rel_ms mid_offset;
        insert_step_hull( cur_face + step * signum( turn_delta ), mid_offset );
    }
    if( subtile_veh_hit ) {
        return collision_check_result::close_obstacle;
    }
    for( const point_rel_ms &p : collision_zone ) {
        if( !check_drivable( here, data.adjust_z( here, veh_pos + p ) ) ) {
            return collision_check_result::close_obstacle;
        }
    }
    const vehicle_profile &profile = data.profile( turn_dir );
    tileray tdir = driven_veh.face;
    if( turn_dir != cur_face ) {
        tdir = profile.tdir;
    }
    tdir.advance();

    // finally check the area further ahead; we can avoid those collisions by braking and replanning
    const int lookahead_steps = std::min( std::max( speed_tps, 2 ) + 2, 24 );
    const int creature_buffer_steps = check_adjacent_creatures ? std::min( lookahead_steps, 4 ) : 0;
    collision_zone.clear();
    std::unordered_set<point_rel_ms> near_zone;
    orientation prev_step_dir = turn_dir;
    for( int i = 1; i < lookahead_steps; i++ ) {
        if( !in_greedy_mode && data.path.size() > static_cast<std::size_t>( i ) ) {
            const orientation step_dir = data.path[data.path.size() - 1 - i].steering_dir;
            if( step_dir != prev_step_dir ) {
                tdir = data.profile( step_dir ).tdir;
                prev_step_dir = step_dir;
            }
        }
        tdir.advance();
        offset += point_rel_ms( tdir.dx(), tdir.dy() );
        const vehicle_profile &step_profile = data.profile( prev_step_dir );
        for( const point_rel_ms &p : step_profile.collision_points ) {
            const point_rel_ms cell = p + offset;
            collision_zone.insert( cell );
            if( check_adjacent_creatures && i <= creature_buffer_steps ) {
                near_zone.insert( cell );
            }
        }
    }
    for( const point_rel_ms &p : collision_zone ) {
        if( is_lookahead_hazard( here, veh_pos, p, near_zone.count( p ) != 0 ) ) {
            return collision_check_result::slow_down;
        }
    }
    return collision_check_result::ok;
}

void vehicle::autodrive_controller::reduce_speed( const bool trigger_replan )
{
    const int next_cap = std::max( MIN_SPEED_TPS, data.max_cautious_speed_tps / 2 );
    data.max_cautious_speed_tps = next_cap;
    data.recovery_clear_turns = 0;
    if( trigger_replan ) {
        in_greedy_mode = false;
        data.path.clear();
        data.need_dynamic_replan = true;
    }
}

void vehicle::autodrive_controller::record_clear_turn()
{
    if( data.max_cautious_speed_tps >= data.base_cautious_speed_tps ) {
        data.recovery_clear_turns = 0;
        return;
    }
    if( ++data.recovery_clear_turns >= 3 ) {
        data.recovery_clear_turns = 0;
        data.max_cautious_speed_tps = std::min( data.base_cautious_speed_tps,
                                                data.max_cautious_speed_tps + 1 );
    }
}

int vehicle::autodrive_controller::compute_cruise_speed_for_path()
{
    if( data.is_flying || driver.mind().omt_path.size() <= 2 ||
        data.max_greedy_speed_tps <= data.max_cautious_speed_tps || data.path.empty() ) {
        return data.max_cautious_speed_tps;
    }
    const orientation start_dir = to_orientation( driven_veh.turn_dir );
    int max_delta = 0;
    int max_clearance = 0;
    const std::size_t horizon = std::min<std::size_t>( data.path.size(), 16 );
    for( std::size_t i = 0; i < horizon; ++i ) {
        const navigation_step &step = data.path[data.path.size() - 1 - i];
        max_delta = std::max( max_delta, std::abs( orientation_diff( step.steering_dir, start_dir ) ) );
        const point view_pt = data.to_view( step.pos );
        if( data.view_bounds.contains( view_pt ) ) {
            max_clearance = std::max( max_clearance,
                                      static_cast<int>( data.clearance_penalty[view_pt] ) );
        }
    }
    if( max_delta == 0 && max_clearance <= 6 ) {
        return data.max_greedy_speed_tps;
    }
    if( max_delta <= 1 && max_clearance <= 14 ) {
        const int curved_tps = static_cast<int>( std::lround( data.max_greedy_speed_tps * 0.80 ) );
        return std::max( data.max_cautious_speed_tps, curved_tps );
    }
    return data.max_cautious_speed_tps;
}

bool vehicle::autodrive_controller::check_greedy_mode()
{
    greedy_target_speed_tps = compute_cruise_speed_for_path();
    if( data.is_flying || driver.mind().omt_path.size() <= 2 ||
        greedy_target_speed_tps <= data.max_cautious_speed_tps ) {
        return false;
    }
    const orientation start_dir = to_orientation( driven_veh.turn_dir );
    for( const navigation_step &step : data.path ) {
        if( step.steering_dir != start_dir ) {
            return false;
        }
    }
    return true;
}

std::optional<navigation_step> vehicle::autodrive_controller::compute_next_step( map &here )
{
    precompute_data( here );
    const tripoint_abs_ms veh_pos = driven_veh.pos_abs();
    const bool had_cached_path = !data.path.empty();
    const bool has_next_step = data.path.size() >= 2;
    const navigation_step first_step = has_next_step ? data.path.back() : navigation_step();
    const navigation_step second_step = has_next_step ?
                                        data.path.at( data.path.size() - 2 ) : navigation_step();
    bool maintain_speed = false;
    // If vehicle did not move as far as planned and direction is the same
    // then it is still accelerating. If the vehicle moved more than expected
    // then we likely underestimated the acceleration when planning the path.
    // If either of these happen, we should maintain speed but compute a new path.
    if( !in_greedy_mode ) {
        if( has_next_step &&
            square_dist( first_step.pos.xy().raw(), second_step.pos.xy().raw() ) !=
            square_dist( first_step.pos.xy().raw(), veh_pos.xy().raw() ) &&
            first_step.steering_dir == second_step.steering_dir ) {
            maintain_speed = true;
            data.path.clear();
        } else {
            while( !data.path.empty() && data.path.back().pos != veh_pos ) {
                data.path.pop_back();
            }
        }
        if( !data.path.empty() &&
            data.path.back().target_speed_tps > data.max_cautious_speed_tps ) {
            data.path.clear();
            maintain_speed = false;
        }
    }
    if( data.path.empty() ) {
        // if we're just starting out or we've gone off-course use the lowest speed
        if( ( had_cached_path && !maintain_speed ) || driven_veh.velocity == 0 ) {
            data.max_cautious_speed_tps = MIN_SPEED_TPS;
        }
        auto new_path = compute_path( data.max_cautious_speed_tps );
        while( !new_path && data.max_cautious_speed_tps > MIN_SPEED_TPS ) {
            // high speed didn't work, try a lower speed
            data.max_cautious_speed_tps /= 2;
            new_path = compute_path( data.max_cautious_speed_tps );
        }
        if( !new_path ) {
            return std::nullopt;
        }
        data.path.swap( *new_path );
        in_greedy_mode = check_greedy_mode();
    }
    if( in_greedy_mode ) {
        // Straight open-road segment: cruise at computed dynamic speed until next OMT or hazard.
        navigation_step greedy_step;
        greedy_step.pos = driven_veh.pos_abs();
        greedy_step.steering_dir = to_orientation( driven_veh.turn_dir );
        const int prev_tps = last_target_speed_tps > 0 ? last_target_speed_tps :
                             std::max( MIN_SPEED_TPS, driven_veh.velocity / VMIPH_PER_TPS );
        greedy_step.target_speed_tps = std::min( greedy_target_speed_tps, prev_tps + 2 );
        last_target_speed_tps = greedy_step.target_speed_tps;
        return greedy_step;
    }
    navigation_step step = data.path.back();
    greedy_target_speed_tps = compute_cruise_speed_for_path();
    const int desired_tps = std::max( step.target_speed_tps, greedy_target_speed_tps );
    const int prev_tps = last_target_speed_tps > 0 ? last_target_speed_tps :
                         std::max( MIN_SPEED_TPS, driven_veh.velocity / VMIPH_PER_TPS );
    step.target_speed_tps = desired_tps > prev_tps ? std::min( desired_tps,
                            prev_tps + 2 ) : desired_tps;
    last_target_speed_tps = step.target_speed_tps;
    return step;
}

std::vector<std::tuple<point_rel_ms, ccb::domains::vehicles::autopilot::autodrive_overlay_color, std::string>>
        ccb::domains::vehicles::autopilot::get_debug_overlay_data( const vehicle &veh_self )
{
    static const std::vector<std::string> debug_what = { "valid_position", "omt" };
    std::vector<std::tuple<point_rel_ms, autodrive_overlay_color, std::string>> ret;
    ret.reserve( veh_self.collision_check_points.size() );

    const tripoint_abs_ms veh_pos = veh_self.pos_abs();
    if( veh_self.autodrive_local_target != tripoint_abs_ms::zero ) {
        ret.emplace_back( ( veh_self.autodrive_local_target - veh_pos ).xy(),
                          autodrive_overlay_color::red, "T" );
    }
    for( const point_abs_ms &pt_elem : veh_self.collision_check_points ) {
        ret.emplace_back( pt_elem - veh_pos.xy(),
                          autodrive_overlay_color::yellow, "C" );
    }

    if( !veh_self.active_autodrive_controller ) {
        return ret;
    }
    const auto_navigation_data &data = veh_self.active_autodrive_controller->get_data();

    const orientation dir = to_orientation( veh_self.face.dir() );
    for( const std::string &debug_str : debug_what ) {
        if( debug_str == "profiles" ) {
            const vehicle_profile &profile = data.profile( dir );
            for( const point_rel_ms &p : profile.occupied_zone ) {
                if( p.x() == 0 && p.y() == 0 ) {
                    ret.emplace_back( p, autodrive_overlay_color::cyan,
                                      to_string( dir ) );
                } else {
                    ret.emplace_back( p, autodrive_overlay_color::green, "x" );
                }
            }
            for( const point_rel_ms &p : profile.collision_points ) {
                ret.emplace_back( p, autodrive_overlay_color::red, "o" );
            }
        } else if( debug_str == "is_obstacle" ) {
            for( int dx = 0; dx < NAV_VIEW_SIZE_X; dx++ ) {
                for( int dy = 0; dy < NAV_VIEW_SIZE_Y; dy++ ) {
                    const bool obstacle = data.is_obstacle[dx][dy];
                    const autodrive_overlay_color color =
                        obstacle ? autodrive_overlay_color::red : autodrive_overlay_color::green;
                    const point_rel_ms pt{ data.view_to_map.transform( point( dx, dy ) ) - veh_pos.raw().xy() };
                    ret.emplace_back( pt, color, obstacle ? "o" : "x" );
                }
            }
        } else if( debug_str == "valid_position" ) {
            const orientation tdir = data.nav_to_map.inverse().transform( dir );
            for( int dx = 0; dx < NAV_MAP_SIZE_X; dx++ ) {
                for( int dy = 0; dy < NAV_MAP_SIZE_Y; dy++ ) {
                    const point nav_pt( dx, dy );
                    const bool valid = data.valid_position( tdir, nav_pt );
                    const autodrive_overlay_color color =
                        valid ? autodrive_overlay_color::green : autodrive_overlay_color::red;
                    const point_rel_ms pt{ data.nav_to_map.transform( nav_pt ) - veh_pos.raw().xy() };
                    ret.emplace_back( pt, color, to_string( dir ) );
                }
            }
        } else if( debug_str == "goal_zone" ) {
            std::unordered_map<point, bool> goal_map;
            for( const node_address &addr : data.goal_zone ) {
                goal_map[addr.get_point()] |= data.nav_to_map.transform( addr.facing_dir ) == dir;
            }
            for( const auto &entry : goal_map ) {
                const point_rel_ms pt{ data.nav_to_map.transform( entry.first ) - veh_pos.raw().xy() };
                const autodrive_overlay_color color =
                    entry.second ? autodrive_overlay_color::green : autodrive_overlay_color::bright_yellow;
                ret.emplace_back( pt, color, "g" );
            }
        } else if( debug_str == "goal_points" ) {
            for( point p : data.goal_points ) {
                const point_rel_ms pt{ data.nav_to_map.transform( p ) - veh_pos.raw().xy() };
                ret.emplace_back( pt, autodrive_overlay_color::white, "G" );
            }
        } else if( debug_str == "path" ) {
            for( const navigation_step &step : data.path ) {
                ret.emplace_back( ( step.pos - veh_pos ).xy(),
                                  autodrive_overlay_color::bright_yellow,
                                  to_string( step.steering_dir ) );
            }
        } else if( debug_str == "omt" ) {
            const point_rel_ms offset = ( project_to<coords::ms>( data.current_omt ) - veh_pos ).xy();
            static const std::vector<point> corners = { point::zero, {0, OMT_SIZE - 1}, {OMT_SIZE - 1, 0}, {OMT_SIZE - 1, OMT_SIZE - 1} };
            for( point corner : corners ) {
                ret.emplace_back( corner + offset,
                                  autodrive_overlay_color::cyan, "+" );
            }
        }
    }
    return ret;
}

namespace
{
void steer_toward_dir( vehicle &veh_self, map &here, Character &driver, orientation target_dir )
{
    const int turn_delta = orientation_diff( target_dir, to_orientation( veh_self.turn_dir ) );
    // pldrive() does not handle steering multiple times in one call correctly
    // call it multiple times, matching how a player controls the vehicle
    for( int i = 0; i < std::abs( turn_delta ); i++ ) {
        if( driver.get_moves() <= 0 ) {
            // we couldn't steer as many times as we wanted to but there's
            // nothing we can do about it now, hope we don't crash!
            break;
        }
        ccb::domains::vehicles::kinematics::pldrive(
            veh_self, here, driver, signum( turn_delta ), 0 );
    }
}

autodrive_result handle_slow_down_replan(
    vehicle &veh_self, map &here, Character &driver, int brake_tps, orientation &steer_dir )
{
    auto &ctrl = *veh_self.active_autodrive_controller;
    ctrl.reduce_speed( true );
    veh_self.cruise_velocity = std::min( veh_self.cruise_velocity, brake_tps * VMIPH_PER_TPS );
    std::optional<navigation_step> replanned = ctrl.compute_next_step( here );
    if( !replanned ) {
        veh_self.cruise_velocity = 0;
        return autodrive_result::ok;
    }
    const collision_check_result recheck = ctrl.check_collision_zone(
            here, replanned->steering_dir, /*check_adjacent_creatures=*/false );
    if( recheck == collision_check_result::close_obstacle ) {
        driver.add_msg_if_player( m_warning, _( "You're about to crash into something!" ) );
        ccb::domains::vehicles::autopilot::stop_autodriving( veh_self, true );
        return autodrive_result::abort;
    }
    if( recheck == collision_check_result::no_visibility ) {
        driver.add_msg_if_player(
            m_warning, _( "You can't see anything in front of your vehicle!" ) );
        ccb::domains::vehicles::autopilot::stop_autodriving( veh_self, true );
        return autodrive_result::abort;
    }
    steer_dir = replanned->steering_dir;
    if( recheck == collision_check_result::ok ) {
        veh_self.cruise_velocity = std::min(
                                       veh_self.cruise_velocity, replanned->target_speed_tps * VMIPH_PER_TPS );
    } else {
        // Keep crawling at MIN_SPEED_TPS when already at or below crawl speed so a
        // 0 -> 400 -> 200 -> 0 brake/accel cycle cannot freeze the vehicle in place.
        veh_self.cruise_velocity = veh_self.velocity <= MIN_SPEED_TPS * VMIPH_PER_TPS ?
                                   MIN_SPEED_TPS * VMIPH_PER_TPS : 0;
    }
    return autodrive_result::ok;
}

autodrive_result apply_autodrive_collision_and_steering(
    vehicle &veh_self, map &here, Character &driver, const navigation_step &next_step )
{
    veh_self.cruise_velocity = next_step.target_speed_tps * VMIPH_PER_TPS;
    orientation steer_dir = next_step.steering_dir;

    // check for collisions before we steer, since steering may end our turn
    // which would cause the vehicle to move and maybe crash
    switch( veh_self.active_autodrive_controller->check_collision_zone( here, steer_dir ) ) {
        case collision_check_result::no_visibility:
            driver.add_msg_if_player(
                m_warning, _( "You can't see anything in front of your vehicle!" ) );
            ccb::domains::vehicles::autopilot::stop_autodriving( veh_self );
            return autodrive_result::abort;
        case collision_check_result::close_obstacle:
            driver.add_msg_if_player( m_warning, _( "You're about to crash into something!" ) );
            ccb::domains::vehicles::autopilot::stop_autodriving( veh_self, true );
            return autodrive_result::abort;
        case collision_check_result::slow_down: {
            const int cur_tps = std::max( MIN_SPEED_TPS, veh_self.velocity / VMIPH_PER_TPS );
            const int brake_tps = std::max( MIN_SPEED_TPS,
                                            std::min( cur_tps - 2,
                                                    veh_self.active_autodrive_controller->get_data().max_cautious_speed_tps ) );
            if( handle_slow_down_replan( veh_self, here, driver, brake_tps, steer_dir ) ==
                autodrive_result::abort ) {
                return autodrive_result::abort;
            }
            break;
        }
        case collision_check_result::ok:
            veh_self.active_autodrive_controller->record_clear_turn();
            break;
    }

    steer_toward_dir( veh_self, here, driver, steer_dir );
    return autodrive_result::ok;
}
} // namespace

autodrive_result ccb::domains::vehicles::autopilot::do_autodrive( vehicle &veh_self,  map &here,
        Character &driver )
{
    if( !veh_self.is_autodriving ) {
        return autodrive_result::abort;
    }
    if( !veh_self.player_in_control( here, driver ) || veh_self.skidding ) {
        driver.add_msg_if_player( m_warning, _( "You lose control as the vehicle starts skidding." ) );
        ccb::domains::vehicles::autopilot::stop_autodriving( veh_self,  false );
        return autodrive_result::abort;
    }
    const tripoint_abs_ms veh_pos = veh_self.pos_abs();
    const ccb::domains::worldgen::overmap_path_sync_result sync_status =
        ccb::domains::worldgen::sync_or_replan_overmap_travel_path(
            driver, /*driving=*/true, /*pop_current_origin=*/true,
            /*require_seen_dest=*/false, &veh_self );
    if( sync_status == ccb::domains::worldgen::overmap_path_sync_result::no_path ||
        sync_status == ccb::domains::worldgen::overmap_path_sync_result::already_at_destination ) {
        ccb::domains::vehicles::autopilot::stop_autodriving( veh_self,  false );
        return autodrive_result::finished;
    }
    if( sync_status == ccb::domains::worldgen::overmap_path_sync_result::unreachable ) {
        driver.add_msg_if_player( m_warning, _( "Can't see a path forward." ) );
        ccb::domains::vehicles::autopilot::stop_autodriving( veh_self,  false );
        return autodrive_result::abort;
    }
    if( !veh_self.active_autodrive_controller ) {
        veh_self.active_autodrive_controller = std::make_shared<vehicle::autodrive_controller>( veh_self,
                                               driver );
    }
    if( &veh_self.active_autodrive_controller->get_driver() != &driver ) {
        debugmsg( "Driver changed while auto-driving" );
        ccb::domains::vehicles::autopilot::stop_autodriving( veh_self );
        return autodrive_result::abort;
    }
    veh_self.active_autodrive_controller->check_safe_speed( here );
    std::optional<navigation_step> next_step = veh_self.active_autodrive_controller->compute_next_step(
                here );
    if( !next_step ) {
        // message handles pathfinding failure either due to obstacles or inability to see
        driver.add_msg_if_player( m_warning, _( "Can't see a path forward." ) );
        ccb::domains::vehicles::autopilot::stop_autodriving( veh_self, true );
        return autodrive_result::abort;
    }
    if( next_step->pos.xy() != veh_pos.xy() ) {
        debugmsg( "compute_next_step returned an invalid result" );
        ccb::domains::vehicles::autopilot::stop_autodriving( veh_self );
        return autodrive_result::abort;
    }
    if( next_step->target_speed_tps == 0 && veh_self.velocity == 0 ) {
        ccb::domains::vehicles::autopilot::stop_autodriving( veh_self,  false );
        return autodrive_result::finished;
    }
    const autodrive_result result = apply_autodrive_collision_and_steering(
                                        veh_self, here, driver, *next_step );
    if( result == autodrive_result::ok &&
        veh_self.active_autodrive_controller &&
        veh_self.active_autodrive_controller->record_progress_or_check_stall( veh_self ) ) {
        driver.add_msg_if_player(
            m_warning, _( "Autodrive stopped because the vehicle could not make progress." ) );
        ccb::domains::vehicles::autopilot::stop_autodriving( veh_self, true );
        return autodrive_result::abort;
    }
    return result;
}

void ccb::domains::vehicles::autopilot::stop_autodriving( vehicle &veh_self,  bool apply_brakes )
{
    if( !veh_self.is_autodriving && !veh_self.is_patrolling && !veh_self.is_following ) {
        return;
    }
    if( apply_brakes ) {
        veh_self.cruise_velocity = 0;
    }
    veh_self.is_autodriving = false;
    veh_self.is_patrolling = false;
    veh_self.is_following = false;
    veh_self.following_character.reset();
    veh_self.autopilot_on = false;
    veh_self.autodrive_local_target = tripoint_abs_ms::zero;
    veh_self.collision_check_points.clear();
    veh_self.active_autodrive_controller.reset();
}
