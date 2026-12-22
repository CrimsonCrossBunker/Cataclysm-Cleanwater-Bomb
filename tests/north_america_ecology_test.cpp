#include "cata_catch.h"

#include <algorithm>
#include <memory>

#include "domains/systems/cata_scope_helpers.h"
#include "game.h"
#include "domains/game/sim_world.h"
#include "domains/systems/coordinates.h"
#include "legacy_frontends/legacy_world_globals.h"
#include "domains/worldgen/north_america.h"
#include "domains/worldgen/north_america_ecology.h"
#include "domains/worldgen/north_america_transport.h"
#include "domains/worldgen/omdata.h"
#include "domains/worldgen/overmap.h"
#include "overmap_test_helpers.h"
#include "domains/systems/overmapbuffer.h"
#include "domains/systems/rng.h"

TEST_CASE( "north_america_geographic_vegetation_and_population", "[north_america]" )
{
    const point_abs_omt winnipeg( -75949, -46747 );
    const point_abs_omt tucson( -151555, 13001 );
    const point_abs_omt fairbanks( -122921, -178545 );
    const point_abs_omt nunavut( -25769, -154568 );
    CHECK( north_america::ecoregion_code( winnipeg ) == "9.2" );
    CHECK( north_america::ecoregion_code( tucson ) == "10.2" );
    CHECK( north_america::ecoregion_code( fairbanks ) == "3.1" );
    CHECK( north_america::forest_adjustment( fairbanks ) > north_america::forest_adjustment(
               winnipeg ) );
    CHECK( north_america::rural_city_multiplier( project_to<coords::om>( winnipeg + point( 600,
            0 ) ) ) > north_america::rural_city_multiplier( project_to<coords::om>( nunavut ) ) );
}

TEST_CASE( "north_america_uses_footprints_and_limits_remote_town_sizes", "[north_america]" )
{
    const point_abs_om winnipeg = project_to<coords::om>( point_abs_omt( -75949, -46747 ) );
    const auto &districts = north_america::urban_districts_in( winnipeg );
    REQUIRE( !districts.empty() );
    CHECK( north_america::in_urban_footprint( districts.front().center ) );
    CHECK( north_america::rural_town_size( districts.front().center ) == 0 );

    const auto &places = north_america::cities();
    const auto churchill = std::find_if( places.begin(),
    places.end(), []( const north_america::place & p ) {
        return p.name == "Churchill";
    } );
    REQUIRE( churchill != places.end() );
    const int city_size = north_america::named_city_size( churchill->population );
    for( int east = -720; east <= 720; east += 120 ) {
        for( int north = -720; north <= 720; north += 120 ) {
            CHECK( north_america::rural_town_size( churchill->position + point( east, north ) ) < city_size );
        }
    }
}

TEST_CASE( "north_america_zones_all_large_atlas_cities", "[north_america][worldgen]" )
{
    using north_america::urban_zone;
    const auto &places = north_america::cities();
    for( std::size_t index = 0; index < places.size(); ++index ) {
        const auto &place = places[index];
        if( place.population < north_america::minimum_zoned_population ) {
            continue;
        }
        CAPTURE( place.name, place.region );
        const auto &zones = north_america::city_zone_centers( index );
        if( place.country == "Mexico" && place.region == "Sonora" && place.name == "Mazatl\u00e1n" ) {
            CHECK( zones[0].radius == 0 );
            continue;
        }
        REQUIRE( zones[0].zone == urban_zone::downtown );
        CHECK( zones[1].zone == urban_zone::commercial );
        CHECK( zones[2].zone == urban_zone::institutional );
        CHECK( zones[3].zone == urban_zone::industrial );
        for( const auto &zone : zones ) {
            CHECK( zone.radius > 0 );
            CHECK( north_america::in_urban_footprint( zone.center ) );
            const auto &districts = north_america::urban_districts_in(
                                        project_to<coords::om>( zone.center ) );
            CHECK( std::any_of( districts.begin(), districts.end(), [&]( const auto & district ) {
                return district.city_index == index &&
                       square_dist( district.center, zone.center ) <
                       north_america::urban_district_size() / 2;
            } ) );
        }
    }
}

TEST_CASE( "north_america_plans_connected_street_classes", "[north_america]" )
{
    using north_america::urban_road;
    const point_abs_omt center = GENERATE( point_abs_omt( -9451, 7811 ),
                                           point_abs_omt( -76078, -46705 ) );
    const point_abs_omt origin = center - point( 20, 20 );
    constexpr int width = 41;
    const auto area = north_america::road_network( origin, width, width );
    const auto at = [&]( int x, int y ) -> const north_america::road_cell & {
        return area[y * width + x];
    };
    CHECK( at( 20, 20 ).street == urban_road::arterial );
    for( const urban_road street : {
             urban_road::local, urban_road::collector, urban_road::arterial
         } ) {
        CHECK( std::count_if( area.begin(), area.end(), [street]( const north_america::road_cell & cell ) {
            return cell.street == street;
        } ) > 8 );
    }
    int junctions = 0;
    for( int y = 0; y < width - 1; ++y ) {
        for( int x = 0; x < width - 1; ++x ) {
            const std::size_t links = at( x, y ).connections;
            const std::size_t kind = om_lines::all[links].mapgen;
            if( at( x, y ).street == urban_road::local &&
                ( kind == 1 || kind == 3 || kind == 4 ) ) {
                ++junctions;
            }
            CHECK( om_lines::has_segment( links, om_direction::type::east ) ==
                   om_lines::has_segment( at( x + 1, y ).connections, om_direction::type::west ) );
            CHECK( om_lines::has_segment( links, om_direction::type::south ) ==
                   om_lines::has_segment( at( x, y + 1 ).connections, om_direction::type::north ) );
        }
    }
    CHECK( junctions > 15 );
    for( int offset = 0; offset < width; ++offset ) {
        const auto single = north_america::road_network( origin + point( 20, offset ), 1, 1 ).front();
        CHECK( single.connections == at( 20, offset ).connections );
        CHECK( single.street == at( 20, offset ).street );
    }
}

TEST_CASE( "winnipeg_city_blocks_fill_across_a_whole_overmap", "[north_america][worldgen]" )
{
    const restore_on_out_of_scope saved_mode( g->sim_world().north_america_world );
    // NOLINTNEXTLINE(cata-determinism)
    const restore_on_out_of_scope saved_rng( rng_get_engine() );
    g->sim_world().north_america_world = true;
    rng_set_engine_seed( 1320 );
    const point_abs_om location = project_to<coords::om>( point_abs_omt( -76078, -46705 ) );
    const auto om = std::make_unique<overmap>( overmap_buffer, location );
    REQUIRE( overmap_test_helper::generate_atlas_streets_and_buildings( *om ) );

    const overmap_location_id land( "land" );
    const point_abs_omt origin = project_to<coords::omt>( location );
    const oter_type_str_id road( "road" );
    const oter_id flank_ns = north_america::avenue_flank( true );
    const oter_id flank_ew = north_america::avenue_flank( false );
    const oter_id hw_flank_ns = north_america::wide_highway_flank( true );
    const oter_id hw_flank_ew = north_america::wide_highway_flank( false );
    REQUIRE( flank_ns );
    REQUIRE( flank_ew );
    REQUIRE( hw_flank_ns );
    REQUIRE( hw_flank_ew );
    int widened = 0;
    int contiguous_widened = 0;
    for( int start = 5; start + 20 < OMAPY; start += 20 ) {
        int developed = 0;
        int vacant = 0;
        for( int y = start; y < start + 20; ++y ) {
            for( int x = 1; x < OMAPX - 1; ++x ) {
                const tripoint_om_omt p( x, y, 0 );
                const oter_id terrain = om->ter( p );
                const bool is_vertical_flank = terrain == flank_ns || terrain == hw_flank_ns;
                const bool is_horizontal_flank = terrain == flank_ew || terrain == hw_flank_ew;
                if( is_vertical_flank || is_horizontal_flank ) {
                    ++widened;
                    const bool vertical = is_vertical_flank;
                    const oter_id core( vertical ? "road_ns" : "road_ew" );
                    const point lateral = vertical ? point::west : point::north;
                    const oter_id left_ter = om->ter( p + lateral );
                    const oter_id right_ter = om->ter( p - lateral );
                    CHECK( ( left_ter == core || right_ter == core || left_ter->is_road() ||
                             right_ter->is_road() || left_ter == terrain || right_ter == terrain ) );
                    const point step = vertical ? point::north : point::east;
                    const oter_id prev_step = om->ter( p - step );
                    const oter_id next_step = om->ter( p + step );
                    const bool contiguous = prev_step == terrain || next_step == terrain;
                    if( contiguous ) {
                        ++contiguous_widened;
                    }
                    if( terrain == flank_ns || terrain == flank_ew ) {
                        CHECK( contiguous );
                    } else {
                        const auto continues_corridor = [&]( const oter_id & next_ter ) {
                            return next_ter == terrain || next_ter->is_road() ||
                                   next_ter->has_flag( oter_flags::bridge ) ||
                                   next_ter->get_type_id().str().rfind( "bridgehead", 0 ) == 0;
                        };
                        CHECK( ( continues_corridor( prev_step ) || continues_corridor( next_step ) ) );
                    }
                    continue;
                }
                if( !north_america::in_urban_footprint( origin + p.xy().raw() ) ||
                    terrain->is_water() || terrain->type_is( road ) ) {
                    continue;
                }
                if( land->test( terrain ) ) {
                    ++vacant;
                } else {
                    ++developed;
                }
            }
        }
        CAPTURE( start, developed, vacant );
        REQUIRE( developed + vacant > 100 );
        CHECK( developed > vacant * 2 );
    }
    CHECK( widened > 0 );
    CHECK( contiguous_widened > widened / 2 );
}

TEST_CASE( "atlas_special_placement_does_not_generate_neighbor_overmaps",
           "[north_america][worldgen]" )
{
    const restore_on_out_of_scope saved_mode( g->sim_world().north_america_world );
    const restore_on_out_of_scope saved_rng( rng_get_engine() );
    g->sim_world().north_america_world = true;
    rng_set_engine_seed( 1326 );

    const point_abs_om origin( -951, 582 );
    auto om = std::make_unique<overmap>( overmap_buffer, origin );
    const oter_id water( "ocean_surface" );
    for( int y = 0; y < OMAPY; ++y ) {
        for( int x = 0; x < OMAPX; ++x ) {
            om->ter_set( { x, y, 0 }, water );
        }
    }

    const overmap_special_id motel( "Motel" );
    REQUIRE( motel.is_valid() );
    REQUIRE( motel->get_constraints().occurrences.min > 0 );
    overmap_special_batch specials( origin, { &motel.obj() } );
    const auto count_before = overmap_buffer.global_state.overmap_count;
    overmap_test_helper::place_specials( *om, specials );
    CHECK( overmap_buffer.global_state.overmap_count == count_before );
    REQUIRE( !specials.empty() );
    CHECK( specials.begin()->instances_placed == 0 );
}

TEST_CASE( "atlas_start_reveals_only_existing_overmaps", "[north_america][worldgen]" )
{
    const point_abs_om origin( -953, 580 );
    const tripoint_abs_omt p( project_to<coords::omt>( origin ), 0 );
    REQUIRE_FALSE( overmap_buffer.get_existing( origin ) );
    const auto count_before = overmap_buffer.global_state.overmap_count;
    CHECK_FALSE( overmap_buffer.reveal_route( p, p + point::east, 3, false, true ) );
    CHECK_FALSE( overmap_buffer.reveal( p, 3, []( const oter_id & ) {
        return true;
    }, true ) );
    CHECK( overmap_buffer.global_state.overmap_count == count_before );
}

TEST_CASE( "north_america_coarse_highway_samples_match_full_raster", "[north_america]" )
{
    const point_abs_omt origin( -75970, -46772 );
    const auto coarse = north_america::raster( origin, 7, 7, 9 );
    const auto full = north_america::raster( origin, 55, 55 );
    for( int y = 0; y < 7; ++y ) {
        for( int x = 0; x < 7; ++x ) {
            CHECK( coarse[y * 7 + x] == full[y * 9 * 55 + x * 9] );
        }
    }
    CHECK( north_america::suitable_for_highway_intersection( project_to<coords::om>( origin ) ) );
    CHECK_FALSE( north_america::suitable_for_highway_intersection( point_abs_om( 35, 0 ) ) );
}