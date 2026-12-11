#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM
#include "legacy_frontends/avatar.h"
#include "domains/systems/calendar.h"
#include "domains/systems/cata_scope_helpers.h"
#include "domains/map/clzones.h"
#include "domains/systems/coordinates.h"
#include "domains/npc/faction.h"
#include "legacy_frontends/game.h"
#include <item.h>
extern "C" {
#include <lua.h>
}
#include "scripting/lua_platform/lua_platform_bindings_coords.h"
#include "scripting/lua_platform/lua_platform_bindings_enums.h"
#include "scripting/lua_platform/lua_platform_bindings_values.h"
#include "scripting/lua_platform/lua_platform_handle.h"
#include "scripting/lua_platform/lua_platform_mapgen.h"
#include "scripting/lua_platform/lua_platform_overmap.h"
#include "scripting/lua_platform/lua_platform_world.h"
#include "domains/map/map.h"
#include "domains/map/map_scale_constants.h"
#include "legacy_frontends/legacy_world_globals.h"
#include "domains/map/mapbuffer.h"
#include "domains/worldgen/mapgen_functions.h"
#include "domains/systems/mapgendata.h"
#include "domains/systems/memory_fast.h"
#include "domains/npc/npc.h"
#include "domains/worldgen/overmap.h"
#include "domains/systems/overmapbuffer.h"
#include "domains/items/pocket_type.h"
#include "domains/map/point.h"
#include "domains/systems/ret_val.h"
#include "domains/map/submap.h"
#include "domains/systems/type_id.h"
#include <cstddef>
#include <cstdint>
#include <functional>
#include <list>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "cata_catch.h"
#include "scripting/lua_platform/lua_platform_sol.h"
#include "lua_platform_test_map_support.h"

using cata::lua_platform::test::platform_overmap_travel_fixture;
using cata::lua_platform::test::platform_mapgen_callback_transaction_test_fixture;
#include "lua_platform_test_support.h"
#include "domains/worldgen/mapgen.h"
#include "domains/systems/timed_event.h"

static const faction_id faction_tacoma_commune( "tacoma_commune" );
static const faction_id faction_your_followers( "your_followers" );
static const furn_str_id furn_f_bulletin( "f_bulletin" );
static const itype_id itype_bottle_plastic( "bottle_plastic" );
static const itype_id itype_water( "water" );
static const npc_template_id npc_template_test_talker( "test_talker" );
static const ter_str_id ter_t_floor( "t_floor" );
static const ter_str_id ter_t_wall( "t_wall" );
static const update_mapgen_id update_mapgen_fbmc_shelter_1_0( "fbmc_shelter_1_0" );
static const zone_type_id zone_type_LOOT_FOOD( "LOOT_FOOD" );
static const zone_type_id zone_type_LOOT_UNSORTED( "LOOT_UNSORTED" );
static const zone_type_id zone_type_ZONE_START_POINT( "ZONE_START_POINT" );

TEST_CASE( "lua_platform_mapgen_callback_transaction_native_helper",
           "[lua][platform][mapgen][transaction]" )
{
    SECTION( "rollback restores the callback preimage" ) {
        platform_mapgen_callback_transaction_test_fixture fixture;
        map &here = fixture.native_map();
        const tripoint_bub_ms position = platform_mapgen_callback_transaction_test_fixture::position();
        const ter_id terrain_before = here.ter( position );
        const int direction_before = fixture.data.dir( 0 );

        platform_mapgen_transaction_report report;
        platform_mapgen_callback_transaction transaction( fixture.data, &report );
        REQUIRE( transaction.ready() );

        REQUIRE( fixture.context.set_terrain(
                     position.x(), position.y(),
                     cata::lua_platform::script_game_id( "terrain", "t_wall" ) ) );
        fixture.context.set_dir( 0, -37 );
        CHECK( here.ter( position ) == ter_t_wall.id() );
        CHECK( fixture.data.dir( 0 ) == -37 );

        REQUIRE( transaction.rollback( "callback_failed", "test" ) );
        CHECK( report.state == platform_mapgen_transaction_state::rolled_back );
        CHECK( report.code == "callback_failed" );
        CHECK( report.message == "test" );
        CHECK( report.footprint.min_z == fixture.data.zlevel() );
        CHECK( report.footprint.max_z == fixture.data.zlevel() );
        CHECK( here.ter( position ) == terrain_before );
        CHECK( fixture.data.dir( 0 ) == direction_before );

        fixture.context.invalidate();
        CHECK_FALSE( fixture.context.valid() );
    }

    SECTION( "commit keeps the callback terrain change" ) {
        platform_mapgen_callback_transaction_test_fixture fixture;
        map &here = fixture.native_map();
        const tripoint_bub_ms position = platform_mapgen_callback_transaction_test_fixture::position();

        platform_mapgen_transaction_report report;
        platform_mapgen_callback_transaction transaction( fixture.data, &report );
        REQUIRE( transaction.ready() );

        REQUIRE( fixture.context.set_terrain(
                     position.x(), position.y(),
                     cata::lua_platform::script_game_id( "terrain", "t_wall" ) ) );
        transaction.commit();

        CHECK( report.state == platform_mapgen_transaction_state::committed );
        CHECK( here.ter( position ) == ter_t_wall.id() );
    }
}

TEST_CASE( "lua_platform_mapgen_context_exposes_only_safe_mutations",
           "[lua][platform][mapgen][contract]" )
{
    platform_mapgen_callback_transaction_test_fixture fixture;
    cata::lua_platform::install_script_mapgen_context_api( fixture.lua );

    const sol::object mapgen_context_object = fixture.lua["ScriptMapgenContext"];
    REQUIRE( mapgen_context_object.valid() );
    const sol::usertype<cata::lua_platform::script_mapgen_context> mapgen_context =
        mapgen_context_object;

    fixture.lua["context"] = &fixture.context;
    const sol::object context_object = fixture.lua["context"];
    const sol::userdata context = context_object;
    REQUIRE( context.valid() );

    const std::vector<std::string> unsafe_methods = {
        "place_zone",
        "place_npc",
        "place_npc_configured",
        "place_vehicle",
        "apply_faction_ownership",
        "transform",
        "remove_vehicles",
        "remove_npcs",
        "remove_all",
        "nest",
        "generate"
    };
    for( const std::string &method : unsafe_methods ) {
        CHECK_FALSE( mapgen_context[method].valid() );
        CHECK_FALSE( context[method].valid() );
    }

    CHECK( mapgen_context["set_terrain"].valid() );
    CHECK( mapgen_context["queue_point"].valid() );
    CHECK( context["set_terrain"].valid() );
    CHECK( context["queue_point"].valid() );
    CHECK( context["queue_npc"].valid() );
    CHECK( context["queue_zone"].valid() );
    CHECK( context["set_item_faction"].valid() );
    CHECK_FALSE( context["publish_deferred"].valid() );
    const sol::protected_function_result staged = fixture.lua.safe_script( R"lua(
        context:queue_npc(1, 1, "test_talker", "platform_queued_not_published")
        context:queue_zone(2, 2, 3, 3, "LOOT_FOOD", "your_followers", "test", "")
    )lua", sol::script_pass_on_error );
    REQUIRE( staged.valid() );
    CHECK( fixture.context.operations_used() == 2 );

    CHECK_THROWS_WITH(
        fixture.context.place_vehicle( 0, 0, "", 0, -1, -1, "" ),
        Catch::Matchers::Contains( "external mutation is unsupported" ) );
}

TEST_CASE( "lua_platform_mapgen_deferred_npc_and_zones_publish_only_after_commit",
           "[lua][platform][mapgen][transaction]" )
{
    platform_mapgen_callback_transaction_test_fixture fixture;
    zone_manager &zones = get_zone_manager();
    const zone_manager zones_before = zones;
    const std::string unique_id = "platform_deferred_mapgen_test_npc";
    REQUIRE_FALSE( g->unique_npc_exists( unique_id ) );
    on_out_of_scope cleanup( [&]() {
        zones = zones_before;
        if( g->unique_npc_exists( unique_id ) ) {
            const shared_ptr_fast<npc> placed = overmap_buffer.find_npc_by_unique_id( unique_id );
            if( placed ) {
                if( placed->get_faction() ) {
                    placed->get_faction()->remove_member( placed->getID() );
                }
                overmap_buffer.remove_npc( placed->getID() );
            }
            g->unique_npc_despawn( unique_id );
        }
    } );
    REQUIRE( npc_template_test_talker.is_valid() );
    REQUIRE( npc_factions::is_valid( faction_your_followers ) );
    const auto zone_count = [&]() {
        return zones.get_zones( faction_your_followers ).size();
    };
    const std::size_t count_before = zone_count();
    platform_mapgen_transaction_report report;
    platform_mapgen_callback_transaction transaction( fixture.data, &report );
    REQUIRE( transaction.ready() );
    fixture.context.queue_zone( 2, 3, 4, 5, "LOOT_UNSORTED", "your_followers",
                                "deferred stock", "" );
    fixture.context.queue_zone( 6, 7, 6, 7, "LOOT_FOOD", "your_followers",
                                "deferred food", "" );
    fixture.context.queue_zone( 8, 9, 9, 10, "ZONE_START_POINT", "your_followers",
                                "deferred start", "" );
    fixture.context.queue_npc( 11, 12, "test_talker", unique_id );
    fixture.context.queue_npc( 13, 12, "test_talker", unique_id );
    CHECK( zone_count() == count_before );
    CHECK_FALSE( g->unique_npc_exists( unique_id ) );
    CHECK_THROWS( fixture.context.publish_deferred( report, &g->runtime() ) );

    SECTION( "aborted callback never publishes NPCs or zones" ) {
        CHECK( transaction.rollback( "callback_failed", "injected failure" ) );
        CHECK_THROWS( fixture.context.publish_deferred( report, &g->runtime() ) );
        fixture.context.invalidate();
        CHECK( zone_count() == count_before );
        CHECK_FALSE( g->unique_npc_exists( unique_id ) );
        CHECK_THROWS( fixture.context.queue_npc( 1, 1, "test_talker", unique_id ) );
    }
    SECTION( "commit publishes exact positions and honors NPC uniqueness" ) {
        transaction.commit();
        REQUIRE( fixture.context.publish_deferred( report, &g->runtime() ) );
        CHECK( zone_count() == count_before + 3 );
        REQUIRE( g->unique_npc_exists( unique_id ) );
        const shared_ptr_fast<npc> placed = overmap_buffer.find_npc_by_unique_id( unique_id );
        REQUIRE( placed );
        CHECK( placed->pos_abs() == fixture.native_map().get_abs( tripoint_bub_ms( 11, 12, 0 ) ) );
        for( const auto &entry : std::vector<std::pair<zone_type_id, tripoint_bub_ms>> {
        { zone_type_LOOT_UNSORTED, tripoint_bub_ms( 2, 3, 0 ) },
            { zone_type_LOOT_FOOD, tripoint_bub_ms( 6, 7, 0 ) },
            { zone_type_ZONE_START_POINT, tripoint_bub_ms( 8, 9, 0 ) }
        } ) {
            const zone_data *zone = zones.get_zone_at( fixture.native_map().get_abs( entry.second ),
                                    entry.first, faction_your_followers );
            REQUIRE( zone != nullptr );
            CHECK_FALSE( zone->get_is_vehicle() );
            CHECK( zone->get_start_point() == fixture.native_map().get_abs( entry.second ) );
        }
        CHECK( fixture.context.publish_deferred( report, &g->runtime() ) );
        CHECK( zone_count() == count_before + 3 );
        CHECK_THROWS( fixture.context.queue_zone( 0, 0, 0, 0, "LOOT_FOOD",
                      "your_followers", "too late", "" ) );
    }
}

TEST_CASE( "lua_platform_mapgen_deferred_placement_validates_before_publication",
           "[lua][platform][mapgen][contract]" )
{
    platform_mapgen_callback_transaction_test_fixture fixture;
    CHECK_THROWS( fixture.context.queue_npc( 24, 0, "test_talker", "" ) );
    CHECK_THROWS( fixture.context.queue_npc( 0, 0, "missing_mapgen_npc", "" ) );
    CHECK_THROWS( fixture.context.queue_npc( 0, 0, "test_talker", std::string( 257, 'x' ) ) );
    CHECK_THROWS( fixture.context.queue_zone( 0, 0, 24, 1, "LOOT_FOOD",
                  "your_followers", "", "" ) );
    CHECK_THROWS( fixture.context.queue_zone( 0, 0, 0, 0, "missing_mapgen_zone",
                  "your_followers", "", "" ) );
    CHECK_THROWS( fixture.context.queue_zone( 0, 0, 0, 0, "LOOT_FOOD",
                  "missing_mapgen_faction", "", "" ) );
    CHECK_THROWS( fixture.context.queue_zone( 0, 0, 0, 0, "LOOT_FOOD",
                  "your_followers", "", "unsupported filter" ) );
    CHECK( fixture.context.operations_used() == 0 );
    for( int i = 0; i < 128; ++i ) {
        fixture.context.queue_npc( 0, 0, "test_talker", "" );
        fixture.context.queue_zone( 0, 0, 0, 0, "LOOT_FOOD", "your_followers", "", "" );
    }
    CHECK_THROWS( fixture.context.queue_npc( 0, 0, "test_talker", "" ) );
    CHECK_THROWS( fixture.context.queue_zone( 0, 0, 0, 0, "LOOT_FOOD",
                  "your_followers", "", "" ) );
    fixture.context.invalidate();
}

TEST_CASE( "lua_platform_mapgen_ground_item_ownership_is_bounded_and_transactional",
           "[lua][platform][mapgen][transaction][ownership]" )
{
    platform_mapgen_callback_transaction_test_fixture fixture;
    map &here = fixture.native_map();
    REQUIRE( npc_factions::is_valid( faction_your_followers ) );
    REQUIRE( npc_factions::is_valid( faction_tacoma_commune ) );
    const tripoint_bub_ms inside( 1, 1, 0 );
    const tripoint_bub_ms outside( 3, 3, 0 );
    item bottle( itype_bottle_plastic, calendar::turn );
    REQUIRE( bottle.put_in( item( itype_water, calendar::turn, 1 ),
                            pocket_type::CONTAINER ).success() );
    bottle.set_owner( faction_tacoma_commune );
    here.add_item_or_charges( inside, bottle );
    here.add_item_or_charges( outside, bottle );
    fixture.context.place_toilet( 2, 2, 10 );

    const auto check_stack_owner = [&]( const tripoint_bub_ms & position,
    const faction_id & expected ) {
        REQUIRE_FALSE( here.i_at( position ).empty() );
        for( const item &entry : here.i_at( position ) ) {
            CHECK( entry.get_owner() == expected );
            for( const item *contents : entry.all_items_top() ) {
                CHECK( contents->get_owner() == expected );
            }
        }
    };
    platform_mapgen_transaction_report report;
    platform_mapgen_callback_transaction transaction( fixture.data, &report );
    REQUIRE( transaction.ready() );
    CHECK_THROWS( fixture.context.set_item_faction( 0, 0, 24, 23, faction_your_followers.str() ) );
    CHECK_THROWS( fixture.context.set_item_faction( 1, 1, 2, 2, "missing_mapgen_faction" ) );
    CHECK_THROWS( fixture.context.set_item_faction( 1, 1, 2, 2, "" ) );
    check_stack_owner( inside, faction_tacoma_commune );
    SECTION( "an exhausted budget leaves ownership unchanged" ) {
        while( fixture.context.operations_remaining() > 0 ) {
            fixture.context.random_int( 0, 0 );
        }
        CHECK_THROWS( fixture.context.set_item_faction( 1, 1, 2, 2, faction_your_followers.str() ) );
        check_stack_owner( inside, faction_tacoma_commune );
        check_stack_owner( outside, faction_tacoma_commune );
        return;
    }
    fixture.context.set_item_faction( 1, 1, 2, 2, faction_your_followers.str() );
    check_stack_owner( inside, faction_your_followers );
    check_stack_owner( tripoint_bub_ms( 2, 2, 0 ), faction_your_followers );
    check_stack_owner( outside, faction_tacoma_commune );

    SECTION( "failure restores ground and contained item ownership" ) {
        REQUIRE( transaction.rollback( "callback_failed", "injected failure" ) );
        check_stack_owner( inside, faction_tacoma_commune );
        check_stack_owner( outside, faction_tacoma_commune );
        for( const item &water : here.i_at( tripoint_bub_ms( 2, 2, 0 ) ) ) {
            CHECK( water.get_owner().is_null() );
        }
    }
    SECTION( "commit preserves ownership" ) {
        transaction.commit();
        check_stack_owner( inside, faction_your_followers );
        check_stack_owner( outside, faction_tacoma_commune );
    }
    fixture.context.invalidate();
    CHECK_THROWS( fixture.context.set_item_faction( 1, 1, 2, 2, faction_your_followers.str() ) );
}

TEST_CASE( "lua_platform_mapgen_service_uses_typed_update_and_target_tokens",
           "[lua][platform][mapgen][contract]" )
{
    platform_overmap_travel_fixture fixture( 809, 39 );

    const sol::table mapgen = fixture.services["mapgen"];
    REQUIRE( mapgen.valid() );
    CHECK( mapgen["update_token"].valid() );
    CHECK( mapgen["apply"].valid() );
    CHECK( mapgen["run_update"].valid() );

    const sol::object world_object = fixture.services["world"];
    REQUIRE( world_object.valid() );
    CHECK( world_object.get_type() == sol::type::table );
}

TEST_CASE( "lua_platform_mapgen_apply_rejects_untyped_and_legacy_requests",
           "[lua][platform][mapgen][contract]" )
{
    platform_overmap_travel_fixture fixture( 811, 41 );

    const sol::table overmap = fixture.overmap_api();
    const sol::table mapgen = fixture.services["mapgen"];
    const sol::protected_function tile_token = overmap["tile_token"];
    const sol::protected_function update_token = mapgen["update_token"];
    const sol::protected_function apply = mapgen["apply"];
    const sol::protected_function run_update = mapgen["run_update"];

    const sol::protected_function_result target_result = tile_token(
                fixture.abs_omt_position( fixture.target_omt ) );
    REQUIRE( target_result.valid() );
    const sol::table target_envelope = target_result.get<sol::table>();
    REQUIRE( target_envelope["ok"].get<bool>() );
    const cata::lua_platform::overmap_tile_token target =
        target_envelope["value"].get<cata::lua_platform::overmap_tile_token>();

    const cata::lua_platform::script_game_id update_id(
        "update_mapgen", "fbmc_shelter_1_0" );
    const sol::protected_function_result update_result = update_token( update_id );
    REQUIRE( update_result.valid() );
    const sol::table update_envelope = update_result.get<sol::table>();
    REQUIRE( update_envelope["ok"].get<bool>() );
    const cata::lua_platform::mapgen_update_token update =
        update_envelope["value"].get<cata::lua_platform::mapgen_update_token>();

    const auto check_error = [&]( const char *expected_code, auto invoke ) {
        fixture.write_called = false;
        const sol::protected_function_result result = invoke();
        REQUIRE( result.valid() );
        const sol::table envelope = result.get<sol::table>();
        REQUIRE_FALSE( envelope["ok"].get<bool>() );
        CHECK( envelope["error"].get<sol::table>()["code"].get<std::string>() ==
               expected_code );
        CHECK_FALSE( fixture.write_called );
    };

    check_error( "invalid_target", [&]() {
        return apply( fixture.abs_omt_position( fixture.target_omt ), update );
    } );
    check_error( "invalid_update", [&]() {
        return apply( target, update_id );
    } );
    check_error( "invalid_target", [&]() {
        return run_update( fixture.abs_omt_position( fixture.target_omt ), update );
    } );
    check_error( "invalid_update", [&]() {
        return run_update( target, update_id );
    } );

    const std::vector<std::pair<std::string, sol::table>> invalid_options = {
        { "delay", fixture.lua.create_table_with( "delay", 1 ) },
        { "mission", fixture.lua.create_table_with( "mission", true ) },
        { "key", fixture.lua.create_table_with( "key", "legacy-key" ) },
        {
            "cancel_on_collision=false",
            fixture.lua.create_table_with( "cancel_on_collision", false )
        },
    };
    for( const auto &test_case : invalid_options ) {
        INFO( test_case.first );
        check_error( "invalid_options", [&]() {
            return apply( target, update, test_case.second );
        } );
    }

    const std::vector<std::pair<std::string, sol::table>> unsupported_transforms = {
        {
            "mirror_horizontal=true",
            fixture.lua.create_table_with( "mirror_horizontal", true )
        },
        {
            "mirror_vertical=true",
            fixture.lua.create_table_with( "mirror_vertical", true )
        },
        { "rotation=1", fixture.lua.create_table_with( "rotation", 1 ) },
        { "rotation=4", fixture.lua.create_table_with( "rotation", 4 ) },
    };
    for( const auto &test_case : unsupported_transforms ) {
        INFO( test_case.first );
        check_error( "unsupported_transform", [&]() {
            return apply( target, update, test_case.second );
        } );
    }
}

TEST_CASE( "lua_platform_mapgen_run_update_matches_native_immediate_operator",
           "[lua][platform][mapgen][semantic]" )
{
    platform_overmap_travel_fixture fixture( 813, 43 );
    const tripoint_abs_omt position = fixture.source_omt;
    const oter_id original_terrain = overmap_buffer.ter_existing( position );
    on_out_of_scope restore_terrain( [position, original_terrain]() {
        overmap_buffer.ter_set( position, original_terrain );
    } );
    overmap_buffer.ter_set( position, oter_id( "field" ) );

    struct saved_submap {
        tripoint_abs_sm position;
        submap snapshot;
    };
    const tripoint_abs_sm base = project_to<coords::sm>( position );
    std::vector<saved_submap> saved_submaps;
    for( int x = 0; x != 2; ++x ) {
        for( int y = 0; y != 2; ++y ) {
            const tripoint_abs_sm submap_position(
                base.x() + x, base.y() + y, base.z() );
            submap *source = MAPBUFFER.lookup_submap( submap_position );
            REQUIRE( source != nullptr );
            saved_submaps.push_back( { submap_position,
                                       source->get_revert_submap() } );
        }
    }
    const auto restore_submaps = [&saved_submaps, position]() {
        for( saved_submap &saved : saved_submaps ) {
            submap *target = MAPBUFFER.lookup_submap( saved.position );
            if( target != nullptr ) {
                target->revert_submap( saved.snapshot );
            }
        }
        reality_bubble().invalidate_map_cache( position.z() );
    };
    on_out_of_scope restore_map( restore_submaps );

    REQUIRE( has_update_mapgen_for( update_mapgen_fbmc_shelter_1_0 ) );
    const ret_val<void> native = run_mapgen_update_func(
                                     update_mapgen_fbmc_shelter_1_0, position, {}, nullptr );
    REQUIRE( native.success() );
    set_queued_points( g->runtime() );
    submap *const native_southeast = MAPBUFFER.lookup_submap(
                                         tripoint_abs_sm( base.x() + 1,
                                                 base.y() + 1, base.z() ) );
    REQUIRE( native_southeast != nullptr );
    const point_sm_ms changed_point( 15 - SEEX, 15 - SEEY );
    const ter_id native_terrain = native_southeast->get_ter( changed_point );
    const furn_id native_furniture = native_southeast->get_furn( changed_point );
    CHECK( native_terrain == ter_t_floor.id() );
    CHECK( native_furniture == furn_f_bulletin.id() );
    restore_submaps();

    const sol::table mapgen = fixture.services["mapgen"];
    const sol::protected_function tile_token =
        fixture.overmap_api()["tile_token"];
    const sol::protected_function_result target_result =
        tile_token( fixture.abs_omt_position( position ) );
    REQUIRE( target_result.valid() );
    const sol::table target_envelope = target_result.get<sol::table>();
    REQUIRE( target_envelope["ok"].get<bool>() );
    const cata::lua_platform::overmap_tile_token target =
        target_envelope["value"].get<cata::lua_platform::overmap_tile_token>();
    const sol::protected_function update_token = mapgen["update_token"];
    const sol::protected_function_result update_result = update_token(
                cata::lua_platform::script_game_id(
                    "update_mapgen", update_mapgen_fbmc_shelter_1_0.str() ) );
    REQUIRE( update_result.valid() );
    const sol::table update_envelope = update_result.get<sol::table>();
    REQUIRE( update_envelope["ok"].get<bool>() );
    const cata::lua_platform::mapgen_update_token update =
        update_envelope["value"].get<cata::lua_platform::mapgen_update_token>();
    fixture.write_called = false;
    const sol::protected_function run_update = mapgen["run_update"];
    const sol::protected_function_result result =
        run_update( target, update );
    REQUIRE( result.valid() );
    const sol::table envelope = result.get<sol::table>();
    REQUIRE( envelope["ok"].get<bool>() );
    CHECK( envelope["value"].get<bool>() == native.success() );
    CHECK( fixture.write_called );
    submap *const platform_southeast = MAPBUFFER.lookup_submap(
                                           tripoint_abs_sm( base.x() + 1,
                                                   base.y() + 1, base.z() ) );
    REQUIRE( platform_southeast != nullptr );
    CHECK( platform_southeast->get_ter( changed_point ) == native_terrain );
    CHECK( platform_southeast->get_furn( changed_point ) == native_furniture );
}

TEST_CASE( "lua_platform_mapgen_schedule_update_matches_native_timed_event",
           "[lua][platform][mapgen][semantic]" )
{
    platform_overmap_travel_fixture fixture( 814, 44 );
    platform_calendar_turn_scope calendar_scope;
    calendar::turn = time_point::from_turn( 1000 );

    timed_event_manager &events = get_timed_events();
    restore_on_out_of_scope<timed_event_manager> restore_events( std::move( events ) );
    events = timed_event_manager();

    const tripoint_abs_omt position = fixture.source_omt;
    REQUIRE( has_update_mapgen_for( update_mapgen_fbmc_shelter_1_0 ) );
    const sol::table mapgen = fixture.services["mapgen"];
    const sol::protected_function tile_token = fixture.overmap_api()["tile_token"];
    const sol::protected_function_result target_result =
        tile_token( fixture.abs_omt_position( position ) );
    REQUIRE( target_result.valid() );
    const sol::table target_envelope = target_result.get<sol::table>();
    REQUIRE( target_envelope["ok"].get<bool>() );
    const cata::lua_platform::overmap_tile_token target =
        target_envelope["value"].get<cata::lua_platform::overmap_tile_token>();
    const sol::protected_function update_token = mapgen["update_token"];
    const sol::protected_function_result update_result = update_token(
                cata::lua_platform::script_game_id( "update_mapgen", update_mapgen_fbmc_shelter_1_0.str() ) );
    REQUIRE( update_result.valid() );
    const sol::table update_envelope = update_result.get<sol::table>();
    REQUIRE( update_envelope["ok"].get<bool>() );
    const cata::lua_platform::mapgen_update_token update =
        update_envelope["value"].get<cata::lua_platform::mapgen_update_token>();

    const sol::protected_function schedule = mapgen["schedule_update"];
    const cata::lua_platform::script_time_duration delay =
        cata::lua_platform::script_time_duration::from_native( 1_minutes );
    const std::string key = "platform_mapgen_schedule_semantic";
    const sol::protected_function_result zero_delay = schedule(
                target, update,
                cata::lua_platform::script_time_duration::from_native( 0_turns ), key );
    CHECK_FALSE( zero_delay.valid() );
    CHECK( events.get_all().empty() );

    const time_point when = calendar::turn + 1_minutes + 1_seconds;
    events.add( timed_event_type::UPDATE_MAPGEN, when, -1,
                project_to<coords::ms>( position ), 0, update_mapgen_fbmc_shelter_1_0.str(), key );
    fixture.write_called = false;
    const sol::protected_function_result result = schedule( target, update, delay, key );
    REQUIRE( result.valid() );
    const sol::table envelope = result.get<sol::table>();
    REQUIRE( envelope["ok"].get<bool>() );
    CHECK( envelope["value"].get<cata::lua_platform::script_time_point>().to_native() == when );
    CHECK( fixture.write_called );

    const std::list<timed_event> &queued = events.get_all();
    REQUIRE( queued.size() == 2 );
    auto native = queued.begin();
    auto platform = native;
    ++platform;
    CHECK( platform->type == native->type );
    CHECK( platform->when == native->when );
    CHECK( platform->faction_id == native->faction_id );
    CHECK( platform->map_square == native->map_square );
    CHECK( platform->map_point == native->map_point );
    CHECK( platform->strength == native->strength );
    CHECK( platform->string_id == native->string_id );
    CHECK( platform->key == native->key );
}

TEST_CASE( "lua_platform_mapgen_apply_reports_preflight_rejection_without_mutation",
           "[lua][platform][mapgen][transaction]" )
{
    platform_overmap_travel_fixture fixture( 812, 42 );

    const sol::table overmap = fixture.overmap_api();
    const sol::table mapgen = fixture.services["mapgen"];
    const sol::protected_function tile_token = overmap["tile_token"];
    const sol::protected_function update_token = mapgen["update_token"];
    const sol::protected_function apply = mapgen["apply"];

    const sol::protected_function_result target_result = tile_token(
                fixture.abs_omt_position( fixture.target_omt ) );
    REQUIRE( target_result.valid() );
    const sol::table target_envelope = target_result.get<sol::table>();
    REQUIRE( target_envelope["ok"].get<bool>() );
    const cata::lua_platform::overmap_tile_token target =
        target_envelope["value"].get<cata::lua_platform::overmap_tile_token>();

    const cata::lua_platform::script_game_id update_id(
        "update_mapgen", "fbbb" );
    const sol::protected_function_result update_result = update_token( update_id );
    REQUIRE( update_result.valid() );
    const sol::table update_envelope = update_result.get<sol::table>();
    REQUIRE( update_envelope["ok"].get<bool>() );
    const cata::lua_platform::mapgen_update_token update =
        update_envelope["value"].get<cata::lua_platform::mapgen_update_token>();

    fixture.write_called = false;
    const std::uint64_t epoch_before =
        cata::lua_platform::map_mutation_epoch();
    const sol::protected_function_result result = apply( target, update );
    REQUIRE( result.valid() );
    CHECK_FALSE( fixture.write_called );
    const sol::table envelope = result.get<sol::table>();
    REQUIRE_FALSE( envelope["ok"].get<bool>() );
    const sol::table error = envelope["error"].get<sol::table>();
    CHECK( error["state"].get<std::string>() == "rejected" );
    CHECK( error["code"].get<std::string>() == "unsafe_operator" );
    const sol::object footprint = error["footprint"];
    CHECK( footprint.get_type() == sol::type::nil );
    CHECK( cata::lua_platform::map_mutation_epoch() == epoch_before );
}

TEST_CASE( "lua_platform_mapgen_update_tokens_reject_invalid_and_stale_context",
           "[lua][platform][mapgen][tokens]" )
{
    platform_overmap_travel_fixture fixture( 810, 40 );
    const sol::table mapgen = fixture.services["mapgen"];
    const sol::protected_function update_token = mapgen["update_token"];
    const cata::lua_platform::script_game_id valid_update(
        "update_mapgen", "fbmc_shelter_1_0" );
    REQUIRE( valid_update.is_valid() );

    const sol::protected_function_result token_result = update_token( valid_update );
    REQUIRE( token_result.valid() );
    const sol::table token_envelope = token_result.get<sol::table>();
    REQUIRE( token_envelope["ok"].get<bool>() );
    const cata::lua_platform::mapgen_update_token token =
        token_envelope["value"].get<cata::lua_platform::mapgen_update_token>();
    CHECK( token.id() == valid_update );
    CHECK( token.runtime_generation() == fixture.runtime.generation() );
    CHECK( token.world_generation() == fixture.world );
    CHECK( token.owner_is_current() );

    const auto check_invalid_id = [&](
    const cata::lua_platform::script_game_id & id ) {
        const sol::protected_function_result result = update_token( id );
        REQUIRE( result.valid() );
        const sol::table envelope = result.get<sol::table>();
        REQUIRE_FALSE( envelope["ok"].get<bool>() );
        CHECK( envelope["error"].get<sol::table>()["code"].get<std::string>() ==
               "invalid_id" );
    };
    check_invalid_id( cata::lua_platform::script_game_id(
                          "terrain", "t_floor" ) );
    check_invalid_id( cata::lua_platform::script_game_id(
                          "update_mapgen", "lua_platform_missing_update" ) );

    const cata::lua_platform::game_handle_runtime stale_runtime(
        fixture.owner, fixture.runtime.generation() + 1 );
    const std::optional<cata::lua_platform::game_handle_error> runtime_error =
        cata::lua_platform::validate_mapgen_update_token(
            token, stale_runtime, fixture.world );
    REQUIRE( runtime_error.has_value() );
    CHECK( runtime_error->code == "stale_runtime" );

    const std::optional<cata::lua_platform::game_handle_error> world_error =
        cata::lua_platform::validate_mapgen_update_token(
            token, fixture.runtime, fixture.world + 1 );
    REQUIRE( world_error.has_value() );
    CHECK( world_error->code == "stale_world" );

    fixture.owner->retire();
    CHECK_FALSE( token.owner_is_current() );
    const std::optional<cata::lua_platform::game_handle_error> owner_error =
        cata::lua_platform::validate_mapgen_update_token(
            token, fixture.runtime, fixture.world );
    REQUIRE( owner_error.has_value() );
    CHECK( owner_error->code == "stale_owner" );
}

TEST_CASE( "lua_platform_overmap_tile_token_rejects_stale_runtime_world_and_owner",
           "[lua][platform][overmap]" )
{
    platform_overmap_travel_fixture fixture( 801, 31 );
    const tripoint_abs_omt avatar_omt_before = get_avatar().pos_abs_omt();
    const tripoint_abs_sm map_abs_sub_before = get_map().get_abs_sub();
    const sol::protected_function tile_token = fixture.overmap_api()["tile_token"];

    const sol::protected_function_result token_result = tile_token(
                fixture.abs_omt_position( fixture.target_omt ) );
    REQUIRE( token_result.valid() );
    const sol::table token_envelope = token_result.get<sol::table>();
    REQUIRE( token_envelope["ok"].get<bool>() );
    const cata::lua_platform::overmap_tile_token token =
        token_envelope["value"].get<cata::lua_platform::overmap_tile_token>();
    CHECK( token.native_position() == fixture.target_omt );
    CHECK( token.runtime_generation() == fixture.runtime.generation() );
    CHECK( token.world_generation() == fixture.world );
    CHECK( token.owner_is_current() );

    const auto check_wrong_frame = [&](
    const cata::lua_platform::script_tripoint_coord & position ) {
        const sol::protected_function_result result = tile_token( position );
        REQUIRE( result.valid() );
        const sol::table envelope = result.get<sol::table>();
        REQUIRE_FALSE( envelope["ok"].get<bool>() );
        CHECK( envelope["error"].get<sol::table>()
               ["code"].get<std::string>() == "invalid_position" );
    };

    check_wrong_frame( cata::lua_platform::script_tripoint_coord::from_native(
                           coords::origin::abs, coords::scale::map_square,
                           fixture.target_omt.raw() ) );
    check_wrong_frame( cata::lua_platform::script_tripoint_coord::from_native(
                           coords::origin::relative,
                           coords::scale::overmap_terrain,
                           fixture.target_omt.raw() ) );
    const cata::lua_platform::game_handle_runtime wrong_runtime(
        fixture.owner, fixture.runtime.generation() + 1 );
    const auto wrong_runtime_error =
        cata::lua_platform::validate_overmap_tile_token(
            token, wrong_runtime, fixture.world );
    REQUIRE( wrong_runtime_error.has_value() );
    CHECK( wrong_runtime_error->code == "stale_runtime" );

    const auto wrong_world_error =
        cata::lua_platform::validate_overmap_tile_token(
            token, fixture.runtime, fixture.world + 1 );
    REQUIRE( wrong_world_error.has_value() );
    CHECK( wrong_world_error->code == "stale_world" );

    CHECK_FALSE( cata::lua_platform::validate_overmap_tile_token(
                     token, fixture.runtime, fixture.world ).has_value() );

    cata::lua_platform::reset_overmap_tile_tokens();
    CHECK_FALSE( token.owner_is_current() );
    const auto owner_error = cata::lua_platform::validate_overmap_tile_token(
                                 token, fixture.runtime, fixture.world );
    REQUIRE( owner_error.has_value() );
    CHECK( owner_error->code == "stale_owner" );

    CHECK( get_avatar().pos_abs_omt() == avatar_omt_before );
    CHECK( get_map().get_abs_sub() == map_abs_sub_before );
}

TEST_CASE( "lua_platform_overmap_travel_to_omt_requires_exact_token",
           "[lua][platform][overmap][relocation]" )
{
    platform_overmap_travel_fixture fixture( 802, 32 );
    const sol::protected_function tile_token = fixture.overmap_api()["tile_token"];
    const sol::protected_function_result token_result = tile_token(
                fixture.abs_omt_position( fixture.target_omt ) );
    REQUIRE( token_result.valid() );
    const sol::table token_envelope = token_result.get<sol::table>();
    REQUIRE( token_envelope["ok"].get<bool>() );
    const cata::lua_platform::overmap_tile_token token =
        token_envelope["value"].get<cata::lua_platform::overmap_tile_token>();
    REQUIRE_FALSE( cata::lua_platform::validate_overmap_tile_token(
                       token, fixture.runtime, fixture.world ).has_value() );

    const std::size_t avatar_identity_generation =
        fixture.avatar_handle.identity_generation();
    const std::uint64_t epoch_before =
        cata::lua_platform::map_mutation_epoch();
    const tripoint_abs_omt source_omt = get_avatar().pos_abs_omt();
    const tripoint_abs_sm source_map_abs_sub = get_map().get_abs_sub();
    const sol::protected_function travel_to_omt =
        fixture.relocation_api()["travel_to_omt"];
    const sol::table strict_options = fixture.lua.create_table_with(
                                          "strict", true );

    const sol::protected_function_result raw_target = travel_to_omt(
                fixture.avatar_handle,
                fixture.abs_omt_position( fixture.target_omt ), strict_options );
    REQUIRE_FALSE( raw_target.valid() );
    CHECK( get_avatar().pos_abs_omt() == source_omt );
    CHECK( get_map().get_abs_sub() == source_map_abs_sub );
    CHECK( cata::lua_platform::map_mutation_epoch() == epoch_before );

    const sol::protected_function_result moved = travel_to_omt(
                fixture.avatar_handle, token, strict_options );
    REQUIRE( moved.valid() );
    const sol::table moved_envelope = moved.get<sol::table>();
    REQUIRE( moved_envelope["ok"].get<bool>() );
    const sol::table moved_value = moved_envelope["value"].get<sol::table>();
    CHECK( moved_value["scope"].get<std::string>() == "avatar" );
    CHECK( moved_value["changed"].get<bool>() );
    CHECK( get_avatar().pos_abs_omt() == fixture.target_omt );
    CHECK( cata::lua_platform::map_mutation_epoch() == epoch_before + 1 );

    const cata::lua_platform::game_handle returned_handle =
        moved_value["handle"].get<cata::lua_platform::game_handle>();
    CHECK( returned_handle.identity_generation() == avatar_identity_generation );
    const std::optional<cata::lua_platform::game_handle_error> token_error =
        cata::lua_platform::validate_overmap_tile_token(
            token, fixture.runtime, fixture.world );
    CHECK_FALSE( token_error.has_value() );

    const std::uint64_t epoch_after_commit =
        cata::lua_platform::map_mutation_epoch();
    const sol::protected_function_result repeated = travel_to_omt(
                returned_handle, token, strict_options );
    REQUIRE( repeated.valid() );
    const sol::table repeated_envelope = repeated.get<sol::table>();
    REQUIRE( repeated_envelope["ok"].get<bool>() );
    const sol::table repeated_value = repeated_envelope["value"].get<sol::table>();
    CHECK( repeated_value["scope"].get<std::string>() == "avatar" );
    CHECK_FALSE( repeated_value["changed"].get<bool>() );
    CHECK( get_avatar().pos_abs_omt() == fixture.target_omt );
    CHECK( cata::lua_platform::map_mutation_epoch() == epoch_after_commit );

    const sol::table relocation = fixture.relocation_api();
    CHECK_FALSE( relocation["overmap_at"].valid() );

    cata::lua_platform::reset_overmap_tile_tokens();
    const std::uint64_t epoch_before_stale =
        cata::lua_platform::map_mutation_epoch();
    const sol::protected_function_result stale = travel_to_omt(
                returned_handle, token, strict_options );
    REQUIRE( stale.valid() );
    const sol::table stale_envelope = stale.get<sol::table>();
    REQUIRE_FALSE( stale_envelope["ok"].get<bool>() );
    CHECK( stale_envelope["error"].get<sol::table>()
           ["code"].get<std::string>() == "stale_owner" );
    CHECK( get_avatar().pos_abs_omt() == fixture.target_omt );
    CHECK( cata::lua_platform::map_mutation_epoch() == epoch_before_stale );
}

TEST_CASE( "lua_platform_overmap_tile_edit_uses_revision_and_keeps_token_stable",
           "[lua][platform][overmap][mutation]" )
{
    platform_overmap_travel_fixture fixture( 803, 33 );
    REQUIRE( fixture.edit_ready );

    const sol::table overmap = fixture.overmap_api();
    const sol::protected_function tile_token = overmap["tile_token"];
    const sol::protected_function_result source_token_result = tile_token(
                fixture.abs_omt_position( fixture.source_omt ) );
    REQUIRE( source_token_result.valid() );
    const sol::table source_token_envelope = source_token_result.get<sol::table>();
    REQUIRE( source_token_envelope["ok"].get<bool>() );
    const cata::lua_platform::overmap_tile_token token =
        source_token_envelope["value"].get<cata::lua_platform::overmap_tile_token>();

    const sol::protected_function snapshot = overmap["snapshot"];
    const sol::protected_function_result before_result = snapshot( token );
    REQUIRE( before_result.valid() );
    const sol::table before_envelope = before_result.get<sol::table>();
    REQUIRE( before_envelope["ok"].get<bool>() );
    const sol::table before_snapshot = before_envelope["value"].get<sol::table>();
    const std::size_t before_revision =
        before_snapshot["revision"].get<std::size_t>();
    const bool before_explored = before_snapshot["explored"].get<bool>();

    sol::table changes = fixture.lua.create_table();
    changes["set_explored"] = !before_explored;
    changes["set_note"] = fixture.lua.create_table_with(
                              "value", "platform edit" );
    changes["set_note_danger"] = fixture.lua.create_table_with(
                                     "dangerous", true, "radius", 3 );

    const sol::protected_function edit = overmap["edit"];
    const sol::protected_function_result committed = edit(
                token, before_revision, changes );
    REQUIRE( committed.valid() );
    const sol::table committed_envelope = committed.get<sol::table>();
    REQUIRE( committed_envelope["ok"].get<bool>() );
    const sol::table committed_value = committed_envelope["value"].get<sol::table>();
    CHECK( committed_value["accepted"].get<bool>() );
    CHECK( committed_value["changed"].get<bool>() );
    const std::size_t committed_revision =
        committed_value["revision"].get<std::size_t>();
    CHECK( committed_revision == before_revision + 1 );
    const sol::table committed_snapshot =
        committed_value["snapshot"].get<sol::table>();
    CHECK( committed_snapshot["revision"].get<std::size_t>() == committed_revision );
    CHECK( committed_snapshot["explored"].get<bool>() == !before_explored );
    CHECK( committed_snapshot["note"].get<std::string>() == "platform edit" );
    CHECK( committed_snapshot["note_dangerous"].get<bool>() );
    CHECK( committed_snapshot["note_danger_radius"].get<int>() == 3 );
    CHECK_FALSE( cata::lua_platform::validate_overmap_tile_token(
                     token, fixture.runtime, fixture.world ).has_value() );

    const sol::protected_function_result stale = edit(
                token, before_revision, changes );
    REQUIRE( stale.valid() );
    const sol::table stale_envelope = stale.get<sol::table>();
    REQUIRE_FALSE( stale_envelope["ok"].get<bool>() );
    CHECK( stale_envelope["error"].get<sol::table>()
           ["code"].get<std::string>() == "stale_revision" );

    const sol::protected_function_result after_stale_result = snapshot( token );
    REQUIRE( after_stale_result.valid() );
    const sol::table after_stale_envelope = after_stale_result.get<sol::table>();
    REQUIRE( after_stale_envelope["ok"].get<bool>() );
    const sol::table after_stale_snapshot =
        after_stale_envelope["value"].get<sol::table>();
    CHECK( after_stale_snapshot["revision"].get<std::size_t>() == committed_revision );
    CHECK( after_stale_snapshot["explored"].get<bool>() ==
           committed_snapshot["explored"].get<bool>() );
    CHECK( after_stale_snapshot["note"].get<std::string>() ==
           committed_snapshot["note"].get<std::string>() );
    CHECK( after_stale_snapshot["note_dangerous"].get<bool>() ==
           committed_snapshot["note_dangerous"].get<bool>() );
    CHECK( after_stale_snapshot["note_danger_radius"].get<int>() ==
           committed_snapshot["note_danger_radius"].get<int>() );

    const sol::protected_function_result repeated = edit(
                token, committed_revision, changes );
    REQUIRE( repeated.valid() );
    const sol::table repeated_envelope = repeated.get<sol::table>();
    REQUIRE( repeated_envelope["ok"].get<bool>() );
    const sol::table repeated_value = repeated_envelope["value"].get<sol::table>();
    CHECK( repeated_value["accepted"].get<bool>() );
    CHECK_FALSE( repeated_value["changed"].get<bool>() );
    CHECK( repeated_value["previous_revision"].get<std::size_t>() == committed_revision );
    CHECK( repeated_value["revision"].get<std::size_t>() == committed_revision );
}

TEST_CASE( "lua_platform_overmap_tile_edit_seen_uses_revision",
           "[lua][platform][overmap][mutation]" )
{
    platform_overmap_travel_fixture fixture( 804, 34 );
    REQUIRE( fixture.edit_ready );

    const sol::table overmap = fixture.overmap_api();
    const sol::protected_function tile_token = overmap["tile_token"];
    const sol::protected_function_result source_token_result = tile_token(
                fixture.abs_omt_position( fixture.source_omt ) );
    REQUIRE( source_token_result.valid() );
    const sol::table source_token_envelope = source_token_result.get<sol::table>();
    REQUIRE( source_token_envelope["ok"].get<bool>() );
    const cata::lua_platform::overmap_tile_token token =
        source_token_envelope["value"].get<cata::lua_platform::overmap_tile_token>();

    const sol::protected_function snapshot = overmap["snapshot"];
    const sol::protected_function_result before_result = snapshot( token );
    REQUIRE( before_result.valid() );
    const sol::table before_envelope = before_result.get<sol::table>();
    REQUIRE( before_envelope["ok"].get<bool>() );
    const sol::table before_snapshot = before_envelope["value"].get<sol::table>();
    const std::size_t before_revision =
        before_snapshot["revision"].get<std::size_t>();

    const om_vision_level before_native =
        fixture.source_overmap->seen( fixture.source_local );
    const om_vision_level target =
        before_native == om_vision_level::full ?
        om_vision_level::unseen : om_vision_level::full;
    sol::table changes = fixture.lua.create_table();
    changes["set_seen"] = cata::lua_platform::script_enum_value::from(
                              "OmVisionLevel",
                              target == om_vision_level::full ? "full" : "unseen" );

    const sol::protected_function edit = overmap["edit"];
    const sol::protected_function_result committed = edit(
                token, before_revision, changes );
    REQUIRE( committed.valid() );
    const sol::table committed_envelope = committed.get<sol::table>();
    REQUIRE( committed_envelope["ok"].get<bool>() );
    const sol::table committed_value = committed_envelope["value"].get<sol::table>();
    CHECK( committed_value["changed"].get<bool>() );
    const std::size_t committed_revision =
        committed_value["revision"].get<std::size_t>();
    CHECK( committed_revision == before_revision + 1 );
    CHECK( fixture.source_overmap->seen( fixture.source_local ) == target );
}

TEST_CASE( "lua_platform_overmap_tile_edit_rejects_invalid_changes_and_removes_legacy_mutators",
           "[lua][platform][overmap][mutation]" )
{
    SECTION( "invalid note/danger" ) {
        platform_overmap_travel_fixture fixture( 805, 35 );
        REQUIRE( fixture.edit_ready );

        const sol::table overmap = fixture.overmap_api();
        const sol::protected_function tile_token = overmap["tile_token"];
        const sol::protected_function_result source_token_result = tile_token(
                    fixture.abs_omt_position( fixture.source_omt ) );
        REQUIRE( source_token_result.valid() );
        const sol::table source_token_envelope = source_token_result.get<sol::table>();
        REQUIRE( source_token_envelope["ok"].get<bool>() );
        const cata::lua_platform::overmap_tile_token token =
            source_token_envelope["value"].get<cata::lua_platform::overmap_tile_token>();

        const sol::protected_function snapshot = overmap["snapshot"];
        const sol::protected_function_result before_result = snapshot( token );
        REQUIRE( before_result.valid() );
        const sol::table before_envelope = before_result.get<sol::table>();
        REQUIRE( before_envelope["ok"].get<bool>() );
        const sol::table before_snapshot = before_envelope["value"].get<sol::table>();
        const std::size_t before_revision =
            before_snapshot["revision"].get<std::size_t>();
        const bool before_has_note = before_snapshot["note"].is<std::string>();
        const std::string before_note = before_has_note ?
                                        before_snapshot["note"].get<std::string>() :
                                        std::string();
        const bool before_note_dangerous =
            before_snapshot["note_dangerous"].get<bool>();
        const int before_note_danger_radius =
            before_snapshot["note_danger_radius"].get<int>();

        sol::table changes = fixture.lua.create_table();
        changes["set_note"] = fixture.lua.create_table_with(
                                  "clear", true );
        changes["set_note_danger"] = fixture.lua.create_table_with(
                                         "dangerous", true, "radius", 3 );

        const sol::protected_function edit = overmap["edit"];
        const sol::protected_function_result rejected = edit(
                    token, before_revision, changes );
        REQUIRE( rejected.valid() );
        const sol::table rejected_envelope = rejected.get<sol::table>();
        REQUIRE_FALSE( rejected_envelope["ok"].get<bool>() );
        CHECK( rejected_envelope["error"].get<sol::table>()
               ["code"].get<std::string>() == "invalid_change" );

        const sol::protected_function_result after_result = snapshot( token );
        REQUIRE( after_result.valid() );
        const sol::table after_envelope = after_result.get<sol::table>();
        REQUIRE( after_envelope["ok"].get<bool>() );
        const sol::table after_snapshot = after_envelope["value"].get<sol::table>();
        CHECK( after_snapshot["revision"].get<std::size_t>() == before_revision );
        CHECK( after_snapshot["note"].is<std::string>() == before_has_note );
        if( before_has_note ) {
            CHECK( after_snapshot["note"].get<std::string>() == before_note );
        }
        CHECK( after_snapshot["note_dangerous"].get<bool>() ==
               before_note_dangerous );
        CHECK( after_snapshot["note_danger_radius"].get<int>() ==
               before_note_danger_radius );
    }

    SECTION( "unknown field" ) {
        platform_overmap_travel_fixture fixture( 806, 36 );
        REQUIRE( fixture.edit_ready );

        const sol::table overmap = fixture.overmap_api();
        const sol::protected_function tile_token = overmap["tile_token"];
        const sol::protected_function_result source_token_result = tile_token(
                    fixture.abs_omt_position( fixture.source_omt ) );
        REQUIRE( source_token_result.valid() );
        const sol::table source_token_envelope = source_token_result.get<sol::table>();
        REQUIRE( source_token_envelope["ok"].get<bool>() );
        const cata::lua_platform::overmap_tile_token token =
            source_token_envelope["value"].get<cata::lua_platform::overmap_tile_token>();

        const sol::protected_function snapshot = overmap["snapshot"];
        const sol::protected_function_result before_result = snapshot( token );
        REQUIRE( before_result.valid() );
        const sol::table before_envelope = before_result.get<sol::table>();
        REQUIRE( before_envelope["ok"].get<bool>() );
        const sol::table before_snapshot = before_envelope["value"].get<sol::table>();
        const std::size_t before_revision =
            before_snapshot["revision"].get<std::size_t>();
        const std::string before_terrain =
            before_snapshot["terrain"].get <
            cata::lua_platform::script_game_id > ().value();

        sol::table changes = fixture.lua.create_table();
        changes["unknown"] = true;

        const sol::protected_function edit = overmap["edit"];
        const sol::protected_function_result rejected = edit(
                    token, before_revision, changes );
        REQUIRE( rejected.valid() );
        const sol::table rejected_envelope = rejected.get<sol::table>();
        REQUIRE_FALSE( rejected_envelope["ok"].get<bool>() );
        CHECK( rejected_envelope["error"].get<sol::table>()
               ["code"].get<std::string>() == "invalid_change" );

        const sol::protected_function_result after_result = snapshot( token );
        REQUIRE( after_result.valid() );
        const sol::table after_envelope = after_result.get<sol::table>();
        REQUIRE( after_envelope["ok"].get<bool>() );
        const sol::table after_snapshot = after_envelope["value"].get<sol::table>();
        CHECK( after_snapshot["revision"].get<std::size_t>() == before_revision );
        CHECK( after_snapshot["terrain"].get <
               cata::lua_platform::script_game_id > ().value() == before_terrain );
    }

    SECTION( "legacy mutators removed" ) {
        platform_overmap_travel_fixture fixture( 807, 37 );
        REQUIRE( fixture.edit_ready );

        const sol::table overmap = fixture.overmap_api();
        const sol::protected_function tile_token = overmap["tile_token"];
        const sol::protected_function_result source_token_result = tile_token(
                    fixture.abs_omt_position( fixture.source_omt ) );
        REQUIRE( source_token_result.valid() );
        const sol::table source_token_envelope = source_token_result.get<sol::table>();
        REQUIRE( source_token_envelope["ok"].get<bool>() );
        const cata::lua_platform::overmap_tile_token token =
            source_token_envelope["value"].get<cata::lua_platform::overmap_tile_token>();

        const sol::protected_function snapshot = overmap["snapshot"];
        const sol::protected_function_result before_result = snapshot( token );
        REQUIRE( before_result.valid() );
        const sol::table before_envelope = before_result.get<sol::table>();
        REQUIRE( before_envelope["ok"].get<bool>() );
        const sol::table before_snapshot = before_envelope["value"].get<sol::table>();
        CHECK( before_snapshot["revision"].is<lua_Integer>() );

        CHECK_FALSE( overmap["set_terrain"].valid() );
        CHECK_FALSE( overmap["set_seen"].valid() );
        CHECK_FALSE( overmap["set_explored"].valid() );
        CHECK_FALSE( overmap["set_note"].valid() );
        CHECK_FALSE( overmap["set_note_danger"].valid() );
        CHECK( overmap["tile_token"].valid() );
        CHECK( overmap["snapshot"].valid() );
        CHECK( overmap["edit"].valid() );
        CHECK_FALSE( overmap["tile"].valid() );
        CHECK( overmap["reveal"].valid() );
        CHECK( overmap["reveal_route"].valid() );
    }

    SECTION( "generated terrain" ) {
        platform_overmap_travel_fixture fixture( 808, 38 );
        REQUIRE( fixture.edit_ready );
        REQUIRE( fixture.source_overmap->is_omt_generated( fixture.source_local ) );

        const sol::table overmap = fixture.overmap_api();
        const sol::protected_function tile_token = overmap["tile_token"];
        const sol::protected_function_result source_token_result = tile_token(
                    fixture.abs_omt_position( fixture.source_omt ) );
        REQUIRE( source_token_result.valid() );
        const sol::table source_token_envelope = source_token_result.get<sol::table>();
        REQUIRE( source_token_envelope["ok"].get<bool>() );
        const cata::lua_platform::overmap_tile_token token =
            source_token_envelope["value"].get<cata::lua_platform::overmap_tile_token>();

        const sol::protected_function snapshot = overmap["snapshot"];
        const sol::protected_function_result before_result = snapshot( token );
        REQUIRE( before_result.valid() );
        const sol::table before_envelope = before_result.get<sol::table>();
        REQUIRE( before_envelope["ok"].get<bool>() );
        const sol::table before_snapshot = before_envelope["value"].get<sol::table>();
        const std::size_t before_revision =
            before_snapshot["revision"].get<std::size_t>();
        const cata::lua_platform::script_game_id current_terrain =
            before_snapshot["terrain"].get<cata::lua_platform::script_game_id>();
        const oter_id before_native_terrain =
            fixture.source_overmap->ter( fixture.source_local );

        const cata::lua_platform::script_game_id field(
            "overmap_terrain", "field" );
        const cata::lua_platform::script_game_id forest(
            "overmap_terrain", "forest" );
        const cata::lua_platform::script_game_id target =
            field.is_valid() && field.value() != current_terrain.value() ?
            field : forest;
        REQUIRE( target.is_valid() );
        REQUIRE( target.value() != current_terrain.value() );

        sol::table changes = fixture.lua.create_table();
        changes["set_terrain"] = target;

        const sol::protected_function edit = overmap["edit"];
        const sol::protected_function_result rejected = edit(
                    token, before_revision, changes );
        REQUIRE( rejected.valid() );
        const sol::table rejected_envelope = rejected.get<sol::table>();
        REQUIRE_FALSE( rejected_envelope["ok"].get<bool>() );
        CHECK( rejected_envelope["error"].get<sol::table>()
               ["code"].get<std::string>() == "already_generated" );
        CHECK( fixture.source_overmap->ter( fixture.source_local ) ==
               before_native_terrain );

        const sol::protected_function_result after_result = snapshot( token );
        REQUIRE( after_result.valid() );
        const sol::table after_envelope = after_result.get<sol::table>();
        REQUIRE( after_envelope["ok"].get<bool>() );
        const sol::table after_snapshot = after_envelope["value"].get<sol::table>();
        CHECK( after_snapshot["revision"].get<std::size_t>() == before_revision );
        CHECK( after_snapshot["terrain"].get <
               cata::lua_platform::script_game_id > ().value() ==
               current_terrain.value() );
    }
}

#endif // CATA_ENABLE_LUA_PLATFORM
