#include "scripting/lua_platform/rt_services/impl.h"

#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <map>
#include <mutex>
#include <set>
#include <stdexcept>
#include <string>
#include <string_view>
#include <thread>
#include <unordered_map>
#include <utility>
#include <vector>

#include "domains/systems/catacharset.h"
#include "domains/worldgen/mapgen.h"

namespace cata::lua_platform::rt_services_detail
{

namespace
{
struct mapgen_write_depth_registry {
    std::mutex mutex;
    std::unordered_map<std::thread::id, std::size_t> by_thread;
};

mapgen_write_depth_registry &write_depth_registry()
{
    static mapgen_write_depth_registry registry;
    return registry;
}
} // namespace

void enter_platform_mapgen_callback_write()
{
    mapgen_write_depth_registry &reg = write_depth_registry();
    std::lock_guard<std::mutex> lock( reg.mutex );
    ++reg.by_thread[std::this_thread::get_id()];
}

void leave_platform_mapgen_callback_write() noexcept
{
    try {
        mapgen_write_depth_registry &reg = write_depth_registry();
        std::lock_guard<std::mutex> lock( reg.mutex );
        const auto it = reg.by_thread.find( std::this_thread::get_id() );
        if( it != reg.by_thread.end() ) {
            if( it->second > 1 ) {
                --it->second;
            } else {
                reg.by_thread.erase( it );
            }
        }
    } catch( ... ) {
    }
}

std::size_t current_platform_mapgen_callback_write_depth()
{
    mapgen_write_depth_registry &reg = write_depth_registry();
    std::lock_guard<std::mutex> lock( reg.mutex );
    const auto it = reg.by_thread.find( std::this_thread::get_id() );
    return it != reg.by_thread.end() ? it->second : 0;
}

void validate_platform_mapgen_descriptor_keys(
    const sol::table &descriptor, const std::set<std::string> &allowed,
    const std::string_view operation )
{
    for( const auto &entry : descriptor ) {
        if( entry.first.get_type() != sol::type::string ) {
            throw std::invalid_argument( "ccb.services.mapgen " +
                                         std::string( operation ) +
                                         " option keys must be strings" );
        }
        const std::string key = entry.first.as<std::string>();
        if( allowed.count( key ) == 0 ) {
            throw std::invalid_argument( "ccb.services.mapgen " +
                                         std::string( operation ) +
                                         " received unknown option '" + key + "'" );
        }
    }
}

std::vector<std::string> platform_mapgen_string_array(
    const sol::object &source, const std::string_view label,
    const std::size_t maximum, const bool allow_string,
    const bool sort_values )
{
    if( !source.valid() || source.get_type() == sol::type::nil ) {
        return {};
    }
    if( allow_string && source.get_type() == sol::type::string ) {
        return { source.as<std::string>() };
    }
    if( source.get_type() != sol::type::table ) {
        throw std::invalid_argument( std::string( label ) +
                                     " must be an array table" );
    }
    const sol::table values = source.as<sol::table>();
    const std::size_t count = require_dense_array( values, label, 0, maximum );
    std::vector<std::string> result;
    result.reserve( count );
    for( std::size_t index = 1; index <= count; ++index ) {
        const sol::object value = values.raw_get<sol::object>( index );
        if( value.get_type() != sol::type::string ) {
            throw std::invalid_argument( std::string( label ) +
                                         " must contain strings" );
        }
        const std::string id = value.as<std::string>();
        if( id.empty() || id.size() > 256 ||
            id.find( '\0' ) != std::string::npos ) {
            throw std::invalid_argument( std::string( label ) +
                                         " contains an invalid id" );
        }
        result.push_back( id );
    }
    if( sort_values ) {
        std::sort( result.begin(), result.end() );
        if( std::adjacent_find( result.begin(), result.end() ) != result.end() ) {
            throw std::invalid_argument( std::string( label ) +
                                         " cannot contain duplicates" );
        }
    } else {
        std::set<std::string> unique;
        for( const std::string &value : result ) {
            if( !unique.insert( value ).second ) {
                throw std::invalid_argument( std::string( label ) +
                                             " cannot contain duplicates" );
            }
        }
    }
    return result;
}

static std::map<std::string, sol::object> platform_mapgen_symbol_map(
    const sol::object &source, const std::string_view label )
{
    if( !source.valid() || source.get_type() == sol::type::nil ) {
        return {};
    }
    if( source.get_type() != sol::type::table ) {
        throw std::invalid_argument( std::string( label ) + " must be a table" );
    }
    std::map<std::string, sol::object> result;
    const sol::table symbols = source.as<sol::table>();
    if( symbols.size() > 4096 ) {
        throw std::invalid_argument( std::string( label ) + " has too many symbols" );
    }
    for( const auto &entry : symbols ) {
        if( entry.first.get_type() != sol::type::string ) {
            throw std::invalid_argument( std::string( label ) +
                                         " keys must be strings" );
        }
        const std::string glyph = entry.first.as<std::string>();
        static_cast<void>( map_key( glyph ) );
        if( !entry.second.valid() || entry.second.get_type() == sol::type::nil ||
            ( entry.second.get_type() != sol::type::string &&
              entry.second.get_type() != sol::type::function &&
              entry.second.get_type() != sol::type::table ) ) {
            throw std::invalid_argument( std::string( label ) +
                                         " values must be strings, functions, or tables" );
        }
        result.emplace( glyph, entry.second );
    }
    return result;
}

static std::uint64_t next_platform_mapgen_registration_id( runtime &owner )
{
    if( owner.next_mapgen_registration_id == 0 ) {
        throw std::runtime_error( "ccb.services.mapgen registration id space is exhausted" );
    }
    return owner.next_mapgen_registration_id++;
}

std::uint64_t register_platform_mapgen_palette(
    runtime &owner, const sol::table &descriptor )
{
    if( owner.world_is_ready ) {
        throw std::runtime_error(
            "ccb.services.mapgen register_palette is only available during bootstrap" );
    }
    validate_platform_mapgen_descriptor_keys(
        descriptor, { "id", "palettes", "symbols", "mapping" },
        "register_palette" );
    const std::string id = descriptor.get_or( "id", std::string() );
    if( id.empty() || id.size() > 256 || id.find( '\0' ) != std::string::npos ) {
        throw std::invalid_argument(
            "ccb.services.mapgen palette id must contain 1 to 256 non-NUL bytes" );
    }
    runtime::declarative_mapgen_palette replacement;
    replacement.parents = platform_mapgen_string_array(
                              descriptor.raw_get<sol::object>( "palettes" ),
                              "mapgen palette parents", 256, true, false );
    sol::object symbols = descriptor.raw_get<sol::object>( "symbols" );
    if( ( !symbols.valid() || symbols.get_type() == sol::type::nil ) &&
        descriptor.raw_get<sol::object>( "mapping" ).valid() ) {
        symbols = descriptor.raw_get<sol::object>( "mapping" );
    }
    replacement.symbols = platform_mapgen_symbol_map(
                              symbols, "mapgen palette symbols" );
    const auto existing = owner.mapgen_palettes.find( id );
    if( existing != owner.mapgen_palettes.end() ) {
        replacement.registration_id = existing->second.registration_id;
        existing->second = std::move( replacement );
        return existing->second.registration_id;
    }
    if( owner.mapgen_palettes.size() >= 4096 ) {
        throw std::runtime_error( "ccb.services.mapgen palette limit reached" );
    }
    replacement.registration_id = next_platform_mapgen_registration_id( owner );
    const std::uint64_t result = replacement.registration_id;
    owner.mapgen_palettes.emplace( id, std::move( replacement ) );
    return result;
}

std::uint64_t register_platform_declarative_mapgen(
    runtime &owner, const sol::table &descriptor )
{
    if( owner.world_is_ready ) {
        throw std::runtime_error(
            "ccb.services.mapgen define is only available during bootstrap" );
    }
    validate_platform_mapgen_descriptor_keys( descriptor, {
        "id", "terrain_ids", "z_min", "z_max", "primary", "offset_x",
        "offset_y", "fill_terrain", "rows", "palettes", "symbols", "mapping",
        "before_generate", "after_generate", "on_generate"
    }, "define" );
    runtime::declarative_mapgen_definition replacement;
    replacement.id = descriptor.get_or( "id", std::string() );
    if( replacement.id.empty() || replacement.id.size() > 256 ||
        replacement.id.find( '\0' ) != std::string::npos ) {
        throw std::invalid_argument(
            "ccb.services.mapgen definition id must contain 1 to 256 non-NUL bytes" );
    }
    replacement.terrain_ids = platform_mapgen_string_array(
                                  descriptor.raw_get<sol::object>( "terrain_ids" ),
                                  "mapgen terrain_ids", 4096, true );
    replacement.z_min = descriptor.get_or( "z_min", std::numeric_limits<int>::min() );
    replacement.z_max = descriptor.get_or( "z_max", std::numeric_limits<int>::max() );
    replacement.primary = descriptor.get_or( "primary", true );
    replacement.offset_x = descriptor.get_or( "offset_x", 0 );
    replacement.offset_y = descriptor.get_or( "offset_y", 0 );
    replacement.fill_terrain = descriptor.get_or( "fill_terrain", std::string() );
    if( replacement.z_min > replacement.z_max || replacement.offset_x < 0 ||
        replacement.offset_y < 0 || replacement.offset_x >= 24 ||
        replacement.offset_y >= 24 || replacement.fill_terrain.size() > 256 ||
        replacement.fill_terrain.find( '\0' ) != std::string::npos ) {
        throw std::invalid_argument(
            "ccb.services.mapgen definition bounds are invalid" );
    }
    const sol::object rows = descriptor.raw_get<sol::object>( "rows" );
    if( rows.valid() && rows.get_type() != sol::type::nil ) {
        if( rows.get_type() != sol::type::table ) {
            throw std::invalid_argument( "mapgen rows must be an array table" );
        }
        const sol::table row_values = rows.as<sol::table>();
        const std::size_t height = require_dense_array( row_values, "mapgen rows", 0, 24 );
        replacement.rows.reserve( height );
        std::size_t width = 0;
        for( std::size_t index = 1; index <= height; ++index ) {
            const sol::object raw_row = row_values.raw_get<sol::object>( index );
            if( raw_row.get_type() != sol::type::string ) {
                throw std::invalid_argument( "mapgen rows must contain strings" );
            }
            std::vector<std::string> row = utf8_display_split(
                                               raw_row.as<std::string>() );
            if( index == 1 ) {
                width = row.size();
            } else if( row.size() != width ) {
                throw std::invalid_argument( "mapgen rows must have equal display width" );
            }
            if( width > 24 || replacement.offset_x + static_cast<int>( width ) > 24 ) {
                throw std::invalid_argument( "mapgen rows exceed the 24-cell map width" );
            }
            replacement.rows.push_back( std::move( row ) );
        }
        if( replacement.offset_y + static_cast<int>( height ) > 24 ) {
            throw std::invalid_argument( "mapgen rows exceed the 24-cell map height" );
        }
    }
    replacement.palettes = platform_mapgen_string_array(
                               descriptor.raw_get<sol::object>( "palettes" ),
                               "mapgen palettes", 256, true, false );
    sol::object symbols = descriptor.raw_get<sol::object>( "symbols" );
    if( ( !symbols.valid() || symbols.get_type() == sol::type::nil ) &&
        descriptor.raw_get<sol::object>( "mapping" ).valid() ) {
        symbols = descriptor.raw_get<sol::object>( "mapping" );
    }
    replacement.symbols = platform_mapgen_symbol_map(
                              symbols, "mapgen definition symbols" );
    replacement.before_generate = descriptor.raw_get<sol::object>( "before_generate" );
    replacement.after_generate = descriptor.raw_get<sol::object>( "after_generate" );
    if( ( !replacement.after_generate.valid() ||
          replacement.after_generate.get_type() == sol::type::nil ) &&
        descriptor.raw_get<sol::object>( "on_generate" ).valid() ) {
        replacement.after_generate = descriptor.raw_get<sol::object>( "on_generate" );
    }
    for( const std::pair<const char *, sol::object *> &callback : {
             std::pair<const char *, sol::object *>( "before_generate",
                     &replacement.before_generate ),
             std::pair<const char *, sol::object *>( "after_generate",
                     &replacement.after_generate )
         } ) {
        if( callback.second->valid() && callback.second->get_type() != sol::type::nil &&
            callback.second->get_type() != sol::type::function ) {
            throw std::invalid_argument( std::string( "mapgen " ) + callback.first +
                                         " must be a function" );
        }
    }
    if( replacement.rows.empty() && replacement.fill_terrain.empty() &&
        ( !replacement.before_generate.valid() ||
          replacement.before_generate.get_type() == sol::type::nil ) &&
        ( !replacement.after_generate.valid() ||
          replacement.after_generate.get_type() == sol::type::nil ) ) {
        throw std::invalid_argument(
            "mapgen definition requires rows, fill_terrain, or a callback" );
    }
    const auto existing = std::find_if(
                              owner.declarative_mapgens.begin(),
                              owner.declarative_mapgens.end(),
    [&replacement]( const runtime::declarative_mapgen_definition & entry ) {
        return entry.id == replacement.id;
    } );
    if( existing != owner.declarative_mapgens.end() ) {
        replacement.registration_id = existing->registration_id;
        *existing = std::move( replacement );
        return existing->registration_id;
    }
    if( owner.declarative_mapgens.size() >= 4096 ) {
        throw std::runtime_error( "ccb.services.mapgen definition limit reached" );
    }
    replacement.registration_id = next_platform_mapgen_registration_id( owner );
    const std::uint64_t result = replacement.registration_id;
    owner.declarative_mapgens.push_back( std::move( replacement ) );
    return result;
}

} // namespace cata::lua_platform::rt_services_detail

#endif // CATA_ENABLE_LUA_PLATFORM
