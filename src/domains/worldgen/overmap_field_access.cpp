#include "domains/worldgen/overmap_internal.h"

#include <algorithm>
#include <cstddef>
#include <functional>
#include <limits>
#include <map>
#include <queue>
#include <string>
#include <utility>
#include <vector>

#include "domains/map/line.h"
#include "domains/map/point.h"
#include "domains/worldgen/north_america.h"
#include "domains/worldgen/north_america_ecology.h"
#include "domains/worldgen/north_america_elevation.h"
#include "domains/worldgen/north_america_transport.h"

static const oter_type_str_id oter_type_road( "road" );

namespace
{

int omt_index( point p )
{
    return p.y * OMAPX + p.x;
}

point omt_position( int i )
{
    return point( i % OMAPX, i / OMAPX );
}

bool collect_farm_access_fields( const overmap &om,
                                 const std::unordered_map<tripoint_om_omt, overmap_special_id> &placements,
                                 point_abs_omt origin, std::vector<bool> &fields,
                                 std::vector<int> &field_costs )
{
    bool any_field = false;
    for( int y = 0; y < OMAPY; ++y ) {
        for( int x = 0; x < OMAPX; ++x ) {
            const tripoint_om_omt p( x, y, 0 );
            const int idx = omt_index( p.xy().raw() );
            const std::string &id = om.ter( p )->get_type_id().str();
            const bool is_field = !placements.count( p ) &&
                                  !om.is_atlas_road_reserved( p ) &&
                                  ( id.compare( 0, 8, "farmland" ) == 0 ||
                                    id.compare( 0, 8, "hayfield" ) == 0 ) &&
                                  north_america::dry_road_site( om.world(), origin + p.xy().raw() );
            fields[idx] = is_field;
            if( is_field ) {
                any_field = true;
                if( north_america::farm_boundary_at( origin + p.xy().raw() ) ) {
                    field_costs[idx] = 1;
                }
            }
        }
    }
    return any_field;
}

std::vector<std::vector<point>> collect_field_access_approaches(
                                 const overmap &om,
                                 const std::unordered_map<tripoint_om_omt, overmap_special_id> &placements,
                                 point_abs_omt origin, const std::vector<bool> &fields,
                                 const std::function<bool( point, point )> &gentle_edge )
{
    const auto open_approach = [&]( point p ) {
        const tripoint_om_omt tile( p.x, p.y, 0 );
        return overmap::inbounds( tile, 1 ) && !placements.count( tile ) &&
               !om.is_atlas_road_reserved( tile ) &&
               ( fields[omt_index( p )] || om.ter( tile )->get_type_id().str() == "field" ) &&
               north_america::dry_road_site( om.world(), origin + p );
    };
    std::vector<std::vector<point>> approaches;
    std::vector<point> entrances;
    for( int y = 1; y < OMAPY - 1; ++y ) {
        for( int x = 1; x < OMAPX - 1; ++x ) {
            const point road( x, y );
            const tripoint_om_omt tile( x, y, 0 );
            const oter_id terrain = om.ter( tile );
            if( terrain->get_type_id() != oter_type_road ||
                terrain->has_flag( oter_flags::has_sidewalk ) ||
                placements.count( tile ) ||
                om.ter( tile + tripoint::above )->has_flag( oter_flags::bridge ) ||
                north_america::in_urban_footprint( origin + road ) ||
                om.cached_controlled_highway( origin + road, true ) ) {
                continue;
            }
            const bool nearby_entrance = std::any_of( entrances.begin(), entrances.end(),
            [&]( point entry ) {
                return square_dist( road, entry ) < 32;
            } );
            if( nearby_entrance ) {
                continue;
            }
            const std::size_t existing = terrain->get_line();
            const bool straight = om_lines::is_straight( existing ) &&
                                  ( ( om_lines::has_segment( existing, om_direction::type::north ) &&
                                      om_lines::has_segment( existing, om_direction::type::south ) ) ||
                                    ( om_lines::has_segment( existing, om_direction::type::east ) &&
                                      om_lines::has_segment( existing, om_direction::type::west ) ) );
            if( !straight ) {
                continue;
            }
            for( const om_direction::type dir : om_direction::all ) {
                if( om_lines::has_segment( existing, dir ) ) {
                    continue;
                }
                const point step = om_direction::displace( dir ).raw();
                std::vector<point> approach{ road };
                for( int distance = 1; distance <= 3; ++distance ) {
                    const point next = road + step * distance;
                    if( !open_approach( next ) || !gentle_edge( approach.back(), next ) ) {
                        break;
                    }
                    approach.push_back( next );
                    if( fields[omt_index( next )] ) {
                        approaches.push_back( approach );
                        break;
                    }
                }
            }
            if( !approaches.empty() && approaches.back().front() == road ) {
                entrances.push_back( road );
            }
        }
    }
    return approaches;
}

void route_farm_access_lanes( const std::vector<bool> &fields,
                              const std::vector<int> &field_costs,
                              const std::vector<std::vector<point>> &approaches,
                              point_abs_omt origin,
                              const std::function<bool( point, point )> &gentle_edge,
                              std::vector<std::size_t> &links )
{
    constexpr int unreachable = std::numeric_limits<int>::max();
    std::vector<int> costs( OMAPX * OMAPY, unreachable );
    std::vector<int> parents( OMAPX * OMAPY, -1 );
    using candidate = std::pair<int, int>;
    std::priority_queue<candidate, std::vector<candidate>, std::greater<>> pending;
    constexpr int max_route_cost = 42;
    constexpr int min_route_cost = 10;
    constexpr std::size_t max_targets = 20;
    for( std::size_t idx = 0; idx < approaches.size(); ++idx ) {
        const int seed = omt_index( approaches[idx].back() );
        costs[seed] = 0;
        parents[seed] = -2 - static_cast<int>( idx );
        pending.emplace( 0, seed );
    }
    while( !pending.empty() ) {
        const auto [cost, current] = pending.top();
        pending.pop();
        if( cost != costs[current] || cost >= max_route_cost ) {
            continue;
        }
        const point p = omt_position( current );
        for( const point &step : four_cardinal_directions ) {
            const point next = p + step;
            if( !overmap::inbounds( tripoint_om_omt( next.x, next.y, 0 ), 1 ) ||
                !fields[omt_index( next )] || !gentle_edge( p, next ) ) {
                continue;
            }
            const int next_index = omt_index( next );
            const int next_cost = cost + field_costs[next_index];
            if( next_cost <= max_route_cost && next_cost < costs[next_index] ) {
                costs[next_index] = next_cost;
                parents[next_index] = current;
                pending.emplace( next_cost, next_index );
            }
        }
    }
    std::map<point, std::pair<int, int>> destinations;
    for( int i = 0; i < OMAPX * OMAPY; ++i ) {
        if( !fields[i] || costs[i] == unreachable || costs[i] < min_route_cost ) {
            continue;
        }
        const point absolute = ( origin + omt_position( i ) ).raw();
        const point block( divide_round_to_minus_infinity( absolute.x, 36 ),
                           divide_round_to_minus_infinity( absolute.y, 36 ) );
        const int score = ( field_costs[i] == 1 ? 1000 : 0 ) + costs[i];
        const auto found = destinations.find( block );
        if( found == destinations.end() || score > found->second.first ) {
            destinations[block] = { score, i };
        }
    }
    std::vector<std::pair<int, int>> chosen;
    chosen.reserve( destinations.size() );
    for( const auto &[block, entry] : destinations ) {
        chosen.emplace_back( costs[entry.second], entry.second );
    }
    std::sort( chosen.begin(), chosen.end(),
    []( const std::pair<int, int> &lhs, const std::pair<int, int> &rhs ) {
        return lhs.first > rhs.first;
    } );
    if( chosen.size() > max_targets ) {
        chosen.resize( max_targets );
    }
    const auto connect = [&]( point from, point to ) {
        for( const om_direction::type dir : om_direction::all ) {
            if( from + om_direction::displace( dir ).raw() == to ) {
                links[omt_index( from )] = om_lines::set_segment( links[omt_index( from )], dir );
                links[omt_index( to )] = om_lines::set_segment( links[omt_index( to )],
                                         om_direction::opposite( dir ) );
                break;
            }
        }
    };
    std::vector<bool> used_approach( approaches.size(), false );
    for( const auto &[score, target] : chosen ) {
        int current = target;
        for( ; parents[current] >= 0; current = parents[current] ) {
            connect( omt_position( current ), omt_position( parents[current] ) );
        }
        if( parents[current] <= -2 ) {
            used_approach[static_cast<std::size_t>( -2 - parents[current] )] = true;
        }
    }
    for( std::size_t idx = 0; idx < approaches.size(); ++idx ) {
        if( !used_approach[idx] ) {
            continue;
        }
        for( std::size_t i = 1; i < approaches[idx].size(); ++i ) {
            connect( approaches[idx][i - 1], approaches[idx][i] );
        }
    }
}

} // namespace

bool overmap::is_atlas_road_reserved( const tripoint_om_omt &p ) const
{
    return p.z() == 0 && inbounds( p ) && !atlas_road_reservations.empty() &&
           atlas_road_reservations[p.y() * OMAPX + p.x()];
}

void overmap::place_atlas_field_access()
{
    const oter_type_str_id farm_road( "rural_road" );
    if( !farm_road.is_valid() ) {
        return;
    }
    const point_abs_omt origin = global_base_point();
    std::vector<bool> fields( OMAPX * OMAPY, false );
    std::vector<int> field_costs( OMAPX * OMAPY, 5 );
    if( !collect_farm_access_fields( *this, overmap_special_placements, origin,
                                     fields, field_costs ) ) {
        return;
    }
    const bool grade_roads = north_america::elevation_active( world() );
    const auto gentle_edge = [&]( point from, point to ) {
        return !grade_roads ||
               cached_cardinal_edge_grade( point_om_omt( from ), point_om_omt( to ) ) <= 0.10;
    };
    const std::vector<std::vector<point>> approaches = collect_field_access_approaches(
                                           *this, overmap_special_placements, origin, fields, gentle_edge );
    if( approaches.empty() ) {
        return;
    }
    std::vector<std::size_t> links( OMAPX * OMAPY, 0 );
    route_farm_access_lanes( fields, field_costs, approaches, origin, gentle_edge, links );
    for( int i = 0; i < OMAPX * OMAPY; ++i ) {
        if( links[i] == 0 ) {
            continue;
        }
        const point local = omt_position( i );
        const tripoint_om_omt p( local.x, local.y, 0 );
        const oter_id original = ter( p );
        ter_set( p, original->get_type_id() == oter_type_road ?
                 oter_type_road->get_linear( original->get_line() | links[i] ) :
                 farm_road->get_linear( links[i] ) );
    }
}
