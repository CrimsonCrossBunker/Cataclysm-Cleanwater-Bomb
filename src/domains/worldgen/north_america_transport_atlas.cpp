#include "domains/worldgen/north_america_transport.h"
#include "domains/worldgen/north_america_transport_internal.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <functional>
#include <map>
#include <optional>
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

namespace north_america
{
namespace transport_detail
{
namespace
{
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
                for( const point &target : {
                         other.begin, other.end
                     } ) {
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

wide_route mapped_route_from_segment( const road_segment &road )
{
    const point offset = point( SEEX, SEEY ) +
                         ( road.lanes >= 4 ? highway_alignment( road ) : point::zero );
    return wide_route{ road.begin *road_span + offset, road.end *road_span + offset,
                       road.lanes, road.lanes >= 4, road.lanes < 4 ? 8 : 0 };
}

void visit_roads( point from, point to,
                  const std::function<void( const road_segment & )> &visit,
                  unsigned minimum_lanes )
{
    const transport_atlas &atlas = get_transport_atlas();
    visit_road_indices( from, to, [&]( std::size_t id ) {
        const road_segment &segment = atlas.segments[id];
        const point low = segment.min();
        const point high = segment.max();
        if( segment.lanes >= minimum_lanes && low.x <= to.x && low.y <= to.y &&
            high.x >= from.x && high.y >= from.y ) {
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
