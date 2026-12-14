#pragma once

#include "domains/character/char_progression_social_ops.h"
#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM
#include "avatar.h"
#include "cata_catch.h"
#include "domains/character/character_id.h"
#include "domains/character/player_control.h"
#include "domains/dialogue/dialogue.h"
#include "domains/dialogue/dialogue_chatbin.h"
#include "domains/dialogue/dialogue_predicates.h"
#include "domains/dialogue/talker.h"
#include "domains/map/map.h"
#include "domains/map/map_helpers.h"
#include "domains/map/point.h"
#include "domains/missions/mission.h"
#include "domains/npc/npc.h"
#include "domains/systems/cata_scope_helpers.h"
#include "domains/systems/debug.h"
#include "domains/systems/type_id.h"
#include "game.h"
#include "legacy_frontends/game.h"
#include "legacy_frontends/legacy_world_globals.h"
#include "player_helpers.h"
#include "scripting/lua_platform/lua_platform_bindings_values.h"
#include "scripting/lua_platform/lua_platform_handle.h"
#include "scripting/lua_platform/lua_platform_missions.h"
#include "scripting/lua_platform/lua_platform_npc_services.h"
#include "scripting/lua_platform/lua_platform_npcs.h"
#include "scripting/lua_platform/lua_platform_runtime_internal.h"
#include "scripting/lua_platform/lua_platform_sol.h"

#include <cstddef>
#include <string>

struct lua_npc_mission_test_fixture {
    struct mission_cleanup {
        avatar &owner;
        ~mission_cleanup() {
            ccb::domains::character::reset_all_missions( owner );
            clear_npcs();
            get_missions().clear_all();
        }
    };

    avatar owner;
    mission_cleanup cleanup{ owner };
    character_id provider_id;
    npc *provider = nullptr;
    avatar wrong_owner;
    npc wrong_provider;

    cata::lua_platform::game_handle_runtime_owner_ptr runtime_owner =
        cata::lua_platform::make_game_handle_runtime_owner();
    cata::lua_platform::game_handle_runtime_owner_ptr other_runtime_owner =
        cata::lua_platform::make_game_handle_runtime_owner();
    cata::lua_platform::game_handle_runtime runtime{ runtime_owner, 66 };
    cata::lua_platform::game_handle_runtime other_runtime{ other_runtime_owner, 66 };
    cata::lua_platform::game_handle_runtime active_runtime = runtime;
    std::size_t active_world = 24;

    sol::state lua;
    sol::table services = lua.create_table();

    cata::lua_platform::game_handle provider_handle;
    cata::lua_platform::game_handle owner_handle;
    cata::lua_platform::game_handle wrong_owner_handle;
    cata::lua_platform::game_handle stale_owner_handle;
    cata::lua_platform::game_handle wrong_provider_handle;

    sol::table missions;
    sol::protected_function has_active_mission;
    sol::protected_function npc_snapshot;
    sol::protected_function state;
    sol::protected_function assigned_for_owner;
    sol::protected_function available_count;
    sol::protected_function selected_condition;
    sol::protected_function selected_has_goal;
    sol::protected_function selected_has_generic_rewards;
    sol::protected_function select;
    sol::protected_function offer;
    sol::protected_function add_assigned;
    sol::protected_function assign_selected;
    sol::protected_function succeed_selected;
    sol::protected_function fail_selected;
    sol::protected_function clear_selected;
    sol::protected_function claim_selected_reward;

    const cata::lua_platform::script_game_id mission_id{
        "mission", "TEST_MISSION_GENERIC_REWARD"
    };
    const cata::lua_platform::script_game_id no_generic_mission_id{
        "mission", "TEST_MISSION_NO_GENERIC_REWARD"
    };

    const talk_predicate native_generic_rewards_condition =
        dialogue_data::conversation_state( "mission_offers_generic_rewards" );
    dialogue reward_dialogue;

    explicit lua_npc_mission_test_fixture( const npc_template_id &provider_tpl )
        : reward_dialogue( nullptr, nullptr ) {
        if( g != nullptr ) {
            owner.bind_world( &g->runtime() );
        }
        clear_character( owner, true );
        ccb::domains::character::setID( owner, character_id( 7303 ), true );
        clear_npcs();
        ccb::domains::character::reset_all_missions( owner );
        get_missions().clear_all();

        provider_id = get_map().place_npc( point_bub_ms( 25, 25 ), provider_tpl );
        g->load_npcs();
        provider = g->find_npc( provider_id );
        REQUIRE( provider != nullptr );
        provider->chatbin.missions.clear();
        provider->chatbin.missions_assigned.clear();
        provider->chatbin.mission_selected = nullptr;

        const auto current_runtime = [&]() {
            return active_runtime;
        };
        const auto current_world = [&]() {
            return active_world;
        };
        cata::lua_platform::install_value_type_api( lua, services, []() {} );
        cata::lua_platform::install_game_handle_api(
            lua, services, current_runtime, current_world, []() {} );
        cata::lua_platform::install_mission_api(
            services, current_runtime, current_world, []() {}, []() {} );
        cata::lua_platform::install_npc_api(
            services, current_runtime, current_world, []() {}, []() {}, []() {} );

        provider_handle = cata::lua_platform::game_handle::from_creature(
                              *provider, { "npc", provider_id.get_value(), 0, 0, 0, {} },
                              runtime, active_world );
        owner_handle = cata::lua_platform::game_handle::from_creature(
                           owner, { "avatar", owner.getID().get_value(), 0, 0, 0, {} },
                           runtime, active_world );

        if( g != nullptr ) {
            wrong_owner.bind_world( &g->runtime() );
        }
        clear_character( wrong_owner, true );
        ccb::domains::character::setID( wrong_owner, character_id( 7304 ), true );
        wrong_owner_handle = cata::lua_platform::game_handle::from_creature(
                                 wrong_owner, { "avatar", 7304, 0, 0, 0, {} },
                                 runtime, active_world );
        stale_owner_handle = cata::lua_platform::game_handle::from_creature(
                                 wrong_owner, { "avatar", 7304, 0, 0, 0, {} },
                                 other_runtime, active_world );

        if( g != nullptr ) {
            wrong_provider.bind_world( &g->runtime() );
        }
        wrong_provider.normalize();
        ccb::domains::character::setID( wrong_provider, character_id( 7305 ), true );
        wrong_provider_handle = cata::lua_platform::game_handle::from_creature(
                                    wrong_provider, { "npc", 7305, 0, 0, 0, {} },
                                    runtime, active_world );

        missions = services["npcs"]["missions"];
        has_active_mission = services["missions"]["has_active"];
        npc_snapshot = services["npcs"]["get"];
        state = missions["state"];
        assigned_for_owner = missions["assigned_for_owner"];
        available_count = missions["available_count"];
        selected_condition = missions["selected_condition"];
        selected_has_goal = missions["selected_has_goal"];
        selected_has_generic_rewards = missions["selected_has_generic_rewards"];
        select = missions["select"];
        offer = missions["offer"];
        add_assigned = missions["add_assigned"];
        assign_selected = missions["assign_selected"];
        succeed_selected = missions["succeed_selected"];
        fail_selected = missions["fail_selected"];
        clear_selected = missions["clear_selected"];
        claim_selected_reward = missions["claim_selected_reward"];

        REQUIRE( mission_id.is_valid() );
        REQUIRE( no_generic_mission_id.is_valid() );

        reward_dialogue = dialogue( get_talker_for( owner ), get_talker_for( *provider ) );
        if( g != nullptr ) {
            reward_dialogue.bind_world( &g->runtime() );
        }
    }

    static sol::table value_from( sol::protected_function_result result ) {
        REQUIRE( result.valid() );
        const sol::table envelope = result.get<sol::table>();
        REQUIRE( envelope["ok"].get<bool>() );
        return envelope["value"].get<sol::table>();
    }

    static std::string error_code( sol::protected_function_result result ) {
        REQUIRE( result.valid() );
        const sol::table envelope = result.get<sol::table>();
        REQUIRE_FALSE( envelope["ok"].get<bool>() );
        return envelope["error"].get<sol::table>()["code"].get<std::string>();
    }

    static int integer_from( sol::protected_function_result result ) {
        REQUIRE( result.valid() );
        const sol::table envelope = result.get<sol::table>();
        REQUIRE( envelope["ok"].get<bool>() );
        return envelope["value"].get<int>();
    }

    static bool boolean_from( sol::protected_function_result result ) {
        REQUIRE( result.valid() );
        const sol::table envelope = result.get<sol::table>();
        REQUIRE( envelope["ok"].get<bool>() );
        return envelope["value"].get<bool>();
    }

    void compare_selected_generic_rewards() {
        reward_dialogue.actor( true )->select_mission(
            provider->chatbin.mission_selected );
        const bool has_selection =
            reward_dialogue.const_actor( true )->selected_mission() != nullptr;
        bool native_result = false;
        const std::string diagnostic = capture_debugmsg_during( [&]() {
            native_result = native_generic_rewards_condition( reward_dialogue );
        } );
        CHECK( diagnostic == ( has_selection ? "" :
                               "mission_has_generic_rewards: mission_selected == nullptr" ) );
        const bool platform_result = boolean_from(
                                         selected_has_generic_rewards( provider_handle ) );
        CHECK( native_result == platform_result );
    }
};

#endif // CATA_ENABLE_LUA_PLATFORM
