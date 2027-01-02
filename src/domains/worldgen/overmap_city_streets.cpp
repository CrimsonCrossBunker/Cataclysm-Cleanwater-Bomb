#include <algorithm>
#include <bitset>
#include <cstddef>
#include <functional>
#include <initializer_list>
#include <iterator>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <unordered_set>
#include <vector>

#include "domains/worldgen/city.h"
#include "domains/systems/common_types.h"
#include "domains/worldgen/overmap_speculative_prefetch.h"
#include "domains/systems/coordinates.h"
#include "domains/map/cuboid_rectangle.h"
#include "domains/systems/debug.h"
#include "domains/map/flood_fill.h"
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
#include "sim/world/world_runtime.h"
#include "domains/map/simple_pathfinding.h"
#include "domains/systems/text_snippets.h"
#include "domains/systems/type_id.h"


static const oter_str_id oter_road_nesw_manhole( "road_nesw_manhole" );

static const oter_type_str_id oter_type_road( "road" );

static const overmap_special_id
overmap_special_house_regional_mexican_patio( "house_regional_mexican_patio" );
static const overmap_special_id overmap_special_house_regional_ranch( "house_regional_ranch" );

static constexpr int BUILDINGCHANCE = 4;

static pf::directed_path<point_om_omt> straight_path( const point_om_omt &source,
        om_direction::type dir, size_t len )
{
    pf::directed_path<point_om_omt> res;
    if( len == 0 ) {
        return res;
    }
    point_om_omt p = source;
    res.nodes.reserve( len );
    for( size_t i = 0; i + 1 < len; ++i ) {
        res.nodes.emplace_back( p, dir );
        p += om_direction::displace( dir );
    }
    res.nodes.emplace_back( p, om_direction::type::invalid );
    return res;
}

namespace ccb::internal::overmap_city
{
namespace
{
bool can_join_atlas_lane( const overmap &om, const tripoint_om_omt &p,
                          const std::vector<unsigned char> &blocked_roads,
                          om_direction::type arm )
{
    const oter_id street = om.ter( p );
    const om_direction::type right = om_direction::turn_right( arm );
    const std::size_t perpendicular = om_lines::set_segment( om_lines::set_segment( 0, right ),
                                      om_direction::opposite( right ) );
    const auto is_junction = [&om]( const tripoint_om_omt & adjacent ) {
        return overmap::inbounds( adjacent ) &&
               om.ter( adjacent )->get_type_id() == oter_type_road &&
               std::bitset<4>( om.ter( adjacent )->get_line() ).count() >= 3;
    };
    const point_rel_omt side = om_direction::displace( right );
    return street->get_type_id() == oter_type_road &&
           !blocked_roads[urban_cell( p.xy() )] &&
           !om.is_atlas_road_reserved( p ) &&
           !om.ter( p + tripoint::above )->has_flag( oter_flags::bridge ) &&
           street->get_line() == perpendicular &&
           !is_junction( p + side ) && !is_junction( p - side );
}

constexpr int max_service_lane_length = 10;

struct service_lane_run {
    int length = 0;
    int residential_length = 0;
    int paired_lots = 0;
};

service_lane_run trace_atlas_service_lane( const overmap &om,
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
            om.cached_cardinal_edge_grade( ( p - step ).xy(), p.xy() ) > 0.10 ) {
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
} // namespace

void place_atlas_service_lanes( overmap &om, const point_abs_omt &origin,
                                const std::vector<const north_america::place *> &owners,
                                const std::vector<atlas_lot> &fronts,
                                const std::vector<atlas_lot> &lane_housing,
                                std::vector<unsigned char> &blocked_roads )
{
    static const oter_type_str_id lane( "atlas_service_lane" );
    ( void )origin;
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
            const service_lane_run run = trace_atlas_service_lane( om, first, arm, owners,
                                         blocked_roads, housing );
            const tripoint_om_omt next_street = first + step * run.length;
            const bool through = run.length >= 2 && overmap::inbounds( next_street ) &&
                                 eligible[urban_cell( ( next_street - step ).xy() )] &&
                                 can_join_atlas_lane( om, next_street, blocked_roads, opposite ) &&
                                 om.cached_cardinal_edge_grade( ( next_street - step ).xy(),
                                         next_street.xy() ) <= 0.10;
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
} // namespace ccb::internal::overmap_city

overmap_special_id north_america::regional_house_for( std::string_view jurisdiction )
{
    static const auto styles = [] {
        std::unordered_map<std::string_view, overmap_special_id> result;
        const auto add = [&]( const char *house, std::initializer_list<std::string_view> areas )
        {
            for( const std::string_view area : areas ) {
                result.emplace( area, overmap_special_id( house ) );
            }
        };
        add( "house_regional_cape_cod", { "US-CT", "US-MA", "US-ME", "US-NH", "US-RI", "US-VT",
                                          "CA-NB", "CA-NL", "CA-NS", "CA-PE"
                                        } );
        add( "house_regional_craftsman", { "US-CA", "US-OR", "US-WA", "CA-BC" } );
        add( "house_regional_shotgun", { "US-AL", "US-GA", "US-LA", "US-MS", "US-SC" } );
        add( "house_regional_prairie", { "US-AK", "US-MN", "US-MT", "US-ND", "US-NE", "US-SD",
                                         "CA-AB", "CA-MB", "CA-NT", "CA-NU", "CA-SK", "CA-YT"
                                       } );
        add( "house_regional_brick_bungalow", { "US-IA", "US-IL", "US-IN", "US-MI", "US-MO",
                                                "US-NJ", "US-NY", "US-OH", "US-PA", "US-WI", "CA-ON"
                                              } );
        add( "house_regional_adobe", { "US-AZ", "US-NM", "MX-CHH", "MX-COA", "MX-SON" } );
        add( "house_regional_quebec", { "CA-QC" } );
        return result;
    }();
    const auto found = styles.find( jurisdiction );
    if( found != styles.end() ) {
        return found->second;
    }
    const std::string_view country = jurisdiction.substr( 0, 3 );
    if( country == "MX-" ) {
        return overmap_special_house_regional_mexican_patio;
    }
    if( country == "US-" ) {
        return overmap_special_house_regional_ranch;
    }
    return overmap_special_id::NULL_ID();
}

void overmap::build_cities()
{

    const overmap_connection_id &overmap_connection_intra_city_road =
        settings->overmap_connection.intra_city_road_connection;
    const overmap_connection &local_road( *overmap_connection_intra_city_road );
    const bool atlas = north_america::active( world() );
    const auto origin = project_to<coords::omt>( pos() );

    for( const city &c : cities ) {
        if( atlas && north_america::in_urban_footprint( origin + c.pos.raw() ) ) {
            continue;
        }
        const om_direction::type start_dir = om_direction::random( world() );
        om_direction::type cur_dir = start_dir;

        // Track placed CITY_UNIQUE buildings
        std::unordered_set<overmap_special_id> placed_unique_buildings;
        // place streets in all cardinal directions from central intersection
        do {
            build_city_street( local_road, c.pos, c.size, cur_dir, c, placed_unique_buildings );
        } while( ( cur_dir = om_direction::turn_right( cur_dir ) ) != start_dir );
    }
    if( !atlas ) {
        flood_fill_city_tiles();
    }
}

overmap_special_id overmap::pick_random_building_to_place( int town_dist, int town_size,
        const std::unordered_set<overmap_special_id> &placed_unique_buildings,
        const tripoint_om_omt &building_pos, bool try_regional_house ) const
{
    const region_settings_city &city_spec = settings->get_settings_city();
    int shop_radius = city_spec.shop_radius;
    int park_radius = city_spec.park_radius;

    int shop_sigma = city_spec.shop_sigma;
    int park_sigma = city_spec.park_sigma;

    //Normally distribute shops and parks
    //Clamp at 1/2 radius to prevent houses from spawning in the city center.
    //Parks are nearly guaranteed to have a non-zero chance of spawning anywhere in the city.
    int shop_normal = shop_radius;
    if( shop_sigma > 0 ) {
        shop_normal = std::max( shop_normal, static_cast<int>( normal_roll( world(),  shop_radius,
                                shop_sigma ) ) );
    }
    int park_normal = park_radius;
    if( park_sigma > 0 ) {
        park_normal = std::max( park_normal, static_cast<int>( normal_roll( world(),  park_radius,
                                park_sigma ) ) );
    }
    if( try_regional_house && town_dist >= std::max( shop_normal, park_normal ) &&
        north_america::active( world() ) && ccb::sim::random::chance( world(),  3 ) ) {
        const point_abs_omt placement = project_to<coords::omt>( pos() ) + building_pos.xy().raw();
        const point_abs_ms center = project_to<coords::ms>( placement ) + point( SEEX, SEEY );
        const overmap_special_id house = north_america::regional_house_for(
                                             north_america::jurisdiction_at( center ) );
        if( !house.is_null() && house.is_valid() ) {
            return house;
        }
    }
    auto building_type_to_pick = [&]() {
        if( shop_normal > town_dist ) {
            return std::mem_fn( &region_settings_city::pick_shop );
        } else if( park_normal > town_dist ) {
            return std::mem_fn( &region_settings_city::pick_park );
        } else {
            return std::mem_fn( &region_settings_city::pick_house );
        }
    };
    const bool atlas_shops = north_america::active( world() ) && shop_normal > town_dist;
    const ccb::internal::overmap_city::urban_region_profile rural_profile =
    [&]() -> ccb::internal::overmap_city::urban_region_profile {
        if( !atlas_shops )
        {
            return {};
        }
        const point_abs_omt placement = project_to<coords::omt>( pos() ) + building_pos.xy().raw();
        const point_abs_ms center = project_to<coords::ms>( placement ) + point( SEEX, SEEY );
        return ccb::internal::overmap_city::region_profile_for(
                   north_america::jurisdiction_at( center ), {} );
    }();
    auto pick_building = building_type_to_pick();
    for( int attempt = 0; attempt < 24; ++attempt ) {
        const overmap_special_id ret =
            ( atlas_shops && !ccb::sim::random::chance( world(), 8 ) ) ?
            ccb::internal::overmap_city::pick_regional_retail(
                world(), rural_profile, ccb::internal::overmap_city::urban_zone::commercial,
                false, true ) :
            pick_building( city_spec, world() );
        if( ret.is_null() ) {
            return ret;
        }
        if( atlas_shops && rural_profile.gun_scale == 0 &&
            ( ret == overmap_special_id( "s_gun_a" ) || ret == overmap_special_id( "s_gun_b" ) ||
              ret == overmap_special_id( "mil_surplus" ) || ret == overmap_special_id( "s_hunting" ) ||
              ret == overmap_special_id( "pawn" ) ) ) {
            continue;
        }
        bool existing_unique;
        if( ret->has_flag( "CITY_UNIQUE" ) ) {
            existing_unique = placed_unique_buildings.find( ret ) != placed_unique_buildings.end();
        } else if( ret->has_flag( "GLOBALLY_UNIQUE" ) || ret->has_flag( "OVERMAP_UNIQUE" ) ) {
            if( spec_ctx_ != nullptr ) {
                existing_unique = spec_ctx_->contains_unique_special( ret );
            } else {
                const ccb::sim::WorldRuntime *const wr = world();
                existing_unique = wr != nullptr && wr->overmaps() != nullptr &&
                                  wr->overmaps()->contains_unique_special( ret );
            }
        } else {
            existing_unique = false;
        }
        if( !existing_unique && ret->get_constraints().city_size.contains( town_size ) ) {
            return ret;
        }
    }
    return overmap_special_id::NULL_ID();
}

void overmap::place_building( const tripoint_om_omt &p, om_direction::type dir, const city &town,
                              std::unordered_set<overmap_special_id> &placed_unique_buildings )
{
    const tripoint_om_omt building_pos = p + om_direction::displace( dir );
    const om_direction::type building_dir = om_direction::opposite( dir );
    const bool atlas_active = north_america::active( world() );
    const bool mapped_highways = settings->place_roads || settings->overmap_highway.has_value();
    const bool city_streets = settings->city_spec && settings->get_settings_city().city_size > 0;
    const auto origin = project_to<coords::omt>( pos() );
    if( atlas_active ) {
        if( mapped_highways && !ter( p )->has_flag( oter_flags::bridge ) &&
            cached_controlled_highway( origin + p.xy().raw(), city_streets ) ) {
            return;
        }
        if( cached_building_blocked_road( origin + building_pos.xy().raw(),
                                          mapped_highways, city_streets ) ) {
            return;
        }
        if( north_america::in_urban_footprint( origin + town.pos.raw() ) &&
            !north_america::in_urban_footprint( origin + building_pos.xy().raw() ) ) {
            return;
        }
    }

    const int town_dist = ( trig_dist( building_pos.xy(), town.pos ) * 100 ) / std::max( town.size, 1 );

    for( size_t retries = 10; retries > 0; --retries ) {
        const overmap_special_id building_tid = pick_random_building_to_place( town_dist, town.size,
                                                placed_unique_buildings, building_pos, retries == 10 );
        if( building_tid.is_null() ) {
            return;
        }
        if( atlas_active ) {
            const auto &fixed = building_tid->required_locations();
            const bool overlaps_road = std::any_of( fixed.begin(), fixed.end(),
            [&]( const overmap_special_locations & elem ) {
                if( elem.p.z() != 0 ) {
                    return false;
                }
                const tripoint_om_omt tile = building_pos + om_direction::rotate( elem.p, building_dir );
                return cached_building_blocked_road( origin + tile.xy().raw(),
                                                     mapped_highways, city_streets );
            } );
            if( overlaps_road ) {
                continue;
            }
        }
        if( can_place_special( *building_tid, building_pos, building_dir, false ) ) {
            std::vector<tripoint_om_omt> used_tripoints = place_special( *building_tid, building_pos,
                    building_dir, town, false, false );
            for( const tripoint_om_omt &p : used_tripoints ) {
                city_tiles.insert( p.xy() );
            }
            if( !used_tripoints.empty() ) {
                mark_city_tiles_dirty();
            }
            if( building_tid->has_flag( "CITY_UNIQUE" ) ) {
                placed_unique_buildings.emplace( building_tid );
            }
            break;
        }
    }
}

pf::directed_path<point_om_omt> overmap::lay_out_street( const overmap_connection &connection,
        const point_om_omt &source, om_direction::type dir, size_t len, bool bounded_urban )
{
    const int &highway_width = settings->overmap_highway ?
                               settings->get_settings_highway().width_of_segments : 0;
    const auto origin = project_to<coords::omt>( pos() );
    auto valid_placement = [this, bounded_urban, origin]( const overmap_connection & connection,
                           const tripoint_om_omt pos,
    om_direction::type dir ) {
        if( !inbounds( pos, 1 ) ) {
            return false;  // Don't approach overmap bounds.
        }
        if( bounded_urban && !north_america::in_urban_footprint( origin + pos.xy().raw() ) ) {
            return false;
        }
        const oter_id &ter_id = ter( pos );
        if( north_america::active( world() ) && !ter_id->is_highway_reserved() &&
            !north_america::dry_road_site( world(), origin + pos.xy().raw() ) ) {
            return false;
        }
        // TODO: Make it so the city picks a bridge direction ( ns or ew ) and allows bridging over rivers in that direction with the same logic as highways
        if( ter_id->is_river() || ter_id->is_ravine() || ter_id->is_ravine_edge() ||
            ter_id->is_highway() || ter_id->is_highway_reserved() || !connection.pick_subtype_for( ter_id ) ) {
            return false;
        }
        int collisions = 0;

        for( const tripoint_om_omt &checkp : points_in_radius( pos, 1 ) ) {
            if( checkp != pos + om_direction::displace( dir, 1 ) &&
                checkp != pos + om_direction::displace( om_direction::opposite( dir ), 1 ) &&
                checkp != pos ) {
                if( ter( checkp )->get_type_id() == oter_type_road ) {
                    //Stop roads from running right next to each other
                    if( collisions >= 2 ) {
                        return false;
                    }
                    collisions++;
                }
            }
        }

        return true;
    };

    const tripoint_om_omt from( source, 0 );
    // See if we need to take another one-tile "step" further.
    const tripoint_om_omt en_pos = from + om_direction::displace( dir, len + 1 );
    if( inbounds( en_pos, 1 ) && connection.has( ter( en_pos ) ) ) {
        ++len;
    }
    size_t actual_len = 0;
    bool checked_highway = false;

    while( actual_len < len ) {
        const tripoint_om_omt pos = from + om_direction::displace( dir, actual_len );
        if( !valid_placement( connection, pos, dir ) ) {
            break;
        }
        const oter_id &ter_id = ter( pos );
        if( actual_len > 0 && north_america::elevation_active( world() ) &&
            !ter_id->is_highway_reserved() ) {
            const tripoint_om_omt prev = pos - om_direction::displace( dir, 1 );
            if( !ter( prev )->is_highway_reserved() &&
                cached_cardinal_edge_grade( prev.xy(), pos.xy() ) > 0.14 ) {
                break;
            }
        }
        if( ter_id->is_highway_reserved() ) {
            if( !checked_highway ) {
                // Break if parallel to the highway direction
                if( are_parallel( dir, ter_id.obj().get_dir() ) ) {
                    break;
                }
                const tripoint_om_omt pos_after_highway = pos + om_direction::displace( dir, highway_width );
                // Ensure we can pass fully through
                if( !valid_placement( connection, pos_after_highway, dir ) ) {
                    break;
                }
                checked_highway = true;
            }
            // Prevent stopping under highway
            if( actual_len == len - 1 ) {
                ++len;
            }
        }

        city_tiles.insert( pos.xy() );
        mark_city_tiles_dirty();
        ++actual_len;
        if( actual_len > 1 && connection.has( ter_id ) ) {
            break;  // Stop here.
        }
    }
    return straight_path( source, dir, actual_len );
}

void overmap::build_city_street(
    const overmap_connection &connection, const point_om_omt &p, int cs, om_direction::type dir,
    const city &town, std::unordered_set<overmap_special_id> &placed_unique_buildings, int block_width )
{
    int c = cs;
    int croad = cs;

    if( dir == om_direction::type::invalid ) {
        debugmsg( "Invalid road direction." );
        return;
    }
    const bool bounded_urban = north_america::active( world() ) &&
                               north_america::in_urban_footprint( project_to<coords::omt>( pos() ) +
                                       town.pos.raw() );
    const pf::directed_path<point_om_omt> street_path = lay_out_street( connection, p, dir, cs + 1,
            bounded_urban );

    if( street_path.nodes.size() <= 1 ) {
        return; // Don't bother.
    }
    // Build the actual street.
    build_connection( connection, street_path, 0 );
    // Grow in the stated direction, sprouting off sub-roads and placing buildings as we go.
    const auto from = std::next( street_path.nodes.begin() );
    const auto to = street_path.nodes.end();

    //Alternate wide and thin blocks
    int new_width = block_width == 2 ? ccb::sim::random::range( world(),  3, 5 ) : 2;

    for( auto iter = from; iter != to; ++iter ) {
        --c;

        const tripoint_om_omt rp( iter->pos, 0 );
        if( c >= 2 && c < croad - block_width ) {
            croad = c;
            int left = cs - ccb::sim::random::range( world(),  1, 3 );
            int right = cs - ccb::sim::random::range( world(),  1, 3 );

            //Remove 1 length road nubs
            if( left == 1 ) {
                left++;
            }
            if( right == 1 ) {
                right++;
            }

            build_city_street( connection, iter->pos, left, om_direction::turn_left( dir ),
                               town, placed_unique_buildings, new_width );

            build_city_street( connection, iter->pos, right, om_direction::turn_right( dir ),
                               town, placed_unique_buildings, new_width );

            const oter_id &oter = ter( rp );
            // TODO: Get rid of the hardcoded terrain ids.
            if( ccb::sim::random::chance( world(),  2 ) && oter->get_line() == 15 &&
                oter->type_is( oter_type_id( "road" ) ) ) {
                ter_set( rp, oter_road_nesw_manhole.id() );
            }
        }

        if( !ccb::sim::random::chance( world(),  BUILDINGCHANCE ) ) {
            place_building( rp, om_direction::turn_left( dir ), town, placed_unique_buildings );
        }
        if( !ccb::sim::random::chance( world(),  BUILDINGCHANCE ) ) {
            place_building( rp, om_direction::turn_right( dir ), town, placed_unique_buildings );
        }
    }

    // If we're big, make a right turn at the edge of town.
    // Seems to make little neighborhoods.
    cs -= ccb::sim::random::range( world(),  1, 3 );

    if( cs >= 2 && c == 0 ) {
        const auto &last_node = street_path.nodes.back();
        const om_direction::type rnd_dir = om_direction::turn_random( dir, world() );
        build_city_street( connection, last_node.pos, cs, rnd_dir, town, placed_unique_buildings );
        if( ccb::sim::random::chance( world(),  5 ) ) {
            build_city_street( connection, last_node.pos, cs, om_direction::opposite( rnd_dir ),
                               town, placed_unique_buildings, new_width );
        }
    }
}

void overmap::clear_cities()
{
    cities.clear();
}


bool overmap::is_in_city( const tripoint_om_omt &p ) const
{
    if( !city_tiles.empty() ) {
        return city_tiles.find( p.xy() ) != city_tiles.end();
    } else {
        // Legacy handling
        return distance_to_city( p ) == 0;
    }
}

std::optional<int> overmap::distance_to_city( const tripoint_om_omt &p,
        int max_dist_to_check ) const
{
    if( !city_tiles.empty() ) {
        for( int i = 0; i <= max_dist_to_check; i++ ) {
            for( const tripoint_om_omt &tile : closest_points_first( p, i, i ) ) {
                if( is_in_city( tile ) ) {
                    return i;
                }
            }
        }
    } else {
        // Legacy handling
        const city &nearest_city = get_nearest_city( p );
        if( !!nearest_city ) {
            // 0 if within city (get_distance_from already subtracts nearest_city.size)
            return nearest_city.get_distance_from( p );
        }
    }
    return {};
}

std::optional<int> overmap::approx_distance_to_city( const tripoint_om_omt &p,
        int max_dist_to_check ) const
{
    std::optional<int> ret;
    for( const city &elem : cities ) {
        const int dist = elem.get_distance_from( p );
        if( dist == 0 ) {
            return 0;
        }
        if( dist <= max_dist_to_check ) {
            ret = ret.has_value() ? std::min( ret.value(), dist ) : dist;
        }
    }
    return ret;
}

void overmap::flood_fill_city_tiles()
{
    std::unordered_set<point_om_omt> visited;
    // simplifies bounds checking
    const half_open_rectangle<point_om_omt> omap_bounds( point_om_omt( 0, 0 ), point_om_omt( OMAPX,
            OMAPY ) );

    // Look through every point on the overmap
    for( int y = 0; y < OMAPY; y++ ) {
        for( int x = 0; x < OMAPX; x++ ) {
            point_om_omt checked( x, y );
            // If we already looked at it in a previous flood-fill, ignore it
            if( visited.find( checked ) != visited.end() ) {
                continue;
            }
            // Is the area connected to this point enclosed by city_tiles?
            bool enclosed = true;
            // Predicate for flood-fill. Also detects if any point flood-filled to borders the edge
            // of the overmap and is thus not enclosed
            const auto is_unchecked = [&enclosed, &omap_bounds, this]( const point_om_omt & pt ) {
                if( city_tiles.find( pt ) != city_tiles.end() ) {
                    return false;
                }
                // We hit the edge of the overmap! We're free!
                if( !omap_bounds.contains( pt ) ) {
                    enclosed = false;
                    return false;
                }
                return true;
            };
            // All the points connected to this point that aren't part of a city
            std::vector<point_om_omt> area =
                ff::point_flood_fill_4_connected<std::vector>( checked, visited, is_unchecked );
            if( !enclosed ) {
                continue;
            }
            // They are enclosed, and so should be considered part of the city.
            city_tiles.reserve( city_tiles.size() + area.size() );
            for( const point_om_omt &pt : area ) {
                city_tiles.insert( pt );
            }
            if( !area.empty() ) {
                mark_city_tiles_dirty();
            }
        }
    }
}
