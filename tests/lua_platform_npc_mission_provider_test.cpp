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


static const mission_type_id mission_TEST_MISSION_GENERIC_REWARD( "TEST_MISSION_GENERIC_REWARD" );
static const mission_type_id mission_TEST_MISSION_GOAL_CONDITION1( "TEST_MISSION_GOAL_CONDITION1" );

TEST_CASE( "lua_platform_npc_mission_provider_preflights_exact_owner_and_rollback",
           "[lua][platform][missions][npc]" )
{
    const cata::lua_platform::game_handle_runtime_owner_ptr owner =
        cata::lua_platform::make_game_handle_runtime_owner();
    const cata::lua_platform::game_handle_runtime_owner_ptr other_owner =
        cata::lua_platform::make_game_handle_runtime_owner();
    const cata::lua_platform::game_handle_runtime runtime( owner, 63 );
    const cata::lua_platform::game_handle_runtime other_runtime( other_owner, 63 );
    cata::lua_platform::game_handle_runtime active_runtime = runtime;
    const std::size_t world_generation = 21;
    bool write_gate_called = false;
    sol::state lua;
    sol::table services = lua.create_table();
    cata::lua_platform::install_game_handle_api(
        lua, services,
    [&]() {
        return active_runtime;
    },
    [&]() {
        return world_generation;
    },
    []() {} );
    cata::lua_platform::install_npc_api(
        services,
    [&]() {
        return active_runtime;
    },
    [&]() {
        return world_generation;
    },
    []() {},
    [&]() {
        write_gate_called = true;
    },
    []() {} );

    npc provider;
    if( g != nullptr ) {
        provider.bind_world( &g->runtime() );
    }
    provider.normalize();
    ccb::domains::character::setID( provider,  character_id( 7003 ), true );
    avatar explicit_owner;
    if( g != nullptr ) {
        explicit_owner.bind_world( &g->runtime() );
    }
    explicit_owner.normalize();
    ccb::domains::character::setID( explicit_owner,  character_id( 7004 ), true );
    avatar wrong_owner;
    if( g != nullptr ) {
        wrong_owner.bind_world( &g->runtime() );
    }
    wrong_owner.normalize();
    ccb::domains::character::setID( wrong_owner,  character_id( 7005 ), true );
    const cata::lua_platform::game_handle provider_handle =
        cata::lua_platform::game_handle::from_creature(
            provider, { "npc", 7003, 0, 0, 0, {} }, runtime, world_generation );
    const cata::lua_platform::game_handle owner_handle =
        cata::lua_platform::game_handle::from_creature(
            explicit_owner, { "avatar", 7004, 0, 0, 0, {} }, runtime,
            world_generation );
    const cata::lua_platform::game_handle wrong_owner_handle =
        cata::lua_platform::game_handle::from_creature(
            wrong_owner, { "avatar", 7005, 0, 0, 0, {} }, other_runtime,
            world_generation );

    const sol::table npc_services = services["npcs"];
    const sol::table missions = npc_services["missions"];
    const sol::protected_function assign = missions["assign_selected"];
    const sol::protected_function_result no_selection =
        assign( provider_handle, owner_handle );
    REQUIRE( no_selection.valid() );
    const sol::table no_selection_result = no_selection.get<sol::table>();
    CHECK_FALSE( no_selection_result["ok"].get<bool>() );
    CHECK( no_selection_result["error"].get<sol::table>()["code"].get<std::string>() ==
           "no_selected_mission" );
    CHECK( provider.chatbin.missions.empty() );
    CHECK( provider.chatbin.missions_assigned.empty() );

    const sol::protected_function_result wrong_owner_result =
        assign( provider_handle, wrong_owner_handle );
    REQUIRE( wrong_owner_result.valid() );
    const sol::table wrong_owner_envelope = wrong_owner_result.get<sol::table>();
    CHECK_FALSE( wrong_owner_envelope["ok"].get<bool>() );
    CHECK( wrong_owner_envelope["error"].get<sol::table>()["code"].get<std::string>() ==
           "stale_runtime" );

    const sol::protected_function reward = missions["claim_selected_reward"];
    const sol::protected_function_result reward_owner_result =
        reward( provider_handle, wrong_owner_handle );
    REQUIRE( reward_owner_result.valid() );
    const sol::table reward_owner_envelope = reward_owner_result.get<sol::table>();
    CHECK( reward_owner_envelope["error"].get<sol::table>()["code"].get<std::string>() ==
           "stale_runtime" );
    CHECK( write_gate_called );
}

TEST_CASE( "lua_platform_npc_mission_surface_is_explicit",
           "[lua][platform][missions][npc][contract]" )
{
    const cata::lua_platform::game_handle_runtime_owner_ptr runtime_owner =
        cata::lua_platform::make_game_handle_runtime_owner();
    const cata::lua_platform::game_handle_runtime runtime(
        runtime_owner, 65 );
    constexpr std::size_t world_generation = 23;
    sol::state lua;
    sol::table services = lua.create_table();
    cata::lua_platform::install_game_handle_api(
        lua, services,
    [runtime]() {
        return runtime;
    },
    []() {
        return world_generation;
    }, []() {} );
    cata::lua_platform::install_npc_api(
        services,
    [runtime]() {
        return runtime;
    },
    []() {
        return world_generation;
    }, []() {}, []() {}, []() {} );

    const sol::table npcs = services["npcs"];
    REQUIRE( npcs.valid() );
    const sol::table missions = npcs["missions"];
    REQUIRE( missions.valid() );
    for( const char *name : {
             "state", "assigned_for_owner", "available_count",
             "selected_condition", "selected_has_goal",
             "selected_has_generic_rewards", "select", "offer",
             "add_assigned",
             "assign_selected", "succeed_selected", "fail_selected",
             "clear_selected", "claim_selected_reward",
             "open_selected_reward_trade"
         } ) {
        CHECK( missions[name].get_type() == sol::type::function );
    }

    CHECK_FALSE( missions["avatar"].valid() );
    CHECK_FALSE( missions["current_avatar"].valid() );
    CHECK_FALSE( missions["current_mission"].valid() );
    CHECK_FALSE( npcs["avatar"].valid() );
}

TEST_CASE( "lua_platform_npc_mission_reward_calls_native_no_selection_path",
           "[lua][platform][missions][npc][semantic]" )
{
    avatar &active_avatar = get_avatar();
    npc provider;
    if( g != nullptr ) {
        provider.bind_world( &g->runtime() );
    }
    provider.normalize();
    ccb::domains::character::setID( provider,  character_id( 7391 ), true );
    provider.chatbin.mission_selected = nullptr;

    const cata::lua_platform::game_handle_runtime_owner_ptr runtime_owner =
        cata::lua_platform::make_game_handle_runtime_owner();
    const cata::lua_platform::game_handle_runtime runtime(
        runtime_owner, 66 );
    constexpr std::size_t world_generation = 24;
    bool write_gate_called = false;
    sol::state lua;
    sol::table services = lua.create_table();
    const auto current_runtime = [runtime]() {
        return runtime;
    };
    const auto current_world = []() {
        return world_generation;
    };
    cata::lua_platform::install_game_handle_api(
    lua, services, current_runtime, current_world, []() {} );
    cata::lua_platform::install_npc_api(
    services, current_runtime, current_world, []() {}, [&]() {
        write_gate_called = true;
    }, []() {} );
    const cata::lua_platform::game_handle provider_handle =
        cata::lua_platform::game_handle::from_creature(
            provider, { "npc", provider.getID().get_value(), 0, 0, 0, {} },
            runtime, world_generation );
    const cata::lua_platform::game_handle active_avatar_handle =
        cata::lua_platform::game_handle::from_creature(
            active_avatar,
    { "avatar", active_avatar.getID().get_value(), 0, 0, 0, {} },
    runtime, world_generation );
    const sol::table npc_services = services["npcs"];
    const sol::table mission_services = npc_services["missions"];
    const sol::protected_function open_reward_trade =
        mission_services["open_selected_reward_trade"];
    const int debt_before = provider.op_of_u.owed;

    // The no-selection branch avoids opening the native barter UI, allowing a
    // direct comparison that the typed operation delegates to WRAP behavior.
    const std::string native_diagnostic = capture_debugmsg_during( [&]() {
        talk_function::mission_reward( provider );
    } );
    CHECK( native_diagnostic.find( "Called mission_reward with null mission" ) != std::string::npos );
    CHECK( provider.op_of_u.owed == debt_before );
    sol::protected_function_result result;
    const std::string platform_diagnostic = capture_debugmsg_during( [&]() {
        result = open_reward_trade( provider_handle, active_avatar_handle );
    } );
    CHECK( platform_diagnostic == native_diagnostic );
    REQUIRE( result.valid() );
    const sol::table envelope = result.get<sol::table>();
    REQUIRE( envelope["ok"].get<bool>() );
    CHECK( envelope["value"].get<bool>() );
    CHECK( provider.chatbin.mission_selected == nullptr );
    CHECK( provider.op_of_u.owed == debt_before );
    CHECK( write_gate_called );

    avatar other_avatar;
    if( g != nullptr ) {
        other_avatar.bind_world( &g->runtime() );
    }
    other_avatar.normalize();
    ccb::domains::character::setID( other_avatar,  character_id( 7392 ), true );
    const cata::lua_platform::game_handle other_avatar_handle =
        cata::lua_platform::game_handle::from_creature(
            other_avatar, { "avatar", 7392, 0, 0, 0, {} },
            runtime, world_generation );
    sol::protected_function_result unsupported = open_reward_trade(
                provider_handle, other_avatar_handle );
    REQUIRE( unsupported.valid() );
    const sol::table unsupported_envelope = unsupported.get<sol::table>();
    CHECK_FALSE( unsupported_envelope["ok"].get<bool>() );
    CHECK( unsupported_envelope["error"].get<sol::table>()
           ["code"].get<std::string>() == "unsupported_participants" );
    CHECK( provider.chatbin.mission_selected == nullptr );
    CHECK( provider.op_of_u.owed == debt_before );
}

TEST_CASE( "lua_npc_services_use_the_owned_dialogue_selection",
           "[lua][platform][missions][npc][multiplayer]" )
{
    using namespace cata::lua_platform;
    clear_avatar();
    clear_map();
    npc &provider = spawn_npc( { 60, 60 }, "test_talker" );
    npc &remote = spawn_npc( { 61, 60 }, "test_talker" );
    avatar &host = get_avatar();
    const on_out_of_scope cleanup( [&]() {
        ccb::domains::character::reset_all_missions( remote );
        ccb::domains::character::reset_all_missions( host );
        clear_npcs();
    } );
    const auto control = g->player_controls().claim(
                             player_id( std::string( 32, 'a' ) ), remote );
    REQUIRE( control.get() == &remote );
    REQUIRE( remote.has_native_player_control() );
    mission *remote_mission = get_missions().reserve_new( mission_TEST_MISSION_GENERIC_REWARD,
                              provider.getID() );
    mission *host_selection = get_missions().reserve_new( mission_TEST_MISSION_GOAL_CONDITION1,
                              provider.getID() );
    REQUIRE( remote_mission );
    REQUIRE( host_selection );
    provider.chatbin.missions = { remote_mission, host_selection };
    provider.chatbin.mission_selected = host_selection;
    provider.op_of_u.owed = 27;
    provider.opinion_of( remote.getID() ).owed = 50000;

    const auto runtime_owner = make_game_handle_runtime_owner();
    const game_handle_runtime runtime( runtime_owner, 67 );
    constexpr std::size_t world_generation = 24;
    const auto current_runtime = [runtime]() {
        return runtime;
    };
    const auto current_world = []() {
        return world_generation;
    };
    sol::state lua;
    sol::table services = lua.create_table();
    install_game_handle_api( lua, services, current_runtime, current_world, []() {} );
    install_npc_api( services, current_runtime, current_world, []() {}, []() {}, []() {} );
    const auto make_handle = [&]( Character & who, const char *kind ) {
        return game_handle::from_creature( who, { kind, who.getID().get_value(), 0, 0, 0, {} },
                                           runtime, world_generation );
    };
    const game_handle provider_handle = make_handle( provider, "npc" );
    const game_handle remote_handle = make_handle( remote, "npc" );
    const game_handle host_handle = make_handle( host, "avatar" );
    const sol::table npc_services = services["npcs"];
    const sol::table missions = npc_services["missions"];
    const sol::protected_function assign = missions["assign_selected"];
    const sol::protected_function succeed = missions["succeed_selected"];
    const sol::protected_function claim = missions["claim_selected_reward"];
    const sol::protected_function state = missions["state"];
    const sol::protected_function complete = missions["selected_condition"];
    const auto invoke = []( sol::protected_function_result result ) {
        REQUIRE( result.valid() );
        return result.get<sol::table>();
    };
    CHECK_FALSE( invoke( assign( provider_handle, remote_handle ) )["ok"].get<bool>() );

    ::dialogue conversation( get_talker_for( remote ), get_talker_for( provider ) );
    const auto session = cata::lua_platform::dialogue::begin_session(
                             conversation, runtime, world_generation );
    REQUIRE( session );
    const scoped_npc_service_dialogue context( conversation, session );
    conversation.actor( true )->select_mission( remote_mission );
    CHECK_FALSE( invoke( assign( provider_handle, host_handle ) )["ok"].get<bool>() );
    REQUIRE( invoke( assign( provider_handle, remote_handle ) )["ok"].get<bool>() );
    CHECK( remote_mission->get_assigned_player_id() == remote.getID() );
    CHECK( invoke( state( provider_handle ) )["value"].get<sol::table>()
           ["selected"].get<sol::table>()["uid"].get<int>() == remote_mission->get_id() );
    remote.i_add( item( itype_id( "test_rock" ) ) );
    CHECK( invoke( complete( provider_handle, remote_handle, "complete" ) )["value"].get<bool>() );
    REQUIRE( invoke( succeed( provider_handle, remote_handle ) )["ok"].get<bool>() );
    const int debt_before = provider.opinion_of( remote.getID() ).owed;
    REQUIRE( invoke( claim( provider_handle, remote_handle ) )["ok"].get<bool>() );
    CHECK( provider.opinion_of( remote.getID() ).owed == debt_before + remote_mission->get_value() );
    CHECK_FALSE( invoke( claim( provider_handle, remote_handle ) )["ok"].get<bool>() );
    CHECK( provider.opinion_of( remote.getID() ).owed == debt_before + remote_mission->get_value() );

    const skill_id driving( "driving" );
    provider.set_skill_level( driving, 5 );
    remote.set_skill_level( driving, 0 );
    conversation.actor( true )->store_chosen_training( driving, matype_id(), spell_id(),
            proficiency_id() );
    const sol::table training = npc_services["training"];
    const sol::protected_function start_training = training["start_selected"];
    REQUIRE( invoke( start_training( provider_handle, remote_handle, "player" ) )["ok"].get<bool>() );
    CHECK( remote.mind().activity.id() == activity_id( "ACT_TRAIN" ) );
    CHECK( remote.mind().activity.execution() == activity_execution::authoritative );
    CHECK( provider.opinion_of( remote.getID() ).owed < debt_before + remote_mission->get_value() );
    CHECK_FALSE( host.mind().activity );
    CHECK( provider.op_of_u.owed == 27 );
    CHECK( provider.chatbin.mission_selected == host_selection );
}

#endif // CATA_ENABLE_LUA_PLATFORM
