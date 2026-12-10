#include "domains/worldgen/north_america_transport.h"
#include "domains/worldgen/north_america_transport_internal.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <functional>
#include <limits>
#include <memory>
#include <optional>
#include <queue>
#include <set>
#include <unordered_map>
#include <utility>
#include <vector>

#include "domains/map/line.h"
#include "domains/map/map_scale_constants.h"
#include "domains/map/point.h"
#include "domains/systems/cata_path.h"
#include "domains/systems/cata_utility.h"
#include "domains/systems/coordinates.h"
#include "domains/systems/flexbuffer_json.h"
#include "domains/systems/path_info.h"
#include "domains/worldgen/north_america.h"
#include "domains/worldgen/north_america_elevation.h"
#include "sim/world/world_runtime.h"

namespace north_america
{
namespace transport_detail
{
namespace
{
std::vector<road_segment> build_contour_path( const road_segment &segment, point low, point extent,
        const std::vector<terrain> &water, const std::vector<int> &parents )
{
    const auto position = [low, extent]( int i ) {
        return low + point( i % extent.x, i / extent.x );
    };
    const int source = ( segment.begin.y - low.y ) * extent.x + ( segment.begin.x - low.x );
    const int target = ( segment.end.y - low.y ) * extent.x + ( segment.end.x - low.x );
    if( parents[target] < 0 ) {
        return { segment };
    }
    ( void )water;
    std::vector<point> path;
    for( int i = target; i != source; i = parents[i] ) {
        path.push_back( position( i ) );
    }
    path.push_back( segment.begin );
    std::reverse( path.begin(), path.end() );
    std::vector<road_segment> result;
    point direction;
    for( std::size_t i = 1; i < path.size(); ++i ) {
        const point step = path[i] - path[i - 1];
        if( !result.empty() && step == direction ) {
            result.back().end = path[i];
        } else {
            result.push_back( { path[i - 1], path[i], segment.lanes } );
            direction = step;
        }
    }
    return result;
}

std::vector<road_segment> contour_road_section( const ccb::sim::WorldRuntime *const world,
        const road_segment &segment )
{
    const point low = segment.min() - point( terrain_route_margin, terrain_route_margin );
    const point extent = segment.max() - low +
                         point( terrain_route_margin + 1, terrain_route_margin + 1 );
    const auto index = [low, extent]( point p ) {
        const point local = p - low;
        return local.y * extent.x + local.x;
    };
    constexpr double preferred_grade = 0.08;
    point previous = segment.begin;
    bool steep = false;
    for( const point &p : line_to( segment.begin, segment.end ) ) {
        steep |= road_edge_grade( world, point_abs_omt( previous ), point_abs_omt( p ) ) >
                 preferred_grade;
        previous = p;
    }
    if( !steep ) {
        return { segment };
    }
    const auto water = raster( point_abs_omt( low ), extent.x, extent.y );
    previous = segment.begin;
    for( const point &p : line_to( segment.begin, segment.end ) ) {
        if( water[index( p )] != terrain::land || water[index( previous )] != terrain::land ) {
            return { segment };
        }
        previous = p;
    }
    const int size = extent.x * extent.y;
    std::vector<double> costs( size, std::numeric_limits<double>::max() );
    std::vector<int> parents( size, -1 );
    using candidate = std::pair<double, int>;
    std::priority_queue<candidate, std::vector<candidate>, std::greater<>> pending;
    const int source = index( segment.begin );
    const int target = index( segment.end );
    costs[source] = 0.0;
    pending.emplace( manhattan_dist( segment.begin, segment.end ), source );
    const auto position = [low, extent]( int i ) {
        return low + point( i % extent.x, i / extent.x );
    };
    int expanded = 0;
    while( !pending.empty() ) {
        const auto [priority, current] = pending.top();
        pending.pop();
        const point p = position( current );
        if( priority > costs[current] + manhattan_dist( p, segment.end ) ) {
            continue;
        }
        if( current == target ) {
            break;
        }
        if( ++expanded > 512 ) {
            return { segment };
        }
        for( const point &step : four_cardinal_directions ) {
            const point next = p + step;
            const point local = next - low;
            if( local.x < 0 || local.y < 0 || local.x >= extent.x || local.y >= extent.y ) {
                continue;
            }
            const int next_index = index( next );
            if( water[next_index] != terrain::land ) {
                continue;
            }
            const double grade = road_edge_grade( world, point_abs_omt( p ), point_abs_omt( next ) );
            const double excess = std::max( 0.0, grade / preferred_grade - 1.0 );
            const double cost = costs[current] + 1.0 + 4.0 * excess * excess +
                                80.0 * std::max( 0.0, grade - 0.12 );
            if( cost < costs[next_index] ) {
                costs[next_index] = cost;
                parents[next_index] = current;
                pending.emplace( cost + manhattan_dist( next, segment.end ), next_index );
            }
        }
    }
    return build_contour_path( segment, low, extent, water, parents );
}

std::shared_ptr<const std::vector<road_segment>> contour_road(
            const ccb::sim::WorldRuntime *const world, std::size_t id, int section,
            const road_segment &segment )
{
    TransportWorldCache *const cache_owner = get_transport_cache( world );
    const tripoint key( static_cast<int>( id ), section, 0 );
    if( cache_owner != nullptr ) {
        if( auto cached = cache_owner->contour_roads.get( key, {} ) ) {
            return cached;
        }
    }
    auto computed = std::make_shared<const std::vector<road_segment>>(
                        contour_road_section( world, segment ) );
    if( cache_owner != nullptr ) {
        cache_owner->contour_roads.insert( 16384, key, computed );
    }
    return computed;
}

void visit_road_indices( point search_from, point search_to,
                         const std::function<void( std::size_t )> &visit )
{
    const transport_atlas &atlas = get_transport_atlas();
    const point lo = divide_xy_round_to_minus_infinity( search_from, bucket_width );
    const point hi = divide_xy_round_to_minus_infinity( search_to, bucket_width );
    if( ( hi.x - lo.x + 1 ) * ( hi.y - lo.y + 1 ) > 256 ) {
        for( std::size_t id = 0; id < atlas.segments.size(); ++id ) {
            visit( id );
        }
        return;
    }
    std::vector<std::size_t> relevant;
    for( int y = lo.y; y <= hi.y; ++y ) {
        for( int x = lo.x; x <= hi.x; ++x ) {
            const auto bucket = atlas.buckets.find( point( x, y ) );
            if( bucket != atlas.buckets.end() ) {
                relevant.insert( relevant.end(), bucket->second.begin(), bucket->second.end() );
            }
        }
    }
    std::sort( relevant.begin(), relevant.end() );
    relevant.erase( std::unique( relevant.begin(), relevant.end() ), relevant.end() );
    for( std::size_t index : relevant ) {
        visit( index );
    }
}

void visit_contoured_segment( const ccb::sim::WorldRuntime *const world, std::size_t id,
                              const road_segment &segment, point search_from, point search_to,
                              point from, point to,
                              const std::function<void( const road_segment & )> &visit )
{
    const auto intersects = [&from, &to]( const road_segment & s ) {
        return s.min().x <= to.x && s.min().y <= to.y && s.max().x >= from.x && s.max().y >= from.y;
    };
    if( segment.min().x > search_to.x || segment.min().y > search_to.y ||
        segment.max().x < search_from.x || segment.max().y < search_from.y ) {
        return;
    }
    const point delta = segment.end - segment.begin;
    double first = 0.0;
    double last = 1.0;
    for( int axis = 0; axis < 2; ++axis ) {
        const int start = axis == 0 ? segment.begin.x : segment.begin.y;
        const int step = axis == 0 ? delta.x : delta.y;
        const int low = axis == 0 ? search_from.x : search_from.y;
        const int high = axis == 0 ? search_to.x : search_to.y;
        if( step == 0 ) {
            if( start < low || start > high ) {
                return;
            }
        } else {
            const double a = static_cast<double>( low - start ) / step;
            const double b = static_cast<double>( high - start ) / step;
            first = std::max( first, std::min( a, b ) );
            last = std::min( last, std::max( a, b ) );
        }
    }
    if( first > last ) {
        return;
    }
    const int sections = std::max( 1, ( std::max( std::abs( delta.x ), std::abs( delta.y ) ) + 31 ) / 32 );
    const int begin = std::max( 0, static_cast<int>( std::floor( first * sections ) ) - 1 );
    const int end = std::min( sections - 1, static_cast<int>( std::floor( last * sections ) ) + 1 );
    const auto at = [&]( int i ) {
        const double fraction = static_cast<double>( i ) / sections;
        return segment.begin + point( std::lround( delta.x * fraction ),
                                      std::lround( delta.y * fraction ) );
    };
    for( int i = begin; i <= end; ++i ) {
        const road_segment section{ at( i ), at( i + 1 ), segment.lanes };
        for( const road_segment &part : *contour_road( world, id, i, section ) ) {
            if( intersects( part ) ) {
                visit( part );
            }
        }
    }
}
} // namespace

highway_route_index::highway_route_index( const std::vector<wide_route> &routes, point low,
        point high, int radius ) : low_( low ), high_( high )
{
    strokes.reserve( routes.size() );
    for( std::size_t i = 0; i < routes.size(); ++i ) {
        const wide_route &route = routes[i];
        const highway_stroke stroke = make_highway_stroke( route );
        strokes.push_back( stroke );
        const int padding = stroke.half_width + radius + 1;
        const point first( std::max( low.x, std::min( route.begin.x, route.end.x ) - padding ),
                           std::max( low.y, std::min( route.begin.y, route.end.y ) - padding ) );
        const point last( std::min( high.x, std::max( route.begin.x, route.end.x ) + padding ),
                          std::min( high.y, std::max( route.begin.y, route.end.y ) + padding ) );
        if( first.x > last.x || first.y > last.y ) {
            continue;
        }
        const point from = divide_xy_round_to_minus_infinity( first, cell_size );
        const point to = divide_xy_round_to_minus_infinity( last, cell_size );
        for( int y = from.y; y <= to.y; ++y ) {
            for( int x = from.x; x <= to.x; ++x ) {
                const point offset = point( x, y ) * cell_size +
                                     point( cell_size / 2, cell_size / 2 ) - route.begin;
                if( highway_distance( stroke, offset.x, offset.y ) <=
                    padding + std::hypot( cell_size / 2, cell_size / 2 ) ) {
                    cells_[point( x, y )].push_back( i );
                }
            }
        }
    }
}

const std::vector<std::size_t> &highway_route_index::nearby_routes( point position ) const
{
    static const std::vector<std::size_t> empty;
    const auto found = cells_.find( divide_xy_round_to_minus_infinity( position, cell_size ) );
    return found == cells_.end() ? empty : found->second;
}

std::set<std::size_t> highway_route_index::crossing_candidates( const wide_route &route,
        const highway_stroke &stroke ) const
{
    std::set<std::size_t> result;
    const auto segment = clip_highway_stroke( route, stroke, low_, high_ );
    if( !segment ) {
        return result;
    }
    const point first = divide_xy_round_to_minus_infinity( segment->first, cell_size );
    const point last = divide_xy_round_to_minus_infinity( segment->second, cell_size );
    const auto collect = [this, &result]( point cell ) {
        for( int y = -2; y <= 2; ++y ) {
            for( int x = -2; x <= 2; ++x ) {
                if( const auto found = cells_.find( cell + point( x, y ) ); found != cells_.end() ) {
                    result.insert( found->second.begin(), found->second.end() );
                }
            }
        }
    };
    collect( first );
    for( const point &cell : line_to( first, last ) ) {
        collect( cell );
    }
    return result;
}

void transport_atlas::add_segment( const road_segment &segment )
{
    const std::size_t id = segments.size();
    const point lo = divide_xy_round_to_minus_infinity( segment.min(), bucket_width );
    const point hi = divide_xy_round_to_minus_infinity( segment.max(), bucket_width );
    for( int y = lo.y; y <= hi.y; ++y ) {
        for( int x = lo.x; x <= hi.x; ++x ) {
            buckets[point( x, y )].push_back( id );
        }
    }
    endpoint_segments[segment.begin].push_back( id );
    if( segment.end != segment.begin ) {
        endpoint_segments[segment.end].push_back( id );
    }
    segments.push_back( segment );
}

namespace
{
std::optional<std::pair<point, unsigned>> find_highway_gap_target(
    const transport_atlas &atlas, const point &endpoint, const road_segment &source,
    const int max_gap )
{
    const point outward = endpoint - ( source.begin == endpoint ? source.end : source.begin );
    const double source_length = std::hypot( outward.x, outward.y );
    const point lo = divide_xy_round_to_minus_infinity(
                         endpoint - point( max_gap, max_gap ), bucket_width );
    const point hi = divide_xy_round_to_minus_infinity(
                         endpoint + point( max_gap, max_gap ), bucket_width );
    std::optional<point> destination;
    double nearest = max_gap;
    unsigned lanes = 0;
    for( int y = lo.y; y <= hi.y; ++y ) {
        for( int x = lo.x; x <= hi.x; ++x ) {
            const auto bucket = atlas.buckets.find( point( x, y ) );
            if( bucket == atlas.buckets.end() ) {
                continue;
            }
            for( const std::size_t id : bucket->second ) {
                const road_segment &other = atlas.segments[id];
                if( other.lanes < 4 ) {
                    continue;
                }
                for( const point &target : { other.begin, other.end } ) {
                    const point gap = target - endpoint;
                    const double distance = std::hypot( gap.x, gap.y );
                    if( distance == 0 || distance > nearest ||
                        ( destination && distance == nearest && *destination < target ) ||
                        gap.x * outward.x + gap.y * outward.y <
                        0.95 * distance * source_length ) {
                        continue;
                    }
                    const point onward = ( other.begin == target ? other.end : other.begin ) - target;
                    if( gap.x * onward.x + gap.y * onward.y <
                        0.9 * distance * std::hypot( onward.x, onward.y ) ) {
                        continue;
                    }
                    const unsigned joined_lanes = std::min( source.lanes, other.lanes );
                    lanes = destination && *destination == target ?
                            std::max( lanes, joined_lanes ) : joined_lanes;
                    destination = target;
                    nearest = distance;
                }
            }
        }
    }
    if( !destination ) {
        return std::nullopt;
    }
    return std::make_pair( *destination, lanes );
}
} // namespace

void transport_atlas::join_highway_gaps()
{
    // Natural Earth's generalized junctions can stop a freeway short of its continuation.
    constexpr int max_gap = 16;
    std::map<std::pair<point, point>, unsigned> links;
    for( const auto &[endpoint, incident] : endpoint_segments ) {
        if( incident.size() != 1 ) {
            continue;
        }
        const road_segment &source = segments[incident.front()];
        if( source.lanes < 4 ) {
            continue;
        }
        if( const std::optional<std::pair<point, unsigned>> match =
                find_highway_gap_target( *this, endpoint, source, max_gap ) ) {
            const std::pair<point, point> endpoints = std::minmax( endpoint, match->first );
            links[endpoints] = std::max( links[endpoints], match->second );
        }
    }
    // Index repairs only after selecting them, so loading order cannot affect the result.
    for( const auto &[endpoints, lanes] : links ) {
        add_segment( { endpoints.first, endpoints.second, lanes } );
    }
}

transport_atlas::transport_atlas()
{
    const auto load_segments = [this]( const JsonValue & value ) {
        for( const JsonValue row : value.get_array() ) {
            const JsonArray entry = row.get_array();
            const road_segment segment{ { entry.get_int( 1 ), entry.get_int( 2 ) },
                { entry.get_int( 3 ), entry.get_int( 4 ) },
                static_cast<unsigned>( entry.get_int( 0 ) )
            };
            add_segment( segment );
        }
    };
    const cata_path raw = PATH_INFO::datadir_path() / "raw";
    read_from_file_json( raw / "north_america.transport", load_segments );
    read_from_file_json( raw / "north_america_nyc.transport", load_segments );
    join_highway_gaps();
}

const transport_atlas &get_transport_atlas()
{
    static const transport_atlas atlas;
    return atlas;
}

void visit_roads( const ccb::sim::WorldRuntime *const world, point from, point to,
                  const std::function<void( const road_segment & )> &visit,
                  unsigned minimum_lanes, bool refine )
{
    const transport_atlas &atlas = get_transport_atlas();
    const bool contours = refine && elevation_active( world ) &&
                          to.x - from.x <= 512 && to.y - from.y <= 512;
    const point margin( terrain_route_margin, terrain_route_margin );
    const point search_from = contours ? from - margin : from;
    const point search_to = contours ? to + margin : to;
    visit_road_indices( search_from, search_to, [&]( std::size_t id ) {
        const road_segment &segment = atlas.segments[id];
        if( segment.lanes < minimum_lanes ) {
            return;
        }
        if( contours && segment.lanes < 4 ) {
            visit_contoured_segment( world, id, segment, search_from, search_to, from, to, visit );
        } else if( segment.min().x <= to.x && segment.min().y <= to.y &&
                   segment.max().x >= from.x && segment.max().y >= from.y ) {
            visit( segment );
        }
    } );
}

void visit_all_roads( const std::function<void( const road_segment & )> &visit )
{
    const transport_atlas &atlas = get_transport_atlas();
    for( const road_segment &segment : atlas.segments ) {
        visit( segment );
    }
}

} // namespace transport_detail
} // namespace north_america
