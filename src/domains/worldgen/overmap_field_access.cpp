#include "domains/worldgen/overmap_internal.h"

#include <algorithm>
#include <cstddef>
#include <limits>
#include <map>
#include <queue>
#include <utility>
#include <vector>

#include "domains/map/line.h"
#include "domains/map/map_scale_constants.h"
#include "domains/map/point.h"
#include "domains/systems/cata_utility.h"
#include "domains/systems/coordinates.h"
#include "domains/worldgen/north_america.h"
#include "domains/worldgen/north_america_ecology.h"
#include "domains/worldgen/north_america_elevation.h"
#include "domains/worldgen/north_america_transport.h"

static const oter_type_str_id oter_type_road( "road" );

namespace
{

int tile_index( point p )
{
    return p.y * OMAPX + p.x;
}

point tile_pos( int i )
{
    return point( i % OMAPX, i / OMAPX );
}

struct field_access_grid {
    point_abs_omt origin;
    std::vector<bool> fields;
    std::vector<int> field_costs;
    bool has_fields = false;
};

field_access_grid build_field_access_grid( const overmap &om, point_abs_omt origin )
{
    field_access_grid grid{
        origin,
        std::vector<bool>( OMAPX * OMAPY, false ),
        std::vector<int>( OMAPX * OMAPY, 3 ),
        false
    };
    for( int y = 0; y < OMAPY; ++y ) {
        for( int x = 0; x < OMAPX; ++x ) {
            const tripoint_om_omt p( x, y, 0 );
            const int idx = tile_index( p.xy().raw() );
            const bool is_field = !om.overmap_special_placements.count( p ) &&
                                  !om.is_atlas_road_reserved( p ) &&
                                  om.ter( p )->get_type_id().str().compare( 0, 8, "farmland" ) == 0 &&
                                  north_america::dry_road_site( om.world(), origin + p.xy().raw() );
            grid.fields[idx] = is_field;
            if( is_field ) {
                grid.has_fields = true;
                if( north_america::farm_boundary_at( origin + p.xy().raw() ) ) {
                    grid.field_costs[idx] = 1;
                }
            }
        }
    }
    return grid;
}

bool gentle_field_edge( const ccb::sim::WorldRuntime *world, point_abs_omt origin,
                        bool grade_roads, point from, point to )
{
    return !grade_roads || north_america::road_edge_grade( world, origin + from, origin + to ) <= 0.10;
}

bool open_field_approach( const overmap &om, const field_access_grid &grid, point p )
{
    const tripoint_om_omt tile( p.x, p.y, 0 );
    return overmap::inbounds( tile, 1 ) && !om.overmap_special_placements.count( tile ) &&
           !om.is_atlas_road_reserved( tile ) &&
           ( grid.fields[tile_index( p )] || om.ter( tile )->get_type_id().str() == "field" ) &&
           north_america::dry_road_site( om.world(), grid.origin + p );
}

bool try_collect_road_approaches( const overmap &om, const field_access_grid &grid,
                                  bool grade_roads, point road,
                                  std::vector<std::vector<point>> &approaches )
{
    const tripoint_om_omt tile( road.x, road.y, 0 );
    const oter_id terrain = om.ter( tile );
    if( terrain->get_type_id() != oter_type_road ||
        terrain->has_flag( oter_flags::has_sidewalk ) ||
        om.overmap_special_placements.count( tile ) ||
        om.ter( tile + tripoint::above )->has_flag( oter_flags::bridge ) ||
        north_america::in_urban_footprint( grid.origin + road ) ||
        north_america::controlled_highway_at( om.world(), grid.origin + road, true ) ) {
        return false;
    }
    const std::size_t existing = terrain->get_line();
    const bool straight = om_lines::is_straight( existing ) &&
                          ( ( om_lines::has_segment( existing, om_direction::type::north ) &&
                              om_lines::has_segment( existing, om_direction::type::south ) ) ||
                            ( om_lines::has_segment( existing, om_direction::type::east ) &&
                              om_lines::has_segment( existing, om_direction::type::west ) ) );
    if( !straight ) {
        return false;
    }
    bool added = false;
    for( const om_direction::type dir : om_direction::all ) {
        if( om_lines::has_segment( existing, dir ) ) {
            continue;
        }
        const point step = om_direction::displace( dir ).raw();
        std::vector<point> approach{ road };
        for( int distance = 1; distance <= 3; ++distance ) {
            const point next = road + step * distance;
            if( !open_field_approach( om, grid, next ) ||
                !gentle_field_edge( om.world(), grid.origin, grade_roads, approach.back(), next ) ) {
                break;
            }
            approach.push_back( next );
            if( grid.fields[tile_index( next )] ) {
                approaches.push_back( std::move( approach ) );
                added = true;
                break;
            }
        }
    }
    return added;
}

std::vector<std::vector<point>> collect_field_approaches(
                                 const overmap &om, const field_access_grid &grid, bool grade_roads )
{
    std::vector<std::vector<point>> approaches;
    std::vector<point> entrances;
    for( int y = 1; y < OMAPY - 1; ++y ) {
        for( int x = 1; x < OMAPX - 1; ++x ) {
            const point road( x, y );
            const bool nearby_entrance = std::any_of( entrances.begin(), entrances.end(),
            [&]( point entry ) {
                return square_dist( road, entry ) < 18;
            } );
            if( !nearby_entrance &&
                try_collect_road_approaches( om, grid, grade_roads, road, approaches ) ) {
                entrances.push_back( road );
            }
        }
    }
    return approaches;
}

std::vector<std::size_t> build_field_access_links(
    const ccb::sim::WorldRuntime *world, const field_access_grid &grid,
    const std::vector<std::vector<point>> &approaches, bool grade_roads )
{
    constexpr int unreachable = std::numeric_limits<int>::max();
    std::vector<int> costs( OMAPX * OMAPY, unreachable );
    std::vector<int> parents( OMAPX * OMAPY, -1 );
    using candidate = std::pair<int, int>;
    std::priority_queue<candidate, std::vector<candidate>, std::greater<>> pending;
    for( const auto &approach : approaches ) {
        const int seed = tile_index( approach.back() );
        costs[seed] = 0;
        parents[seed] = -2;
        pending.emplace( 0, seed );
    }
    while( !pending.empty() ) {
        const auto [cost, current] = pending.top();
        pending.pop();
        if( cost != costs[current] ) {
            continue;
        }
        const point p = tile_pos( current );
        for( const point &step : four_cardinal_directions ) {
            const point next = p + step;
            if( !overmap::inbounds( tripoint_om_omt( next.x, next.y, 0 ), 1 ) ||
                !grid.fields[tile_index( next )] ||
                !gentle_field_edge( world, grid.origin, grade_roads, p, next ) ) {
                continue;
            }
            const int next_index = tile_index( next );
            const int next_cost = cost + grid.field_costs[next_index];
            if( next_cost < costs[next_index] ) {
                costs[next_index] = next_cost;
                parents[next_index] = current;
                pending.emplace( next_cost, next_index );
            }
        }
    }
    std::map<point, int> destinations;
    for( int i = 0; i < OMAPX * OMAPY; ++i ) {
        if( !grid.fields[i] || costs[i] == unreachable || costs[i] < 3 ) {
            continue;
        }
        const point absolute = ( grid.origin + tile_pos( i ) ).raw();
        const point block( divide_round_to_minus_infinity( absolute.x, 16 ),
                           divide_round_to_minus_infinity( absolute.y, 24 ) );
        const auto found = destinations.find( block );
        if( found == destinations.end() || costs[i] > costs[found->second] ) {
            destinations[block] = i;
        }
    }
    std::vector<std::size_t> links( OMAPX * OMAPY, 0 );
    const auto connect = [&]( point from, point to ) {
        for( const om_direction::type dir : om_direction::all ) {
            if( from + om_direction::displace( dir ).raw() == to ) {
                links[tile_index( from )] = om_lines::set_segment( links[tile_index( from )], dir );
                links[tile_index( to )] = om_lines::set_segment(
                                              links[tile_index( to )], om_direction::opposite( dir ) );
                break;
            }
        }
    };
    for( const auto &approach : approaches ) {
        for( std::size_t i = 1; i < approach.size(); ++i ) {
            connect( approach[i - 1], approach[i] );
        }
    }
    for( const auto &entry : destinations ) {
        for( int current = entry.second; parents[current] >= 0; current = parents[current] ) {
            connect( tile_pos( current ), tile_pos( parents[current] ) );
        }
    }
    return links;
}

} // namespace

void overmap::place_atlas_field_access()
{
    const oter_type_str_id farm_road( "rural_road" );
    if( !farm_road.is_valid() ) {
        return;
    }
    const field_access_grid grid = build_field_access_grid( *this, global_base_point() );
    if( !grid.has_fields ) {
        return;
    }
    const bool grade_roads = north_america::elevation_active( world() );
    const std::vector<std::vector<point>> approaches =
                                           collect_field_approaches( *this, grid, grade_roads );
    if( approaches.empty() ) {
        return;
    }
    const std::vector<std::size_t> links =
        build_field_access_links( world(), grid, approaches, grade_roads );
    for( int i = 0; i < OMAPX * OMAPY; ++i ) {
        if( links[i] == 0 ) {
            continue;
        }
        const point local = tile_pos( i );
        const tripoint_om_omt p( local.x, local.y, 0 );
        const oter_id original = ter( p );
        ter_set( p, original->get_type_id() == oter_type_road ?
                 oter_type_road->get_linear( original->get_line() | links[i] ) :
                 farm_road->get_linear( links[i] ) );
    }
}
