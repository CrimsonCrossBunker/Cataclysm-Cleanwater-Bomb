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

namespace
{
std::optional<std::vector<tripoint_bub_ms>> try_straight_route_fast_path(
    const map &map_self, const tripoint_bub_ms &f, const tripoint_bub_ms &t,
    const std::function<bool( const tripoint_bub_ms & )> &avoid )
{
    if( f.z() != t.z() ) {
        return std::nullopt;
    }
    auto line_path = ccb::domains::maps::straight_route( map_self, f, t );
    if( line_path.empty() ) {
        return std::nullopt;
    }
    const pathfinding_cache &pf_cache = map_self.get_pathfinding_cache_ref( f.z() );
    auto should_avoid = [&avoid, &pf_cache]( const tripoint_bub_ms & p ) {
        PathfindingFlags flags_copy = PathfindingFlags( pf_cache.special[p.xy()] );
        flags_copy.set_clear( PathfindingFlag::Ground );
        if( flags_copy.is_any_set() ) {
            // If the straight line goes through any tile with any sort of special, then we
            // don't use the straight-line optimization. Instead, we fall back to regular
            // pathfinding. The costs might make the pathfinder pick a different path.
            return true;
        }
        return avoid( p );
    };
    if( std::none_of( line_path.begin(), line_path.end(), should_avoid ) ) {
        return line_path;
    }
    return std::nullopt;
}

void expand_route_horizontal_neighbors(
    const map &map_self, const tripoint_bub_ms &cur, const tripoint_bub_ms &t,
    const tripoint_bub_ms &min, const tripoint_bub_ms &max,
    const pathfinding_target &target, const pathfinding_settings &settings,
    const std::function<bool( const tripoint_bub_ms & )> &avoid,
    const pathfinding_cache &pf_cache, int parent_index,
    path_data_layer &layer, pathfinder &pf )
{
    for( size_t i = 0; i < 8; i++ ) {
        const tripoint_bub_ms p( cur.x() + pf_x_offset[i], cur.y() + pf_y_offset[i], cur.z() );
        const int index = pathfinding_flat_index( p.xy() );

        // TODO: Remove this and instead have sentinels at the edges
        if( p.x() < min.x() || p.x() >= max.x() || p.y() < min.y() || p.y() >= max.y() ) {
            continue;
        }

        if( !target.contains( p ) && avoid( p ) ) {
            layer.closed[index] = true;
            continue;
        }

        if( layer.closed[index] ) {
            continue;
        }

        // Penalize for diagonals or the path will look "unnatural"
        int newg = layer.gscore[parent_index] + ( ( cur.x() != p.x() && cur.y() != p.y() ) ? 1 : 0 );

        const PathfindingFlags p_special = pf_cache.special[p.x()][p.y()];
        const int cost = ccb::domains::maps::extra_cost( map_self, cur, p, settings, p_special );
        if( cost < 0 ) {
            if( cost == PF_IMPASSABLE ) {
                layer.closed[index] = true;
            }
            continue;
        }
        newg += cost;

        // Special case: pathfinders that avoid traps can avoid ledges by
        // climbing down. This can't be covered by |extra_cost| because it
        // can add a new point to the search.
        if( settings.avoid_traps && ( p_special & PathfindingFlag::DangerousTrap ) ) {
            const const_maptile &tile = ccb::domains::maps::maptile_at_internal( map_self, p );
            const ter_t &terrain = tile.get_ter_t();
            const trap &ter_trp = terrain.trap.obj();
            const trap &trp = ter_trp.is_benign() ? tile.get_trap_t() : ter_trp;
            if( !trp.is_benign() && terrain.has_flag( ter_furn_flag::TFLAG_NO_FLOOR ) ) {
                // Warning: really expensive, needs a cache
                tripoint_bub_ms below( p + tripoint::below );
                if( ccb::domains::maps::valid_move( map_self, p, below, false, true ) ) {
                    if( !map_self.has_flag( ter_furn_flag::TFLAG_NO_FLOOR, below ) ) {
                        // From cur, not p, because we won't be walking on air.
                        // Use outer layer (cur.z()) for gscore -- the destination
                        // layer may contain stale data at parent_index.
                        int new_g = layer.gscore[parent_index] + 10;
                        pf.add_point( new_g, new_g + 2 * rl_dist( below, t ),
                                      cur, below );
                    }

                    // Close p on the current z-level -- we won't walk on air
                    layer.closed[index] = true;
                    continue;
                }
            }
        }

        // Bare NO_FLOOR tiles without a trap: try to climb down, then close.
        if( settings.avoid_traps && ( p_special & PathfindingFlag::Air ) ) {
            tripoint_bub_ms below( p + tripoint::below );
            if( ccb::domains::maps::valid_move( map_self, p, below, false, true ) ) {
                if( !map_self.has_flag( ter_furn_flag::TFLAG_NO_FLOOR, below ) ) {
                    int new_g = layer.gscore[parent_index] + 10;
                    pf.add_point( new_g, new_g + 2 * rl_dist( below, t ),
                                  cur, below );
                }
            }
            layer.closed[index] = true;
            continue;
        }

        pf.add_point( newg, newg + 2 * rl_dist( p, t ), cur, p );
    }
}

void add_ramp_neighbors( const map &map_self, const tripoint_bub_ms &cur, const tripoint_bub_ms &t,
                         int dz, int parent_g, pathfinder &pf )
{
    for( size_t it = 0; it < 8; it++ ) {
        const tripoint_bub_ms dest( cur.x() + pf_x_offset[it], cur.y() + pf_y_offset[it],
                                    cur.z() + dz );
        if( !map_self.inbounds( dest ) ) {
            continue;
        }
        const int new_g = parent_g + 4;
        pf.add_point( new_g, new_g + 2 * rl_dist( dest, t ), cur, dest );
    }
}

void expand_route_vertical_transitions(
    const map &map_self, const tripoint_bub_ms &cur, const tripoint_bub_ms &t,
    const tripoint_bub_ms &min, const tripoint_bub_ms &max,
    const pathfinding_settings &settings, PathfindingFlags cur_special,
    int parent_g, pathfinder &pf )
{
    if( settings.allow_climb_stairs ) {
        if( const optional_vpart_position source = map_self.veh_at( cur ) ) {
            for( int dz : {
                     -1, 1
                     } ) {
                const auto dest = ccb::domains::vehicles::topology::deck_transition( source->vehicle(), map_self,
                                  cur, dz );
                if( !dest || dest->z() < min.z() || dest->z() > max.z() ||
                    !map_self.inbounds( *dest ) ||
                    ( settings.avoid_traps && !map_self.tr_at( *dest ).is_benign() ) ) {
                    continue;
                }
                const int new_g = parent_g + 2;
                pf.add_point( new_g, new_g + 2 * rl_dist( *dest, t ), cur, *dest );
            }
        }
    }

    // TODO: We should be able to go up ramps even if we can't climb stairs.
    if( !( cur_special & ( PathfindingFlag::GoesUp | PathfindingFlag::GoesDown ) ) ||
        !settings.allow_climb_stairs ) {
        // The part below is only for z-level pathing
        return;
    }

    bool rope_ladder = false;
    ccb::sim::WorldRuntime *const wr = map_self.world();
    cata_assert( wr != nullptr && wr->active_map_context() != nullptr );
    map &active = wr->current_map();
    const const_maptile &parent_tile = ccb::domains::maps::maptile_at_internal( map_self, cur );
    const ter_t &parent_terrain = parent_tile.get_ter_t();
    if( settings.allow_climb_stairs && cur.z() > min.z() &&
        parent_terrain.has_flag( ter_furn_flag::TFLAG_GOES_DOWN ) ) {
        std::optional<tripoint_bub_ms> opt_dest = ccb::domains::game::find_or_make_stairs(
                *wr, active, cur.z() - 1, rope_ladder, false, cur );
        if( !opt_dest ) {
            return;
        }
        tripoint_bub_ms dest( opt_dest.value() );
        if( pathfinding_vertical_move_destination( map_self, ter_furn_flag::TFLAG_GOES_UP, dest ) ) {
            if( !map_self.inbounds( dest ) ) {
                return;
            }
            // Use outer layer (cur.z()) for gscore -- the destination
            // layer may contain stale data at parent_index.
            const int new_g = parent_g + 2;
            pf.add_point( new_g, new_g + 2 * rl_dist( dest, t ), cur, dest );
        }
    }
    if( settings.allow_climb_stairs && cur.z() < max.z() &&
        parent_terrain.has_flag( ter_furn_flag::TFLAG_GOES_UP ) ) {
        std::optional<tripoint_bub_ms> opt_dest = ccb::domains::game::find_or_make_stairs(
                *wr, active, cur.z() + 1, rope_ladder, false, cur );
        if( !opt_dest ) {
            return;
        }
        tripoint_bub_ms dest( opt_dest.value() );
        if( pathfinding_vertical_move_destination( map_self, ter_furn_flag::TFLAG_GOES_DOWN, dest ) ) {
            if( !map_self.inbounds( dest ) ) {
                return;
            }
            const int new_g = parent_g + 2;
            pf.add_point( new_g, new_g + 2 * rl_dist( dest, t ), cur, dest );
        }
    }
    if( cur.z() < max.z() && parent_terrain.has_flag( ter_furn_flag::TFLAG_RAMP ) &&
        ccb::domains::maps::valid_move( map_self, cur, cur + tripoint::above, false, true ) ) {
        add_ramp_neighbors( map_self, cur, t, 1, parent_g, pf );
    }
    if( cur.z() < max.z() && parent_terrain.has_flag( ter_furn_flag::TFLAG_RAMP_UP ) &&
        ccb::domains::maps::valid_move( map_self, cur, cur + tripoint::above, false, true, true ) ) {
        add_ramp_neighbors( map_self, cur, t, 1, parent_g, pf );
    }
    if( cur.z() > min.z() && parent_terrain.has_flag( ter_furn_flag::TFLAG_RAMP_DOWN ) &&
        ccb::domains::maps::valid_move( map_self, cur, cur + tripoint::below, false, true, true ) ) {
        add_ramp_neighbors( map_self, cur, t, -1, parent_g, pf );
    }
}

std::vector<tripoint_bub_ms> reconstruct_route( const tripoint_bub_ms &f,
        const tripoint_bub_ms &found_target, int max_length, pathfinder &pf )
{
    std::vector<tripoint_bub_ms> ret;
    ret.reserve( rl_dist( f, found_target ) * 2 );
    tripoint_bub_ms cur = found_target;
    // Just to limit max distance, in case something weird happens
    for( int fdist = max_length; fdist != 0; fdist-- ) {
        const int cur_index = pathfinding_flat_index( cur.xy() );
        const path_data_layer &layer = pf.get_layer( cur.z() );
        const tripoint_bub_ms &par = layer.parent[cur_index];
        if( cur == f ) {
            break;
        }

        ret.push_back( cur );
        // Jumps are acceptable on 1 z-level changes
        // This is because stairs teleport the player too
        if( rl_dist( cur, par ) > 1 && std::abs( cur.z() - par.z() ) != 1 ) {
            debugmsg( "Jump in our route!  %d:%d:%d->%d:%d:%d",
                      cur.x(), cur.y(), cur.z(), par.x(), par.y(), par.z() );
            return ret;
        }

        cur = par;
    }

    std::reverse( ret.begin(), ret.end() );
    return ret;
}
} // namespace

std::vector<tripoint_bub_ms> ccb::domains::maps::route( const map &map_self,  const tripoint_bub_ms &f,
        const pathfinding_target &target,
        const pathfinding_settings &settings,
        const std::function<bool( const tripoint_bub_ms & )> &avoid )
{
    CATA_PROFILE_SCOPE();
    /* TODO: If the origin or destination is out of bound, figure out the closest
     * in-bounds point and go to that, then to the real origin/destination.
     */
    std::vector<tripoint_bub_ms> ret;
    const tripoint_bub_ms &t = target.center;

    if( f == t || !map_self.inbounds( f ) ) {
        return ret;
    }

    if( !map_self.inbounds( t ) ) {
        tripoint_bub_ms clipped = t;
        ccb::domains::maps::clip_to_bounds( map_self,  clipped );
        const pathfinding_target clipped_target = { clipped, target.r };
        return ccb::domains::maps::route( map_self,  f, clipped_target, settings, avoid );
    }
    // First, check for a simple straight line on flat ground
    // Except when the line contains a pre-closed tile - we need to do regular pathing then
    if( std::optional<std::vector<tripoint_bub_ms>> straight =
            try_straight_route_fast_path( map_self, f, t, avoid ) ) {
        return std::move( *straight );
    }

    // If expected path length is greater than max distance, allow only line path, like above
    if( rl_dist( f, t ) > settings.max_dist ) {
        return ret;
    }

    const int max_length = settings.max_length;

    const int pad = 16;  // Should be much bigger - low value makes pathfinders dumb!
    tripoint_bub_ms min( std::min( f.x(), t.x() ) - pad, std::min( f.y(), t.y() ) - pad,
                         std::min( f.z(), t.z() ) );
    tripoint_bub_ms max( std::max( f.x(), t.x() ) + pad, std::max( f.y(), t.y() ) + pad,
                         std::max( f.z(), t.z() ) );
    ccb::domains::maps::clip_to_bounds( map_self,  min.x(), min.y(), min.z() );
    ccb::domains::maps::clip_to_bounds( map_self,  max.x(), max.y(), max.z() );

    auto search = map_self.get_pathfinding_cache_ref( f.z() ).workspace.acquire();
    pathfinder &pf = search.get().ordinary;
    pf.reset( min.z(), max.z() );

    pf.add_point( 0, 0, f, f );

    bool done = false;
    tripoint_bub_ms found_target;

    do {
        tripoint_bub_ms cur( pf.get_next() );

        const int parent_index = pathfinding_flat_index( cur.xy() );
        path_data_layer &layer = pf.get_layer( cur.z() );
        if( layer.closed[parent_index] ) {
            continue;
        }

        if( layer.gscore[parent_index] > max_length ) {
            // Shortest path would be too long, return empty vector
            return std::vector<tripoint_bub_ms>();
        }

        if( target.contains( cur ) ) {
            done = true;
            found_target = cur;
            break;
        }

        layer.closed[parent_index] = true;

        const pathfinding_cache &pf_cache = map_self.get_pathfinding_cache_ref( cur.z() );
        const PathfindingFlags cur_special = pf_cache.special[cur.x()][cur.y()];
        expand_route_horizontal_neighbors( map_self, cur, t, min, max, target, settings, avoid,
                                           pf_cache, parent_index, layer, pf );
        expand_route_vertical_transitions( map_self, cur, t, min, max, settings, cur_special,
                                           layer.gscore[parent_index], pf );
    } while( !done && !pf.empty() );

    if( done ) {
        return reconstruct_route( f, found_target, max_length, pf );
    }

    return ret;
}

// --- Grab-aware pathfinding helpers ---

// Number of grab direction slots: 3x3 grid encoding (x+1)*3 + (y+1), index 4 = center = unused.
