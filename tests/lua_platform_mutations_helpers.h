#pragma once
#ifndef CATA_TESTS_LUA_PLATFORM_MUTATIONS_HELPERS_H
#define CATA_TESTS_LUA_PLATFORM_MUTATIONS_HELPERS_H

#include "domains/character/char_progression_social_ops.h"
#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM

#include "domains/dialogue/talker.h"
#include <algorithm>
#include <cstddef>
#include <memory>
#include <stdexcept>
#include <string>
#include <vector>

#include "avatar.h"
#include "cata_catch.h"
#include "game.h"
#include "domains/systems/cata_scope_helpers.h"
#include "domains/character/character.h"
#include "domains/character/character_id.h"
#include "domains/systems/debug.h"
#include "domains/dialogue/dialogue.h"
#include "domains/dialogue/dialogue_helpers.h"
#include "domains/dialogue/dialogue_predicates.h"
#include "domains/systems/global_vars.h"
#include "legacy_frontends/legacy_world_globals.h"
#include "scripting/lua_platform/lua_platform_bindings_values.h"
#include "scripting/lua_platform/lua_platform_handle.h"
#include "scripting/lua_platform/lua_platform_mutations.h"
#include "scripting/lua_platform/lua_platform_sol.h"
#include "scripting/lua_platform/lua_platform_variables.h"
#include "domains/character/mutation.h"
#include "domains/npc/npc.h"
#include "domains/worldgen/omdata.h"
#include "options_helpers.h"
#include "domains/systems/overmapbuffer.h"
#include "domains/systems/rng.h"
#include "domains/systems/type_id.h"

namespace ccb_test_mutations
{
struct mutation_fixture {
    explicit mutation_fixture( const int first_id = 1800 ) {
        if( g != nullptr ) {
            player.bind_world( &g->runtime() );
            other.bind_world( &g->runtime() );
        }
        player.normalize();
        ccb::domains::character::setID( player, character_id( first_id + 1 ), true );
        other.normalize();
        ccb::domains::character::setID( other, character_id( first_id + 2 ), true );
        cata::lua_platform::register_npc_handle_identity( other );
        cata::lua_platform::install_value_type_api( lua, services, []() {} );
        cata::lua_platform::install_game_handle_api(
        lua, services, [this]() {
            return runtime;
        },
        [this]() {
            return world;
        }, []() {} );
        cata::lua_platform::install_mutation_api(
        services, [this]() {
            return runtime;
        }, [this]() {
            return world;
        },
        []() {}, [this]() {
            if( !writable ) {
                throw std::runtime_error( "test: mutation outside write phase" );
            }
        } );
        cata::lua_platform::install_variable_api(
        services, [this]() {
            return runtime;
        }, [this]() {
            return world;
        }, []() {}, [this]() {
            if( !writable ) {
                throw std::runtime_error( "test: variable write outside write phase" );
            }
        }, []() {
            return true;
        } );
    }

    ~mutation_fixture() {
        cata::lua_platform::retire_npc_handle_identity( other );
    }

    cata::lua_platform::game_handle handle( const bool npc_target ) {
        Character &target_actor = npc_target ? static_cast<Character &>( other ) : player;
        return cata::lua_platform::game_handle::from_creature(
                   target_actor,
                   { npc_target ? "npc" : "avatar", target_actor.getID().get_value(), 0, 0, 0, {} },
                   runtime, world );
    }

    sol::protected_function remove_type() {
        return services["mutations"]["remove_type"];
    }

    Character &target( const bool npc_target ) {
        return npc_target ? static_cast<Character &>( other ) : player;
    }

    dialogue make_dialogue( const bool alpha_is_npc = false ) {
        Character &alpha = alpha_is_npc ? static_cast<Character &>( other ) :
                           static_cast<Character &>( player );
        Character &beta = alpha_is_npc ? static_cast<Character &>( player ) :
                          static_cast<Character &>( other );
        dialogue context( get_talker_for( alpha ), get_talker_for( beta ) );
        if( g != nullptr ) {
            context.bind_world( &g->runtime() );
        }
        return context;
    }

    bool query( const std::string &method, const bool npc_target, const std::string &trait ) {
        sol::protected_function function = services["mutations"][method];
        sol::protected_function_result call = function( handle( npc_target ),
                                              cata::lua_platform::script_game_id( "mutation", trait ) );
        REQUIRE( call.valid() );
        sol::table result = call;
        REQUIRE( result["ok"].get<bool>() );
        return result["value"].get<bool>();
    }

    bool query_id_text( const bool npc_target, const std::string &trait_text ) {
        sol::protected_function function = services["mutations"]["has_id_text"];
        sol::protected_function_result call = function( handle( npc_target ), trait_text );
        REQUIRE( call.valid() );
        sol::table result = call;
        REQUIRE( result["ok"].get<bool>() );
        return result["value"].get<bool>();
    }

    bool query_purifiable_id_text( const bool npc_target, const std::string &trait_text ) {
        sol::protected_function function = services["mutations"]["is_purifiable_id_text"];
        sol::protected_function_result call = function( handle( npc_target ), trait_text );
        REQUIRE( call.valid() );
        sol::table result = call;
        REQUIRE( result["ok"].get<bool>() );
        return result["value"].get<bool>();
    }

    cata::lua_platform::game_handle_runtime_owner_ptr owner =
        cata::lua_platform::make_game_handle_runtime_owner();
    cata::lua_platform::game_handle_runtime runtime{ owner, 1 };
    std::size_t world = 1;
    bool writable = true;
    avatar player;
    npc other;
    sol::state lua;
    sol::table services = lua.create_table();
};

inline void remove_mutations_in_category( Character &c, const mutation_category_id &category )
{
    for( const trait_id &id : c.get_mutations() ) {
        const std::vector<mutation_category_id> &categories = id.obj().category;
        if( std::find( categories.begin(), categories.end(), category ) != categories.end() ) {
            c.unset_mutation( id );
        }
    }
}

inline void remove_mutations_of_type( Character &c, const std::string &type )
{
    for( const trait_id &id : c.get_mutations() ) {
        if( id.obj().types.count( type ) > 0 ) {
            c.unset_mutation( id );
        }
    }
}

} // namespace ccb_test_mutations

#endif
#endif // CATA_TESTS_LUA_PLATFORM_MUTATIONS_HELPERS_H
