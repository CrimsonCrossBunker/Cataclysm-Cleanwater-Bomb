#include "scripting/lua_platform/hook_cli.h"

#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM

#include <cstdint>
#include <memory>
#include <ostream>
#include <set>
#include <stdexcept>
#include <string>
#include <type_traits>
#include <variant>
#include <vector>

#include "domains/systems/json.h"
#include "scripting/lua_platform/hook_marshalling.h"
#include "scripting/lua_platform/hook_registry.h"
#include "scripting/lua_platform/lua_platform_runtime_internal.h"

namespace cata::lua_platform
{

namespace
{

void write_hook_value_json( JsonOut &json, const HookValue &value )
{
    std::visit( [&json]( const auto & entry ) {
        using T = std::decay_t<decltype( entry )>;
        if constexpr( std::is_same_v<T, std::monostate> ||
                      std::is_same_v<T, script_null_value> ) {
            json.write_null();
        } else if constexpr( std::is_same_v<T, bool> ||
                             std::is_same_v<T, std::int64_t> ||
                             std::is_same_v<T, double> ||
                             std::is_same_v<T, std::string> ) {
            json.write( entry );
        } else if constexpr( std::is_same_v<T, std::shared_ptr<const HookTable>> ) {
            json.start_object();
            if( entry ) {
                for( const auto &[k, v] : entry->entries ) {
                    const std::string key = std::holds_alternative<std::string>( k ) ?
                                            std::get<std::string>( k ) :
                                            std::to_string( std::get<std::int64_t>( k ) );
                    json.member( key );
                    write_hook_value_json( json, v );
                }
            }
            json.end_object();
        } else {
            json.write( "<native>" );
        }
    }, value );
}

bool hook_matches_filter(
    const ResolvedHook &hook, const std::set<std::string> &filters )
{
    if( filters.empty() ) {
        return true;
    }
    if( filters.count( hook.owner_mod_id ) != 0 ||
        filters.count( HookRegistry::normalize_prefix( hook.owner_mod_id ) ) != 0 ) {
        return true;
    }
    for( const HookProviderStep &step : hook.provider_chain ) {
        if( filters.count( step.mod_id ) != 0 ||
            filters.count( HookRegistry::normalize_prefix( step.mod_id ) ) != 0 ) {
            return true;
        }
    }
    return false;
}

void write_hooks_json(
    const HookRegistry &reg, const std::set<std::string> &filters, std::ostream &out )
{
    JsonOut json( out, true );
    json.start_object();
    json.member( "hooks" );
    json.start_array();
    for( const ResolvedHook &hook : reg.resolved_hooks() ) {
        if( !hook_matches_filter( hook, filters ) ) {
            continue;
        }
        json.start_object();
        json.member( "id", hook.id );
        json.member( "slot_id", static_cast<std::int64_t>( hook.slot_id ) );
        json.member( "kind", std::string( HookRegistry::hook_kind_name( hook.kind ) ) );
        json.member( "owner_mod_id", hook.owner_mod_id );
        json.member( "when_owner_mod_id", hook.when_owner_mod_id );
        json.member( "run_owner_mod_id", hook.run_owner_mod_id );
        const std::string &winner = !hook.run_owner_mod_id.empty() ?
                                    hook.run_owner_mod_id : hook.owner_mod_id;
        json.member( "winner", winner );
        json.member( "params" );
        json.start_object();
        for( const auto &[pk, pv] : hook.params ) {
            json.member( pk );
            write_hook_value_json( json, pv );
        }
        json.end_object();
        json.member( "provider_chain" );
        json.start_array();
        for( const HookProviderStep &step : hook.provider_chain ) {
            json.start_object();
            json.member( "kind", step.kind );
            json.member( "mod_id", step.mod_id );
            json.member( "has_when", step.has_when );
            json.member( "has_run", step.has_run );
            json.end_object();
        }
        json.end_array();
        json.member( "sibling_conflicts" );
        json.start_array();
        for( const HookConflictRecord &conflict : hook.sibling_conflicts ) {
            json.start_object();
            json.member( "mod_a", conflict.mod_a );
            json.member( "mod_b", conflict.mod_b );
            json.member( "winner", conflict.winner_mod_id );
            json.end_object();
        }
        json.end_array();
        json.end_object();
    }
    json.end_array();
    json.end_object();
    out << '\n';
}

void write_hooks_text(
    const HookRegistry &reg, const std::set<std::string> &filters, std::ostream &out )
{
    for( const ResolvedHook &hook : reg.resolved_hooks() ) {
        if( !hook_matches_filter( hook, filters ) ) {
            continue;
        }
        const std::string &winner = !hook.run_owner_mod_id.empty() ?
                                    hook.run_owner_mod_id : hook.owner_mod_id;
        out << hook.id << " [" << HookRegistry::hook_kind_name( hook.kind )
            << "] slot=" << hook.slot_id << " winner=" << winner << '\n';
        out << "  params:";
        if( hook.params.empty() ) {
            out << " (none)";
        } else {
            for( const auto &[pk, pv] : hook.params ) {
                static_cast<void>( pv );
                out << ' ' << pk;
            }
        }
        out << "\n  chain:";
        for( const HookProviderStep &step : hook.provider_chain ) {
            out << ' ' << step.kind << '(' << step.mod_id << ')';
        }
        if( !hook.sibling_conflicts.empty() ) {
            out << "\n  conflicts:";
            for( const HookConflictRecord &conflict : hook.sibling_conflicts ) {
                out << ' ' << conflict.mod_a << " vs " << conflict.mod_b
                    << " (winner=" << conflict.winner_mod_id << ')';
            }
        }
        out << '\n';
    }
}

} // namespace

bool execute_list_hooks_cli(
    const std::vector<std::string> &filter_mods,
    const bool json_output, std::ostream &out, std::string &error )
{
    try {
        const auto &runtimes = detail::active_runtime_values();
        const std::shared_ptr<HookRegistry> registry =
            ensure_session_hook_registry( runtimes, nullptr );
        registry->freeze( runtimes );
        const std::set<std::string> filters( filter_mods.begin(), filter_mods.end() );
        if( json_output ) {
            write_hooks_json( *registry, filters, out );
        } else {
            write_hooks_text( *registry, filters, out );
        }
        error.clear();
        return true;
    } catch( const std::exception &err ) {
        error = err.what();
        return false;
    }
}

std::size_t write_active_hooks_text( std::ostream &out )
{
    const std::shared_ptr<HookRegistry> registry = active_hook_registry();
    if( !registry || !registry->is_frozen() ) {
        out << "# No active frozen Lua HookRegistry.\n";
        return 0;
    }
    write_hooks_text( *registry, {}, out );
    return registry->resolved_hooks().size();
}

} // namespace cata::lua_platform

#endif // CATA_ENABLE_LUA_PLATFORM
