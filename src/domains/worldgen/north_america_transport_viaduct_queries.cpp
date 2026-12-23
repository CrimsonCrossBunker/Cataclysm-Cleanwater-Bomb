#include "domains/worldgen/north_america_transport.h"
#include "domains/worldgen/north_america_transport_internal.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <utility>

#include "domains/map/map_scale_constants.h"
#include "domains/map/point.h"
#include "domains/systems/coordinates.h"
#include "domains/systems/overmapbuffer.h"
#include "domains/systems/type_id.h"
#include "domains/worldgen/north_america.h"
#include "domains/worldgen/north_america_ecology.h"
#include "domains/worldgen/north_america_elevation.h"
#include "domains/worldgen/omdata.h"
#include "sim/world/world_runtime.h"

static const oter_type_str_id oter_type_atlas_raised_bridge_deck( "atlas_raised_bridge_deck" );
static const oter_type_str_id oter_type_atlas_road_bridge( "atlas_road_bridge" );
static const oter_type_str_id oter_type_bridge( "bridge" );
static const oter_type_str_id oter_type_road( "road" );

namespace north_america::transport_detail
{

std::optional<std::size_t> dominant_urban_city( point_abs_omt tile )
{
    const point_abs_om center_om = project_to<coords::om>( tile );
    const auto &all_cities = cities();
    std::optional<std::size_t> best;
    int best_pop = -1;
    for( int dy = -1; dy <= 1; ++dy ) {
        for( int dx = -1; dx <= 1; ++dx ) {
            const std::optional<std::size_t> om_city = max_urban_city_in( center_om + point( dx, dy ) );
            if( om_city && *om_city < all_cities.size() &&
                all_cities[*om_city].population > best_pop ) {
                best_pop = all_cities[*om_city].population;
                best = *om_city;
            }
        }
    }
    return best;
}

bool urban_viaduct_for_city( std::size_t city_index, bool vertical )
{
    const bool ns_elevated = ( street_hash( static_cast<std::uint32_t>( city_index ) * 0x9e3779b1U ^
                                            0x517cc1b7U ) & 1U ) != 0;
    return vertical ? ns_elevated : !ns_elevated;
}

int city_interchange_cap( std::size_t city_index )
{
    const auto &all_cities = cities();
    if( city_index >= all_cities.size() ) {
        return 2;
    }
    const int pop = all_cities[city_index].population;
    if( pop >= 500000 ) {
        return 4;
    }
    if( pop >= 100000 ) {
        return 3;
    }
    return pop >= 25000 ? 2 : 1;
}

std::pair<point, point> canonical_route_endpoints( const wide_route &route )
{
    return route.end < route.begin ? std::make_pair( route.end, route.begin ) :
           std::make_pair( route.begin, route.end );
}

bool is_viaduct_underpass( const ccb::sim::WorldRuntime *const world, point_abs_omt tile,
                           const oter_id &ground )
{
    if( !ground || ( ground->get_type_id() != oter_type_bridge &&
                     ground->get_type_id() != oter_type_road &&
                     ground->get_type_id() != oter_type_atlas_road_bridge ) ) {
        return false;
    }
    overmapbuffer *const omb = world != nullptr ? world->overmaps() : nullptr;
    if( omb == nullptr ) {
        return false;
    }
    const oter_id &deck = omb->ter_existing( tripoint_abs_omt( tile, 1 ) );
    return deck && deck->get_type_id() == oter_type_atlas_raised_bridge_deck &&
           raster( tile, 1, 1 ).front() == terrain::land &&
           !grounded_controlled_highway_at( world, tile );
}

namespace
{
void mark_grounded_segment_in_chunk( const road_segment &seg, const urban_viaduct_registry &reg,
                                     point bucket, int side,
                                     std::vector<unsigned char> &result )
{
    if( seg.lanes < 4 || seg.begin == seg.end ) {
        return;
    }
    const wide_route route = mapped_route_from_segment( seg );
    const highway_stroke stroke = make_highway_stroke( route );
    const double corridor = stroke.half_width + highway_shoulder;
    const int margin = static_cast<int>( std::ceil( corridor ) );
    const point ms_min( std::min( route.begin.x, route.end.x ) - margin,
                        std::min( route.begin.y, route.end.y ) - margin );
    const point ms_max( std::max( route.begin.x, route.end.x ) + margin,
                        std::max( route.begin.y, route.end.y ) + margin );
    const point t_min = divide_xy_round_to_minus_infinity( ms_min, road_span );
    const point t_max = divide_xy_round_to_minus_infinity( ms_max, road_span );
    const int x0 = std::max( 0, t_min.x - 1 - bucket.x );
    const int x1 = std::min( side - 1, t_max.x + 1 - bucket.x );
    const int y0 = std::max( 0, t_min.y - 1 - bucket.y );
    const int y1 = std::min( side - 1, t_max.y + 1 - bucket.y );
    for( int y = y0; y <= y1; ++y ) {
        for( int x = x0; x <= x1; ++x ) {
            const std::size_t idx = static_cast<std::size_t>( y ) * side + x;
            if( result[idx] != 0 ) {
                continue;
            }
            const point tile = bucket + point( x, y );
            if( highway_tile_distance( route, stroke, tile ) >= corridor ) {
                continue;
            }
            const point tile_center = tile * road_span + point( SEEX, SEEY );
            const double along = std::clamp( ( tile_center.x - route.begin.x ) * stroke.east +
                                             ( tile_center.y - route.begin.y ) * stroke.south,
                                             0.0, stroke.length );
            const point nearest = route.begin + point( std::lround( along * stroke.east ),
                                  std::lround( along * stroke.south ) );
            if( !covered_by_viaduct_registry( reg, route, nearest ) ) {
                result[idx] = 1;
            }
        }
    }
}

std::shared_ptr<const std::vector<unsigned char>> grounded_controlled_highway_chunk(
            const ccb::sim::WorldRuntime *const world, point bucket )
{
    constexpr int side = 64;
    using chunk_owner = std::shared_ptr<const std::vector<unsigned char>>;
    const tripoint key( bucket, elevation_active( world ) ? 1 : 0 );
    TransportWorldCache *const cache_owner = get_transport_cache( world );
    if( cache_owner != nullptr ) {
        if( chunk_owner hit = cache_owner->get_locked(
                                  cache_owner->grounded_controlled_highway, key, chunk_owner{} ) ) {
            return hit;
        }
    }
    auto result = std::make_shared<std::vector<unsigned char>>( side * side, 0 );
    const point halo( wide_highway_halo, wide_highway_halo );
    if( has_any_road( bucket - halo, bucket + point( side - 1, side - 1 ) + halo, 4 ) ) {
        const urban_viaduct_registry &reg = get_urban_viaduct_registry();
        // Check each controlled-access highway touching each tile individually: a z=1
        // viaduct crossing overhead does not erase a second grounded highway below it.
        visit_roads( bucket - halo, bucket + point( side - 1, side - 1 ) + halo,
        [&]( const road_segment & seg ) {
            mark_grounded_segment_in_chunk( seg, reg, bucket, side, *result );
        }, 4 );
    }
    if( cache_owner != nullptr ) {
        cache_owner->insert_locked( cache_owner->grounded_controlled_highway, 512, key, result );
    }
    return result;
}
} // namespace

bool grounded_controlled_highway_at( const ccb::sim::WorldRuntime *const world, point_abs_omt tile )
{
    constexpr int side = 64;
    const point bucket = divide_xy_round_to_minus_infinity( tile.raw(), side ) * side;
    const std::shared_ptr<const std::vector<unsigned char>> chunk =
                grounded_controlled_highway_chunk( world, bucket );
    const point local = tile.raw() - bucket;
    return ( *chunk )[static_cast<std::size_t>( local.y ) * side + local.x] != 0;
}

void fill_grounded_controlled_highway_rect( const ccb::sim::WorldRuntime *const world,
        point_abs_omt origin, int width, int height, std::vector<unsigned char> &out )
{
    if( width <= 0 || height <= 0 ) {
        out.clear();
        return;
    }
    constexpr int side = 64;
    out.resize( static_cast<std::size_t>( width ) * height );
    const point first = origin.raw();
    const point last = first + point( width - 1, height - 1 );
    const point c_min = divide_xy_round_to_minus_infinity( first, side ) * side;
    const point c_max = divide_xy_round_to_minus_infinity( last, side ) * side;
    for( int cy = c_min.y; cy <= c_max.y; cy += side ) {
        for( int cx = c_min.x; cx <= c_max.x; cx += side ) {
            const auto chunk = grounded_controlled_highway_chunk( world, point( cx, cy ) );
            const int y0 = std::max( first.y, cy );
            const int y1 = std::min( last.y + 1, cy + side );
            const int x0 = std::max( first.x, cx );
            const int x1 = std::min( last.x + 1, cx + side );
            const int count = x1 - x0;
            for( int y = y0; y < y1; ++y ) {
                const unsigned char *const src = chunk->data() + ( y - cy ) * side + ( x0 - cx );
                unsigned char *const dst = out.data() + ( y - first.y ) * width + ( x0 - first.x );
                std::copy_n( src, count, dst );
            }
        }
    }
}

} // namespace north_america::transport_detail
