#include <string>

#include "cata_catch.h"
#include "domains/game/sim_world.h"
#include "domains/systems/cata_scope_helpers.h"
#include "domains/systems/coordinates.h"
#include "domains/systems/overmapbuffer.h"
#include "domains/systems/rng.h"
#include "domains/worldgen/omdata.h"
#include "domains/worldgen/overmap.h"
#include "domains/worldgen/overmap_connection.h"
#include "domains/worldgen/regional_settings.h"
#include "game.h"
#include "legacy_frontends/legacy_world_globals.h"

namespace
{

const region_settings_id region_default( "default" );
const overmap_special_id special_railway_station( "Railway Station" );
const overmap_special_id special_railroad_station_city( "railroad_station_city" );

int count_oter_type( const overmap &om, const std::string &type_id )
{
    int count = 0;
    for( int x = 0; x < OMAPX; ++x ) {
        for( int y = 0; y < OMAPY; ++y ) {
            if( om.ter( tripoint_om_omt( x, y, 0 ) )->get_type_id().str() == type_id ) {
                ++count;
            }
        }
    }
    return count;
}

int count_highway_tiles( const overmap &om )
{
    int count = 0;
    for( int x = 0; x < OMAPX; ++x ) {
        for( int y = 0; y < OMAPY; ++y ) {
            const std::string id = om.ter( tripoint_om_omt( x, y, 0 ) )->get_type_id().str();
            if( id.rfind( "hw_", 0 ) == 0 || id.rfind( "highway_", 0 ) == 0 ) {
                ++count;
            }
        }
    }
    return count;
}

} // namespace

TEST_CASE( "procedural_world_enables_railroads_and_highways_by_default", "[railroad][overmap]" )
{
    REQUIRE( region_default.is_valid() );
    CHECK( region_default->place_railroads );
    CHECK( region_default->place_railroads_before_roads );
    CHECK( region_default->overmap_highway.has_value() );
    CHECK( region_default->overmap_connection.rail_connection.is_valid() );
    REQUIRE( special_railway_station.is_valid() );
    REQUIRE( special_railroad_station_city.is_valid() );
    CHECK( special_railway_station->requires_rail_connection() );
    CHECK( special_railroad_station_city->requires_rail_connection() );
}

TEST_CASE( "procedural_world_generates_railroads_and_highways_deterministically",
           "[railroad][overmap]" )
{
    struct restore_rng {
        cata_default_random_engine saved = rng_get_engine(); // NOLINT(cata-determinism)
        ~restore_rng() {
            rng_get_engine() = saved;
        }
    } restore;
    const restore_on_out_of_scope saved_mode( g->sim_world().north_america_world );
    g->sim_world().north_america_world = false;

    const point_abs_om location( 0, 0 );
    overmap_buffer.clear();
    rng_set_engine_seed( 3404 );
    const auto &occ = special_railway_station->get_constraints().occurrences;
    overmap_buffer.get_deck_state( special_railway_station, occ.min, occ.max ).to_place = 1;
    const overmap &first = overmap_buffer.get( location );
    const int rails_first = count_oter_type( first, "railroad" );
    const int stations_first = count_oter_type( first, "railroad_station_0_1" );
    int highways_first = count_highway_tiles( first );
    for( int dx = -2; dx <= 2 && highways_first == 0; ++dx ) {
        if( dx == 0 ) {
            continue;
        }
        highways_first += count_highway_tiles( overmap_buffer.get( point_abs_om( dx, 0 ) ) );
    }
    CHECK( rails_first > 0 );
    CHECK( stations_first > 0 );
    CHECK( highways_first > 0 );

    overmap_buffer.clear();
    rng_set_engine_seed( 3404 );
    overmap_buffer.get_deck_state( special_railway_station, occ.min, occ.max ).to_place = 1;
    const overmap &second = overmap_buffer.get( location );
    CHECK( count_oter_type( second, "railroad" ) == rails_first );
    CHECK( count_oter_type( second, "railroad_station_0_1" ) == stations_first );
    int highways_second = count_highway_tiles( second );
    for( int dx = -2; dx <= 2 && highways_second == 0; ++dx ) {
        if( dx == 0 ) {
            continue;
        }
        highways_second += count_highway_tiles( overmap_buffer.get( point_abs_om( dx, 0 ) ) );
    }
    CHECK( highways_second == highways_first );
}

TEST_CASE( "north_america_atlas_skips_procedural_railroads_and_stations",
           "[railroad][overmap][north_america]" )
{
    const restore_on_out_of_scope saved_mode( g->sim_world().north_america_world );
    g->sim_world().north_america_world = true;
    overmap_buffer.clear();
    const overmap &om = overmap_buffer.get( point_abs_om( 0, 0 ) );
    CHECK_FALSE( om.can_place_special( *special_railway_station,
                                       tripoint_om_omt( 50, 50, 0 ),
                                       om_direction::type::north, false ) );
    CHECK_FALSE( om.can_place_special( *special_railroad_station_city,
                                       tripoint_om_omt( 50, 50, 0 ),
                                       om_direction::type::north, false ) );
    CHECK( count_oter_type( om, "railroad" ) == 0 );
    CHECK( count_oter_type( om, "railroad_station_0_1" ) == 0 );
}
