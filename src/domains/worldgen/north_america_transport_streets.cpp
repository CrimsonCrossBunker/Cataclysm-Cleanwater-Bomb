#include "domains/worldgen/north_america_transport.h"
#include "domains/worldgen/north_america_transport_internal.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <string_view>
#include <unordered_map>
#include <vector>

#include "domains/map/cube_direction.h"
#include "domains/map/line.h"
#include "domains/map/map_scale_constants.h"
#include "domains/map/point.h"
#include "domains/systems/cata_utility.h"
#include "domains/systems/coordinates.h"
#include "domains/worldgen/north_america.h"
#include "domains/worldgen/north_america_ecology.h"
#include "domains/worldgen/north_america_elevation.h"
#include "domains/worldgen/omdata.h"
#include "sim/world/world_runtime.h"

namespace north_america
{
namespace transport_detail
{

std::uint32_t street_hash( std::uint32_t value )
{
    value ^= value >> 16;
    value *= 0x7feb352dU;
    value ^= value >> 15;
    value *= 0x846ca68bU;
    return value ^ ( value >> 16 );
}

int street_axis::superblock_span() const
{
    return std::max( 2, arterial_every ) * std::max( 4, block );
}

int street_axis::arterial_coord( int index ) const
{
    const int span = superblock_span();
    if( index == 0 || variation <= 0 || span < 16 ) {
        return index * span;
    }
    const int mag = std::min( variation, 2 );
    const int shift = static_cast<int>( street_hash( static_cast<std::uint32_t>( index ) ^ seed ^
                                        0x91e10da5U ) % ( 2 * mag + 1 ) ) - mag;
    return index * span + shift;
}

int street_axis::sector_at( int c ) const
{
    const int span = superblock_span();
    int k = divide_round_to_minus_infinity( c, span );
    while( arterial_coord( k + 1 ) <= c ) {
        ++k;
    }
    while( arterial_coord( k ) > c ) {
        --k;
    }
    return k;
}

std::array<int, 8> street_axis::interior_streets( int sector_index, int cross_sector,
        int &out_count ) const
{
    std::array<int, 8> lines{};
    out_count = 0;
    const int a0 = arterial_coord( sector_index );
    const int a1 = arterial_coord( sector_index + 1 );
    const int sub = std::clamp( arterial_every, 2, 7 );
    const int usable_start = a0 + 1;
    const int usable_span = a1 - usable_start;
    if( usable_span < 7 ) {
        return lines;
    }
    const std::uint32_t sec_hash = street_hash(
                                       ( static_cast<std::uint32_t>( sector_index ) * 0x9e3779b1U ) ^
                                       ( static_cast<std::uint32_t>( cross_sector ) * 0x85ebca6bU ) ^
                                       seed );
    const int mid_idx = sub / 2;
    int prev = usable_start;
    for( int m = 1; m < sub; ++m ) {
        const int lo = std::max( prev + 3, usable_start + 3 );
        const int hi = a1 - 3 * ( sub - m );
        if( lo > hi ) {
            break;
        }
        const int base = usable_start + ( usable_span * m + sub / 2 ) / sub;
        int shift = 0;
        if( sector_shift > 0 && m != mid_idx ) {
            const int mag = std::min( sector_shift, 2 );
            shift = static_cast<int>( street_hash( sec_hash ^ static_cast<std::uint32_t>( m ) ) %
                                      ( 2 * mag + 1 ) ) - mag;
        } else if( sector_shift > 0 && m == mid_idx ) {
            shift = static_cast<int>( street_hash( sec_hash ^ 0x517cc1b7U ) % 3U ) - 1;
        } else if( stagger && ( m == 1 || m == sub - 1 ) ) {
            shift = m == 1 ? 1 : -1;
        }
        const int pos = std::clamp( base + shift, lo, hi );
        lines[out_count++] = pos;
        prev = pos;
    }
    return lines;
}

int street_axis::collector_coord( int sector_index, int cross_sector ) const
{
    int count = 0;
    const auto lines = interior_streets( sector_index, cross_sector, count );
    if( count <= 0 ) {
        const int a0 = arterial_coord( sector_index );
        return ( a0 + arterial_coord( sector_index + 1 ) ) / 2;
    }
    return lines[count / 2];
}

urban_road street_axis::classify_in_sector( int line, int sector_index, int cross_sector,
        bool allow_infill ) const
{
    const int a0 = arterial_coord( sector_index );
    if( line == a0 ) {
        return urban_road::arterial;
    }
    const int a1 = arterial_coord( sector_index + 1 );
    if( line < a0 || line >= a1 ) {
        return urban_road::none;
    }
    int count = 0;
    const auto lines = interior_streets( sector_index, cross_sector, count );
    const int collector_slot = count / 2;
    for( int i = 0; i < count; ++i ) {
        if( line == lines[i] ) {
            return i == collector_slot ? urban_road::collector : urban_road::local;
        }
    }
    if( allow_infill ) {
        for( int i = 0; i <= count; ++i ) {
            const int left = i == 0 ? a0 + 1 : lines[i - 1];
            const int right = i == count ? a1 : lines[i];
            if( right - left >= 6 && line == ( left + right ) / 2 ) {
                return urban_road::local;
            }
        }
    }
    return urban_road::none;
}

int street_axis::quadrant_at( int c, int cross_sector ) const
{
    const int sec = sector_at( c );
    return sec * 2 + ( c >= collector_coord( sec, cross_sector ) ? 1 : 0 );
}

street_layout layout_for( const place &city )
{
    const std::string_view region = city.region;
    const std::string_view name = city.name;
    if( name == "New York" ||
        ( region == "New Jersey" && city.population >= 150000 ) ) {
        return { { 4, 4, 0, 0, false }, { 7, 4, 1, 1, false }, 28, false, true };
    }
    if( name == "Chicago" || name == "Milwaukee" || name == "Toronto" ||
        name == "Hamilton" || name == "Detroit" ) {
        return { { 4, 5, 0, 0, false }, { 6, 5, 1, 0, false }, 22, true, true };
    }
    if( name == "Winnipeg" ) {
        return { { 4, 5, 1, 0, false }, { 6, 5, 1, 1, true }, 16, true, false };
    }
    if( name == "Montr\u00e9al" || name == "Montreal" ) {
        return { { 4, 5, 1, 1, true }, { 7, 5, 1, 1, false }, 18, true, true };
    }
    if( name == "San Francisco" || name == "Portland" || name == "Vancouver" ||
        name == "Seattle" || name == "Victoria" ) {
        return { { 4, 4, 0, 1, false }, { 5, 5, 1, 1, false }, 16, true, name == "San Francisco" };
    }
    if( region == "Massachusetts" || region == "Rhode Island" || region == "Maine" ||
        region == "New Hampshire" || region == "Vermont" || region == "Connecticut" ||
        region == "Nova Scotia" || region == "New Brunswick" ||
        region == "Prince Edward Island" || region == "Newfoundland and Labrador" ) {
        return { { 4, 4, 1, 2, true }, { 5, 4, 1, 2, true }, 12, true, false };
    }
    if( region == "Qu\u00e9bec" || region == "Quebec" || region == "Ontario" ) {
        return { { 4, 5, 1, 1, false }, { 6, 5, 1, 1, true }, 14, true, false };
    }
    if( region == "Pennsylvania" || region == "Maryland" || region == "District of Columbia" ||
        region == "Delaware" || region == "New Jersey" || region == "Virginia" ||
        region == "West Virginia" ) {
        const bool big_core = name == "Philadelphia" || name == "Baltimore" ||
                              region == "District of Columbia";
        return { { 4, 4, 1, 1, false }, { 5, 5, 1, 1, region == "Pennsylvania" || region == "West Virginia" },
            15, true, big_core };
    }
    if( city.country == "Mexico" ) {
        return { { 4, 4, 0, 0, false }, { 4, 5, 1, 1, false }, 20, false, true };
    }
    if( region == "California" || region == "Arizona" || region == "Nevada" ) {
        return { { 5, 6, 1, 2, true }, { 6, 6, 1, 2, true }, 10, true, false };
    }
    if( region == "Florida" || region == "Texas" ) {
        return { { 4, 6, 0, 1, false }, { 6, 5, 1, 2, true }, 12, true, false };
    }
    if( region == "Louisiana" || region == "Georgia" || region == "South Carolina" ||
        region == "North Carolina" || region == "Alabama" || region == "Mississippi" ||
        region == "Tennessee" ) {
        return { { 4, 5, 1, 2, true }, { 5, 5, 1, 2, true }, region == "Louisiana" ? 14 : 11, true, false };
    }
    if( region == "Manitoba" || region == "Alberta" || region == "Saskatchewan" ||
        region == "North Dakota" || region == "South Dakota" || region == "Nebraska" ||
        region == "Kansas" || region == "Iowa" || region == "Minnesota" ||
        region == "Wisconsin" || region == "Illinois" || region == "Indiana" ||
        region == "Michigan" || region == "Ohio" || region == "Missouri" ||
        region == "Oklahoma" || region == "Colorado" || region == "Utah" ) {
        return { { 5, 5, 1, 0, false }, { 6, 5, 1, 0, false }, 12, true, false };
    }
    return { { 5, 5, 1, 1, false }, { 6, 5, 1, 1, false }, 11, true, false };
}

namespace
{
urban_road urban_link( const street_layout &layout, point p, bool east )
{
    const street_axis &main = east ? layout.rows : layout.columns;
    const street_axis &cross = east ? layout.columns : layout.rows;
    const int along = east ? p.x : p.y;
    const int across = east ? p.y : p.x;
    const int cross_sector = cross.sector_at( along );
    const int main_sector = main.sector_at( across );
    const std::int64_t dist_sq = static_cast<std::int64_t>( p.x ) * p.x +
                                 static_cast<std::int64_t>( p.y ) * p.y;
    const std::int64_t core_sq = static_cast<std::int64_t>( layout.core_radius ) * layout.core_radius;
    const bool in_core = layout.core_radius >= 0 && dist_sq <= core_sq;
    const urban_road street = main.classify_in_sector( across, main_sector, cross_sector,
                              layout.dense_core_infill && in_core );
    if( street != urban_road::local || !layout.suburban_loops || in_core ) {
        return street;
    }
    const int q_main = main.quadrant_at( across, cross_sector );
    const int q_cross = cross.quadrant_at( along, main_sector );
    const point quadrant = east ? point( q_cross, q_main ) : point( q_main, q_cross );
    const std::uint32_t qhash = street_hash(
                                    ( static_cast<std::uint32_t>( quadrant.x ) * 0x9e3779b1U ) ^
                                    ( static_cast<std::uint32_t>( quadrant.y ) * 0x85ebca6bU ) ^
                                    layout.rows.seed ^ layout.columns.seed );
    const int pattern = static_cast<int>( qhash % 6U );
    if( pattern == 2 || pattern == 3 ) {
        return east ? urban_road::local : urban_road::none;
    }
    if( pattern == 4 ) {
        return east ? urban_road::none : urban_road::local;
    }
    if( pattern == 5 && !east ) {
        int ew_count = 0;
        const int sy = cross_sector;
        const int sx = main_sector;
        const auto ew_lines = layout.rows.interior_streets( sy, sx, ew_count );
        const int mid = ew_count / 2;
        const int ew_collector = ew_count > 0 ? ew_lines[mid] :
                                 ( layout.rows.arterial_coord( sy ) + layout.rows.arterial_coord( sy + 1 ) ) / 2;
        const bool south_half = p.y >= ew_collector;
        const int target_idx = south_half ? ( ew_count > mid + 1 ? mid + 1 : -1 ) :
                               ( mid > 0 ? mid - 1 : -1 );
        if( target_idx >= 0 ) {
            const int ew_mid = ew_lines[target_idx];
            if( ( qhash & 16U ) != 0 ? p.y < ew_mid : p.y >= ew_mid ) {
                return urban_road::none;
            }
        }
    }
    return urban_road::local;
}

struct urban_tile {
    const place *owner = nullptr;
    const street_layout *layout = nullptr;
    int density = 0;
};

void set_road_link( std::vector<road_cell> &roads, int width, int height, point p, point q,
                    unsigned lanes, urban_road street = urban_road::none )
{
    if( p.x < 0 || p.y < 0 || p.x >= width || p.y >= height ) {
        return;
    }
    const point delta = q - p;
    const om_direction::type direction = delta.x > 0 ? om_direction::type::east :
                                         delta.x < 0 ? om_direction::type::west :
                                         delta.y > 0 ? om_direction::type::south :
                                         om_direction::type::north;
    road_cell &cell = roads[p.y * width + p.x];
    cell.connections = om_lines::set_segment( cell.connections, direction );
    if( street == urban_road::none ) {
        cell.lanes = std::max( cell.lanes, lanes );
        cell.mapped_connections = om_lines::set_segment( cell.mapped_connections, direction );
        if( lanes >= 4 ) {
            cell.mapped_wide_connections = om_lines::set_segment( cell.mapped_wide_connections, direction );
            unsigned &road_lanes = cell.mapped_lanes[static_cast<std::size_t>( direction )];
            road_lanes = std::max( road_lanes, lanes );
        } else {
            cell.mapped_narrow_connections = om_lines::set_segment( cell.mapped_narrow_connections, direction );
        }
    } else {
        cell.street_connections = om_lines::set_segment( cell.street_connections, direction );
        cell.street = std::max( cell.street, street );
        if( street == urban_road::arterial ) {
            cell.arterial_connections = om_lines::set_segment( cell.arterial_connections, direction );
        }
    }
}

void stamp_district_tiles( point first, point_abs_omt origin, int width, int height,
                           const urban_district &district, std::vector<urban_tile> &tiles,
                           std::unordered_map<const place *, street_layout> &layouts )
{
    const int radius = urban_district_size() / 2;
    const place *owner = &cities()[district.city_index];
    const point start = district.center.raw() - first - point( radius, radius );
    const point end = start + point( urban_district_size(), urban_district_size() );
    if( end.x <= -1 || end.y <= -1 || start.x > width || start.y > height ) {
        return;
    }
    auto it = layouts.find( owner );
    if( it == layouts.end() ) {
        street_layout layout = layout_for( *owner );
        layout.rows.seed = street_hash( owner->position.x() );
        layout.columns.seed = street_hash( owner->position.y() );
        it = layouts.emplace( owner, layout ).first;
    }
    const street_layout *const layout_ptr = &it->second;
    const int stride = width + 2;
    for( int row = std::max( start.y, -1 ); row < std::min( end.y, height + 1 ); ++row ) {
        for( int col = std::max( start.x, -1 ); col < std::min( end.x, width + 1 ); ++col ) {
            const point p( col, row );
            tiles[( p.y + 1 ) * stride + p.x + 1] = { owner, layout_ptr, urban_density( district, origin + p ) };
        }
    }
}

void collect_urban_tiles( point_abs_omt origin, int width, int height,
                          std::vector<urban_tile> &tiles,
                          std::unordered_map<const place *, street_layout> &layouts )
{
    const point first = origin.raw();
    const point_abs_omt halo_origin = origin - point::south_east;
    const point_abs_om lo = project_to<coords::om>( halo_origin );
    const point_abs_om hi = project_to<coords::om>( origin + point( width, height ) );
    for( int y = lo.y(); y <= hi.y(); ++y ) {
        for( int x = lo.x(); x <= hi.x(); ++x ) {
            for( const urban_district &district : urban_districts_in( point_abs_om( x, y ) ) ) {
                stamp_district_tiles( first, origin, width, height, district, tiles, layouts );
            }
        }
    }
}

struct pending_street_edge {
    point p;
    point q;
    urban_road street = urban_road::none;
};

void mark_corner_cell( std::vector<std::uint8_t> &mask, int corner_stride, point cell )
{
    for( int dy = 0; dy <= 1; ++dy ) {
        for( int dx = 0; dx <= 1; ++dx ) {
            mask[( cell.y + dy ) * corner_stride + ( cell.x + dx )] = 1;
        }
    }
}

void try_link_street_pair( const ccb::sim::WorldRuntime *const world, point_abs_omt origin,
                           int width, int height, const std::vector<urban_tile> &tiles,
                           const std::vector<terrain> &water, bool grade_streets,
                           const std::vector<unsigned char> &grounded_highways,
                           point p, point q, std::vector<road_cell> &roads,
                           std::vector<pending_street_edge> &pending )
{
    const int stride = width + 2;
    const auto index = [stride]( point pt ) {
        return ( pt.y + 1 ) * stride + pt.x + 1;
    };
    const urban_tile &tp = tiles[index( p )];
    const urban_tile &tq = tiles[index( q )];
    if( !tp.owner || !tq.owner ) {
        return;
    }
    const bool east = q.x != p.x;
    const point absolute = origin.raw() + p;
    urban_road street = urban_link( *tp.layout, absolute - tp.owner->position.raw(), east );
    if( tp.owner != tq.owner ) {
        street = std::max( street, urban_link( *tq.layout, absolute - tq.owner->position.raw(),
                                               east ) );
    }
    const int density = std::min( tp.density, tq.density );
    const int minimum = street == urban_road::arterial ? 6 :
                        street == urban_road::collector ? 13 : 24;
    if( street == urban_road::none || density < minimum ) {
        return;
    }
    // Keep local and collector streets from dead-ending into grounded highways as bogus T-junctions.
    // Arterials stay continuous along highway flanks; z=1 overpass conflicts are rejected strictly
    // in north_america_transport_overpasses.cpp rather than slicing corridors near hubs.
    if( street != urban_road::arterial ) {
        const bool p_grounded = !grounded_highways.empty() ?
                                grounded_highways[index( p )] != 0 :
                                grounded_controlled_highway_at( world, origin + p );
        const bool q_grounded = !grounded_highways.empty() ?
                                grounded_highways[index( q )] != 0 :
                                grounded_controlled_highway_at( world, origin + q );
        if( p_grounded || q_grounded ) {
            return;
        }
    }
    if( grade_streets && water[index( p )] == terrain::land &&
        water[index( q )] == terrain::land ) {
        pending.push_back( { p, q, street } );
        return;
    }
    set_road_link( roads, width, height, p, q, 0, street );
    set_road_link( roads, width, height, q, p, 0, street );
}

void link_urban_streets( const ccb::sim::WorldRuntime *const world, point_abs_omt origin,
                         int width, int height, const std::vector<urban_tile> &tiles,
                         std::vector<road_cell> &roads )
{
    const int stride = width + 2;
    const bool grade_streets = elevation_active( world );
    const std::vector<terrain> water = grade_streets ?
                                       atlas_terrain_rect( world, origin - point::south_east,
                                               stride, height + 2 ) :
                                       std::vector<terrain> {};
    std::vector<unsigned char> grounded_highways;
    if( world != nullptr ) {
        fill_grounded_controlled_highway_rect(
            world, origin - point::south_east, stride, height + 2, grounded_highways );
    }
    std::vector<pending_street_edge> pending;
    for( int y = -1; y < height; ++y ) {
        for( int x = -1; x < width; ++x ) {
            const point p( x, y );
            try_link_street_pair( world, origin, width, height, tiles, water, grade_streets,
                                  grounded_highways, p, p + point::east, roads, pending );
            try_link_street_pair( world, origin, width, height, tiles, water, grade_streets,
                                  grounded_highways, p, p + point::south, roads, pending );
        }
    }
    if( pending.empty() ) {
        return;
    }
    const int corner_stride = stride + 1;
    std::vector<double> surface_corners;
    if( world != nullptr ) {
        std::vector<std::uint8_t> needed_corners(
            static_cast<std::size_t>( corner_stride ) * ( height + 3 ), 0 );
        for( const pending_street_edge &edge : pending ) {
            mark_corner_cell( needed_corners, corner_stride, edge.p + point::south_east );
            mark_corner_cell( needed_corners, corner_stride, edge.q + point::south_east );
        }
        fill_surface_corners(
            world, origin - point::south_east, corner_stride, height + 3,
            surface_corners, &needed_corners );
    }
    for( const pending_street_edge &edge : pending ) {
        const double grade = !surface_corners.empty() ?
                             cardinal_edge_grade_from_corners(
                                 surface_corners.data(), corner_stride,
                                 edge.p + point::south_east, edge.q + point::south_east ) :
                             road_edge_grade( world, origin + edge.p, origin + edge.q );
        if( grade <= 0.12 ) {
            set_road_link( roads, width, height, edge.p, edge.q, 0, edge.street );
            set_road_link( roads, width, height, edge.q, edge.p, 0, edge.street );
        }
    }
}
std::vector<road_cell> compute_road_network_rect( const ccb::sim::WorldRuntime *const world,
        point_abs_omt origin, int width, int height,
        bool include_local_streets, unsigned minimum_mapped_lanes )
{
    std::vector<road_cell> roads( static_cast<std::size_t>( width ) * height );
    const point first = origin.raw();
    visit_roads( first - point::south_east, first + point( width, height ),
    [&]( const road_segment & s ) {
        visit_road_raster( s.begin, s.end, first - point::south_east,
        first + point( width, height ), [&]( point previous_absolute, point next_absolute ) {
            point previous = previous_absolute - first;
            const point next = next_absolute - first;
            if( next == previous ) {
                return;
            }
            if( next.x != previous.x && next.y != previous.y ) {
                const point corner( next.x, previous.y );
                set_road_link( roads, width, height, previous, corner, s.lanes );
                set_road_link( roads, width, height, corner, previous, s.lanes );
                previous = corner;
            }
            set_road_link( roads, width, height, previous, next, s.lanes );
            set_road_link( roads, width, height, next, previous, s.lanes );
        } );
    }, minimum_mapped_lanes );
    if( !include_local_streets ) {
        return roads;
    }
    const int stride = width + 2;
    std::vector<urban_tile> tiles( stride * ( height + 2 ) );
    std::unordered_map<const place *, street_layout> layouts;
    collect_urban_tiles( origin, width, height, tiles, layouts );
    if( layouts.empty() ) {
        return roads;
    }
    link_urban_streets( world, origin, width, height, tiles, roads );
    return roads;
}
} // namespace

std::vector<road_cell> road_network_impl( const ccb::sim::WorldRuntime *const world,
        point_abs_omt origin, int width, int height,
        bool include_local_streets, unsigned minimum_mapped_lanes )
{
    if( width <= 0 || height <= 0 ) {
        return {};
    }
    TransportWorldCache *const cache_owner = get_transport_cache( world );
    if( cache_owner == nullptr ) {
        return compute_road_network_rect( world, origin, width, height,
                                          include_local_streets, minimum_mapped_lanes );
    }
    constexpr int chunk_side = 64;
    const int flags = ( include_local_streets ? 1 : 0 ) |
                      ( static_cast<int>( minimum_mapped_lanes & 0xFU ) << 1 ) |
                      ( ( include_local_streets && elevation_active( world ) ) ? 32 : 0 );
    using chunk_owner = std::shared_ptr<const std::vector<road_cell>>;
    std::vector<road_cell> result( static_cast<std::size_t>( width ) * height );
    const point first = origin.raw();
    const point last = first + point( width - 1, height - 1 );
    const point c_min = divide_xy_round_to_minus_infinity( first, chunk_side ) * chunk_side;
    const point c_max = divide_xy_round_to_minus_infinity( last, chunk_side ) * chunk_side;
    for( int cy = c_min.y; cy <= c_max.y; cy += chunk_side ) {
        for( int cx = c_min.x; cx <= c_max.x; cx += chunk_side ) {
            const tripoint key( cx, cy, flags );
            chunk_owner chunk = cache_owner->get_locked(
                                    cache_owner->road_network_chunks, key, chunk_owner{} );
            if( !chunk ) {
                chunk = std::make_shared<const std::vector<road_cell>>(
                            compute_road_network_rect( world, point_abs_omt( cx, cy ),
                                                       chunk_side, chunk_side,
                                                       include_local_streets, minimum_mapped_lanes ) );
                cache_owner->insert_locked( cache_owner->road_network_chunks, 256, key, chunk );
            }
            const int y0 = std::max( first.y, cy );
            const int y1 = std::min( last.y + 1, cy + chunk_side );
            const int x0 = std::max( first.x, cx );
            const int x1 = std::min( last.x + 1, cx + chunk_side );
            const int count = x1 - x0;
            for( int y = y0; y < y1; ++y ) {
                const road_cell *const src = chunk->data() + ( y - cy ) * chunk_side + ( x0 - cx );
                road_cell *const dst = result.data() + ( y - first.y ) * width + ( x0 - first.x );
                std::copy_n( src, count, dst );
            }
        }
    }
    return result;
}
} // namespace transport_detail

std::vector<road_cell> road_network( const ccb::sim::WorldRuntime *const world,
                                     point_abs_omt origin, int width, int height,
                                     bool include_local_streets )
{
    return transport_detail::road_network_impl( world, origin, width, height,
            include_local_streets, 0 );
}

std::vector<unsigned> chart_roads( const ccb::sim::WorldRuntime * /*world*/,
                                   point_abs_omt origin, int width, int height, int stride )
{
    std::vector<unsigned> screen( width * height );
    const point first = origin.raw();
    const auto stamp = [&screen, width, height]( point p, unsigned lanes ) {
        if( p.x >= 0 && p.y >= 0 && p.x < width && p.y < height ) {
            unsigned &value = screen[p.y * width + p.x];
            value = std::max( value, lanes );
        }
    };
    transport_detail::visit_roads( first,
                                   first + point( width * stride - 1, height * stride - 1 ),
    [&]( const transport_detail::road_segment & s ) {
        if( stride >= 256 && s.lanes < 4 ) {
            return;
        }
        const point a = divide_xy_round_to_minus_infinity( s.begin - first, stride );
        const point b = divide_xy_round_to_minus_infinity( s.end - first, stride );
        stamp( a, s.lanes );
        for( const point &p : line_to( a, b ) ) {
            stamp( p, s.lanes );
        }
    }, stride >= 256 ? 4 : 0 );
    return screen;
}

} // namespace north_america
