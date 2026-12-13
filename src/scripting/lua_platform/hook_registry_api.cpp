#include "scripting/lua_platform/hook_registry_api.h"

#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM

#include <algorithm>
#include <cstdint>
#include <map>
#include <memory>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "domains/systems/debug.h"
#include "scripting/lua_platform/hook_marshalling.h"
#include "scripting/lua_platform/hook_registry.h"
#include "scripting/lua_platform/lua_platform_handle.h"
#include "scripting/lua_platform/lua_platform_runtime_internal.h"
#include "scripting/lua_platform/rt_lifecycle/rt_lifecycle_internal.h"
#include "scripting/lua_platform/rt_lifecycle/task_migration.h"

namespace cata::lua_platform::detail
{

namespace
{

std::shared_ptr<runtime> require_hook_runtime(
    const std::weak_ptr<runtime> &weak, const std::string_view api_name )
{
    const std::shared_ptr<runtime> owner = weak.lock();
    if( !owner ) {
        throw std::runtime_error( std::string( api_name ) + ": stale Platform runtime" );
    }
    if( !owner->hook_registry ) {
        owner->hook_registry = std::make_shared<HookRegistry>();
    }
    return owner;
}

std::vector<std::string> read_caller_chain(
    const sol::optional<sol::object> &arg, const std::string_view api_name )
{
    std::vector<std::string> out;
    if( !arg || !arg->valid() || arg->get_type() == sol::type::nil ||
        arg->get_type() == sol::type::none ) {
        return out;
    }
    if( arg->get_type() != sol::type::table ) {
        throw std::invalid_argument( std::string( api_name ) + ": caller_chain must be a table" );
    }
    const sol::table tbl = arg->as<sol::table>();
    const std::size_t n = tbl.size();
    out.reserve( n );
    for( std::size_t i = 1; i <= n; ++i ) {
        const sol::object elem = tbl.raw_get<sol::object>( i );
        if( elem.get_type() != sol::type::string ) {
            throw std::invalid_argument(
                std::string( api_name ) + ": caller_chain entries must be strings" );
        }
        out.push_back( elem.as<std::string>() );
    }
    return out;
}

std::map<std::string, HookValue> read_params_schema(
    const sol::table &spec, const std::string &hook_id, runtime &owner )
{
    const sol::object params_obj = spec.raw_get<sol::object>( "params" );
    if( !params_obj.valid() || params_obj.get_type() != sol::type::table ) {
        throw std::invalid_argument(
            "hook.define for '" + hook_id + "' requires a 'params' schema table" );
    }
    std::map<std::string, HookValue> params;
    for( const auto &kv : params_obj.as<sol::table>() ) {
        if( kv.first.get_type() != sol::type::string ) {
            throw std::invalid_argument(
                "hook.define for '" + hook_id + "' params keys must be strings" );
        }
        params.emplace(
            kv.first.as<std::string>(),
            marshal_from_lua( kv.second, &owner, "hook.define params" ) );
    }
    return params;
}

sol::protected_function read_optional_fn(
    const sol::table &tbl, const char *field, const std::string &hook_id )
{
    const sol::object obj = tbl.raw_get<sol::object>( field );
    if( !obj.valid() || obj.get_type() == sol::type::nil ||
        obj.get_type() == sol::type::none ) {
        return sol::protected_function{};
    }
    if( obj.get_type() != sol::type::function ) {
        throw std::invalid_argument(
            "hook field '" + std::string( field ) + "' for '" + hook_id + "' must be a function" );
    }
    return obj.as<sol::protected_function>();
}

std::size_t resolve_slot_arg(
    const HookRegistry &reg, const std::string &hook_id, const std::string_view api_name )
{
    const std::optional<std::size_t> slot = reg.slot_of( hook_id );
    if( !slot ) {
        throw std::invalid_argument(
            std::string( api_name ) + ": unknown hook '" + hook_id + "'" );
    }
    return *slot;
}

std::int64_t schedule_hook_task_impl(
    const std::weak_ptr<runtime> &weak,
    const std::int64_t turns,
    const std::string &hook_id,
    const sol::optional<sol::object> &args_opt,
    const sol::optional<sol::table> &opts_opt )
{
    const std::shared_ptr<runtime> owner = require_hook_runtime( weak, "hooks.schedule" );
    if( !HookRegistry::is_valid_hook_id( hook_id ) ) {
        throw std::invalid_argument( "hooks.schedule: invalid hook id '" + hook_id + "'" );
    }
    if( owner->hook_registry->is_frozen() &&
        owner->hook_registry->find_by_id( hook_id ) == nullptr ) {
        throw std::invalid_argument( "hooks.schedule: unknown hook '" + hook_id + "'" );
    }
    sol::table payload = owner->lua->create_table();
    payload["hook_id"] = hook_id;
    if( args_opt && args_opt->valid() && args_opt->get_type() != sol::type::nil ) {
        if( args_opt->get_type() != sol::type::table ) {
            throw std::invalid_argument( "hooks.schedule args must be a table or nil" );
        }
        payload["args"] = *args_opt;
    } else {
        payload["args"] = owner->lua->create_table();
    }

    std::int64_t interval_turns = 0;
    sol::optional<std::string> scope;
    sol::optional<game_handle> actor;
    sol::optional<sol::table> participants;
    if( opts_opt ) {
        const sol::table &opts = *opts_opt;
        if( const auto iv = opts.raw_get<sol::optional<std::int64_t>>( "interval_turns" ) ) {
            interval_turns = *iv;
        }
        scope = opts.raw_get<sol::optional<std::string>>( "scope" );
        actor = opts.raw_get<sol::optional<game_handle>>( "actor" );
        participants = opts.raw_get<sol::optional<sol::table>>( "participants" );
    }
    if( !scope ) {
        scope = actor.has_value() ? std::string( "character" ) : std::string( "world" );
    }
    return rt_lifecycle_detail::schedule_persistent_task_for_runtime(
               weak, turns, interval_turns, "__ccb_hook_task", payload,
               std::int64_t( 1 ), scope, actor, participants, "hooks.schedule" );
}

void register_character_recurring_hook_impl(
    const std::weak_ptr<runtime> &weak, const sol::table &opts )
{
    const std::shared_ptr<runtime> owner =
        require_hook_runtime( weak, "hooks.every(character)" );
    if( owner->character_recurring_handlers.size() >= maximum_character_recurring_handlers_per_mod ) {
        throw std::runtime_error( "maximum character recurring handlers per Mod reached" );
    }
    const sol::optional<std::string> hook_id_opt =
        opts.raw_get<sol::optional<std::string>>( "hook_id" );
    if( !hook_id_opt || !HookRegistry::is_valid_hook_id( *hook_id_opt ) ) {
        throw std::invalid_argument( "register_character_recurring requires a valid hook_id" );
    }
    runtime::character_recurring_registration reg;
    reg.hook_id = *hook_id_opt;

    const sol::object interval_obj = opts.raw_get<sol::object>( "interval" );
    if( interval_obj.get_type() == sol::type::number ) {
        const std::int64_t iv = interval_obj.as<std::int64_t>();
        if( iv < 1 || iv > maximum_character_recurrence_turns ) {
            throw std::invalid_argument(
                "register_character_recurring interval must be 1.." +
                std::to_string( maximum_character_recurrence_turns ) );
        }
        reg.fixed_interval = iv;
    } else if( interval_obj.get_type() == sol::type::function ) {
        reg.interval_fn = interval_obj.as<sol::protected_function>();
    } else {
        throw std::invalid_argument(
            "register_character_recurring requires numeric or function 'interval'" );
    }

    if( const auto deact_key = opts.raw_get<sol::optional<std::string>>( "deact_key" ) ) {
        reg.deact_key = *deact_key;
    }
    const sol::optional<std::string> legacy_due =
        opts.raw_get<sol::optional<std::string>>( "legacy_due_key" );
    reg.due_variable = ( legacy_due && !legacy_due->empty() ) ?
                       *legacy_due :
                       ( "__ccb_recurring_" + std::to_string( runtime_hash( reg.hook_id ) ) );
    reg.avatar_only = opts.raw_get<sol::optional<bool>>( "avatar_only" ).value_or( true );
    if( std::any_of( owner->character_recurring_handlers.begin(),
                     owner->character_recurring_handlers.end(),
                     [&reg]( const runtime::character_recurring_registration & entry ) {
        return entry.due_variable == reg.due_variable;
    } ) ) {
        throw std::runtime_error( "character recurring state-key collision" );
    }
    owner->character_recurring_handlers.push_back( std::move( reg ) );
}

void install_registration_primitives(
    sol::table &native, const std::weak_ptr<runtime> &weak )
{
    native.set_function( "register_define", [weak]( const sol::table & spec ) {
        const std::shared_ptr<runtime> owner = require_hook_runtime( weak, "hooks.define" );
        const sol::optional<std::string> id_opt = spec.raw_get<sol::optional<std::string>>( "id" );
        const sol::optional<std::string> kind_opt = spec.raw_get<sol::optional<std::string>>( "kind" );
        if( !id_opt || id_opt->empty() ) {
            throw std::invalid_argument( "hook.define requires a non-empty 'id'" );
        }
        if( !kind_opt ) {
            throw std::invalid_argument(
                "hook.define for '" + *id_opt + "' requires 'kind' ('action'|'query'|'event')" );
        }
        HookDefineSpec def;
        def.id = *id_opt;
        def.kind = HookRegistry::parse_hook_kind( *kind_opt );
        def.params = read_params_schema( spec, def.id, *owner );
        def.when_fn = read_optional_fn( spec, "when", def.id );
        def.run_fn = read_optional_fn( spec, "run", def.id );
        owner->hook_registry->register_define( owner, std::move( def ) );
    } );
    native.set_function( "register_override", [weak]( const std::string & id,
            const sol::table & spec ) {
        const std::shared_ptr<runtime> owner = require_hook_runtime( weak, "hooks.override" );
        HookOverrideSpec ov;
        ov.id = id;
        ov.when_fn = read_optional_fn( spec, "when", id );
        ov.run_fn = read_optional_fn( spec, "run", id );
        owner->hook_registry->register_override( owner, std::move( ov ) );
    } );
    native.set_function( "register_wrap", [weak]( const std::string & id,
            const sol::protected_function & fn ) {
        const std::shared_ptr<runtime> owner = require_hook_runtime( weak, "hooks.wrap" );
        HookWrapSpec wr;
        wr.id = id;
        wr.wrap_fn = fn;
        owner->hook_registry->register_wrap( owner, std::move( wr ) );
    } );
    native.set_function( "register_on", [weak]( const std::string & id,
            const sol::protected_function & fn ) {
        const std::shared_ptr<runtime> owner = require_hook_runtime( weak, "hooks.on" );
        HookOnSpec ls;
        ls.id = id;
        ls.listener_fn = fn;
        owner->hook_registry->register_on( owner, std::move( ls ) );
    } );
    native.set_function( "is_frozen", [weak]() {
        const std::shared_ptr<runtime> owner = require_hook_runtime( weak, "hooks.is_frozen" );
        return owner->hook_registry->is_frozen();
    } );
    native.set_function( "is_dev_mode", []() {
        return hook_dev_checks_enabled();
    } );
    native.set_function( "normalize_prefix", []( const std::string & mod_id ) {
        return HookRegistry::normalize_prefix( mod_id );
    } );
    native.set_function( "slot_of", [weak]( sol::this_state s, const std::string & id ) -> sol::object {
        const std::shared_ptr<runtime> owner = require_hook_runtime( weak, "hooks.slot_of" );
        const std::optional<std::size_t> slot = owner->hook_registry->slot_of( id );
        return slot ? sol::make_object( s, static_cast<std::int64_t>( *slot ) )
               : sol::make_object( s, sol::lua_nil );
    } );
    native.set_function( "max_depth", []() {
        return static_cast<std::int64_t>( max_hook_depth );
    } );
}

void install_dispatch_primitives(
    sol::table &native, const std::weak_ptr<runtime> &weak )
{
    native.set_function( "call_slot", [weak]( sol::this_state s, const std::size_t slot_id,
            const sol::object & params,
            const sol::optional<sol::object> &chain ) -> sol::variadic_results {
        const std::shared_ptr<runtime> owner = require_hook_runtime( weak, "hooks.call" );
        const std::vector<HookValue> res = owner->hook_registry->call_slot(
                                               slot_id, *owner, params, read_caller_chain( chain, "hooks.call" ) );
        return unmarshal_variadic_results( s, res, *owner );
    } );
    native.set_function( "call_by_id", [weak]( sol::this_state s, const std::string & id,
            const sol::object & params,
            const sol::optional<sol::object> &chain ) -> sol::variadic_results {
        const std::shared_ptr<runtime> owner = require_hook_runtime( weak, "hooks.call" );
        const std::size_t slot = resolve_slot_arg( *owner->hook_registry, id, "hooks.call" );
        const std::vector<HookValue> res = owner->hook_registry->call_slot(
                                               slot, *owner, params, read_caller_chain( chain, "hooks.call" ) );
        return unmarshal_variadic_results( s, res, *owner );
    } );
    native.set_function( "query_slot", [weak]( sol::this_state s, const std::size_t slot_id,
            const sol::object & params,
            const sol::optional<sol::object> &chain ) -> sol::variadic_results {
        const std::shared_ptr<runtime> owner = require_hook_runtime( weak, "hooks.query" );
        const std::vector<HookValue> res = owner->hook_registry->query_slot(
                                               slot_id, *owner, params, read_caller_chain( chain, "hooks.query" ) );
        return unmarshal_variadic_results( s, res, *owner );
    } );
    native.set_function( "query_by_id", [weak]( sol::this_state s, const std::string & id,
            const sol::object & params,
            const sol::optional<sol::object> &chain ) -> sol::variadic_results {
        const std::shared_ptr<runtime> owner = require_hook_runtime( weak, "hooks.query" );
        const std::size_t slot = resolve_slot_arg( *owner->hook_registry, id, "hooks.query" );
        const std::vector<HookValue> res = owner->hook_registry->query_slot(
                                               slot, *owner, params, read_caller_chain( chain, "hooks.query" ) );
        return unmarshal_variadic_results( s, res, *owner );
    } );
    native.set_function( "eval_when_slot", [weak]( const std::size_t slot_id,
            const sol::object & params,
            const sol::optional<sol::object> &chain ) {
        const std::shared_ptr<runtime> owner = require_hook_runtime( weak, "hooks.eval_when" );
        return owner->hook_registry->eval_when_slot(
                   slot_id, *owner, params, read_caller_chain( chain, "hooks.eval_when" ) );
    } );
    native.set_function( "eval_when_by_id", [weak]( const std::string & id,
            const sol::object & params,
            const sol::optional<sol::object> &chain ) {
        const std::shared_ptr<runtime> owner = require_hook_runtime( weak, "hooks.eval_when" );
        const std::size_t slot = resolve_slot_arg( *owner->hook_registry, id, "hooks.eval_when" );
        return owner->hook_registry->eval_when_slot(
                   slot, *owner, params, read_caller_chain( chain, "hooks.eval_when" ) );
    } );
    native.set_function( "emit_slot", [weak]( const std::size_t slot_id,
            const sol::object & params,
            const sol::optional<sol::object> &chain ) {
        const std::shared_ptr<runtime> owner = require_hook_runtime( weak, "hooks.emit" );
        owner->hook_registry->emit_slot(
            slot_id, *owner, params, read_caller_chain( chain, "hooks.emit" ) );
    } );
    native.set_function( "emit_by_id", [weak]( const std::string & id,
            const sol::object & params,
            const sol::optional<sol::object> &chain ) {
        const std::shared_ptr<runtime> owner = require_hook_runtime( weak, "hooks.emit" );
        const std::size_t slot = resolve_slot_arg( *owner->hook_registry, id, "hooks.emit" );
        owner->hook_registry->emit_slot(
            slot, *owner, params, read_caller_chain( chain, "hooks.emit" ) );
    } );
}

// TODO(L2-6): delete once all mods migrate off legacy EOC bridges.
void install_transition_primitives(
    sol::table &native, sol::table &runtime_api, const std::weak_ptr<runtime> &weak )
{
    native.set_function( "register_transition_alias", [weak]( const std::string & old_eoc_id,
            const sol::table & spec ) {
        const std::shared_ptr<runtime> owner =
            require_hook_runtime( weak, "hooks.register_transition_alias" );
        HookTransitionAliasSpec alias;
        alias.old_eoc_id = old_eoc_id;
        const sol::optional<std::string> hook_id_opt =
            spec.raw_get<sol::optional<std::string>>( "hook_id" );
        if( !hook_id_opt || hook_id_opt->empty() ) {
            throw std::invalid_argument(
                "register_transition_alias for '" + old_eoc_id + "' requires 'hook_id'" );
        }
        alias.hook_id = *hook_id_opt;
        if( const auto qid = spec.raw_get<sol::optional<std::string>>( "query_hook_id" ) ) {
            alias.query_hook_id = *qid;
        }
        if( const auto mod_id = spec.raw_get<sol::optional<std::string>>( "migrating_mod_id" ) ) {
            alias.migrating_mod_id = *mod_id;
        }
        owner->hook_registry->register_transition_alias( owner, std::move( alias ) );
    } );

    native.set_function( "resolve_transition_target", [weak]( sol::this_state s,
            const std::string & old_eoc_id,
            const sol::optional<std::string> &kind_opt ) -> sol::object {
        const std::shared_ptr<runtime> owner =
            require_hook_runtime( weak, "hooks.resolve_transition_target" );
        const std::string kind = kind_opt.value_or( "run" );
        const std::optional<HookTransitionResolution> res =
            owner->hook_registry->resolve_transition_target( old_eoc_id, kind );
        if( !res )
        {
            return sol::make_object( s, sol::lua_nil );
        }
        sol::state_view lua_state( s );
        sol::table out = lua_state.create_table();
        out["load_index"] = static_cast<std::int64_t>( res->load_index );
        if( res->mode == HookTransitionResolution::Mode::hook )
        {
            out["mode"] = "hook";
            out["hook_id"] = res->hook_id;
            out["hook_kind"] = std::string( HookRegistry::hook_kind_name( res->hook_kind ) );
        } else
        {
            out["mode"] = "legacy";
            out["mod_id"] = res->mod_id;
            out["handler_id"] = res->handler_id;
        }
        return sol::make_object( s, std::move( out ) );
    } );

    runtime_api.set_function( "mod_load_index", []( sol::this_state s,
            const std::string & mod_id ) -> sol::object {
        const auto &runtimes = active_runtime_values();
        for( std::size_t idx = 0; idx < runtimes.size(); ++idx )
        {
            if( runtimes[idx] && runtimes[idx]->mod_id == mod_id ) {
                return sol::make_object( s, static_cast<std::int64_t>( idx ) );
            }
        }
        return sol::make_object( s, sol::lua_nil );
    } );

    runtime_api.set_function( "call_eoc_in_mod", [weak]( sol::this_state s,
            const std::string & mod_id, const std::string & handler_id,
            const sol::object & payload,
            const sol::optional<sol::object> &chain ) -> sol::variadic_results {
        const std::shared_ptr<runtime> owner =
            require_hook_runtime( weak, "runtime.call_eoc_in_mod" );
        const std::vector<HookValue> res = owner->hook_registry->call_eoc_in_mod(
                                               *owner, mod_id, handler_id, payload,
                                               read_caller_chain( chain, "runtime.call_eoc_in_mod" ) );
        return unmarshal_variadic_results( s, res, *owner );
    } );

    runtime_api.set_function( "schedule_eoc_in_mod", [weak](
                                  const std::string & mod_id, const std::int64_t turns,
                                  const std::string & handler_id,
                                  const sol::optional<sol::object> &payload ) {
        const std::shared_ptr<runtime> caller =
            require_hook_runtime( weak, "runtime.schedule_eoc_in_mod" );
        require_hook_purity( caller.get(), "runtime.schedule_eoc_in_mod" );
        const std::shared_ptr<runtime> target = find_active_runtime( mod_id );
        if( !target || !target->lua || !target->world_is_ready ) {
            throw std::runtime_error(
                "runtime.schedule_eoc_in_mod target mod '" + mod_id + "' is not ready" );
        }
        sol::optional<sol::table> target_payload;
        if( payload && payload->valid() && payload->get_type() != sol::type::nil ) {
            if( payload->get_type() != sol::type::table ) {
                throw std::invalid_argument(
                    "runtime.schedule_eoc_in_mod payload must be a table or nil" );
            }
            const HookValue hv = marshal_from_lua(
                                     *payload, caller.get(), "runtime.schedule_eoc_in_mod" );
            const sol::object obj = marshal_to_lua( *target->lua, hv, *target );
            if( obj.get_type() == sol::type::table ) {
                target_payload = obj.as<sol::table>();
            }
        }
        return rt_lifecycle_detail::schedule_persistent_task_for_runtime(
                   target, turns, 0, handler_id, target_payload,
                   std::nullopt, std::nullopt, std::nullopt, std::nullopt,
                   "runtime.schedule_eoc_in_mod" );
    } );
}

void install_purity_and_task_primitives(
    sol::table &native, sol::table &runtime_api, const std::weak_ptr<runtime> &weak )
{
    native.set_function( "with_purity", [weak]( const sol::protected_function & fn ) {
        const std::shared_ptr<runtime> owner = require_hook_runtime( weak, "hooks.with_purity" );
        owner->hook_registry->enter_purity_guard();
        struct PureExit {
            std::shared_ptr<HookRegistry> reg;
            ~PureExit() {
                reg->leave_purity_guard();
            }
        } exit_guard{ owner->hook_registry };
        const sol::protected_function_result res = fn();
        if( !res.valid() ) {
            const sol::error err = res;
            throw std::runtime_error( err.what() );
        }
        sol::variadic_results out;
        out.reserve( static_cast<std::size_t>( res.return_count() ) );
        for( int i = 0; i < res.return_count(); ++i ) {
            out.push_back( res[i].get<sol::object>() );
        }
        return out;
    } );
    native.set_function( "set_entry_depth_sink", [weak]( const sol::optional<sol::protected_function>
            &fn ) {
        const std::shared_ptr<runtime> owner = require_hook_runtime( weak, "hooks.set_entry_depth_sink" );
        owner->hook_registry->set_entry_depth_sink(
            owner->mod_id, fn.value_or( sol::protected_function{} ) );
    } );
    native.set_function( "throw_depth_error", [weak]( const sol::object & chain_arg,
            const sol::optional<std::string> &tail ) {
        const std::shared_ptr<runtime> owner = require_hook_runtime( weak, "hooks.throw_depth_error" );
        owner->hook_registry->throw_depth_error_for_caller(
            *owner, read_caller_chain( chain_arg, "hooks.throw_depth_error" ), tail.value_or( "" ) );
    } );
    native.set_function( "register_character_recurring", [weak]( const sol::table & opts ) {
        register_character_recurring_hook_impl( weak, opts );
    } );
    native.set_function( "schedule_hook_task", [weak]( const std::int64_t turns,
            const std::string & hook_id,
            const sol::optional<sol::object> &args,
            const sol::optional<sol::table> &opts ) {
        return schedule_hook_task_impl( weak, turns, hook_id, args, opts );
    } );

    runtime_api.set_function( "migrate_task_handler", [weak]( const std::string & old_owner,
            const std::string & old_handler,
            const sol::optional<sol::object> &fn_obj ) {
        const std::shared_ptr<runtime> owner =
            require_hook_runtime( weak, "runtime.migrate_task_handler" );
        if( old_owner.empty() || old_handler.empty() ) {
            throw std::invalid_argument(
                "runtime.migrate_task_handler requires non-empty old_owner and old_handler" );
        }
        HookTaskMigrationRule rule;
        rule.old_owner = old_owner;
        rule.old_handler = old_handler;
        rule.registrar = owner;
        if( fn_obj && fn_obj->valid() && fn_obj->get_type() != sol::type::nil &&
            !( fn_obj->get_type() == sol::type::boolean && !fn_obj->as<bool>() ) ) {
            if( fn_obj->get_type() != sol::type::function ) {
                throw std::invalid_argument(
                    "runtime.migrate_task_handler callback must be a function or nil" );
            }
            rule.has_callback = true;
            rule.callback = fn_obj->as<sol::protected_function>();
        }
        owner->hook_registry->register_task_migration( std::move( rule ) );
    } );
}

} // namespace

void install_hook_registry_api(
    const std::shared_ptr<runtime> &value, sol::state &lua,
    sol::table &ccb, sol::table &runtime_api )
{
    if( value ) {
        rt_lifecycle_detail::register_hook_task_handler( *value );
    }
    const std::weak_ptr<runtime> weak = value;
    sol::table native = lua.create_table();
    install_registration_primitives( native, weak );
    install_dispatch_primitives( native, weak );
    install_purity_and_task_primitives( native, runtime_api, weak );
    install_transition_primitives( native, runtime_api, weak );
    ccb["_hooks_native"] = std::move( native );
}

} // namespace cata::lua_platform::detail

#endif // CATA_ENABLE_LUA_PLATFORM
