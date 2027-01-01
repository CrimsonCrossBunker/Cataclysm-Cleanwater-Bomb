#include "map_internal.h"
#include "domains/character/character.h"
#include "domains/map/clzones.h"
#include "domains/npc/faction.h"
#include "domains/vehicles/vehicle.h"
#include "sim/world/world_runtime.h"

static const zone_type_id zone_type_CRAFTING_STORAGE( "CRAFTING_STORAGE" );
static const zone_type_id zone_type_LOOT_IGNORE( "LOOT_IGNORE" );


namespace
{

void for_each_item_at( map &here, const tripoint_bub_ms &p, const Character *ch,
                       bool filter_vehicle_ownership, bool skip_ground_liquids,
                       const std::function<void( const item & )> &fn )
{
    if( here.has_items( p ) && ccb::domains::maps::accessible_items( here,  p ) ) {
        for( const item &it : here.i_at( p ) ) {
            if( ch && !it.is_owned_by( *ch, true ) ) {
                continue;
            }
            if( !skip_ground_liquids || !it.made_of( phase_id::LIQUID ) ) {
                fn( it );
            }
        }
    }
    if( const optional_vpart_position vpos = here.veh_at( p );
        vpos && !vpos->vehicle().is_tile_cargo_locked_from( here, p, ch ) ) {
        for( const vpart_reference &vp : vpos.cargo_parts( true, false ) ) {
            for( const item &it : vp.items() ) {
                if( filter_vehicle_ownership && ch && !it.is_owned_by( *ch, true ) ) {
                    continue;
                }
                fn( it );
            }
        }
    }
}

} // namespace


// This method tries a bunch of initial offsets for the line to try and find a clear one.
// Basically it does, "Find a line from any point in the source that ends up in the target square".
std::vector<tripoint_bub_ms> ccb::domains::maps::find_clear_path( const map &map_self,
        const tripoint_bub_ms &source,
        const tripoint_bub_ms &destination, bool empty_on_fail )
{
    // TODO: Push this junk down into the Bresenham method, it's already doing it.
    const point d( destination.xy().raw() - source.xy().raw() );
    const point a( std::abs( d.x ) * 2, std::abs( d.y ) * 2 );
    const int dominant = std::max( a.x, a.y );
    const int minor = std::min( a.x, a.y );
    // This seems to be the method for finding the ideal start value for the error value.
    const int ideal_start_offset = minor - dominant / 2;
    const int start_sign = ( ideal_start_offset > 0 ) - ( ideal_start_offset < 0 );
    // Not totally sure of the derivation.
    const int max_start_offset = std::abs( ideal_start_offset ) * 2 + 1;
    for( int horizontal_offset = -1; horizontal_offset <= max_start_offset; ++horizontal_offset ) {
        int candidate_offset = horizontal_offset * ( start_sign == 0 ? 1 : start_sign );
        if( map_self.sees( source, destination, rl_dist( source, destination ),
                           candidate_offset, /*with_fields=*/true, /*allow_cached=*/false ) ) {
            return line_to( source, destination, candidate_offset, 0 );
        }
    }
    // If we couldn't find a clear LoS, depending on empty_on_fail
    // return either the ideal one or an empty vector.
    if( empty_on_fail ) {
        return std::vector<tripoint_bub_ms>();
    } else {
        return line_to( source, destination, ideal_start_offset, 0 );
    }
}


std::vector<tripoint_bub_ms> ccb::domains::maps::reachable_flood_steps( const map &map_self,
        const tripoint_bub_ms &f, int range,
        const int cost_min, const int cost_max )
{
    struct pq_item {
        int dist;
        int ndx;
    };
    struct pq_item_comp {
        bool operator()( const pq_item &left, const pq_item &right ) {
            return left.dist > right.dist;
        }
    };
    using PQ_type = std::priority_queue< pq_item, std::vector<pq_item>, pq_item_comp>;

    // temp buffer for grid
    const int grid_dim = range * 2 + 1;
    const size_t grid_area = static_cast<size_t>( grid_dim ) * grid_dim;
    // init to -1 as "not visited yet"
    std::vector<int> t_grid( grid_area, -1 );
    const tripoint_rel_ms origin_offset = { range, range, 0 };
    // A zero-radius query can still reach its origin.
    const int initial_visit_distance = std::max( 1, range * range );

    // Fill positions that are visitable with initial_visit_distance
    for( const tripoint_bub_ms &p : map_self.points_in_radius( f, range ) ) {
        const tripoint_bub_ms tp = { p.xy(), f.z()};
        const int tp_cost = map_self.move_cost( tp );
        // rejection conditions
        if( tp_cost < cost_min || tp_cost > cost_max || ccb::domains::maps::is_open_air( map_self,  tp ) ) {
            continue;
        }
        // set initial cost for grid point
        tripoint_rel_ms origin_relative = tp - f;
        origin_relative += origin_offset;
        int ndx = origin_relative.x() + origin_relative.y() * grid_dim;
        t_grid[ndx] = initial_visit_distance;
    }

    auto gen_neighbors = []( const pq_item & elem, int grid_dim, std::array<pq_item, 8> &neighbors ) {
        // Up to 8 neighbors
        int new_cost = elem.dist + 1;
        // *INDENT-OFF*
        const std::array<int, 8> ox = {
            -1, 0, 1,
            -1,    1,
            -1, 0, 1
        };
        const std::array<int, 8> oy = {
            -1, -1, -1,
            0,      0,
            1,  1,  1
        };
        // *INDENT-ON*

        point e( elem.ndx % grid_dim, elem.ndx / grid_dim );
        for( int i = 0; i < 8; ++i ) {
            point n( e + point( ox[i], oy[i] ) );

            int ndx = n.x + n.y * grid_dim;
            neighbors[i] = { new_cost, ndx };
        }
    };

    PQ_type pq( pq_item_comp{} );
    pq_item first_item{ 0, range + range * grid_dim };
    pq.push( first_item );
    std::array<pq_item, 8> neighbor_elems;

    while( !pq.empty() ) {
        const pq_item item = pq.top();
        pq.pop();

        if( t_grid[item.ndx] == initial_visit_distance ) {
            t_grid[item.ndx] = item.dist;
            if( item.dist + 1 < range ) {
                gen_neighbors( item, grid_dim, neighbor_elems );
                for( pq_item neighbor_elem : neighbor_elems ) {
                    pq.push( neighbor_elem );
                }
            }
        }
    }
    std::vector<bool> o_grid( grid_area );
    int count = 0;
    for( int y = 0, ndx = 0; y < grid_dim; ++y ) {
        for( int x = 0; x < grid_dim; ++x, ++ndx ) {
            if( t_grid[ndx] != -1 && t_grid[ndx] < initial_visit_distance ) {
                // set self and neighbors to 1
                for( int y2 = y - 1; y2 <= y + 1; ++y2 ) {
                    for( int x2 = x - 1; x2 <= x + 1; ++x2 ) {
                        if( x2 >= 0 && x2 < grid_dim && y2 >= 0 && y2 < grid_dim ) {
                            const int index = x2 + ( y2 * grid_dim );
                            if( !o_grid[ index ] ) {
                                count++;
                                o_grid[ index ] = true;
                            }
                        }
                    }
                }
            }
        }
    }


    std::vector<tripoint_bub_ms> reachable_pts;
    if( count != 0 ) {
        reachable_pts.reserve( count );
        // Now go over again to pull out all of the reachable points
        for( int y = 0, ndx = 0; y < grid_dim; ++y ) {
            for( int x = 0; x < grid_dim; ++x, ++ndx ) {
                if( o_grid[ndx] ) {
                    tripoint_bub_ms t = f - origin_offset + tripoint{ x, y, 0 };
                    reachable_pts.push_back( t );
                }
            }
        }
    }
    return reachable_pts;
}


std::vector<tripoint_bub_ms> ccb::domains::maps::reachable_item_points( const map &map_self,
        const tripoint_bub_ms &f, int range,
        const int cost_min, const int cost_max )
{
    std::vector<tripoint_bub_ms> reachable_pts = ccb::domains::maps::reachable_flood_steps( map_self,
            f, range, cost_min,
            cost_max );

    const optional_vpart_position origin_vp = map_self.veh_at( f );
    if( !origin_vp || !origin_vp->vehicle().is_flying_in_air() ) {
        return reachable_pts;
    }

    const vehicle &veh = origin_vp->vehicle();
    for( const tripoint_abs_ms &abs_pt : veh.get_points() ) {
        const tripoint_bub_ms p = map_self.get_bub( abs_pt );
        if( !map_self.inbounds( p ) || p.z() != f.z() || rl_dist( f, p ) > range ) {
            continue;
        }
        if( std::find( reachable_pts.begin(), reachable_pts.end(), p ) == reachable_pts.end() ) {
            reachable_pts.push_back( p );
        }
    }

    return reachable_pts;
}


std::vector<tripoint_bub_ms> ccb::domains::maps::crafting_storage_zone_points(
    const map &map_self, const tripoint_bub_ms &origin, const Character *who )
{
    std::vector<tripoint_bub_ms> out;
    const ccb::sim::WorldRuntime *const wr = map_self.world();
    const zone_manager *const mgr = wr != nullptr ? wr->zones() : nullptr;
    if( mgr == nullptr ) {
        return out;
    }
    const faction *const owner_fac = who != nullptr ? who->get_faction() : nullptr;
    const faction_id fac = owner_fac != nullptr ? owner_fac->id : your_fac;
    if( !mgr->has_defined( zone_type_CRAFTING_STORAGE, fac ) ) {
        return out;
    }
    const tripoint_abs_ms abs_origin = map_self.get_abs( origin );
    std::optional<zone_query_context> query_opt;
    if( who != nullptr ) {
        query_opt = zone_query_context::for_character( *who, abs_origin );
    }
    const zone_query_context *const query_ptr = query_opt ? &*query_opt : nullptr;

    const std::unordered_set<tripoint_abs_ms> near_abs =
        mgr->get_near( zone_type_CRAFTING_STORAGE, abs_origin,
                       crafting_storage_zone_range, nullptr, fac, query_ptr );
    if( near_abs.empty() ) {
        return out;
    }
    out.reserve( near_abs.size() );
    for( const tripoint_abs_ms &abs_pt : near_abs ) {
        const tripoint_bub_ms p = map_self.get_bub( abs_pt );
        if( !map_self.inbounds( p ) || std::abs( p.z() - origin.z() ) > 1 ||
            rl_dist( origin.xy(), p.xy() ) > crafting_storage_zone_range ) {
            continue;
        }
        const field &tile_fields = map_self.field_at( p );
        const bool has_dangerous_field = std::any_of(
                                             tile_fields.begin(), tile_fields.end(),
        []( const auto & pr ) {
            return pr.second.is_dangerous();
        } );
        if( mgr->has( zone_type_LOOT_IGNORE, abs_pt, fac, query_ptr ) ||
            has_dangerous_field ||
            !ccb::domains::maps::accessible_items( map_self, p ) ) {
            continue;
        }
        out.push_back( p );
    }
    std::sort( out.begin(), out.end(), [&origin]( const tripoint_bub_ms & a,
    const tripoint_bub_ms & b ) {
        const int da = rl_dist( origin.xy(), a.xy() );
        const int db = rl_dist( origin.xy(), b.xy() );
        if( da != db ) {
            return da < db;
        }
        const int za = std::abs( a.z() - origin.z() );
        const int zb = std::abs( b.z() - origin.z() );
        if( za != zb ) {
            return za < zb;
        }
        return a < b;
    } );
    return out;
}


void ccb::domains::maps::append_crafting_storage_zone_points(
    const map &map_self, const tripoint_bub_ms &origin, const int requested_range,
    const Character *who, std::vector<tripoint_bub_ms> &pts )
{
    if( requested_range < pickup_range - 1 ) {
        return;
    }
    for( const tripoint_bub_ms &p : crafting_storage_zone_points( map_self, origin, who ) ) {
        if( std::find( pts.begin(), pts.end(), p ) == pts.end() ) {
            pts.push_back( p );
        }
    }
}


bool map::clear_path( const tripoint_bub_ms &f, const tripoint_bub_ms &t, const int range,
                      const int cost_min, const int cost_max ) const
{
    if( std::abs( f.z() - t.z() ) > z_range() ) {
        return false;
    }

    // Ugly `if` for now
    if( f.z() == t.z() ) {
        if( ( range >= 0 && range < rl_dist( f.xy(), t.xy() ) ) ||
            !inbounds( t ) ) {
            return false; // Out of range!
        }
        bool is_clear = true;
        bresenham_2d( f.xy(), t.xy(), 0,
        [this, &is_clear, cost_min, cost_max, &t]( const point_bub_ms & new_point ) {
            // Exit before checking the last square, it's still reachable even if it is an obstacle.
            if( new_point.x() == t.x() && new_point.y() == t.y() ) {
                return false;
            }

            const int cost = this->move_cost( new_point );
            if( cost < cost_min || cost > cost_max ) {
                is_clear = false;
                return false;
            }
            return true;
        } );
        return is_clear;
    }

    if( ( range >= 0 && range < rl_dist( f, t ) ) ||
        !inbounds( t ) ) {
        return false; // Out of range!
    }
    bool is_clear = true;
    tripoint_bub_ms last_point = f;
    bresenham( f, t, 0, 0,
    [this, &is_clear, cost_min, cost_max, t, &last_point]( const tripoint_bub_ms & new_point ) {
        // Exit before checking the last square, it's still reachable even if it is an obstacle.
        if( new_point == t ) {
            return false;
        }

        // We have to check a weird case where the move is both vertical and horizontal
        if( new_point.z() == last_point.z() ) {
            const int cost = move_cost( new_point );
            if( cost < cost_min || cost > cost_max ) {
                is_clear = false;
                return false;
            }
        } else {
            bool this_clear = false;
            const int max_z = std::max( new_point.z(), last_point.z() );
            if( !ccb::domains::maps::has_floor_or_support( *this,  { point_bub_ms( new_point.xy() ), max_z } ) ) {
                const int cost = move_cost( tripoint_bub_ms{ new_point.xy(), last_point.z()} );
                if( cost > cost_min && cost < cost_max ) {
                    this_clear = true;
                }
            }

            if( !this_clear && ccb::domains::maps::has_floor_or_support( *this,  { point_bub_ms( last_point.xy() ), max_z } ) ) {
                const int cost = move_cost( tripoint_bub_ms{ last_point.xy(), new_point.z()} );
                if( cost > cost_min && cost < cost_max ) {
                    this_clear = true;
                }
            }

            if( !this_clear ) {
                is_clear = false;
                return false;
            }
        }

        last_point = new_point;
        return true;
    } );
    return is_clear;
}


bool ccb::domains::maps::accessible_items( const map &map_self,  const tripoint_bub_ms &t )
{
    return !map_self.has_flag( ter_furn_flag::TFLAG_SEALED, t ) ||
           map_self.has_flag( ter_furn_flag::TFLAG_LIQUIDCONT, t );
}


void ccb::domains::maps::for_each_reachable_item( map &map_self,  const tripoint_bub_ms &center,
        int radius,
        const Character *ch,
        const std::function<void( const item & )> &fn )
{
    // Keep reachable_item_points so cargo on the same airborne vehicle remains accessible.
    for( const tripoint_bub_ms &p : ccb::domains::maps::reachable_item_points( map_self,  center,
            radius, 1, 100 ) ) {
        for_each_item_at( map_self, p, ch, false, true, fn );
    }
}


void ccb::domains::maps::for_each_visible_item( map &map_self,  const tripoint_bub_ms &center,
        int radius,
        const Character *ch,
        const std::function<void( const item & )> &fn )
{
    for( const tripoint_bub_ms &p : map_self.points_in_radius( center, radius ) ) {
        if( ch == nullptr || ch->sees( map_self, p ) ) {
            for_each_item_at( map_self, p, ch, true, false, fn );
        }
    }
}


std::vector<tripoint_bub_ms> ccb::domains::maps::get_dir_circle( const map &/*map_self*/,
        const tripoint_bub_ms &f,
        const tripoint_bub_ms &t )
{
    std::vector<tripoint_bub_ms> circle;
    circle.resize( 8 );

    // The line below can be crazy expensive - we only take the FIRST point of it
    const std::vector<tripoint_bub_ms> line = line_to( f, t, 0, 0 );
    const std::vector<tripoint_bub_ms> spiral = closest_points_first( f, 1 );
    const std::vector<int> pos_index{ 1, 2, 4, 6, 8, 7, 5, 3 };

    //  All possible constellations (closest_points_first goes clockwise)
    //  753  531  312  124  246  468  687  875
    //  8 1  7 2  5 4  3 6  1 8  2 7  4 5  6 3
    //  642  864  786  578  357  135  213  421

    size_t pos_offset = 0;
    for( size_t i = 1; i < spiral.size(); i++ ) {
        if( spiral[i] == line[0] ) {
            pos_offset = i - 1;
            break;
        }
    }

    for( size_t i = 1; i < spiral.size(); i++ ) {
        if( pos_offset >= pos_index.size() ) {
            pos_offset = 0;
        }

        circle[pos_index[pos_offset++] - 1] = spiral[i];
    }

    return circle;
}


pathfinding_cache::pathfinding_cache()
{
    dirty = true;
}


pathfinding_cache &map::get_pathfinding_cache( int zlev ) const
{
    const int layer = inbounds_z( zlev ) ? layer_for_z( zlev ) : layer_for_z( z_origin() );
    std::unique_ptr<pathfinding_cache> &slot = cache_state_.pathfinding_caches[layer];
    if( !slot ) {
        slot = std::make_unique<pathfinding_cache>();
    }
    return *slot;
}


void map::set_pathfinding_cache_dirty( const int zlev )
{
    if( inbounds_z( zlev ) ) {
        ++cache_state_.pathfinding_cache_revision_;
        if( std::unique_ptr<pathfinding_cache> &slot =
                cache_state_.pathfinding_caches[layer_for_z( zlev )] ) {
            slot->dirty = true;
        }
    }
}


void map::set_pathfinding_cache_dirty( const tripoint_bub_ms &p )
{
    if( inbounds( p ) ) {
        ++cache_state_.pathfinding_cache_revision_;
        if( std::unique_ptr<pathfinding_cache> &slot =
                cache_state_.pathfinding_caches[layer_for_z( p.z() )] ) {
            slot->dirty_points.insert( p.xy() );
        }
    }
}


const pathfinding_cache &map::get_pathfinding_cache_ref( int zlev ) const
{
    if( !inbounds_z( zlev ) ) {
        debugmsg( "Tried to get pathfinding cache for out of bounds z-level %d", zlev );
        return get_pathfinding_cache( z_origin() );
    }
    pathfinding_cache &cache = get_pathfinding_cache( zlev );
    if( cache.dirty || !cache.dirty_points.empty() ) {
        ccb::domains::maps::update_pathfinding_cache( *this,  zlev );
    }

    return cache;
}


void ccb::domains::maps::update_pathfinding_cache( const map &map_self,  const tripoint_bub_ms &p )
{
    if( !map_self.inbounds( p ) ) {
        return;
    }
    pathfinding_cache &cache = map_self.get_pathfinding_cache( p.z() );
    PathfindingFlags cur_value = PathfindingFlag::Ground;

    const_maptile tile = ccb::domains::maps::maptile_at_internal( map_self,  p );

    const ter_t &terrain = tile.get_ter_t();
    const furn_t &furniture = tile.get_furn_t();
    const field &field = tile.get_field();
    int part;
    const vehicle *veh = ccb::domains::maps::veh_at_internal( map_self,  p, part );

    const int cost = ccb::domains::maps::move_cost_internal( map_self,  furniture, terrain, field, veh,
                     part );

    if( cost > 2 ) {
        cur_value |= PathfindingFlag::Slow;
    } else if( cost <= 0 ) {
        cur_value |= PathfindingFlag::Obstacle;
        if( terrain.has_flag( ter_furn_flag::TFLAG_CLIMBABLE ) ) {
            cur_value |= PathfindingFlag::Climbable;
        }
    }

    if( veh != nullptr ) {
        cur_value |= PathfindingFlag::Vehicle;
    }

    for( const auto &fld : tile.get_field() ) {
        const field_entry &cur = fld.second;
        if( cur.is_dangerous() ) {
            cur_value |= PathfindingFlag::DangerousField;
        }
    }

    if( ( !tile.get_trap_t().is_benign() || !terrain.trap.obj().is_benign() ) &&
        !ccb::domains::maps::has_vehicle_floor( map_self,  p ) ) {
        cur_value |= PathfindingFlag::DangerousTrap;
    }

    if( terrain.has_flag( ter_furn_flag::TFLAG_NO_FLOOR ) &&
        !ccb::domains::maps::has_vehicle_floor( map_self,  p ) ) {
        cur_value |= PathfindingFlag::Air;
    }

    if( terrain.has_flag( ter_furn_flag::TFLAG_GOES_UP ) ) {
        cur_value |= PathfindingFlag::GoesUp;
    }

    if( terrain.has_flag( ter_furn_flag::TFLAG_GOES_DOWN ) ) {
        cur_value |= PathfindingFlag::GoesDown;
    }

    if( terrain.has_flag( ter_furn_flag::TFLAG_RAMP ) ||
        terrain.has_flag( ter_furn_flag::TFLAG_RAMP_UP ) ) {
        cur_value |= PathfindingFlag::GoesUp | PathfindingFlag::RampUp;
    }

    if( terrain.has_flag( ter_furn_flag::TFLAG_RAMP_DOWN ) ) {
        cur_value |= PathfindingFlag::GoesDown | PathfindingFlag::RampDown;
    }

    if( terrain.has_flag( ter_furn_flag::TFLAG_SHARP ) &&
        !ccb::domains::maps::has_vehicle_floor( map_self,  p ) ) {
        cur_value |= PathfindingFlag::Sharp;
    }

    if( terrain.has_flag( ter_furn_flag::TFLAG_SMALL_PASSAGE ) ) {
        cur_value |= ( PathfindingFlag::RestrictLarge | PathfindingFlag::RestrictHuge );
    }

    cache.special[p.x()][p.y()] = cur_value;
}


void ccb::domains::maps::update_pathfinding_cache( const map &map_self,  int zlev )
{
    pathfinding_cache &cache = map_self.get_pathfinding_cache( zlev );

    if( cache.dirty ) {
        const int size = map_self.getmapsize();
        for( int x = 0; x < size * SEEX; ++x ) {
            for( int y = 0; y < size * SEEX; ++y ) {
                ccb::domains::maps::update_pathfinding_cache( map_self,  { x, y, zlev } );
            }
        }
        cache.dirty = false;
    } else {
        for( const point_bub_ms &p : cache.dirty_points ) {
            ccb::domains::maps::update_pathfinding_cache( map_self,  { p, zlev } );
        }
    }
    cache.dirty_points.clear();
}
