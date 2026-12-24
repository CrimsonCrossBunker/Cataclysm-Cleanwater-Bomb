#include "scripting/lua_platform/loader/static_writers.h"

#include <algorithm>
#include <cstdint>
#include <memory>
#include <set>
#include <stdexcept>
#include <system_error>
#include <utility>

#include "domains/systems/cata_path.h"
#include "domains/systems/json_loader.h"
#include "scripting/lua_platform/hook_registry.h"
#include "scripting/lua_platform/lua_error_reporter.h"

#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM

#ifdef __clang__
    #pragma clang diagnostic push
    #pragma clang diagnostic ignored "-Wold-style-cast"
#endif
#if defined(__GNUC__) && !defined(__clang__)
    #pragma GCC diagnostic push
    #pragma GCC diagnostic ignored "-Wold-style-cast"
#endif
extern "C" {
#include <lua.h>
}
#ifdef __clang__
    #pragma clang diagnostic pop
#endif
#if defined(__GNUC__) && !defined(__clang__)
    #pragma GCC diagnostic pop
#endif

#include "domains/systems/cata_scope_helpers.h"
#include "domains/systems/debug.h"
#include "domains/game/init.h"
#include "scripting/lua_platform/lua_platform_content.h"
#include "scripting/lua_platform/lua_platform_runtime_internal.h"
#include "domains/character/martialarts.h"
#include "domains/missions/mission.h"
#include "domains/systems/native_file_path.h"
#include "domains/npc/npc_class.h"
#include "domains/systems/widget.h"

namespace fs = std::filesystem;

namespace cata::lua_platform
{

namespace loader_detail
{

namespace
{
template<typename Writer>
auto static_catalog_definition( const std::string &source, const char *type,
                                static_fb_loader kind, Writer write_fields )
{
    return [&source, type, kind, write_fields]( const sol::table & options ) {
        native_flex_writer json;
        json.start_object();
        json.member( "type", type );
        write_fields( json, options );
        json.end_object();
        emit_static_fb_record( kind, json.finish_bytes(), source );
    };
}

template<typename Writer, typename Loader>
auto tainted_catalog_definition( const std::string &source, const char *type,
                                 Writer write_fields, Loader load )
{
    return [&source, type, write_fields, load]( const sol::table & options ) {
        taint_static_fb_capture();
        native_flex_writer json;
        json.start_object();
        json.member( "type", type );
        write_fields( json, options );
        json.end_object();
        const JsonObject definition = json.finish().get_object();
        invoke_static_fb_loader( load, definition, source );
    };
}
} // namespace

namespace
{

void append_unique_dep( std::vector<std::string> &deps, const std::string &dep )
{
    if( !dep.empty() &&
        std::find( deps.begin(), deps.end(), dep ) == deps.end() ) {
        deps.push_back( dep );
    }
}

void read_modinfo_dependencies(
    const std::filesystem::path &root, std::vector<std::string> &deps )
{
    std::error_code ec;
    const std::filesystem::path modinfo = root / "modinfo.json";
    if( !std::filesystem::is_regular_file( modinfo, ec ) ) {
        return;
    }
    const cata_path cpath( cata_path::root_path::unknown, modinfo );
    const std::optional<JsonValue> parsed = json_loader::from_path_opt( cpath );
    if( !parsed ) {
        return;
    }
    auto collect_from_obj = [&deps]( const JsonObject & obj ) {
        if( !obj.has_array( "dependencies" ) ) {
            obj.allow_omitted_members();
            return;
        }
        for( const std::string dep : obj.get_array( "dependencies" ) ) {
            append_unique_dep( deps, dep );
        }
        obj.allow_omitted_members();
    };
    if( parsed->test_object() ) {
        collect_from_obj( parsed->get_object() );
    } else if( parsed->test_array() ) {
        for( const JsonObject obj : parsed->get_array() ) {
            collect_from_obj( obj );
        }
    }
}

void populate_source_dependencies( const mod_source &resolved, runtime &platform )
{
    platform.mod_dependencies.clear();
    if( resolved.type != mod_source_type::mod ) {
        return;
    }
    std::error_code ec;
    if( std::filesystem::is_regular_file( resolved.root / "mod.lua", ec ) ) {
        mod_definition mod_def;
        std::string mod_err;
        if( read_mod_definition( resolved.root, mod_def, mod_err ) ) {
            for( const std::string &dep : mod_def.dependencies ) {
                append_unique_dep( platform.mod_dependencies, dep );
            }
        }
    }
    read_modinfo_dependencies( resolved.root, platform.mod_dependencies );
}

} // namespace

void clear_runtime_states_hook_refs( std::vector<runtime_state> &states ) noexcept
{
    for( runtime_state &state : states ) {
        if( state.platform && state.platform->hook_registry ) {
            state.platform->hook_registry->clear_lua_refs();
            state.platform->hook_registry.reset();
        }
    }
}

void release_runtime_states( std::vector<runtime_state> &states ) noexcept
{
    clear_runtime_states_hook_refs( states );
    states.clear();
}

void replace_runtime_states( std::vector<runtime_state> &dst,
                             std::vector<runtime_state> src ) noexcept
{
    clear_runtime_states_hook_refs( dst );
    dst = std::move( src );
}

void discard_and_clear_runtime_states( std::vector<runtime_state> &states )
{
    for( auto it = states.rbegin(); it != states.rend(); ++it ) {
        discard_runtime( it->platform );
    }
    release_runtime_states( states );
}

loader_session_state::~loader_session_state()
{
    clear_runtime_states_hook_refs( prepared_states );
    prepared_states.clear();
    clear_runtime_states_hook_refs( active_states );
    active_states.clear();
    clear_runtime_states_hook_refs( baseline_stash.states );
    baseline_stash.states.clear();
}

runtime_state load_source( const mod_source &source,
                           const std::shared_ptr<const std::set<std::string>> &selected_mod_ids,
                           const std::shared_ptr<HookRegistry> &hook_registry,
                           const std::size_t load_index )
{
    const mod_source resolved = resolve_source( source );
    DebugLog( D_WARNING, D_MAIN )
            << "Executing Lua-first Platform Mod entry as trusted executable code "
            << "(with access to the player system): "
            << resolved.entry.generic_u8string();
    runtime_state result;
    result.id = resolved.id;
    result.root = resolved.root;
    result.entry = resolved.entry;
    result.type = resolved.type;
    result.selected_mod_ids = selected_mod_ids;
    result.lua = std::make_unique<sol::state>();
    result.platform = make_runtime( resolved.id, session_state().generation_counter + 1,
                                    *result.lua, resolved.root, nullptr );
    populate_source_dependencies( resolved, *result.platform );
    result.platform->mod_load_index = load_index;
    if( hook_registry ) {
        result.platform->hook_registry = hook_registry;
    }
    initialize_state( *result.lua, resolved.root, result.platform, result.selected_mod_ids,
                      result.type, true );
    // Pause GC while executing the Mod entry script: avoids GC churn during
    // bulk content registration and prevents mid-chain collection of fluent
    // builder userdata whose C++ methods return non-owning *this references.
    lua_State *L = result.lua->lua_state();
    lua_gc( L, LUA_GCSTOP );
    on_out_of_scope restore_gc( [L]() {
        lua_gc( L, LUA_GCCOLLECT );
        lua_gc( L, LUA_GCRESTART );
    } );
    try {
        execute_file( *result.lua, resolved.entry, "Lua-first Mod '" + resolved.id + "' entry" );
    } catch( ... ) {
        if( result.platform && result.platform->hook_registry ) {
            result.platform->hook_registry->clear_lua_refs();
            result.platform->hook_registry.reset();
        }
        throw;
    }
    return result;
}

namespace
{
bool valid_ordered_mod_segment( std::string_view id )
{
    return !id.empty() && id.size() <= 256 &&
           id.find( '#' ) == std::string_view::npos &&
           id.find( '\0' ) == std::string_view::npos;
}

bool valid_ordered_source_id( std::string_view id )
{
    const std::size_t separator = id.find( '#' );
    if( separator != std::string_view::npos ) {
        return valid_ordered_mod_segment( id.substr( 0, separator ) ) &&
               valid_ordered_mod_segment( id.substr( separator + 1 ) );
    }
    return valid_ordered_mod_segment( id );
}

void taint_static_table_factories( sol::state &lua, const sol::table &tbl )
{
    run_lua_factory_hook( lua, R"lua(
return function(t, taint)
    for k, fn in pairs(t) do
        t[k] = function(...)
            taint()
            return fn(...)
        end
    end
end
)lua", tbl, &taint_static_fb_capture );
}

void install_ordered_require_taint_hook( sol::state &lua )
{
    lua["require"] = run_lua_factory_hook( lua, R"lua(
return function(prev_require, taint)
    return function(name)
        if name ~= "ccb" then
            taint()
        end
        return prev_require(name)
    end
end
)lua", lua["require"], &taint_static_fb_capture );
}
void install_ordered_world_and_region_api( sol::table &content, const std::string &source_id )
{
    content.set_function( "define_mapgen", load_static_mapgen );
    content.set_function( "define_external_option", static_catalog_definition(
                              source_id, "EXTERNAL_OPTION", static_fb_loader::external_option,
                              write_static_external_option ) );
    content.set_function( "define_character_modifier", static_catalog_definition(
                              source_id, "character_mod", static_fb_loader::character_modifier,
                              write_static_character_modifier ) );
    content.set_function( "define_ammunition_type", static_catalog_definition(
                              source_id, "ammunition_type", static_fb_loader::ammunition_type,
                              write_static_ammunition_type ) );
    content.set_function( "define_vehicle_part_location", static_catalog_definition(
                              source_id, "vehicle_part_location", static_fb_loader::vehicle_part_location,
                              write_static_vehicle_part_location ) );
    content.set_function( "define_region_settings_river", static_catalog_definition(
                              source_id, "region_settings_river", static_fb_loader::region_settings_river,
                              write_static_region_settings_river ) );
    content.set_function( "define_region_settings_lake", static_catalog_definition(
                              source_id, "region_settings_lake", static_fb_loader::region_settings_lake,
                              write_static_region_settings_lake ) );
    content.set_function( "define_region_settings_ocean", static_catalog_definition(
                              source_id, "region_settings_ocean", static_fb_loader::region_settings_ocean,
                              write_static_region_settings_ocean ) );
    content.set_function( "define_region_settings_ravine", static_catalog_definition(
                              source_id, "region_settings_ravine", static_fb_loader::region_settings_ravine,
                              write_static_region_settings_ravine ) );
    content.set_function( "define_region_settings_forest", static_catalog_definition(
                              source_id, "region_settings_forest", static_fb_loader::region_settings_forest,
                              write_static_region_settings_forest ) );
    content.set_function( "define_region_settings_forest_trail", static_catalog_definition(
                              source_id, "region_settings_forest_trail",
                              static_fb_loader::region_settings_forest_trail,
                              write_static_region_settings_forest_trail ) );
    content.set_function( "define_region_settings_forest_mapgen", static_catalog_definition(
                              source_id, "region_settings_forest_mapgen",
                              static_fb_loader::region_settings_forest_mapgen,
                              write_static_region_settings_forest_mapgen ) );
    content.set_function( "define_region_settings_terrain_furniture", static_catalog_definition(
                              source_id, "region_settings_terrain_furniture",
                              static_fb_loader::region_settings_terrain_furniture,
                              write_static_region_settings_terrain_furniture ) );
    content.set_function( "define_region_terrain_furniture", static_catalog_definition(
                              source_id, "region_terrain_furniture",
                              static_fb_loader::region_terrain_furniture,
                              write_static_region_terrain_furniture ) );
    content.set_function( "define_region_settings_map_extras", static_catalog_definition(
                              source_id, "region_settings_map_extras",
                              static_fb_loader::region_settings_map_extras,
                              write_static_region_settings_map_extras ) );
    content.set_function( "define_monster_attack", static_catalog_definition(
                              source_id, "monster_attack", static_fb_loader::monster_attack,
                              []( native_flex_writer & json, const sol::table & attack ) {
        write_static_monster_attack_fields( json, attack, "attack_type" );
    } ) );
    content.set_function( "define_magic_type", static_catalog_definition(
                              source_id, "magic_type", static_fb_loader::magic_type,
                              write_static_magic_type ) );
    content.set_function( "define_forest_biome_component", static_catalog_definition(
                              source_id, "forest_biome_component", static_fb_loader::forest_biome_component,
                              write_static_forest_biome_component ) );
    content.set_function( "define_forest_biome_mapgen", static_catalog_definition(
                              source_id, "forest_biome_mapgen", static_fb_loader::forest_biome_mapgen,
                              write_static_forest_biome_mapgen ) );
    content.set_function( "define_map_extra", static_catalog_definition(
                              source_id, "map_extra", static_fb_loader::map_extra,
                              write_static_map_extra ) );
    content.set_function( "define_map_extra_collection", static_catalog_definition(
                              source_id, "map_extra_collection", static_fb_loader::map_extra_collection,
                              write_static_map_extra_collection ) );
    content.set_function( "define_trait_migration", static_catalog_definition(
                              source_id, "TRAIT_MIGRATION", static_fb_loader::trait_migration,
                              write_static_trait_migration ) );
    content.set_function( "define_camp_migration", static_catalog_definition(
                              source_id, "camp_migration", static_fb_loader::camp_migration,
                              write_static_camp_migration ) );
    content.set_function( "define_mod_migration", static_catalog_definition(
                              source_id, "mod_migration", static_fb_loader::mod_migration,
                              write_static_mod_migration ) );
    content.set_function( "define_climate_station", static_catalog_definition(
                              source_id, "regional_climate_station", static_fb_loader::climate_station,
                              write_static_climate_station ) );
    content.set_function( "define_ascii_art", static_catalog_definition(
                              source_id, "ascii_art", static_fb_loader::ascii_art,
                              write_static_ascii_art ) );
    content.set_function( "define_city_building", static_catalog_definition(
                              source_id, "city_building", static_fb_loader::city_building,
                              write_static_fixed_overmap_layout ) );
    content.set_function( "define_fixed_overmap_special", static_catalog_definition(
                              source_id, "overmap_special", static_fb_loader::overmap_special,
                              write_static_fixed_overmap_special ) );
    content.set_function( "define_mutable_overmap_special", static_catalog_definition(
                              source_id, "overmap_special", static_fb_loader::overmap_special,
                              write_static_mutable_overmap_special ) );
}

void install_ordered_catalog_and_tile_api( sol::table &content, const std::string &source_id )
{
    content.set_function( "define_pet_slot", static_catalog_definition(
                              source_id, "pet_slot", static_fb_loader::pet_slot,
                              write_static_pet_slot ) );
    content.set_function( "define_riding_config", static_catalog_definition(
                              source_id, "riding_config", static_fb_loader::riding_config,
                              write_static_riding_config ) );
    content.set_function( "define_ter_furn_migration", static_catalog_definition(
                              source_id, "ter_furn_migration", static_fb_loader::ter_furn_migration,
                              write_static_ter_furn_migration ) );
    content.set_function( "define_recipe_category", static_catalog_definition(
                              source_id, "recipe_category", static_fb_loader::recipe_category,
                              write_static_recipe_category ) );
    content.set_function( "define_addiction_type", static_catalog_definition(
                              source_id, "addiction_type", static_fb_loader::addiction_type,
                              write_static_addiction_type ) );
    content.set_function( "define_weakpoint_set", [&source_id]( const sol::table & options ) {
        taint_static_fb_capture();
        load_static_weakpoint_set( options, source_id );
    } );
    content.set_function( "define_monster_faction", static_catalog_definition(
                              source_id, "MONSTER_FACTION", static_fb_loader::monster_faction,
                              write_static_monster_faction ) );
    content.set_function( "define_mutation_type", static_catalog_definition(
                              source_id, "mutation_type", static_fb_loader::mutation_type,
                              write_static_mutation_type ) );
    content.set_function( "define_trait_group", static_catalog_definition(
                              source_id, "trait_group", static_fb_loader::trait_group,
                              write_static_trait_group ) );
    content.set_function( "define_fault", static_catalog_definition(
                              source_id, "fault", static_fb_loader::fault,
                              write_static_fault ) );
    content.set_function( "define_fault_fix", static_catalog_definition(
                              source_id, "fault_fix", static_fb_loader::fault_fix,
                              write_static_fault_fix ) );
    content.set_function( "define_vehicle_group", static_catalog_definition(
                              source_id, "vehicle_group", static_fb_loader::vehicle_group,
                              write_static_vehicle_group ) );
    content.set_function( "define_construction", static_catalog_definition(
                              source_id, "construction", static_fb_loader::construction,
                              write_static_construction ) );
    content.set_function( "define_harvest", static_catalog_definition(
                              source_id, "harvest", static_fb_loader::harvest,
                              write_static_harvest ) );
    content.set_function( "define_widget", tainted_catalog_definition(
                              source_id, "widget", write_static_widget, widget::load_widget ) );
    content.set_function( "define_field_type", static_catalog_definition(
                              source_id, "field_type", static_fb_loader::field_type,
                              write_static_field_type ) );
    content.set_function( "define_terrain", static_catalog_definition(
                              source_id, "terrain", static_fb_loader::terrain,
                              write_static_tile_terrain ) );
    content.set_function( "define_furniture", static_catalog_definition(
                              source_id, "furniture", static_fb_loader::furniture,
                              write_static_tile_furniture ) );
    content.set_function( "define_trap", static_catalog_definition(
                              source_id, "trap", static_fb_loader::trap,
                              write_static_trap ) );
    content.set_function( "define_proficiency_category", static_catalog_definition(
                              source_id, "proficiency_category", static_fb_loader::proficiency_category,
                              write_static_proficiency_category ) );
    content.set_function( "define_proficiency", static_catalog_definition(
                              source_id, "proficiency", static_fb_loader::proficiency,
                              write_static_proficiency ) );
    content.set_function( "define_item_action", static_catalog_definition(
                              source_id, "item_action", static_fb_loader::item_action,
                              write_static_named_definition ) );
    content.set_function( "define_start_location", static_catalog_definition(
                              source_id, "start_location", static_fb_loader::start_location,
                              write_static_start_location ) );
    content.set_function( "define_mission", tainted_catalog_definition(
                              source_id, "mission_definition", [&source_id]( native_flex_writer & json,
                                      const sol::table & options ) {
        write_static_mission( json, options, source_id );
    }, mission_type::load_mission_type ) );
}

void install_ordered_character_and_entity_api( sol::table &content, const std::string &source_id )
{
    content.set_function( "define_scenario", static_catalog_definition(
                              source_id, "scenario", static_fb_loader::scenario,
                              write_static_scenario ) );
    content.set_function( "define_profession", static_catalog_definition(
                              source_id, "profession", static_fb_loader::profession,
                              write_static_profession ) );
    content.set_function( "define_vehicle_part", static_catalog_definition(
                              source_id, "vehicle_part", static_fb_loader::vehicle_part,
                              write_static_vehicle_part ) );
    content.set_function( "define_vehicle", static_catalog_definition(
                              source_id, "vehicle", static_fb_loader::vehicle,
                              write_static_vehicle ) );
    content.set_function( "define_spell", static_catalog_definition(
                              source_id, "SPELL", static_fb_loader::spell,
                              [&source_id]( native_flex_writer & json, const sol::table & options ) {
        write_static_spell( json, options, source_id );
    } ) );
    content.set_function( "define_technique", static_catalog_definition(
                              source_id, "technique", static_fb_loader::technique,
                              write_static_technique ) );
    content.set_function( "define_martial_art", static_catalog_definition(
                              source_id, "martial_art", static_fb_loader::martial_art,
                              write_static_martial_art ) );
    content.set_function( "define_achievement", static_catalog_definition(
                              source_id, "achievement", static_fb_loader::achievement,
                              write_static_achievement ) );
    content.set_function( "define_conduct", static_catalog_definition(
                              source_id, "conduct", static_fb_loader::achievement,
                              write_static_achievement ) );
    content.set_function( "set_martial_art_handler",
                          [&source_id]( const std::string & id, const std::string & phase, const std::string & handler ) {
        taint_static_fb_capture();
        set_ordered_martial_art_handler( matype_id( id ), phase, source_id, handler );
    } );
    content.set_function( "define_npc", static_catalog_definition(
                              source_id, "npc", static_fb_loader::npc,
                              write_static_npc ) );
    content.set_function( "define_npc_class", tainted_catalog_definition(
                              source_id, "npc_class", [&source_id]( native_flex_writer & json, const sol::table & options ) {
        write_static_npc_class( json, options, source_id );
    }, npc_class::load_npc_class ) );
}

void install_ordered_dynamic_record_api( sol::table &content, const std::string &source_id )
{
    content.set_function( "gendered_line", static_gendered_dialogue_line );
    content.set_function( "define_dialogue_topic", [&source_id]( const sol::table & options ) {
        taint_static_fb_capture();
        load_static_dialogue_topic( options, source_id );
    } );
    content.set_function( "define_item", [&source_id]( const sol::table & options ) {
        load_static_item( options, source_id );
    } );
    content.set_function( "define_mutation", [&source_id]( const sol::table & options ) {
        load_static_mutation( options, source_id );
    } );
    content.set_function( "define_monster", [&source_id]( const sol::table & options ) {
        load_static_monster( options, source_id );
    } );
    content.set_function( "define_mapgen_palette", [&source_id]( const sol::table & options ) {
        load_static_mapgen_palette( options, source_id );
    } );
    content.set_function( "define_overmap_terrain", [&source_id]( const sol::table & options ) {
        load_static_overmap_terrain( options, source_id, false );
    } );
    content.set_function( "patch_overmap_terrain", [&source_id]( const sol::table & options ) {
        load_static_overmap_terrain( options, source_id, true );
    } );
}
} // namespace

void install_ordered_data_api( sol::state &lua, sol::table &content,
                               const std::string &source_id,
                               const std::set<std::string> &selected_mod_ids )
{
    content.set_function( "is_mod_active", [&selected_mod_ids]( const std::string & id ) {
        taint_static_fb_capture();
        return selected_mod_ids.count( id ) != 0;
    } );
    install_ordered_world_and_region_api( content, source_id );
    install_ordered_catalog_and_tile_api( content, source_id );
    install_ordered_character_and_entity_api( content, source_id );
    install_static_dialogue_predicates( lua, content, source_id );
    install_static_widget_conditions( lua, content );
    install_static_dialogue_actions( lua, content, source_id );
    taint_static_table_factories( lua, content["dialogue_predicates"] );
    taint_static_table_factories( lua, content["widget_conditions"] );
    taint_static_table_factories( lua, content["dialogue_actions"] );
    install_ordered_dynamic_record_api( content, source_id );
}

} // namespace loader_detail

struct ordered_data_session::impl {
    fs::path canonical_root;
    fs::path cwd_root;
    std::string current_source_id;
    std::set<std::string> selected_mod_ids;
    mod_source_type source_type = mod_source_type::mod;
    std::size_t files_executed = 0;
    // Destroy Lua state before current_source_id / selected_mod_ids captured by lambdas.
    std::unique_ptr<sol::state> lua;
    sol::table env_mt;

    impl( const std::string &mod_id, const fs::path &root,
          const std::set<std::string> &selected, mod_source_type type ) {
        if( !loader_detail::valid_ordered_source_id( mod_id ) ) {
            throw std::runtime_error( "Invalid Lua-first Mod id '" + mod_id + "'" );
        }
        std::error_code ec;
        canonical_root = fs::canonical( root, ec );
        if( ec || !fs::is_directory( canonical_root, ec ) || ec ) {
            throw std::runtime_error( "Cannot resolve Lua-first Mod root for '" + mod_id + "'" );
        }
        cwd_root = fs::current_path( ec );
        current_source_id = mod_id;
        selected_mod_ids = selected;
        source_type = type;
    }

    sol::state &ensure_lua_initialized() {
        if( lua ) {
            return *lua;
        }
        auto state = std::make_unique<sol::state>();
        initialize_state( *state, canonical_root, nullptr, nullptr, source_type, true );
        const sol::table package = ( *state )["package"];
        const sol::table loaded = package["loaded"];
        sol::table ccb = loaded["ccb"];
        sol::table content = ccb["content"];
        loader_detail::install_ordered_data_api( *state, content, current_source_id, selected_mod_ids );
        loader_detail::install_ordered_require_taint_hook( *state );
        env_mt = state->create_table();
        env_mt["__index"] = state->globals();
        lua_gc( state->lua_state(), LUA_GCSTOP );
        lua = std::move( state );
        return *lua;
    }

    fs::path resolve_entry( const std::string &source_id, const fs::path &entry ) const {
        fs::path resolved_entry;
        if( entry.is_absolute() ) {
            resolved_entry = entry.lexically_normal();
        } else {
            fs::path cwd_candidate = ( cwd_root / entry ).lexically_normal();
            if( loader_detail::path_is_within( cwd_candidate, canonical_root ) ) {
                resolved_entry = std::move( cwd_candidate );
            } else {
                resolved_entry = ( canonical_root / entry ).lexically_normal();
            }
        }
        std::error_code ec;
        if( !loader_detail::path_is_within( resolved_entry, canonical_root ) ) {
            resolved_entry = fs::canonical( entry, ec );
            if( ( ec || !loader_detail::path_is_within( resolved_entry, canonical_root ) ) &&
                !entry.is_absolute() ) {
                ec.clear();
                resolved_entry = fs::canonical( canonical_root / entry, ec );
            }
            if( ec || !loader_detail::path_is_within( resolved_entry, canonical_root ) ) {
                throw std::runtime_error( "Lua-first Mod entry for '" + source_id +
                                          "' escapes its root or cannot be resolved" );
            }
        }
        if( !fs::is_regular_file( resolved_entry, ec ) || ec ) {
            throw std::runtime_error( "Lua-first Mod entry for '" + source_id +
                                      "' is not a regular file" );
        }
        return resolved_entry;
    }

    void load_file( const std::string &source_id, const fs::path &entry ) {
        if( source_id != current_source_id && !loader_detail::valid_ordered_source_id( source_id ) ) {
            throw std::runtime_error( "Invalid Lua-first Mod id '" + source_id + "'" );
        }
        const fs::path resolved_entry = resolve_entry( source_id, entry );
        current_source_id = source_id;
        const std::string previous_mod_id = loader_detail::active_ordered_mod_id();
        loader_detail::set_active_ordered_mod_id( source_id );
        on_out_of_scope restore_mod_id( [&]() {
            loader_detail::set_active_ordered_mod_id( previous_mod_id );
        } );

        const fs::path disk_path = native_file_path( resolved_entry );
        std::uint64_t src_size = 0;
        std::int64_t src_mtime_ms = 0;
        bool is_regular = false;
        const bool have_stat = loader_detail::stat_lua_file( disk_path, src_size, src_mtime_ms,
            is_regular ) &&
                               is_regular;
        if( have_stat ) {
            DynamicDataLoader::get_instance().record_loaded_content_file(
                source_id, disk_path, src_size, src_mtime_ms );
        }
        const std::string path_key = resolved_entry.generic_u8string();
        if( have_stat &&
            loader_detail::try_replay_static_fb( source_id, path_key, src_size, src_mtime_ms ) ) {
            return;
        }

        sol::state &lua_ref = ensure_lua_initialized();
        loader_detail::static_fb_capture_scope capture;

        const auto make_context = [&source_id]() {
            return "Lua-first data entry for '" + source_id + "'";
        };
        sol::load_result loaded = loader_detail::load_platform_file( lua_ref, resolved_entry, false );
        if( !loaded.valid() ) {
            const sol::error error = loaded;
            throw std::runtime_error( make_context() + " [" + resolved_entry.generic_u8string() + "]: " +
                                      error.what() );
        }
        sol::protected_function script = loaded;
        sol::table env = lua_ref.create_table();
        env[sol::metatable_key] = env_mt;
        lua_State *L = lua_ref.lua_state();
        script.push( L );
        env.push( L );
        if( lua_setupvalue( L, -2, 1 ) == nullptr ) {
            lua_pop( L, 1 );
        }
        lua_pop( L, 1 );
        sol::protected_function_result result = detail::call_protected_with_traceback( script );
        if( !result.valid() ) {
            const sol::error error = result;
            throw std::runtime_error( make_context() + " [" + resolved_entry.generic_u8string() + "]: " +
                                      error.what() );
        }
        if( have_stat ) {
            capture.commit_if_cacheable( source_id, path_key, src_size, src_mtime_ms );
        }
        if( ( ++files_executed & 127U ) == 0 ) {
            lua_gc( L, LUA_GCCOLLECT );
        }
    }
};

ordered_data_session::ordered_data_session( const std::string &mod_id, const fs::path &root,
        const std::set<std::string> &selected_mod_ids, mod_source_type type )
    : pimpl_( std::make_unique<impl>( mod_id, root, selected_mod_ids, type ) )
{
}

ordered_data_session::~ordered_data_session() = default;
ordered_data_session::ordered_data_session( ordered_data_session && ) noexcept = default;
ordered_data_session &ordered_data_session::operator=( ordered_data_session && ) noexcept = default;

void ordered_data_session::load_file( const std::string &source_id, const fs::path &entry )
{
    pimpl_->load_file( source_id, entry );
}

} // namespace cata::lua_platform

#endif // CATA_ENABLE_LUA_PLATFORM
