#pragma once
#ifndef CATA_TESTS_LUA_NATIVE_HOOK_TEST_HELPERS_H
#define CATA_TESTS_LUA_NATIVE_HOOK_TEST_HELPERS_H

#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM

#include <map>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

#include "cata_catch.h"
#include "domains/character/character.h"
#include "domains/creatures/creature.h"
#include "scripting/lua_platform/hook_registry.h"
#include "scripting/lua_platform/lua_platform_runtime.h"
#include "scripting/lua_platform/lua_platform_runtime_internal.h"
#include "scripting/lua_platform/lua_platform_sol.h"

namespace lua_native_hook_test_helpers
{

inline bool has_mod_handler( std::string_view mod_id, std::string_view handler_id )
{
    const auto owner = cata::lua_platform::detail::find_active_runtime( mod_id );
    if( !owner ) {
        return false;
    }
    return owner->handlers.count( std::string( handler_id ) ) > 0;
}

inline void invoke_character_handler(
    std::string_view mod_id, std::string_view handler_id, Character &actor )
{
    const auto owner = cata::lua_platform::detail::find_active_runtime( mod_id );
    REQUIRE( owner );
    const auto it = owner->handlers.find( std::string( handler_id ) );
    REQUIRE( it != owner->handlers.end() );
    const cata::lua_platform::detail::callback_scope scope( *owner, &actor );
    sol::table payload = owner->lua->create_table();
    payload["character"] = cata::lua_platform::detail::platform_creature_handle( *owner, actor );
    const sol::protected_function_result call = it->second.callback( payload );
    REQUIRE( call.valid() );
}

inline bool has_native_hook( std::string_view hook_id )
{
    const auto registry = cata::lua_platform::active_hook_registry();
    return registry != nullptr && registry->find_by_id( hook_id ) != nullptr;
}

inline bool hook_result_truthy( const std::vector<cata::lua_platform::HookValue> &values )
{
    if( values.empty() ) {
        return false;
    }
    const cata::lua_platform::HookValue &first = values.front();
    if( const bool *b = std::get_if<bool>( &first ) ) {
        return *b;
    }
    if( std::holds_alternative<std::monostate>( first ) ||
        std::holds_alternative<cata::lua_platform::script_null_value>( first ) ) {
        return false;
    }
    return true;
}

inline std::shared_ptr<cata::lua_platform::runtime> resolve_hook_owner(
    const cata::lua_platform::ResolvedHook &hook )
{
    if( auto run_rt = hook.run_owner.lock() ) {
        return run_rt;
    }
    if( auto when_rt = hook.when_owner.lock() ) {
        return when_rt;
    }
    return cata::lua_platform::detail::find_active_runtime( hook.owner_mod_id );
}

inline sol::table make_hook_params(
    cata::lua_platform::runtime &owner, Creature &alpha, Creature *beta = nullptr,
    const std::map<std::string, std::string> &string_vars = {} )
{
    sol::table params = owner.lua->create_table();
    params["actor"] = cata::lua_platform::detail::platform_creature_handle( owner, alpha );
    if( beta != nullptr ) {
        params["target"] = cata::lua_platform::detail::platform_creature_handle( owner, *beta );
    }
    for( const auto &entry : string_vars ) {
        params[entry.first] = entry.second;
    }
    return params;
}

inline bool query_native_hook(
    std::string_view hook_id, Creature &alpha, Creature *beta = nullptr,
    const std::map<std::string, std::string> &string_vars = {} )
{
    const auto registry = cata::lua_platform::active_hook_registry();
    REQUIRE( registry );
    const cata::lua_platform::ResolvedHook *hook = registry->find_by_id( hook_id );
    REQUIRE( hook != nullptr );
    const auto owner = resolve_hook_owner( *hook );
    REQUIRE( owner );
    const cata::lua_platform::detail::callback_scope scope( *owner, alpha.as_character() );
    const sol::table params = make_hook_params( *owner, alpha, beta, string_vars );
    return hook_result_truthy( registry->query_slot( hook->slot_id, *owner, params ) );
}

inline bool call_native_hook(
    std::string_view hook_id, Creature &alpha, Creature *beta = nullptr,
    const std::map<std::string, std::string> &string_vars = {} )
{
    const auto registry = cata::lua_platform::active_hook_registry();
    REQUIRE( registry );
    const cata::lua_platform::ResolvedHook *hook = registry->find_by_id( hook_id );
    REQUIRE( hook != nullptr );
    const auto owner = resolve_hook_owner( *hook );
    REQUIRE( owner );
    const cata::lua_platform::detail::callback_scope scope( *owner, alpha.as_character() );
    const sol::table params = make_hook_params( *owner, alpha, beta, string_vars );
    if( hook->winning_when.valid() &&
        !registry->eval_when_slot( hook->slot_id, *owner, params ) ) {
        return false;
    }
    const std::vector<cata::lua_platform::HookValue> values =
        registry->call_slot( hook->slot_id, *owner, params );
    return values.empty() ? true : hook_result_truthy( values );
}

} // namespace lua_native_hook_test_helpers

#endif // CATA_ENABLE_LUA_PLATFORM
#endif // CATA_TESTS_LUA_NATIVE_HOOK_TEST_HELPERS_H
