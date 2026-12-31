#include "domains/worldgen/north_america_transport.h"
#include "domains/worldgen/north_america_transport_internal.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <functional>
#include <limits>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <system_error>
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
#include "domains/systems/native_file_path.h"
#include "domains/systems/path_info.h"
#include "domains/worldgen/north_america.h"
#include "domains/worldgen/omdata.h"

namespace north_america
{
namespace transport_detail
{
namespace
{
void visit_atlas_indices( const transport_atlas &atlas, point search_from, point search_to,
                          const std::function<void( std::size_t )> &visit )
{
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

void visit_road_indices( point search_from, point search_to,
                         const std::function<void( std::size_t )> &visit )
{
    visit_atlas_indices( get_transport_atlas(), search_from, search_to, visit );
}

void link_cardinal_edge( std::vector<std::size_t> &grid, point first, int width, int height,
                         point u, point v )
{
    const point d = v - u;
    om_direction::type dir = om_direction::type::invalid;
    if( d.x == 0 && d.y == -1 ) {
        dir = om_direction::type::north;
    } else if( d.x == 1 && d.y == 0 ) {
        dir = om_direction::type::east;
    } else if( d.x == 0 && d.y == 1 ) {
        dir = om_direction::type::south;
    } else if( d.x == -1 && d.y == 0 ) {
        dir = om_direction::type::west;
    } else {
        return;
    }
    const point lu = u - first;
    const point lv = v - first;
    if( lu.x >= 0 && lu.y >= 0 && lu.x < width && lu.y < height ) {
        std::size_t &cell = grid[static_cast<std::size_t>( lu.y ) * width + lu.x];
        cell = om_lines::set_segment( cell, dir );
    }
    if( lv.x >= 0 && lv.y >= 0 && lv.x < width && lv.y < height ) {
        std::size_t &cell = grid[static_cast<std::size_t>( lv.y ) * width + lv.x];
        cell = om_lines::set_segment( cell, om_direction::opposite( dir ) );
    }
}
} // namespace

void highway_route_index::insert_route( const wide_route &route, const highway_stroke &stroke,
                                        std::size_t idx )
{
    if( cols_ <= 0 || rows_ <= 0 ) {
        return;
    }
    const int padding = stroke.half_width + radius_ + 1;
    const point first( std::max( low_.x, std::min( route.begin.x, route.end.x ) - padding ),
                       std::max( low_.y, std::min( route.begin.y, route.end.y ) - padding ) );
    const point last( std::min( high_.x, std::max( route.begin.x, route.end.x ) + padding ),
                      std::min( high_.y, std::max( route.begin.y, route.end.y ) + padding ) );
    if( first.x > last.x || first.y > last.y ) {
        return;
    }
    const point from = divide_xy_round_to_minus_infinity( first, cell_size );
    const point to = divide_xy_round_to_minus_infinity( last, cell_size );
    const double cell_diag = std::hypot( cell_size / 2, cell_size / 2 );
    const double max_dist = padding + cell_diag;
    const double max_dist_sq = max_dist * max_dist + 1e-6;
    const int gy_lo = std::max( 0, from.y - grid_origin_.y );
    const int gy_hi = std::min( rows_ - 1, to.y - grid_origin_.y );
    const int gx_lo = std::max( 0, from.x - grid_origin_.x );
    const int gx_hi = std::min( cols_ - 1, to.x - grid_origin_.x );
    for( int gy = gy_lo; gy <= gy_hi; ++gy ) {
        const int y = gy + grid_origin_.y;
        for( int gx = gx_lo; gx <= gx_hi; ++gx ) {
            const int x = gx + grid_origin_.x;
            const point offset = point( x, y ) * cell_size +
                                 point( cell_size / 2, cell_size / 2 ) - route.begin;
            const double along = std::clamp( offset.x * stroke.east + offset.y * stroke.south,
                                             0.0, stroke.length );
            const double dx = offset.x - stroke.east * along;
            const double dy = offset.y - stroke.south * along;
            if( dx * dx + dy * dy <= max_dist_sq ) {
                cells_[static_cast<std::size_t>( gy ) * cols_ + gx].push_back( idx );
            }
        }
    }
}

highway_route_index::highway_route_index( const std::vector<wide_route> &routes, point low,
        point high, int radius ) : low_( low ), high_( high ), radius_( radius )
{
    strokes.reserve( routes.size() );
    if( low_.x <= high_.x && low_.y <= high_.y ) {
        grid_origin_ = divide_xy_round_to_minus_infinity( low_, cell_size );
        const point grid_end = divide_xy_round_to_minus_infinity( high_, cell_size );
        cols_ = grid_end.x - grid_origin_.x + 1;
        rows_ = grid_end.y - grid_origin_.y + 1;
        cells_.resize( static_cast<std::size_t>( cols_ ) * rows_ );
    }
    append_routes( routes, 0 );
}

void highway_route_index::append_routes( const std::vector<wide_route> &routes,
        std::size_t first_idx )
{
    if( first_idx >= routes.size() ) {
        return;
    }
    strokes.reserve( routes.size() );
    for( std::size_t i = first_idx; i < routes.size(); ++i ) {
        const highway_stroke stroke = make_highway_stroke( routes[i] );
        strokes.push_back( stroke );
        insert_route( routes[i], stroke, i );
    }
}

const std::vector<std::size_t> &highway_route_index::nearby_routes( point position ) const
{
    static const std::vector<std::size_t> empty;
    const point cell = divide_xy_round_to_minus_infinity( position, cell_size ) - grid_origin_;
    if( cell.x < 0 || cell.x >= cols_ || cell.y < 0 || cell.y >= rows_ ) {
        return empty;
    }
    return cells_[static_cast<std::size_t>( cell.y ) * cols_ + cell.x];
}

void highway_route_index::fill_crossing_candidates( const wide_route &route,
        const highway_stroke &stroke, crossing_scratch &scratch, bool sort_output ) const
{
    scratch.candidates.clear();
    const auto segment = clip_highway_stroke( route, stroke, low_, high_ );
    if( !segment || cols_ <= 0 || rows_ <= 0 || strokes.empty() ) {
        return;
    }
    const std::size_t cell_count = static_cast<std::size_t>( cols_ ) * rows_;
    if( scratch.visited_cell.size() != cell_count ) {
        scratch.visited_cell.assign( cell_count, 0 );
    }
    if( scratch.seen_route.size() < strokes.size() ) {
        scratch.seen_route.resize( strokes.size(), 0 );
    }
    if( ++scratch.stamp == 0 ) {
        std::fill( scratch.visited_cell.begin(), scratch.visited_cell.end(), 0 );
        std::fill( scratch.seen_route.begin(), scratch.seen_route.end(), 0 );
        scratch.stamp = 1;
    }
    const std::uint32_t stamp = scratch.stamp;
    const auto collect = [this, &scratch, stamp]( point cell ) {
        const int y0 = std::max( 0, cell.y - 2 - grid_origin_.y );
        const int y1 = std::min( rows_ - 1, cell.y + 2 - grid_origin_.y );
        const int x0 = std::max( 0, cell.x - 2 - grid_origin_.x );
        const int x1 = std::min( cols_ - 1, cell.x + 2 - grid_origin_.x );
        for( int gy = y0; gy <= y1; ++gy ) {
            const std::size_t row_off = static_cast<std::size_t>( gy ) * cols_;
            for( int gx = x0; gx <= x1; ++gx ) {
                const std::size_t cidx = row_off + gx;
                if( scratch.visited_cell[cidx] == stamp ) {
                    continue;
                }
                scratch.visited_cell[cidx] = stamp;
                for( const std::size_t idx : cells_[cidx] ) {
                    if( scratch.seen_route[idx] != stamp ) {
                        scratch.seen_route[idx] = stamp;
                        scratch.candidates.push_back( idx );
                    }
                }
            }
        }
    };
    const point first = divide_xy_round_to_minus_infinity( segment->first, cell_size );
    const point last = divide_xy_round_to_minus_infinity( segment->second, cell_size );
    collect( first );
    for( const point &cell : line_to( first, last ) ) {
        collect( cell );
    }
    if( sort_output ) {
        std::sort( scratch.candidates.begin(), scratch.candidates.end() );
    }
}

std::vector<std::size_t> highway_route_index::crossing_candidates( const wide_route &route,
        const highway_stroke &stroke ) const
{
    crossing_scratch scratch;
    fill_crossing_candidates( route, stroke, scratch );
    return scratch.candidates;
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

namespace
{

void skip_ascii_ws( const char *&p, const char *const end )
{
    while( p < end && ( *p == ' ' || *p == '\t' || *p == '\r' || *p == '\n' ) ) {
        ++p;
    }
}

bool parse_signed_int( const char *&p, const char *const end, int &out )
{
    skip_ascii_ws( p, end );
    if( p >= end ) {
        return false;
    }
    bool neg = false;
    if( *p == '-' ) {
        neg = true;
        ++p;
    }
    if( p >= end || *p < '0' || *p > '9' ) {
        return false;
    }
    if( *p == '0' && p + 1 < end && p[1] >= '0' && p[1] <= '9' ) {
        // RFC 8259 forbids leading zeros such as 00 or -01; fall back to JSON parser.
        return false;
    }
    std::uint64_t mag = 0;
    const std::uint64_t neg_limit =
        static_cast<std::uint64_t>( std::numeric_limits<int>::max() ) + 1ULL;
    const std::uint64_t limit = neg
                                ? neg_limit
                                : static_cast<std::uint64_t>( std::numeric_limits<int>::max() );
    while( p < end && *p >= '0' && *p <= '9' ) {
        const std::uint64_t digit = static_cast<std::uint64_t>( *p - '0' );
        if( mag > ( limit - digit ) / 10ULL ) {
            return false;
        }
        mag = mag * 10ULL + digit;
        ++p;
    }
    if( neg ) {
        out = mag == neg_limit ? std::numeric_limits<int>::min() : -static_cast<int>( mag );
    } else {
        out = static_cast<int>( mag );
    }
    return true;
}

} // namespace

bool load_transport_segments_fast( const cata_path &path, transport_atlas &atlas )
{
    std::ifstream input( native_file_path( path.get_unrelative_path() ),
                         std::ios::binary | std::ios::ate );
    if( !input ) {
        return false;
    }
    const std::streamoff fsize = input.tellg();
    if( fsize <= 0 ) {
        return false;
    }
    std::string buf( static_cast<std::size_t>( fsize ), '\0' );
    input.seekg( 0 );
    if( !input.read( buf.data(), fsize ) ) {
        return false;
    }

    const char *p = buf.data();
    const char *const end = p + buf.size();
    skip_ascii_ws( p, end );
    if( p >= end || *p != '[' ) {
        return false;
    }
    ++p;
    skip_ascii_ws( p, end );

    std::vector<road_segment> parsed;
    parsed.reserve( buf.size() / 36 );
    while( p < end && *p != ']' ) {
        if( *p != '[' ) {
            return false;
        }
        ++p;
        std::array<int, 5> vals{};
        for( std::size_t i = 0; i < vals.size(); ++i ) {
            if( !parse_signed_int( p, end, vals[i] ) ) {
                return false;
            }
            skip_ascii_ws( p, end );
            const char expected_sep = ( i + 1 < vals.size() ) ? ',' : ']';
            if( p >= end || *p != expected_sep ) {
                return false;
            }
            ++p;
        }
        if( vals[0] < 0 ) {
            return false;
        }
        parsed.push_back( road_segment{
            point( vals[1], vals[2] ), point( vals[3], vals[4] ), static_cast<unsigned>( vals[0] ) } );
        skip_ascii_ws( p, end );
        if( p < end && *p == ',' ) {
            ++p;
            skip_ascii_ws( p, end );
            if( p >= end || *p == ']' ) {
                return false;
            }
        } else if( p >= end || *p != ']' ) {
            return false;
        }
    }
    if( p >= end || *p != ']' ) {
        return false;
    }
    ++p;
    skip_ascii_ws( p, end );
    if( p != end ) {
        return false;
    }
    atlas.segments.reserve( atlas.segments.size() + parsed.size() );
    for( const road_segment &segment : parsed ) {
        atlas.add_segment( segment );
    }
    return true;
}

transport_atlas::transport_atlas( std::initializer_list<const char *> filenames, bool join_gaps )
{
    const cata_path raw = PATH_INFO::datadir_path() / "raw";
    constexpr std::size_t kAvgBytesPerSegment = 36U;
    std::uintmax_t total_bytes = 0;
    for( const char *filename : filenames ) {
        std::error_code ec;
        const std::uintmax_t sz = std::filesystem::file_size( ( raw / filename ).get_unrelative_path(),
                                  ec );
        if( !ec ) {
            total_bytes += sz;
        }
    }
    if( total_bytes > 0 ) {
        const std::size_t est_segments =
            static_cast<std::size_t>( total_bytes / kAvgBytesPerSegment ) + 1024U;
        segments.reserve( est_segments );
        buckets.reserve( std::max<std::size_t>( 4096U, est_segments / 6U ) );
        endpoint_segments.reserve( est_segments + est_segments / 4U );
    }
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
    for( const char *filename : filenames ) {
        const cata_path file_path = raw / filename;
        if( !load_transport_segments_fast( file_path, *this ) ) {
            read_from_file_json( file_path, load_segments );
        }
    }
    if( join_gaps ) {
        join_highway_gaps();
    }
}

transport_atlas::transport_atlas()
    : transport_atlas( { "north_america.transport", "north_america_nyc.transport" }, true )
{
}

const transport_atlas &get_transport_atlas()
{
    static const transport_atlas atlas;
    return atlas;
}

const transport_atlas &get_rail_atlas()
{
    static const transport_atlas atlas( { "north_america_rail.transport" }, false );
    return atlas;
}

wide_route mapped_route_from_segment( const road_segment &road )
{
    const point offset = point( SEEX, SEEY ) +
                         ( road.lanes >= 4 ? highway_alignment( road ) : point::zero );
    return wide_route{ road.begin *road_span + offset, road.end *road_span + offset,
                       road.lanes, road.lanes >= 4, road.lanes < 4 ? 8 : 0 };
}

bool has_any_road( point from, point to, unsigned minimum_lanes )
{
    const transport_atlas &atlas = get_transport_atlas();
    bool found = false;
    visit_road_indices( from, to, [&]( std::size_t id ) {
        if( found ) {
            return;
        }
        const road_segment &segment = atlas.segments[id];
        const point low = segment.min();
        const point high = segment.max();
        if( segment.lanes >= minimum_lanes && low.x <= to.x && low.y <= to.y &&
            high.x >= from.x && high.y >= from.y ) {
            found = true;
        }
    } );
    return found;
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

void visit_rails( point from, point to,
                  const std::function<void( const road_segment & )> &visit )
{
    const transport_atlas &atlas = get_rail_atlas();
    visit_atlas_indices( atlas, from, to, [&]( std::size_t id ) {
        const road_segment &segment = atlas.segments[id];
        const point low = segment.min();
        const point high = segment.max();
        if( low.x <= to.x && low.y <= to.y && high.x >= from.x && high.y >= from.y ) {
            visit( segment );
        }
    } );
}

} // namespace transport_detail

std::vector<std::size_t> rail_network( point_abs_omt origin, int width, int height )
{
    if( width <= 0 || height <= 0 ) {
        return {};
    }
    std::vector<std::size_t> grid( static_cast<std::size_t>( width ) * height, 0 );
    const point first = origin.raw();
    const point halo_from = first - point::south_east;
    const point halo_to = first + point( width, height );
    transport_detail::visit_rails( halo_from, halo_to,
    [&]( const transport_detail::road_segment & segment ) {
        const bool swap = segment.end.x < segment.begin.x ||
                          ( segment.end.x == segment.begin.x && segment.end.y < segment.begin.y );
        const point a = swap ? segment.end : segment.begin;
        const point b = swap ? segment.begin : segment.end;
        point prev = a;
        for( const point &next : line_to( a, b ) ) {
            if( next == prev ) {
                continue;
            }
            if( next.x != prev.x && next.y != prev.y ) {
                // Canonical horizontal-then-vertical corner keeps adjacent overmaps in sync.
                const point corner( next.x, prev.y );
                transport_detail::link_cardinal_edge( grid, first, width, height, prev, corner );
                transport_detail::link_cardinal_edge( grid, first, width, height, corner, next );
            } else {
                transport_detail::link_cardinal_edge( grid, first, width, height, prev, next );
            }
            prev = next;
        }
    } );
    return grid;
}

std::vector<unsigned char> chart_railroads( point_abs_omt origin, int width, int height,
        int stride )
{
    if( width <= 0 || height <= 0 || stride <= 0 ) {
        return {};
    }
    std::vector<unsigned char> screen( static_cast<std::size_t>( width ) * height, 0 );
    const point first = origin.raw();
    const auto stamp = [&screen, width, height]( point p ) {
        if( p.x >= 0 && p.y >= 0 && p.x < width && p.y < height ) {
            screen[static_cast<std::size_t>( p.y ) * width + p.x] = 1;
        }
    };
    transport_detail::visit_rails( first,
                                   first + point( width * stride - 1, height * stride - 1 ),
    [&]( const transport_detail::road_segment & segment ) {
        const point a = divide_xy_round_to_minus_infinity( segment.begin - first, stride );
        const point b = divide_xy_round_to_minus_infinity( segment.end - first, stride );
        stamp( a );
        for( const point &p : line_to( a, b ) ) {
            stamp( p );
        }
    } );
    return screen;
}

} // namespace north_america
