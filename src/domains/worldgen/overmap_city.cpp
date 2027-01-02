#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <initializer_list>
#include <optional>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

#include "domains/worldgen/city.h"
#include "domains/systems/common_types.h"
#include "domains/systems/coordinates.h"
#include "domains/systems/debug.h"
#include "domains/map/line.h"
#include "domains/map/map_iterator.h"
#include "domains/map/map_scale_constants.h"
#include "domains/worldgen/north_america.h"
#include "domains/worldgen/north_america_ecology.h"
#include "domains/worldgen/north_america_elevation.h"
#include "domains/worldgen/north_america_transport.h"
#include "domains/worldgen/omdata.h"
#include "domains/worldgen/overmap.h"
#include "domains/worldgen/overmap_city_internal.h"
#include "domains/worldgen/overmap_connection.h"
#include "domains/worldgen/overmap_location.h"
#include "domains/systems/overmapbuffer.h"
#include "domains/map/point.h"
#include "domains/worldgen/regional_settings.h"
#include "domains/systems/rng.h"
#include "domains/systems/text_snippets.h"
#include "domains/systems/type_id.h"


static const oter_str_id oter_road_nesw( "road_nesw" );
static const oter_type_str_id oter_type_railroad( "railroad" );
static const oter_type_str_id oter_type_railroad_bridge( "railroad_bridge" );
static const oter_type_str_id oter_type_railroad_level_crossing( "railroad_level_crossing" );
static const oter_type_str_id oter_type_road( "road" );

static const overmap_location_id overmap_location_land( "land" );

/*: the root is overmap::place_cities()
20:50 <kevingranade>: which is at overmap.cpp:1355 or so
20:51 <kevingranade>: the key is cs = rng(4, 17), setting the "size" of the city
20:51 <kevingranade>: which is roughly it's radius in overmap tiles
20:52 <kevingranade>: then later overmap::place_mongroups() is called
20:52 <kevingranade>: which creates a mongroup with radius city_size * 2.5 and population city_size * 80
20:53 <kevingranade>: tadaa

spawns happen at... <cue Clue music>
20:56 <kevingranade>: game:pawn_mon() in game.cpp:7380*/
namespace
{
void place_atlas_cities( overmap &om, std::unordered_set<point_om_omt> &city_tiles,
                         const point_abs_omt &atlas_origin )
{
    const auto add_atlas_city = [&]( const north_america::place & place, point_abs_omt origin,
    int size, bool bounded ) {
        const point local = origin.raw() - atlas_origin.raw();
        const point_om_omt center( std::clamp( local.x, 1, OMAPX - 2 ),
                                   std::clamp( local.y, 1, OMAPY - 2 ) );
        const int step = north_america::urban_district_size();
        const int half = step / 2;
        std::optional<point_om_omt> location;
        for( const point_om_omt &candidate : closest_points_first( center, bounded ? half : 12 ) ) {
            const tripoint_om_omt p( candidate, 0 );
            const oter_type_str_id existing_type = om.ter( p )->get_type_id();
            if( !overmap::inbounds( p, 1 ) || om.ter( p )->is_water() || city_tiles.count( candidate ) ||
                existing_type == oter_type_railroad || existing_type == oter_type_railroad_bridge ||
                existing_type == oter_type_railroad_level_crossing ) {
                continue;
            }
            if( bounded ) {
                const point offset = candidate.raw() - local;
                if( offset.x < -half || offset.x >= step - half ||
                    offset.y < -half || offset.y >= step - half ) {
                    continue;
                }
            }
            if( !location || om.ter( p )->type_is( oter_type_road ) ) {
                location = candidate;
            }
            if( !bounded || om.ter( p )->type_is( oter_type_road ) ) {
                break;
            }
        }
        if( location ) {
            city seed( place.name, *location, size );
            seed.pos_om = om.pos();
            seed.population = place.population;
            if( !bounded ) {
                om.ter_set( tripoint_om_omt( *location, 0 ), oter_road_nesw );
                city_tiles.insert( *location );
            }
            om.cities.push_back( seed );
        }
    };
    const auto &districts = north_america::urban_districts_in( om.pos() );
    const int district_size = north_america::urban_district_size() / 2 - 1;
    std::unordered_set<std::size_t> placed_city_indices;
    for( const north_america::urban_district &district : districts ) {
        if( project_to<coords::om>( district.center ) == om.pos() ) {
            add_atlas_city( north_america::cities()[district.city_index], district.center,
                            district_size, true );
            placed_city_indices.insert( district.city_index );
        }
    }
    // An overmap can contain the edge of a built-up area without containing
    // any district centre. Give that settlement a local anchor only if needed.
    for( const north_america::urban_district &district : districts ) {
        if( project_to<coords::om>( district.center ) == om.pos() ) {
            continue;
        }
        if( placed_city_indices.insert( district.city_index ).second ) {
            const north_america::place &place = north_america::cities()[district.city_index];
            add_atlas_city( place, district.center, district_size, true );
        }
    }
    for( const size_t index : north_america::cities_in( om.pos() ) ) {
        const north_america::place &place = north_america::cities()[index];
        if( place.population < north_america::minimum_zoned_population &&
            !north_america::in_urban_footprint( place.position ) ) {
            add_atlas_city( place, place.position, north_america::named_city_size( place.population ),
                            false );
        }
    }
}

void place_megacity_quads( overmap &om, std::unordered_set<point_om_omt> &city_tiles,
                           const region_settings_city &city_settings )
{
    // Clang pls. These are separate variables for legibility.
    // NOLINTNEXTLINE(cata-combine-locals-into-point)
    const int quarter_OMAPX = OMAPX / 4;
    const int quarter_OMAPY = OMAPY / 4;
    // This places 4 equidistant "individual cities" on every overmap, guaranteed. We're essentially building a smaller square within the square overmap.
    // For space-filling reasons there is now a fifth in the exact center.
    std::vector<tripoint_om_omt> megacity_quad_points = {
        {quarter_OMAPX, quarter_OMAPY, 0},
        {quarter_OMAPX, quarter_OMAPY * 3, 0},
        {quarter_OMAPX * 2, quarter_OMAPY * 2, 0},
        {quarter_OMAPX * 3, quarter_OMAPY, 0},
        {quarter_OMAPX * 3, quarter_OMAPY * 3, 0}
    };
    for( tripoint_om_omt selected_point : megacity_quad_points ) {
        city tmp( SNIPPET.expand( city_settings.name_snippet, om.world() ) );
        tmp.pos_om = om.pos();
        om.ter_set( selected_point, oter_road_nesw ); // every city starts with an intersection
        city_tiles.insert( selected_point.xy() );
        tmp.pos = selected_point.xy();
        // Note: The higher we bump this, the more gets filled in. However, performance becomes worse and worse as it apparently tries to place parts of cities overtop each other.
        // For the moment, this is the value I've gone with so it's playable in some state.
        tmp.size = 40;
        om.cities.push_back( tmp );
    }
}

void place_overmap_city_seeds( overmap &om, std::unordered_set<point_om_omt> &city_tiles,
                               const region_settings_city &city_settings,
                               std::vector<tripoint_om_omt> &city_candidates,
                               const std::vector<city> &cities_to_place,
                               size_t num_cities_on_this_overmap_count,
                               int op_city_size, int max_city_size,
                               bool use_random_cities, bool atlas_world,
                               const point_abs_omt &atlas_origin )
{
    // place a seed for num_cities_on_this_overmap cities, and maybe one more
    while( om.cities.size() < num_cities_on_this_overmap_count && !city_candidates.empty() ) {
        city tmp( SNIPPET.expand( city_settings.name_snippet, om.world() ) );
        tmp.pos_om = om.pos();
        if( use_random_cities ) {
            // randomly make some cities smaller or larger
            int size = ccb::sim::random::range( om.world(),  op_city_size - 1, max_city_size );
            if( ccb::sim::random::chance( om.world(),  3 ) ) { // 33% tiny
                size = size * 1 / 3;
            } else if( ccb::sim::random::chance( om.world(),  2 ) ) { // 33% small
                size = size * 2 / 3;
            } else if( ccb::sim::random::chance( om.world(),  2 ) ) { // 17% large
                size = size * 3 / 2;
            } else {           // 17% huge
                size = size * 2;
            }
            // Ensure that cities are at least size 2, as city of size 1 is just a crossroad with no buildings at all
            size = std::max( size, 2 );
            size = std::min( size, 55 );
            // TODO: put cities closer to the edge when they can span overmaps
            // don't draw cities across the edge of the map, they will get clipped
            const tripoint_om_omt selected_point = random_entry_removed( om.world(),  city_candidates );
            if( atlas_world ) {
                size = std::min( std::max( op_city_size, 2 ),
                                 north_america::rural_town_size( atlas_origin + selected_point.xy().raw() ) );
            }
            // remove candidates within 2 tiles of selection
            for( const tripoint_om_omt &remove_radius : points_in_radius( selected_point, 2 ) ) {
                std::vector<tripoint_om_omt>::iterator removed_point =
                    std::find( city_candidates.begin(), city_candidates.end(), remove_radius );
                if( removed_point != city_candidates.end() ) {
                    city_candidates.erase( removed_point );
                }
            }

            om.ter_set( selected_point, oter_road_nesw ); // every city starts with an intersection
            city_tiles.insert( selected_point.xy() );
            tmp.pos = selected_point.xy();
            tmp.size = size;
        } else {
            tmp = random_entry( om.world(),  cities_to_place );
            om.ter_set( tripoint_om_omt( tmp.pos, 0 ), oter_road_nesw );
            city_tiles.insert( tmp.pos );
        }

        om.cities.push_back( tmp );
    }
}
} // namespace

void overmap::place_cities()
{
    const region_settings_city &city_settings = settings->get_settings_city();
    int op_city_spacing = city_settings.city_spacing;
    int op_city_size = city_settings.city_size;
    int max_urbanity = settings->max_urban;
    if( op_city_size <= 0 ) {
        return;
    }
    // make sure city size adjust is never high enough to drop op_city_size below 2
    int city_size_adjust = std::min( urbanity - static_cast<int>( forestosity / 2.0f ),
                                     -1 * op_city_size + 2 );
    int city_space_adjust = urbanity / 2;
    int max_city_size = std::min( op_city_size + city_size_adjust, op_city_size * max_urbanity );
    if( max_city_size < op_city_size ) {
        // funny things happen if max_city_size is less than op_city_size.
        max_city_size = op_city_size;
    }
    if( op_city_spacing > 0 ) {
        city_space_adjust = std::min( city_space_adjust, op_city_spacing - 2 );
        op_city_spacing = op_city_spacing - city_space_adjust + static_cast<int>( forestosity );
    }
    // make sure not to get too extreme on the spacing if you go way far.
    op_city_spacing = std::min( op_city_spacing, 10 );

    // spacing dictates how much of the map is covered in cities
    //   city  |  cities  |   size N cities per overmap
    // spacing | % of map |  2  |  4  |  8  |  12 |  16
    //     0   |   ~99    |2025 | 506 | 126 |  56 |  31
    //     1   |    50    |1012 | 253 |  63 |  28 |  15
    //     2   |    25    | 506 | 126 |  31 |  14 |   7
    //     3   |    12    | 253 |  63 |  15 |   7 |   3
    //     4   |     6    | 126 |  31 |   7 |   3 |   1
    //     5   |     3    |  63 |  15 |   3 |   1 |   0
    //     6   |     1    |  31 |   7 |   1 |   0 |   0
    //     7   |     0    |  15 |   3 |   0 |   0 |   0
    //     8   |     0    |   7 |   1 |   0 |   0 |   0

    const double omts_per_overmap = OMAPX * OMAPY;
    const double city_map_coverage_ratio = 1.0 / std::pow( 2.0, op_city_spacing );
    const double omts_per_city = ( op_city_size * 2 + 1 ) * ( max_city_size * 2 + 1 ) * 3 / 4.0;

    const bool atlas_world = north_america::active( world() );
    const point_abs_omt atlas_origin = project_to<coords::omt>( pos() );
    if( atlas_world ) {
        place_atlas_cities( *this, city_tiles, atlas_origin );
        mark_city_tiles_dirty();
        if( !cities.empty() ) {
            return;
        }
    }
    const bool use_random_cities = city::get_all().empty();

    int num_cities_on_this_overmap = 0;
    std::vector<city> cities_to_place;

    if( !use_random_cities ) {
        // how many predetermined cities on this overmap?
        for( const city &c : city::get_all() ) {
            if( c.pos_om == pos() ) {
                num_cities_on_this_overmap++;
                cities_to_place.emplace_back( c );
            }
        }
    } else {
        // Random cities if no cities were defined in regional settings
        const double density = atlas_world ? north_america::rural_city_multiplier( pos() ) : 1.0;
        num_cities_on_this_overmap = roll_remainder( world(),  density * omts_per_overmap *
                                     city_map_coverage_ratio / omts_per_city );
    }

    if( num_cities_on_this_overmap == 0 && !city_settings.is_megacity ) {
        return;
    }
    if( city_settings.is_megacity ) {
        place_megacity_quads( *this, city_tiles, city_settings );
        mark_city_tiles_dirty();
        return;
    }

    tripoint_range city_candidates_range = points_in_radius_where(
            tripoint_om_omt( OMAPX / 2, OMAPY / 2, 0 ),
    OMAPX / 2 - ( atlas_world ? 10 : max_city_size ), [&]( const tripoint_om_omt & p ) {
        return ter( p ) == settings->default_oter[OVERMAP_DEPTH] &&
               ( !atlas_world || north_america::rural_population_band( atlas_origin + p.xy().raw() ) > 0 );
    } );
    std::vector<tripoint_om_omt> city_candidates( city_candidates_range.begin(),
            city_candidates_range.end() );

    place_overmap_city_seeds( *this, city_tiles, city_settings, city_candidates, cities_to_place,
                              num_cities_on_this_overmap, op_city_size, max_city_size,
                              use_random_cities, atlas_world, atlas_origin );
    mark_city_tiles_dirty();
}

namespace
{
using north_america::urban_zone;

using ccb::internal::overmap_city::atlas_lot;
using ccb::internal::overmap_city::atlas_max_infill_depth;
using ccb::internal::overmap_city::place_atlas_service_lanes;
using ccb::internal::overmap_city::populate_atlas_neighborhood_lots;
using ccb::internal::overmap_city::region_profile_for;
using ccb::internal::overmap_city::trim_unbuilt_urban_stubs;
using ccb::internal::overmap_city::urban_cell;
using ccb::internal::overmap_city::urban_region_profile;

struct urban_center {
    point offset;
    int radius;
    urban_zone zone;
};

std::optional<urban_zone> mapped_neighborhood( const north_america::place &place, point local )
{
    // Offsets are approximate OMTs from the atlas city point.
    static constexpr std::array<urban_center, 7> new_york = { {
            { { -8, -10 }, 44, urban_zone::downtown }, // Midtown
            { { -100, 205 }, 38, urban_zone::downtown }, // Lower Manhattan
            { { -20, 282 }, 32, urban_zone::downtown }, // Downtown Brooklyn
            { { 132, 36 }, 28, urban_zone::downtown }, // Long Island City
            { { -57, 96 }, 18, urban_zone::institutional }, // Washington Square
            { { 74, -253 }, 23, urban_zone::institutional }, // Morningside Heights
            { { 35, 242 }, 27, urban_zone::industrial }, // Brooklyn Navy Yard
        }
    };
    static constexpr std::array<urban_center, 3> winnipeg = { {
            { { 93, -23 }, 29, urban_zone::downtown },
            { { 48, -19 }, 21, urban_zone::institutional }, // University of Winnipeg
            { { 363, 177 }, 55, urban_zone::industrial }, // St. Boniface Industrial Park
        }
    };
    const auto match = [&]( const auto & centers ) -> std::optional<urban_zone> {
        for( const urban_center &center : centers )
        {
            if( square_dist( local, center.offset ) < center.radius ) {
                return center.zone;
            }
        }
        return std::nullopt;
    };
    if( place.name == "New York" ) {
        return match( new_york );
    }
    if( place.name == "Winnipeg" ) {
        return match( winnipeg );
    }
    return std::nullopt;
}

urban_zone neighborhood_zone( const north_america::place &place, point_abs_omt location,
                              const std::array<north_america::city_zone_center, 4> &centers,
                              bool near_arterial, bool dense, bool near_highway_edge )
{
    const point local = location.raw() - place.position.raw();
    if( const std::optional<urban_zone> mapped = mapped_neighborhood( place, local ) ) {
        return *mapped;
    }
    for( const north_america::city_zone_center &center : centers ) {
        if( square_dist( location, center.center ) < center.radius ) {
            return center.zone;
        }
    }
    // Larger metros host a secondary logistics/industrial cluster on the opposite outer flank
    // and selective industrial pockets along outer highway corridors (matching real metro layouts).
    if( place.population >= 80000 ) {
        const north_america::city_zone_center &downtown = centers[0];
        const north_america::city_zone_center &primary_ind = centers[3];
        const point mirror = place.position.raw() * 2 - primary_ind.center.raw();
        const int sec_radius = std::clamp( primary_ind.radius, 7, 22 );
        if( square_dist( location, point_abs_omt( mirror ) ) < sec_radius &&
            square_dist( location, downtown.center ) >= downtown.radius + 4 ) {
            return urban_zone::industrial;
        }
        if( near_highway_edge && !dense &&
            square_dist( location, downtown.center ) >= downtown.radius + 8 ) {
            const int qx = ( location.x() >= 0 ? location.x() / 12 : ( location.x() - 11 ) / 12 );
            const int qy = ( location.y() >= 0 ? location.y() / 12 : ( location.y() - 11 ) / 12 );
            const unsigned h = static_cast<std::uint32_t>( qx ) * 73856093U ^
                               static_cast<std::uint32_t>( qy ) * 19349663U ^
                               static_cast<std::uint32_t>( place.position.x() ) * 83492791U;
            if( ( h % 3U ) == 0U ) {
                return urban_zone::industrial;
            }
        }
    }
    // High streets extend the commercial district along major roads. Other
    // blocks outside the main employment and institutional areas are residential.
    const north_america::city_zone_center &market = centers[1];
    return near_arterial && ( dense || square_dist( location, market.center ) < market.radius * 3 ) ?
           urban_zone::commercial : urban_zone::housing;
}

template<typename NearStreetFn>
int compute_lot_infill_depth( const overmap &om, const tripoint_om_omt &p,
                              const NearStreetFn &near_street,
                              om_direction::type &entrance_out )
{
    int depth = atlas_max_infill_depth + 1;
    for( const om_direction::type dir : om_direction::all ) {
        const point_rel_omt delta = om_direction::displace( dir );
        tripoint_om_omt next = p + delta;
        for( int distance = 2; distance < depth; ++distance ) {
            next = next + delta;
            if( !overmap::inbounds( next ) || om.ter( next )->is_water() ) {
                break;
            }
            if( near_street( next ) ) {
                depth = distance;
                entrance_out = dir;
                break;
            }
        }
    }
    return depth;
}

bool is_bridgehead_ground( const oter_id &terrain )
{
    static const oter_type_str_id bridgehead( "bridgehead_ground" );
    return terrain->get_type_id() == bridgehead;
}

void reserve_atlas_bridgehead_lots(
    const overmap &om,
    const std::shared_ptr<const std::vector<unsigned char>> &blocked_shared,
    std::vector<unsigned char> &blocked_owned )
{
    // Copy-on-write: non-bridge overmaps avoid copying the 32 KB footprint grid.
    for( int y = 0; y < OMAPY; ++y ) {
        for( int x = 0; x < OMAPX; ++x ) {
            const tripoint_om_omt bridgehead( x, y, 0 );
            if( !is_bridgehead_ground( om.ter( bridgehead ) ) ) {
                continue;
            }
            if( blocked_owned.empty() ) {
                blocked_owned = *blocked_shared;
            }
            for( const om_direction::type dir : om_direction::all ) {
                const tripoint_om_omt lot = bridgehead + om_direction::displace( dir );
                if( overmap::inbounds( lot ) ) {
                    blocked_owned[urban_cell( lot.xy() )] = 1;
                }
            }
        }
    }
}

void collect_atlas_district_lots(
    const overmap &om, const north_america::urban_district &district, const city &town,
    const point_abs_omt &origin, const point &start, const point &stop,
    const overmap_special_id &regional_house, const overmap_connection &road,
    const std::vector<north_america::road_cell> &streets,
    const std::vector<unsigned char> &blocked_roads, bool mapped_highways,
    const std::unordered_map<tripoint_om_omt, overmap_special_id> &special_placements,
    std::unordered_set<point_om_omt> &city_tiles,
    std::vector<const north_america::place *> &owners,
    std::vector<atlas_lot> &fronts,
    std::vector<atlas_lot> &lane_housing,
    std::array < std::vector<atlas_lot>, atlas_max_infill_depth - 1 > &interiors )
{
    const north_america::place &owner = north_america::cities()[district.city_index];
    const auto &zoning = north_america::city_zone_centers( district.city_index );
    const auto near_street = [&]( const tripoint_om_omt & p ) {
        return overmap::inbounds( p ) && !is_bridgehead_ground( om.ter( p ) ) &&
               ( road.has( om.ter( p ) ) || north_america::is_avenue_flank( om.ter( p ) ) ) &&
               ( !mapped_highways || om.ter( p )->has_flag( oter_flags::bridge ) ||
                 !om.cached_controlled_highway( origin + p.xy().raw(), true ) );
    };

    for( int y = std::max( start.y, 0 ); y < std::min( stop.y, OMAPY ); ++y ) {
        for( int x = std::max( start.x, 0 ); x < std::min( stop.x, OMAPX ); ++x ) {
            const tripoint_om_omt p( x, y, 0 );
            const oter_id existing = om.ter( p );
            const point_abs_omt absolute = origin + p.xy().raw();
            const int development = north_america::urban_density( district, absolute );
            if( road.has( existing ) || existing->is_road() || north_america::is_avenue_flank( existing ) ||
                ( blocked_roads[y * OMAPX + x] != 0 && development > 0 ) ) {
                city_tiles.insert( p.xy() );
                continue;
            }
            if( !overmap_location_land->test( existing ) || existing->is_water() ||
                special_placements.count( p ) ) {
                continue;
            }
            if( development == 0 ) {
                continue;
            }
            owners[urban_cell( p.xy() )] = &owner;
            if( development < 100 && ccb::sim::random::range( om.world(), 1, 100 ) > development ) {
                continue;
            }
            atlas_lot lot{ p, &town, regional_house, urban_zone::housing };
            lot.dense = development >= 75 && north_america::population_band( absolute ) >= 5;
            bool near_arterial = false;
            for( om_direction::type dir : om_direction::all ) {
                const tripoint_om_omt next = p + om_direction::displace( dir );
                if( near_street( next ) ) {
                    lot.entrances[lot.frontage++] = dir;
                    near_arterial |= streets[urban_cell( next.xy() )].street ==
                                     north_america::urban_road::arterial ||
                                     north_america::is_avenue_flank( om.ter( next ) );
                }
            }
            bool near_highway_edge = false;
            if( mapped_highways ) {
                for( int hy = -2; hy <= 2 && !near_highway_edge; ++hy ) {
                    for( int hx = -2; hx <= 2 && !near_highway_edge; ++hx ) {
                        near_highway_edge = om.cached_controlled_highway(
                                                absolute + point( hx, hy ), true );
                    }
                }
            }
            lot.zone = neighborhood_zone( owner, absolute, zoning, near_arterial, lot.dense,
                                          near_highway_edge );
            if( lot.zone == urban_zone::housing ) {
                lane_housing.push_back( lot );
            }
            if( lot.frontage ) {
                fronts.push_back( lot );
                continue;
            }
            const int depth = compute_lot_infill_depth( om, p, near_street, lot.entrances[0] );
            if( depth <= atlas_max_infill_depth ) {
                interiors[depth - 2].push_back( lot );
            }
        }
    }
}
} // namespace

void overmap::build_atlas_neighborhoods( const overmap_connection &road,
        const std::vector<north_america::road_cell> &streets )
{
    const point_abs_omt origin = global_base_point();
    const auto &districts = north_america::urban_districts_in( pos() );
    if( districts.empty() || cities.empty() ) {
        return;
    }

    const bool mapped_highways = settings->place_roads || settings->overmap_highway.has_value();
    const bool city_streets = settings->city_spec && settings->get_settings_city().city_size > 0;
    const std::shared_ptr<const std::vector<unsigned char>> blocked_shared =
                cached_building_blocked_road_grid( mapped_highways, city_streets );
    std::vector<unsigned char> blocked_owned;
    reserve_atlas_bridgehead_lots( *this, blocked_shared, blocked_owned );
    const std::vector<unsigned char> &blocked_roads =
        blocked_owned.empty() ? *blocked_shared : blocked_owned;

    std::vector<const north_america::place *> owners( OMAPX * OMAPY );
    std::unordered_map<const north_america::place *, urban_region_profile> city_profiles;
    std::vector<atlas_lot> fronts;
    std::vector<atlas_lot> lane_housing;
    std::array < std::vector<atlas_lot>, atlas_max_infill_depth - 1 > interiors;
    const int step = north_america::urban_district_size();

    for( const north_america::urban_district &district : districts ) {
        const point center = district.center.raw() - origin.raw();
        const point start = center - point( step / 2, step / 2 );
        const point stop = start + point( step, step );
        const tripoint_om_omt local_center( std::clamp( center.x, 1, OMAPX - 2 ),
                                            std::clamp( center.y, 1, OMAPY - 2 ), 0 );
        const city &town = get_nearest_city( local_center );
        if( !town ) {
            continue;
        }
        const north_america::place &owner = north_america::cities()[district.city_index];
        const std::string_view jurisdiction = north_america::jurisdiction_at(
                project_to<coords::ms>( origin + local_center.xy().raw() ) );
        city_profiles.try_emplace( &owner, region_profile_for( jurisdiction, owner.name ) );
        const overmap_special_id regional_house = north_america::regional_house_for( jurisdiction );
        collect_atlas_district_lots( *this, district, town, origin, start, stop, regional_house,
                                     road, streets, blocked_roads, mapped_highways,
                                     overmap_special_placements, city_tiles,
                                     owners, fronts, lane_housing, interiors );
    }

    if( blocked_owned.empty() ) {
        blocked_owned = *blocked_shared;
    }
    place_atlas_service_lanes( *this, origin, owners, fronts, lane_housing, blocked_owned );
    populate_atlas_neighborhood_lots( *this, settings->get_settings_city(), origin, mapped_highways,
                                      districts, city_profiles, blocked_owned,
                                      overmap_special_placements, owners, city_tiles,
                                      fronts, lane_housing, interiors );
    trim_unbuilt_urban_stubs( *this, origin, streets, overmap_special_placements, city_tiles,
                              settings->default_oter[OVERMAP_DEPTH], mapped_highways, city_streets );
    mark_city_tiles_dirty();
}

