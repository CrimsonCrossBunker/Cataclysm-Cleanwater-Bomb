#pragma once
#ifndef CATA_SRC_SCRIPTING_LUA_PLATFORM_HOOK_REGISTRY_H
#define CATA_SRC_SCRIPTING_LUA_PLATFORM_HOOK_REGISTRY_H

#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM

#include <cstddef>
#include <cstdint>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "scripting/lua_platform/hook_marshalling.h"
#include "scripting/lua_platform/lua_platform_sol.h"

namespace ccb::sim
{
class WorldRuntime;
} // namespace ccb::sim

namespace cata::lua_platform
{

struct runtime;

inline constexpr std::size_t max_hook_depth = 64;

enum class HookKind {
    action,
    query,
    event
};

struct HookDefineSpec {
    std::string id;
    HookKind kind = HookKind::action;
    std::map<std::string, HookValue> params;
    std::string owner_mod_id;
    std::weak_ptr<runtime> owner;
    sol::protected_function when_fn;
    sol::protected_function run_fn;
    std::size_t reg_order = 0;
};

struct HookOverrideSpec {
    std::string id;
    std::string provider_mod_id;
    std::weak_ptr<runtime> owner;
    sol::protected_function when_fn;
    sol::protected_function run_fn;
    std::size_t reg_order = 0;
};

struct HookWrapSpec {
    std::string id;
    std::string provider_mod_id;
    std::weak_ptr<runtime> owner;
    sol::protected_function wrap_fn;
    std::size_t reg_order = 0;
};

struct HookOnSpec {
    std::string id;
    std::string provider_mod_id;
    std::weak_ptr<runtime> owner;
    sol::protected_function listener_fn;
    std::size_t reg_order = 0;
};

struct HookProviderStep {
    std::string kind;
    std::string mod_id;
    bool has_when = false;
    bool has_run = false;
};

struct HookConflictRecord {
    std::string mod_a;
    std::string mod_b;
    std::string winner_mod_id;
};

struct ResolvedHook {
    std::size_t slot_id = 0;
    std::string id;
    HookKind kind = HookKind::action;
    std::map<std::string, HookValue> params;
    std::string owner_mod_id;
    std::string when_owner_mod_id;
    std::string run_owner_mod_id;
    std::weak_ptr<runtime> when_owner;
    std::weak_ptr<runtime> run_owner;
    sol::protected_function winning_when;
    sol::protected_function winning_run;
    std::vector<HookWrapSpec> wrappers;
    std::vector<HookOnSpec> listeners;
    std::vector<HookProviderStep> provider_chain;
    std::vector<HookConflictRecord> sibling_conflicts;
};

struct HookTaskMigrationRule {
    std::string old_owner;
    std::string old_handler;
    bool has_callback = false;
    std::weak_ptr<runtime> registrar;
    sol::protected_function callback;
};

// TODO(L2-6): delete once all mods migrate off legacy EOC bridges.
struct HookTransitionAliasSpec {
    std::string old_eoc_id;
    std::string hook_id;
    std::string query_hook_id;
    std::string migrating_mod_id;
    std::size_t load_index = 0;
};

// TODO(L2-6): delete once all mods migrate off legacy EOC bridges.
struct HookTransitionResolution {
    enum class Mode {
        hook,
        legacy
    };
    Mode mode = Mode::hook;
    std::string hook_id;
    HookKind hook_kind = HookKind::action;
    std::string mod_id;
    std::string handler_id;
    std::size_t load_index = 0;
};

class HookRegistry
{
    public:
        struct EntrySinkFrame {
            std::int64_t depth = 0;
            sol::table chain;
        };

        static std::string normalize_prefix( std::string_view mod_id );
        static bool is_valid_hook_id( std::string_view hook_id );
        static std::string_view hook_kind_name( HookKind kind );
        static HookKind parse_hook_kind( std::string_view name );

        bool is_frozen() const noexcept {
            return frozen_;
        }
        bool is_pure_query_active() const noexcept {
            return purity_depth_ > 0;
        }
        void enter_purity_guard() noexcept {
            ++purity_depth_;
        }
        void leave_purity_guard() noexcept {
            if( purity_depth_ > 0 ) {
                --purity_depth_;
            }
        }

        void register_define( const std::shared_ptr<runtime> &owner, HookDefineSpec spec );
        void register_override( const std::shared_ptr<runtime> &owner, HookOverrideSpec spec );
        void register_wrap( const std::shared_ptr<runtime> &owner, HookWrapSpec spec );
        void register_on( const std::shared_ptr<runtime> &owner, HookOnSpec spec );

        void register_task_migration( HookTaskMigrationRule rule );
        const HookTaskMigrationRule *find_task_migration(
            std::string_view old_owner, std::string_view old_handler ) const;

        // TODO(L2-6): delete once all mods migrate off legacy EOC bridges.
        void register_transition_alias(
            const std::shared_ptr<runtime> &owner, HookTransitionAliasSpec spec );
        // TODO(L2-6): delete once all mods migrate off legacy EOC bridges.
        std::optional<HookTransitionResolution> resolve_transition_target(
            std::string_view old_eoc_id, std::string_view kind ) const;

        void set_entry_depth_sink( const std::string &mod_id, sol::protected_function fn );

        void merge_from( const HookRegistry &other );
        void freeze( const std::vector<std::shared_ptr<runtime>> &active_runtimes );
        void clear_lua_refs() noexcept;

        std::optional<std::size_t> slot_of( std::string_view hook_id ) const;
        const ResolvedHook *find_by_slot( std::size_t slot_id ) const;
        const ResolvedHook *find_by_id( std::string_view hook_id ) const;
        const std::vector<ResolvedHook> &resolved_hooks() const noexcept {
            return resolved_;
        }
        bool is_single_state_for( const ResolvedHook &hook,
                                  std::string_view mod_id ) const noexcept;

        sol::table build_frozen_snapshot( const runtime &target ) const;

        std::vector<HookValue> call_slot(
            std::size_t slot_id, runtime &caller, const sol::object &params_obj,
            const std::vector<std::string> &caller_chain = {} );
        std::vector<HookValue> query_slot(
            std::size_t slot_id, runtime &caller, const sol::object &params_obj,
            const std::vector<std::string> &caller_chain = {} );
        bool eval_when_slot(
            std::size_t slot_id, runtime &caller, const sol::object &params_obj,
            const std::vector<std::string> &caller_chain = {} );
        void emit_slot(
            std::size_t slot_id, runtime &caller, const sol::object &params_obj,
            const std::vector<std::string> &caller_chain = {} );

        std::vector<HookValue> dispatch_value_by_id(
            std::string_view hook_id, runtime &caller, const HookValue &params_val );

        std::vector<HookValue> call_eoc_in_mod(
            runtime &caller, std::string_view target_mod_id,
            std::string_view handler_id, const sol::object &payload_obj,
            const std::vector<std::string> &caller_chain = {} );

        [[noreturn]] void throw_depth_error(
            const std::vector<std::string> &extra_chain,
            std::string_view overflow_hook ) const;
        [[noreturn]] void throw_depth_error_for_caller(
            const runtime &caller,
            const std::vector<std::string> &caller_chain,
            std::string_view overflow_hook ) const;

        std::size_t current_depth() const noexcept {
            return call_stack_.size();
        }

    private:
        struct HookCallFrame {
            std::uint64_t frame_id = 0;
            std::string hook_id;
        };

        class CallerLocalFramesGuard
        {
            public:
                CallerLocalFramesGuard(
                    HookRegistry &registry,
                    const runtime &caller,
                    const std::vector<std::string> &caller_chain );
                ~CallerLocalFramesGuard();
                CallerLocalFramesGuard( const CallerLocalFramesGuard & ) = delete;
                CallerLocalFramesGuard &operator=( const CallerLocalFramesGuard & ) = delete;

            private:
                HookRegistry &registry_;
                std::string mod_id_;
                std::size_t prev_depth_ = 0;
                bool has_prev_entry_ = false;
                std::size_t pushed_count_ = 0;
                bool active_ = false;
        };

        void add_transition_alias( HookTransitionAliasSpec spec );
        const ResolvedHook &require_resolved_slot( std::size_t slot_id ) const;
        std::vector<HookValue> invoke_chain(
            const ResolvedHook &hook, std::size_t frame_index, std::uint64_t frame_id,
            std::size_t step_index, const HookValue &params_val );
        std::vector<HookValue> invoke_target_run(
            const ResolvedHook &hook, const HookValue &params_val );
        bool eval_when_value(
            const ResolvedHook &hook, const HookValue &params_val,
            const runtime &caller, const std::vector<std::string> &caller_chain );
        std::string format_chain(
            const std::vector<std::string> &suffix_chain,
            std::string_view tail ) const;
        void push_frame_checked( std::string_view hook_id );
        std::size_t runtime_local_depth_of( std::string_view mod_id ) const noexcept;
        std::vector<std::string> active_frame_chain() const;

        bool frozen_ = false;
        std::size_t next_reg_order_ = 1;
        int purity_depth_ = 0;
        std::uint64_t next_frame_id_ = 1;

        std::map<std::string, HookDefineSpec> defines_;
        std::vector<HookDefineSpec> extra_defines_;
        std::vector<HookOverrideSpec> overrides_;
        std::vector<HookWrapSpec> wraps_;
        std::vector<HookOnSpec> listeners_;
        std::vector<HookTaskMigrationRule> task_migrations_;
        // TODO(L2-6): delete once all mods migrate off legacy EOC bridges.
        std::map<std::string, std::vector<HookTransitionAliasSpec>> transition_aliases_;

        std::map<std::string, sol::protected_function> entry_depth_sinks_;
        std::map<std::string, std::vector<EntrySinkFrame>> entry_sink_frames_;

        std::vector<ResolvedHook> resolved_;
        std::map<std::string, std::size_t> id_to_slot_;
        std::vector<HookCallFrame> call_stack_;
        std::map<std::string, std::size_t> runtime_local_depths_;
};

std::shared_ptr<HookRegistry> ensure_session_hook_registry(
    const std::vector<std::shared_ptr<runtime>> &runtimes,
    ccb::sim::WorldRuntime *world );

std::shared_ptr<HookRegistry> active_hook_registry();

bool hook_dev_checks_enabled();
void require_hook_registry_purity( const HookRegistry *registry, std::string_view op_name );
void require_hook_purity( const runtime *owner, std::string_view op_name );

} // namespace cata::lua_platform

#endif // CATA_ENABLE_LUA_PLATFORM
#endif // CATA_SRC_SCRIPTING_LUA_PLATFORM_HOOK_REGISTRY_H
