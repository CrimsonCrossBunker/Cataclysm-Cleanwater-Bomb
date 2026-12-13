#include "scripting/lua_platform/lua_platform_runtime_internal.h"
#include "scripting/lua_platform/rt_hooks/impl.h"

#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <limits>
#include <map>
#include <memory>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>

#include "scripting/lua_platform/hook_marshalling.h"
#include "scripting/lua_platform/hook_registry.h"
#include "scripting/lua_platform/hook_registry_api.h"
#include "scripting/lua_platform/lua_platform_bindings_coords.h"
#include "scripting/lua_platform/lua_platform_handle.h"
#include "scripting/lua_platform/lua_platform_hooks.h"
#include "scripting/lua_platform/lua_platform_runtime.h"
#include "scripting/lua_platform/lua_platform_sol.h"

namespace cata::lua_platform::detail
{

namespace
{

void install_handler_and_number_call_apis(
    sol::table &runtime_api,
    const std::weak_ptr<runtime> &weak )
{
    runtime_api.set_function( "handler", [weak]( const std::string & id,
            const sol::object & callback, const sol::optional<std::int64_t> &payload_version ) {
        const std::shared_ptr<runtime> owner = weak.lock();
        if( !owner ) {
            throw std::runtime_error( "stale Platform runtime" );
        }
        if( id.empty() || id.find( '#' ) != std::string::npos ) {
            throw std::runtime_error( "handler id must be non-empty and cannot contain '#'" );
        }
        if( callback.get_type() != sol::type::function ) {
            throw std::runtime_error( "handler callback must be a Lua function" );
        }
        const std::int64_t requested_version = payload_version.value_or( 1 );
        if( requested_version <= 0 || requested_version > std::numeric_limits<int>::max() ) {
            throw std::runtime_error( "handler payload version is outside the native range" );
        }
        const int version = static_cast<int>( requested_version );
        if( !owner->handlers.emplace( id, handler_definition{
            version, callback.as<sol::protected_function>()
        } ).second ) {
            throw std::runtime_error( "duplicate handler id '" + id + "'" );
        }
    } );
    runtime_api.set_function( "call_number", [weak]( const std::string & id,
            const sol::variadic_args & arguments ) -> double {
        const std::shared_ptr<runtime> caller = weak.lock();
        if( !caller || caller->callback_depth <= 0 ||
            find_active_runtime( caller->mod_id ) != caller )
        {
            throw std::runtime_error( "runtime.call_number requires an active runtime callback" );
        }
        std::vector<double> numbers;
        numbers.reserve( arguments.size() );
        for( const auto argument : arguments )
        {
            if( argument.get_type() != sol::type::number ) {
                throw std::runtime_error( "runtime.call_number accepts only finite numbers" );
            }
            const double number = argument.get<double>();
            if( !std::isfinite( number ) ) {
                throw std::runtime_error( "runtime.call_number accepts only finite numbers" );
            }
            numbers.push_back( number );
        }
        // Resolve on each call so Mod order, rollback and hot reload all use
        // the same live owners as the other named runtime callbacks.
        for( auto entry = active_runtimes.rbegin(); entry != active_runtimes.rend(); ++entry )
        {
            const std::shared_ptr<runtime> provider = *entry;
            if( !provider ) {
                continue;
            }
            const auto handler = provider->handlers.find( id );
            if( handler == provider->handlers.end() ) {
                continue;
            }
            if( provider->callback_depth >= 16 ) {
                throw std::runtime_error( "runtime.call_number recursion limit reached for '" + id + "'" );
            }
            sol::protected_function callback = handler->second.callback;
            callback_scope scope( *provider, caller->native_enchantment_random );
            const sol::protected_function_result result = callback( sol::as_args( numbers ) );
            if( !result.valid() ) {
                const sol::error error = result;
                throw std::runtime_error( "runtime.call_number '" + provider->mod_id + ":" +
                                          id + "' failed: " + error.what() );
            }
            if( result.return_count() != 1 || result.get_type() != sol::type::number ) {
                throw std::runtime_error( "runtime.call_number '" + id + "' must return one finite number" );
            }
            const double number = result.get<double>();
            if( !std::isfinite( number ) ) {
                throw std::runtime_error( "runtime.call_number '" + id + "' must return one finite number" );
            }
            return number;
        }
        throw std::runtime_error( "runtime.call_number references missing handler '" + id + "'" );
    } );
}

void install_actor_call_apis(
    sol::table &runtime_api,
    const std::weak_ptr<runtime> &weak )
{
    const auto call_actor = [weak]( const std::string & id,
                                    const sol::optional<game_handle> &handle, bool character_only ) {
        const std::string api = character_only ? "runtime.call_character" : "runtime.call_creature";
        const std::shared_ptr<runtime> caller = weak.lock();
        if( !caller || !caller->world_is_ready || caller->callback_depth <= 0 ||
            find_active_runtime( caller->mod_id ) != caller ) {
            throw std::runtime_error( api + " requires a live runtime callback" );
        }
        std::optional<game_handle_error> actor_error;
        Creature *actor = nullptr;
        if( handle ) {
            if( character_only ) {
                actor = resolve_exact_character( *handle, caller->handle_runtime(),
                                                 runtime_world_generation_storage(), actor_error );
            } else {
                const auto resolved = handle->resolve_creature( caller->handle_runtime(),
                    runtime_world_generation_storage() );
                actor = resolved.value;
                actor_error = resolved.error;
            }
            if( actor == nullptr ) {
                throw std::invalid_argument( actor_error->message );
            }
        }
        for( auto entry = active_runtimes.rbegin(); entry != active_runtimes.rend(); ++entry ) {
            const std::shared_ptr<runtime> provider = *entry;
            if( !provider ) {
                continue;
            }
            const auto handler = provider->handlers.find( id );
            if( handler == provider->handlers.end() ) {
                continue;
            }
            if( !provider->world_is_ready || provider->callback_depth >= 16 ) {
                throw std::runtime_error( api + " provider is unavailable for '" + id + "'" );
            }
            // Cross-state userdata must be rebound to the provider, preserving the exact actor.
            const std::optional<game_handle> argument = actor ?
                std::optional<game_handle>( platform_creature_handle( *provider, *actor ) ) : std::nullopt;
            sol::protected_function callback = handler->second.callback;
            callback_scope scope( *provider, caller->native_enchantment_random );
            provider->callback_character = argument;
            const sol::protected_function_result result = callback( argument ?
                sol::make_object( *provider->lua, *argument ) :
                sol::make_object( *provider->lua, sol::lua_nil ) );
            if( !result.valid() ) {
                const sol::error error = result;
                throw std::runtime_error( api + " '" + provider->mod_id + ":" +
                                          id + "' failed: " + error.what() );
            }
            return;
        }
        throw std::runtime_error( api + " references missing handler '" + id + "'" );
    };
    runtime_api.set_function( "call_character", [call_actor]( const std::string & id,
            const game_handle & handle ) {
        call_actor( id, sol::optional<game_handle>( handle ), true );
    } );
    runtime_api.set_function( "call_creature", [call_actor]( const std::string & id,
            const sol::optional<game_handle> &handle ) {
        call_actor( id, handle, false );
    } );
}

Creature *resolve_optional_eoc_actor(
    const runtime &caller,
    const sol::optional<sol::table> &options,
    const char *field )
{
    if( !options ) {
        return nullptr;
    }
    const sol::object obj = options->raw_get<sol::object>( field );
    if( !obj.valid() || obj.get_type() == sol::type::nil ) {
        return nullptr;
    }
    if( !obj.is<game_handle>() ) {
        throw std::invalid_argument(
            std::string( "runtime.call_eoc " ) + field + " must be a GameHandle" );
    }
    const auto resolved = obj.as<game_handle>().resolve_creature(
                              caller.handle_runtime(), runtime_world_generation_storage() );
    if( !resolved ) {
        throw std::invalid_argument( resolved.error->message );
    }
    return resolved.value;
}

sol::object copy_eoc_flat_value(
    const sol::object &v,
    sol::state_view dst_lua,
    const char *ctx )
{
    switch( v.get_type() ) {
        case sol::type::nil:
            return sol::make_object( dst_lua, sol::lua_nil );
        case sol::type::boolean:
            return sol::make_object( dst_lua, v.as<bool>() );
        case sol::type::number:
            return sol::make_object( dst_lua, v.as<double>() );
        case sol::type::string:
            return sol::make_object( dst_lua, v.as<std::string>() );
        case sol::type::userdata:
            if( v.is<script_tripoint_coord>() ) {
                const script_tripoint_coord &pt = v.as<script_tripoint_coord>();
                return sol::make_object(
                           dst_lua, script_tripoint_coord::from_native(
                               pt.native_origin(), pt.native_scale(), pt.to_native() ) );
            }
            throw std::invalid_argument(
                std::string( "runtime.call_eoc unsupported userdata in " ) + ctx );
        case sol::type::table: {
            const sol::table src = v.as<sol::table>();
            sol::table out = dst_lua.create_table();
            for( const auto &kv : src ) {
                sol::object mk;
                if( kv.first.get_type() == sol::type::string ) {
                    mk = sol::make_object( dst_lua, kv.first.as<std::string>() );
                } else if( kv.first.get_type() == sol::type::number ) {
                    mk = sol::make_object( dst_lua, kv.first.as<double>() );
                } else {
                    continue;
                }
                switch( kv.second.get_type() ) {
                    case sol::type::boolean:
                        out[mk] = kv.second.as<bool>();
                        break;
                    case sol::type::number:
                        out[mk] = kv.second.as<double>();
                        break;
                    case sol::type::string:
                        out[mk] = kv.second.as<std::string>();
                        break;
                    default:
                        throw std::invalid_argument(
                            std::string( "runtime.call_eoc nested table must contain scalars in " ) + ctx );
                }
            }
            return sol::make_object( dst_lua, std::move( out ) );
        }
        default:
            throw std::invalid_argument(
                std::string( "runtime.call_eoc unsupported value in " ) + ctx );
    }
}

bool invoke_eoc_provider(
    runtime &caller,
    runtime &provider,
    const std::string &id,
    sol::protected_function callback,
    Creature *u_actor,
    Creature *npc_actor,
    std::optional<sol::table> &caller_vars )
{
    const std::optional<game_handle> u_handle = u_actor ?
        std::optional<game_handle>( platform_creature_handle( provider, *u_actor ) ) : std::nullopt;
    const std::optional<game_handle> npc_handle = npc_actor ?
        std::optional<game_handle>( platform_creature_handle( provider, *npc_actor ) ) : std::nullopt;
    sol::table provider_payload = provider.lua->create_table();
    if( u_handle ) {
        provider_payload["u"] = *u_handle;
    }
    if( npc_handle ) {
        provider_payload["npc"] = *npc_handle;
    }
    sol::table provider_vars = provider.lua->create_table();
    std::vector<std::string> prev_keys;
    if( caller_vars ) {
        for( const auto &kv : *caller_vars ) {
            if( kv.first.get_type() != sol::type::string ) {
                throw std::invalid_argument( "runtime.call_eoc vars keys must be strings" );
            }
            const std::string key = kv.first.as<std::string>();
            prev_keys.push_back( key );
            provider_vars[key] = copy_eoc_flat_value( kv.second, *provider.lua, "vars" );
        }
    }
    provider_payload["vars"] = provider_vars;
    callback_scope scope( provider, caller.native_enchantment_random );
    provider.callback_character = u_handle;
    const sol::protected_function_result result = callback( provider_payload );
    if( !result.valid() ) {
        const sol::error error = result;
        throw std::runtime_error( "runtime.call_eoc '" + provider.mod_id + ":" +
                                  id + "' failed: " + error.what() );
    }
    if( caller_vars ) {
        for( const std::string &key : prev_keys ) {
            if( !provider_vars.raw_get<sol::object>( key ).valid() ||
                provider_vars.raw_get<sol::object>( key ).get_type() == sol::type::nil ) {
                ( *caller_vars )[key] = sol::lua_nil;
            }
        }
        for( const auto &kv : provider_vars ) {
            if( kv.first.get_type() == sol::type::string ) {
                ( *caller_vars )[kv.first.as<std::string>()] =
                    copy_eoc_flat_value( kv.second, *caller.lua, "vars" );
            }
        }
    }
    if( result.return_count() == 0 || result.get_type() == sol::type::nil ) {
        return true;
    }
    if( result.return_count() == 1 && result.get_type() == sol::type::boolean ) {
        return result.get<bool>();
    }
    throw std::runtime_error( "runtime.call_eoc '" + provider.mod_id + ":" +
                              id + "' must return nil or a boolean" );
}

// TODO(L2-6): delete once all mods migrate off legacy EOC bridges.
bool is_reserved_eoc_param_key( const std::string_view key ) noexcept
{
    return key == "actor" || key == "target" || key == "u" || key == "npc" ||
           key == "character" || key == "beta" || key == "vars";
}

bool hook_value_to_eoc_bool( const HookValue &value, const bool default_when_nil ) noexcept
{
    if( std::holds_alternative<std::monostate>( value ) ||
        std::holds_alternative<script_null_value>( value ) ) {
        return default_when_nil;
    }
    if( const auto *flag = std::get_if<bool>( &value ) ) {
        return *flag;
    }
    return true;
}

std::optional<bool> try_dispatch_transition_call_eoc(
    runtime &caller, const std::string &id,
    Creature *const u_actor, Creature *const npc_actor,
    std::optional<sol::table> &caller_vars )
{
    if( !caller.hook_registry || !caller.hook_registry->is_frozen() ) {
        return std::nullopt;
    }
    std::string_view old_eoc_id;
    std::string_view kind;
    if( id.compare( 0, 4, "eoc:" ) == 0 ) {
        old_eoc_id = std::string_view( id ).substr( 4 );
        kind = "run";
    } else if( id.compare( 0, 9, "eoc_test:" ) == 0 ) {
        old_eoc_id = std::string_view( id ).substr( 9 );
        kind = "test";
    } else {
        return std::nullopt;
    }
    if( old_eoc_id.empty() ) {
        return std::nullopt;
    }
    const std::optional<HookTransitionResolution> resolution =
        caller.hook_registry->resolve_transition_target( old_eoc_id, kind );
    if( !resolution ) {
        return std::nullopt;
    }
    if( resolution->mode == HookTransitionResolution::Mode::legacy ) {
        const std::shared_ptr<runtime> provider = find_active_runtime( resolution->mod_id );
        if( !provider || !provider->world_is_ready || provider->callback_depth >= 32 ) {
            throw std::runtime_error( "runtime.call_eoc provider is unavailable for '" + id + "'" );
        }
        const auto handler = provider->handlers.find( resolution->handler_id );
        if( handler == provider->handlers.end() ) {
            throw std::runtime_error( "runtime.call_eoc references missing handler '" + id + "'" );
        }
        return invoke_eoc_provider(
                   caller, *provider, resolution->handler_id, handler->second.callback,
                   u_actor, npc_actor, caller_vars );
    }
    const ResolvedHook *const hook = caller.hook_registry->find_by_id( resolution->hook_id );
    if( hook == nullptr || !caller.lua ) {
        return std::nullopt;
    }
    sol::table params = caller.lua->create_table();
    if( u_actor != nullptr ) {
        params["actor"] = platform_creature_handle( caller, *u_actor );
    }
    if( npc_actor != nullptr ) {
        params["target"] = platform_creature_handle( caller, *npc_actor );
    }
    if( caller_vars ) {
        for( const auto &kv : *caller_vars ) {
            if( kv.first.get_type() != sol::type::string ) {
                continue;
            }
            const std::string key = kv.first.as<std::string>();
            if( !is_reserved_eoc_param_key( key ) ) {
                params[key] = kv.second;
            }
        }
    }
    if( kind == "test" ) {
        const std::vector<HookValue> out =
            caller.hook_registry->query_slot( hook->slot_id, caller, params );
        return !out.empty() && hook_value_to_eoc_bool( out[0], false );
    }
    if( hook->kind == HookKind::event ) {
        caller.hook_registry->emit_slot( hook->slot_id, caller, params );
        return true;
    }
    const std::vector<HookValue> out =
        caller.hook_registry->call_slot( hook->slot_id, caller, params );
    return out.empty() || hook_value_to_eoc_bool( out[0], true );
}

void install_call_eoc_api(
    sol::table &runtime_api,
    const std::weak_ptr<runtime> &weak )
{
    runtime_api.set_function( "call_eoc", [weak]( const std::string & id,
            const sol::optional<sol::table> &options ) -> bool {
        const std::shared_ptr<runtime> caller = weak.lock();
        if( !caller || !caller->world_is_ready || caller->callback_depth <= 0 ||
            find_active_runtime( caller->mod_id ) != caller )
        {
            throw std::runtime_error( "runtime.call_eoc requires a live runtime callback" );
        }
        Creature *const u_actor = resolve_optional_eoc_actor( *caller, options, "u" );
        Creature *const npc_actor = resolve_optional_eoc_actor( *caller, options, "npc" );
        std::optional<sol::table> caller_vars;
        if( options )
        {
            const sol::object vobj = options->raw_get<sol::object>( "vars" );
            if( vobj.valid() && vobj.get_type() != sol::type::nil ) {
                if( vobj.get_type() != sol::type::table ) {
                    throw std::invalid_argument( "runtime.call_eoc vars must be a table" );
                }
                caller_vars = vobj.as<sol::table>();
            }
        }
        if( const std::optional<bool> routed = try_dispatch_transition_call_eoc(
                *caller, id, u_actor, npc_actor, caller_vars ) )
        {
            return *routed;
        }
        for( auto entry = active_runtimes.rbegin(); entry != active_runtimes.rend(); ++entry )
        {
            const std::shared_ptr<runtime> provider = *entry;
            if( !provider ) {
                continue;
            }
            const auto handler = provider->handlers.find( id );
            if( handler == provider->handlers.end() ) {
                continue;
            }
            if( !provider->world_is_ready || provider->callback_depth >= 32 ) {
                throw std::runtime_error( "runtime.call_eoc provider is unavailable for '" + id + "'" );
            }
            return invoke_eoc_provider(
                       *caller, *provider, id, handler->second.callback,
                       u_actor, npc_actor, caller_vars );
        }
        throw std::runtime_error( "runtime.call_eoc references missing handler '" + id + "'" );
    } );
}

void install_recurring_and_event_apis(
    sol::table &runtime_api,
    const std::weak_ptr<runtime> &weak )
{
    runtime_api.set_function( "character_recurring", [weak](
                                  const std::string & effect_handler,
                                  const std::string & interval_handler ) {
        const std::shared_ptr<runtime> owner = weak.lock();
        if( !owner ) {
            throw std::runtime_error( "stale Platform runtime" );
        }
        if( effect_handler.empty() || interval_handler.empty() ) {
            throw std::runtime_error(
                "character recurring handler ids cannot be empty" );
        }
        if( owner->handlers.count( effect_handler ) == 0 ) {
            throw std::runtime_error(
                "character recurring effect references missing handler '" +
                effect_handler + "'" );
        }
        if( owner->handlers.count( interval_handler ) == 0 ) {
            throw std::runtime_error(
                "character recurring interval references missing handler '" +
                interval_handler + "'" );
        }
        if( owner->character_recurring_handlers.size() >=
            maximum_character_recurring_handlers_per_mod ) {
            throw std::runtime_error(
                "character recurring handler registration limit reached" );
        }
        if( std::any_of(
                owner->character_recurring_handlers.begin(),
                owner->character_recurring_handlers.end(),
                [&effect_handler]( const runtime::character_recurring_registration & entry ) {
            return entry.effect_handler == effect_handler;
        } ) ) {
            throw std::runtime_error(
                "duplicate character recurring effect handler '" +
                effect_handler + "'" );
        }
        const std::string identity = owner->mod_id + '\0' + effect_handler +
                                     '\0' + interval_handler;
        runtime::character_recurring_registration registration;
        registration.effect_handler = effect_handler;
        registration.interval_handler = interval_handler;
        registration.due_variable = "__ccb_recurring_" +
                                    std::to_string( runtime_hash( identity ) );
        if( std::any_of(
                owner->character_recurring_handlers.begin(),
                owner->character_recurring_handlers.end(),
                [&registration]( const runtime::character_recurring_registration & entry ) {
            return entry.due_variable == registration.due_variable;
        } ) ) {
            throw std::runtime_error(
                "character recurring state-key collision" );
        }
        owner->character_recurring_handlers.push_back(
            std::move( registration ) );
    } );
    runtime_api.set_function( "on", [weak]( const std::string & event_name,
                                            const sol::object & handler_or_fn ) {
        const std::shared_ptr<runtime> owner = weak.lock();
        if( !owner ) {
            throw std::runtime_error( "stale Platform runtime" );
        }
        if( event_name.empty() ) {
            throw std::runtime_error( "event and handler ids cannot be empty" );
        }
        const bool lifecycle = event_name == "world_ready" || event_name == "before_save" ||
                               event_name == "after_save" || event_name == "shutdown" ||
                               event_name == "character_ready" || event_name == "character_conditions_changed" ||
                               event_name == "avatar_death" || event_name == "hooks_frozen";
        if( !lifecycle && ( event_name.size() <= 5 || event_name.compare( 0, 5, "game:" ) != 0 ) ) {
            throw std::runtime_error( "event must be a lifecycle name or game:<event>" );
        }
        if( !lifecycle && !platform_event_contract_exists(
                std::string_view( event_name ).substr( 5 ) ) ) {
            throw std::runtime_error( "unknown native event '" + event_name + "'" );
        }
        std::string handler_id;
        if( handler_or_fn.get_type() == sol::type::string ) {
            handler_id = handler_or_fn.as<std::string>();
            if( handler_id.empty() ) {
                throw std::runtime_error( "event and handler ids cannot be empty" );
            }
        } else if( handler_or_fn.get_type() == sol::type::function ) {
            std::size_t suffix = owner->handlers.size() + 1;
            do {
                handler_id = "__ccb_on_" + event_name + "_" + std::to_string( suffix++ );
            } while( owner->handlers.count( handler_id ) != 0 );
            handler_definition def;
            def.payload_version = 1;
            def.callback = handler_or_fn.as<sol::protected_function>();
            owner->handlers.emplace( handler_id, std::move( def ) );
        } else {
            throw std::runtime_error( "event handler must be a registered handler id or function" );
        }
        std::vector<std::string> &subscriptions = owner->subscriptions[event_name];
        if( std::find( subscriptions.begin(), subscriptions.end(), handler_id ) !=
            subscriptions.end() ) {
            throw std::runtime_error( "duplicate event subscription '" + event_name +
                                      "' for handler '" + handler_id + "'" );
        }
        subscriptions.push_back( handler_id );
    } );
}

void install_migration_hook_dialogue_apis(
    sol::table &runtime_api,
    const std::weak_ptr<runtime> &weak )
{
    runtime_api.set_function( "migrate_task_payload", [weak](
                                  const std::string & handler_id, const std::int64_t from_version,
                                  const std::int64_t to_version, const sol::object & callback ) {
        const std::shared_ptr<runtime> owner = weak.lock();
        if( !owner ) {
            throw std::runtime_error( "stale Platform runtime" );
        }
        if( handler_id.empty() || handler_id.find( '#' ) != std::string::npos ) {
            throw std::runtime_error(
                "task migration handler id must be non-empty and cannot contain '#'" );
        }
        if( from_version <= 0 || to_version <= 0 ||
            from_version > std::numeric_limits<int>::max() ||
            to_version > std::numeric_limits<int>::max() ||
            from_version == to_version ) {
            throw std::runtime_error( "task migration versions are outside the native range" );
        }
        if( callback.get_type() != sol::type::function ) {
            throw std::runtime_error( "task migration callback must be a Lua function" );
        }
        std::map<int, task_payload_migration> &migrations =
            owner->task_migrations[handler_id];
        const int source = static_cast<int>( from_version );
        if( !migrations.emplace( source, task_payload_migration{
            static_cast<int>( to_version ), callback.as<sol::protected_function>()
        } ).second ) {
            throw std::runtime_error(
                "duplicate task payload migration for handler '" + handler_id +
                "' from version " + std::to_string( from_version ) );
        }
    } );
    runtime_api.set_function( "hook", [weak]( const std::string & hook_name,
            const std::string & handler_id,
            const sol::optional<sol::table> &options ) {
        const std::shared_ptr<runtime> owner = weak.lock();
        if( !owner ) {
            throw std::runtime_error( "stale Platform runtime" );
        }
        if( hook_name.empty() || !cata::lua_platform::native_hook_contract_exists( hook_name ) ) {
            throw std::runtime_error( "unknown native hook '" + hook_name + "'" );
        }
        if( handler_id.empty() ) {
            throw std::runtime_error( "native hook handler id cannot be empty" );
        }
        int priority = 0;
        if( options ) {
            for( const auto &entry : *options ) {
                if( !entry.first.is<std::string>() || entry.first.as<std::string>() != "priority" ||
                    !entry.second.is<lua_Integer>() ) {
                    throw std::runtime_error( "native hook options accept only an integer priority" );
                }
                const lua_Integer requested = entry.second.as<lua_Integer>();
                if( requested < std::numeric_limits<int>::min() ||
                    requested > std::numeric_limits<int>::max() ) {
                    throw std::runtime_error( "native hook priority must fit the native signed integer range" );
                }
                priority = static_cast<int>( requested );
            }
        }
        std::vector<runtime::hook_subscription> &handlers = owner->hooks[hook_name];
        if( std::any_of( handlers.begin(), handlers.end(), [&]( const auto & entry ) {
            return entry.handler_id == handler_id;
        } ) ) {
            throw std::runtime_error( "duplicate native hook subscription '" + hook_name +
                                      "' for handler '" + handler_id + "'" );
        }
        handlers.push_back( { handler_id, priority } );
    } );
    runtime_api.set_function( "dialogue_topic", [weak]( const std::string & topic_id,
            const std::string & handler_id ) {
        const std::shared_ptr<runtime> owner = weak.lock();
        if( !owner ) {
            throw std::runtime_error( "stale Platform runtime" );
        }
        if( topic_id.empty() || topic_id.size() > 256 ||
            topic_id.find( '\0' ) != std::string::npos ) {
            throw std::runtime_error( "dialogue topic id must contain 1 to 256 non-NUL bytes" );
        }
        if( handler_id.empty() ) {
            throw std::runtime_error( "dialogue topic handler id cannot be empty" );
        }
        if( owner->declarative_dialogue_topics.count( topic_id ) != 0 ) {
            throw std::runtime_error(
                "dialogue topic conflicts with ccb.dialogue.register_topic '" +
                topic_id + "'" );
        }
        if( owner->dialogue_topics.size() >= maximum_platform_dialogue_topics ) {
            throw std::runtime_error( "dialogue topic registration limit reached" );
        }
        if( !owner->dialogue_topics.emplace( topic_id, handler_id ).second ) {
            throw std::runtime_error( "duplicate dialogue topic '" + topic_id + "'" );
        }
    } );
}

} // namespace

void install_runtime_callback_api(
    const std::shared_ptr<runtime> &value, sol::state &lua, sol::table &ccb )
{
    const std::weak_ptr<runtime> weak = value;
    sol::table runtime_api = lua.create_table();
    install_handler_and_number_call_apis( runtime_api, weak );
    install_actor_call_apis( runtime_api, weak );
    install_call_eoc_api( runtime_api, weak );
    install_recurring_and_event_apis( runtime_api, weak );
    install_migration_hook_dialogue_apis( runtime_api, weak );
    install_hook_registry_api( value, lua, ccb, runtime_api );
    ccb["runtime"] = std::move( runtime_api );
}

} // namespace cata::lua_platform::detail

#endif // CATA_ENABLE_LUA_PLATFORM
