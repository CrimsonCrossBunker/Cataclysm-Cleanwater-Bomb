#include "scripting/lua_platform/hook_registry.h"

#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM

#include <chrono>
#include <memory>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "domains/systems/debug_capture.h"
#include "scripting/lua_platform/lua_error_reporter.h"
#include "scripting/lua_platform/lua_platform_runtime_internal.h"

namespace cata::lua_platform
{

namespace
{

bool is_lua_truthy( const sol::object &obj ) noexcept
{
    if( !obj.valid() ) {
        return false;
    }
    const sol::type t = obj.get_type();
    if( t == sol::type::nil || t == sol::type::none ) {
        return false;
    }
    if( t == sol::type::boolean ) {
        return obj.as<bool>();
    }
    return true;
}

std::string extract_lua_error(
    const sol::protected_function_result &res, std::string_view context )
{
    if( res.valid() ) {
        return {};
    }
    const sol::error err = res;
    if( err.what() != nullptr && err.what()[0] != '\0' ) {
        return std::string( err.what() );
    }
    return "Lua error during hook dispatch '" + std::string( context ) + "'";
}

struct PurityScope {
    HookRegistry &reg;
    explicit PurityScope( HookRegistry &r ) noexcept : reg( r ) {
        reg.enter_purity_guard();
    }
    ~PurityScope() {
        reg.leave_purity_guard();
    }
};

struct HookTraceScope {
    const std::string *hook_id = nullptr;
    std::string error;
    int depth = 0;
    bool success = false;
    std::chrono::steady_clock::time_point started;

    HookTraceScope( const std::string &id, const std::size_t current_depth ) noexcept {
        if( debug_menu::debug_capture::is_hook_tracing() ) {
            hook_id = &id;
            depth = static_cast<int>( current_depth );
            started = std::chrono::steady_clock::now();
        }
    }

    void mark_success() noexcept {
        success = true;
    }

    void set_error( std::string msg ) noexcept {
        error = std::move( msg );
    }

    ~HookTraceScope() {
        if( hook_id == nullptr ) {
            return;
        }
        const auto elapsed = std::chrono::duration_cast<std::chrono::microseconds>(
                                 std::chrono::steady_clock::now() - started );
        debug_menu::debug_capture::instance().push_hook_trace(
            *hook_id, success, elapsed, depth, error );
    }
};

struct EntrySinkGuard {
    std::map<std::string, std::vector<HookRegistry::EntrySinkFrame>> *frames = nullptr;
    std::string mod_id;
    sol::protected_function sink;
    bool active = false;

    EntrySinkGuard() = default;
    EntrySinkGuard(
        std::map<std::string, std::vector<HookRegistry::EntrySinkFrame>> &frame_map,
        std::string target_mod_id,
        sol::protected_function fn,
        const std::int64_t total_depth,
        sol::table chain_tbl )
        : frames( &frame_map ),
          mod_id( std::move( target_mod_id ) ),
          sink( std::move( fn ) ) {
        if( !sink.valid() ) {
            return;
        }
        ( *frames )[mod_id].push_back( { total_depth, chain_tbl } );
        active = true;
        static_cast<void>( sink( total_depth, chain_tbl ) );
    }

    ~EntrySinkGuard() {
        if( !active || frames == nullptr || !sink.valid() ) {
            return;
        }
        std::vector<HookRegistry::EntrySinkFrame> &stack = ( *frames )[mod_id];
        if( !stack.empty() ) {
            stack.pop_back();
        }
        if( stack.empty() ) {
            static_cast<void>( sink( static_cast<std::int64_t>( 0 ), sol::lua_nil ) );
        } else {
            static_cast<void>( sink( stack.back().depth, stack.back().chain ) );
        }
    }
};

sol::table build_chain_table(
    sol::state &lua,
    const std::vector<std::string> &prefix_chain,
    const std::vector<std::string> &active_chain )
{
    sol::table tbl = lua.create_table();
    std::size_t idx = 1;
    for( const std::string &item : prefix_chain ) {
        tbl[idx++] = item;
    }
    for( const std::string &item : active_chain ) {
        tbl[idx++] = item;
    }
    return tbl;
}

EntrySinkGuard make_entry_sink_guard(
    const std::map<std::string, sol::protected_function> &sinks,
    std::map<std::string, std::vector<HookRegistry::EntrySinkFrame>> &frames,
    runtime &target,
    const std::size_t depth,
    const std::vector<std::string> &prefix_chain,
    const std::vector<std::string> &active_chain )
{
    const auto found = sinks.find( target.mod_id );
    if( found == sinks.end() || !found->second.valid() ) {
        return EntrySinkGuard{};
    }
    return EntrySinkGuard(
               frames, target.mod_id, found->second,
               static_cast<std::int64_t>( depth ),
               build_chain_table( *target.lua, prefix_chain, active_chain ) );
}

EntrySinkGuard make_synced_entry_sink(
    const std::map<std::string, sol::protected_function> &sinks,
    std::map<std::string, std::vector<HookRegistry::EntrySinkFrame>> &frames,
    runtime &target,
    const std::size_t call_stack_size,
    const std::size_t suspended_local_depth,
    const std::vector<std::string> &active_chain )
{
    const std::size_t depth = call_stack_size > suspended_local_depth ?
                              call_stack_size - suspended_local_depth : 0;
    return make_entry_sink_guard(
               sinks, frames, target, depth, {}, active_chain );
}

} // namespace

HookRegistry::CallerLocalFramesGuard::CallerLocalFramesGuard(
    HookRegistry &registry,
    const runtime &caller,
    const std::vector<std::string> &caller_chain )
    : registry_( registry )
{
    if( caller_chain.empty() ) {
        return;
    }
    mod_id_ = caller.mod_id;
    const auto found = registry_.runtime_local_depths_.find( mod_id_ );
    has_prev_entry_ = found != registry_.runtime_local_depths_.end();
    prev_depth_ = has_prev_entry_ ? found->second : 0;
    const std::size_t start = caller_chain.size() >= prev_depth_ ? prev_depth_ : 0;
    const std::size_t delta = caller_chain.size() - start;
    if( registry_.call_stack_.size() + delta > max_hook_depth ) {
        const std::size_t headroom = max_hook_depth > registry_.call_stack_.size() ?
                                     max_hook_depth - registry_.call_stack_.size() : 0;
        const std::size_t overflow_idx = start + headroom;
        const std::vector<std::string> fit_suffix(
            caller_chain.begin() + static_cast<std::ptrdiff_t>( start ),
            caller_chain.begin() + static_cast<std::ptrdiff_t>( overflow_idx ) );
        registry_.throw_depth_error( fit_suffix, caller_chain[overflow_idx] );
    }
    for( std::size_t i = start; i < caller_chain.size(); ++i ) {
        registry_.call_stack_.push_back(
            HookCallFrame{ registry_.next_frame_id_++, caller_chain[i] } );
        ++pushed_count_;
    }
    registry_.runtime_local_depths_[mod_id_] = caller_chain.size();
    active_ = true;
}

HookRegistry::CallerLocalFramesGuard::~CallerLocalFramesGuard()
{
    if( !active_ ) {
        return;
    }
    for( std::size_t i = 0; i < pushed_count_ && !registry_.call_stack_.empty(); ++i ) {
        registry_.call_stack_.pop_back();
    }
    if( has_prev_entry_ ) {
        registry_.runtime_local_depths_[mod_id_] = prev_depth_;
    } else {
        registry_.runtime_local_depths_.erase( mod_id_ );
    }
}

const ResolvedHook &HookRegistry::require_resolved_slot( const std::size_t slot_id ) const
{
    if( !frozen_ ) {
        throw std::runtime_error( "cannot dispatch hook before hooks_frozen" );
    }
    const ResolvedHook *const hook = find_by_slot( slot_id );
    if( hook == nullptr ) {
        throw std::invalid_argument(
            "unknown hook slot_id " + std::to_string( slot_id ) );
    }
    return *hook;
}

std::string HookRegistry::format_chain(
    const std::vector<std::string> &suffix_chain,
    const std::string_view tail ) const
{
    std::string out;
    auto append = [&out]( const std::string_view item ) {
        if( item.empty() ) {
            return;
        }
        if( !out.empty() ) {
            out += " -> ";
        }
        out.append( item );
    };
    for( const HookCallFrame &frame : call_stack_ ) {
        append( frame.hook_id );
    }
    for( const std::string &item : suffix_chain ) {
        append( item );
    }
    append( tail );
    return out;
}

void HookRegistry::throw_depth_error(
    const std::vector<std::string> &extra_chain,
    const std::string_view overflow_hook ) const
{
    throw std::runtime_error(
        "hook recursion depth limit (" + std::to_string( max_hook_depth ) +
        ") exceeded: " + format_chain( extra_chain, overflow_hook ) );
}

void HookRegistry::throw_depth_error_for_caller(
    const runtime &caller,
    const std::vector<std::string> &caller_chain,
    const std::string_view overflow_hook ) const
{
    const std::size_t suspended = runtime_local_depth_of( caller.mod_id );
    if( suspended == 0 ) {
        throw_depth_error( caller_chain, overflow_hook );
    }
    if( caller_chain.size() <= suspended ) {
        throw_depth_error( {}, overflow_hook );
    }
    const std::vector<std::string> suffix(
        caller_chain.begin() + static_cast<std::ptrdiff_t>( suspended ),
        caller_chain.end() );
    throw_depth_error( suffix, overflow_hook );
}

void HookRegistry::push_frame_checked( const std::string_view hook_id )
{
    if( call_stack_.size() >= max_hook_depth ) {
        throw_depth_error( {}, hook_id );
    }
    call_stack_.push_back( HookCallFrame{ next_frame_id_++, std::string( hook_id ) } );
}

std::size_t HookRegistry::runtime_local_depth_of(
    const std::string_view mod_id ) const noexcept
{
    const auto found = runtime_local_depths_.find( std::string( mod_id ) );
    return found != runtime_local_depths_.end() ? found->second : 0;
}

std::vector<std::string> HookRegistry::active_frame_chain() const
{
    std::vector<std::string> active;
    active.reserve( call_stack_.size() );
    for( const HookCallFrame &frame : call_stack_ ) {
        active.push_back( frame.hook_id );
    }
    return active;
}

std::vector<HookValue> HookRegistry::invoke_target_run(
    const ResolvedHook &hook, const HookValue &params_val )
{
    if( !hook.winning_run.valid() ) {
        return {};
    }
    const std::shared_ptr<runtime> target = hook.run_owner.lock();
    if( !target || !target->lua ) {
        throw std::runtime_error(
            "target runtime for hook '" + hook.id + "' is no longer active" );
    }
    const sol::object p_lua = marshal_to_lua( *target->lua, params_val, *target );
    const EntrySinkGuard sink_guard = make_synced_entry_sink(
                                          entry_depth_sinks_, entry_sink_frames_, *target, call_stack_.size(),
                                          runtime_local_depth_of( target->mod_id ), active_frame_chain() );
    detail::callback_scope scope( *target );
    const sol::protected_function_result res =
        detail::call_protected_with_traceback( hook.winning_run, p_lua );
    if( !res.valid() ) {
        throw std::runtime_error( extract_lua_error( res, hook.id ) );
    }
    return marshal_variadic_results( res, target.get(), hook.id );
}

std::vector<HookValue> HookRegistry::invoke_chain(
    const ResolvedHook &hook, const std::size_t frame_index,
    const std::uint64_t frame_id, const std::size_t step_index,
    const HookValue &params_val )
{
    if( step_index >= hook.wrappers.size() ) {
        return invoke_target_run( hook, params_val );
    }
    const HookWrapSpec &wrapper = hook.wrappers[step_index];
    const std::shared_ptr<runtime> wr_rt = wrapper.owner.lock();
    if( !wr_rt || !wr_rt->lua ) {
        throw std::runtime_error(
            "wrapper runtime '" + wrapper.provider_mod_id + "' for hook '" +
            hook.id + "' is no longer active" );
    }

    auto step_alive = std::make_shared<bool>( true );
    struct AliveGuard {
        std::shared_ptr<bool> flag;
        ~AliveGuard() {
            *flag = false;
        }
    } alive_guard{ step_alive };

    sol::table next_holder = wr_rt->lua->create_table();
    next_holder.set_function(
        "next",
        [this, &hook, frame_index, frame_id, step_index, step_alive,
         params_val, wr_rt]( sol::this_state lua_state, sol::variadic_args va ) -> sol::variadic_results {
        if( !*step_alive || frame_index >= call_stack_.size() ||
            call_stack_[frame_index].frame_id != frame_id )
        {
            throw std::runtime_error(
                "stale or out-of-scope hook next() call for '" + hook.id + "'" );
        }
        const HookValue next_params = va.size() > 0 ?
                                      marshal_from_lua( sol::object( va[0] ), wr_rt.get(), hook.id ) :
                                      params_val;
        const std::vector<HookValue> inner_results = invoke_chain(
                hook, frame_index, frame_id, step_index + 1, next_params );
        return unmarshal_variadic_results( lua_state, inner_results, *wr_rt );
    } );
    sol::protected_function next_fn = next_holder["next"];

    const sol::object p_lua = marshal_to_lua( *wr_rt->lua, params_val, *wr_rt );
    const EntrySinkGuard sink_guard = make_synced_entry_sink(
                                          entry_depth_sinks_, entry_sink_frames_, *wr_rt, call_stack_.size(),
                                          runtime_local_depth_of( wr_rt->mod_id ), active_frame_chain() );
    detail::callback_scope scope( *wr_rt );
    const sol::protected_function_result res =
        detail::call_protected_with_traceback( wrapper.wrap_fn, next_fn, p_lua );
    if( !res.valid() ) {
        throw std::runtime_error( extract_lua_error( res, hook.id ) );
    }
    return marshal_variadic_results( res, wr_rt.get(), hook.id );
}

bool HookRegistry::eval_when_value(
    const ResolvedHook &hook, const HookValue &params_val,
    const runtime &caller, const std::vector<std::string> &caller_chain )
{
    if( hook.kind == HookKind::event ) {
        throw std::invalid_argument(
            "cannot evaluate 'when' predicate on event hook '" + hook.id + "'" );
    }
    if( !hook.winning_when.valid() ) {
        return true;
    }
    const std::shared_ptr<runtime> when_rt = hook.when_owner.lock();
    if( !when_rt || !when_rt->lua ) {
        throw std::runtime_error(
            "when predicate runtime for hook '" + hook.id + "' is no longer active" );
    }
    PurityScope pure( *this );
    const CallerLocalFramesGuard caller_guard( *this, caller, caller_chain );
    push_frame_checked( hook.id );
    struct PopGuard {
        std::vector<HookCallFrame> &stack;
        ~PopGuard() {
            stack.pop_back();
        }
    } pop{ call_stack_ };
    HookTraceScope trace( hook.id, call_stack_.size() );
    try {
        const sol::object p_lua = marshal_to_lua( *when_rt->lua, params_val, *when_rt );
        const EntrySinkGuard sink_guard = make_synced_entry_sink(
                                              entry_depth_sinks_, entry_sink_frames_, *when_rt,
                                              call_stack_.size(),
                                              runtime_local_depth_of( when_rt->mod_id ),
                                              active_frame_chain() );
        detail::callback_scope scope( *when_rt );
        const sol::protected_function_result res =
            detail::call_protected_with_traceback( hook.winning_when, p_lua );
        if( !res.valid() ) {
            throw std::runtime_error( extract_lua_error( res, hook.id + ":when" ) );
        }
        const bool matched = res.return_count() > 0 && is_lua_truthy( sol::object( res[0] ) );
        trace.mark_success();
        return matched;
    } catch( const std::exception &err ) {
        trace.set_error( err.what() );
        throw;
    } catch( ... ) {
        trace.set_error( "unknown exception" );
        throw;
    }
}

std::vector<HookValue> HookRegistry::call_slot(
    const std::size_t slot_id, runtime &caller, const sol::object &params_obj,
    const std::vector<std::string> &caller_chain )
{
    const ResolvedHook &hook = require_resolved_slot( slot_id );
    if( hook.kind == HookKind::event ) {
        throw std::invalid_argument(
            "hooks.call cannot invoke event hook '" + hook.id + "'; use hooks.emit" );
    }
    if( hook.kind == HookKind::query ) {
        return query_slot( slot_id, caller, params_obj, caller_chain );
    }
    const HookValue params_val = marshal_from_lua( params_obj, &caller, hook.id );
    const CallerLocalFramesGuard caller_guard( *this, caller, caller_chain );
    const std::size_t frame_index = call_stack_.size();
    push_frame_checked( hook.id );
    const std::uint64_t frame_id = call_stack_[frame_index].frame_id;
    struct PopGuard {
        std::vector<HookCallFrame> &stack;
        ~PopGuard() {
            stack.pop_back();
        }
    } pop{ call_stack_ };
    HookTraceScope trace( hook.id, call_stack_.size() );
    try {
        std::vector<HookValue> result = invoke_chain( hook, frame_index, frame_id, 0, params_val );
        trace.mark_success();
        return result;
    } catch( const std::exception &err ) {
        trace.set_error( err.what() );
        throw;
    } catch( ... ) {
        trace.set_error( "unknown exception" );
        throw;
    }
}

std::vector<HookValue> HookRegistry::query_slot(
    const std::size_t slot_id, runtime &caller, const sol::object &params_obj,
    const std::vector<std::string> &caller_chain )
{
    const ResolvedHook &hook = require_resolved_slot( slot_id );
    if( hook.kind == HookKind::event ) {
        throw std::invalid_argument(
            "hooks.query cannot invoke event hook '" + hook.id + "'" );
    }
    if( hook.kind == HookKind::action ) {
        return { HookValue( eval_when_slot( slot_id, caller, params_obj, caller_chain ) ) };
    }
    PurityScope pure( *this );
    const HookValue params_val = marshal_from_lua( params_obj, &caller, hook.id );
    const CallerLocalFramesGuard caller_guard( *this, caller, caller_chain );
    const std::size_t frame_index = call_stack_.size();
    push_frame_checked( hook.id );
    const std::uint64_t frame_id = call_stack_[frame_index].frame_id;
    struct PopGuard {
        std::vector<HookCallFrame> &stack;
        ~PopGuard() {
            stack.pop_back();
        }
    } pop{ call_stack_ };
    HookTraceScope trace( hook.id, call_stack_.size() );
    try {
        if( hook.winning_when.valid() ) {
            const std::shared_ptr<runtime> when_rt = hook.when_owner.lock();
            if( !when_rt || !when_rt->lua ) {
                throw std::runtime_error(
                    "when predicate runtime for hook '" + hook.id + "' is no longer active" );
            }
            const sol::object p_lua = marshal_to_lua( *when_rt->lua, params_val, *when_rt );
            const EntrySinkGuard sink_guard = make_synced_entry_sink(
                                                  entry_depth_sinks_, entry_sink_frames_, *when_rt,
                                                  call_stack_.size(),
                                                  runtime_local_depth_of( when_rt->mod_id ),
                                                  active_frame_chain() );
            detail::callback_scope scope( *when_rt );
            const sol::protected_function_result when_res =
                detail::call_protected_with_traceback( hook.winning_when, p_lua );
            if( !when_res.valid() ) {
                throw std::runtime_error( extract_lua_error( when_res, hook.id + ":when" ) );
            }
            if( when_res.return_count() == 0 ) {
                trace.mark_success();
                return { HookValue( std::monostate{} ) };
            }
            if( !is_lua_truthy( sol::object( when_res[0] ) ) ) {
                trace.mark_success();
                return { marshal_from_lua( sol::object( when_res[0] ), when_rt.get(), hook.id ) };
            }
        }
        std::vector<HookValue> result = invoke_chain( hook, frame_index, frame_id, 0, params_val );
        trace.mark_success();
        return result;
    } catch( const std::exception &err ) {
        trace.set_error( err.what() );
        throw;
    } catch( ... ) {
        trace.set_error( "unknown exception" );
        throw;
    }
}

bool HookRegistry::eval_when_slot(
    const std::size_t slot_id, runtime &caller, const sol::object &params_obj,
    const std::vector<std::string> &caller_chain )
{
    const ResolvedHook &hook = require_resolved_slot( slot_id );
    const HookValue params_val = marshal_from_lua( params_obj, &caller, hook.id );
    return eval_when_value( hook, params_val, caller, caller_chain );
}

void HookRegistry::emit_slot(
    const std::size_t slot_id, runtime &caller, const sol::object &params_obj,
    const std::vector<std::string> &caller_chain )
{
    const ResolvedHook &hook = require_resolved_slot( slot_id );
    if( hook.kind != HookKind::event ) {
        throw std::invalid_argument(
            "hooks.emit requires an event hook, got '" + hook.id + "'" );
    }
    const HookValue params_val = marshal_from_lua( params_obj, &caller, hook.id );
    const CallerLocalFramesGuard caller_guard( *this, caller, caller_chain );
    push_frame_checked( hook.id );
    struct PopGuard {
        std::vector<HookCallFrame> &stack;
        ~PopGuard() {
            stack.pop_back();
        }
    } pop{ call_stack_ };
    HookTraceScope trace( hook.id, call_stack_.size() );
    try {
        if( hook.winning_run.valid() ) {
            static_cast<void>( invoke_target_run( hook, params_val ) );
        }
        for( const HookOnSpec &ls : hook.listeners ) {
            const std::shared_ptr<runtime> ls_rt = ls.owner.lock();
            if( !ls_rt || !ls_rt->lua ) {
                continue;
            }
            const sol::object p_lua = marshal_to_lua( *ls_rt->lua, params_val, *ls_rt );
            const EntrySinkGuard sink_guard = make_synced_entry_sink(
                                                  entry_depth_sinks_, entry_sink_frames_, *ls_rt,
                                                  call_stack_.size(),
                                                  runtime_local_depth_of( ls_rt->mod_id ),
                                                  active_frame_chain() );
            detail::callback_scope scope( *ls_rt );
            const sol::protected_function_result res =
                detail::call_protected_with_traceback( ls.listener_fn, p_lua );
            if( !res.valid() ) {
                throw std::runtime_error( extract_lua_error( res, hook.id ) );
            }
        }
        trace.mark_success();
    } catch( const std::exception &err ) {
        trace.set_error( err.what() );
        throw;
    } catch( ... ) {
        trace.set_error( "unknown exception" );
        throw;
    }
}

std::vector<HookValue> HookRegistry::dispatch_value_by_id(
    const std::string_view hook_id, runtime &caller, const HookValue &params_val )
{
    if( !frozen_ ) {
        throw std::runtime_error( "cannot dispatch hook '" + std::string( hook_id ) +
                                  "' before hooks_frozen" );
    }
    const ResolvedHook *const hook = find_by_id( hook_id );
    if( hook == nullptr ) {
        throw std::invalid_argument( "unknown hook '" + std::string( hook_id ) + "'" );
    }
    if( hook->kind == HookKind::event ) {
        const sol::object obj = marshal_to_lua( *caller.lua, params_val, caller );
        emit_slot( hook->slot_id, caller, obj );
        return {};
    }
    if( hook->kind == HookKind::query ) {
        const sol::object obj = marshal_to_lua( *caller.lua, params_val, caller );
        return query_slot( hook->slot_id, caller, obj );
    }
    const std::size_t frame_index = call_stack_.size();
    push_frame_checked( hook->id );
    const std::uint64_t frame_id = call_stack_[frame_index].frame_id;
    struct PopGuard {
        std::vector<HookCallFrame> &stack;
        ~PopGuard() {
            stack.pop_back();
        }
    } pop{ call_stack_ };
    HookTraceScope trace( hook->id, call_stack_.size() );
    try {
        std::vector<HookValue> result = invoke_chain( *hook, frame_index, frame_id, 0, params_val );
        trace.mark_success();
        return result;
    } catch( const std::exception &err ) {
        trace.set_error( err.what() );
        throw;
    } catch( ... ) {
        trace.set_error( "unknown exception" );
        throw;
    }
}

} // namespace cata::lua_platform

#endif // CATA_ENABLE_LUA_PLATFORM
