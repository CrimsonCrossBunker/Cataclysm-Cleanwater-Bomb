#pragma once
#ifndef CATA_SRC_SCRIPTING_LUA_PLATFORM_LUA_ERROR_REPORTER_H
#define CATA_SRC_SCRIPTING_LUA_PLATFORM_LUA_ERROR_REPORTER_H

#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM

#include <string_view>
#include <utility>

#include "scripting/lua_platform/lua_platform_sol.h"

namespace ccb::sim
{
class WorldRuntime;
} // namespace ccb::sim

namespace cata::lua_platform
{

class runtime;

namespace detail
{

// Lua C error handler that appends debug traceback information without relying
// on global mutable state or mutating _G.
int lua_traceback_cfunc( lua_State *L );

// Attach the per-call traceback handler to a sol::protected_function copy.
void attach_traceback_handler( sol::protected_function &fn );

template<typename... Args>
sol::protected_function_result call_protected_with_traceback(
    sol::protected_function fn, Args &&...args )
{
    attach_traceback_handler( fn );
    return fn( std::forward<Args>( args )... );
}

void report_lua_error( std::string_view mod_id, std::string_view handler,
                       std::string_view source, std::string_view error,
                       std::string_view traceback = {},
                       const ccb::sim::WorldRuntime *world = nullptr,
                       bool notify_user = true );

void report_lua_error( const runtime &owner, std::string_view handler,
                       std::string_view source, std::string_view error,
                       std::string_view traceback = {},
                       bool notify_user = true );

void report_lua_error_from_result( const runtime &owner, std::string_view handler,
                                   std::string_view source,
                                   const sol::protected_function_result &result,
                                   bool notify_user = true );

} // namespace detail

} // namespace cata::lua_platform

#endif // CATA_ENABLE_LUA_PLATFORM

#endif // CATA_SRC_SCRIPTING_LUA_PLATFORM_LUA_ERROR_REPORTER_H
