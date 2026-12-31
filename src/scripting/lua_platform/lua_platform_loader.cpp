#include "scripting/lua_platform/lua_platform_loader.h"

#include <cstddef>
#include <filesystem>
#include <memory>
#include <optional>
#include <set>
#include <stdexcept>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>
#include <vector>

#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM

#include "scripting/lua_platform/lua_platform_content_text.h"
#include "scripting/lua_platform/lua_platform_runtime.h"
#include "scripting/lua_platform/lua_platform_runtime_internal.h"
#include "scripting/lua_platform/lua_platform_sol.h"
#include "domains/systems/path_info.h"
#include "scripting/lua_platform/loader/loader_internal.h"
#include "scripting/lua_platform/loader/static_dialogue_types.h"

namespace cata::lua_platform
{

namespace fs = std::filesystem;

namespace
{

std::string get_mod_id( const mod_definition &d )
{
    return d.id;
}
void set_mod_id( mod_definition &d, std::string value )
{
    d.id = std::move( value );
    d.id_set = true;
}
std::string get_mod_name( const mod_definition &d )
{
    return d.name;
}
void set_mod_name( mod_definition &d, const sol::object &value )
{
    loader_detail::set_mod_text( value, "ModDefinition name", d.name,
                                 d.localized_name, d.name_set );
}
std::string get_mod_version( const mod_definition &d )
{
    return d.version;
}
void set_mod_version( mod_definition &d, std::string value )
{
    d.version = std::move( value );
    d.version_set = true;
}
std::string get_mod_entry( const mod_definition &d )
{
    return d.entry;
}
void set_mod_entry( mod_definition &d, std::string value )
{
    d.entry = std::move( value );
    d.entry_set = true;
}
std::vector<std::string> get_mod_dependencies( const mod_definition &d )
{
    return d.dependencies;
}
void set_mod_dependencies( mod_definition &d, const sol::table &value )
{
    d.dependencies = loader_detail::bounded_string_array( value, "dependencies" );
    d.dependencies_set = true;
}
std::vector<std::string> get_mod_authors( const mod_definition &d )
{
    return d.authors;
}
void set_mod_authors( mod_definition &d, const sol::table &value )
{
    d.authors = loader_detail::bounded_string_array( value, "authors" );
    d.authors_set = true;
}
std::string get_mod_description( const mod_definition &d )
{
    return d.description;
}
void set_mod_description( mod_definition &d, const sol::object &value )
{
    loader_detail::set_mod_text( value, "ModDefinition description", d.description,
                                 d.localized_description, d.description_set );
}
std::string get_mod_category( const mod_definition &d )
{
    return d.category;
}
void set_mod_category( mod_definition &d, std::string value )
{
    d.category = std::move( value );
    d.category_set = true;
}
bool get_mod_core( const mod_definition &d )
{
    return d.core;
}
void set_mod_core( mod_definition &d, bool value )
{
    d.core = value;
    d.core_set = true;
}
std::vector<std::string> get_mod_conflicts( const mod_definition &d )
{
    return d.conflicts.value_or( std::vector<std::string>() );
}
void set_mod_conflicts( mod_definition &d, const sol::table &value )
{
    d.conflicts = loader_detail::bounded_string_array( value, "conflicts" );
}
std::vector<std::string> get_mod_maintainers( const mod_definition &d )
{
    return d.maintainers.value_or( std::vector<std::string>() );
}
void set_mod_maintainers( mod_definition &d, const sol::table &value )
{
    d.maintainers = loader_detail::bounded_string_array( value, "maintainers" );
}
std::vector<std::string> get_mod_loading_images( const mod_definition &d )
{
    return d.loading_images.value_or( std::vector<std::string>() );
}
void set_mod_loading_images( mod_definition &d, const sol::table &value )
{
    d.loading_images = loader_detail::bounded_string_array( value, "loading_images" );
}
bool get_mod_disable_loading_screens( const mod_definition &d )
{
    return d.disable_other_loading_screens.value_or( false );
}
void set_mod_disable_loading_screens( mod_definition &d, bool value )
{
    d.disable_other_loading_screens = value;
}
bool get_mod_obsolete( const mod_definition &d )
{
    return d.obsolete.value_or( false );
}
void set_mod_obsolete( mod_definition &d, bool value )
{
    d.obsolete = value;
}
sol::table get_mod_world_options( const mod_definition &d, sol::this_state state )
{
    return loader_detail::write_world_options( sol::state_view( state ), d.world_options );
}
void set_mod_world_options( mod_definition &d, const sol::table &value )
{
    d.world_options = loader_detail::read_world_options( value );
}
sol::table get_mod_interaction_world_options( const mod_definition &d, sol::this_state state )
{
    sol::state_view lua( state );
    sol::table result = lua.create_table();
    for( const auto &[companion, options] : d.interaction_world_options ) {
        result[companion] = loader_detail::write_world_options( lua, options );
    }
    return result;
}
void set_mod_interaction_world_options( mod_definition &d, const sol::table &value )
{
    d.interaction_world_options = loader_detail::read_interaction_world_options( value );
}

} // namespace

void install_mod_definition( sol::table &ccb )
{
    ccb.new_usertype<detail::localized_text>( "LocalizedText", sol::no_constructor );
    ccb.new_usertype<mod_definition>(
        "_ModDefinitionNative", sol::no_constructor,
        "id", sol::property( &get_mod_id, &set_mod_id ),
        "name", sol::property( &get_mod_name, &set_mod_name ),
        "version", sol::property( &get_mod_version, &set_mod_version ),
        "data_path", &mod_definition::data_path,
        "entry", sol::property( &get_mod_entry, &set_mod_entry ),
        "dependencies", sol::property( &get_mod_dependencies, &set_mod_dependencies ),
        "authors", sol::property( &get_mod_authors, &set_mod_authors ),
        "description", sol::property( &get_mod_description, &set_mod_description ),
        "category", sol::property( &get_mod_category, &set_mod_category ),
        "core", sol::property( &get_mod_core, &set_mod_core ),
        "conflicts", sol::property( &get_mod_conflicts, &set_mod_conflicts ),
        "maintainers", sol::property( &get_mod_maintainers, &set_mod_maintainers ),
        "loading_images", sol::property( &get_mod_loading_images, &set_mod_loading_images ),
        "disable_other_loading_screens",
        sol::property( &get_mod_disable_loading_screens, &set_mod_disable_loading_screens ),
        "obsolete", sol::property( &get_mod_obsolete, &set_mod_obsolete ),
        "load_with_data", &mod_definition::load_with_data,
        "ordered_data_files", &mod_definition::ordered_data_files,
        "world_options", sol::property( &get_mod_world_options, &set_mod_world_options ),
        "interaction_world_options",
        sol::property( &get_mod_interaction_world_options, &set_mod_interaction_world_options ) );
    ccb["_ModDefinitionNative"] = sol::lua_nil;
    ccb.set_function( "ModDefinition", []( const sol::table & values ) {
        return loader_detail::make_mod_definition( values );
    } );
}

void initialize_state( sol::state &lua, const fs::path &requested_root,
                       const std::shared_ptr<runtime> &platform,
                       const std::shared_ptr<const std::set<std::string>> &selected_mod_ids,
                       const mod_source_type type,
                       bool root_is_canonical )
{
    // Mods are trusted executable code. State ownership is not a sandbox.
    lua.open_libraries();

    std::error_code filesystem_error;
    const fs::path root = root_is_canonical ? requested_root :
                          fs::canonical( requested_root, filesystem_error );
    if( !root_is_canonical &&
        ( filesystem_error || !fs::is_directory( root, filesystem_error ) || filesystem_error ) ) {
        throw std::runtime_error( "Cannot resolve Lua-first Mod root '" +
                                  requested_root.generic_u8string() + "'" );
    }

    sol::table ccb = lua.create_table();
    ccb["platform_version"] = platform_version;
    install_mod_definition( ccb );
    ccb.new_usertype<loader_detail::static_dialogue_predicate>(
        "StaticDialoguePredicate", sol::no_constructor );
    ccb.new_usertype<loader_detail::static_dialogue_action>(
        "StaticDialogueAction", sol::no_constructor );
    if( platform ) {
        if( type != mod_source_type::mod ) {
            platform->content.install_lua_api( lua, ccb, platform );
        } else {
            install_runtime_api( platform, lua, ccb );
        }
        sol::table content = ccb["content"];
        content.set_function( "is_mod_active", [selected_mod_ids]( const std::string & id ) {
            return selected_mod_ids->count( id ) != 0;
        } );
    } else {
        sol::table content = lua.create_table();
        detail::install_content_text( content );
        ccb["content"] = content;
    }

    sol::table package = lua["package"];
    // Let Lua's native searchers resolve a library shipped beside main.lua,
    // preserving their entry-symbol rules and all original external paths.
    // cpath has no escaping for its separators/placeholders. Such roots can
    // still load native libraries through an explicit package.loadlib path.
    if( root.generic_u8string().find_first_of( ";?" ) == std::string::npos ) {
#if defined(_WIN32)
        const fs::path native_pattern = root / fs::u8path( "?.dll" );
#else
        const fs::path native_pattern = root / fs::u8path( "?.so" );
#endif
        package["cpath"] = native_pattern.generic_u8string() + ";" +
                           package.get<std::string>( "cpath" );
    }
    sol::table loaded = package["loaded"];
    loaded["ccb"] = ccb;

    // Keep Lua's normal loaders, cache and loader-data return semantics. Insert
    // the Mod-local searcher first, without restricting the remaining searchers.
    sol::table searchers = package["searchers"];
    for( std::size_t index = searchers.size(); index > 0; --index ) {
        searchers[index + 1] = searchers.get<sol::object>( index );
    }
    searchers.set_function( 1, [&lua, root]( const std::string & module_name ) {
        sol::variadic_results result;
        std::optional<fs::path> path = loader_detail::resolve_local_module( root, module_name );
        if( !path && module_name.find( ".." ) == std::string::npos ) {
            const fs::path datadir = PATH_INFO::datadir_path().get_unrelative_path();
            if( !datadir.empty() ) {
                path = loader_detail::resolve_local_module(
                           datadir / fs::u8path( "lua" ), module_name );
            }
        }
        if( !path ) {
            // Match the standard Lua searcher diagnostic prefix.
            // NOLINTNEXTLINE(cata-text-style)
            result.push_back( sol::make_object( lua, "\n\tno Mod-local module '" + module_name + "'" ) );
            return result;
        }
        sol::load_result loaded_file = loader_detail::load_platform_file( lua, *path );
        if( !loaded_file.valid() ) {
            const sol::error error = loaded_file;
            throw std::runtime_error( path->generic_u8string() + ": " + error.what() );
        }
        result.push_back( loaded_file.get<sol::function>() );
        result.push_back( sol::make_object( lua, path->generic_u8string() ) );
        return result;
    } );

    // Lua-owned upvalues keep the original require and Platform table alive
    // without retaining a C++ sol::reference inside a state-owned closure.
    sol::load_result wrapper = lua.load( R"lua(
return function(original_require, platform)
    return function(name)
        if name == "ccb" then
            return platform
        end
        return original_require(name)
    end
end
)lua" );
    if( !wrapper.valid() ) {
        const sol::error error = wrapper;
        throw std::runtime_error( error.what() );
    }
    sol::protected_function factory = wrapper;
    sol::protected_function_result factory_result = factory();
    if( !factory_result.valid() ) {
        const sol::error error = factory_result;
        throw std::runtime_error( error.what() );
    }
    sol::protected_function bind = factory_result.get<sol::protected_function>();
    sol::protected_function_result bound = bind( lua["require"], ccb );
    if( !bound.valid() ) {
        const sol::error error = bound;
        throw std::runtime_error( error.what() );
    }
    lua["require"] = bound.get<sol::function>();
}

} // namespace cata::lua_platform

#else // CATA_ENABLE_LUA_PLATFORM

namespace cata::lua_platform
{

namespace
{

constexpr const char *disabled_error = "Lua-first Platform is not enabled in this build";

} // namespace

void load_core_content( const std::filesystem::path & )
{
}

void load_mod_content_with_data( const mod_source &, const std::set<std::string> & )
{
    throw std::runtime_error( "Lua-first Platform support is disabled" );
}

void flush_bytecode_cache()
{
}

void flush_static_fb_cache()
{
}

struct ordered_data_session::impl {};

ordered_data_session::ordered_data_session( const std::string &,
        const std::filesystem::path &,
        const std::set<std::string> &,
        mod_source_type )
{
}

ordered_data_session::~ordered_data_session() = default;
ordered_data_session::ordered_data_session( ordered_data_session && ) noexcept = default;
ordered_data_session &ordered_data_session::operator=( ordered_data_session && ) noexcept = default;

void ordered_data_session::load_file( const std::string &, const std::filesystem::path & )
{
    throw std::runtime_error( "Lua-first Platform support is disabled" );
}

void bind_ordered_mutation_lifecycle( mutation_branch &, const JsonObject &, std::string_view )
{
}

bool read_mod_definition( const std::filesystem::path &, mod_definition &, std::string &error )
{
    error = disabled_error;
    return false;
}

bool prepare_mods( const std::vector<mod_source> &sources, std::string &error,
                   const std::set<std::string> & )
{
    if( sources.empty() ) {
        error.clear();
        return true;
    }
    error = disabled_error;
    return false;
}

bool apply_prepared_content( std::string &error, ccb::sim::WorldRuntime * )
{
    error.clear();
    return true;
}

bool validate_finalized_prepared_content( std::string &error )
{
    error.clear();
    return true;
}

void commit_prepared_mods( ccb::sim::WorldRuntime * )
{
}

void discard_prepared_mods()
{
}

bool validate_mods( const std::vector<mod_source> &sources, std::string &error )
{
    return prepare_mods( sources, error );
}

void shutdown()
{
}

void protect_baseline_session_for_tests( ccb::sim::WorldRuntime * )
{
}

void restore_baseline_session_for_tests()
{
}

void release_baseline_session_for_tests()
{
}

std::vector<std::string> loaded_mod_ids()
{
    return {};
}

std::vector<mod_runtime_stats> collect_runtime_stats()
{
    return {};
}

bool run_lua_gc( const std::string &, bool,
                 std::size_t &before_bytes, std::size_t &after_bytes, std::string &error )
{
    before_bytes = 0;
    after_bytes = 0;
    error = disabled_error;
    return false;
}

bool has_primary_mapgen_for( std::string_view )
{
    return false;
}

std::string prepared_content_fingerprint()
{
    return {};
}

bool reload_active_mods( std::string &error )
{
    error.clear();
    return true;
}

bool reset_active_mods_for_world_setup( ccb::sim::WorldRuntime *, std::string &error )
{
    error.clear();
    return true;
}

bool execute_console( const std::string &, const std::string &,
                      std::string &output, std::string &error )
{
    output.clear();
    error = disabled_error;
    return false;
}

void on_world_load_started()
{
}

void on_world_ready( bool, ccb::sim::WorldRuntime *,
                     const std::function<void()> &finish_native_load )
{
    if( finish_native_load ) {
        finish_native_load();
    }
}

void on_restored_avatar_event( const cata::event & )
{
}

void before_save()
{
}

bool save_persistent_state( ccb::sim::WorldRuntime *, std::string &error )
{
    error.clear();
    return true;
}

void after_save( bool, std::string_view )
{
}

void on_turn()
{
}

} // namespace cata::lua_platform

#endif // CATA_ENABLE_LUA_PLATFORM
