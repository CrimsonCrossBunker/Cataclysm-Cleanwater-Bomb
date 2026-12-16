#pragma once

#include "domains/character/char_progression_social_ops.h"
#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM

#include "avatar.h"
#include "cata_catch.h"
#include "domains/character/character.h"
#include "domains/character/character_id.h"
#include "domains/dialogue/dialogue.h"
#include "domains/dialogue/talker.h"
#include "domains/npc/npc.h"
#include "domains/systems/cata_scope_helpers.h"
#include "domains/systems/type_id.h"
#include "game.h"
#include "legacy_frontends/legacy_world_globals.h"
#include "scripting/lua_platform/lua_platform_bindings_values.h"
#include "scripting/lua_platform/lua_platform_handle.h"
#include "scripting/lua_platform/lua_platform_runtime.h"
#include "scripting/lua_platform/lua_platform_sol.h"

#include <cstddef>
#include <string>

struct lua_proficiency_semantic_fixture {
    avatar player;
    npc partner;
    dialogue conversation;
    sol::state lua;
    sol::table ccb = lua.create_table();
    std::shared_ptr<cata::lua_platform::runtime> runtime;
    cata::lua_platform::game_handle alpha_handle;
    cata::lua_platform::game_handle beta_handle;
    sol::table services;

    explicit lua_proficiency_semantic_fixture( const std::string &runtime_name,
            const std::size_t runtime_id,
            const proficiency_id &initial_proficiency )
        : conversation( nullptr, nullptr ) {
        cata::lua_platform::clear_active_runtimes();
        if( g != nullptr ) {
            player.bind_world( &g->runtime() );
            partner.bind_world( &g->runtime() );
        }
        player.normalize();
        partner.normalize();
        ccb::domains::character::setID( player, character_id( 4321 ), true );
        ccb::domains::character::setID( partner, character_id( 4322 ), true );
        cata::lua_platform::register_npc_handle_identity( partner );

        conversation = dialogue( get_talker_for( player ), get_talker_for( partner ) );
        if( g != nullptr ) {
            conversation.bind_world( &g->runtime() );
        }
        runtime = cata::lua_platform::make_runtime( runtime_name, runtime_id, lua );
        cata::lua_platform::install_runtime_api( runtime, lua, ccb );
        cata::lua_platform::set_active_runtimes( { runtime } );
        player.add_proficiency( initial_proficiency, true );
        partner.add_proficiency( initial_proficiency, true );

        alpha_handle = cata::lua_platform::game_handle::from_creature(
                           player, { "avatar", player.getID().get_value(), 0, 0, 0, {} },
                           cata::lua_platform::detail::runtime_handle_identity( runtime ),
                           cata::lua_platform::runtime_world_generation() );
        beta_handle = cata::lua_platform::game_handle::from_creature(
                          partner, { "npc", partner.getID().get_value(), 0, 0, 0, {} },
                          cata::lua_platform::detail::runtime_handle_identity( runtime ),
                          cata::lua_platform::runtime_world_generation() );
        services = ccb["services"];
    }

    ~lua_proficiency_semantic_fixture() {
        cata::lua_platform::retire_npc_handle_identity( partner );
        cata::lua_platform::clear_active_runtimes();
    }

    template<typename ...Args>
    sol::object value_of( const sol::protected_function &function, const Args & ...args ) const {
        sol::protected_function_result result = function( args... );
        REQUIRE( result.valid() );
        sol::table wrapper = result;
        REQUIRE( wrapper["ok"].get<bool>() );
        return wrapper["value"].get<sol::object>();
    }

    const cata::lua_platform::game_handle &handle_for_selector( const std::string &selector ) const {
        return selector == "npc" ? beta_handle : alpha_handle;
    }

    bool knows_proficiency( const std::string &selector, const std::string &id_text ) const {
        const proficiency_id pid( id_text );
        return pid.is_valid() &&
               conversation.const_actor( selector == "npc" )->knows_proficiency( pid );
    }

    template<typename Fn>
    void run_world_ready( Fn &&fn ) {
        bool completed = false;
        lua.set_function( "accept", [&]( const sol::table & ) {
            alpha_handle = cata::lua_platform::game_handle::from_creature(
                               player, { "avatar", player.getID().get_value(), 0, 0, 0, {} },
                               cata::lua_platform::detail::runtime_handle_identity( runtime ),
                               cata::lua_platform::runtime_world_generation() );
            beta_handle = cata::lua_platform::game_handle::from_creature(
                              partner, { "npc", partner.getID().get_value(), 0, 0, 0, {} },
                              cata::lua_platform::detail::runtime_handle_identity( runtime ),
                              cata::lua_platform::runtime_world_generation() );
            fn();
            completed = true;
        } );
        sol::protected_function_result registered =
            ccb["runtime"]["handler"]( "accept", lua["accept"] );
        REQUIRE( registered.valid() );
        registered = ccb["runtime"]["on"]( "world_ready", "accept" );
        REQUIRE( registered.valid() );
        cata::lua_platform::runtime_world_ready( true );
        REQUIRE( completed );
    }
};

#endif // CATA_ENABLE_LUA_PLATFORM
