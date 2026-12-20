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
            for( const urban_district &district : urban_districts_in( center_om + point( dx, dy ) ) ) {
                if( district.city_index < all_cities.size() &&
                    all_cities[district.city_index].population > best_pop ) {
                    best_pop = all_cities[district.city_index].population;
                    best = district.city_index;
                }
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

bool grounded_controlled_highway_at( const ccb::sim::WorldRuntime *const world, point_abs_omt tile )
{
    if( highway_footprint_at( world, tile, true, false, true ) == 0 ) {
        return false;
    }
    const urban_viaduct_registry &reg = get_urban_viaduct_registry();
    const point tile_center = tile.raw() * road_span + point( SEEX, SEEY );
    const point halo( wide_highway_halo, wide_highway_halo );
    bool found_grounded = false;
    // Check each controlled-access highway touching this tile individually: a z=1
    // viaduct crossing overhead does not erase a second grounded highway below it.
    visit_roads( tile.raw() - halo, tile.raw() + halo,
    [&]( const road_segment & seg ) {
        if( found_grounded || seg.lanes < 4 || seg.begin == seg.end ) {
            return;
        }
        const wide_route route = mapped_route_from_segment( seg );
        const highway_stroke stroke = make_highway_stroke( route );
        if( highway_tile_distance( route, stroke, tile.raw() ) >=
            stroke.half_width + highway_shoulder ) {
            return;
        }
        const double along = std::clamp( ( tile_center.x - route.begin.x ) * stroke.east +
                                         ( tile_center.y - route.begin.y ) * stroke.south,
                                         0.0, stroke.length );
        const point nearest = route.begin + point( std::lround( along * stroke.east ),
                                                   std::lround( along * stroke.south ) );
        if( !covered_by_viaduct_registry( reg, route, nearest ) ) {
            found_grounded = true;
        }
    }, 4 );
    return found_grounded;
}

} // namespace north_america::transport_detail
