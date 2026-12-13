#include "scripting/lua_platform/hook_registry.h"

#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM

#include <algorithm>
#include <functional>
#include <limits>
#include <map>
#include <queue>
#include <set>
#include <stdexcept>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

#include "domains/systems/debug.h"
#include "scripting/lua_platform/lua_platform_runtime_internal.h"

namespace cata::lua_platform
{

namespace
{

struct ModOrderGraph {
    std::map<std::string, std::size_t> rank;
    std::map<std::string, std::set<std::string>> transitive_deps;

    bool is_sibling( std::string_view a, std::string_view b ) const {
        if( a == b ) {
            return false;
        }
        const auto it_a = transitive_deps.find( std::string( a ) );
        if( it_a != transitive_deps.end() && it_a->second.count( std::string( b ) ) != 0 ) {
            return false;
        }
        const auto it_b = transitive_deps.find( std::string( b ) );
        if( it_b != transitive_deps.end() && it_b->second.count( std::string( a ) ) != 0 ) {
            return false;
        }
        return true;
    }
};

void compute_transitive_closure(
    const std::string &mod_id,
    const std::map<std::string, std::vector<std::string>> &direct_deps,
    std::map<std::string, std::set<std::string>> &memo )
{
    if( memo.count( mod_id ) != 0 ) {
        return;
    }
    std::set<std::string> visited;
    std::vector<std::string> stack;
    if( const auto found = direct_deps.find( mod_id ); found != direct_deps.end() ) {
        stack.insert( stack.end(), found->second.begin(), found->second.end() );
    }
    while( !stack.empty() ) {
        const std::string cur = std::move( stack.back() );
        stack.pop_back();
        if( cur == mod_id || !visited.insert( cur ).second ) {
            continue;
        }
        if( const auto next = direct_deps.find( cur ); next != direct_deps.end() ) {
            stack.insert( stack.end(), next->second.begin(), next->second.end() );
        }
    }
    memo.emplace( mod_id, std::move( visited ) );
}

void topo_sort_mods(
    const std::vector<std::string> &mod_ids,
    const std::unordered_map<std::string, std::size_t> &load_index,
    const std::map<std::string, std::vector<std::string>> &direct_deps,
    ModOrderGraph &graph )
{
    const std::size_t n = mod_ids.size();
    std::vector<std::size_t> indegree( n, 0 );
    std::vector<std::vector<std::size_t>> adj( n );
    for( std::size_t idx = 0; idx < n; ++idx ) {
        const auto deps_it = direct_deps.find( mod_ids[idx] );
        if( deps_it == direct_deps.end() ) {
            continue;
        }
        for( const std::string &dep : deps_it->second ) {
            const auto dep_it = load_index.find( dep );
            if( dep_it != load_index.end() && dep_it->second < n && dep_it->second != idx ) {
                adj[dep_it->second].push_back( idx );
                ++indegree[idx];
            }
        }
    }
    std::priority_queue<std::size_t, std::vector<std::size_t>, std::greater<std::size_t>> ready;
    for( std::size_t idx = 0; idx < n; ++idx ) {
        if( indegree[idx] == 0 ) {
            ready.push( idx );
        }
    }
    std::size_t next_rank = 0;
    std::vector<bool> placed( n, false );
    while( !ready.empty() ) {
        const std::size_t u = ready.top();
        ready.pop();
        placed[u] = true;
        graph.rank[mod_ids[u]] = next_rank++;
        for( const std::size_t v : adj[u] ) {
            if( --indegree[v] == 0 ) {
                ready.push( v );
            }
        }
    }
    for( std::size_t idx = 0; idx < n; ++idx ) {
        if( !placed[idx] ) {
            graph.rank[mod_ids[idx]] = next_rank++;
        }
    }
}

ModOrderGraph build_mod_order_graph(
    const std::vector<std::shared_ptr<runtime>> &active_runtimes )
{
    ModOrderGraph graph;
    std::vector<std::string> mod_ids;
    std::unordered_map<std::string, std::size_t> load_index;
    std::map<std::string, std::vector<std::string>> direct_deps;

    for( std::size_t idx = 0; idx < active_runtimes.size(); ++idx ) {
        const std::shared_ptr<runtime> &rt = active_runtimes[idx];
        if( !rt ) {
            continue;
        }
        rt->mod_load_index = idx;
        if( load_index.emplace( rt->mod_id, idx ).second ) {
            mod_ids.push_back( rt->mod_id );
            direct_deps.emplace( rt->mod_id, rt->mod_dependencies );
        }
    }
    for( const std::string &mod_id : mod_ids ) {
        compute_transitive_closure( mod_id, direct_deps, graph.transitive_deps );
    }
    topo_sort_mods( mod_ids, load_index, direct_deps, graph );
    return graph;
}

struct ProviderCandidate {
    std::string kind_label;
    std::string mod_id;
    std::weak_ptr<runtime> owner;
    sol::protected_function when_fn;
    sol::protected_function run_fn;
    std::size_t topo_rank = 0;
    bool is_override = false;
    std::size_t reg_order = 0;
};

std::size_t lookup_rank( const ModOrderGraph &graph, const std::string &mod_id )
{
    const auto found = graph.rank.find( mod_id );
    return found != graph.rank.end() ? found->second : std::numeric_limits<std::size_t>::max();
}

void validate_freeze_targets(
    const std::map<std::string, HookDefineSpec> &defines,
    const std::vector<HookOverrideSpec> &overrides,
    const std::vector<HookWrapSpec> &wraps,
    const std::vector<HookOnSpec> &listeners )
{
    for( const HookOverrideSpec &ov : overrides ) {
        if( defines.count( ov.id ) == 0 ) {
            throw std::runtime_error(
                "hook.override target '" + ov.id + "' is not defined (by mod '" +
                ov.provider_mod_id + "')" );
        }
    }
    for( const HookWrapSpec &wr : wraps ) {
        if( defines.count( wr.id ) == 0 ) {
            throw std::runtime_error(
                "hook.wrap target '" + wr.id + "' is not defined (by mod '" +
                wr.provider_mod_id + "')" );
        }
    }
    for( const HookOnSpec &ls : listeners ) {
        const auto found = defines.find( ls.id );
        if( found == defines.end() ) {
            throw std::runtime_error(
                "hook.on target '" + ls.id + "' is not defined (by mod '" +
                ls.provider_mod_id + "')" );
        }
        if( found->second.kind != HookKind::event ) {
            throw std::runtime_error(
                "hook.on target '" + ls.id + "' is not an event hook" );
        }
    }
}

void detect_sibling_conflicts(
    const std::string &hook_id,
    const std::vector<ProviderCandidate> &providers,
    const ModOrderGraph &graph,
    const std::string &winner_mod,
    std::vector<HookConflictRecord> &out_conflicts )
{
    std::set<std::pair<std::string, std::string>> reported_pairs;
    for( std::size_t i = 0; i < providers.size(); ++i ) {
        for( std::size_t j = i + 1; j < providers.size(); ++j ) {
            const std::string &ma = providers[i].mod_id;
            const std::string &mb = providers[j].mod_id;
            if( !graph.is_sibling( ma, mb ) ) {
                continue;
            }
            const auto key = ma < mb ? std::make_pair( ma, mb ) : std::make_pair( mb, ma );
            if( reported_pairs.insert( key ).second ) {
                out_conflicts.push_back( HookConflictRecord{ key.first, key.second, winner_mod } );
                DebugLog( D_WARNING, D_MAIN )
                        << "Hook '" << hook_id << "' has sibling conflict between '"
                        << key.first << "' and '" << key.second
                        << "'; consider hooks.wrap (winner: '" << winner_mod << "')";
            }
        }
    }
}

std::vector<ProviderCandidate> collect_hook_providers(
    const HookDefineSpec &primary_def,
    const std::vector<HookDefineSpec> &extra_defines,
    const std::vector<HookOverrideSpec> &overrides,
    const ModOrderGraph &graph )
{
    std::vector<ProviderCandidate> providers;
    providers.push_back( ProviderCandidate{
        "define", primary_def.owner_mod_id, primary_def.owner,
        primary_def.when_fn, primary_def.run_fn,
        lookup_rank( graph, primary_def.owner_mod_id ), false, primary_def.reg_order
    } );
    for( const HookDefineSpec &extra : extra_defines ) {
        if( extra.id == primary_def.id ) {
            providers.push_back( ProviderCandidate{
                "define", extra.owner_mod_id, extra.owner,
                extra.when_fn, extra.run_fn,
                lookup_rank( graph, extra.owner_mod_id ), false, extra.reg_order
            } );
        }
    }
    for( const HookOverrideSpec &ov : overrides ) {
        if( ov.id != primary_def.id ) {
            continue;
        }
        if( ov.when_fn.valid() && primary_def.kind == HookKind::event ) {
            throw std::runtime_error(
                "event hook '" + primary_def.id + "' cannot be overridden with 'when'" );
        }
        providers.push_back( ProviderCandidate{
            "override", ov.provider_mod_id, ov.owner,
            ov.when_fn, ov.run_fn,
            lookup_rank( graph, ov.provider_mod_id ), true, ov.reg_order
        } );
    }
    std::sort( providers.begin(), providers.end(),
               []( const ProviderCandidate & a, const ProviderCandidate & b ) {
        if( a.topo_rank != b.topo_rank ) {
            return a.topo_rank < b.topo_rank;
        }
        if( a.is_override != b.is_override ) {
            return !a.is_override && b.is_override;
        }
        return a.reg_order < b.reg_order;
    } );
    return providers;
}

template<typename Spec>
std::vector<Spec> sort_hook_extensions(
    const std::string &hook_id,
    const std::vector<Spec> &all_specs,
    const ModOrderGraph &graph )
{
    std::vector<Spec> matched;
    for( const Spec &spec : all_specs ) {
        if( spec.id == hook_id ) {
            matched.push_back( spec );
        }
    }
    std::sort( matched.begin(), matched.end(),
               [&graph]( const Spec & a, const Spec & b ) {
        const std::size_t ra = lookup_rank( graph, a.provider_mod_id );
        const std::size_t rb = lookup_rank( graph, b.provider_mod_id );
        if( ra != rb ) {
            return ra < rb;
        }
        return a.reg_order < b.reg_order;
    } );
    return matched;
}

ResolvedHook resolve_single_hook(
    const std::size_t slot_id,
    const HookDefineSpec &primary_def,
    const std::vector<HookDefineSpec> &extra_defines,
    const std::vector<HookOverrideSpec> &overrides,
    const std::vector<HookWrapSpec> &wraps,
    const std::vector<HookOnSpec> &listeners,
    const ModOrderGraph &graph )
{
    const std::vector<ProviderCandidate> providers =
        collect_hook_providers( primary_def, extra_defines, overrides, graph );

    ResolvedHook resolved;
    resolved.slot_id = slot_id;
    resolved.id = primary_def.id;
    resolved.kind = primary_def.kind;
    resolved.params = primary_def.params;
    resolved.owner_mod_id = providers.front().mod_id;

    for( const ProviderCandidate &cand : providers ) {
        if( cand.is_override ) {
            DebugLog( D_INFO, D_MAIN )
                    << "Hook '" << primary_def.id << "' overridden by mod '" << cand.mod_id << "'";
        }
        resolved.provider_chain.push_back( HookProviderStep{
            cand.kind_label, cand.mod_id, cand.when_fn.valid(), cand.run_fn.valid()
        } );
        if( cand.when_fn.valid() ) {
            resolved.winning_when = cand.when_fn;
            resolved.when_owner = cand.owner;
            resolved.when_owner_mod_id = cand.mod_id;
        }
        if( cand.run_fn.valid() ) {
            resolved.winning_run = cand.run_fn;
            resolved.run_owner = cand.owner;
            resolved.run_owner_mod_id = cand.mod_id;
        }
    }

    const std::string &winner_mod = !resolved.run_owner_mod_id.empty() ?
                                    resolved.run_owner_mod_id : resolved.when_owner_mod_id;
    detect_sibling_conflicts( primary_def.id, providers, graph, winner_mod,
                              resolved.sibling_conflicts );

    std::vector<HookWrapSpec> sorted_wraps =
        sort_hook_extensions( primary_def.id, wraps, graph );
    for( auto it = sorted_wraps.rbegin(); it != sorted_wraps.rend(); ++it ) {
        DebugLog( D_INFO, D_MAIN )
                << "Hook '" << primary_def.id << "' wrapped by mod '" << it->provider_mod_id << "'";
        resolved.provider_chain.push_back( HookProviderStep{
            "wrap", it->provider_mod_id, false, false
        } );
        resolved.wrappers.push_back( *it );
    }

    resolved.listeners = sort_hook_extensions( primary_def.id, listeners, graph );
    for( const HookOnSpec &ls : resolved.listeners ) {
        resolved.provider_chain.push_back( HookProviderStep{
            "on", ls.provider_mod_id, false, false
        } );
    }
    return resolved;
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

std::size_t compute_alias_hook_index(
    const HookTransitionAliasSpec &alias,
    const ResolvedHook &hook,
    const std::string_view kind,
    const std::vector<std::shared_ptr<runtime>> &runtimes )
{
    std::optional<std::size_t> hook_idx;
    extend_max_index( hook_idx, find_runtime_load_index( runtimes, alias.migrating_mod_id ) );
    extend_max_index( hook_idx, find_runtime_load_index( runtimes, hook.owner_mod_id ) );
    if( kind == "test" ) {
        extend_max_index( hook_idx, find_runtime_load_index( runtimes, hook.when_owner_mod_id ) );
        if( hook.kind == HookKind::query ) {
            extend_max_index(
                hook_idx, find_runtime_load_index( runtimes, hook.run_owner_mod_id ) );
        }
    } else {
        extend_max_index( hook_idx, find_runtime_load_index( runtimes, hook.run_owner_mod_id ) );
    }
    return hook_idx.value_or( alias.load_index );
}

} // namespace

void HookRegistry::add_transition_alias( HookTransitionAliasSpec spec )
{
    std::vector<HookTransitionAliasSpec> &entries = transition_aliases_[spec.old_eoc_id];
    for( HookTransitionAliasSpec &existing : entries ) {
        if( existing.migrating_mod_id == spec.migrating_mod_id &&
            existing.hook_id == spec.hook_id ) {
            existing = std::move( spec );
            return;
        }
    }
    entries.push_back( std::move( spec ) );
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
    add_transition_alias( std::move( spec ) );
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

    const auto &runtimes = detail::active_runtime_values();
    const ResolvedHook *best_hook = nullptr;
    std::string best_target_hook_id;
    std::size_t best_hook_idx = 0;

    for( const HookTransitionAliasSpec &alias : alias_it->second ) {
        const std::string &target_hook_id =
            ( kind == "test" && !alias.query_hook_id.empty() ) ?
            alias.query_hook_id : alias.hook_id;
        const ResolvedHook *const hook = find_by_id( target_hook_id );
        if( hook == nullptr ) {
            continue;
        }
        const std::size_t hook_idx =
            compute_alias_hook_index( alias, *hook, kind, runtimes );
        if( best_hook == nullptr || hook_idx >= best_hook_idx ) {
            best_hook = hook;
            best_target_hook_id = target_hook_id;
            best_hook_idx = hook_idx;
        }
    }
    if( best_hook == nullptr ) {
        return std::nullopt;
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

    if( best_legacy_idx && *best_legacy_idx > best_hook_idx ) {
        HookTransitionResolution out;
        out.mode = HookTransitionResolution::Mode::legacy;
        out.mod_id = std::move( best_legacy_mod );
        out.handler_id = legacy_handler;
        out.load_index = *best_legacy_idx;
        return out;
    }

    HookTransitionResolution out;
    out.mode = HookTransitionResolution::Mode::hook;
    out.hook_id = std::move( best_target_hook_id );
    out.hook_kind = best_hook->kind;
    out.mod_id = !best_hook->run_owner_mod_id.empty() ?
                 best_hook->run_owner_mod_id : best_hook->owner_mod_id;
    out.load_index = best_hook_idx;
    return out;
}

void HookRegistry::freeze( const std::vector<std::shared_ptr<runtime>> &active_runtimes )
{
    if( frozen_ ) {
        return;
    }
    const ModOrderGraph graph = build_mod_order_graph( active_runtimes );
    for( auto &[old_eoc_id, aliases] : transition_aliases_ ) {
        static_cast<void>( old_eoc_id );
        for( HookTransitionAliasSpec &alias : aliases ) {
            for( const std::shared_ptr<runtime> &rt : active_runtimes ) {
                if( rt && rt->mod_id == alias.migrating_mod_id ) {
                    alias.load_index = rt->mod_load_index;
                    break;
                }
            }
        }
    }
    validate_freeze_targets( defines_, overrides_, wraps_, listeners_ );

    resolved_.clear();
    id_to_slot_.clear();
    resolved_.reserve( defines_.size() );

    std::size_t slot_counter = 1;
    for( const auto &[hook_id, primary_def] : defines_ ) {
        ResolvedHook resolved = resolve_single_hook(
                                    slot_counter++, primary_def, extra_defines_,
                                    overrides_, wraps_, listeners_, graph );
        id_to_slot_.emplace( hook_id, resolved.slot_id );
        resolved_.push_back( std::move( resolved ) );
    }
    frozen_ = true;
}

} // namespace cata::lua_platform

#endif // CATA_ENABLE_LUA_PLATFORM
