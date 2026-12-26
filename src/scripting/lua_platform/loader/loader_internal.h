#pragma once
#ifndef CATA_SRC_SCRIPTING_LUA_PLATFORM_LOADER_LOADER_INTERNAL_H
#define CATA_SRC_SCRIPTING_LUA_PLATFORM_LOADER_LOADER_INTERNAL_H

#include <cstddef> // IWYU pragma: export
#include <cstdint> // IWYU pragma: export
#include <filesystem> // IWYU pragma: export
#include <memory> // IWYU pragma: export
#include <optional> // IWYU pragma: export
#include <set> // IWYU pragma: export
#include <stdexcept> // IWYU pragma: export
#include <string> // IWYU pragma: export
#include <string_view> // IWYU pragma: export
#include <utility> // IWYU pragma: export
#include <vector> // IWYU pragma: export

#include "domains/systems/json.h" // IWYU pragma: export
#include "scripting/lua_platform/lua_platform_loader.h" // IWYU pragma: export
#include "scripting/lua_platform/lua_platform_runtime.h" // IWYU pragma: export
#include "scripting/lua_platform/lua_platform_sol.h" // IWYU pragma: export

namespace cata::lua_platform
{

class HookRegistry;

void install_mod_definition( sol::table &ccb );
void initialize_state( sol::state &lua, const std::filesystem::path &requested_root,
                       const std::shared_ptr<runtime> &platform = nullptr,
                       const std::shared_ptr<const std::set<std::string>> &selected_mod_ids = nullptr,
                       mod_source_type type = mod_source_type::mod,
                       bool root_is_canonical = false );

namespace loader_detail
{

struct runtime_state {
    std::string id;
    std::filesystem::path root;
    std::filesystem::path entry;
    mod_source_type type = mod_source_type::mod;
    std::unique_ptr<sol::state> lua;
    std::shared_ptr<runtime> platform;
    std::shared_ptr<const std::set<std::string>> selected_mod_ids;
};

struct test_baseline_stash {
    bool enabled = false;
    bool stashed = false;
    std::vector<runtime_state> states;
    std::size_t generation_counter = 0;
};

struct loader_session_state {
    loader_session_state() = default;
    ~loader_session_state();

    std::vector<runtime_state> active_states;
    std::vector<runtime_state> prepared_states;
    test_baseline_stash baseline_stash;
    bool candidate_is_prepared = false;
    bool candidate_content_is_applied = false;
    bool candidate_content_is_finalized = false;
    bool script_reload_in_progress = false;
    std::size_t generation_counter = 0;
    std::shared_ptr<void> bytecode_cache;
};

void clear_runtime_states_hook_refs( std::vector<runtime_state> &states ) noexcept;
void release_runtime_states( std::vector<runtime_state> &states ) noexcept;
void replace_runtime_states( std::vector<runtime_state> &dst,
                             std::vector<runtime_state> src ) noexcept;
void discard_and_clear_runtime_states( std::vector<runtime_state> &states );

loader_session_state &session_state();
std::shared_ptr<void> make_bytecode_cache_store();
std::string active_ordered_mod_id();
void set_active_ordered_mod_id( std::string id );

struct file_execution_result {
    int return_count = 0;
    std::optional<sol::object> first;
};

enum class static_fb_loader : std::uint16_t {
    mapgen = 0,
    mapgen_palette,
    item,
    mutation,
    monster,
    overmap_terrain,
    external_option,
    character_modifier,
    ammunition_type,
    vehicle_part_location,
    region_settings_river,
    region_settings_lake,
    region_settings_ocean,
    region_settings_ravine,
    region_settings_forest,
    region_settings_forest_trail,
    region_settings_forest_mapgen,
    region_settings_terrain_furniture,
    region_terrain_furniture,
    region_settings_map_extras,
    monster_attack,
    magic_type,
    forest_biome_component,
    forest_biome_mapgen,
    map_extra,
    map_extra_collection,
    trait_migration,
    camp_migration,
    mod_migration,
    climate_station,
    ascii_art,
    city_building,
    overmap_special,
    pet_slot,
    riding_config,
    ter_furn_migration,
    recipe_category,
    addiction_type,
    monster_faction,
    mutation_type,
    trait_group,
    fault,
    fault_fix,
    vehicle_group,
    construction,
    harvest,
    field_type,
    terrain,
    furniture,
    trap,
    proficiency_category,
    proficiency,
    item_action,
    start_location,
    scenario,
    profession,
    vehicle_part,
    vehicle,
    spell,
    technique,
    martial_art,
    achievement,
    npc,
    count
};

class static_fb_capture_scope
{
    public:
        static_fb_capture_scope();
        ~static_fb_capture_scope();

        static_fb_capture_scope( const static_fb_capture_scope & ) = delete;
        static_fb_capture_scope &operator=( const static_fb_capture_scope & ) = delete;

        void commit_if_cacheable( const std::string &source_id, const std::string &path_key,
                                  std::uint64_t src_size, std::int64_t src_mtime_ms );

        struct state;

    private:
        static state *active_capture();
        static state *swap_active_capture( state *next );
        friend void taint_static_fb_capture();
        friend void emit_static_fb_record( static_fb_loader kind,
                                           std::vector<std::uint8_t> bytes,
                                           const std::string &source );
        std::unique_ptr<state> state_;
        state *previous_ = nullptr;
};

bool path_is_within( const std::filesystem::path &path,
                     const std::filesystem::path &directory );
std::optional<std::filesystem::path> resolve_local_module(
    const std::filesystem::path &root, const std::string &module_name );
mod_source resolve_source( const mod_source &source );

std::size_t checked_dense_array_size( const sol::table &values, const std::string &label,
                                      std::size_t maximum_entries );
std::vector<std::string> bounded_string_array(
    const sol::table &values, std::string_view field,
    std::size_t maximum_entries = 256,
    std::string_view context = "ModDefinition" );
mod_world_options read_world_options( const sol::table &values );
mod_interaction_world_options read_interaction_world_options( const sol::table &values );
sol::table write_world_options( sol::state_view lua, const mod_world_options &options );
void set_mod_text( const sol::object &value, const char *key, std::string &raw,
                   std::optional<translation> &localized, bool &was_set );
mod_definition make_mod_definition( const sol::table &values );

bool stat_lua_file( const std::filesystem::path &disk_path, std::uint64_t &size_out,
                    std::int64_t &mtime_ms_out, bool &is_regular_out );
void flush_disk_bytecode_pack();
sol::load_result load_platform_file( sol::state &lua, const std::filesystem::path &path,
                                     bool record_in_content_fingerprint = true );
file_execution_result execute_file( sol::state &lua, const std::filesystem::path &path,
                                    const std::string &context );

void taint_static_fb_capture();
void flush_disk_static_fb_pack();
void emit_static_fb_record( static_fb_loader kind, std::vector<std::uint8_t> bytes,
                            const std::string &source );
bool try_replay_static_fb( const std::string &source_id, const std::string &path_key,
                           std::uint64_t src_size, std::int64_t src_mtime_ms );
void dispatch_static_fb_loader( static_fb_loader kind, const JsonObject &definition,
                                const std::string &source );

template<typename Loader>
void invoke_static_fb_loader( Loader load, const JsonObject &definition, const std::string &source )
{
    static_cast<void>( definition.get_string( "type" ) );
    if constexpr( std::is_invocable_v<Loader, const JsonObject &, const std::string &> ) {
        load( definition, source );
    } else {
        load( definition );
    }
}

runtime_state load_source(
    const mod_source &source,
    const std::shared_ptr<const std::set<std::string>> &selected_mod_ids,
    const std::shared_ptr<HookRegistry> &hook_registry = nullptr,
    std::size_t load_index = 0 );
void install_ordered_data_api( sol::state &lua, sol::table &content,
                               const std::string &source_id,
                               const std::set<std::string> &selected_mod_ids );

template<typename... Args>
sol::function run_lua_factory_hook( sol::state &lua, const char *chunk, Args &&...args )
{
    sol::load_result wrapper = lua.load( chunk );
    if( !wrapper.valid() ) {
        const sol::error err = wrapper;
        throw std::runtime_error( err.what() );
    }
    sol::protected_function factory = wrapper;
    sol::protected_function_result factory_result = factory();
    if( !factory_result.valid() ) {
        const sol::error err = factory_result;
        throw std::runtime_error( err.what() );
    }
    sol::protected_function wrap = factory_result.get<sol::protected_function>();
    sol::protected_function_result applied = wrap( std::forward<Args>( args )... );
    if( !applied.valid() ) {
        const sol::error err = applied;
        throw std::runtime_error( err.what() );
    }
    if( applied.return_count() > 0 ) {
        return applied.get<sol::function>();
    }
    return sol::function{};
}

} // namespace loader_detail
} // namespace cata::lua_platform

#endif // CATA_SRC_SCRIPTING_LUA_PLATFORM_LOADER_LOADER_INTERNAL_H
