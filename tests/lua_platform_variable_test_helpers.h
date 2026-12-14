#pragma once
#ifndef CATA_TESTS_LUA_PLATFORM_VARIABLE_TEST_HELPERS_H
#define CATA_TESTS_LUA_PLATFORM_VARIABLE_TEST_HELPERS_H

#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM

#include <cstddef>
#include <functional>
#include <string>
#include <utility>

#include "cata_catch.h"
#include "domains/systems/global_vars.h"
#include "legacy_frontends/game.h"
#include "legacy_frontends/legacy_world_globals.h"
#include "scripting/lua_platform/lua_platform_bindings_values.h"
#include "scripting/lua_platform/lua_platform_handle.h"
#include "scripting/lua_platform/lua_platform_runtime.h"
#include "scripting/lua_platform/lua_platform_sol.h"
#include "scripting/lua_platform/lua_platform_variables.h"

namespace cata::lua_platform_test
{

struct global_values_restore {
    global_variables::impl_t values = get_globals().get_global_values();

    ~global_values_restore() {
        get_globals().set_global_values( std::move( values ) );
    }
};

struct variable_api_fixture {
    sol::state lua;
    sol::table services;
    sol::table variables;
    cata::lua_platform::game_handle_runtime_owner_ptr runtime_owner =
        cata::lua_platform::make_game_handle_runtime_owner();
    cata::lua_platform::game_handle_runtime runtime{ runtime_owner, 1 };

    variable_api_fixture() {
        lua.open_libraries( sol::lib::base );
        services = lua.create_table();
        const cata::lua_platform::game_handle_runtime current = runtime;
        const std::function<cata::lua_platform::game_handle_runtime()> current_runtime =
        [current]() {
            return current;
        };
        const std::function<std::size_t()> current_world_generation = []() {
            return std::size_t( 1 );
        };
        cata::lua_platform::install_value_type_api( lua, services, []() {} );
        cata::lua_platform::install_game_handle_api(
            lua, services, current_runtime, current_world_generation, []() {} );
        cata::lua_platform::install_variable_api(
            services, current_runtime, current_world_generation,
            []() {}, []() {}, []() {
                return true;
            } );
        variables = services["variables"];
    }
};

inline sol::table require_success( const sol::protected_function_result &call )
{
    REQUIRE( call.valid() );
    sol::table response = call;
    REQUIRE( response["ok"].get<bool>() );
    return response;
}

inline sol::table require_value( const sol::protected_function_result &call )
{
    const sol::table response = require_success( call );
    return response["value"];
}

inline sol::table require_error( const sol::protected_function_result &call,
                                 const std::string &expected_code )
{
    REQUIRE( call.valid() );
    const sol::table response = call;
    REQUIRE_FALSE( response["ok"].get<bool>() );
    const sol::table error = response["error"];
    CHECK( error["code"].get<std::string>() == expected_code );
    return error;
}

} // namespace cata::lua_platform_test

#endif // CATA_ENABLE_LUA_PLATFORM
#endif // CATA_TESTS_LUA_PLATFORM_VARIABLE_TEST_HELPERS_H
