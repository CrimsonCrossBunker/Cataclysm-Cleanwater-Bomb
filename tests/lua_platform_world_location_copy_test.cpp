#include "lua_platform_world_test_helpers.h"
#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM

#include "domains/character/pimpl.h"
#include "domains/dialogue/dialogue.h"
#include "domains/dialogue/dialogue_helpers.h"
#include "domains/items/item_uid.h"
#include "domains/map/map.h"
#include "domains/map/mapbuffer.h"
#include "domains/map/submap.h"
#include "domains/systems/cata_scope_helpers.h"
#include "domains/systems/flexbuffer_json.h"
#include "domains/systems/json.h"
#include "domains/systems/json_loader.h"
#include "game.h"
#include "item.h"
#include "legacy_frontends/avatar.h"
#include "legacy_frontends/legacy_world_globals.h"
#include "lua_platform_test_map_support.h"
#include "lua_platform_test_support.h"
#include "sim/world/world_runtime.h"
#include "sim/world/world_sim_ops.h"

#include <array>
#include <cstddef>
#include <limits>
#include <list>
#include <sstream>
#include <string>
#include <utility>

using cata::lua_platform::test::platform_overmap_travel_fixture;

static const itype_id itype_power_cord( "power_cord" );
static const ter_str_id ter_t_dirt( "t_dirt" );
static const ter_str_id ter_t_floor( "t_floor" );

namespace
{

const item *find_world_copy_cable( const submap &source,
                                   const point_sm_ms &position )
{
    for( const item &entry : source.get_items( position ) ) {
        if( entry.typeId() == itype_power_cord ) {
            return &entry;
        }
    }
    return nullptr;
}

std::string serialized_translocator_name( const tripoint_abs_omt &position )
{
    std::ostringstream stream;
    {
        JsonOut json( stream );
        ccb::domains::character::translocators( get_avatar() ).serialize( json );
    }
    const JsonObject root = json_loader::from_string( stream.str() ).get_object();
    for( JsonObject entry : root.get_array( "known_teleporters" ) ) {
        tripoint_abs_omt candidate;
        entry.read( "position", candidate );
        const std::string name = entry.get_string( "name" );
        if( candidate == position ) {
            return name;
        }
    }
    return {};
}

void relocate_submap_cables( submap &snapshot, const tripoint_rel_ms &offset )
{
    if( snapshot.is_uniform() ) {
        return;
    }
    for( int x = 0; x < SEEX; ++x ) {
        for( int y = 0; y < SEEY; ++y ) {
            for( item &entry : snapshot.get_items( point_sm_ms( x, y ) ) ) {
                entry.visit_items( [&]( item * val, item * ) {
                    if( ccb::domains::items::has_link_data( *val ) &&
                        !ccb::domains::items::has_no_links( *val ) &&
                        ccb::domains::items::link( *val ).t_abs_pos != tripoint_abs_ms::invalid ) {
                        ccb::domains::items::link( *val ).t_abs_pos += offset;
                        ccb::domains::items::link( *val ).s_bub_pos = tripoint_bub_ms::invalid;
                        val->set_var( "eoc_cable_relocation_turn", -1 );
                    }
                    return VisitResponse::NEXT;
                } );
            }
        }
    }
}

} // namespace

TEST_CASE( "lua_platform_location_copy_matches_native_timed_submap_copy",
           "[lua][platform][world][semantic]" )
{
    platform_overmap_travel_fixture fixture( 851, 81 );
    platform_calendar_turn_scope calendar_scope;
    platform_world_copy_globals_restore restore_globals;
    calendar::turn = time_point::from_turn( 1000 );

    const tripoint_abs_omt source = fixture.source_omt + tripoint( 20, 20, 0 );
    const tripoint_abs_omt destination = source + tripoint( 19, -7, 0 );
    const auto has_submaps = []( const tripoint_abs_omt & position ) {
        const tripoint_abs_sm base = project_to<coords::sm>( position );
        for( int x = 0; x < 2; ++x ) {
            for( int y = 0; y < 2; ++y ) {
                if( MAPBUFFER.submap_exists( base + point( x, y ) ) ) {
                    return true;
                }
            }
        }
        return false;
    };
    tripoint_abs_omt missing_source = source + tripoint( 40, 41, 0 );
    tripoint_abs_omt missing_destination = missing_source + tripoint( 13, 17, 0 );
    while( has_submaps( missing_source ) || has_submaps( missing_destination ) ) {
        missing_source += tripoint::east;
        missing_destination += tripoint::east;
    }
    const tripoint_abs_sm source_base = project_to<coords::sm>( source );
    const tripoint_abs_sm destination_base = project_to<coords::sm>( destination );
    const tripoint_abs_ms source_position = project_to<coords::ms>( source );
    const tripoint_abs_ms destination_position = project_to<coords::ms>( destination );
    const tripoint_rel_ms offset = destination_position - source_position;

    REQUIRE_FALSE( ccb::domains::character::translocators( get_avatar() ).knows_translocator( source ) );
    REQUIRE_FALSE( ccb::domains::character::translocators( get_avatar() ).knows_translocator( destination ) );
    REQUIRE_FALSE( ccb::domains::character::translocators( get_avatar() ).knows_translocator( missing_source ) );
    REQUIRE_FALSE( ccb::domains::character::translocators( get_avatar() ).knows_translocator( missing_destination ) );
    on_out_of_scope clear_copy_test_state( [&]() {
        ccb::domains::character::translocators( get_avatar() ).remove_translocator( source );
        ccb::domains::character::translocators( get_avatar() ).remove_translocator( destination );
        ccb::domains::character::translocators( get_avatar() ).remove_translocator( missing_source );
        ccb::domains::character::translocators( get_avatar() ).remove_translocator( missing_destination );
        MAPBUFFER.clear_outside_reality_bubble();
    } );

    timed_event_manager &events = get_timed_events();
    restore_on_out_of_scope<timed_event_manager> restore_events( std::move( events ) );
    events = timed_event_manager();

    tinymap source_map( &g->runtime() );
    source_map.load( source, true );
    submap *source_submap = MAPBUFFER.lookup_submap( source_base );
    REQUIRE( source_submap != nullptr );
    submap original_source = source_submap->get_revert_submap();
    on_out_of_scope restore_source( [&]() {
        source_submap->revert_submap( original_source );
    } );
    source_submap->ensure_nonuniform();
    const point_sm_ms cable_position( 0, 0 );
    source_submap->get_items( cable_position ).clear();
    item cable( itype_power_cord, calendar::turn );
    REQUIRE( cable.can_link_up() );
    const tripoint_abs_ms linked_target = source_position + tripoint( 71, 29, 0 );
    ccb::domains::items::link( cable ).target = link_state::vehicle_port;
    ccb::domains::items::link( cable ).t_abs_pos = linked_target;
    ccb::domains::items::link( cable ).s_bub_pos = tripoint_bub_ms( 3, 5, 0 );
    source_submap->get_items( cable_position ).insert( std::move( cable ) );

    std::ostringstream teleporter_json;
    {
        JsonOut json( teleporter_json );
        json.start_object();
        json.member( "known_teleporters" );
        json.start_array();
        json.start_object();
        json.member( "position", source );
        json.member( "name", "location-copy-source" );
        json.end_object();
        json.end_array();
        json.end_object();
    }
    ccb::domains::character::translocators( get_avatar() ).deserialize(
        json_loader::from_string( teleporter_json.str() ).get_object() );
    REQUIRE( ccb::domains::character::translocators( get_avatar() ).knows_translocator( source ) );

    dialogue conversation( get_talker_for( get_avatar() ), get_talker_for( get_avatar() ) );
    if( g != nullptr ) {
        conversation.bind_world( &g->runtime() );
    }
    struct parity_case {
        std::string key;
        std::string copy_delay_text;
        time_duration copy_delay;
        std::string retime_delay_text;
        time_duration retime_delay;
    };
    const std::array<parity_case, 7> cases = {{
            {
                "native-duration-spellings", "1t", 1_turns,
                "1 minute 2 seconds", 1_minutes + 2_seconds
            },
            { "", "1 turn", 1_turns, "0 turns", 0_turns },
            { std::string( 300, 'k' ), "0 turns", 0_turns, "-3 turns", -3_turns },
            {
                "任务\"quoted", "-3 turns", -3_turns, "infinite",
                time_duration::from_turns( calendar::INDEFINITELY_LONG )
            },
            {
                std::string( "nul\0key", 7 ), "infinite",
                time_duration::from_turns( calendar::INDEFINITELY_LONG ),
                std::to_string( std::numeric_limits<int>::max() ) + " turns",
                time_duration::from_turns( std::numeric_limits<int>::max() )
            },
            {
                "tp_key", "infinite", time_duration::from_turns( calendar::INDEFINITELY_LONG ),
                "0 turns", 0_turns
            },
            {
                "copy-int-min",
                std::to_string( std::numeric_limits<int>::min() ) + " turns",
                time_duration::from_turns( std::numeric_limits<int>::min() ),
                std::to_string( std::numeric_limits<int>::min() ) + " turns",
                time_duration::from_turns( std::numeric_limits<int>::min() )
            },
        }
    };
    const sol::protected_function copy = fixture.services["world"]["schedule_location_copy"];
    REQUIRE( copy.valid() );

    const std::string sentinel_key = "lua-platform-unmatched-sentinel";
    const time_point sentinel_when = time_point::from_turn( 8777 );
    const tripoint_abs_ms sentinel_position( 17, 19, 0 );
    for( const parity_case &test_case : cases ) {
        const std::string &key = test_case.key;
        events = timed_event_manager();
        REQUIRE_FALSE( ccb::domains::character::translocators( get_avatar() ).knows_translocator( destination ) );

        duration_or_var parsed_copy_delay;
        parsed_copy_delay.deserialize(
            json_loader::from_string( "[\"" + test_case.copy_delay_text + "\"]" )
            .get_array().next_value() );
        time_duration eval_copy_delay;
        json_loader::from_string( "[\"" + test_case.copy_delay_text + "\"]" )
        .get_array().next_value().read( eval_copy_delay, true );
        CHECK( eval_copy_delay == test_case.copy_delay );
        const time_point native_copy_when = timed_event_due_time( calendar::turn, eval_copy_delay, 1_seconds );
        CHECK( native_copy_when == ( test_case.copy_delay == calendar::INDEFINITELY_LONG_DURATION ||
                                      test_case.copy_delay == time_duration::from_turns(
                                          std::numeric_limits<int>::max() ) ?
                                      time_point::from_turn( std::numeric_limits<int>::max() ) :
                                      calendar::turn + test_case.copy_delay + 1_seconds ) );

        tinymap dest_map( &g->runtime() );
        dest_map.load( destination, true );
        for( int x = 0; x < 2; ++x ) {
            for( int y = 0; y < 2; ++y ) {
                submap *sm = MAPBUFFER.lookup_submap( source_base + point( x, y ) );
                REQUIRE( sm != nullptr );
                submap snapshot = sm->get_revert_submap();
                relocate_submap_cables( snapshot, offset );
                events.add( timed_event_type::REVERT_SUBMAP, native_copy_when, -1,
                            project_to<coords::ms>( destination_base + point( x, y ) ),
                            0, "", std::move( snapshot ), key );
            }
        }
        g->runtime().sim_ops()->copy_translocator(
            { source.x(), source.y(), source.z() },
            { destination.x(), destination.y(), destination.z() } );
        REQUIRE( events.get_all().size() == 4 );
        REQUIRE( ccb::domains::character::translocators( get_avatar() ).knows_translocator( destination ) );
        CHECK( serialized_translocator_name( destination ) == "location-copy-source" );

        const std::list<timed_event> &native_queue = events.get_all();
        auto native = native_queue.begin();
        const item *native_cable = find_world_copy_cable( native->revert, cable_position );
        REQUIRE( native_cable != nullptr );
        const tripoint_abs_ms native_link_target = ccb::domains::items::link( *native_cable ).t_abs_pos;
        const tripoint_bub_ms native_link_source = ccb::domains::items::link( *native_cable ).s_bub_pos;
        const double native_relocation_turn =
            native_cable->get_var( "eoc_cable_relocation_turn", 0.0 );
        CHECK( native_link_target == linked_target + offset );
        CHECK( native_link_source == tripoint_bub_ms::invalid );
        CHECK( native_relocation_turn == -1.0 );

        events.add( timed_event_type::CUSTOM_LIGHT_LEVEL, sentinel_when, -1,
                    sentinel_position, 72, "sentinel-id", sentinel_key );
        events.set_all( key, test_case.retime_delay );
        const time_point native_retime_when = timed_event_due_time( calendar::turn, test_case.retime_delay,
                                              0_seconds );
        REQUIRE( events.get_all().size() == 5 );
        native = events.get_all().begin();
        std::array<location_copy_event_record, 4> native_records;
        std::size_t record_index = 0;
        for( int x = 0; x < 2; ++x ) {
            for( int y = 0; y < 2; ++y, ++native, ++record_index ) {
                CHECK( native->key == key );
                CHECK( native->type == timed_event_type::REVERT_SUBMAP );
                CHECK( native->when == native_retime_when );
                CHECK( native->map_square == project_to<coords::ms>(
                           destination_base + point( x, y ) ) );
                native_records[record_index] = {
                    native->type, native->when, native->faction_id, native->map_square,
                    native->map_point, native->strength, native->string_id, native->key,
                    native->revert.get_ter( cable_position ),
                    native->revert.get_furn( cable_position ),
                };
            }
        }
        REQUIRE( native != events.get_all().end() );
        CHECK( native->type == timed_event_type::CUSTOM_LIGHT_LEVEL );
        CHECK( native->when == sentinel_when );
        CHECK( native->key == sentinel_key );
        REQUIRE( ccb::domains::character::translocators( get_avatar() ).remove_translocator( destination ) );
        events = timed_event_manager();

        const sol::protected_function_result platform_result = copy(
                    fixture.abs_omt_position( source ),
                    fixture.abs_omt_position( destination ),
                    cata::lua_platform::script_time_duration::from_native( test_case.copy_delay ), key );
        REQUIRE( platform_result.valid() );
        const sol::table envelope = platform_result.get<sol::table>();
        REQUIRE( envelope["ok"].get<bool>() );
        const sol::table value = envelope["value"].get<sol::table>();
        CHECK( value["when"].get<cata::lua_platform::script_time_point>().to_native() == native_copy_when );
        CHECK( value["key"].get<std::string>() == key );
        CHECK( value["events"].get<int>() == 4 );
        REQUIRE( ccb::domains::character::translocators( get_avatar() ).knows_translocator( destination ) );
        CHECK( serialized_translocator_name( destination ) == "location-copy-source" );

        events.add( timed_event_type::CUSTOM_LIGHT_LEVEL, sentinel_when, -1,
                    sentinel_position, 72, "sentinel-id", sentinel_key );
        const sol::protected_function reschedule = fixture.services["world"]["reschedule_events"];
        REQUIRE( reschedule.valid() );
        const sol::protected_function_result retime_result = reschedule(
                    key, cata::lua_platform::script_time_duration::from_native( test_case.retime_delay ) );
        REQUIRE( retime_result.valid() );
        const sol::table retime_envelope = retime_result.get<sol::table>();
        REQUIRE( retime_envelope["ok"].get<bool>() );
        const sol::table retime_value = retime_envelope["value"].get<sol::table>();
        CHECK( retime_value["matched"].get<std::size_t>() == 4 );
        CHECK( retime_value["key"].get<std::string>() == key );
        CHECK( retime_value["when"].get<cata::lua_platform::script_time_point>().to_native() ==
               native_retime_when );

        const std::list<timed_event> &queued = events.get_all();
        native = queued.begin();
        REQUIRE( queued.size() == 5 );
        std::size_t platform_index = 0;
        for( int x = 0; x < 2; ++x ) {
            for( int y = 0; y < 2; ++y, ++native, ++platform_index ) {
                const location_copy_event_record &expected = native_records[platform_index];
                CHECK( native->type == expected.type );
                CHECK( native->when == expected.when );
                CHECK( native->faction_id == expected.faction_id );
                CHECK( native->map_square == expected.map_square );
                CHECK( native->map_point == expected.map_point );
                CHECK( native->strength == expected.strength );
                CHECK( native->string_id == expected.string_id );
                CHECK( native->key == expected.key );
                CHECK( native->revert.get_ter( cable_position ) == expected.terrain );
                CHECK( native->revert.get_furn( cable_position ) == expected.furniture );
                if( x == 0 && y == 0 ) {
                    const item *platform_cable = find_world_copy_cable( native->revert, cable_position );
                    REQUIRE( platform_cable != nullptr );
                    CHECK( ccb::domains::items::link( *platform_cable ).t_abs_pos == native_link_target );
                    CHECK( ccb::domains::items::link( *platform_cable ).s_bub_pos == native_link_source );
                    CHECK( platform_cable->get_var( "eoc_cable_relocation_turn", 0.0 ) ==
                           native_relocation_turn );
                }
            }
        }
        REQUIRE( native != queued.end() );
        CHECK( native->type == timed_event_type::CUSTOM_LIGHT_LEVEL );
        CHECK( native->when == sentinel_when );
        CHECK( native->key == sentinel_key );
        CHECK( native->faction_id == -1 );
        CHECK( native->map_square == sentinel_position );
        CHECK( native->strength == 72 );
        CHECK( native->string_id == "sentinel-id" );
        ++native;
        CHECK( native == queued.end() );
        REQUIRE( ccb::domains::character::translocators( get_avatar() ).remove_translocator( destination ) );
    }

    const std::size_t before_missing_source = events.get_all().size();
    const std::string missing_key = "lua_platform_location_copy_missing_source";
    const tripoint_abs_sm missing_source_base = project_to<coords::sm>( missing_source );
    const tripoint_abs_sm missing_destination_base = project_to<coords::sm>( missing_destination );
    for( int x = 0; x < 2; ++x ) {
        for( int y = 0; y < 2; ++y ) {
            REQUIRE_FALSE( MAPBUFFER.submap_exists( missing_source_base + point( x, y ) ) );
            REQUIRE_FALSE( MAPBUFFER.submap_exists( missing_destination_base + point( x, y ) ) );
        }
    }
    const sol::protected_function_result missing_result = copy(
                fixture.abs_omt_position( missing_source ),
                fixture.abs_omt_position( missing_destination ),
                cata::lua_platform::script_time_duration::from_native( 1_turns ), missing_key );
    CHECK_FALSE( missing_result.valid() );
    CHECK( events.get_all().size() == before_missing_source );
    CHECK_FALSE( ccb::domains::character::translocators( get_avatar() ).knows_translocator( missing_destination ) );
    for( int x = 0; x < 2; ++x ) {
        for( int y = 0; y < 2; ++y ) {
            CHECK_FALSE( MAPBUFFER.submap_exists( missing_source_base + point( x, y ) ) );
            CHECK( MAPBUFFER.submap_exists( missing_destination_base + point( x, y ) ) );
        }
    }
}

TEST_CASE( "lua_platform_location_copy_provider_owns_each_snapshot_and_fixes_due_time",
           "[lua][platform][world][semantic]" )
{
    platform_overmap_travel_fixture fixture( 859, 89 );
    platform_calendar_turn_scope calendar_scope;
    calendar::turn = time_point::from_turn( 1000 );
    const tripoint_abs_omt source = fixture.source_omt + tripoint( 28, 19, 0 );
    const tripoint_abs_omt destination = source + tripoint( 17, -9, 0 );
    const tripoint_abs_sm source_base = project_to<coords::sm>( source );
    const tripoint_abs_sm destination_base = project_to<coords::sm>( destination );
    on_out_of_scope clear_copy_maps( []() {
        MAPBUFFER.clear_outside_reality_bubble();
    } );
    timed_event_manager &events = get_timed_events();
    restore_on_out_of_scope<timed_event_manager> restore_events( std::move( events ) );
    events = timed_event_manager();
    tinymap source_map( &g->runtime() );
    source_map.load( source, true );
    const sol::protected_function copy = fixture.services["world"]["schedule_location_copy"];
    const cata::lua_platform::script_time_duration delay =
        cata::lua_platform::script_time_duration::from_native( -3_turns );
    const point_sm_ms sample( 0, 0 );
    const ter_id original = ter_t_floor.id();
    const ter_id changed = ter_t_dirt.id();
    const std::array<std::string, 4> keys = {{
            "", std::string( "raw\0tail", 8 ), std::string( 10000, 'k' ), "copy-last"
        }
    };
    const sol::protected_function_result invalid_key = copy(
                fixture.abs_omt_position( source ), fixture.abs_omt_position( destination ), delay, 42 );
    CHECK_FALSE( invalid_key.valid() );
    CHECK( events.get_all().empty() );
    CHECK_FALSE( MAPBUFFER.submap_exists( destination_base ) );
    int calls = 0;
    fixture.lua.set_function( "copy_key_provider", [&]() {
        for( int x = 0; x < 2; ++x ) {
            for( int y = 0; y < 2; ++y ) {
                REQUIRE( MAPBUFFER.lookup_submap( destination_base + point( x, y ) ) != nullptr );
            }
        }
        CHECK( events.get_all().size() == static_cast<std::size_t>( calls ) );
        const int index = calls++;
        submap *current = MAPBUFFER.lookup_submap( source_base + point( index / 2, index % 2 ) );
        REQUIRE( current != nullptr );
        current->set_ter( sample, original );
        if( index < 3 ) {
            submap *next = MAPBUFFER.lookup_submap(
                               source_base + point( ( index + 1 ) / 2, ( index + 1 ) % 2 ) );
            REQUIRE( next != nullptr );
            next->set_ter( sample, changed );
        }
        calendar::turn += 100_turns;
        return keys[index];
    } );
    for( int x = 0; x < 2; ++x ) {
        for( int y = 0; y < 2; ++y ) {
            submap *sm = MAPBUFFER.lookup_submap( source_base + point( x, y ) );
            REQUIRE( sm != nullptr );
            sm->ensure_nonuniform();
            sm->set_ter( sample, original );
        }
    }
    const time_point expected_when = timed_event_due_time( calendar::turn, -3_turns, 1_seconds );
    const sol::protected_function_result call = copy(
                fixture.abs_omt_position( source ), fixture.abs_omt_position( destination ), delay,
                fixture.lua["copy_key_provider"].get<sol::protected_function>() );
    REQUIRE( call.valid() );
    const sol::table response = call.get<sol::table>();
    REQUIRE( response["ok"].get<bool>() );
    const sol::table value = response["value"];
    CHECK( value["key"].get<sol::object>().get_type() == sol::type::nil );
    CHECK( value["when"].get<cata::lua_platform::script_time_point>().to_native() == expected_when );
    CHECK( calls == 4 );
    REQUIRE( events.get_all().size() == 4 );
    const sol::table returned_keys = value["keys"];
    int index = 0;
    for( const timed_event &event : events.get_all() ) {
        CHECK( event.when == expected_when );
        CHECK( event.key == keys[index] );
        CHECK( returned_keys[index + 1].get<std::string>() == keys[index] );
        CHECK( event.map_square == project_to<coords::ms>(
                   destination_base + point( index / 2, index % 2 ) ) );
        CHECK( event.revert.get_ter( sample ) == ( index == 0 ? original : changed ) );
        ++index;
    }
    fixture.lua.open_libraries( sol::lib::base );
    for( const std::string &body : {
             std::string( "if copy_calls == 3 then error('copy provider failed') end return 'key'" ),
             std::string( "if copy_calls == 3 then return 42 end return 'key'" ),
             std::string( "if copy_calls == 3 then return end return 'key'" )
         } ) {
        events = timed_event_manager();
        const sol::protected_function_result loaded = fixture.lua.safe_script(
                    "copy_calls=0; function failing_copy_key() copy_calls=copy_calls+1; " + body + " end",
                    sol::script_pass_on_error );
        REQUIRE( loaded.valid() );
        const sol::protected_function_result failed = copy(
                    fixture.abs_omt_position( source ), fixture.abs_omt_position( destination ), delay,
                    fixture.lua["failing_copy_key"].get<sol::protected_function>() );
        CHECK_FALSE( failed.valid() );
        CHECK( fixture.lua["copy_calls"].get<int>() == 3 );
        CHECK( events.get_all().size() == 2 );
    }
    events = timed_event_manager();
    const sol::protected_function_result nil_key = copy(
                fixture.abs_omt_position( source ), fixture.abs_omt_position( destination ), delay, sol::nil );
    REQUIRE( nil_key.valid() );
    const sol::table nil_response = nil_key.get<sol::table>();
    REQUIRE( nil_response["ok"].get<bool>() );
    const sol::table nil_value = nil_response["value"];
    CHECK( nil_value["key"].get<std::string>().empty() );
    REQUIRE( events.get_all().size() == 4 );
    for( const timed_event &event : events.get_all() ) {
        CHECK( event.key.empty() );
    }
}

#endif // CATA_ENABLE_LUA_PLATFORM
