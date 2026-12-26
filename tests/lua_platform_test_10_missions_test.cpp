#include "domains/character/char_progression_social_ops.h"
#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM
#include "domains/character/character_id.h"
#include "domains/systems/coordinates.h"
#include "domains/dialogue/dialogue_chatbin.h"
#include "domains/systems/debug.h"
#include "domains/systems/flexbuffer_json.h"
#include "legacy_frontends/game.h"
#include "domains/systems/json.h"
#include "scripting/lua_platform/lua_platform_bindings_values.h"
#include "scripting/lua_platform/lua_platform_dialogue.h"
#include "scripting/lua_platform/lua_platform_handle.h"
#include "scripting/lua_platform/lua_platform_missions.h"
#include "scripting/lua_platform/lua_platform_npcs.h"
#include "domains/map/map.h"
#include "domains/map/map_helpers.h"
#include "domains/missions/mission.h"
#include "domains/npc/npc_opinion.h"
#include "domains/map/point.h"
#include "domains/dialogue/talker.h"
#include "domains/systems/type_id.h"
#include <cstddef>
#include <functional>
#include <initializer_list>
#include <memory>
#include <sstream>
#include <string>
#include <vector>

#include "avatar.h"
#include "cata_catch.h"
#include "game.h"
#include "domains/dialogue/dialogue.h"
#include "domains/systems/json_loader.h"
#include "scripting/lua_platform/lua_platform_npc_services.h"
#include "scripting/lua_platform/lua_platform_runtime_internal.h"
#include "legacy_frontends/legacy_world_globals.h"
#include "scripting/lua_platform/lua_platform_sol.h"
#include "domains/npc/npc.h"
#include "domains/systems/cata_scope_helpers.h"
#include "domains/character/player_control.h"
#include "player_helpers.h"
#include "domains/npc/npctalk.h"


static const mission_type_id mission_TEST_MISSION_GOAL_CONDITION1( "TEST_MISSION_GOAL_CONDITION1" );

TEST_CASE( "lua_platform_mission_tokens_reject_replacement_and_stale_context",
           "[lua][platform][missions]" )
{
    const cata::lua_platform::game_handle_runtime_owner_ptr owner =
        cata::lua_platform::make_game_handle_runtime_owner();
    const cata::lua_platform::game_handle_runtime_owner_ptr other_owner =
        cata::lua_platform::make_game_handle_runtime_owner();
    const cata::lua_platform::game_handle_runtime runtime( owner, 61 );
    const cata::lua_platform::game_handle_runtime other_runtime( other_owner, 61 );
    const cata::lua_platform::mission_token original(
        7001, 3, runtime, 17 );
    const cata::lua_platform::mission_token same_instance(
        7001, 3, runtime, 17 );
    const cata::lua_platform::mission_token replacement(
        7001, 4, runtime, 17 );
    const cata::lua_platform::mission_token other_world(
        7001, 3, runtime, 18 );
    const cata::lua_platform::mission_token other_owner_token(
        7001, 3, other_runtime, 17 );

    CHECK( original == same_instance );
    CHECK_FALSE( original == replacement );
    CHECK_FALSE( original == other_world );
    CHECK_FALSE( original == other_owner_token );
    CHECK( original.belongs_to( runtime ) );
    CHECK_FALSE( original.belongs_to( other_runtime ) );
    CHECK( original.identity_generation() == 3 );
    CHECK( replacement.identity_generation() == 4 );

    owner->retire();
    CHECK_FALSE( original.belongs_to( runtime ) );
}

TEST_CASE( "lua_platform_mission_api_requires_explicit_owner_and_generation",
           "[lua][platform][missions]" )
{
    const cata::lua_platform::game_handle_runtime_owner_ptr owner =
        cata::lua_platform::make_game_handle_runtime_owner();
    const cata::lua_platform::game_handle_runtime_owner_ptr other_owner =
        cata::lua_platform::make_game_handle_runtime_owner();
    const cata::lua_platform::game_handle_runtime runtime( owner, 62 );
    const cata::lua_platform::game_handle_runtime other_runtime( other_owner, 62 );
    cata::lua_platform::game_handle_runtime active_runtime = runtime;
    std::size_t active_world = 19;
    bool read_gate_called = false;
    bool write_gate_called = false;
    sol::state lua;
    sol::table services = lua.create_table();
    cata::lua_platform::install_game_handle_api(
        lua, services,
    [&]() {
        return active_runtime;
    },
    [&]() {
        return active_world;
    },
    [&]() {
        read_gate_called = true;
    } );
    cata::lua_platform::install_mission_api(
        services,
    [&]() {
        return active_runtime;
    },
    [&]() {
        return active_world;
    },
    [&]() {
        read_gate_called = true;
    },
    [&]() {
        write_gate_called = true;
    } );

    const sol::table missions = services["missions"];
    CHECK_FALSE( missions["current"].valid() );
    CHECK_FALSE( missions["avatar_has_active"].valid() );
    const cata::lua_platform::mission_token token(
        7002, 1, runtime, active_world );
    const sol::protected_function get = missions["get"];

    active_runtime = other_runtime;
    const sol::protected_function_result wrong_owner = get( token );
    REQUIRE( wrong_owner.valid() );
    const sol::table wrong_owner_result = wrong_owner.get<sol::table>();
    CHECK_FALSE( wrong_owner_result["ok"].get<bool>() );
    CHECK( wrong_owner_result["error"].get<sol::table>()["code"].get<std::string>() ==
           "stale_runtime" );

    active_runtime = runtime;
    active_world = 20;
    const sol::protected_function_result wrong_world = get( token );
    REQUIRE( wrong_world.valid() );
    const sol::table wrong_world_result = wrong_world.get<sol::table>();
    CHECK_FALSE( wrong_world_result["ok"].get<bool>() );
    CHECK( wrong_world_result["error"].get<sol::table>()["code"].get<std::string>() ==
           "stale_world" );
    CHECK( read_gate_called );
    CHECK_FALSE( write_gate_called );
}

TEST_CASE( "lua_platform_active_mission_pages_preserve_native_order_and_tokens",
           "[lua][platform][missions]" )
{
    avatar owner;
    if( g != nullptr ) {
        owner.bind_world( &g->runtime() );
    }
    owner.normalize();
    ccb::domains::character::setID( owner,  character_id( 7301 ), true );
    ccb::domains::character::reset_all_missions( owner );
    get_missions().clear_all();
    struct mission_test_cleanup {
        avatar &owner;
        ~mission_test_cleanup() {
            ccb::domains::character::reset_all_missions( owner );
            get_missions().clear_all();
        }
    } cleanup{ owner };

    mission *first_uid = get_missions().reserve_new(
                             mission_TEST_MISSION_GOAL_CONDITION1, character_id() );
    mission *second_uid = get_missions().reserve_new(
                              mission_TEST_MISSION_GOAL_CONDITION1, character_id() );
    REQUIRE( first_uid != nullptr );
    REQUIRE( second_uid != nullptr );
    // Reverse assignment order from UID order. Native finish/remove effects
    // use the active vector's first matching mission, not the sorted UID list.
    second_uid->assign( owner );
    first_uid->assign( owner );
    const std::vector<mission *> native_order =
        owner.get_active_missions();
    REQUIRE( native_order.size() == 2 );
    CHECK( native_order[0] == second_uid );
    CHECK( native_order[1] == first_uid );

    const cata::lua_platform::game_handle_runtime_owner_ptr runtime_owner =
        cata::lua_platform::make_game_handle_runtime_owner();
    const cata::lua_platform::game_handle_runtime runtime(
        runtime_owner, 64 );
    std::size_t active_world = 22;
    sol::state lua;
    sol::table services = lua.create_table();
    const auto current_runtime = [runtime]() {
        return runtime;
    };
    const auto current_world = [&active_world]() {
        return active_world;
    };
    cata::lua_platform::install_value_type_api(
    lua, services, []() {} );
    cata::lua_platform::install_game_handle_api(
    lua, services, current_runtime, current_world, []() {} );
    cata::lua_platform::install_mission_api(
    services, current_runtime, current_world, []() {}, []() {} );
    const cata::lua_platform::game_handle owner_handle =
        cata::lua_platform::game_handle::from_creature(
            owner,
    { "avatar", owner.getID().get_value(), 0, 0, 0, {} },
    runtime, active_world );

    const sol::table missions = services["missions"];
    const sol::protected_function active = missions["active"];
    REQUIRE( active.valid() );
    sol::table first_options = lua.create_table();
    first_options["limit"] = 1;
    const sol::protected_function_result first_result =
        active( owner_handle, first_options );
    REQUIRE( first_result.valid() );
    const sol::table first_page = first_result.get<sol::table>();
    CHECK( first_page["total"].get<std::size_t>() == 2 );
    CHECK( first_page["returned"].get<std::size_t>() == 1 );
    CHECK( first_page["has_more"].get<bool>() );
    const sol::table first_items = first_page["items"];
    const sol::table first_item = first_items[1];
    const cata::lua_platform::mission_token first_token =
        first_item["token"].get <
        cata::lua_platform::mission_token > ();
    CHECK( first_token.uid() == second_uid->get_id() );

    sol::table second_options = lua.create_table();
    second_options["offset"] = 1;
    second_options["limit"] = 1;
    const sol::protected_function_result second_result =
        active( owner_handle, second_options );
    REQUIRE( second_result.valid() );
    const sol::table second_page = second_result.get<sol::table>();
    const sol::table second_items = second_page["items"];
    const sol::table second_item = second_items[1];
    CHECK( second_page["total"].get<std::size_t>() == 2 );
    CHECK( second_page["offset"].get<std::size_t>() == 1 );
    CHECK_FALSE( second_page["has_more"].get<bool>() );
    CHECK( second_item["token"].get <
           cata::lua_platform::mission_token > ().uid() ==
           first_uid->get_id() );

    CHECK_FALSE( second_uid->is_complete( character_id(), owner ) );
    const sol::protected_function finish = missions["finish"];
    REQUIRE( finish.valid() );
    const sol::protected_function_result finish_result =
        finish( owner_handle, first_token );
    REQUIRE( finish_result.valid() );
    const sol::table finish_envelope = finish_result.get<sol::table>();
    REQUIRE( finish_envelope["ok"].get<bool>() );
    CHECK( finish_envelope["value"].get<sol::table>()
           ["after"].get<sol::table>()
           ["status"].get<std::string>() == "success" );
    const std::vector<mission *> after_finish = owner.get_active_missions();
    REQUIRE( after_finish.size() == 1 );
    CHECK( after_finish[0] == first_uid );

    sol::table zero_limit = lua.create_table();
    zero_limit["limit"] = 0;
    CHECK_FALSE( active( owner_handle, zero_limit ).valid() );

    active_world = 23;
    const sol::protected_function get = missions["get"];
    const sol::protected_function_result stale_token_result =
        get( first_token );
    REQUIRE( stale_token_result.valid() );
    const sol::table stale_token = stale_token_result.get<sol::table>();
    CHECK_FALSE( stale_token["ok"].get<bool>() );
    CHECK( stale_token["error"].get<sol::table>()
           ["code"].get<std::string>() == "stale_world" );
}

TEST_CASE( "lua_platform_mission_abandon_matches_native_remove_first_match",
           "[lua][platform][missions]" )
{
    avatar platform_owner;
    if( g != nullptr ) {
        platform_owner.bind_world( &g->runtime() );
    }
    avatar native_owner;
    if( g != nullptr ) {
        native_owner.bind_world( &g->runtime() );
    }
    platform_owner.normalize();
    ccb::domains::character::setID( platform_owner,  character_id( 7310 ), true );
    native_owner.normalize();
    ccb::domains::character::setID( native_owner,  character_id( 7311 ), true );
    ccb::domains::character::reset_all_missions( platform_owner );
    ccb::domains::character::reset_all_missions( native_owner );
    get_missions().clear_all();
    struct mission_test_cleanup {
        avatar &platform_owner;
        avatar &native_owner;
        ~mission_test_cleanup() {
            ccb::domains::character::reset_all_missions( platform_owner );
            ccb::domains::character::reset_all_missions( native_owner );
            get_missions().clear_all();
        }
    } cleanup{ platform_owner, native_owner };

    mission *platform_first = get_missions().reserve_new(
                                  mission_TEST_MISSION_GOAL_CONDITION1, character_id() );
    mission *platform_second = get_missions().reserve_new(
                                   mission_TEST_MISSION_GOAL_CONDITION1, character_id() );
    mission *native_first = get_missions().reserve_new(
                                mission_TEST_MISSION_GOAL_CONDITION1, character_id() );
    mission *native_second = get_missions().reserve_new(
                                 mission_TEST_MISSION_GOAL_CONDITION1, character_id() );
    REQUIRE( platform_first != nullptr );
    REQUIRE( platform_second != nullptr );
    REQUIRE( native_first != nullptr );
    REQUIRE( native_second != nullptr );
    // Both active vectors begin with the later UID, matching the ordering
    // used by the native remove_active_mission effect's first-match loop.
    platform_second->assign( platform_owner );
    platform_first->assign( platform_owner );
    native_second->assign( native_owner );
    native_first->assign( native_owner );

    const std::vector<mission *> native_before =
        native_owner.get_active_missions();
    REQUIRE( native_before.size() == 2 );
    CHECK( native_before.front() == native_second );
    for( mission *entry : native_before ) {
        if( entry->mission_id() == mission_TEST_MISSION_GOAL_CONDITION1 ) {
            ccb::domains::character::remove_active_mission( native_owner,  *entry );
            break;
        }
    }

    const cata::lua_platform::game_handle_runtime_owner_ptr runtime_owner =
        cata::lua_platform::make_game_handle_runtime_owner();
    const cata::lua_platform::game_handle_runtime runtime(
        runtime_owner, 67 );
    std::size_t active_world = 26;
    sol::state lua;
    sol::table services = lua.create_table();
    const auto current_runtime = [runtime]() {
        return runtime;
    };
    const auto current_world = [&active_world]() {
        return active_world;
    };
    cata::lua_platform::install_value_type_api(
    lua, services, []() {} );
    cata::lua_platform::install_game_handle_api(
    lua, services, current_runtime, current_world, []() {} );
    cata::lua_platform::install_mission_api(
    services, current_runtime, current_world, []() {}, []() {} );
    const cata::lua_platform::game_handle owner_handle =
        cata::lua_platform::game_handle::from_creature(
            platform_owner,
    { "avatar", platform_owner.getID().get_value(), 0, 0, 0, {} },
    runtime, active_world );

    const sol::table missions = services["missions"];
    const sol::protected_function active = missions["active"];
    const sol::protected_function abandon = missions["abandon"];
    const sol::protected_function finish = missions["finish"];
    const sol::protected_function fail = missions["fail"];
    REQUIRE( active.valid() );
    REQUIRE( abandon.valid() );
    REQUIRE( finish.valid() );
    REQUIRE( fail.valid() );

    const sol::protected_function_result first_page_result =
        active( owner_handle );
    REQUIRE( first_page_result.valid() );
    const sol::table first_page = first_page_result.get<sol::table>();
    REQUIRE( first_page["total"].get<std::size_t>() == 2 );
    const sol::table first_item = first_page["items"].get<sol::table>()[1];
    const cata::lua_platform::mission_token first_token =
        first_item["token"].get<cata::lua_platform::mission_token>();
    CHECK( first_token.uid() == platform_second->get_id() );

    const sol::protected_function_result abandon_result =
        abandon( owner_handle, first_token );
    REQUIRE( abandon_result.valid() );
    const sol::table abandon_envelope = abandon_result.get<sol::table>();
    REQUIRE( abandon_envelope["ok"].get<bool>() );
    const sol::table abandoned =
        abandon_envelope["value"].get<sol::table>();
    CHECK( abandoned["abandoned"].get<sol::table>()
           ["uid"].get<int>() == first_token.uid() );
    CHECK( abandoned["removed"].get<bool>() );
    const std::vector<mission *> native_after_abandon =
        native_owner.get_active_missions();
    const std::vector<mission *> platform_after_abandon =
        platform_owner.get_active_missions();
    REQUIRE( native_after_abandon.size() == 1 );
    REQUIRE( platform_after_abandon.size() == 1 );
    CHECK( native_after_abandon.front() == native_first );
    CHECK( platform_after_abandon.front() == platform_first );
    CHECK( native_after_abandon.front()->mission_id() ==
           platform_after_abandon.front()->mission_id() );

    const sol::protected_function_result repeat_abandon_result =
        abandon( owner_handle, first_token );
    REQUIRE( repeat_abandon_result.valid() );
    const sol::table repeat_abandon =
        repeat_abandon_result.get<sol::table>();
    CHECK_FALSE( repeat_abandon["ok"].get<bool>() );
    CHECK( repeat_abandon["error"].get<sol::table>()
           ["code"].get<std::string>() == "missing_mission" );

    const sol::protected_function_result remaining_page_result =
        active( owner_handle );
    REQUIRE( remaining_page_result.valid() );
    const sol::table remaining_page =
        remaining_page_result.get<sol::table>();
    const cata::lua_platform::mission_token remaining_token =
        remaining_page["items"].get<sol::table>()[1].get<sol::table>()
        ["token"].get<cata::lua_platform::mission_token>();
    CHECK( remaining_token.uid() == platform_first->get_id() );

    const sol::protected_function_result finish_result =
        finish( owner_handle, remaining_token );
    REQUIRE( finish_result.valid() );
    CHECK( finish_result.get<sol::table>()["ok"].get<bool>() );
    native_first->wrap_up( native_owner );
    CHECK( platform_owner.get_active_missions().empty() );
    CHECK( native_owner.get_active_missions().empty() );
    CHECK( platform_first->is_complete( character_id(), platform_owner ) );
    CHECK( native_first->is_complete( character_id(), native_owner ) );

    const sol::protected_function_result abandon_completed_result =
        abandon( owner_handle, remaining_token );
    REQUIRE( abandon_completed_result.valid() );
    const sol::table abandon_completed =
        abandon_completed_result.get<sol::table>();
    CHECK_FALSE( abandon_completed["ok"].get<bool>() );
    CHECK( abandon_completed["error"].get<sol::table>()
           ["code"].get<std::string>() == "not_active" );

    mission *platform_failed = get_missions().reserve_new(
                                   mission_TEST_MISSION_GOAL_CONDITION1, character_id() );
    mission *native_failed = get_missions().reserve_new(
                                 mission_TEST_MISSION_GOAL_CONDITION1, character_id() );
    REQUIRE( platform_failed != nullptr );
    REQUIRE( native_failed != nullptr );
    platform_failed->assign( platform_owner );
    native_failed->assign( native_owner );
    const sol::protected_function_result failed_page_result =
        active( owner_handle );
    REQUIRE( failed_page_result.valid() );
    const sol::table failed_page = failed_page_result.get<sol::table>();
    const cata::lua_platform::mission_token failed_token =
        failed_page["items"].get<sol::table>()[1].get<sol::table>()
        ["token"].get<cata::lua_platform::mission_token>();
    CHECK( failed_token.uid() == platform_failed->get_id() );

    const sol::protected_function_result fail_result =
        fail( owner_handle, failed_token );
    REQUIRE( fail_result.valid() );
    CHECK( fail_result.get<sol::table>()["ok"].get<bool>() );
    native_failed->fail( native_owner );
    CHECK( platform_owner.get_active_missions().empty() );
    CHECK( native_owner.get_active_missions().empty() );
    CHECK( platform_failed->has_failed() );
    CHECK( native_failed->has_failed() );
    const sol::protected_function_result abandon_failed_result =
        abandon( owner_handle, failed_token );
    REQUIRE( abandon_failed_result.valid() );
    const sol::table abandon_failed =
        abandon_failed_result.get<sol::table>();
    CHECK_FALSE( abandon_failed["ok"].get<bool>() );
    CHECK( abandon_failed["error"].get<sol::table>()
           ["code"].get<std::string>() == "not_active" );
}

#endif // CATA_ENABLE_LUA_PLATFORM
