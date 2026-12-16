#include "scripting/lua_platform/loader/loader_internal.h"

#include "scripting/lua_platform/hook_registry.h"

#include <algorithm>
#include <cstdint>
#include <exception>
#include <functional>
#include <iomanip>
#include <limits>
#include <memory>
#include <set>
#include <sstream>
#include <stdexcept>
#include <system_error>
#include <utility>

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

#include "domains/systems/achievement.h"
#include "domains/systems/achievement_internal.h"
#include "domains/character/addiction.h"
#include "domains/worldgen/ascii_art.h"
#include "domains/character/bionics.h"
#include "domains/character/bodypart.h"
#include "domains/systems/cata_scope_helpers.h"
#include "domains/systems/catacharset.h"
#include "domains/character/character_modifier.h"
#include "domains/crafting/construction.h"
#include "domains/crafting/construction_group.h"
#include "domains/combat/damage.h"
#include "domains/systems/debug.h"
#include "domains/items/fault.h"
#include "domains/map/field_type.h"
#include "domains/items/flag.h"
#include "domains/map/gates.h"
#include "domains/systems/generic_factory.h"
#include "domains/game/init.h"
#include "domains/items/harvest.h"
#include "domains/items/item_factory.h"
#include "domains/systems/json.h"
#include "scripting/lua_platform/lua_platform_content.h"
#include "scripting/lua_platform/lua_platform_runtime.h"
#include "scripting/lua_platform/lua_platform_runtime_internal.h"
#include "sim/world/world_runtime.h"
#include "domains/systems/magic.h"
#include "domains/systems/magic_enchantment.h"
#include "domains/systems/magic_ter_furn_transform.h"
#include "domains/systems/magic_type.h"
#include "domains/map/map_extras.h"
#include "domains/map/mapdata.h"
#include "domains/character/martialarts.h"
#include "domains/items/material.h"
#include "domains/missions/mission.h"
#include "domains/creatures/monfaction.h"
#include "domains/creatures/mtype.h"
#include "domains/character/mutation.h"
#include "domains/npc/npc_class.h"
#include "domains/worldgen/omdata.h"
#include "domains/worldgen/overmap_connection.h"
#include "domains/worldgen/overmap_location.h"
#include "domains/systems/profession.h"
#include "domains/character/proficiency.h"
#include "domains/crafting/recipe_dictionary.h"
#include "domains/worldgen/regional_settings.h"
#include "domains/systems/scenario.h"
#include "scripting/lua_platform/lua_script_hook_adapter.h"
#include "domains/worldgen/start_location.h"
#include "domains/character/subbodypart.h"
#include "domains/map/trap.h"
#include "domains/vehicles/veh_type.h"
#include "domains/character/vitamin.h"
#include "domains/combat/weakpoint.h"
#include "domains/worldgen/weather_gen.h"
#include "domains/worldgen/weather_type.h"
#include "domains/systems/widget.h"

namespace fs = std::filesystem;

namespace cata::lua_platform
{

namespace loader_detail
{

loader_session_state &session_state()
{
    DynamicDataLoader &loader = DynamicDataLoader::get_instance();
    if( !loader.lua_loader_session_ptr() ) {
        loader.set_lua_loader_session_ptr( std::make_shared<loader_session_state>() );
    }
    return *loader.lua_loader_session_ptr();
}

} // namespace loader_detail

void bind_ordered_mutation_lifecycle( mutation_branch &definition, const JsonObject &object,
                                      std::string_view source )
{
    const auto lifecycle = object.get_member_opt( "//ccb_lua_mutation_lifecycle" );
    if( !lifecycle ) {
        return;
    }
    if( lifecycle->has_source_file() ) {
        lifecycle->throw_error( "mutation lifecycle metadata is reserved for ordered Lua definitions" );
    }
    const JsonObject handlers = lifecycle->get_object();
    const auto bind = [&]( const char *field, const char *phase,
                           mutation_branch::lifecycle_callback & callback ) {
        if( handlers.has_member( field ) ) {
            const std::string name = handlers.get_string( field );
            if( name.empty() || name.find( '\0' ) != std::string::npos ) {
                handlers.throw_error_at( field, "mutation lifecycle requires a registered handler name" );
            }
            callback = [owner = std::string( source ), name, phase]( Character & actor,
                const trait_id & id ) {
                detail::invoke_mutation_lifecycle_handler( owner, id.str(), phase, name, actor );
            };
        }
    };
    bind( "activate", "activation", definition.platform_on_activate );
    bind( "deactivate", "deactivation", definition.platform_on_deactivate );
    bind( "process", "processing", definition.platform_on_process );
}

void load_core_content( const fs::path &root )
{
    const fs::path entry = root / "main.lua";
    if( !fs::exists( entry ) ) {
        return;
    }

    const auto no_world_mods = std::make_shared<const std::set<std::string>>();
    const loader_detail::runtime_state core = loader_detail::load_source( { "core", root, entry, mod_source_type::core_content },
        no_world_mods );
    const bool core_already_loaded =
        bodypart_str_id( "bp_null" ).is_valid() && sub_bodypart_str_id( "sub_bp_null" ).is_valid();
    std::string error;
    if( !validate_runtime( core.platform, !core_already_loaded, error ) ||
        !apply_runtime_content( core.platform, error ) ) {
        throw std::runtime_error( error );
    }
    // Core definitions are available while the main menu and loading UI run.
    // The static entry has no runtime callbacks and never becomes a world Mod.
    commit_runtime( core.platform );
}

void load_mod_content_with_data( const mod_source &source,
                                 const std::set<std::string> &selected_mod_ids )
{
    const mod_source resolved = loader_detail::resolve_source( source );
    ordered_data_session session( resolved.id, resolved.root, selected_mod_ids, resolved.type );
    session.load_file( resolved.id, resolved.entry );
}

bool read_mod_definition( const fs::path &root, mod_definition &result, std::string &error )
{
    try {
        std::error_code filesystem_error;
        const fs::path canonical_root = fs::canonical( root, filesystem_error );
        if( filesystem_error || !fs::is_directory( canonical_root, filesystem_error ) ||
            filesystem_error ) {
            throw std::runtime_error( "Cannot resolve Lua-first Mod root '" +
                                      root.generic_u8string() + "'" );
        }
        const fs::path path = fs::canonical( canonical_root / fs::u8path( "mod.lua" ), filesystem_error );
        if( filesystem_error || !loader_detail::path_is_within( path, canonical_root ) ||
            !fs::is_regular_file( path, filesystem_error ) || filesystem_error ) {
            throw std::runtime_error( "Lua-first mod.lua escapes its Mod root or is not a regular file" );
        }
        DebugLog( D_WARNING, D_MAIN )
                << "Executing Lua-first Platform Mod metadata as trusted executable code "
                << "(with access to the player system): "
                << path.generic_u8string();
        sol::state lua;
        initialize_state( lua, canonical_root, nullptr, nullptr, mod_source_type::mod, true );
        const loader_detail::file_execution_result execution = loader_detail::execute_file( lua, path,
            "Lua-first Mod metadata" );
        if( execution.return_count != 1 ) {
            error = "Lua-first Mod metadata [" + path.generic_u8string() +
                    "]: expected exactly one ccb.ModDefinition return value; "
                    // Lua source syntax uses three literal dots.
                    // NOLINTNEXTLINE(cata-text-style)
                    "use return (require(...)) when forwarding a metadata module";
            return false;
        }
        const sol::object &value = *execution.first;
        if( !value.is<mod_definition>() ) {
            error = "Lua-first Mod metadata [" + path.generic_u8string() +
                    "]: expected a native ccb.ModDefinition return value";
            return false;
        }
        result = value.as<mod_definition>();
        error.clear();
        return true;
    } catch( const std::exception &exception ) {
        error = exception.what();
        return false;
    }
}

bool prepare_mods( const std::vector<mod_source> &sources, std::string &error,
                   const std::set<std::string> &selected_mod_ids )
{
    loader_detail::loader_session_state &s = loader_detail::session_state();
    discard_prepared_mods();
    std::vector<loader_detail::runtime_state> candidate;
    candidate.reserve( sources.size() );
    try {
        if( s.generation_counter == std::numeric_limits<std::size_t>::max() ) {
            throw std::runtime_error( "Lua-first Platform generation space is exhausted" );
        }
        std::set<std::string> seen_ids;
        std::set<std::string> all_ids = selected_mod_ids;
        for( const mod_source &source : sources ) {
            if( !seen_ids.insert( source.id ).second ) {
                throw std::runtime_error( "Duplicate Lua-first Mod id '" + source.id + "'" );
            }
            if( source.type == mod_source_type::mod ) {
                all_ids.insert( source.id );
            }
        }
        const auto selected = std::make_shared<const std::set<std::string>>( std::move( all_ids ) );
        const auto shared_hook_registry = std::make_shared<HookRegistry>();
        std::size_t mod_load_idx = 0;
        for( const mod_source &source : sources ) {
            const std::size_t idx = source.type == mod_source_type::mod ? mod_load_idx++ : mod_load_idx;
            candidate.push_back( loader_detail::load_source(
                                     source, selected, shared_hook_registry, idx ) );
            if( !validate_runtime( candidate.back().platform, false, error ) ) {
                throw std::runtime_error( error );
            }
        }
    } catch( const std::exception &exception ) {
        loader_detail::discard_and_clear_runtime_states( candidate );
        error = exception.what();
        return false;
    }
    s.prepared_states = std::move( candidate );
    s.candidate_is_prepared = true;
    s.candidate_content_is_applied = false;
    s.candidate_content_is_finalized = false;
    error.clear();
    return true;
}

bool apply_prepared_content( std::string &error, ccb::sim::WorldRuntime *const world )
{
    loader_detail::loader_session_state &s = loader_detail::session_state();
    if( !s.candidate_is_prepared ) {
        error = "No Lua-first Platform candidate is prepared";
        return false;
    }
    if( s.candidate_content_is_applied ) {
        error.clear();
        return true;
    }
    // JSON definitions may still be waiting for parents declared later across
    // files or mods. Resolve available native inheritance before any Lua
    // transaction takes its snapshots or validates engine state; leave abstract
    // parents and unresolved cross-mod dependencies for finalization.
    item_controller->get_generic_factory().resolve_deferred();
    recipe_dictionary::resolve_deferred();
    detail::json_flag_registry().resolve_deferred();
    detail::material_registry().resolve_deferred();
    detail::vitamin_registry().resolve_deferred();
    detail::damage_type_registry().resolve_deferred();
    detail::body_part_registry().resolve_deferred();
    detail::sub_body_part_registry().resolve_deferred();
    detail::addiction_type_registry().resolve_deferred();
    detail::fault_registry().resolve_deferred();
    detail::fault_fix_registry().resolve_deferred();
    detail::fault_group_registry().resolve_deferred();
    detail::terrain_registry().resolve_deferred();
    detail::furniture_registry().resolve_deferred();
    detail::trap_registry().resolve_deferred();
    detail::gate_registry().resolve_deferred();
    detail::ter_furn_transform_registry().resolve_deferred();
    detail::construction_group_registry().resolve_deferred();
    detail::construction_registry().resolve_deferred();
    detail::map_extra_registry().resolve_deferred();
    detail::map_extra_collection_registry().resolve_deferred();
    detail::overmap_terrain_type_registry().resolve_deferred();
    detail::overmap_location_registry().resolve_deferred();
    detail::overmap_connection_registry().resolve_deferred();
    detail::overmap_special_registry().resolve_deferred();
    detail::start_location_registry().resolve_deferred();
    detail::scenario_registry().resolve_deferred();
    detail::vehicle_part_registry().resolve_deferred();
    detail::vehicle_prototype_registry().resolve_deferred();
    detail::monster_faction_registry().resolve_deferred();
    detail::monster_type_registry().resolve_deferred();
    detail::harvest_drop_type_registry().resolve_deferred();
    detail::harvest_list_registry().resolve_deferred();
    detail::mutation_registry().resolve_deferred();
    detail::bionic_registry().resolve_deferred();
    detail::profession_registry().resolve_deferred();
    detail::proficiency_registry().resolve_deferred();
    detail::npc_class_registry().resolve_deferred();
    detail::magic_type_registry().resolve_deferred();
    detail::enchantment_registry().resolve_deferred();
    detail::spell_registry().resolve_deferred();
    detail::martialart_registry().resolve_deferred();
    detail::ma_technique_registry().resolve_deferred();
    detail::mission_type_registry().resolve_deferred();
    detail::widget_registry().resolve_deferred();
    detail::weather_type_registry().resolve_deferred();
    detail::weather_generator_registry().resolve_deferred();
    detail::forest_biome_component_registry().resolve_deferred();
    detail::forest_biome_mapgen_registry().resolve_deferred();
    detail::region_settings_ravine_registry().resolve_deferred();
    detail::region_settings_terrain_furniture_registry().resolve_deferred();
    detail::region_settings_registry().resolve_deferred();
    detail::achievement_registry().resolve_deferred();
    detail::character_modifier_registry().resolve_deferred();
    detail::ascii_art_registry().resolve_deferred();
    detail::weakpoint_set_registry().resolve_deferred();
    std::vector<std::shared_ptr<runtime>> applied;
    for( loader_detail::runtime_state &state : s.prepared_states ) {
        if( !validate_runtime( state.platform, true, error ) ) {
            if( error.empty() ) {
                error = "Lua-first Platform candidate failed engine-state validation "
                        "without a diagnostic";
            }
            for( auto it = applied.rbegin(); it != applied.rend(); ++it ) {
                rollback_runtime_content( *it );
            }
            return false;
        }
        if( !apply_runtime_content( state.platform, error, world ) ) {
            if( error.empty() ) {
                error = "Lua-first Platform candidate failed content application "
                        "without a diagnostic";
            }
            for( auto it = applied.rbegin(); it != applied.rend(); ++it ) {
                rollback_runtime_content( *it );
            }
            return false;
        }
        applied.push_back( state.platform );
    }
    s.candidate_content_is_applied = true;
    s.candidate_content_is_finalized = false;
    error.clear();
    return true;
}

bool validate_finalized_prepared_content( std::string &error )
{
    loader_detail::loader_session_state &s = loader_detail::session_state();
    if( !s.candidate_is_prepared || !s.candidate_content_is_applied ) {
        error = "No applied Lua-first Platform candidate is prepared";
        return false;
    }
    for( const loader_detail::runtime_state &state : s.prepared_states ) {
        if( !validate_finalized_runtime_content( state.platform, error ) ) {
            return false;
        }
    }
    s.candidate_content_is_finalized = true;
    error.clear();
    return true;
}

namespace
{
void stash_baseline_states_if_active( loader_detail::loader_session_state &s )
{
    loader_detail::test_baseline_stash &stash = s.baseline_stash;
    if( !stash.enabled || stash.stashed ) {
        return;
    }
    stash.states = std::move( s.active_states );
    stash.generation_counter = s.generation_counter;
    s.active_states.clear();
    stash.stashed = true;
}
} // namespace

void commit_prepared_mods( ccb::sim::WorldRuntime *const world )
{
    loader_detail::loader_session_state &s = loader_detail::session_state();
    if( !s.candidate_is_prepared ) {
        return;
    }
    if( !s.candidate_content_is_applied ) {
        std::string error;
        if( !apply_prepared_content( error, world ) ) {
            DebugLog( D_ERROR, D_MAIN ) << "Cannot commit Lua-first Platform candidate: " << error;
            discard_prepared_mods();
            return;
        }
    }
    if( !s.candidate_content_is_finalized ) {
        DebugLog( D_ERROR, D_MAIN )
                << "Cannot commit Lua-first Platform candidate before global finalization validation";
        discard_prepared_mods();
        return;
    }
    clear_active_runtimes();
    for( const loader_detail::runtime_state &state : s.prepared_states ) {
        commit_runtime( state.platform, world );
    }
    stash_baseline_states_if_active( s );
    loader_detail::replace_runtime_states( s.active_states, std::move( s.prepared_states ) );
    std::vector<std::shared_ptr<runtime>> active;
    active.reserve( s.active_states.size() );
    for( const loader_detail::runtime_state &state : s.active_states ) {
        if( state.type == mod_source_type::mod ) {
            active.push_back( state.platform );
        }
    }
    set_active_runtimes( active, world );
    ++s.generation_counter;
    s.prepared_states.clear();
    s.candidate_is_prepared = false;
    s.candidate_content_is_applied = false;
    s.candidate_content_is_finalized = false;
}

void discard_prepared_mods()
{
    loader_detail::loader_session_state &s = loader_detail::session_state();
    loader_detail::discard_and_clear_runtime_states( s.prepared_states );
    s.candidate_is_prepared = false;
    s.candidate_content_is_applied = false;
    s.candidate_content_is_finalized = false;
}

bool validate_mods( const std::vector<mod_source> &sources, std::string &error )
{
    const bool valid = prepare_mods( sources, error );
    discard_prepared_mods();
    return valid;
}

void flush_bytecode_cache()
{
    loader_detail::flush_disk_bytecode_pack();
}

void flush_static_fb_cache()
{
    loader_detail::flush_disk_static_fb_pack();
}

void shutdown()
{
    loader_detail::loader_session_state &s = loader_detail::session_state();
    flush_bytecode_cache();
    flush_static_fb_cache();
    discard_prepared_mods();
    const auto &active = detail::active_runtime_values();
    ccb::sim::WorldRuntime *const mounted_world =
        !active.empty() && active.front() ? active.front()->world_runtime : nullptr;
    if( mounted_world != nullptr &&
        mounted_world->script_hooks() == &shared_lua_script_hook_adapter() ) {
        mounted_world->set_script_hooks( nullptr );
    }
    clear_active_runtimes();
    stash_baseline_states_if_active( s );
    loader_detail::release_runtime_states( s.active_states );
}

void protect_baseline_session_for_tests( ccb::sim::WorldRuntime *const world )
{
    loader_detail::loader_session_state &s = loader_detail::session_state();
    loader_detail::test_baseline_stash &stash = s.baseline_stash;
    stash.enabled = true;
    stash.stashed = false;
    loader_detail::release_runtime_states( stash.states );
    stash.generation_counter = s.generation_counter;
    set_active_runtimes( detail::active_runtime_values(), world );
    detail::set_protected_test_baseline_runtimes( detail::active_runtime_values() );
}

void restore_baseline_session_for_tests()
{
    loader_detail::loader_session_state &s = loader_detail::session_state();
    loader_detail::test_baseline_stash &stash = s.baseline_stash;
    if( !stash.enabled ) {
        return;
    }
    discard_prepared_mods();
    if( stash.stashed ) {
        clear_active_runtimes();
        loader_detail::replace_runtime_states( s.active_states, std::move( stash.states ) );
        s.generation_counter = stash.generation_counter;
        stash.states.clear();
        stash.stashed = false;
    }
    const std::vector<std::shared_ptr<runtime>> &baseline =
        detail::protected_test_baseline_runtimes();
    detail::stop_runtime_event_bridge();
    for( const std::shared_ptr<runtime> &owner : baseline ) {
        if( owner ) {
            owner->world_is_ready = false;
            owner->tasks.clear();
        }
    }
    ccb::sim::WorldRuntime *const baseline_world =
        !baseline.empty() && baseline.front() ? baseline.front()->world_runtime : nullptr;
    set_active_runtimes( baseline, baseline_world );
}

void release_baseline_session_for_tests()
{
    loader_detail::loader_session_state &s = loader_detail::session_state();
    loader_detail::test_baseline_stash &stash = s.baseline_stash;
    stash.enabled = false;
    detail::set_protected_test_baseline_runtimes( {} );
    if( stash.stashed ) {
        loader_detail::replace_runtime_states( s.active_states, std::move( stash.states ) );
        stash.states.clear();
        stash.stashed = false;
    }
    shutdown();
}

std::vector<std::string> loaded_mod_ids()
{
    const loader_detail::loader_session_state &s = loader_detail::session_state();
    std::vector<std::string> result;
    result.reserve( s.active_states.size() );
    for( const loader_detail::runtime_state &state : s.active_states ) {
        if( state.type == mod_source_type::mod ) {
            result.push_back( state.id );
        }
    }
    return result;
}

bool has_primary_mapgen_for( const std::string_view terrain_id )
{
    const loader_detail::loader_session_state &s = loader_detail::session_state();
    const std::vector<loader_detail::runtime_state> &states = s.candidate_is_prepared ?
        s.prepared_states : s.active_states;
    return std::any_of( states.begin(), states.end(),
                        [terrain_id]( const loader_detail::runtime_state & state ) {
        return runtime_has_primary_mapgen_for( state.platform, terrain_id );
    } );
}

std::string prepared_content_fingerprint()
{
    const loader_detail::loader_session_state &s = loader_detail::session_state();
    std::ostringstream joined;
    for( const loader_detail::runtime_state &state : s.prepared_states ) {
        joined << state.id.size() << ':' << state.id << ':'
               << runtime_fingerprint( state.platform ) << ';';
    }
    return joined.str();
}

bool reload_active_mods( std::string &error )
{
    loader_detail::loader_session_state &s = loader_detail::session_state();
    if( s.script_reload_in_progress ) {
        error = "Lua script reload is already in progress; retry after it returns";
        return false;
    }
    if( s.active_states.empty() ) {
        error.clear();
        return true;
    }

    std::ostringstream active_fingerprint;
    std::vector<mod_source> sources;
    sources.reserve( s.active_states.size() );
    for( const loader_detail::runtime_state &state : s.active_states ) {
        lua_Debug frame;
        if( lua_getstack( state.lua->lua_state(), 0, &frame ) != 0 ) {
            error = "Lua code is still executing for Mod '" + state.id +
                    "'; retry script reload after it returns";
            return false;
        }
        active_fingerprint << state.id.size() << ':' << state.id << ':'
                           << runtime_fingerprint( state.platform ) << ';';
        sources.push_back( { state.id, state.root, state.entry, state.type } );
    }

    // Candidate entry scripts and replacement lifecycle callbacks can enter
    // native code. In particular, new world_ready callbacks execute before
    // s.prepared_states becomes s.active_states, so the old stack check is not
    // sufficient to protect the transaction from a nested reload.
    const restore_on_out_of_scope<bool> restore_reload_flag( s.script_reload_in_progress );
    s.script_reload_in_progress = true;
    if( !prepare_mods( sources, error, *s.active_states.front().selected_mod_ids ) ) {
        return false;
    }
    if( prepared_content_fingerprint() != active_fingerprint.str() ) {
        discard_prepared_mods();
        error = "requires_full_data_reload: Lua-first static content changed";
        return false;
    }

    std::vector<std::shared_ptr<runtime>> replacement;
    replacement.reserve( s.prepared_states.size() );
    for( const loader_detail::runtime_state &state : s.prepared_states ) {
        seal_runtime_content( state.platform );
        if( state.type == mod_source_type::mod ) {
            replacement.push_back( state.platform );
        }
    }
    ccb::sim::WorldRuntime *reload_world = nullptr;
    for( const loader_detail::runtime_state &state : s.active_states ) {
        if( state.platform && state.platform->world_runtime != nullptr ) {
            reload_world = state.platform->world_runtime;
            break;
        }
    }
    hot_swap_active_runtimes( replacement, reload_world );
    loader_detail::replace_runtime_states( s.active_states, std::move( s.prepared_states ) );
    ++s.generation_counter;
    s.prepared_states.clear();
    s.candidate_is_prepared = false;
    s.candidate_content_is_applied = false;
    s.candidate_content_is_finalized = false;
    error.clear();
    return true;
}

namespace
{
std::string console_string( const char *text, const std::size_t size )
{
    // Bound presentation only, without restricting script execution or values.
    int remaining = static_cast<int>( std::min<std::size_t>( size, 1024 ) );
    std::string result = "\"";
    while( remaining > 0 ) {
        const std::uint32_t ch = UTF8_getch( &text, &remaining );
        if( ch == '\\' || ch == '"' ) {
            result += '\\';
            result += static_cast<char>( ch );
        } else if( ch < 32 || ch == 127 ) {
            constexpr char hex[] = "0123456789abcdef";
            result += "\\x";
            result += hex[ch >> 4];
            result += hex[ch & 15];
        } else {
            result += utf32_to_utf8( ch );
        }
    }
    result += '"';
    return size > 1024 ? result + " [truncated]" : result;
}

std::string console_value( lua_State *lua, const int index, const bool expand_table )
{
    const int type = lua_type( lua, index );
    if( type == LUA_TSTRING ) {
        std::size_t size = 0;
        const char *text = lua_tolstring( lua, index, &size );
        return console_string( text, size );
    }
    if( type == LUA_TNUMBER ) {
        // Do not convert a live lua_next numeric key into a string on the stack.
        if( lua_isinteger( lua, index ) ) {
            return std::to_string( lua_tointeger( lua, index ) );
        }
        std::ostringstream number;
        number << std::setprecision( std::numeric_limits<lua_Number>::max_digits10 ) <<
               lua_tonumber( lua, index );
        return number.str();
    }
    if( type == LUA_TBOOLEAN ) {
        return lua_toboolean( lua, index ) ? "true" : "false";
    }
    if( type == LUA_TNIL ) {
        return "nil";
    }
    if( type == LUA_TTABLE && expand_table ) {
        if( !lua_checkstack( lua, 2 ) ) {
            return "<table: insufficient stack space>";
        }
        const int top = lua_gettop( lua );
        const on_out_of_scope restore_stack( [lua, top]() { lua_settop( lua, top ); } );
        const int table = lua_absindex( lua, index );
        int count = 0;
        std::string result = "{";
        lua_pushnil( lua );
        while( lua_next( lua, table ) != 0 ) {
            if( count == 20 ) {
                result += "\n  [remaining fields omitted]";
                break;
            }
            result += "\n  [" + console_value( lua, -2, false ) + "] = " +
                      console_value( lua, -1, false );
            ++count;
            lua_pop( lua, 1 );
        }
        return result + ( count == 0 ? "}" : "\n}" );
    }
    return std::string( "<" ) + lua_typename( lua, type ) + ">";
}
} // namespace

bool execute_console( const std::string &mod_id, const std::string &source,
                      std::string &output, std::string &error )
{
    const loader_detail::loader_session_state &s = loader_detail::session_state();
    output.clear();
    error.clear();
    if( s.script_reload_in_progress ) {
        error = "Lua script reload is in progress; retry after it returns";
        return false;
    }
    const auto found = std::find_if( s.active_states.begin(), s.active_states.end(),
                                     [&mod_id]( const loader_detail::runtime_state & state ) {
        return state.type == mod_source_type::mod && state.id == mod_id;
    } );
    if( found == s.active_states.end() ) {
        error = "No active Lua Mod named '" + mod_id + "'";
        return false;
    }
    lua_State *const lua = found->lua->lua_state();
    lua_Debug frame;
    if( lua_getstack( lua, 0, &frame ) != 0 ) {
        error = "Lua code is still executing for Mod '" + mod_id + "'";
        return false;
    }
    try {
        // The explicit console invocation is a runtime callback. Keep the
        // existing world-ready, owner, handle and domain mutation checks.
        const detail::callback_scope callback( *found->platform );
        const sol::protected_function_result result = found->lua->safe_script(
                source, sol::script_pass_on_error, "=CCB console: " + mod_id, sol::load_mode::text );
        if( !result.valid() ) {
            const sol::error script_error = result;
            error = "Lua console [" + mod_id + "]: " + script_error.what();
            return false;
        }
        const int shown = std::min( result.return_count(), 16 );
        for( int i = 0; i < shown; ++i ) {
            const int index = result.stack_index() + i;
            if( i != 0 ) {
                output += '\n';
            }
            output += console_value( lua, index, true );
        }
        if( result.return_count() == 0 ) {
            output = "Completed (no return values)";
        } else if( result.return_count() > shown ) {
            output += "\n[remaining return values omitted]";
        }
        return true;
    } catch( const std::exception &exception ) {
        error = "Lua console [" + mod_id + "]: " + exception.what();
        return false;
    }
}

void on_world_load_started()
{
    runtime_world_load_started();
}
void on_world_ready( bool new_game, ccb::sim::WorldRuntime *world,
                     const std::function<void()> &finish_native_load )
{
    runtime_world_ready( new_game, world, finish_native_load );
}
void before_save()
{
    runtime_before_save();
}
bool save_persistent_state( ccb::sim::WorldRuntime *world, std::string &error )
{
    return runtime_save( world, error );
}
void after_save( bool success, std::string_view error )
{
    runtime_after_save( success, error );
}
void on_turn()
{
    runtime_process_tasks();
}
} // namespace cata::lua_platform
#endif // CATA_ENABLE_LUA_PLATFORM
