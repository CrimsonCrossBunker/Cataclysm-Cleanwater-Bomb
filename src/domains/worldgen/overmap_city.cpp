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

using ccb::internal::overmap_city::atlas_lot;
using ccb::internal::overmap_city::atlas_max_infill_depth;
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

void reserve_atlas_bridgehead_lots( const overmap &om, std::vector<unsigned char> &blocked_roads )
{
    // The fallback crossing generator can place bridgeheads without a mapped span.
    for( int y = 0; y < OMAPY; ++y ) {
        for( int x = 0; x < OMAPX; ++x ) {
            const tripoint_om_omt bridgehead( x, y, 0 );
            if( !is_bridgehead_ground( om.ter( bridgehead ) ) ) {
                continue;
            }
            for( const om_direction::type dir : om_direction::all ) {
                const tripoint_om_omt lot = bridgehead + om_direction::displace( dir );
                if( overmap::inbounds( lot ) ) {
                    blocked_roads[urban_cell( lot.xy() )] = 1;
                }
            }
        }
    }
}

bool can_join_atlas_lane( const overmap &om, const tripoint_om_omt &p,
                          const std::vector<unsigned char> &blocked_roads,
                          om_direction::type arm )
{
    const oter_id street = om.ter( p );
    const om_direction::type right = om_direction::turn_right( arm );
    const std::size_t perpendicular = om_lines::set_segment( om_lines::set_segment( 0, right ),
                                      om_direction::opposite( right ) );
    return street->get_type_id() == oter_type_road &&
           !blocked_roads[urban_cell( p.xy() )] &&
           !om.is_atlas_road_reserved( p ) &&
           !om.ter( p + tripoint::above )->has_flag( oter_flags::bridge ) &&
           street->get_line() == perpendicular;
}

constexpr int max_service_lane_length = 10;

struct service_lane_run {
    int length = 0;
    int residential_length = 0;
    int paired_lots = 0;
};

service_lane_run trace_atlas_service_lane( const overmap &om, const point_abs_omt &origin,
        tripoint_om_omt first, om_direction::type arm,
        const std::vector<const north_america::place *> &owners,
        const std::vector<unsigned char> &blocked_roads, const std::vector<bool> &housing )
{
    static const oter_type_str_id lane( "atlas_service_lane" );
    const auto *owner = owners[urban_cell( first.xy() )];
    const point_rel_omt step = om_direction::displace( arm );
    const point_rel_omt side = om_direction::displace( om_direction::turn_right( arm ) );
    service_lane_run run;
    for( tripoint_om_omt p = first; run.length < max_service_lane_length && overmap::inbounds( p, 2 );
         p = p + step ) {
        const int index = urban_cell( p.xy() );
        if( owners[index] != owner || blocked_roads[index] || om.is_atlas_road_reserved( p ) ||
            om.ter( p )->is_road() || om.ter( p + side )->is_road() || om.ter( p - side )->is_road() ||
            om.ter( p + side * 2 )->get_type_id() == lane ||
            om.ter( p - side * 2 )->get_type_id() == lane ||
            north_america::road_edge_grade( om.world(), origin + ( p - step ).xy().raw(),
                                            origin + p.xy().raw() ) > 0.10 ) {
            break;
        }
        const int left = urban_cell( ( p - side ).xy() );
        const int right = urban_cell( ( p + side ).xy() );
        if( housing[left] && housing[right] && owners[left] == owner && owners[right] == owner ) {
            run.residential_length = run.length + 1;
            ++run.paired_lots;
        }
        ++run.length;
    }
    return run;
}

void place_atlas_service_lanes( overmap &om, const point_abs_omt &origin,
                                const std::vector<const north_america::place *> &owners,
                                const std::vector<atlas_lot> &fronts,
                                const std::vector<atlas_lot> &lane_housing,
                                std::vector<unsigned char> &blocked_roads )
{
    static const oter_type_str_id lane( "atlas_service_lane" );
    if( !lane.is_valid() ) {
        return;
    }
    std::vector<bool> housing( OMAPX * OMAPY, false );
    for( const atlas_lot &lot : lane_housing ) {
        housing[urban_cell( lot.pos.xy() )] = true;
    }
    std::vector<bool> eligible( OMAPX * OMAPY, false );
    for( const atlas_lot &lot : fronts ) {
        eligible[urban_cell( lot.pos.xy() )] = lot.dense &&
                ( lot.zone == urban_zone::housing || lot.zone == urban_zone::commercial );
    }
    for( const atlas_lot &lot : fronts ) {
        const tripoint_om_omt first = lot.pos;
        if( !eligible[urban_cell( first.xy() )] ) {
            continue;
        }
        for( const om_direction::type arm : om_direction::all ) {
            const point_rel_omt step = om_direction::displace( arm );
            const om_direction::type opposite = om_direction::opposite( arm );
            const tripoint_om_omt start = first - step;
            if( !overmap::inbounds( first, 2 ) || !can_join_atlas_lane( om, start, blocked_roads, arm ) ) {
                continue;
            }
            const service_lane_run run = trace_atlas_service_lane( om, origin, first, arm, owners,
                                         blocked_roads, housing );
            const tripoint_om_omt next_street = first + step * run.length;
            const bool through = run.length >= 2 && overmap::inbounds( next_street ) &&
                                 eligible[urban_cell( ( next_street - step ).xy() )] &&
                                 can_join_atlas_lane( om, next_street, blocked_roads, opposite ) &&
                                 north_america::road_edge_grade( om.world(),
                                         origin + ( next_street - step ).xy().raw(),
                                         origin + next_street.xy().raw() ) <= 0.10;
            // Interior lanes can end after their two rows of lots instead of
            // needing a second street. A fixed length limit is not a block edge.
            const bool residential_end = run.residential_length >= 3 &&
                                         run.residential_length < max_service_lane_length &&
                                         run.paired_lots * 3 >= run.residential_length * 2;
            if( !through && !residential_end ) {
                continue;
            }
            const tripoint_om_omt end = through ? next_street : first + step * run.residential_length;
            const oter_id surface = lane->get_rotated( arm );
            for( tripoint_om_omt p = first; p != end; p = p + step ) {
                om.ter_set( p, surface );
                blocked_roads[urban_cell( p.xy() )] = 1;
            }
            om.ter_set( start, oter_type_road->get_linear( om_lines::set_segment( om.ter( start )->get_line(),
                        arm ) ) );
            if( through ) {
                om.ter_set( end, oter_type_road->get_linear( om_lines::set_segment( om.ter( end )->get_line(),
                            opposite ) ) );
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
                 !north_america::controlled_highway_at( om.world(), origin + p.xy().raw(), true ) );
    };

    for( int y = std::max( start.y, 0 ); y < std::min( stop.y, OMAPY ); ++y ) {
        for( int x = std::max( start.x, 0 ); x < std::min( stop.x, OMAPX ); ++x ) {
            const tripoint_om_omt p( x, y, 0 );
            const oter_id existing = om.ter( p );
            if( road.has( existing ) || existing->is_road() || north_america::is_avenue_flank( existing ) ||
                blocked_roads[y * OMAPX + x] != 0 ) {
                city_tiles.insert( p.xy() );
                continue;
            }
            if( !overmap_location_land->test( existing ) || existing->is_water() ||
                special_placements.count( p ) ) {
                continue;
            }
            const point_abs_omt absolute = origin + p.xy().raw();
            const int development = north_america::urban_density( district, absolute );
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
            lot.zone = neighborhood_zone( owner, absolute, zoning, near_arterial, lot.dense );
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
    std::vector<unsigned char> blocked_roads =
        north_america::building_blocked_road_footprint( world(), origin, OMAPX, OMAPY,
                mapped_highways, city_streets );
    reserve_atlas_bridgehead_lots( *this, blocked_roads );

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

    place_atlas_service_lanes( *this, origin, owners, fronts, lane_housing, blocked_roads );
    populate_atlas_neighborhood_lots( *this, settings->get_settings_city(), origin, mapped_highways,
                                      districts, city_profiles, blocked_roads,
                                      overmap_special_placements, owners, city_tiles,
                                      fronts, lane_housing, interiors );
    trim_unbuilt_urban_stubs( *this, origin, streets, overmap_special_placements, city_tiles,
                              settings->default_oter[OVERMAP_DEPTH], mapped_highways, city_streets );
}

