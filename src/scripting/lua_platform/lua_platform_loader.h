#pragma once
#ifndef CATA_SRC_LUA_PLATFORM_LOADER_H
#define CATA_SRC_LUA_PLATFORM_LOADER_H

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <vector>

#include "domains/systems/mod_world_option.h"
#include "domains/systems/translation.h"

class JsonObject;
struct mutation_branch;

namespace cata
{
class event;
} // namespace cata

namespace ccb::sim
{
class WorldRuntime;
} // namespace ccb::sim

namespace cata::lua_platform
{

constexpr int platform_version = 1;

constexpr bool is_enabled() noexcept
{
#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM
    return true;
#else
    return false;
#endif
}

/** Native metadata returned by a Platform Mod's optional mod.lua. */
struct mod_definition {
    std::string id;
    std::string name;
    std::string version;
    std::string entry = "main.lua";
    std::string data_path;
    std::vector<std::string> dependencies;
    std::vector<std::string> authors;
    std::string description;
    std::optional<translation> localized_name;
    std::optional<translation> localized_description;
    std::string category;
    std::optional<std::vector<std::string>> conflicts;
    std::optional<std::vector<std::string>> maintainers;
    std::optional<std::vector<std::string>> loading_images;
    std::optional<bool> disable_other_loading_screens;
    std::optional<bool> obsolete;
    mod_world_options world_options;
    mod_interaction_world_options interaction_world_options;
    bool core = false;
    bool load_with_data = false;
    bool ordered_data_files = false;

    bool id_set = false;
    bool name_set = false;
    bool version_set = false;
    bool entry_set = false;
    bool dependencies_set = false;
    bool authors_set = false;
    bool description_set = false;
    bool category_set = false;
    bool core_set = false;
};

enum class mod_source_type : int {
    mod,
    core_content,
    interaction_content
};

/** A Platform source. Paths must already be confined to root. */
struct mod_source {
    std::string id;
    std::filesystem::path root;
    std::filesystem::path entry;
    mod_source_type type = mod_source_type::mod;
};

/** Apply optional root/main.lua static definitions before a world is selected.
 * The entry exposes ccb.content and keeps its definitions alive in the native registries.
 */
void load_core_content( const std::filesystem::path &root );

/** Execute a Mod's static entry at the native data load position. */
void load_mod_content_with_data( const mod_source &source,
                                 const std::set<std::string> &selected_mod_ids );

/** Flush any newly compiled Lua 5.4 bytecode chunks to the disk pack cache. */
void flush_bytecode_cache();

/** Flush any newly captured static FlexBuffer ordered-data packs to disk. */
void flush_static_fb_cache();

/** Reusable ordered-.data.lua session sharing one Lua VM and batching GC across files. */
class ordered_data_session
{
    public:
        ordered_data_session( const std::string &mod_id,
                              const std::filesystem::path &root,
                              const std::set<std::string> &selected_mod_ids,
                              mod_source_type type = mod_source_type::mod );
        ~ordered_data_session();
        ordered_data_session( const ordered_data_session & ) = delete;
        ordered_data_session &operator=( const ordered_data_session & ) = delete;
        ordered_data_session( ordered_data_session && ) noexcept;
        ordered_data_session &operator=( ordered_data_session && ) noexcept;

        void load_file( const std::string &source_id, const std::filesystem::path &entry );

    private:
        struct impl;
        std::unique_ptr<impl> pimpl_;
};

/** Bind the private lifecycle metadata of a mutation defined in ordered Lua data. */
void bind_ordered_mutation_lifecycle( mutation_branch &definition, const JsonObject &object,
                                      std::string_view source );

/** Execute root/mod.lua and require exactly one native ccb.ModDefinition result.
 * This executes trusted code, including external/native modules. User-facing
 * callers must present the execution-risk notice before invoking discovery;
 * the low-level loader cannot assume an initialized UI or prompt safely.
 */
bool read_mod_definition( const std::filesystem::path &root, mod_definition &result,
                          std::string &error );

/**
 * Execute every entry in fresh per-Mod states.  Successful states remain candidates
 * until commit_prepared_mods() or discard_prepared_mods() is called.
 * Place interaction content after ordinary Mod entries in native load order.
 * selected_mod_ids includes selected data-only Mods, which have no Lua source.
 */
bool prepare_mods( const std::vector<mod_source> &sources, std::string &error,
                   const std::set<std::string> &selected_mod_ids = {} );

/** Validate and inject every prepared native definition before global finalization. */
bool apply_prepared_content( std::string &error, ccb::sim::WorldRuntime *world );
// STEP3-LEGACY-WRAPPER (LF-ONLY)
bool apply_prepared_content( std::string &error );

/** Confirm global finalization retained every prepared native definition. */
bool validate_finalized_prepared_content( std::string &error );

/** Replace the active Platform states with the last completely prepared candidate. */
void commit_prepared_mods( ccb::sim::WorldRuntime *world );
// STEP3-LEGACY-WRAPPER (LF-ONLY)
void commit_prepared_mods();

/** Drop the last candidate without changing the active Platform states. */
void discard_prepared_mods();

/** Execute entries in isolated candidate states and always discard them. */
bool validate_mods( const std::vector<mod_source> &sources, std::string &error );

/** Destroy active and candidate states. */
void shutdown();

/** Test-harness hooks: preserve the initial loaded mod session across test cases. */
void protect_baseline_session_for_tests( ccb::sim::WorldRuntime *world );
// STEP3-LEGACY-WRAPPER (LF-ONLY)
void protect_baseline_session_for_tests();
void restore_baseline_session_for_tests();
void release_baseline_session_for_tests();

/** IDs whose entry states are currently active, in dependency/load order. */
std::vector<std::string> loaded_mod_ids();

/** Read-only runtime health snapshot for one loaded Lua Mod state. */
struct mod_runtime_stats {
    std::string mod_id;
    std::size_t lua_memory_kb = 0;
    std::size_t lua_memory_bytes = 0;
    std::size_t registered_handlers = 0;
    std::size_t registered_hooks = 0;
    std::size_t pending_persistent_tasks = 0;
};

/** Collect read-only memory, handler, hook, and task statistics for active Lua Mods. */
std::vector<mod_runtime_stats> collect_runtime_stats();

/**
 * Run a single Lua GC step or full collection for @p mod_id (or "*" for all active Mods).
 * Rejects execution while a reload is active or Lua code is on the target state's call stack.
 */
bool run_lua_gc( const std::string &mod_id, bool full_collect,
                 std::size_t &before_bytes, std::size_t &after_bytes, std::string &error );

/** Whether the prepared candidate, or otherwise the active runtime, handles this concrete OMT. */
bool has_primary_mapgen_for( std::string_view terrain_id );

/** Deterministic fingerprint of the currently prepared static definitions. */
std::string prepared_content_fingerprint();

/**
 * Re-execute active entries and swap runtime registrations only when their
 * static content fingerprint is unchanged.  A changed fingerprint returns
 * false with `requires_full_data_reload` in @p error. Reentrant calls while
 * an active Mod is executing Lua, or another reload is replacing registrations,
 * are rejected before touching its state.
 */
bool reload_active_mods( std::string &error );

/**
 * Re-execute active entries in fresh isolated Lua states for a clean-slate
 * world setup when finalized native content is unchanged. Unlike
 * reload_active_mods(), this discards previous session state/tasks/handles.
 */
bool reset_active_mods_for_world_setup( ccb::sim::WorldRuntime *world, std::string &error );

/**
 * Run an explicitly submitted console chunk in an existing Mod state. This is
 * not a sandbox or a transaction: changes survive a later script error.
 * Output captures print(...) lines and describes up to 16 return values,
 * expanding nested non-cyclic tables safely (depth <= 2, at most 20 raw fields
 * per table) without invoking metamethods.
 */
bool execute_console( const std::string &mod_id, const std::string &source,
                      std::string &output, std::string &error );

/** Activate world-bound services and load engine-owned Platform sidecars. */
void on_world_load_started();
void on_world_ready( bool new_game, ccb::sim::WorldRuntime *world,
                     const std::function<void()> &finish_native_load = {} );
// STEP3-LEGACY-WRAPPER (LF-ONLY)
void on_world_ready( bool new_game, const std::function<void()> &finish_native_load = {} );
void on_restored_avatar_event( const cata::event &event );

/** Dispatch the synchronous pre-save lifecycle hook. */
void before_save();

/** Persist Platform character/world state and named tasks. */
bool save_persistent_state( ccb::sim::WorldRuntime *world, std::string &error );

/** Report the final save outcome to lifecycle subscribers. */
void after_save( bool success, std::string_view error );

/** Run due named persistent tasks at the current game turn. */
void on_turn();

} // namespace cata::lua_platform

#endif // CATA_SRC_LUA_PLATFORM_LOADER_H
