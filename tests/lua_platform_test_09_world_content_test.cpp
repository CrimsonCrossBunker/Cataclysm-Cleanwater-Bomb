#include "lua_platform_world_test_helpers.h"
#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM

#include "domains/character/pimpl.h"
#include "domains/map/map.h"
#include "domains/map/mapbuffer.h"
#include "domains/map/submap.h"
#include "domains/systems/cata_scope_helpers.h"
#include "domains/systems/flexbuffer_json.h"
#include "domains/systems/json.h"
#include "domains/systems/json_loader.h"
#include "domains/systems/translation.h"
#include "game.h"
#include "item.h"
#include "legacy_frontends/avatar.h"
#include "legacy_frontends/legacy_world_globals.h"
#include "lua_platform_test_map_support.h"
#include "lua_platform_test_support.h"

#include <cstddef>
#include <limits>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

using cata::lua_platform::test::platform_overmap_travel_fixture;

static const itype_id itype_apple( "apple" );
static const ter_str_id ter_t_dirt( "t_dirt" );
static const ter_str_id ter_t_floor( "t_floor" );

TEST_CASE( "timed_event_due_time_matches_native_range_and_offset",
           "[lua][platform][world][semantic]" )
{
    platform_calendar_turn_scope calendar_scope;
    calendar::turn = time_point::from_turn( 1000 );

    CHECK( timed_event_due_time( calendar::turn, 1_minutes, 1_seconds ) ==
           calendar::turn + 1_minutes + 1_seconds );
    CHECK( timed_event_due_time( calendar::turn, 0_turns, 1_seconds ) ==
           calendar::turn + 1_seconds );
    CHECK( timed_event_due_time( calendar::turn, -3_turns, 1_seconds ) ==
           calendar::turn + ( -3_turns ) + 1_seconds );
    CHECK( timed_event_due_time( calendar::turn, 0_turns, 0_seconds ) == calendar::turn );
    CHECK( timed_event_due_time( calendar::turn, -3_turns, 0_seconds ) ==
           calendar::turn - 3_turns );

    const int phase_offset = to_turns<int>( 1_seconds );
    calendar::turn = time_point::from_turn( 0 );
    const int exact_upper_delay = std::numeric_limits<int>::max() - phase_offset;
    CHECK( timed_event_due_time( calendar::turn, time_duration::from_turns( exact_upper_delay ),
                                 1_seconds ) ==
           time_point::from_turn( std::numeric_limits<int>::max() ) );
    CHECK( timed_event_due_time( calendar::turn, calendar::INDEFINITELY_LONG_DURATION,
                                 1_seconds ) ==
           time_point::from_turn( std::numeric_limits<int>::max() ) );
    CHECK( timed_event_due_time( calendar::turn, time_duration::from_turns(
                                     std::numeric_limits<int>::max() ), 0_seconds ) ==
           time_point::from_turn( std::numeric_limits<int>::max() ) );

    calendar::turn = time_point::from_turn( 0 );
    CHECK( timed_event_due_time( calendar::turn, time_duration::from_turns(
                                     std::numeric_limits<int>::min() ), 1_seconds ) ==
           time_point::from_turn( std::numeric_limits<int>::min() + phase_offset ) );
    CHECK( timed_event_due_time( calendar::turn, time_duration::from_turns(
                                     std::numeric_limits<int>::min() ), 0_seconds ) ==
           time_point::from_turn( std::numeric_limits<int>::min() ) );
    calendar::turn = time_point::from_turn( std::numeric_limits<int>::min() );
    CHECK( timed_event_due_time( calendar::turn, time_duration::from_turns(
                                     std::numeric_limits<int>::min() ), 1_seconds ) ==
           time_point::from_turn( std::numeric_limits<int>::min() ) );
    calendar::turn = time_point::from_turn( std::numeric_limits<int>::max() );
    CHECK( timed_event_due_time( calendar::turn, 1_turns, 0_seconds ) ==
           time_point::from_turn( std::numeric_limits<int>::max() ) );
}

TEST_CASE( "native_json_infinite_duration_is_distinct_from_int_max_duration",
           "[lua][platform][world][semantic]" )
{
    time_duration json_infinite;
    json_infinite.deserialize( json_loader::from_string( "\"infinite\"" ) );
    CHECK( to_turns<int>( json_infinite ) == calendar::INDEFINITELY_LONG );
    CHECK( to_turns<int>( json_infinite ) == std::numeric_limits<int>::max() / 100 );
    CHECK( json_infinite != calendar::INDEFINITELY_LONG_DURATION );

    time_duration explicit_maximum;
    explicit_maximum.deserialize( json_loader::from_string(
                                      std::to_string( std::numeric_limits<int>::max() ) ) );
    CHECK( explicit_maximum == calendar::INDEFINITELY_LONG_DURATION );
}

TEST_CASE( "lua_platform_place_override_matches_native_event_queue_and_range",
           "[lua][platform][world][semantic]" )
{
    platform_world_spawn_contract_fixture fixture;
    platform_calendar_turn_scope calendar_scope;
    timed_event_manager &events = get_timed_events();
    restore_on_out_of_scope<timed_event_manager> restore_events( std::move( events ) );
    const sol::protected_function override_name = fixture.services["world"]["override_place_name"];
    REQUIRE( override_name.valid() );
    const std::vector<std::string> names = {
        "", "custom place", std::string( "place" ) + '\0' + "suffix", std::string( 10000, 'n' )
    };
    const std::vector<std::string> keys = {
        "", "override-key", std::string( "key" ) + '\0' + "suffix", std::string( 10000, 'k' )
    };

    for( const int now : {
             1000, std::numeric_limits<int>::min(), std::numeric_limits<int>::max()
         } ) {
        calendar::turn = time_point::from_turn( now );
        for( const int duration : {
                 -1, 0, 1, calendar::INDEFINITELY_LONG,
                 std::numeric_limits<int>::min(), std::numeric_limits<int>::max()
                 } ) {
            for( const std::string &name : names ) {
                for( const std::string &key : keys ) {
                    CAPTURE( now, duration, name.size(), key.size() );
                    const time_duration requested_duration = time_duration::from_turns( duration );
                    const time_point expected_when =
                        timed_event_due_time( calendar::turn, requested_duration, 1_seconds );
                    const std::string expected_name = to_translation( name ).translated();
                    const std::string expected_key = key;

                    events = timed_event_manager();
                    const time_point sentinel_when = time_point::from_turn( 77 );
                    events.add( timed_event_type::CUSTOM_LIGHT_LEVEL, sentinel_when, -1,
                                tripoint_abs_ms::zero, 72, "sentinel-name", "sentinel-key" );
                    const sol::protected_function_result call = override_name(
                                expected_name, cata::lua_platform::script_time_duration::from_native(
                                    requested_duration ), key );
                    REQUIRE( call.valid() );
                    const sol::table result = call;
                    REQUIRE( result["ok"].get<bool>() );
                    const sol::table value = result["value"];
                    CHECK( value["name"].get<std::string>() == expected_name );
                    CHECK( value["key"].get<std::string>() == expected_key );
                    CHECK( value["when"].get<cata::lua_platform::script_time_point>().to_native() ==
                           expected_when );
                    REQUIRE( events.get_all().size() == 2 );
                    const timed_event &actual = events.get_all().back();
                    CHECK( actual.type == timed_event_type::OVERRIDE_PLACE );
                    CHECK( actual.when == expected_when );
                    CHECK( actual.string_id == expected_name );
                    CHECK( actual.key == expected_key );
                    CHECK( actual.map_square == tripoint_abs_ms::zero );
                    CHECK( actual.faction_id == -1 );
                    CHECK( actual.strength == -1 );
                    CHECK( events.get_all().front().key == "sentinel-key" );
                    CHECK( events.get_all().front().when == sentinel_when );
                }
            }
        }
    }
    CHECK( static_cast<std::size_t>( fixture.write_gate_calls ) == 3 * 6 * names.size() * keys.size() );
}

TEST_CASE( "lua_platform_location_revert_survives_native_save_and_actualizes",
           "[lua][platform][world][semantic][save]" )
{
    platform_overmap_travel_fixture fixture( 855, 85 );
    platform_calendar_turn_scope calendar_scope;
    platform_world_copy_globals_restore restore_globals;
    timed_event_manager &events = get_timed_events();
    restore_on_out_of_scope<timed_event_manager> restore_events( std::move( events ) );
    const point_abs_omt om_origin = project_to<coords::omt>(
                                        project_to<coords::om>( fixture.source_omt.xy() ) );
    const tripoint_abs_omt source( om_origin + point( 34, 30 ), fixture.source_omt.z() );
    const tripoint_abs_sm base = project_to<coords::sm>( source );
    on_out_of_scope clear_revert_maps( []() {
        MAPBUFFER.clear_outside_reality_bubble();
    } );
    tinymap loaded( &g->runtime() );
    loaded.load( source, true );
    const point_sm_ms sample( 2, 3 );
    const std::string text = std::string( "saved graffiti" ) + '\0' + "尾部";
    const std::string key = std::string( 300, 'k' ) + '\0' + "tail";
    const sol::protected_function revert = fixture.services["world"]["schedule_location_revert"];
    for( const bool native_authoring : {
             true, false
         } ) {
        CAPTURE( native_authoring );
        calendar::turn = time_point::from_turn( 1000 );
        events = timed_event_manager();
        for( int x = 0; x < 2; ++x ) {
            for( int y = 0; y < 2; ++y ) {
                submap *sm = MAPBUFFER.lookup_submap( base + point( x, y ) );
                REQUIRE( sm != nullptr );
                const int index = x * 2 + y;
                sm->set_ter( sample, ter_t_dirt.id() );
                sm->set_furn( sample, furn_str_id::NULL_ID() );
                sm->set_trap( sample, trap_str_id::NULL_ID() );
                sm->set_terrain_growth( sample, { time_point::from_turn( 200 + index ) } );
                sm->set_finite_liquid( sample, 17 + index );
                sm->cosmetics.clear();
                sm->set_graffiti( sample, text );
                sm->insert_cosmetic( sample, "ccb-test-decoration", "custom" );
                sm->get_items( sample ).clear();
                sm->get_items( sample ).insert( item( itype_apple, calendar::turn ) );
            }
        }
        if( native_authoring ) {
            const time_point native_when = timed_event_due_time( calendar::turn, 0_turns, 1_seconds );
            for( int x = 0; x < 2; ++x ) {
                for( int y = 0; y < 2; ++y ) {
                    submap *sm = MAPBUFFER.lookup_submap( base + point( x, y ) );
                    REQUIRE( sm != nullptr );
                    events.add( timed_event_type::REVERT_SUBMAP, native_when, -1,
                                project_to<coords::ms>( base + point( x, y ) ),
                                0, "", sm->get_revert_submap(), key );
                }
            }
        } else {
            const sol::protected_function_result call = revert(
                        fixture.abs_omt_position( source ),
                        cata::lua_platform::script_time_duration::from_native( 0_turns ), key );
            REQUIRE( call.valid() );
            REQUIRE( call.get<sol::table>()["ok"].get<bool>() );
        }
        REQUIRE( events.get_all().size() == 4 );
        const time_point due = events.get_all().front().when;
        std::ostringstream saved;
        JsonOut output( saved );
        events.serialize_all( output );
        events = timed_event_manager();
        events.unserialize_all( json_loader::from_string( saved.str() ).get_array() );
        REQUIRE( events.get_all().size() == 4 );
        std::size_t index = 0;
        for( const timed_event &event : events.get_all() ) {
            CHECK( event.key == key );
            CHECK( event.when == due );
            REQUIRE( event.revert.get_terrain_growth( sample ) != nullptr );
            CHECK( event.revert.get_terrain_growth( sample )->fertilized_at ==
                   time_point::from_turn( 200 + static_cast<int>( index ) ) );
            CHECK( event.revert.get_finite_liquid( sample ) == 17 + static_cast<int>( index ) );
            CHECK( event.revert.get_graffiti( sample ) == text );
            REQUIRE( event.revert.cosmetics.size() == 2 );
            CHECK( event.revert.cosmetics.back().type == "ccb-test-decoration" );
            CHECK( event.revert.cosmetics.back().str == "custom" );
            ++index;
        }
        for( int x = 0; x < 2; ++x ) {
            for( int y = 0; y < 2; ++y ) {
                submap *sm = MAPBUFFER.lookup_submap( base + point( x, y ) );
                sm->set_ter( sample, ter_t_floor.id() );
                sm->clear_terrain_growth( sample );
                sm->set_finite_liquid( sample, 99 );
                sm->cosmetics.clear();
                sm->set_graffiti( sample, "changed after snapshot" );
                sm->get_items( sample ).clear();
            }
        }
        events.process();
        CHECK( events.get_all().size() == 4 );
        calendar::turn = due;
        events.process();
        CHECK( events.get_all().empty() );
        for( int x = 0; x < 2; ++x ) {
            for( int y = 0; y < 2; ++y ) {
                submap *sm = MAPBUFFER.lookup_submap( base + point( x, y ) );
                REQUIRE( sm != nullptr );
                REQUIRE( sm->get_terrain_growth( sample ) != nullptr );
                CHECK( sm->get_ter( sample ) == ter_t_dirt.id() );
                CHECK( sm->get_terrain_growth( sample )->fertilized_at ==
                       time_point::from_turn( 200 + x * 2 + y ) );
                CHECK( sm->get_finite_liquid( sample ) == 17 + x * 2 + y );
                CHECK( sm->get_graffiti( sample ) == text );
                REQUIRE( sm->cosmetics.size() == 2 );
                CHECK( sm->cosmetics.back().str == "custom" );
                REQUIRE( sm->get_items( sample ).size() == 1 );
                CHECK( sm->get_items( sample ).begin()->typeId() == itype_apple );
            }
        }
    }
}

TEST_CASE( "lua_platform_location_revert_loads_legacy_snapshots_without_metadata",
           "[lua][platform][world][semantic][save]" )
{
    timed_event_manager &events = get_timed_events();
    restore_on_out_of_scope<timed_event_manager> restore_events( std::move( events ) );
    const point_sm_ms sample( 2, 3 );
    const tripoint_abs_ms absolute( 12000, 14400, 0 );
    for( const bool uniform : {
             true, false
         } ) {
        CAPTURE( uniform );
        events = timed_event_manager();
        std::ostringstream legacy;
        JsonOut writer( legacy );
        writer.start_array();
        writer.start_object();
        writer.member( "type", timed_event_type::REVERT_SUBMAP );
        writer.member( "when", time_point::from_turn( 1001 ) );
        writer.member( "faction", -1 );
        writer.member( "map_point", project_to<coords::sm>( absolute ) );
        writer.member( "map_square", absolute );
        writer.member( "strength", 0 );
        writer.member( "string_id", "" );
        writer.member( "key", "legacy-key" );
        writer.member( "revert" );
        if( uniform ) {
            writer.write( ter_t_dirt.id() );
        } else {
            writer.start_array();
            writer.start_object();
            writer.member( "point", sample );
            writer.member( "ter", ter_t_dirt.id() );
            writer.member( "furn", furn_str_id::NULL_ID() );
            writer.member( "trap", trap_str_id::NULL_ID() );
            writer.member( "items" );
            writer.start_array();
            writer.end_array();
            writer.end_object();
            writer.end_array();
        }
        writer.end_object();
        writer.end_array();
        events.unserialize_all( json_loader::from_string( legacy.str() ).get_array() );
        REQUIRE( events.get_all().size() == 1 );
        const timed_event &event = events.get_all().front();
        CHECK( event.map_square == absolute );
        CHECK( event.map_point == project_to<coords::sm>( absolute ) );
        CHECK( event.when == time_point::from_turn( 1001 ) );
        CHECK( event.key == "legacy-key" );
        CHECK( event.revert.is_uniform() == uniform );
        CHECK( event.revert.get_ter( sample ) == ter_t_dirt.id() );
        CHECK( event.revert.get_terrain_growth( sample ) == nullptr );
        CHECK_FALSE( event.revert.has_finite_liquid( sample ) );
        CHECK( event.revert.cosmetics.empty() );
    }
}

#endif // CATA_ENABLE_LUA_PLATFORM
