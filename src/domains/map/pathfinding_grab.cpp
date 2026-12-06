#include "domains/map/pathfinding.h"

#include "domains/map/pathfinding_split_internal.h"
#include <algorithm>
#include <array>
#include <bitset>
#include <cstdlib>
#include <functional>
#include <memory>
#include <numeric>
#include <optional>
#include <queue>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include "domains/systems/cata_assert.h"
#include "domains/systems/cata_utility.h"
#include "domains/systems/coordinates.h"
#include "domains/creatures/creature.h"
#include "domains/combat/damage.h"
#include "domains/systems/debug.h"
#include "domains/game/world_ops.h"
#include "domains/systems/enums.h"
#include "domains/map/line.h"
#include "domains/map/map_scale_constants.h"
#include "domains/map/mapdata.h"
#include "domains/systems/messages.h"
#include "domains/map/maptile_fwd.h"
#include "domains/map/point.h"
#include "domains/systems/profiling.h"
#include "sim/world/world_runtime.h"
#include "domains/map/submap.h"
#include "domains/map/trap.h"
#include "domains/vehicles/veh_type.h"
#include "domains/vehicles/vpart_position.h"
#include "domains/character/char_combat_ops.h"
#include "domains/character/char_progression_social_ops.h"
#include "domains/map/map_destruction_ops.h"
#include "domains/map/map_pathfinding_ops.h"
#include "domains/map/map_vehicle_ops.h"
#include "domains/map/map_vision_ops.h"
#include "domains/map/map_world_ops.h"
#include "domains/vehicles/vehicle_interaction_ops.h"
#include "domains/vehicles/vehicle_kinematics.h"
#include "domains/vehicles/vehicle_topology_ops.h"

class field;

static constexpr int GRAB_DIRS = 9;

static int grab_to_idx( const tripoint_rel_ms &g )
{
    return ( g.x() + 1 ) * 3 + ( g.y() + 1 );
}

static tripoint_rel_ms idx_to_grab( int idx )
{
    return tripoint_rel_ms( idx / 3 - 1, idx % 3 - 1, 0 );
}

static int grab_state_index( const point_bub_ms &pos, int grab_idx )
{
    return ( pos.x() * MAPSIZE_Y + pos.y() ) * GRAB_DIRS + grab_idx;
}

static point_bub_ms state_to_pos( int state_idx )
{
    int pos_idx = state_idx / GRAB_DIRS;
    return point_bub_ms( pos_idx / MAPSIZE_Y, pos_idx % MAPSIZE_Y );
}

// Estimate vehicle drag difficulty using FLAT/ROAD terrain flags (matching
// wheel terrain_modifiers): non-FLAT +4, FLAT non-ROAD +3, FLAT+ROAD +0.
static int veh_drag_cost( const map &here, const tripoint_bub_ms &pos )
{
    const int base = ccb::domains::maps::move_cost_ter_furn( here,  pos );
    if( base <= 0 ) {
        return 0;
    }
    if( !here.has_flag_ter_or_furn( ter_furn_flag::TFLAG_FLAT, pos ) ) {
        return base + 4;
    }
    if( !here.has_flag_ter_or_furn( ter_furn_flag::TFLAG_ROAD, pos ) ) {
        return base + 3;
    }
    return base;
}

// Check if a tile would cause a vehicle collision, matching part_collision
// logic: impassable tiles block, bashable non-flat terrain/furniture blocks.
// allow_doors: pull moves pass true (vehicle follows player through opened
// doors); push/zigzag pass false (vehicle goes to unvisited tiles).
static bool tile_blocks_vehicle( const map &here, const tripoint_bub_ms &pos,
                                 bool allow_doors = true )
{
    const int ter_furn_cost = ccb::domains::maps::move_cost_ter_furn( here,  pos );

    // Impassable terrain (walls, closed windows, locked doors).
    if( ter_furn_cost == 0 ) {
        if( allow_doors ) {
            // Openable doors: player opens them during auto-move, vehicle follows.
            const bool is_door = ( here.ter( pos ).obj().open &&
                                   here.ter( pos ).obj().has_flag( ter_furn_flag::TFLAG_DOOR ) ) ||
                                 ( here.has_furn( pos ) && here.furn( pos ).obj().open &&
                                   here.furn( pos ).obj().has_flag( ter_furn_flag::TFLAG_DOOR ) );
            if( is_door ) {
                return false;
            }
        }
        return true;
    }

    // No-floor tiles (open air) -- vehicle would fall
    if( here.has_flag( ter_furn_flag::TFLAG_NO_FLOOR, pos ) ) {
        return true;
    }

    // Flat ground (move_cost 2) never causes collision.
    if( ter_furn_cost == 2 ) {
        return false;
    }

    // Bashable non-flat terrain/furniture causes collision (bushes, open
    // windows, fences). NOCOLLIDE excluded (e.g. railroad tracks).
    if( here.is_bashable_ter_furn( pos, false ) &&
        !here.has_flag_ter_or_furn( ter_furn_flag::TFLAG_NOCOLLIDE, pos ) ) {
        return true;
    }

    return false;
}

// Returns the danger cost for a tile based on pathfinding flags and settings.
// 0 = safe, 500 = dangerous (trap or field), PF_IMPASSABLE = sharp.
static int tile_danger_cost( const pathfinding_settings &settings,
                             PathfindingFlags p_special )
{
    if( settings.avoid_sharp && ( p_special & PathfindingFlag::Sharp ) ) {
        return PF_IMPASSABLE;
    }

    if( settings.avoid_traps && ( p_special & PathfindingFlag::DangerousTrap ) ) {
        return 500;
    }

    if( settings.avoid_dangerous_fields && ( p_special & PathfindingFlag::DangerousField ) ) {
        return 500;
    }

    return 0;
}

// Check if a straight push or pull path works, skipping the full A*.
// Only applies when grab direction is aligned with travel direction
// (push) or opposite (pull), and every tile on the line is passable
// for both the player and the dragged vehicle.
// Assumes a single-tile vehicle (caller gates on this).
static std::vector<tripoint_bub_ms> try_straight_grab_path(
    map &here, const tripoint_bub_ms &start, const pathfinding_target &target,
    const tripoint_rel_ms &cur_grab, vehicle &grabbed_veh,
    const pathfinding_settings &settings, const pathfinding_cache &pf_cache,
    int cached_arm_str,
    const std::function<bool( const tripoint_bub_ms & )> &avoid )
{
    const tripoint_bub_ms &dest = target.center;
    const point d( dest.x() - start.x(), dest.y() - start.y() );
    const point ad( std::abs( d.x ), std::abs( d.y ) );

    // Must be a pure cardinal or diagonal direction
    if( ( ad.x != ad.y && ad.x > 0 && ad.y > 0 ) || ( ad.x == 0 && ad.y == 0 ) ) {
        return {};
    }

    const point s( d.x > 0 ? 1 : ( d.x < 0 ? -1 : 0 ), d.y > 0 ? 1 : ( d.y < 0 ? -1 : 0 ) );
    const tripoint_rel_ms dir( s.x, s.y, 0 );

    const bool is_push = cur_grab == dir;
    const bool is_pull = cur_grab == -dir;
    if( !is_push && !is_pull ) {
        return {};
    }

    const int num_steps = std::max( ad.x, ad.y );
    std::vector<tripoint_bub_ms> route;
    route.reserve( num_steps );

    tripoint_bub_ms player = start;
    tripoint_bub_ms vehicle_pos = start + cur_grab;

    for( int step = 0; step < num_steps; step++ ) {
        const tripoint_bub_ms next_player = player + dir;
        // Push: vehicle advances one step in travel direction.
        // Pull: vehicle follows to player's old position, which is
        // also vehicle_pos + dir (vehicle is one step behind player).
        const tripoint_bub_ms next_vehicle = vehicle_pos + dir;

        // Player passability (grabbed vehicle vacates the tile on push)
        if( here.move_cost( next_player, &grabbed_veh ) == 0 ) {
            return {};
        }
        if( here.has_flag( ter_furn_flag::TFLAG_NO_FLOOR, next_player ) ) {
            return {};
        }

        // Danger check on player tile
        const PathfindingFlags p_special =
            pf_cache.special[next_player.x()][next_player.y()];
        if( tile_danger_cost( settings, p_special ) != 0 ) {
            return {};
        }

        // Avoid callback (matching map::route semantics)
        if( !target.contains( next_player ) && avoid && avoid( next_player ) ) {
            return {};
        }

        // Vehicle passability
        if( tile_blocks_vehicle( here, next_vehicle, is_pull ) ) {
            return {};
        }
        // The grabbed vehicle is always at vehicle_pos (its current position),
        // so any vehicle found at next_vehicle is necessarily a different one.
        if( here.veh_at( next_vehicle ) ) {
            return {};
        }

        // Strength check: vehicle moves for both push and pull
        const int req_cur = ccb::domains::vehicles::kinematics::drag_str_req_at( grabbed_veh,  here, vehicle_pos );
        const int req_new = ccb::domains::vehicles::kinematics::drag_str_req_at( grabbed_veh,  here, next_vehicle );
        if( req_cur > cached_arm_str || req_new > cached_arm_str ) {
            return {};
        }

        route.push_back( next_player );
        if( target.contains( next_player ) ) {
            return route;
        }

        player = next_player;
        vehicle_pos = next_vehicle;
    }

    return {};
}

bool has_grabbed_single_tile_vehicle( const Character &you, const map &here )
{
    if( you.get_grab_type() != object_type::VEHICLE || !ccb::domains::character::grab_matches( you,  here ) ) {
        return false;
    }
    const tripoint_bub_ms veh_pos = you.pos_bub() + you.body_state().grab_point;
    const optional_vpart_position ovp = here.veh_at( veh_pos );
    return ovp && ovp->vehicle().get_points().size() == 1;
}

namespace
{
struct grab_step_result {
    tripoint_rel_ms next_grab;
    int veh_terrain_cost = 0;
};

std::optional<grab_step_result> evaluate_grab_vehicle_step(
    map &here, const point_bub_ms &cur_pos, int z, const tripoint_rel_ms &cur_grab,
    const tripoint_rel_ms &dp, vehicle &grabbed_veh, int cached_arm_str )
{
    tripoint_rel_ms dp_veh = -cur_grab;
    tripoint_rel_ms next_grab = cur_grab;
    bool vehicle_moves = true;
    bool is_zigzag = false;
    bool is_push = false;

    if( dp == cur_grab ) {
        // PUSH: vehicle moves in same direction as player
        dp_veh = dp;
        is_push = true;
    } else if( std::abs( dp.x() + dp_veh.x() ) != 2 &&
               std::abs( dp.y() + dp_veh.y() ) != 2 ) {
        // SIDEWAYS: vehicle stays put, grab rotates
        next_grab = -( dp + dp_veh );
        vehicle_moves = false;
    } else if( ( dp.x() == cur_grab.x() || dp.y() == cur_grab.y() ) &&
               cur_grab.x() != 0 && cur_grab.y() != 0 ) {
        // ZIGZAG: player is diagonal to vehicle, moves partially away
        dp_veh.x() = dp.x() == -dp_veh.x() ? 0 : dp_veh.x();
        dp_veh.y() = dp.y() == -dp_veh.y() ? 0 : dp_veh.y();
        next_grab = -dp_veh;
        is_zigzag = true;
    } else {
        // PULL: vehicle moves to player's old position
        next_grab = -dp;
        // dp_veh stays as -cur_grab (initialized above)
    }

    if( !vehicle_moves ) {
        return grab_step_result{ next_grab, 0 };
    }

    const tripoint_bub_ms veh_cur( cur_pos + cur_grab.xy(), z );
    const tripoint_bub_ms veh_new( cur_pos + cur_grab.xy() + dp_veh.xy(), z );
    // veh_at() needed because other vehicles (e.g. ambulance aisles)
    // have passable move_cost but still block placement. dp_veh is
    // always non-zero here, so veh_new != current vehicle position.
    const bool other_veh = static_cast<bool>( here.veh_at( veh_new ) );
    // Push/zigzag: doors stay closed (vehicle goes to unvisited tiles)
    const bool allow_doors = !( is_push || is_zigzag );
    const bool veh_blocked = other_veh || tile_blocks_vehicle( here, veh_new, allow_doors );
    if( veh_blocked ) {
        // Zigzag recovery: fall back to pull when vehicle collides
        if( !is_zigzag ) {
            return std::nullopt;
        }
        dp_veh = -cur_grab;
        next_grab = -dp;
        const tripoint_bub_ms veh_recover( cur_pos + cur_grab.xy() + dp_veh.xy(), z );
        if( here.veh_at( veh_recover ) || tile_blocks_vehicle( here, veh_recover ) ) {
            return std::nullopt;
        }
        const int req_cur = ccb::domains::vehicles::kinematics::drag_str_req_at( grabbed_veh, here,
                            veh_cur );
        const int req_rec = ccb::domains::vehicles::kinematics::drag_str_req_at( grabbed_veh, here,
                            veh_recover );
        if( req_cur > cached_arm_str || req_rec > cached_arm_str ) {
            return std::nullopt;
        }
        return grab_step_result{ next_grab, veh_drag_cost( here, veh_recover ) };
    }

    // Strength check: both current and new vehicle positions
    const int req_cur = ccb::domains::vehicles::kinematics::drag_str_req_at( grabbed_veh, here,
                        veh_cur );
    const int req_new = ccb::domains::vehicles::kinematics::drag_str_req_at( grabbed_veh, here,
                        veh_new );
    if( req_cur > cached_arm_str || req_new > cached_arm_str ) {
        return std::nullopt;
    }
    return grab_step_result{ next_grab, veh_drag_cost( here, veh_new ) };
}

void expand_grab_neighbors(
    map &here, const point_bub_ms &cur_pos, int z, const tripoint_rel_ms &cur_grab,
    int cur_state, int cur_g, const point_bub_ms &min_bound, const point_bub_ms &max_bound,
    const pathfinding_target &target, const pathfinding_settings &settings,
    const pathfinding_cache &pf_cache, vehicle &grabbed_veh, int cached_arm_str,
    const std::function<bool( const tripoint_bub_ms & )> &avoid,
    pathfinding_workspace::state &state )
{
    for( size_t i = 0; i < 8; i++ ) {
        const point_bub_ms next_pos( cur_pos.x() + pf_x_offset[i], cur_pos.y() + pf_y_offset[i] );

        if( next_pos.x() < min_bound.x() || next_pos.x() >= max_bound.x() ||
            next_pos.y() < min_bound.y() || next_pos.y() >= max_bound.y() ) {
            continue;
        }

        const tripoint_bub_ms next3d( next_pos, z );

        // Avoid callback (matching map::route semantics)
        if( !target.contains( next3d ) && avoid && avoid( next3d ) ) {
            continue;
        }

        // Danger check on player's next position
        const PathfindingFlags p_special = pf_cache.special[next_pos.x()][next_pos.y()];
        const int danger = tile_danger_cost( settings, p_special );
        if( danger == PF_IMPASSABLE ) {
            continue;
        }

        // Player passability (grabbed vehicle vacates the tile on push)
        if( here.has_flag( ter_furn_flag::TFLAG_NO_FLOOR, next3d ) ) {
            continue;
        }
        int tile_cost = here.move_cost( next3d, &grabbed_veh );
        if( tile_cost == 0 ) {
            // Closed doors cost 4 (auto-move opens them).
            // Windows excluded - multi-step open, vehicle can't follow.
            const bool is_door = ( here.ter( next3d ).obj().open &&
                                   here.ter( next3d ).obj().has_flag( ter_furn_flag::TFLAG_DOOR ) ) ||
                                 ( here.furn( next3d ).obj().open &&
                                   here.furn( next3d ).obj().has_flag( ter_furn_flag::TFLAG_DOOR ) );
            if( is_door ) {
                tile_cost = 4;
            } else {
                continue;
            }
        }

        if( danger > 0 ) {
            tile_cost += danger;
        }

        const tripoint_rel_ms dp( pf_x_offset[i], pf_y_offset[i], 0 );
        const std::optional<grab_step_result> step = evaluate_grab_vehicle_step(
                    here, cur_pos, z, cur_grab, dp, grabbed_veh, cached_arm_str );
        if( !step ) {
            continue;
        }

        const int next_grab_idx = grab_to_idx( step->next_grab );
        const int next_state = grab_state_index( next_pos, next_grab_idx );

        if( state.grab_closed[next_state] ) {
            continue;
        }

        // Diagonal penalty
        const bool diagonal = cur_pos.x() != next_pos.x() && cur_pos.y() != next_pos.y();
        const int newg = cur_g + tile_cost + step->veh_terrain_cost + ( diagonal ? 1 : 0 );

        if( state.grab_open[next_state] && newg >= state.grab_gscore[next_state] ) {
            continue;
        }

        state.grab_open[next_state] = true;
        state.grab_gscore[next_state] = newg;
        state.grab_parent[next_state] = cur_state;
        const int h = std::max( 0, 4 * square_dist( next3d, target.center ) - 2 );
        state.grab_queue.emplace( newg + h, next_state );
    }
}

int init_grab_search_state( pathfinding_workspace::state &state, const tripoint_bub_ms &start,
                            const tripoint_rel_ms &start_grab, const tripoint_bub_ms &t )
{
    const int total_states = MAPSIZE_X * MAPSIZE_Y * GRAB_DIRS;
    state.grab_closed.resize( total_states );
    state.grab_open.resize( total_states );
    state.grab_gscore.resize( total_states );
    state.grab_parent.resize( total_states );

    // Only closed and open need clearing; gscore and parent are only read
    // for states where open[state] is true.
    std::fill( state.grab_closed.begin(), state.grab_closed.end(), false );
    std::fill( state.grab_open.begin(), state.grab_open.end(), false );

    // Priority queue: (f-score, state_index), smallest f-score first
    state.grab_queue.clear();

    const int start_grab_idx = grab_to_idx( start_grab );
    const int start_state = grab_state_index( start.xy(), start_grab_idx );
    state.grab_gscore[start_state] = 0;
    state.grab_open[start_state] = true;
    state.grab_parent[start_state] = start_state;
    // Heuristic: 4 * chebyshev - 2 (one sideways move costs only 2).
    // Uses square_dist to stay admissible regardless of trigdist setting.
    state.grab_queue.emplace( std::max( 0, 4 * square_dist( start, t ) - 2 ), start_state );
    return start_state;
}

std::vector<tripoint_bub_ms> reconstruct_grab_route(
    const std::vector<int> &parent, int start_state, int found_state, int z )
{
    std::vector<tripoint_bub_ms> ret;
    int trace = found_state;
    while( trace != start_state ) {
        const point_bub_ms pos = state_to_pos( trace );
        ret.emplace_back( pos, z );
        trace = parent[trace];
    }
    std::reverse( ret.begin(), ret.end() );
    return ret;
}
} // namespace

// State is (player_position, grab_direction), so it finds routes where
// both the player and the dragged vehicle can physically move.
// Returns an empty vector if no path exists or if the player isn't
// dragging a single-tile vehicle.
// TODO: XY-only -- no ramp/stair support.
std::vector<tripoint_bub_ms> route_with_grab(
    map &here, const Character &you, const pathfinding_target &target,
    const std::function<bool( const tripoint_bub_ms & )> &avoid )
{
    std::vector<tripoint_bub_ms> ret;

    if( you.get_grab_type() != object_type::VEHICLE || !ccb::domains::character::grab_matches( you,  here ) ) {
        return ret;
    }

    const tripoint_bub_ms start = you.pos_bub();
    const tripoint_rel_ms start_grab = you.body_state().grab_point;
    const tripoint_bub_ms veh_pos = start + start_grab;
    const optional_vpart_position ovp = here.veh_at( veh_pos );
    if( !ovp ) {
        add_msg_debug( debugmode::DF_ACTIVITY,
                       "route_with_grab: no vehicle at grab point %s+%s",
                       start.to_string_writable(), start_grab.to_string_writable() );
        return ret;
    }
    vehicle &grabbed_veh = ovp->vehicle();
    if( grabbed_veh.get_points().size() > 1 ) {
        add_msg_debug( debugmode::DF_ACTIVITY,
                       "route_with_grab: multi-tile vehicle (%zu parts), skipping",
                       grabbed_veh.get_points().size() );
        return ret;
    }

    add_msg_debug( debugmode::DF_ACTIVITY,
                   "route_with_grab: start=%s grab=%s target=%s r=%d",
                   start.to_string_writable(), start_grab.to_string_writable(),
                   target.center.to_string_writable(), target.r );

    pathfinding_settings settings = you.get_pathfinding_settings();
    // Always avoid dangerous fields when dragging a vehicle -- there is
    // no scenario where routing through fire with a cart is desirable.
    settings.avoid_dangerous_fields = true;
    const pathfinding_cache &pf_cache = here.get_pathfinding_cache_ref( start.z() );

    // Cache arm strength for strength checks
    const int cached_arm_str = ccb::domains::character::get_arm_str( you );

    // Fast path: if grab is aligned with travel direction, check the
    // straight line before spinning up the full A* with its 157K-state arrays.
    ret = try_straight_grab_path( here, start, target, start_grab, grabbed_veh,
                                  settings, pf_cache, cached_arm_str, avoid );
    if( !ret.empty() ) {
        add_msg_debug( debugmode::DF_ACTIVITY,
                       "route_with_grab: straight line path len=%zu", ret.size() );
        return ret;
    }

    const int max_length = settings.max_length;
    const int pad = 16;
    const tripoint_bub_ms &t = target.center;

    point_bub_ms min_bound( std::max( std::min( start.x(), t.x() ) - pad, 0 ),
                            std::max( std::min( start.y(), t.y() ) - pad, 0 ) );
    point_bub_ms max_bound( std::min( std::max( start.x(), t.x() ) + pad, MAPSIZE_X ),
                            std::min( std::max( start.y(), t.y() ) + pad, MAPSIZE_Y ) );

    auto search = pf_cache.workspace.acquire();
    auto &state = search.get();
    const int start_state = init_grab_search_state( state, start, start_grab, t );

    bool done = false;
    int found_state = -1;
    int states_explored = 0;

    while( !state.grab_queue.empty() ) {
        const auto [cur_score, cur_state] = state.grab_queue.top();
        state.grab_queue.pop();

        if( state.grab_closed[cur_state] ) {
            continue;
        }

        states_explored++;
        const int cur_g = state.grab_gscore[cur_state];
        if( cur_g > max_length ) {
            add_msg_debug( debugmode::DF_ACTIVITY,
                           "route_with_grab: ABORTED max_length=%d explored=%d grab=%s",
                           max_length, states_explored, start_grab.to_string_writable() );
            return ret;
        }

        const point_bub_ms cur_pos = state_to_pos( cur_state );
        const int cur_grab_idx = cur_state % GRAB_DIRS;
        const tripoint_rel_ms cur_grab = idx_to_grab( cur_grab_idx );
        const tripoint_bub_ms cur3d( cur_pos, start.z() );

        if( target.contains( cur3d ) ) {
            done = true;
            found_state = cur_state;
            break;
        }

        state.grab_closed[cur_state] = true;
        expand_grab_neighbors( here, cur_pos, start.z(), cur_grab, cur_state, cur_g,
                               min_bound, max_bound, target, settings, pf_cache,
                               grabbed_veh, cached_arm_str, avoid, state );
    }

    if( !done ) {
        add_msg_debug( debugmode::DF_ACTIVITY,
                       "route_with_grab: NO PATH FOUND %s grab=%s to %s explored=%d bounds=%s-%s",
                       start.to_string_writable(), start_grab.to_string_writable(),
                       target.center.to_string_writable(), states_explored,
                       min_bound.to_string_writable(), max_bound.to_string_writable() );
        return ret;
    }

    ret = reconstruct_grab_route( state.grab_parent, start_state, found_state, start.z() );
    add_msg_debug( debugmode::DF_ACTIVITY,
                   "route_with_grab: found path len=%zu from %s to %s first_step=%s",
                   ret.size(), start.to_string_writable(), target.center.to_string_writable(),
                   ret.empty() ? std::string( "none" ) : ret.front().to_string_writable() );
    return ret;
}

