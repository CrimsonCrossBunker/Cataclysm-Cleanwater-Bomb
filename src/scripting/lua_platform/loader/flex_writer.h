#pragma once
#ifndef CATA_SRC_SCRIPTING_LUA_PLATFORM_LOADER_FLEX_WRITER_H
#define CATA_SRC_SCRIPTING_LUA_PLATFORM_LOADER_FLEX_WRITER_H

#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <initializer_list>
#include <limits>
#include <map>
#include <memory>
#include <set>
#include <stdexcept>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>
#include <vector>

#include <flatbuffers/flexbuffers.h>

#ifdef __clang__
    #pragma clang diagnostic push
    #pragma clang diagnostic ignored "-Wold-style-cast"
#endif
#if defined(__GNUC__) && !defined(__clang__)
    #pragma GCC diagnostic push
    #pragma GCC diagnostic ignored "-Wold-style-cast"
#endif
extern "C" {
#include <lua.h>
}
#ifdef __clang__
    #pragma clang diagnostic pop
#endif
#if defined(__GNUC__) && !defined(__clang__)
    #pragma GCC diagnostic pop
#endif

#include "json.h"
#include "json_loader.h"
#include "lua_platform_sol.h"
#include "scripting/lua_platform/loader/loader_internal.h"

namespace cata::lua_platform::loader_detail
{

class native_flex_writer
{
    public:
        native_flex_writer() {
            scratch &tls = shared_scratch();
            if( !tls.in_use ) {
                tls.in_use = true;
                tls.builder.Clear();
                tls.starts.clear();
                using_tls_ = true;
                fbb_ = &tls.builder;
                starts_ = &tls.starts;
                key_scratch_ = &tls.key_scratch;
            } else {
                owned_builder_ = std::make_unique<flexbuffers::Builder>(
                                     512, flexbuffers::BUILDER_FLAG_SHARE_KEYS );
                fbb_ = owned_builder_.get();
                starts_ = &owned_starts_;
                key_scratch_ = &owned_key_scratch_;
            }
        }

        ~native_flex_writer() {
            if( using_tls_ ) {
                shared_scratch().in_use = false;
            }
        }

        native_flex_writer( const native_flex_writer & ) = delete;
        native_flex_writer &operator=( const native_flex_writer & ) = delete;

        void start_object() {
            starts_->push_back( fbb_->StartMap() );
        }

        void end_object() {
            fbb_->EndMap( starts_->back() );
            starts_->pop_back();
        }

        void start_array() {
            starts_->push_back( fbb_->StartVector() );
        }

        void end_array() {
            fbb_->EndVector( starts_->back(), false, false );
            starts_->pop_back();
        }

        void member( const char *key ) {
            fbb_->Key( key );
        }

        void member( const std::string &key ) {
            fbb_->Key( key.c_str(), key.size() );
        }

        void member( std::string_view key ) {
            key_scratch_->assign( key.data(), key.size() );
            fbb_->Key( key_scratch_->c_str(), key_scratch_->size() );
        }

        void write_null() {
            fbb_->Null();
        }

        void write( bool v ) {
            fbb_->Bool( v );
        }

        template < typename T, std::enable_if_t < std::is_integral_v<T> && !std::is_same_v<T, bool>,
                int > = 0 >
        void write( T v ) {
            if constexpr( std::is_signed_v<T> ) {
                fbb_->Int( static_cast<std::int64_t>( v ) );
            } else {
                const std::uint64_t uv = static_cast<std::uint64_t>( v );
                if( uv <= static_cast<std::uint64_t>( std::numeric_limits<std::int64_t>::max() ) ) {
                    fbb_->Int( static_cast<std::int64_t>( uv ) );
                } else {
                    fbb_->UInt( uv );
                }
            }
        }

        template<typename T, std::enable_if_t<std::is_floating_point_v<T>, int> = 0>
        void write( T v ) {
            const double dv = static_cast<double>( v );
            if( std::isfinite( dv ) && std::trunc( dv ) == dv &&
                dv >= -9007199254740992.0 && dv <= 9007199254740992.0 ) {
                fbb_->Int( static_cast<std::int64_t>( dv ) );
            } else {
                fbb_->Double( dv );
            }
        }

        void write( const char *s ) {
            fbb_->String( s );
        }

        void write( const std::string &s ) {
            fbb_->String( s.c_str(), s.size() );
        }

        void write( std::string_view s ) {
            fbb_->String( s.data(), s.size() );
        }

        template<typename T>
        void write( const std::vector<T> &values ) {
            start_array();
            for( const auto &entry : values ) {
                write( entry );
            }
            end_array();
        }

        template<typename T, std::size_t N>
        void write( const std::array<T, N> &values ) {
            start_array();
            for( const auto &entry : values ) {
                write( entry );
            }
            end_array();
        }

        template<typename T>
        void write( const std::set<T> &values ) {
            start_array();
            for( const auto &entry : values ) {
                write( entry );
            }
            end_array();
        }

        template<typename V>
        void write( const std::map<std::string, V> &values ) {
            start_object();
            for( const auto &[k, val] : values ) {
                member( k, val );
            }
            end_object();
        }

        template<typename K, typename V>
        void member( const K &key, const V &value ) {
            member( key );
            write( value );
        }

        std::vector<std::uint8_t> finish_bytes() {
            fbb_->Finish();
            if( owned_builder_ ) {
                return std::move( *owned_builder_ ).GetBuffer();
            }
            const std::vector<std::uint8_t> &buf = fbb_->GetBuffer();
            return std::vector<std::uint8_t>( buf.begin(), buf.end() );
        }

        JsonValue finish() {
            return json_loader::from_flexbuffer( finish_bytes() );
        }

    private:
        struct scratch {
            flexbuffers::Builder builder{ 512, flexbuffers::BUILDER_FLAG_SHARE_KEYS };
            std::vector<std::size_t> starts;
            std::string key_scratch;
            bool in_use = false;
        };

        static scratch &shared_scratch() {
            thread_local scratch tls;
            return tls;
        }

        bool using_tls_ = false;
        std::unique_ptr<flexbuffers::Builder> owned_builder_;
        std::vector<std::size_t> owned_starts_;
        std::string owned_key_scratch_;
        flexbuffers::Builder *fbb_ = nullptr;
        std::vector<std::size_t> *starts_ = nullptr;
        std::string *key_scratch_ = nullptr;
};

struct lua_stack_guard {
    lua_State *L;
    int top;
    explicit lua_stack_guard( lua_State *state ) noexcept : L( state ), top( lua_gettop( state ) ) {}
    ~lua_stack_guard() {
        lua_settop( L, top );
    }
    lua_stack_guard( const lua_stack_guard & ) = delete;
    lua_stack_guard &operator=( const lua_stack_guard & ) = delete;
};

using item_field = std::pair<const char *, const char *>;

JsonObject empty_native_object();

void write_mapgen_range( native_flex_writer &json, const char *field, const sol::object &value );

template<typename T>
void write_lua_field_value( native_flex_writer &json, const sol::table &table, const char *field,
                            const char *native_field, lua_State *L, const int val_idx )
{
    const int t = lua_type( L, val_idx );
    if( t == LUA_TNIL ) {
        return;
    }
    if constexpr( std::is_same_v<T, std::string> ) {
        if( t == LUA_TSTRING ) {
            std::size_t len = 0;
            const char *s = lua_tolstring( L, val_idx, &len );
            json.member( native_field, std::string_view( s, len ) );
            return;
        }
    } else if constexpr( std::is_same_v<T, bool> ) {
        if( t == LUA_TBOOLEAN ) {
            json.member( native_field, lua_toboolean( L, val_idx ) != 0 );
            return;
        }
    } else if constexpr( std::is_integral_v<T> ) {
        if( lua_isinteger( L, val_idx ) ) {
            json.member( native_field, static_cast<T>( lua_tointeger( L, val_idx ) ) );
            return;
        }
    } else if constexpr( std::is_floating_point_v<T> ) {
        if( t == LUA_TNUMBER ) {
            json.member( native_field, static_cast<T>( lua_tonumber( L, val_idx ) ) );
            return;
        }
    }
    if( const auto fallback = table.get<sol::optional<T>>( field ) ) {
        json.member( native_field, *fallback );
    }
}

void write_bounded_string_array( native_flex_writer &json, const char *native_field,
                                 const sol::table &values, std::string_view field,
                                 std::size_t max_entries = 256,
                                 std::string_view context = "ModDefinition",
                                 const char *empty_error = nullptr );

template<typename T>
void write_placement_member( native_flex_writer &json, const sol::table &options, const char *field,
                             const char *native_field )
{
    lua_State *L = options.lua_state();
    const lua_stack_guard guard( L );
    options.push( L );
    const int tbl_idx = lua_gettop( L );
    const bool has_mt = lua_getmetatable( L, tbl_idx ) != 0;
    if( has_mt ) {
        lua_pop( L, 1 );
    }
    lua_pushstring( L, field );
    if( has_mt ) {
        lua_gettable( L, tbl_idx );
    } else {
        lua_rawget( L, tbl_idx );
    }
    write_lua_field_value<T>( json, options, field, native_field, L, -1 );
}

void write_mapgen_value( native_flex_writer &json, const sol::object &value );

template<typename Weight, bool AllowExpression = true>
void write_mapgen_weighted_choices( native_flex_writer &json, const char *field,
                                    const sol::table &choices )
{
    const auto write_choice = [&]( const sol::object & id ) {
        if constexpr( AllowExpression ) {
            write_mapgen_value( json, id );
        } else {
            json.write( id.as<std::string>() );
        }
    };
    json.member( field );
    json.start_array();
    const std::size_t count = choices.size();
    for( std::size_t i = 1; i <= count; ++i ) {
        const sol::object value = choices.raw_get<sol::object>( i );
        if( value.get_type() == sol::type::table ) {
            const sol::table choice = value.as<sol::table>();
            const sol::object id = choice.raw_get<sol::object>( "id" );
            if( id.get_type() != sol::type::nil ) {
                json.start_array();
                write_choice( id );
                const sol::object weight_obj = choice.raw_get<sol::object>( "weight" );
                if( weight_obj.get_type() == sol::type::table ) {
                    const sol::table dynamic_weight = weight_obj.as<sol::table>();
                    json.start_object();
                    json.member( "global_val", dynamic_weight.get<std::string>( "global" ) );
                    write_placement_member<double>( json, dynamic_weight, "fallback", "default" );
                    json.end_object();
                } else {
                    json.write( weight_obj.as<Weight>() );
                }
                json.end_array();
                continue;
            }
        }
        write_choice( value );
    }
    json.end_array();
}

void write_static_singular_text( native_flex_writer &json, const char *field,
                                 const sol::object &value, const char *label );

template<typename T>
void write_item_fields( native_flex_writer &json, const sol::table &values,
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
        write_lua_field_value<T>( json, values, field, native, L, -1 );
        lua_pop( L, 1 );
    }
}

void write_item_ids( native_flex_writer &json, const sol::table &values,
                     std::initializer_list<item_field> fields );
void write_item_text_value( native_flex_writer &json, const char *field, const sol::object &value,
                            bool allow_plural, bool infer_regular_plural = false );
void write_item_text( native_flex_writer &json, const char *field, const sol::object &value,
                      bool allow_plural, bool infer_regular_plural = false );
void write_item_plain_text( native_flex_writer &json, const char *field, const sol::object &value );
void write_static_native_text( native_flex_writer &json, const sol::table &options,
                               const char *field, const char *native );

template<typename T>
void write_item_keyed_values( native_flex_writer &json, const char *field,
                              const sol::table &values )
{
    json.member( field );
    json.start_object();
    if constexpr( std::is_same_v<T, std::string> ) {
        lua_State *L = values.lua_state();
        const lua_stack_guard guard( L );
        values.push( L );
        const int tbl_idx = lua_gettop( L );
        const bool has_mt = lua_getmetatable( L, tbl_idx ) != 0;
        if( has_mt ) {
            lua_pop( L, 1 );
        } else {
            lua_pushnil( L );
            while( lua_next( L, tbl_idx ) != 0 ) {
                if( lua_type( L, -2 ) == LUA_TSTRING && lua_type( L, -1 ) == LUA_TSTRING ) {
                    std::size_t klen = 0;
                    const char *kptr = lua_tolstring( L, -2, &klen );
                    std::size_t vlen = 0;
                    const char *vptr = lua_tolstring( L, -1, &vlen );
                    json.member( std::string_view( kptr, klen ), std::string_view( vptr, vlen ) );
                } else {
                    const sol::object k( L, -2 );
                    const sol::object v( L, -1 );
                    json.member( k.as<std::string>(), v.as<T>() );
                }
                lua_pop( L, 1 );
            }
            json.end_object();
            return;
        }
    }
    for( const auto &[id, value] : values ) {
        json.member( id.as<std::string>(), value.as<T>() );
    }
    json.end_object();
}

template<typename Value, typename Writer>
void write_static_values( native_flex_writer &json, const sol::table &values, const char *field,
                          Writer write_value )
{
    const std::size_t count = checked_dense_array_size( values, field,
        std::numeric_limits<std::size_t>::max() );
    json.start_array();
    for( std::size_t i = 1; i <= count; ++i ) {
        write_value( json, values.raw_get<Value>( i ) );
    }
    json.end_array();
}

template<typename Writer>
void write_static_catalog_array( native_flex_writer &json, const sol::table &options,
                                 const char *field, const char *native, Writer write_entry )
{
    const auto entries = options.get<sol::optional<sol::table>>( field );
    if( !entries ) {
        return;
    }
    json.member( native );
    write_static_values<sol::table>( json, *entries, field, write_entry );
}

template<typename Weight>
void write_static_weighted_ids( native_flex_writer &json, const char *field,
                                const sol::table &entries )
{
    checked_dense_array_size( entries, field, std::numeric_limits<std::size_t>::max() );
    write_mapgen_weighted_choices<Weight, false>( json, field, entries );
}

template<typename Writer>
void write_static_tile_object( native_flex_writer &json, const sol::table &options,
                               const char *field, const char *native, Writer write_fields )
{
    if( const auto entry = options.get<sol::optional<sol::table>>( field ) ) {
        json.member( native );
        json.start_object();
        write_fields( json, *entry );
        json.end_object();
    }
}

void write_static_int_triplet( native_flex_writer &json, const sol::table &entry,
                               const char *field, const char *native );
void write_static_string_or_ids( native_flex_writer &json, const sol::table &options,
                                 const char *field, const char *native );

} // namespace cata::lua_platform::loader_detail

#endif // CATA_SRC_SCRIPTING_LUA_PLATFORM_LOADER_FLEX_WRITER_H
