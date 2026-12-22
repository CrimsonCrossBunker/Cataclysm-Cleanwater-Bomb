#include "scripting/lua_platform/loader/loader_internal.h"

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

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <exception>
#include <iomanip>
#include <limits>
#include <sstream>
#include <string>
#include <vector>

#include "domains/systems/cata_scope_helpers.h"
#include "domains/systems/catacharset.h"
#include "scripting/lua_platform/hook_registry.h"
#include "scripting/lua_platform/lua_error_reporter.h"
#include "scripting/lua_platform/lua_platform_runtime_internal.h"

namespace cata::lua_platform
{

namespace
{

constexpr std::size_t max_console_print_bytes = 64U * 1024U;
constexpr std::size_t max_console_string_bytes = 1024U;
constexpr int max_console_table_depth = 2;
constexpr int max_console_table_fields = 20;
constexpr int max_console_returns = 16;

struct print_capture_buffer {
    std::string text;
    bool truncated = false;

    void append_bytes( const char *data, const std::size_t len ) {
        if( truncated || len == 0 ) {
            return;
        }
        if( text.size() >= max_console_print_bytes ) {
            truncated = true;
            return;
        }
        const std::size_t avail = max_console_print_bytes - text.size();
        const std::size_t take = std::min( len, avail );
        text.append( data, take );
        if( take < len ) {
            truncated = true;
        }
    }

    std::string finalize() const {
        if( !truncated ) {
            return text;
        }
        return text + "\n[print output truncated]";
    }
};

std::string raw_print_arg( lua_State *const L, const int index )
{
    const int type = lua_type( L, index );
    if( type == LUA_TSTRING ) {
        std::size_t size = 0;
        const char *text = lua_tolstring( L, index, &size );
        return std::string( text, size );
    }
    if( type == LUA_TNUMBER ) {
        if( lua_isinteger( L, index ) ) {
            return std::to_string( lua_tointeger( L, index ) );
        }
        std::ostringstream number;
        number << std::setprecision( std::numeric_limits<lua_Number>::max_digits10 )
               << lua_tonumber( L, index );
        return number.str();
    }
    if( type == LUA_TBOOLEAN ) {
        return lua_toboolean( L, index ) ? "true" : "false";
    }
    if( type == LUA_TNIL ) {
        return "nil";
    }
    std::ostringstream ptr;
    ptr << lua_typename( L, type ) << ": " << lua_topointer( L, index );
    return ptr.str();
}

int console_print_capture_cfunc( lua_State *const L )
{
    auto *const buf = static_cast<print_capture_buffer *>(
                          lua_touserdata( L, lua_upvalueindex( 1 ) ) );
    if( buf == nullptr ) {
        return 0;
    }
    if( !buf->text.empty() && !buf->truncated ) {
        buf->append_bytes( "\n", 1 );
    }
    const int nargs = lua_gettop( L );
    for( int i = 1; i <= nargs; ++i ) {
        if( i > 1 ) {
            buf->append_bytes( "\t", 1 );
        }
        const std::string arg = raw_print_arg( L, i );
        buf->append_bytes( arg.data(), arg.size() );
    }
    return 0;
}

class scoped_console_print_capture
{
    public:
        scoped_console_print_capture( lua_State *const L, print_capture_buffer &buf )
            : L_( L ) {
            lua_pushglobaltable( L_ );
            lua_pushliteral( L_, "print" );
            lua_rawget( L_, -2 );
            orig_print_ref_ = luaL_ref( L_, LUA_REGISTRYINDEX );
            lua_pushliteral( L_, "print" );
            lua_pushlightuserdata( L_, &buf );
            lua_pushcclosure( L_, &console_print_capture_cfunc, 1 );
            lua_rawset( L_, -3 );
            lua_pop( L_, 1 );
        }

        scoped_console_print_capture( const scoped_console_print_capture & ) = delete;
        scoped_console_print_capture &operator=( const scoped_console_print_capture & ) = delete;

        ~scoped_console_print_capture() noexcept {
            if( L_ == nullptr ) {
                return;
            }
            lua_pushglobaltable( L_ );
            lua_pushliteral( L_, "print" );
            lua_rawgeti( L_, LUA_REGISTRYINDEX, orig_print_ref_ );
            lua_rawset( L_, -3 );
            lua_pop( L_, 1 );
            luaL_unref( L_, LUA_REGISTRYINDEX, orig_print_ref_ );
        }

    private:
        lua_State *L_ = nullptr;
        int orig_print_ref_ = LUA_NOREF;
};

std::string console_string( const char *text, const std::size_t size )
{
    // Bound presentation only, without restricting script execution or values.
    int remaining = static_cast<int>( std::min<std::size_t>( size, max_console_string_bytes ) );
    std::string result = "\"";
    while( remaining > 0 ) {
        const std::uint32_t ch = UTF8_getch( &text, &remaining );
        if( ch == '\\' || ch == '"' ) {
            result += '\\';
            result += static_cast<char>( ch );
        } else if( ch < 32 || ch == 127 ) {
            constexpr char hex[] = "0123456789abcdef";
            result += "\\x";
            result += hex[ch >> 4];
            result += hex[ch & 15];
        } else {
            result += utf32_to_utf8( ch );
        }
    }
    result += '"';
    return size > max_console_string_bytes ? result + " [truncated]" : result;
}

std::string format_console_table( lua_State *const lua, const int index,
                                  const int depth, std::vector<const void *> &visited )
{
    if( depth >= max_console_table_depth ) {
        return "<table>";
    }
    const void *const ptr = lua_topointer( lua, index );
    if( std::find( visited.begin(), visited.end(), ptr ) != visited.end() ) {
        return "<table>";
    }
    if( !lua_checkstack( lua, 4 ) ) {
        return "<table: insufficient stack space>";
    }
    visited.push_back( ptr );
    const on_out_of_scope pop_visit( [&visited]() {
        visited.pop_back();
    } );
    const int top = lua_gettop( lua );
    const on_out_of_scope restore_stack( [lua, top]() {
        lua_settop( lua, top );
    } );
    const int table = lua_absindex( lua, index );
    const std::string indent( static_cast<std::size_t>( depth + 1 ) * 2U, ' ' );
    const std::string close_indent( static_cast<std::size_t>( depth ) * 2U, ' ' );
    int count = 0;
    std::string result = "{";
    lua_pushnil( lua );
    while( lua_next( lua, table ) != 0 ) {
        if( count == max_console_table_fields ) {
            result += "\n" + indent + "[remaining fields omitted]";
            break;
        }
        const auto fmt_val = [&]( const int idx ) -> std::string {
            const int t = lua_type( lua, idx );
            if( t == LUA_TTABLE )
            {
                return format_console_table( lua, idx, depth + 1, visited );
            }
            if( t == LUA_TSTRING )
            {
                std::size_t sz = 0;
                const char *s = lua_tolstring( lua, idx, &sz );
                return console_string( s, sz );
            }
            if( t == LUA_TNUMBER )
            {
                if( lua_isinteger( lua, idx ) ) {
                    return std::to_string( lua_tointeger( lua, idx ) );
                }
                std::ostringstream num;
                num << std::setprecision( std::numeric_limits<lua_Number>::max_digits10 )
                    << lua_tonumber( lua, idx );
                return num.str();
            }
            if( t == LUA_TBOOLEAN )
            {
                return lua_toboolean( lua, idx ) ? "true" : "false";
            }
            if( t == LUA_TNIL )
            {
                return "nil";
            }
            return std::string( "<" ) + lua_typename( lua, t ) + ">";
        };
        result += "\n" + indent + "[" + fmt_val( -2 ) + "] = " + fmt_val( -1 );
        ++count;
        lua_pop( lua, 1 );
    }
    return count == 0 ? "{}" : result + "\n" + close_indent + "}";
}

std::string console_value( lua_State *const lua, const int index )
{
    const int type = lua_type( lua, index );
    if( type == LUA_TSTRING ) {
        std::size_t size = 0;
        const char *text = lua_tolstring( lua, index, &size );
        return console_string( text, size );
    }
    if( type == LUA_TNUMBER ) {
        if( lua_isinteger( lua, index ) ) {
            return std::to_string( lua_tointeger( lua, index ) );
        }
        std::ostringstream number;
        number << std::setprecision( std::numeric_limits<lua_Number>::max_digits10 )
               << lua_tonumber( lua, index );
        return number.str();
    }
    if( type == LUA_TBOOLEAN ) {
        return lua_toboolean( lua, index ) ? "true" : "false";
    }
    if( type == LUA_TNIL ) {
        return "nil";
    }
    if( type == LUA_TTABLE ) {
        std::vector<const void *> visited;
        return format_console_table( lua, index, 0, visited );
    }
    return std::string( "<" ) + lua_typename( lua, type ) + ">";
}

std::size_t lua_memory_bytes_of( lua_State *const L ) noexcept
{
    if( L == nullptr ) {
        return 0;
    }
    const int kb = lua_gc( L, LUA_GCCOUNT, 0 );
    const int rem = lua_gc( L, LUA_GCCOUNTB, 0 );
    if( kb < 0 || rem < 0 ) {
        return 0;
    }
    return static_cast<std::size_t>( kb ) * 1024U + static_cast<std::size_t>( rem );
}

std::size_t count_registered_hooks_for( const runtime &owner ) noexcept
{
    std::size_t total = 0;
    for( const auto &kv : owner.hooks ) {
        total += kv.second.size();
    }
    if( owner.hook_registry ) {
        for( const ResolvedHook &rh : owner.hook_registry->resolved_hooks() ) {
            if( rh.owner_mod_id == owner.mod_id ||
                rh.when_owner_mod_id == owner.mod_id ||
                rh.run_owner_mod_id == owner.mod_id ) {
                ++total;
            }
        }
    }
    return total;
}

} // namespace

bool execute_console( const std::string &mod_id, const std::string &source,
                      std::string &output, std::string &error )
{
    const loader_detail::loader_session_state &s = loader_detail::session_state();
    output.clear();
    error.clear();
    if( s.script_reload_in_progress ) {
        error = "Lua script reload is in progress; retry after it returns";
        return false;
    }
    const auto found = std::find_if( s.active_states.begin(), s.active_states.end(),
    [&mod_id]( const loader_detail::runtime_state & state ) {
        return state.type == mod_source_type::mod && state.id == mod_id;
    } );
    if( found == s.active_states.end() ) {
        error = "No active Lua Mod named '" + mod_id + "'";
        return false;
    }
    lua_State *const lua = found->lua->lua_state();
    lua_Debug frame;
    if( lua_getstack( lua, 0, &frame ) != 0 ) {
        error = "Lua code is still executing for Mod '" + mod_id + "'";
        return false;
    }
    try {
        const detail::callback_scope callback( *found->platform );
        print_capture_buffer printed;
        const scoped_console_print_capture capture_guard( lua, printed );
        sol::load_result loaded = found->lua->load(
                                      source, "=CCB console: " + mod_id, sol::load_mode::text );
        if( !loaded.valid() ) {
            const sol::error load_error = loaded;
            error = "Lua console [" + mod_id + "]: " + load_error.what();
            return false;
        }
        const sol::protected_function_result result =
            detail::call_protected_with_traceback( sol::protected_function( loaded ) );
        const std::string printed_text = printed.finalize();
        if( !result.valid() ) {
            const sol::error script_error = result;
            error = "Lua console [" + mod_id + "]: " + script_error.what();
            if( !printed_text.empty() ) {
                error += "\n--- print output ---\n" + printed_text;
            }
            return false;
        }
        std::string ret_output;
        const int shown = std::min( result.return_count(), max_console_returns );
        for( int i = 0; i < shown; ++i ) {
            if( i != 0 ) {
                ret_output += '\n';
            }
            ret_output += console_value( lua, result.stack_index() + i );
        }
        if( result.return_count() > shown ) {
            ret_output += "\n[remaining return values omitted]";
        }
        if( !printed_text.empty() ) {
            output = printed_text;
            if( result.return_count() > 0 ) {
                output += "\n--- return ---\n" + ret_output;
            }
        } else if( result.return_count() == 0 ) {
            output = "Completed (no return values)";
        } else {
            output = std::move( ret_output );
        }
        return true;
    } catch( const std::exception &exception ) {
        error = "Lua console [" + mod_id + "]: " + exception.what();
        return false;
    }
}

std::vector<mod_runtime_stats> collect_runtime_stats()
{
    const loader_detail::loader_session_state &s = loader_detail::session_state();
    std::vector<mod_runtime_stats> out;
    out.reserve( s.active_states.size() );
    for( const loader_detail::runtime_state &state : s.active_states ) {
        if( state.type != mod_source_type::mod || !state.lua || !state.platform ) {
            continue;
        }
        const std::size_t bytes = lua_memory_bytes_of( state.lua->lua_state() );
        mod_runtime_stats st;
        st.mod_id = state.id;
        st.lua_memory_bytes = bytes;
        st.lua_memory_kb = bytes / 1024U;
        st.registered_handlers = state.platform->handlers.size();
        st.registered_hooks = count_registered_hooks_for( *state.platform );
        st.pending_persistent_tasks = state.platform->tasks.size();
        out.push_back( std::move( st ) );
    }
    return out;
}

bool run_lua_gc( const std::string &mod_id, const bool full_collect,
                 std::size_t &before_bytes, std::size_t &after_bytes, std::string &error )
{
    before_bytes = 0;
    after_bytes = 0;
    error.clear();
    const loader_detail::loader_session_state &s = loader_detail::session_state();
    if( s.script_reload_in_progress ) {
        error = "Lua script reload is in progress; retry GC after it returns";
        return false;
    }
    const bool all_mods = mod_id.empty() || mod_id == "*";
    bool matched = false;
    for( const loader_detail::runtime_state &state : s.active_states ) {
        if( state.type != mod_source_type::mod || !state.lua ) {
            continue;
        }
        if( !all_mods && state.id != mod_id ) {
            continue;
        }
        lua_State *const L = state.lua->lua_state();
        lua_Debug frame;
        if( lua_getstack( L, 0, &frame ) != 0 ) {
            error = "Lua code is still executing for Mod '" + state.id + "'";
            return false;
        }
        matched = true;
        before_bytes += lua_memory_bytes_of( L );
        if( full_collect ) {
            lua_gc( L, LUA_GCCOLLECT, 0 );
        } else {
            lua_gc( L, LUA_GCSTEP, 0 );
        }
        after_bytes += lua_memory_bytes_of( L );
    }
    if( !matched ) {
        error = "No active Lua Mod named '" + mod_id + "'";
        return false;
    }
    return true;
}

} // namespace cata::lua_platform

#endif // CATA_ENABLE_LUA_PLATFORM
