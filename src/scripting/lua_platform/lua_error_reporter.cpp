#include "scripting/lua_platform/lua_error_reporter.h"

#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM

#ifdef __clang__
    #pragma clang diagnostic push
    #pragma clang diagnostic ignored "-Wold-style-cast"
#endif
#if defined(__GNUC__) && !defined(__clang__)
    #pragma GCC diagnostic push
    #pragma GCC diagnostic ignored "-Wold-style-cast"
#endif
extern "C" {
#include <lauxlib.h>
#include <lua.h>
}
#ifdef __clang__
    #pragma clang diagnostic pop
#endif
#if defined(__GNUC__) && !defined(__clang__)
    #pragma GCC diagnostic pop
#endif

#include <string>

#include "domains/systems/lua_error_log.h"
#include "scripting/lua_platform/lua_platform_runtime_internal.h"

namespace cata::lua_platform::detail
{

int lua_traceback_cfunc( lua_State *const L )
{
    const char *msg = lua_tostring( L, 1 );
    if( msg == nullptr ) {
        if( luaL_callmeta( L, 1, "__tostring" ) && lua_type( L, -1 ) == LUA_TSTRING ) {
            return 1;
        }
        msg = lua_pushfstring( L, "(error object is a %s value)", luaL_typename( L, 1 ) );
    }
    luaL_traceback( L, L, msg, 1 );
    return 1;
}

void attach_traceback_handler( sol::protected_function &fn )
{
    lua_State *const L = fn.lua_state();
    if( !fn.valid() || L == nullptr ) {
        return;
    }
    lua_pushcfunction( L, &lua_traceback_cfunc );
    sol::reference err_ref( L, -1 );
    lua_pop( L, 1 );
    fn.set_error_handler( std::move( err_ref ) );
}

void report_lua_error( const std::string_view mod_id, const std::string_view handler,
                       const std::string_view source, const std::string_view error,
                       const std::string_view traceback,
                       const ccb::sim::WorldRuntime *const world,
                       const bool notify_user )
{
    if( !debug_menu::lua_error_log::is_initialized() ) {
        static_cast<void>( debug_menu::lua_error_log::instance() );
    }
    debug_menu::lua_error_record_request req;
    req.mod_id = mod_id;
    req.handler = handler;
    req.source = source;
    req.error = error;
    req.traceback = traceback;
    req.world = world;
    req.notify_user = notify_user;
    debug_menu::lua_error_log::instance().record( req );
}

void report_lua_error( const runtime &owner, const std::string_view handler,
                       const std::string_view source, const std::string_view error,
                       const std::string_view traceback, const bool notify_user )
{
    report_lua_error( owner.mod_id, handler, source, error, traceback,
                      owner.world_runtime, notify_user );
}

void report_lua_error_from_result( const runtime &owner, const std::string_view handler,
                                   const std::string_view source,
                                   const sol::protected_function_result &result,
                                   const bool notify_user )
{
    const sol::error error = result;
    const char *raw = error.what();
    std::string error_line;
    std::string traceback;
    debug_menu::lua_error_log::split_error_and_traceback(
        raw != nullptr ? std::string_view( raw ) : std::string_view{},
        error_line, traceback );
    report_lua_error( owner.mod_id, handler, source, error_line, traceback,
                      owner.world_runtime, notify_user );
}

} // namespace cata::lua_platform::detail

#endif // CATA_ENABLE_LUA_PLATFORM
