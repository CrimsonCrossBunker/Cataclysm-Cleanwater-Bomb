#include "scripting/lua_platform/loader/flex_writer.h"

#include <cstdint>
#include <initializer_list>
#include <limits>
#include <mutex>
#include <stdexcept>
#include <thread>
#include <unordered_map>

#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM

#include "scripting/lua_platform/lua_platform_content_text.h"

namespace cata::lua_platform::loader_detail
{

namespace
{
struct ordered_mod_id_registry {
    std::mutex mutex;
    std::unordered_map<std::thread::id, std::string> by_thread;
};

ordered_mod_id_registry &ordered_mod_registry()
{
    static ordered_mod_id_registry registry;
    return registry;
}
} // namespace

std::string active_ordered_mod_id()
{
    ordered_mod_id_registry &reg = ordered_mod_registry();
    std::lock_guard<std::mutex> lock( reg.mutex );
    const auto it = reg.by_thread.find( std::this_thread::get_id() );
    return it != reg.by_thread.end() ? it->second : std::string();
}

void set_active_ordered_mod_id( std::string id )
{
    ordered_mod_id_registry &reg = ordered_mod_registry();
    const std::thread::id tid = std::this_thread::get_id();
    std::lock_guard<std::mutex> lock( reg.mutex );
    if( id.empty() ) {
        reg.by_thread.erase( tid );
    } else {
        reg.by_thread.insert_or_assign( tid, std::move( id ) );
    }
}

JsonObject empty_native_object()
{
    static const JsonValue empty_doc = []() {
        native_flex_writer w;
        w.start_object();
        w.end_object();
        return w.finish();
    }
    ();
    return empty_doc.get_object();
}

void write_mapgen_range( native_flex_writer &json, const char *field, const sol::object &value )
{
    if( !value.valid() || value.get_type() == sol::type::nil ) {
        return;
    }
    if( value.get_type() != sol::type::table ) {
        json.member( field, value.as<int>() );
        return;
    }
    const sol::table range = value.as<sol::table>();
    const std::size_t count = range.size();
    if( count < 1 || count > 2 ) {
        throw std::invalid_argument( std::string( field ) + " requires one or two integers" );
    }
    json.member( field );
    json.start_array();
    for( std::size_t i = 1; i <= count; ++i ) {
        json.write( range.raw_get<int>( i ) );
    }
    json.end_array();
}

void write_bounded_string_array( native_flex_writer &json, const char *native_field,
                                 const sol::table &values, std::string_view field,
                                 std::size_t max_entries,
                                 std::string_view context,
                                 const char *empty_error )
{
    lua_State *L = values.lua_state();
    const lua_stack_guard guard( L );
    values.push( L );
    const int tbl_idx = lua_gettop( L );
    const bool has_mt = lua_getmetatable( L, tbl_idx ) != 0;
    if( has_mt ) {
        lua_pop( L, 1 );
        const auto items = bounded_string_array( values, field, max_entries, context );
        if( empty_error != nullptr && items.empty() ) {
            throw std::invalid_argument( empty_error );
        }
        json.member( native_field, items );
        return;
    }
    const std::size_t count = lua_rawlen( L, tbl_idx );
    if( count > max_entries ) {
        throw std::runtime_error( std::string( context ) + " " + std::string( field ) +
                                  " exceed " + std::to_string( max_entries ) + " entries" );
    }
    std::size_t observed = 0;
    bool all_strings = true;
    lua_pushnil( L );
    while( lua_next( L, tbl_idx ) != 0 ) {
        if( !lua_isinteger( L, -2 ) ) {
            throw std::runtime_error( std::string( context ) + " " + std::string( field ) +
                                      " must be a dense array" );
        }
        const lua_Integer index = lua_tointeger( L, -2 );
        if( index < 1 || static_cast<std::uint64_t>( index ) > count ) {
            throw std::runtime_error( std::string( context ) + " " + std::string( field ) +
                                      " must be a dense array" );
        }
        if( all_strings && lua_type( L, -1 ) != LUA_TSTRING ) {
            all_strings = false;
        }
        ++observed;
        lua_pop( L, 1 );
    }
    if( observed != count ) {
        throw std::runtime_error( std::string( context ) + " " + std::string( field ) +
                                  " must be a dense array" );
    }
    if( !all_strings ) {
        throw std::runtime_error( std::string( context ) + " " + std::string( field ) +
                                  " may only contain strings" );
    }
    if( empty_error != nullptr && count == 0 ) {
        throw std::invalid_argument( empty_error );
    }
    json.member( native_field );
    json.start_array();
    for( std::size_t i = 1; i <= count; ++i ) {
        lua_rawgeti( L, tbl_idx, static_cast<lua_Integer>( i ) );
        std::size_t len = 0;
        const char *s = lua_tolstring( L, -1, &len );
        json.write( std::string_view( s, len ) );
        lua_pop( L, 1 );
    }
    json.end_array();
}

void write_static_singular_text( native_flex_writer &json, const char *field,
                                 const sol::object &value,
                                 const char *label )
{
    if( !value.valid() || value.get_type() == sol::type::nil ) {
        return;
    }
    const detail::authored_text text = detail::read_singular_text( value, {}, label );
    if( text.translated ) {
        json.member( field );
        json.start_object();
        json.member( "str", text.raw );
        if( text.translated->context ) {
            json.member( "ctxt", *text.translated->context );
        }
        json.member( "//NOLINT(cata-text-style)", "lua-content-text" );
        json.end_object();
    } else {
        json.member( field, text.raw );
    }
}

void write_item_ids( native_flex_writer &json, const sol::table &values,
                     std::initializer_list<item_field> fields )
{
    lua_State *L = values.lua_state();
    const lua_stack_guard guard( L );
    values.push( L );
    const int tbl_idx = lua_gettop( L );
    const bool has_mt = lua_getmetatable( L, tbl_idx ) != 0;
    if( has_mt ) {
        lua_pop( L, 1 );
    }
    for( const auto &[field, native] : fields ) {
        lua_pushstring( L, field );
        if( has_mt ) {
            lua_gettable( L, tbl_idx );
        } else {
            lua_rawget( L, tbl_idx );
        }
        const int val_idx = lua_gettop( L );
        if( lua_type( L, val_idx ) == LUA_TTABLE ) {
            const sol::table ids( L, val_idx );
            write_bounded_string_array( json, native, ids, field,
                                        std::numeric_limits<std::size_t>::max(), "static definition" );
        } else if( lua_type( L, val_idx ) != LUA_TNIL ) {
            if( const auto ids = values.get<sol::optional<sol::table>>( field ) ) {
                write_bounded_string_array( json, native, *ids, field,
                                            std::numeric_limits<std::size_t>::max(),
                                            "static definition" );
            }
        }
        lua_pop( L, 1 );
    }
}

void write_item_text_value( native_flex_writer &json, const char *field, const sol::object &value,
                            bool allow_plural, bool infer_regular_plural )
{
    if( value.get_type() == sol::type::string ) {
        lua_State *L = value.lua_state();
        const lua_stack_guard guard( L );
        value.push( L );
        std::size_t len = 0;
        const char *s = lua_tolstring( L, -1, &len );
        json.write( std::string_view( s, len ) );
        return;
    }
    const detail::localized_text &text = value.as<const detail::localized_text &>();
    if( text.plural && !allow_plural ) {
        throw std::invalid_argument( std::string( field ) + " does not accept plural text" );
    }
    json.start_object();
    if( text.plural && *text.plural == text.singular ) {
        json.member( "str_sp", text.singular );
    } else {
        json.member( "str", text.singular );
        if( text.plural && ( !infer_regular_plural || *text.plural != text.singular + "s" ) ) {
            json.member( "str_pl", *text.plural );
        }
    }
    if( text.context ) {
        json.member( "ctxt", *text.context );
    }
    json.member( "//NOLINT(cata-text-style)", "lua-content-text" );
    json.end_object();
}

void write_item_text( native_flex_writer &json, const char *field, const sol::object &value,
                      bool allow_plural, bool infer_regular_plural )
{
    if( value.get_type() != sol::type::nil ) {
        json.member( field );
        write_item_text_value( json, field, value, allow_plural, infer_regular_plural );
    }
}

void write_item_plain_text( native_flex_writer &json, const char *field, const sol::object &value )
{
    if( value.get_type() == sol::type::nil ) {
        return;
    }
    if( value.get_type() == sol::type::string ) {
        json.member( field, value.as<std::string>() );
        return;
    }
    const detail::localized_text &text = value.as<const detail::localized_text &>();
    if( text.plural ) {
        throw std::invalid_argument( std::string( field ) + " does not accept plural text" );
    }
    json.member( field, text.singular );
}

void write_static_native_text( native_flex_writer &json, const sol::table &options,
                               const char *field,
                               const char *native )
{
    const sol::object value = options.raw_get<sol::object>( field );
    if( value.is<detail::localized_text>() ) {
        // These native readers translate their strings at the point of use.
        const detail::localized_text &text = value.as<const detail::localized_text &>();
        if( text.context || text.plural ) {
            throw std::invalid_argument( std::string( field ) + " only accepts unqualified singular text" );
        }
        json.member( native, text.singular );
    } else {
        write_placement_member<std::string>( json, options, field, native );
    }
}

void write_static_int_triplet( native_flex_writer &json, const sol::table &entry,
                               const char *field )
{
    if( const auto point = entry.get<sol::optional<sol::table>>( field ) ) {
        if( checked_dense_array_size( *point, field, 3 ) != 3 ) {
            throw std::invalid_argument( std::string( field ) + " requires three integers" );
        }
        json.member( field );
        json.start_array();
        for( int i = 1; i <= 3; ++i ) {
            json.write( point->raw_get<int>( i ) );
        }
        json.end_array();
    }
}

void write_static_string_or_ids( native_flex_writer &json, const sol::table &options,
                                 const char *field,
                                 const char *native )
{
    if( const sol::object value = options.raw_get<sol::object>( field );
        value.get_type() == sol::type::string ) {
        json.member( native, value.as<std::string>() );
    } else {
        write_item_ids( json, options, { { field, native } } );
    }
}

} // namespace cata::lua_platform::loader_detail

#endif // CATA_ENABLE_LUA_PLATFORM
