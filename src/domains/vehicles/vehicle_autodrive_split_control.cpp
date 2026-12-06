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

scored_address vehicle::autodrive_controller::compute_node_score( const node_address &addr,
        const navigation_node &node ) const
{
    // TODO: tweak this
    constexpr int cost_mult = 1;
    constexpr int forward_dist_mult = 10;
    constexpr int side_dist_mult = 8;
    constexpr int angle_mult = 2;
    constexpr int nearness_penalty = 15;
    scored_address ret{ addr, 0 };
    ret.score += cost_mult * node.cost;
    if( node.is_goal ) {
        return ret;
    }
    static constexpr std::array<point, 4> neighbor_deltas = {
        point::east, point::south, point::west, point::north
    };
    for( const point &neighbor_delta : neighbor_deltas ) {
        const point p = addr.get_point() + neighbor_delta;
        if( !data.nav_bounds.contains( p ) || !data.valid_position( addr.facing_dir, p ) ) {
            ret.score += nearness_penalty;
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
    constexpr int steering_cost = 1;
    const int sign = target_speed_tps > 0 ? 1 : -1;
    const int target_speed = target_speed_tps * VMIPH_PER_TPS;
    const int cur_omt = addr.x / OMT_SIZE;
    int next_speed = target_speed;
    int num_tiles_to_move = std::abs( target_speed_tps );
    if( target_speed_tps > 1 && node.speed < target_speed ) {
        const int cur_tps = std::min( std::max( node.speed / VMIPH_PER_TPS, 0 ),
                                      data.max_cautious_speed_tps - 1 );
        next_speed = std::min( std::max<int>( node.speed, 0 ) + data.acceleration[cur_tps], target_speed );
        num_tiles_to_move = next_speed / VMIPH_PER_TPS;
    }
    for( int steer = -data.max_steer; steer <= data.max_steer; steer++ ) {
        node_address next_addr = addr;
        next_addr.facing_dir = addr.facing_dir + steer;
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
        // TODO: improve this
        next_node.cost = node.cost + move_cost * num_tiles_to_move + ( steer ? steering_cost : 0 );
        next_node.speed = next_speed;
        next_node.target_speed_tps = target_speed_tps;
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
    // TODO: tweak this
    constexpr int max_search_count = 10000;
    std::vector<navigation_step> ret;
    // TODO: check simple reachability first and bail out or set upper bound on node score
    std::unordered_map<node_address, navigation_node, node_address_hasher> known_nodes;
    std::priority_queue<scored_address, std::vector<scored_address>, std::greater<>>
    open_set;
    const tripoint_abs_ms veh_pos = driven_veh.pos_abs();
    const node_address start = data.nav_to_map.inverse().transform(
                                   veh_pos.raw().xy(), to_orientation( driven_veh.face.dir() ) );
    known_nodes.emplace( start, make_start_node( start, driven_veh ) );
    open_set.push( scored_address{ start, 0 } );
    std::vector<std::pair<node_address, navigation_node>> next_nodes;
    while( !open_set.empty() ) {
        const node_address cur_addr = open_set.top().addr;
        open_set.pop();
        const navigation_node &cur_node = known_nodes[cur_addr];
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
            if( iter != known_nodes.end() ) {
                const navigation_node &other_node = iter->second;
                if( next_node.cost < other_node.cost ) {
                    const bool same_dir = cur_addr.facing_dir == next_addr.facing_dir;
                    const bool dir_multiple_45 = static_cast<int>( next_addr.facing_dir ) % 3 == 0;
                    if( ( !same_dir && next_node.tileray_steps == 1 ) || dir_multiple_45 ) {
                        iter->second = next_node;
                    }
                }
            } else if( known_nodes.size() < max_search_count ) {
                known_nodes[next_addr] = next_node;
                open_set.push( compute_node_score( next_addr, next_node ) );
            }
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
    // We normally drive at or below the vehicle's "safe speed" (beyond which the engine starts
    // taking damage). We normally determine this at the beginning of path planning and cache it.
    // However, sometimes the vehicle's safe speed may drop (e.g. amphibious vehicle entering
    // water), so this extra check is needed to adjust our max speed.
    int safe_speed_tps = driven_veh.safe_velocity( here ) / VMIPH_PER_TPS;
    if( data.max_cautious_speed_tps > safe_speed_tps ) {
        data.max_cautious_speed_tps = safe_speed_tps;
    }
}

collision_check_result vehicle::autodrive_controller::check_collision_zone( map &here,
        orientation turn_dir )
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
    const vehicle_profile &profile = data.profile( turn_dir );
    tileray tdir = driven_veh.face;
    if( turn_dir != to_orientation( tdir.dir() ) ) {
        tdir = profile.tdir;
    }
    const int speed = std::min( driven_veh.velocity + ccb::domains::vehicles::kinematics::current_acceleration( driven_veh,  here ),
                                driven_veh.cruise_velocity );
    const int speed_tps = speed / VMIPH_PER_TPS;
    std::unordered_set<point_rel_ms> collision_zone;
    tdir.advance();
    point_rel_ms offset( tdir.dx(), tdir.dy() );
    for( const point_rel_ms &p : profile.occupied_zone ) {
        collision_zone.insert( p + offset );
    }
    for( const point_rel_ms &p : collision_zone ) {
        if( !check_drivable( here, data.adjust_z( here, veh_pos + p ) ) ) {
            return collision_check_result::close_obstacle;
        }
    }

    // finally check the area further ahead; we can still avoid those collisions by reducing speed
    collision_zone.clear();
    for( int i = 1; i < speed_tps; i++ ) {
        tdir.advance();
        offset += point_rel_ms( tdir.dx(), tdir.dy() );
        for( const point_rel_ms &p : profile.collision_points ) {
            collision_zone.insert( p + offset );
        }
    }
    for( const point_rel_ms &p : collision_zone ) {
        const tripoint_bub_ms next = data.adjust_z( here, veh_pos + p );
        if( !data.is_flying && !driver.sees( here, next ) ) {
            return collision_check_result::slow_down;
        }
        if( !check_drivable( here, next ) ) {
            return collision_check_result::slow_down;
        }
    }
    return collision_check_result::ok;
}

void vehicle::autodrive_controller::reduce_speed()
{
    data.max_cautious_speed_tps = MIN_SPEED_TPS;
}

// Returns true, if greedy traveling mode should be enabled.
bool vehicle::autodrive_controller::check_greedy_mode()
{
    // If vehicle is flying, we don't need greedy optimization, TPS speed is
    // already good enough.
    if( data.is_flying ) {
        return false;
    }
    // If vehicle is close to the destination slow down to avoid missing the
    // finish point
    if( driver.mind().omt_path.size() <= 2 ) {
        return false;
    }
    // If vehicle is slow enough, A* is already traveling at max speed,
    // so we don't need to use greedy solutions.
    if( data.max_greedy_speed_tps <= data.max_cautious_speed_tps ) {
        return false;
    }
    // If the whole computed path does not contain any turns, we can speed up
    // until the next OMT.
    bool straight_path = true;
    for( const navigation_step &step : data.path ) {
        if( step.steering_dir != to_orientation( driven_veh.turn_dir ) ) {
            straight_path = false;
        }
    }
    return straight_path;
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
        // If we are in greedy mode, we simply want to go forward at max speed
        // without any worry, so creating a fake navigation step with this goal.
        navigation_step greedy_step;
        greedy_step.pos = driven_veh.pos_abs();
        greedy_step.steering_dir = to_orientation( driven_veh.turn_dir );
        greedy_step.target_speed_tps = data.max_greedy_speed_tps;
        return greedy_step;
    }
    return data.path.back();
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

autodrive_result ccb::domains::vehicles::autopilot::do_autodrive( vehicle &veh_self,  map &here, Character &driver )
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
    const tripoint_abs_omt veh_omt = project_to<coords::omt>( veh_pos );
    std::vector<tripoint_abs_omt> &omt_path = driver.mind().omt_path;
    // following code finds the last overmap path tile matched to the vehicle coordinates
    // usually it's just the last in the path vector, but we may skip it is we drive fast and cross the tile in a corner
    const auto veh_on_path = std::find_if( omt_path.rbegin(),
    omt_path.rend(), [xy = veh_omt.xy()]( const auto & path ) {
        return path.xy() == xy;
    } );
    if( veh_on_path != omt_path.rend() ) {
        omt_path.erase( ( veh_on_path + 1 ).base(), omt_path.end() );
        // it removes XY duplicates spanned across mupltiple Z levels
        while( !omt_path.empty() && veh_omt.xy() == omt_path.back().xy() ) {
            omt_path.pop_back();
        }
    }
    if( omt_path.empty() ) {
        ccb::domains::vehicles::autopilot::stop_autodriving( veh_self,  false );
        return autodrive_result::finished;
    }
    if( !veh_self.active_autodrive_controller ) {
        veh_self.active_autodrive_controller = std::make_shared<vehicle::autodrive_controller>( veh_self, driver );
    }
    if( &veh_self.active_autodrive_controller->get_driver() != &driver ) {
        debugmsg( "Driver changed while auto-driving" );
        ccb::domains::vehicles::autopilot::stop_autodriving( veh_self );
        return autodrive_result::abort;
    }
    veh_self.active_autodrive_controller->check_safe_speed( here );
    std::optional<navigation_step> next_step = veh_self.active_autodrive_controller->compute_next_step( here );
    if( !next_step ) {
        // message handles pathfinding failure either due to obstacles or inability to see
        driver.add_msg_if_player( m_warning, _( "Can't see a path forward." ) );
        ccb::domains::vehicles::autopilot::stop_autodriving( veh_self,  false );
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
    veh_self.cruise_velocity = next_step->target_speed_tps * VMIPH_PER_TPS;

    // check for collisions before we steer, since steering may end our turn
    // which would cause the vehicle to move and maybe crash
    switch( veh_self.active_autodrive_controller->check_collision_zone( here, next_step->steering_dir ) ) {
        case collision_check_result::no_visibility:
            driver.add_msg_if_player( m_warning, _( "You can't see anything in front of your vehicle!" ) );
            ccb::domains::vehicles::autopilot::stop_autodriving( veh_self );
            return autodrive_result::abort;
        case collision_check_result::close_obstacle:
            driver.add_msg_if_player( m_warning, _( "You're about to crash into something!" ) );
            ccb::domains::vehicles::autopilot::stop_autodriving( veh_self,  false );
            return autodrive_result::abort;
        case collision_check_result::slow_down:
            veh_self.active_autodrive_controller->reduce_speed();
            if( veh_self.cruise_velocity > VMIPH_PER_TPS ) {
                veh_self.cruise_velocity = VMIPH_PER_TPS;
            }
            break;
        case collision_check_result::ok:
            break;
    }

    int turn_delta = orientation_diff( next_step->steering_dir, to_orientation( veh_self.turn_dir ) );
    // pldrive() does not handle steering multiple times in one call correctly
    // call it multiple times, matching how a player controls the vehicle
    for( int i = 0; i < std::abs( turn_delta ); i++ ) {
        if( driver.get_moves() <= 0 ) {
            // we couldn't steer as many times as we wanted to but there's
            // nothing we can do about it now, hope we don't crash!
            break;
        }
        ccb::domains::vehicles::kinematics::pldrive( veh_self,  here, driver, signum( turn_delta ), 0 );
    }
    // Don't do anything else below; the driver's turn may be over (moves <= 0) so
    // any extra actions would be "cheating".

    return autodrive_result::ok;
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
