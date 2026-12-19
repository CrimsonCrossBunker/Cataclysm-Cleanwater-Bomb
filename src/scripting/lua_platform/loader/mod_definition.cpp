#include "scripting/lua_platform/loader/loader_internal.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <limits>
#include <optional>
#include <stdexcept>
#include <system_error>
#include <utility>
#include <variant>

#include "scripting/lua_platform/lua_platform_content_text.h"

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

namespace fs = std::filesystem;

namespace cata::lua_platform::loader_detail
{

bool path_is_within( const fs::path &path, const fs::path &directory )
{
    auto path_it = path.begin();
    auto directory_it = directory.begin();
    while( directory_it != directory.end() ) {
        if( path_it == path.end() || *path_it != *directory_it ) {
            return false;
        }
        ++path_it;
        ++directory_it;
    }
    return true;
}

std::optional<fs::path> resolve_local_module( const fs::path &root,
        const std::string &module_name )
{
    // This is a preferred search path, not a module-name permission filter.
    // Keep ordinary Lua names, including UTF-8 and repeated dot separators.
    if( module_name.empty() || module_name.find( '\0' ) != std::string::npos ) {
        return std::nullopt;
    }
    std::string relative = module_name;
    std::replace( relative.begin(), relative.end(), '.',
                  static_cast<char>( fs::path::preferred_separator ) );
    const fs::path relative_path = fs::u8path( relative );
    if( relative_path.is_absolute() || relative_path.has_root_name() ) {
        // Absolute names belong to the caller's ordinary package searchers.
        return std::nullopt;
    }
    const std::array<fs::path, 2> candidates = {
        root / fs::u8path( relative + ".lua" ),
        root / relative_path / fs::u8path( "init.lua" )
    };
    const bool simple_relative = relative.find( ".." ) == std::string::npos;
    for( const fs::path &candidate : candidates ) {
        std::error_code filesystem_error;
        if( fs::is_regular_file( candidate, filesystem_error ) && !filesystem_error ) {
            if( simple_relative ) {
                return candidate.lexically_normal();
            }
            const fs::path canonical_candidate = fs::canonical( candidate, filesystem_error );
            if( !filesystem_error ) {
                return canonical_candidate;
            }
        }
    }
    return std::nullopt;
}

mod_source resolve_source( const mod_source &source )
{
    const auto valid_mod_id = []( const std::string_view id ) {
        return !id.empty() && id.size() <= 256 &&
               id.find( '#' ) == std::string_view::npos &&
               id.find( '\0' ) == std::string_view::npos;
    };
    const std::string_view id = source.id;
    const std::size_t separator = id.find( '#' );
    const bool valid_id = source.type == mod_source_type::interaction_content ?
                          separator != std::string_view::npos && valid_mod_id( id.substr( 0, separator ) ) &&
                          valid_mod_id( id.substr( separator + 1 ) ) :
                          valid_mod_id( id );
    if( !valid_id ) {
        throw std::runtime_error( "Invalid Lua-first Mod id '" + source.id + "'" );
    }

    std::error_code filesystem_error;
    const fs::path root = fs::canonical( source.root, filesystem_error );
    if( filesystem_error || !fs::is_directory( root, filesystem_error ) || filesystem_error ) {
        throw std::runtime_error( "Cannot resolve Lua-first Mod root for '" + source.id + "'" );
    }
    fs::path entry = fs::canonical( source.entry, filesystem_error );
    if( !source.entry.is_absolute() &&
        ( filesystem_error || !path_is_within( entry, root ) ) ) {
        filesystem_error.clear();
        entry = fs::canonical( root / source.entry, filesystem_error );
    }
    if( filesystem_error || !path_is_within( entry, root ) ) {
        throw std::runtime_error( "Lua-first Mod entry for '" + source.id +
                                  "' escapes its root or cannot be resolved" );
    }
    if( !fs::is_regular_file( entry, filesystem_error ) || filesystem_error ) {
        throw std::runtime_error( "Lua-first Mod entry for '" + source.id +
                                  "' is not a regular file" );
    }
    return { source.id, root, entry, source.type };
}

namespace
{
template<typename T>
void set_optional_field( const sol::table &values, const char *key, T &field, bool &was_set )
{
    const sol::object value = values.raw_get<sol::object>( key );
    if( !value.valid() || value.get_type() == sol::type::nil ) {
        return;
    }
    field = value.as<T>();
    was_set = true;
}
} // namespace

std::size_t checked_dense_array_size( const sol::table &values, const std::string &label,
                                      std::size_t maximum_entries )
{
    const std::size_t count = values.size();
    if( count > maximum_entries ) {
        throw std::runtime_error( label + " exceed " + std::to_string( maximum_entries ) + " entries" );
    }
    std::size_t observed = 0;
    for( const auto &entry : values ) {
        const sol::object key = entry.first;
        if( !key.is<lua_Integer>() ) {
            throw std::runtime_error( label + " must be a dense array" );
        }
        const lua_Integer index = key.as<lua_Integer>();
        if( index < 1 || static_cast<std::uint64_t>( index ) > count ) {
            throw std::runtime_error( label + " must be a dense array" );
        }
        ++observed;
    }
    if( observed != count ) {
        throw std::runtime_error( label + " must be a dense array" );
    }
    return count;
}

std::vector<std::string> bounded_string_array( const sol::table &values,
        const std::string_view field, const std::size_t maximum_entries,
        const std::string_view context )
{
    const std::string label = std::string( context ) + " " + std::string( field );
    const std::size_t count = checked_dense_array_size( values, label, maximum_entries );
    std::vector<std::string> result;
    result.reserve( count );
    for( std::size_t index = 1; index <= count; ++index ) {
        const sol::object entry = values.raw_get<sol::object>( index );
        if( entry.get_type() != sol::type::string ) {
            throw std::runtime_error( label + " may only contain strings" );
        }
        result.push_back( entry.as<std::string>() );
    }
    return result;
}

mod_world_options read_world_options( const sol::table &values )
{
    mod_world_options result;
    for( const auto &[key, value] : values ) {
        if( key.get_type() != sol::type::string ) {
            throw std::runtime_error( "ModDefinition world_options keys must be strings" );
        }
        const std::string name = key.as<std::string>();
        if( name.empty() || name.find( '\0' ) != std::string::npos ) {
            throw std::runtime_error( "ModDefinition world_options requires valid option names" );
        }
        if( value.get_type() == sol::type::boolean ) {
            result.emplace( name, value.as<bool>() );
        } else if( value.get_type() == sol::type::string ) {
            result.emplace( name, value.as<std::string>() );
        } else if( value.get_type() == sol::type::number ) {
            lua_State *state = value.lua_state();
            value.push();
            const bool integer = lua_isinteger( state, -1 );
            lua_pop( state, 1 );
            const double number = value.as<double>();
            if( integer && number >= std::numeric_limits<int>::min() &&
                number <= std::numeric_limits<int>::max() ) {
                result.emplace( name, static_cast<int>( number ) );
            } else if( !integer && std::isfinite( number ) &&
                       std::abs( number ) <= std::numeric_limits<float>::max() ) {
                result.emplace( name, static_cast<float>( number ) );
            } else {
                throw std::runtime_error( "ModDefinition world option '" + name +
                                          "' is outside the native numeric range" );
            }
        } else {
            throw std::runtime_error( "ModDefinition world option '" + name +
                                      "' must be a boolean, number or string" );
        }
    }
    return result;
}

mod_interaction_world_options read_interaction_world_options( const sol::table &values )
{
    mod_interaction_world_options result;
    for( const auto &[key, value] : values ) {
        if( key.get_type() != sol::type::string || value.get_type() != sol::type::table ) {
            throw std::runtime_error( "ModDefinition interaction_world_options expects Mod ids and option tables" );
        }
        const std::string companion = key.as<std::string>();
        if( companion.empty() || companion.size() > 256 ||
            companion.find( '\0' ) != std::string::npos || companion.find( '#' ) != std::string::npos ) {
            throw std::runtime_error( "ModDefinition interaction_world_options requires valid Mod ids" );
        }
        result.emplace( companion, read_world_options( value.as<sol::table>() ) );
    }
    return result;
}

sol::table write_world_options( sol::state_view lua, const mod_world_options &options )
{
    sol::table result = lua.create_table();
    for( const auto &option : options ) {
        std::visit( [&]( const auto & value ) {
            result[option.first] = value;
        }, option.second );
    }
    return result;
}

void set_mod_text( const sol::object &value, const char *key, std::string &raw,
                   std::optional<translation> &localized, bool &was_set )
{
    if( !value.valid() || value.get_type() == sol::type::nil ) {
        return;
    }
    const detail::authored_text text = detail::read_singular_text( value, {}, key );
    raw = text.raw;
    localized = text.translated ? std::optional<translation>( text.native() ) : std::nullopt;
    was_set = true;
}

namespace
{
std::optional<std::vector<std::string>> read_metadata_array( const sol::table &values,
                                     const char *key )
{
    const sol::object value = values.raw_get<sol::object>( key );
    if( !value.valid() || value.get_type() == sol::type::nil ) {
        return std::nullopt;
    }
    if( value.get_type() != sol::type::table ) {
        throw std::runtime_error( std::string( "ModDefinition " ) + key + " must be a dense array" );
    }
    return bounded_string_array( value.as<sol::table>(), key );
}
} // namespace

mod_definition make_mod_definition( const sol::table &values )
{
    mod_definition result;
    set_optional_field( values, "id", result.id, result.id_set );
    set_mod_text( values.raw_get<sol::object>( "name" ), "ModDefinition name",
                  result.name, result.localized_name, result.name_set );
    set_optional_field( values, "version", result.version, result.version_set );
    set_optional_field( values, "entry", result.entry, result.entry_set );
    if( const auto path = values.get<sol::optional<std::string>>( "data_path" ) ) {
        result.data_path = *path;
    }
    set_mod_text( values.raw_get<sol::object>( "description" ), "ModDefinition description",
                  result.description, result.localized_description, result.description_set );
    set_optional_field( values, "category", result.category, result.category_set );
    set_optional_field( values, "core", result.core, result.core_set );
    result.load_with_data = values.get_or( "load_with_data", false );
    set_optional_field( values, "ordered_data_files", result.ordered_data_files,
                        result.ordered_data_files_set );
    const sol::object world_options = values.raw_get<sol::object>( "world_options" );
    if( world_options.valid() && world_options.get_type() != sol::type::nil ) {
        if( world_options.get_type() != sol::type::table ) {
            throw std::runtime_error( "ModDefinition world_options must be a table" );
        }
        result.world_options = read_world_options( world_options.as<sol::table>() );
    }
    const sol::object interactions = values.raw_get<sol::object>( "interaction_world_options" );
    if( interactions.valid() && interactions.get_type() != sol::type::nil ) {
        if( interactions.get_type() != sol::type::table ) {
            throw std::runtime_error( "ModDefinition interaction_world_options must be a table" );
        }
        result.interaction_world_options =
            read_interaction_world_options( interactions.as<sol::table>() );
    }
    if( auto dependencies = read_metadata_array( values, "dependencies" ) ) {
        result.dependencies = std::move( *dependencies );
        result.dependencies_set = true;
    }
    if( auto authors = read_metadata_array( values, "authors" ) ) {
        result.authors = std::move( *authors );
        result.authors_set = true;
    }
    result.conflicts = read_metadata_array( values, "conflicts" );
    result.maintainers = read_metadata_array( values, "maintainers" );
    result.loading_images = read_metadata_array( values, "loading_images" );
    if( const auto disabled = values.get<sol::optional<bool>>( "disable_other_loading_screens" ) ) {
        result.disable_other_loading_screens = *disabled;
    }
    if( const auto obsolete = values.get<sol::optional<bool>>( "obsolete" ) ) {
        result.obsolete = *obsolete;
    }
    return result;
}

} // namespace cata::lua_platform::loader_detail

#endif // CATA_ENABLE_LUA_PLATFORM
