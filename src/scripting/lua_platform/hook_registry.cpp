#include "scripting/lua_platform/hook_registry.h"

#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <map>
#include <stdexcept>
#include <utility>

#include "domains/systems/cached_options.h"
#include "domains/systems/debug.h"
#include "scripting/lua_platform/lua_platform_runtime_internal.h"
#include "sim/world/world_runtime.h"

namespace cata::lua_platform
{

namespace
{

bool is_hook_ident_char( const char ch ) noexcept
{
    return ( ch >= 'a' && ch <= 'z' ) || ( ch >= '0' && ch <= '9' ) || ch == '_';
}

bool is_valid_ident_segment( std::string_view seg ) noexcept
{
    return !seg.empty() && std::all_of( seg.begin(), seg.end(), is_hook_ident_char );
}

std::string lowercase_ascii( std::string_view input )
{
    std::string out;
    out.reserve( input.size() );
    for( const char ch : input ) {
        out.push_back( static_cast<char>( std::tolower( static_cast<unsigned char>( ch ) ) ) );
    }
    return out;
}

std::optional<std::size_t> find_runtime_load_index(
    const std::vector<std::shared_ptr<runtime>> &runtimes,
    const std::string_view mod_id )
{
    if( mod_id.empty() ) {
        return std::nullopt;
    }
    for( std::size_t idx = 0; idx < runtimes.size(); ++idx ) {
        if( runtimes[idx] && runtimes[idx]->mod_id == mod_id ) {
            return idx;
        }
    }
    return std::nullopt;
}

void extend_max_index(
    std::optional<std::size_t> &best, const std::optional<std::size_t> &candidate )
{
    if( candidate && ( !best || *candidate > *best ) ) {
        best = *candidate;
    }
}

} // namespace

std::string HookRegistry::normalize_prefix( std::string_view mod_id )
{
    const std::string lower = lowercase_ascii( mod_id );
    if( lower == "ccb" ) {
        return "dda";
    }
    if( lower == "mindovermatter" ) {
        return "mom";
    }
    if( lower == "xedra_evolved" ) {
        return "xedra";
    }
    if( lower == "isolation_protocol" ) {
        return "isolation_protocol";
    }
    if( lower == "desertpack" ) {
        return "desert_region";
    }
    if( lower == "perk_melee_system" ) {
        return "perk_melee";
    }
    if( lower == "xedra_evolved_innawoods" ) {
        return "xedrawood";
    }
    return lower;
}

bool HookRegistry::is_valid_hook_id( std::string_view hook_id )
{
    const std::size_t colon = hook_id.find( ':' );
    if( colon == std::string_view::npos || colon == 0 ) {
        return false;
    }
    if( hook_id.find( ':', colon + 1 ) != std::string_view::npos ) {
        return false;
    }
    if( !is_valid_ident_segment( hook_id.substr( 0, colon ) ) ) {
        return false;
    }
    std::string_view rest = hook_id.substr( colon + 1 );
    std::size_t segment_count = 0;
    while( !rest.empty() ) {
        const std::size_t dot = rest.find( '.' );
        if( dot == std::string_view::npos ) {
            if( !is_valid_ident_segment( rest ) ) {
                return false;
            }
            ++segment_count;
            break;
        }
        if( !is_valid_ident_segment( rest.substr( 0, dot ) ) ) {
            return false;
        }
        ++segment_count;
        rest.remove_prefix( dot + 1 );
        if( rest.empty() ) {
            return false;
        }
    }
    return segment_count >= 2;
}

std::string_view HookRegistry::hook_kind_name( const HookKind kind )
{
    switch( kind ) {
        case HookKind::action:
            return "action";
        case HookKind::query:
            return "query";
        case HookKind::event:
            return "event";
    }
    return "action";
}

HookKind HookRegistry::parse_hook_kind( std::string_view name )
{
    if( name == "action" ) {
        return HookKind::action;
    }
    if( name == "query" ) {
        return HookKind::query;
    }
    if( name == "event" ) {
        return HookKind::event;
    }
    throw std::invalid_argument(
        "hook kind must be 'action', 'query', or 'event', got '" + std::string( name ) + "'" );
}

void HookRegistry::register_define(
    const std::shared_ptr<runtime> &owner, HookDefineSpec spec )
{
    if( frozen_ ) {
        throw std::runtime_error( "cannot define hook '" + spec.id + "' after hooks_frozen" );
    }
    if( !owner ) {
        throw std::runtime_error( "cannot define hook without an active runtime" );
    }
    if( !is_valid_hook_id( spec.id ) ) {
        throw std::invalid_argument(
            "invalid hook id '" + spec.id + "' (must match ^[a-z0-9_]+:[a-z0-9_]+(\\.[a-z0-9_]+)+$)" );
    }
    const std::string expected_prefix = normalize_prefix( owner->mod_id );
    const std::string_view actual_prefix =
        std::string_view( spec.id ).substr( 0, spec.id.find( ':' ) );
    if( actual_prefix != expected_prefix ) {
        throw std::invalid_argument(
            "hook '" + spec.id + "' prefix '" + std::string( actual_prefix ) +
            "' does not match defining mod prefix '" + expected_prefix + "'" );
    }
    if( spec.kind != HookKind::event && !spec.run_fn.valid() ) {
        throw std::invalid_argument( "hook.define for '" + spec.id + "' requires a 'run' function" );
    }
    if( spec.kind == HookKind::event && spec.when_fn.valid() ) {
        throw std::invalid_argument(
            "event hook '" + spec.id + "' cannot declare a 'when' predicate" );
    }
    spec.owner_mod_id = owner->mod_id;
    spec.owner = owner;
    spec.reg_order = next_reg_order_++;

    const auto existing = defines_.find( spec.id );
    if( existing != defines_.end() ) {
        if( existing->second.owner_mod_id == spec.owner_mod_id ) {
            throw std::invalid_argument(
                "duplicate hook definition '" + spec.id + "' in mod '" + spec.owner_mod_id + "'" );
        }
        for( const HookDefineSpec &extra : extra_defines_ ) {
            if( extra.id == spec.id && extra.owner_mod_id == spec.owner_mod_id ) {
                throw std::invalid_argument(
                    "duplicate hook definition '" + spec.id + "' in mod '" + spec.owner_mod_id + "'" );
            }
        }
        extra_defines_.push_back( std::move( spec ) );
        return;
    }
    defines_.emplace( spec.id, std::move( spec ) );
}

void HookRegistry::register_override(
    const std::shared_ptr<runtime> &owner, HookOverrideSpec spec )
{
    if( frozen_ ) {
        throw std::runtime_error( "cannot override hook '" + spec.id + "' after hooks_frozen" );
    }
    if( !owner ) {
        throw std::runtime_error( "cannot override hook without an active runtime" );
    }
    if( !is_valid_hook_id( spec.id ) ) {
        throw std::invalid_argument( "invalid hook id '" + spec.id + "'" );
    }
    if( !spec.when_fn.valid() && !spec.run_fn.valid() ) {
        throw std::invalid_argument(
            "hook.override for '" + spec.id + "' requires 'when', 'run', or both" );
    }
    spec.provider_mod_id = owner->mod_id;
    spec.owner = owner;
    spec.reg_order = next_reg_order_++;
    overrides_.push_back( std::move( spec ) );
}

void HookRegistry::register_wrap(
    const std::shared_ptr<runtime> &owner, HookWrapSpec spec )
{
    if( frozen_ ) {
        throw std::runtime_error( "cannot wrap hook '" + spec.id + "' after hooks_frozen" );
    }
    if( !owner ) {
        throw std::runtime_error( "cannot wrap hook without an active runtime" );
    }
    if( !is_valid_hook_id( spec.id ) ) {
        throw std::invalid_argument( "invalid hook id '" + spec.id + "'" );
    }
    if( !spec.wrap_fn.valid() ) {
        throw std::invalid_argument( "hook.wrap for '" + spec.id + "' requires a wrapper function" );
    }
    spec.provider_mod_id = owner->mod_id;
    spec.owner = owner;
    spec.reg_order = next_reg_order_++;
    wraps_.push_back( std::move( spec ) );
}

void HookRegistry::register_on(
    const std::shared_ptr<runtime> &owner, HookOnSpec spec )
{
    if( frozen_ ) {
        throw std::runtime_error(
            "cannot subscribe to event hook '" + spec.id + "' after hooks_frozen" );
    }
    if( !owner ) {
        throw std::runtime_error( "cannot subscribe to event hook without an active runtime" );
    }
    if( !is_valid_hook_id( spec.id ) ) {
        throw std::invalid_argument( "invalid hook id '" + spec.id + "'" );
    }
    if( !spec.listener_fn.valid() ) {
        throw std::invalid_argument( "hook.on for '" + spec.id + "' requires a listener function" );
    }
    spec.provider_mod_id = owner->mod_id;
    spec.owner = owner;
    spec.reg_order = next_reg_order_++;
    listeners_.push_back( std::move( spec ) );
}

void HookRegistry::register_task_migration( HookTaskMigrationRule rule )
{
    for( HookTaskMigrationRule &existing : task_migrations_ ) {
        if( existing.old_owner == rule.old_owner &&
            existing.old_handler == rule.old_handler ) {
            existing = std::move( rule );
            return;
        }
    }
    task_migrations_.push_back( std::move( rule ) );
}

const HookTaskMigrationRule *HookRegistry::find_task_migration(
    const std::string_view old_owner, const std::string_view old_handler ) const
{
    for( const HookTaskMigrationRule &rule : task_migrations_ ) {
        if( rule.old_owner == old_owner && rule.old_handler == old_handler ) {
            return &rule;
        }
    }
    for( const HookTaskMigrationRule &rule : task_migrations_ ) {
        if( rule.old_owner == "*" && rule.old_handler == old_handler ) {
            return &rule;
        }
    }
    return nullptr;
}

void HookRegistry::register_transition_alias(
    const std::shared_ptr<runtime> &owner, HookTransitionAliasSpec spec )
{
    if( frozen_ ) {
        throw std::runtime_error(
            "cannot register transition alias '" + spec.old_eoc_id + "' after hooks_frozen" );
    }
    if( spec.old_eoc_id.empty() ) {
        throw std::invalid_argument( "transition alias requires non-empty old_eoc_id" );
    }
    if( !is_valid_hook_id( spec.hook_id ) ) {
        throw std::invalid_argument(
            "transition alias for '" + spec.old_eoc_id +
            "' has invalid hook_id '" + spec.hook_id + "'" );
    }
    if( !spec.query_hook_id.empty() && !is_valid_hook_id( spec.query_hook_id ) ) {
        throw std::invalid_argument(
            "transition alias for '" + spec.old_eoc_id +
            "' has invalid query_hook_id '" + spec.query_hook_id + "'" );
    }
    if( spec.migrating_mod_id.empty() && owner ) {
        spec.migrating_mod_id = owner->mod_id;
    }
    const auto &runtimes = detail::active_runtime_values();
    if( const auto idx = find_runtime_load_index( runtimes, spec.migrating_mod_id ) ) {
        spec.load_index = *idx;
    } else if( owner ) {
        spec.load_index = owner->mod_load_index;
    }
    transition_aliases_.insert_or_assign( spec.old_eoc_id, std::move( spec ) );
}

std::optional<HookTransitionResolution> HookRegistry::resolve_transition_target(
    const std::string_view old_eoc_id, const std::string_view kind ) const
{
    if( kind != "run" && kind != "test" && kind != "schedule" ) {
        throw std::invalid_argument(
            "resolve_transition_target kind must be 'run', 'test', or 'schedule'" );
    }
    if( old_eoc_id.empty() || !frozen_ ) {
        return std::nullopt;
    }
    const auto alias_it = transition_aliases_.find( std::string( old_eoc_id ) );
    if( alias_it == transition_aliases_.end() ) {
        return std::nullopt;
    }
    const HookTransitionAliasSpec &alias = alias_it->second;
    const std::string &target_hook_id =
        ( kind == "test" && !alias.query_hook_id.empty() ) ?
        alias.query_hook_id : alias.hook_id;
    const ResolvedHook *const hook = find_by_id( target_hook_id );
    if( hook == nullptr ) {
        return std::nullopt;
    }

    const auto &runtimes = detail::active_runtime_values();
    std::optional<std::size_t> hook_idx;
    extend_max_index( hook_idx, find_runtime_load_index( runtimes, alias.migrating_mod_id ) );
    extend_max_index( hook_idx, find_runtime_load_index( runtimes, hook->owner_mod_id ) );
    if( kind == "test" ) {
        extend_max_index( hook_idx, find_runtime_load_index( runtimes, hook->when_owner_mod_id ) );
        if( hook->kind == HookKind::query ) {
            extend_max_index(
                hook_idx, find_runtime_load_index( runtimes, hook->run_owner_mod_id ) );
        }
    } else {
        extend_max_index( hook_idx, find_runtime_load_index( runtimes, hook->run_owner_mod_id ) );
    }
    if( !hook_idx ) {
        hook_idx = alias.load_index;
    }

    const std::string legacy_handler =
        ( kind == "test" ? "eoc_test:" : "eoc:" ) + std::string( old_eoc_id );
    std::optional<std::size_t> best_legacy_idx;
    std::string best_legacy_mod;
    for( std::size_t idx = 0; idx < runtimes.size(); ++idx ) {
        if( runtimes[idx] && runtimes[idx]->handlers.count( legacy_handler ) != 0 ) {
            best_legacy_idx = idx;
            best_legacy_mod = runtimes[idx]->mod_id;
        }
    }

    if( best_legacy_idx && *best_legacy_idx > *hook_idx ) {
        HookTransitionResolution out;
        out.mode = HookTransitionResolution::Mode::legacy;
        out.mod_id = std::move( best_legacy_mod );
        out.handler_id = legacy_handler;
        out.load_index = *best_legacy_idx;
        return out;
    }

    HookTransitionResolution out;
    out.mode = HookTransitionResolution::Mode::hook;
    out.hook_id = target_hook_id;
    out.hook_kind = hook->kind;
    out.mod_id = !hook->run_owner_mod_id.empty() ?
                 hook->run_owner_mod_id : hook->owner_mod_id;
    out.load_index = *hook_idx;
    return out;
}

void HookRegistry::set_entry_depth_sink(
    const std::string &mod_id, sol::protected_function fn )
{
    if( !fn.valid() ) {
        entry_depth_sinks_.erase( mod_id );
        return;
    }
    entry_depth_sinks_[mod_id] = std::move( fn );
}

void HookRegistry::merge_from( const HookRegistry &other )
{
    if( &other == this || frozen_ ) {
        return;
    }
    for( const auto &[id, def] : other.defines_ ) {
        HookDefineSpec copy = def;
        copy.reg_order = next_reg_order_++;
        if( defines_.count( id ) == 0 ) {
            defines_.emplace( id, std::move( copy ) );
        } else if( defines_.at( id ).owner_mod_id != copy.owner_mod_id ) {
            extra_defines_.push_back( std::move( copy ) );
        }
    }
    for( HookDefineSpec copy : other.extra_defines_ ) {
        copy.reg_order = next_reg_order_++;
        extra_defines_.push_back( std::move( copy ) );
    }
    for( HookOverrideSpec copy : other.overrides_ ) {
        copy.reg_order = next_reg_order_++;
        overrides_.push_back( std::move( copy ) );
    }
    for( HookWrapSpec copy : other.wraps_ ) {
        copy.reg_order = next_reg_order_++;
        wraps_.push_back( std::move( copy ) );
    }
    for( HookOnSpec copy : other.listeners_ ) {
        copy.reg_order = next_reg_order_++;
        listeners_.push_back( std::move( copy ) );
    }
    for( const HookTaskMigrationRule &rule : other.task_migrations_ ) {
        register_task_migration( rule );
    }
    for( const auto &[old_id, alias] : other.transition_aliases_ ) {
        transition_aliases_.insert_or_assign( old_id, alias );
    }
    for( const auto &[mod_id, sink] : other.entry_depth_sinks_ ) {
        entry_depth_sinks_[mod_id] = sink;
    }
}

void HookRegistry::clear_lua_refs() noexcept
{
    frozen_ = false;
    purity_depth_ = 0;
    call_stack_.clear();
    runtime_local_depths_.clear();
    entry_sink_frames_.clear();
    entry_depth_sinks_.clear();
    resolved_.clear();
    id_to_slot_.clear();
    defines_.clear();
    extra_defines_.clear();
    overrides_.clear();
    wraps_.clear();
    listeners_.clear();
    task_migrations_.clear();
    transition_aliases_.clear();
}

std::optional<std::size_t> HookRegistry::slot_of( std::string_view hook_id ) const
{
    const auto found = id_to_slot_.find( std::string( hook_id ) );
    return found != id_to_slot_.end() ? std::optional<std::size_t>( found->second ) : std::nullopt;
}

const ResolvedHook *HookRegistry::find_by_slot( const std::size_t slot_id ) const
{
    if( slot_id == 0 || slot_id > resolved_.size() ) {
        return nullptr;
    }
    return &resolved_[slot_id - 1];
}

const ResolvedHook *HookRegistry::find_by_id( std::string_view hook_id ) const
{
    const std::optional<std::size_t> slot = slot_of( hook_id );
    return slot ? find_by_slot( *slot ) : nullptr;
}

bool HookRegistry::is_single_state_for(
    const ResolvedHook &hook, std::string_view mod_id ) const noexcept
{
    if( !hook.when_owner_mod_id.empty() && hook.when_owner_mod_id != mod_id ) {
        return false;
    }
    if( !hook.run_owner_mod_id.empty() && hook.run_owner_mod_id != mod_id ) {
        return false;
    }
    for( const HookWrapSpec &wr : hook.wrappers ) {
        if( wr.provider_mod_id != mod_id ) {
            return false;
        }
    }
    for( const HookOnSpec &ls : hook.listeners ) {
        if( ls.provider_mod_id != mod_id ) {
            return false;
        }
    }
    return true;
}

sol::table HookRegistry::build_frozen_snapshot( const runtime &target ) const
{
    sol::state &lua = *target.lua;
    sol::table snapshot = lua.create_table();
    snapshot["caller_mod_id"] = target.mod_id;
    sol::table hooks_tbl = lua.create_table();
    runtime &mutable_target = const_cast<runtime &>( target );

    for( const ResolvedHook &hook : resolved_ ) {
        sol::table entry = lua.create_table();
        entry["id"] = hook.id;
        entry["slot_id"] = static_cast<std::int64_t>( hook.slot_id );
        entry["kind"] = std::string( hook_kind_name( hook.kind ) );
        sol::table params_tbl = lua.create_table();
        for( const auto &[k, v] : hook.params ) {
            params_tbl[k] = marshal_to_lua( lua, v, mutable_target );
        }
        entry["params"] = std::move( params_tbl );
        entry["owner_mod_id"] = hook.owner_mod_id;
        if( !hook.when_owner_mod_id.empty() ) {
            entry["when_owner_mod_id"] = hook.when_owner_mod_id;
        }
        if( !hook.run_owner_mod_id.empty() ) {
            entry["run_owner_mod_id"] = hook.run_owner_mod_id;
        }
        entry["has_conflicts"] = !hook.sibling_conflicts.empty();

        const bool single_state = is_single_state_for( hook, target.mod_id );
        entry["single_state"] = single_state;
        if( single_state ) {
            if( hook.winning_when.valid() ) {
                entry["when_fn"] = hook.winning_when;
            }
            if( hook.winning_run.valid() ) {
                entry["run_fn"] = hook.winning_run;
            }
            if( !hook.wrappers.empty() ) {
                sol::table wrappers_tbl = lua.create_table();
                std::size_t idx = 1;
                for( const HookWrapSpec &wr : hook.wrappers ) {
                    wrappers_tbl[idx++] = wr.wrap_fn;
                }
                entry["wrappers"] = std::move( wrappers_tbl );
            }
            if( !hook.listeners.empty() ) {
                sol::table listeners_tbl = lua.create_table();
                std::size_t idx = 1;
                for( const HookOnSpec &ls : hook.listeners ) {
                    listeners_tbl[idx++] = ls.listener_fn;
                }
                entry["listeners"] = std::move( listeners_tbl );
            }
        }
        hooks_tbl[hook.id] = std::move( entry );
    }
    snapshot["hooks"] = std::move( hooks_tbl );
    return snapshot;
}

std::shared_ptr<HookRegistry> ensure_session_hook_registry(
    const std::vector<std::shared_ptr<runtime>> &runtimes,
    ccb::sim::WorldRuntime *const world )
{
    std::shared_ptr<HookRegistry> canonical;
    for( const std::shared_ptr<runtime> &rt : runtimes ) {
        if( rt && rt->hook_registry ) {
            canonical = rt->hook_registry;
            break;
        }
    }
    if( !canonical ) {
        if( world != nullptr &&
            world->domain_slot( ccb::sim::WorldDomainSlot::lua_hook_registry ) ) {
            canonical = std::static_pointer_cast<HookRegistry>(
                            world->domain_slot( ccb::sim::WorldDomainSlot::lua_hook_registry ) );
        } else {
            canonical = std::make_shared<HookRegistry>();
        }
    }
    for( const std::shared_ptr<runtime> &rt : runtimes ) {
        if( !rt ) {
            continue;
        }
        if( rt->hook_registry && rt->hook_registry != canonical ) {
            canonical->merge_from( *rt->hook_registry );
        }
        rt->hook_registry = canonical;
    }
    if( world != nullptr ) {
        world->set_domain_slot( ccb::sim::WorldDomainSlot::lua_hook_registry, canonical );
    }
    return canonical;
}

std::shared_ptr<HookRegistry> active_hook_registry()
{
    for( const std::shared_ptr<runtime> &rt : detail::active_runtime_values() ) {
        if( rt && rt->hook_registry ) {
            return rt->hook_registry;
        }
    }
    return nullptr;
}

bool hook_dev_checks_enabled()
{
    if( test_mode || debug_mode ) {
        return true;
    }
    if( const char *const env = std::getenv( "CCB_HOOK_DEV_CHECKS" ) ) {
        return env[0] != '\0' && std::string_view( env ) != "0";
    }
#if !defined(NDEBUG)
    return true;
#else
    return false;
#endif
}

void require_hook_registry_purity( const HookRegistry *const registry,
                                   const std::string_view op_name )
{
    if( registry != nullptr && registry->is_pure_query_active() && hook_dev_checks_enabled() ) {
        throw std::runtime_error(
            "impure operation '" + std::string( op_name ) +
            "' is forbidden inside hook query or when predicate" );
    }
}

void require_hook_purity( const runtime *const owner, const std::string_view op_name )
{
    require_hook_registry_purity(
        owner != nullptr ? owner->hook_registry.get() : nullptr, op_name );
}

} // namespace cata::lua_platform

#endif // CATA_ENABLE_LUA_PLATFORM
