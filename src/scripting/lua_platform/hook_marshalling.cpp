#include "scripting/lua_platform/hook_marshalling.h"

#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM

#include <algorithm>
#include <cmath>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

#include "scripting/lua_platform/lua_platform_runtime_internal.h"

extern "C" {
#include <lua.h>
}

namespace cata::lua_platform
{

namespace
{

const void *table_pointer( const sol::table &table )
{
    lua_State *const state = table.lua_state();
    const int stack_top = lua_gettop( state );
    table.push();
    const void *const identity = lua_topointer( state, -1 );
    lua_settop( state, stack_top );
    return identity;
}

HookReboundHandle capture_game_handle(
    const game_handle &handle, runtime *const source_runtime,
    const std::string_view context_label )
{
    const game_handle_kind kind = handle.kind();
    if( kind != game_handle_kind::creature &&
        kind != game_handle_kind::item &&
        kind != game_handle_kind::vehicle ) {
        throw std::invalid_argument(
            std::string( context_label ) +
            ": hook marshalling only supports creature, item, and vehicle GameHandles" );
    }
    if( source_runtime == nullptr ) {
        throw std::invalid_argument(
            std::string( context_label ) + ": GameHandle marshalling requires an active runtime" );
    }
    const game_handle_runtime rt = source_runtime->handle_runtime();
    const std::size_t world_gen = detail::runtime_world_generation_storage();
    if( const std::optional<game_handle_error> err = handle.validation_error( rt, world_gen ) ) {
        throw std::runtime_error(
            std::string( context_label ) + ": cannot marshal invalid GameHandle (" +
            err->message + ")" );
    }
    return HookReboundHandle{ handle, rt, world_gen };
}

HookValue marshal_from_lua_impl(
    const sol::object &obj, runtime *const source_runtime,
    const std::string_view context_label, const int depth,
    std::size_t &nodes, std::vector<const void *> &ancestors );

std::shared_ptr<const HookTable> marshal_table_from_lua(
    const sol::table &table, runtime *const source_runtime,
    const std::string_view context_label, const int depth,
    std::size_t &nodes, std::vector<const void *> &ancestors )
{
    if( depth > max_hook_marshal_depth ) {
        throw std::invalid_argument(
            std::string( context_label ) + ": table nesting exceeds limit of " +
            std::to_string( max_hook_marshal_depth ) );
    }
    const void *const ptr = table_pointer( table );
    if( ptr != nullptr &&
        std::find( ancestors.begin(), ancestors.end(), ptr ) != ancestors.end() ) {
        throw std::invalid_argument(
            std::string( context_label ) + ": cannot marshal cyclic Lua table" );
    }
    ancestors.push_back( ptr );
    struct ancestor_guard {
        std::vector<const void *> &vec;
        ~ancestor_guard() {
            vec.pop_back();
        }
    } pop{ ancestors };

    auto out = std::make_shared<HookTable>();
    for( const auto &kv : table ) {
        HookKey key;
        const sol::type key_type = kv.first.get_type();
        if( key_type == sol::type::string ) {
            key = kv.first.as<std::string>();
        } else if( key_type == sol::type::number && kv.first.is<lua_Integer>() ) {
            key = static_cast<std::int64_t>( kv.first.as<lua_Integer>() );
        } else {
            throw std::invalid_argument(
                std::string( context_label ) +
                ": hook table keys must be strings or integer indices" );
        }
        out->entries.emplace_back(
            std::move( key ),
            marshal_from_lua_impl( kv.second, source_runtime, context_label,
                                   depth + 1, nodes, ancestors ) );
    }
    return out;
}

HookValue marshal_userdata_from_lua(
    const sol::object &obj, runtime *const source_runtime,
    const std::string_view context_label )
{
    if( obj.is<script_null_value>() ) {
        return obj.as<script_null_value>();
    }
    if( obj.is<script_point_coord>() ) {
        return obj.as<script_point_coord>();
    }
    if( obj.is<script_tripoint_coord>() ) {
        return obj.as<script_tripoint_coord>();
    }
    if( obj.is<script_game_id>() ) {
        return obj.as<script_game_id>();
    }
    if( obj.is<script_time_duration>() ) {
        return obj.as<script_time_duration>();
    }
    if( obj.is<script_time_point>() ) {
        return obj.as<script_time_point>();
    }
    if( obj.is<script_unit_value>() ) {
        return obj.as<script_unit_value>();
    }
    if( obj.is<zones_detail::script_zone_token>() ) {
        return obj.as<zones_detail::script_zone_token>();
    }
    if( obj.is<game_handle>() ) {
        return capture_game_handle( obj.as<game_handle>(), source_runtime, context_label );
    }
    throw std::invalid_argument(
        std::string( context_label ) + ": unsupported userdata cannot be marshalled across hooks" );
}

HookValue marshal_from_lua_impl(
    const sol::object &obj, runtime *const source_runtime,
    const std::string_view context_label, const int depth,
    std::size_t &nodes, std::vector<const void *> &ancestors )
{
    if( ++nodes > max_hook_marshal_nodes ) {
        throw std::invalid_argument(
            std::string( context_label ) + ": marshalled payload exceeds node limit" );
    }
    switch( obj.get_type() ) {
        case sol::type::nil:
        case sol::type::none:
            return std::monostate{};
        case sol::type::boolean:
            return obj.as<bool>();
        case sol::type::number:
            if( obj.is<lua_Integer>() ) {
                return static_cast<std::int64_t>( obj.as<lua_Integer>() );
            }
            return obj.as<double>();
        case sol::type::string:
            return obj.as<std::string>();
        case sol::type::userdata:
            return marshal_userdata_from_lua( obj, source_runtime, context_label );
        case sol::type::table:
            return marshal_table_from_lua(
                       obj.as<sol::table>(), source_runtime, context_label,
                       depth, nodes, ancestors );
        case sol::type::function:
            throw std::invalid_argument(
                std::string( context_label ) +
                ": Lua functions or closures cannot be marshalled across hooks" );
        default:
            throw std::invalid_argument(
                std::string( context_label ) +
                ": unsupported Lua value type cannot be marshalled across hooks" );
    }
}

sol::object rebind_handle_to_lua(
    sol::state_view target_lua, const HookReboundHandle &rebound,
    runtime &target_runtime )
{
    if( rebound.source_runtime.same_identity( target_runtime.handle_runtime() ) ) {
        return sol::make_object( target_lua, rebound.handle );
    }
    const std::size_t world_gen = detail::runtime_world_generation_storage();
    const game_handle_runtime target_hr = target_runtime.handle_runtime();
    switch( rebound.handle.kind() ) {
        case game_handle_kind::creature: {
            const native_handle_result<Creature> res =
                rebound.handle.resolve_creature( rebound.source_runtime, world_gen );
            if( !res ) {
                throw std::runtime_error( "cannot rebind stale creature GameHandle" );
            }
            return sol::make_object(
                       target_lua,
                       game_handle::from_creature(
                           *res.value, rebound.handle.locator(), target_hr, world_gen ) );
        }
        case game_handle_kind::item: {
            const native_handle_result<item> res =
                rebound.handle.resolve_item( rebound.source_runtime, world_gen );
            if( !res ) {
                throw std::runtime_error( "cannot rebind stale item GameHandle" );
            }
            return sol::make_object(
                       target_lua,
                       game_handle::from_item(
                           *res.value, rebound.handle.locator(), target_hr, world_gen ) );
        }
        case game_handle_kind::vehicle: {
            const native_handle_result<vehicle> res =
                rebound.handle.resolve_vehicle( rebound.source_runtime, world_gen );
            if( !res ) {
                throw std::runtime_error( "cannot rebind stale vehicle GameHandle" );
            }
            return sol::make_object(
                       target_lua,
                       game_handle::from_vehicle(
                           *res.value, rebound.handle.locator(), target_hr, world_gen ) );
        }
        default:
            throw std::runtime_error( "unsupported GameHandle kind during hook unmarshalling" );
    }
}

} // namespace

HookValue marshal_from_lua(
    const sol::object &obj, runtime *const source_runtime,
    const std::string_view context_label )
{
    std::size_t nodes = 0;
    std::vector<const void *> ancestors;
    return marshal_from_lua_impl( obj, source_runtime, context_label, 0, nodes, ancestors );
}

sol::object marshal_to_lua(
    sol::state_view target_lua, const HookValue &value,
    runtime &target_runtime )
{
    return std::visit( [&target_lua, &target_runtime]( const auto & entry ) -> sol::object {
        using T = std::decay_t<decltype( entry )>;
        if constexpr( std::is_same_v<T, std::monostate> )
        {
            return sol::make_object( target_lua, sol::lua_nil );
        } else if constexpr( std::is_same_v<T, zones_detail::script_zone_token> )
        {
            zones_detail::script_zone_token rebound = entry;
            rebound.runtime = target_runtime.handle_runtime();
            return sol::make_object( target_lua, std::move( rebound ) );
        } else if constexpr( std::is_same_v<T, HookReboundHandle> )
        {
            return rebind_handle_to_lua( target_lua, entry, target_runtime );
        } else if constexpr( std::is_same_v<T, std::shared_ptr<const HookTable>> )
        {
            sol::table table = target_lua.create_table();
            if( entry ) {
                for( const auto &[key, child] : entry->entries ) {
                    sol::object lua_val = marshal_to_lua( target_lua, child, target_runtime );
                    if( const auto *idx = std::get_if<std::int64_t>( &key ) ) {
                        table[*idx] = std::move( lua_val );
                    } else {
                        table[std::get<std::string>( key )] = std::move( lua_val );
                    }
                }
            }
            return sol::make_object( target_lua, std::move( table ) );
        } else
        {
            return sol::make_object( target_lua, entry );
        }
    }, value );
}

std::vector<HookValue> marshal_variadic_results(
    const sol::protected_function_result &res, runtime *const source_runtime,
    const std::string_view context_label )
{
    std::vector<HookValue> out;
    const int count = res.return_count();
    out.reserve( static_cast<std::size_t>( std::max( count, 0 ) ) );
    for( int i = 0; i < count; ++i ) {
        out.push_back( marshal_from_lua( res[i], source_runtime, context_label ) );
    }
    return out;
}

sol::variadic_results unmarshal_variadic_results(
    sol::state_view target_lua, const std::vector<HookValue> &values,
    runtime &target_runtime )
{
    sol::variadic_results out;
    out.reserve( values.size() );
    for( const HookValue &value : values ) {
        out.push_back( marshal_to_lua( target_lua, value, target_runtime ) );
    }
    return out;
}

HookValue hook_value_from_persistent( const script_persistent_value &value )
{
    return std::visit( []( const auto & entry ) -> HookValue {
        using T = std::decay_t<decltype( entry )>;
        if constexpr( std::is_same_v<T, script_persistent_tripoint> )
        {
            return script_tripoint_coord::from(
                "abs", "ms", entry.value.x, entry.value.y, entry.value.z );
        } else if constexpr( std::is_same_v<T, script_array_value> )
        {
            auto table = std::make_shared<HookTable>();
            std::int64_t idx = 1;
            for( const script_persistent_value &child : entry.get().values ) {
                table->entries.emplace_back( idx++, hook_value_from_persistent( child ) );
            }
            return std::shared_ptr<const HookTable>( std::move( table ) );
        } else if constexpr( std::is_same_v<T, script_map_value> )
        {
            auto table = std::make_shared<HookTable>();
            for( const auto &[key, child] : entry.get().values ) {
                table->entries.emplace_back( key, hook_value_from_persistent( child ) );
            }
            return std::shared_ptr<const HookTable>( std::move( table ) );
        } else
        {
            return entry;
        }
    }, value );
}

} // namespace cata::lua_platform

#endif // CATA_ENABLE_LUA_PLATFORM
