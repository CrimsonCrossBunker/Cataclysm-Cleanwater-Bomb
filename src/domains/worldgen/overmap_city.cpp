#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <functional>
#include <initializer_list>
#include <iterator>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

#include "domains/worldgen/city.h"
#include "domains/systems/common_types.h"
#include "domains/systems/coordinates.h"
#include "domains/map/cuboid_rectangle.h"
#include "domains/systems/debug.h"
#include "domains/map/flood_fill.h"
#include "domains/map/line.h"
#include "domains/map/map_iterator.h"
#include "domains/map/map_scale_constants.h"
#include "domains/worldgen/north_america.h"
#include "domains/worldgen/north_america_ecology.h"
#include "domains/worldgen/north_america_transport.h"
#include "domains/worldgen/omdata.h"
#include "domains/worldgen/overmap.h"
#include "domains/worldgen/overmap_connection.h"
#include "domains/worldgen/overmap_location.h"
#include "domains/systems/overmapbuffer.h"
#include "domains/map/point.h"
#include "domains/worldgen/regional_settings.h"
#include "domains/systems/rng.h"
#include "sim/world/world_runtime.h"
#include "domains/map/simple_pathfinding.h"
#include "domains/systems/text_snippets.h"
#include "domains/systems/type_id.h"


static const oter_str_id oter_road_nesw( "road_nesw" );
static const oter_type_str_id oter_type_road( "road" );

static const overmap_location_id overmap_location_land( "land" );

static const overmap_special_id overmap_special_abandonedwarehouse_1( "abandonedwarehouse_1" );
static const overmap_special_id overmap_special_apartments_con_new( "apartments_con_new" );
static const overmap_special_id overmap_special_apartments_mod_new( "apartments_mod_new" );
static const overmap_special_id overmap_special_bank( "bank" );
static const overmap_special_id overmap_special_bank_1( "bank_1" );
static const overmap_special_id overmap_special_house_01( "house_01" );
static const overmap_special_id overmap_special_house_02( "house_02" );
static const overmap_special_id overmap_special_house_03( "house_03" );
static const overmap_special_id overmap_special_house_gardener( "house_gardener" );
static const overmap_special_id overmap_special_museum( "museum" );
static const overmap_special_id overmap_special_office_cubical( "office_cubical" );
static const overmap_special_id overmap_special_office_doctor( "office_doctor" );
static const overmap_special_id overmap_special_office_skyscraper( "office_skyscraper" );
static const overmap_special_id overmap_special_office_tower( "office_tower" );
static const overmap_special_id overmap_special_office_tower_large( "office_tower_large" );
static const overmap_special_id overmap_special_park( "park" );
static const overmap_special_id overmap_special_park_5( "park_5" );
static const overmap_special_id overmap_special_park_7( "park_7" );
static const overmap_special_id overmap_special_parking_lot_2x2( "parking_lot_2x2" );
static const overmap_special_id overmap_special_playground( "playground" );
static const overmap_special_id overmap_special_public_works( "public_works" );
static const overmap_special_id overmap_special_recyclecenter( "recyclecenter" );
static const overmap_special_id overmap_special_s_bookstore( "s_bookstore" );
static const overmap_special_id overmap_special_s_clothes( "s_clothes" );
static const overmap_special_id overmap_special_s_garage( "s_garage" );
static const overmap_special_id overmap_special_s_garage_1( "s_garage_1" );
static const overmap_special_id overmap_special_s_grocery( "s_grocery" );
static const overmap_special_id overmap_special_s_hardware( "s_hardware" );
static const overmap_special_id overmap_special_s_library( "s_library" );
static const overmap_special_id overmap_special_s_library_2( "s_library_2" );
static const overmap_special_id overmap_special_s_pharm( "s_pharm" );
static const overmap_special_id overmap_special_s_restaurant( "s_restaurant" );
static const overmap_special_id overmap_special_s_restaurant_fast( "s_restaurant_fast" );
static const overmap_special_id overmap_special_school( "school" );
static const overmap_special_id overmap_special_shopping_plaza( "shopping_plaza" );
static const overmap_special_id overmap_special_small_office( "small_office" );
static const overmap_special_id overmap_special_small_storage_units( "small_storage_units" );
static const overmap_special_id overmap_special_storage_units_medium( "storage_units_medium" );
static const overmap_special_id overmap_special_urban_35_hospital( "urban_35_hospital" );
static const overmap_special_id
overmap_special_urban_9_house_garage_loft( "urban_9_house_garage_loft" );
static const overmap_special_id overmap_special_urban_library( "urban_library" );
static const overmap_special_id overmap_special_warehouse( "warehouse" );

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
            if( !overmap::inbounds( p, 1 ) || om.ter( p )->is_water() || city_tiles.count( candidate ) ) {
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
    for( const north_america::urban_district &district : districts ) {
        if( project_to<coords::om>( district.center ) == om.pos() ) {
            add_atlas_city( north_america::cities()[district.city_index], district.center,
                            district_size, true );
        }
    }
    // An overmap can contain the edge of a built-up area without containing
    // any district centre. Give that settlement a local anchor only if needed.
    for( const north_america::urban_district &district : districts ) {
        if( project_to<coords::om>( district.center ) == om.pos() ) {
            continue;
        }
        const north_america::place &place = north_america::cities()[district.city_index];
        if( std::none_of( om.cities.begin(), om.cities.end(), [&]( const city & c ) {
        return c.name == place.name;
    } ) ) {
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
}

namespace
{
using north_america::urban_zone;

struct urban_buildings {
    std::vector<overmap_special_id> large;
    std::vector<overmap_special_id> small;
};

const urban_buildings &buildings_for( urban_zone zone )
{
    static const std::array<urban_buildings, 5> buildings = { {
            {   {
                    overmap_special_apartments_mod_new, overmap_special_apartments_con_new,
                    overmap_special_urban_9_house_garage_loft
                },
                {
                    overmap_special_house_01, overmap_special_house_02,
                    overmap_special_house_03, overmap_special_house_gardener
                }
            },
            {   { overmap_special_parking_lot_2x2, overmap_special_shopping_plaza },
                {
                    overmap_special_s_grocery, overmap_special_s_restaurant,
                    overmap_special_s_bookstore, overmap_special_s_clothes,
                    overmap_special_s_pharm, overmap_special_s_hardware
                }
            },
            {   {
                    overmap_special_office_tower, overmap_special_office_skyscraper,
                    overmap_special_office_tower_large, overmap_special_apartments_mod_new
                },
                {
                    overmap_special_small_office, overmap_special_office_cubical,
                    overmap_special_bank, overmap_special_bank_1,
                    overmap_special_s_restaurant_fast
                }
            },
            {   { overmap_special_public_works, overmap_special_storage_units_medium },
                {
                    overmap_special_warehouse, overmap_special_abandonedwarehouse_1,
                    overmap_special_s_garage, overmap_special_s_garage_1,
                    overmap_special_recyclecenter, overmap_special_small_storage_units
                }
            },
            {   {
                    overmap_special_school, overmap_special_urban_library,
                    overmap_special_urban_35_hospital
                },
                {
                    overmap_special_s_library, overmap_special_s_library_2,
                    overmap_special_museum, overmap_special_office_doctor,
                    overmap_special_playground
                }
            },
        }
    };
    return buildings[static_cast<std::size_t>( zone )];
}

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
                              bool near_arterial, bool dense )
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
    // High streets extend the commercial district along major roads. Other
    // blocks outside the main employment and institutional areas are residential.
    const north_america::city_zone_center &market = centers[1];
    return near_arterial && ( dense || square_dist( location, market.center ) < market.radius * 3 ) ?
           urban_zone::commercial : urban_zone::housing;
}

struct atlas_lot {
    tripoint_om_omt pos;
    const city *town;
    overmap_special_id regional_house;
    urban_zone zone;
    std::array<om_direction::type, 4> entrances = {};
    unsigned frontage = 0;
    bool dense = false;
};

int urban_cell( const point_om_omt &p )
{
    return p.y() * OMAPX + p.x();
}

constexpr int atlas_max_infill_depth = 4;

void collect_atlas_district_lots(
    const overmap &om, const north_america::urban_district &district, const city &town,
    const point_abs_omt &origin, const point &start, const point &stop,
    const overmap_special_id &regional_house, const overmap_connection &road,
    const std::vector<north_america::road_cell> &streets,
    const std::unordered_map<tripoint_om_omt, overmap_special_id> &special_placements,
    std::unordered_set<point_om_omt> &city_tiles,
    std::vector<const north_america::place *> &owners,
    std::vector<atlas_lot> &fronts,
    std::array < std::vector<atlas_lot>, atlas_max_infill_depth - 1 > &interiors )
{
    const north_america::place &owner = north_america::cities()[district.city_index];
    const auto &zoning = north_america::city_zone_centers( district.city_index );
    const auto near_street = [&]( const tripoint_om_omt & p ) {
        return overmap::inbounds( p ) &&
               ( road.has( om.ter( p ) ) || north_america::is_avenue_flank( om.ter( p ) ) );
    };

    for( int y = std::max( start.y, 1 ); y < std::min( stop.y, OMAPY - 1 ); ++y ) {
        for( int x = std::max( start.x, 1 ); x < std::min( stop.x, OMAPX - 1 ); ++x ) {
            const tripoint_om_omt p( x, y, 0 );
            const oter_id existing = om.ter( p );
            if( road.has( existing ) || north_america::is_avenue_flank( existing ) ) {
                city_tiles.insert( p.xy() );
                continue;
            }
            if( !overmap_location_land->test( existing ) || existing->is_water() ||
                special_placements.count( p ) ) {
                continue;
            }
            owners[urban_cell( p.xy() )] = &owner;
            const point_abs_omt absolute = origin + p.xy().raw();
            atlas_lot lot{ p, &town, regional_house, urban_zone::housing };
            lot.dense = north_america::population_band( absolute ) >= 5;
            bool near_arterial = false;
            for( om_direction::type dir : om_direction::all ) {
                const point_rel_omt delta = om_direction::displace( dir );
                const tripoint_om_omt next = p + delta;
                if( near_street( next ) ) {
                    lot.entrances[lot.frontage++] = dir;
                    near_arterial |= streets[urban_cell( next.xy() )].street ==
                                     north_america::urban_road::arterial ||
                                     north_america::is_avenue_flank( om.ter( next ) );
                }
            }
            lot.zone = neighborhood_zone( owner, absolute, zoning, near_arterial, lot.dense );
            if( lot.frontage ) {
                fronts.push_back( lot );
                continue;
            }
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
                        lot.entrances[0] = dir;
                        break;
                    }
                }
            }
            if( depth <= atlas_max_infill_depth ) {
                interiors[depth - 2].push_back( lot );
            }
        }
    }
}

bool try_place_atlas_special(
    overmap &om, const atlas_lot &lot, const overmap_special_id &id,
    om_direction::type direction,
    const std::unordered_map<tripoint_om_omt, overmap_special_id> &special_placements,
    const std::vector<const north_america::place *> &owners,
    std::unordered_set<point_om_omt> &city_tiles,
    std::unordered_map<const city *, std::unordered_set<overmap_special_id>> &placed_unique,
    std::unordered_map<overmap_special_id, std::vector<tripoint_rel_omt>> &footprints )
{
    if( id.is_null() || !id.is_valid() || city_tiles.count( lot.pos.xy() ) ) {
        return false;
    }
    const overmap_special &special = *id;
    const bool city_unique = special.has_flag( "CITY_UNIQUE" );
    if( ( city_unique && placed_unique[lot.town].count( id ) ) ||
        !special.get_constraints().city_size.contains( lot.town->size ) ) {
        return false;
    }
    auto [footprint, first_visit] = footprints.try_emplace( id );
    if( first_visit ) {
        for( const overmap_special_locations &entry : special.required_locations() ) {
            footprint->second.push_back( entry.p );
        }
    }
    for( const tripoint_rel_omt &offset : footprint->second ) {
        const tripoint_om_omt tile = lot.pos + om_direction::rotate( offset, direction );
        if( !overmap::inbounds( tile, 1 ) || special_placements.count( tile ) ||
            ( offset.z() == 0 && ( city_tiles.count( tile.xy() ) ||
                                   owners[urban_cell( tile.xy() )] != owners[urban_cell( lot.pos.xy() )] ) ) ) {
            return false;
        }
    }
    if( !om.can_place_special( special, lot.pos, direction, false ) ) {
        return false;
    }
    for( const tripoint_om_omt &used : om.place_special( special, lot.pos, direction,
            *lot.town, false, false ) ) {
        city_tiles.insert( used.xy() );
    }
    if( city_unique ) {
        placed_unique[lot.town].insert( id );
    }
    return true;
}

void populate_atlas_neighborhood_lots(
    overmap &om, const region_settings_city &city_spec,
    const std::unordered_map<tripoint_om_omt, overmap_special_id> &special_placements,
    const std::vector<const north_america::place *> &owners,
    std::unordered_set<point_om_omt> &city_tiles,
    std::vector<atlas_lot> &fronts,
    const std::array < std::vector<atlas_lot>, atlas_max_infill_depth - 1 > &interiors )
{
    std::unordered_map<const city *, std::unordered_set<overmap_special_id>> placed_unique;
    std::unordered_map<overmap_special_id, std::vector<tripoint_rel_omt>> footprints;
    const auto try_place = [&]( const atlas_lot & lot, const overmap_special_id & id,
    om_direction::type direction ) {
        return try_place_atlas_special( om, lot, id, direction, special_placements, owners,
                                        city_tiles, placed_unique, footprints );
    };

    std::shuffle( fronts.begin(), fronts.end(), ccb::sim::random::engine( om.world() ) );
    for( const atlas_lot &lot : fronts ) {
        // Buildings with a larger footprint get first choice of contiguous lots.
        const int frequency = lot.zone == urban_zone::downtown ? 4 : lot.dense ? 8 : 14;
        if( !ccb::sim::random::chance( om.world(),  frequency ) || city_tiles.count( lot.pos.xy() ) ) {
            continue;
        }
        const auto &large = buildings_for( lot.zone ).large;
        const overmap_special_id &building = random_entry( om.world(),  large );
        for( unsigned i = 0; i < lot.frontage; ++i ) {
            if( try_place( lot, building, lot.entrances[i] ) ) {
                break;
            }
        }
    }

    for( const atlas_lot &lot : fronts ) {
        if( city_tiles.count( lot.pos.xy() ) ) {
            continue;
        }
        const om_direction::type dir = lot.entrances[ccb::sim::random::range( om.world(),  0,
                                                                lot.frontage - 1 )];
        const bool mixed_housing = ( lot.zone == urban_zone::commercial ||
                                     lot.zone == urban_zone::institutional ) && ccb::sim::random::chance( om.world(),  5 );
        const urban_zone use = mixed_housing ? urban_zone::housing : lot.zone;
        const bool housing = use == urban_zone::housing;
        if( ccb::sim::random::chance( om.world(),  26 ) &&
            try_place( lot, city_spec.pick_park( om.world() ), dir ) ) {
            continue;
        }
        if( housing && ccb::sim::random::chance( om.world(),  3 ) &&
            try_place( lot, lot.regional_house, dir ) ) {
            continue;
        }
        if( ccb::sim::random::chance( om.world(),  3 ) && ( housing || use == urban_zone::commercial ) &&
            try_place( lot, housing ? city_spec.pick_house( om.world() ) : city_spec.pick_shop( om.world() ),
                       dir ) ) {
            continue;
        }
        const auto &small = buildings_for( use ).small;
        const int first = ccb::sim::random::range( om.world(),  0, static_cast<int>( small.size() ) - 1 );
        for( std::size_t i = 0; i < small.size(); ++i ) {
            if( try_place( lot, small[( first + i ) % small.size()], dir ) ) {
                break;
            }
        }
    }

    static const std::array<overmap_special_id, 3> green_space = {
        overmap_special_park, overmap_special_park_5, overmap_special_park_7
    };
    // Work from the front toward the backs of developed blocks. Do not turn
    // large gaps between streets or unserved shoreline into planned grounds.
    for( const auto &lots : interiors ) {
        for( const atlas_lot &lot : lots ) {
            const auto facing = lot.entrances[0];
            if( city_tiles.count( ( lot.pos + om_direction::displace( facing ) ).xy() ) ) {
                try_place( lot, random_entry( om.world(),  green_space ), facing );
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

    std::vector<const north_america::place *> owners( OMAPX * OMAPY );
    std::vector<atlas_lot> fronts;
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
        const overmap_special_id regional_house = north_america::regional_house_for(
                    north_america::jurisdiction_at( project_to<coords::ms>( origin + local_center.xy().raw() ) ) );
        collect_atlas_district_lots( *this, district, town, origin, start, stop, regional_house,
                                     road, streets, overmap_special_placements, city_tiles,
                                     owners, fronts, interiors );
    }

    populate_atlas_neighborhood_lots( *this, settings->get_settings_city(),
                                      overmap_special_placements, owners, city_tiles,
                                      fronts, interiors );
}

