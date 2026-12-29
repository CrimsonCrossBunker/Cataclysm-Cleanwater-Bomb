#include "scripting/lua_platform/rt_services/impl.h"

#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <limits>
#include <map>
#include <set>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "domains/worldgen/mod_tileset.h"

namespace cata::lua_platform::rt_services_detail
{

namespace
{

void validate_platform_tileset_descriptor_keys(
    const sol::table &descriptor, const std::set<std::string> &allowed,
    const std::string_view description )
{
    for( const auto &entry : descriptor ) {
        if( entry.first.get_type() != sol::type::string ) {
            throw std::invalid_argument( std::string( description ) +
                                         " keys must be strings" );
        }
        const std::string key = entry.first.as<std::string>();
        if( allowed.count( key ) == 0 ) {
            throw std::invalid_argument( std::string( description ) +
                                         " received unknown option '" + key + "'" );
        }
    }
}

std::int64_t platform_tileset_integer(
    const sol::table &descriptor, const std::string_view key,
    const std::int64_t fallback, const std::int64_t minimum,
    const std::int64_t maximum )
{
    const sol::object value = descriptor.raw_get<sol::object>( std::string( key ) );
    if( !value.valid() || value.get_type() == sol::type::nil ) {
        return fallback;
    }
    if( !value.is<lua_Integer>() ) {
        throw std::invalid_argument( "Lua-first tileset " + std::string( key ) +
                                     " must be an integer" );
    }
    const std::int64_t result = value.as<std::int64_t>();
    if( result < minimum || result > maximum ) {
        throw std::invalid_argument( "Lua-first tileset " + std::string( key ) +
                                     " is outside its supported range" );
    }
    return result;
}

double platform_tileset_number(
    const sol::table &descriptor, const std::string_view key,
    const double fallback, const double minimum, const double maximum )
{
    const sol::object value = descriptor.raw_get<sol::object>( std::string( key ) );
    if( !value.valid() || value.get_type() == sol::type::nil ) {
        return fallback;
    }
    if( value.get_type() != sol::type::number ) {
        throw std::invalid_argument( "Lua-first tileset " + std::string( key ) +
                                     " must be a number" );
    }
    const double result = value.as<double>();
    if( !std::isfinite( result ) || result < minimum || result > maximum ) {
        throw std::invalid_argument( "Lua-first tileset " + std::string( key ) +
                                     " is outside its supported range" );
    }
    return result;
}

bool platform_tileset_boolean(
    const sol::table &descriptor, const std::string_view key,
    const bool fallback )
{
    const sol::object value = descriptor.raw_get<sol::object>( std::string( key ) );
    if( !value.valid() || value.get_type() == sol::type::nil ) {
        return fallback;
    }
    if( value.get_type() != sol::type::boolean ) {
        throw std::invalid_argument( "Lua-first tileset " + std::string( key ) +
                                     " must be a boolean" );
    }
    return value.as<bool>();
}

std::vector<int> platform_tileset_sprite_tuple(
    const sol::object &source, const std::string_view description )
{
    std::vector<int> result;
    if( source.is<lua_Integer>() ) {
        const std::int64_t sprite = source.as<std::int64_t>();
        if( sprite < 0 || sprite > std::numeric_limits<int>::max() ) {
            throw std::invalid_argument( std::string( description ) +
                                         " contains an invalid sprite index" );
        }
        result.push_back( static_cast<int>( sprite ) );
        return result;
    }
    if( source.get_type() != sol::type::table ) {
        throw std::invalid_argument( std::string( description ) +
                                     " must be an integer or a 1/2/4-integer array" );
    }
    const sol::table values = source.as<sol::table>();
    const std::size_t count = require_dense_array( values, description, 1, 4 );
    if( count != 1 && count != 2 && count != 4 ) {
        throw std::invalid_argument( std::string( description ) +
                                     " must contain 1, 2, or 4 sprite indices" );
    }
    result.reserve( count );
    for( std::size_t index = 1; index <= count; ++index ) {
        const sol::object value = values.raw_get<sol::object>( index );
        if( !value.is<lua_Integer>() ) {
            throw std::invalid_argument( std::string( description ) +
                                         " must contain native integers" );
        }
        const std::int64_t sprite = value.as<std::int64_t>();
        if( sprite < 0 || sprite > std::numeric_limits<int>::max() ) {
            throw std::invalid_argument( std::string( description ) +
                                         " contains an invalid sprite index" );
        }
        result.push_back( static_cast<int>( sprite ) );
    }
    return result;
}

std::vector<mod_tileset_sprite_variation> platform_tileset_sprite_variations(
    const sol::object &source, const std::string_view description )
{
    if( !source.valid() || source.get_type() == sol::type::nil ) {
        return {};
    }
    if( source.is<lua_Integer>() ) {
        return { { platform_tileset_sprite_tuple( source, description ), 1 } };
    }
    if( source.get_type() != sol::type::table ) {
        throw std::invalid_argument( std::string( description ) +
                                     " must be a sprite or variation array" );
    }
    const sol::table values = source.as<sol::table>();
    const std::size_t count = require_dense_array( values, description, 1, 1024 );
    const sol::object first = values.raw_get<sol::object>( 1 );
    if( first.is<lua_Integer>() ) {
        return { { platform_tileset_sprite_tuple( source, description ), 1 } };
    }
    std::vector<mod_tileset_sprite_variation> result;
    result.reserve( count );
    std::int64_t total_weight = 0;
    for( std::size_t index = 1; index <= count; ++index ) {
        const sol::object raw_variation = values.raw_get<sol::object>( index );
        if( raw_variation.get_type() != sol::type::table ) {
            throw std::invalid_argument( std::string( description ) +
                                         " cannot mix sprites and weighted variations" );
        }
        const sol::table variation = raw_variation.as<sol::table>();
        validate_platform_tileset_descriptor_keys(
            variation, { "weight", "sprite" }, description );
        const sol::object sprite = variation.raw_get<sol::object>( "sprite" );
        if( !sprite.valid() || sprite.get_type() == sol::type::nil ) {
            throw std::invalid_argument( std::string( description ) +
                                         " variation requires sprite" );
        }
        const std::int64_t weight = platform_tileset_integer(
                                        variation, "weight", 1, 1, 1000000 );
        if( total_weight > 1000000000 - weight ) {
            throw std::invalid_argument( std::string( description ) +
                                         " total variation weight is too large" );
        }
        total_weight += weight;
        result.push_back( {
            platform_tileset_sprite_tuple( sprite, description ),
            static_cast<int>( weight )
        } );
    }
    return result;
}

std::vector<std::string> platform_tileset_ids(
    const sol::object &source, const std::string_view description,
    const bool single )
{
    if( single && source.get_type() != sol::type::string ) {
        throw std::invalid_argument( std::string( description ) +
                                     " must be a single string id" );
    }
    return platform_mapgen_string_array(
               source, description, single ? 1 : 256, true, false );
}

std::optional<bool> read_optional_tileset_bool(
    const sol::table &descriptor, const char *key, const char *err_msg )
{
    const sol::object obj = descriptor.raw_get<sol::object>( key );
    if( !obj.valid() || obj.get_type() == sol::type::nil ) {
        return std::nullopt;
    }
    if( obj.get_type() != sol::type::boolean ) {
        throw std::invalid_argument( err_msg );
    }
    return obj.as<bool>();
}

std::optional<int> read_optional_tileset_int(
    const sol::table &descriptor, const char *key, const std::int64_t min_v,
    const std::int64_t max_v )
{
    const sol::object obj = descriptor.raw_get<sol::object>( key );
    if( !obj.valid() || obj.get_type() == sol::type::nil ) {
        return std::nullopt;
    }
    return static_cast<int>( platform_tileset_integer( descriptor, key, 0, min_v, max_v ) );
}

std::optional<std::array<int, 4>> read_optional_nine_slice( const sol::table &descriptor )
{
    const sol::object raw = descriptor.raw_get<sol::object>( "nine_slice" );
    if( !raw.valid() || raw.get_type() == sol::type::nil ) {
        return std::nullopt;
    }
    if( raw.get_type() != sol::type::table ) {
        throw std::invalid_argument( "Lua-first tileset nine_slice must be a 4-integer array" );
    }
    const sol::table tbl = raw.as<sol::table>();
    require_dense_array( tbl, "Lua-first tileset nine_slice", 4, 4 );
    std::array<int, 4> slice{};
    for( std::size_t idx = 1; idx <= 4; ++idx ) {
        const sol::object elem = tbl.raw_get<sol::object>( idx );
        if( !elem.is<lua_Integer>() ) {
            throw std::invalid_argument(
                "Lua-first tileset nine_slice must contain native integers" );
        }
        const std::int64_t val = elem.as<std::int64_t>();
        if( val < 0 || val > 4096 ) {
            throw std::invalid_argument(
                "Lua-first tileset nine_slice value is outside its supported range" );
        }
        slice[idx - 1] = static_cast<int>( val );
    }
    return slice;
}

mod_tileset_tile_definition platform_tileset_tile(
    const sol::table &descriptor, const bool subtile )
{
    validate_platform_tileset_descriptor_keys(
    descriptor, {
        "id", "fg", "bg", "multitile", "rotates", "subtile_scale", "animated",
        "height_3d", "vehicle_z_order", "mask_fg", "nine_slice", "additional_tiles"
    },
    subtile ? "Lua-first tileset subtile" : "Lua-first tileset tile" );
    mod_tileset_tile_definition result;
    result.ids = platform_tileset_ids(
                     descriptor.raw_get<sol::object>( "id" ),
                     subtile ? "Lua-first tileset subtile id" :
                     "Lua-first tileset tile id", subtile );
    if( result.ids.empty() ) {
        throw std::invalid_argument( "Lua-first tileset tile requires id" );
    }
    result.foreground = platform_tileset_sprite_variations(
                            descriptor.raw_get<sol::object>( "fg" ),
                            "Lua-first tileset foreground" );
    result.background = platform_tileset_sprite_variations(
                            descriptor.raw_get<sol::object>( "bg" ),
                            "Lua-first tileset background" );
    if( result.foreground.empty() && result.background.empty() ) {
        throw std::invalid_argument( "Lua-first tileset tile requires fg or bg sprites" );
    }
    result.multitile = platform_tileset_boolean( descriptor, "multitile", false );
    result.rotates = read_optional_tileset_bool(
                         descriptor, "rotates", "Lua-first tileset rotates must be a boolean" );
    result.subtile_scale = read_optional_tileset_bool(
                               descriptor, "subtile_scale",
                               "Lua-first tileset subtile_scale must be a boolean" );
    result.animated = platform_tileset_boolean( descriptor, "animated", false );
    result.height_3d = static_cast<int>( platform_tileset_integer(
            descriptor, "height_3d", 0, -4096, 4096 ) );
    result.vehicle_z_order = read_optional_tileset_int(
                                 descriptor, "vehicle_z_order", -10000, 10000 );
    result.mask_fg = read_optional_tileset_int(
                         descriptor, "mask_fg", 0, std::numeric_limits<int>::max() );
    result.nine_slice = read_optional_nine_slice( descriptor );
    const sol::object raw_additional = descriptor.raw_get<sol::object>( "additional_tiles" );
    if( raw_additional.valid() && raw_additional.get_type() != sol::type::nil ) {
        if( raw_additional.get_type() != sol::type::table ) {
            throw std::invalid_argument(
                "Lua-first tileset additional_tiles must be an array table" );
        }
        const sol::table additional = raw_additional.as<sol::table>();
        const std::size_t count = require_dense_array(
                                      additional, "Lua-first tileset additional_tiles",
                                      0, 256 );
        result.additional_tiles.reserve( count );
        for( std::size_t index = 1; index <= count; ++index ) {
            const sol::object raw_entry = additional.raw_get<sol::object>( index );
            if( raw_entry.get_type() != sol::type::table ) {
                throw std::invalid_argument(
                    "Lua-first tileset additional_tiles must contain tables" );
            }
            result.additional_tiles.push_back(
                platform_tileset_tile( raw_entry.as<sol::table>(), true ) );
        }
    }
    if( subtile && ( result.multitile || !result.additional_tiles.empty() ) ) {
        throw std::invalid_argument(
            "Lua-first tileset subtiles cannot contain nested multitiles" );
    }
    if( !subtile && result.multitile != !result.additional_tiles.empty() ) {
        throw std::invalid_argument(
            "Lua-first tileset multitile and additional_tiles must be provided together" );
    }
    return result;
}

bool platform_tileset_relative_file(
    const std::string &value, std::filesystem::path &relative )
{
    if( value.empty() || value.size() > 4096 ||
        value.find( '\0' ) != std::string::npos ) {
        return false;
    }
    relative = std::filesystem::u8path( value );
    if( relative.empty() || relative.is_absolute() || relative.has_root_path() ) {
        return false;
    }
    for( const std::filesystem::path &part : relative ) {
        if( part == std::filesystem::u8path( "." ) || part == std::filesystem::u8path( ".." ) ) {
            return false;
        }
    }
    relative = relative.lexically_normal();
    return !relative.empty();
}

[[maybe_unused]] bool platform_filesystem_path_is_within(
    const std::filesystem::path &path,
    const std::filesystem::path &directory )
{
    auto path_part = path.begin();
    for( auto directory_part = directory.begin();
         directory_part != directory.end(); ++directory_part, ++path_part ) {
        if( path_part == path.end() || *path_part != *directory_part ) {
            return false;
        }
    }
    return true;
}

mod_tileset_ascii_definition platform_tileset_ascii(
    const sol::table &descriptor )
{
    validate_platform_tileset_descriptor_keys(
        descriptor, { "offset", "color", "bold" },
        "Lua-first tileset ASCII set" );
    mod_tileset_ascii_definition result;
    result.offset = static_cast<int>( platform_tileset_integer(
                                          descriptor, "offset", 0, -255,
                                          std::numeric_limits<int>::max() ) );
    const sol::object raw_color = descriptor.raw_get<sol::object>( "color" );
    std::string color = "DEFAULT";
    if( raw_color.valid() && raw_color.get_type() != sol::type::nil ) {
        if( raw_color.get_type() != sol::type::string ) {
            throw std::invalid_argument(
                "Lua-first tileset ASCII color must be a string" );
        }
        color = raw_color.as<std::string>();
    }
    static const std::map<std::string, mod_tileset_ascii_color> colors = {
        { "DEFAULT", mod_tileset_ascii_color::default_color },
        { "BLACK", mod_tileset_ascii_color::black },
        { "RED", mod_tileset_ascii_color::red },
        { "GREEN", mod_tileset_ascii_color::green },
        { "YELLOW", mod_tileset_ascii_color::yellow },
        { "BLUE", mod_tileset_ascii_color::blue },
        { "MAGENTA", mod_tileset_ascii_color::magenta },
        { "CYAN", mod_tileset_ascii_color::cyan },
        { "WHITE", mod_tileset_ascii_color::white }
    };
    const auto found = colors.find( color );
    if( found == colors.end() ) {
        throw std::invalid_argument(
            "Lua-first tileset ASCII color is invalid" );
    }
    result.color = found->second;
    result.bold = platform_tileset_boolean( descriptor, "bold", false );
    return result;
}

std::vector<std::string> read_platform_tileset_string_array(
    const sol::table &descriptor, const std::string_view key,
    const std::string_view description )
{
    std::vector<std::string> result;
    const sol::object raw = descriptor.raw_get<sol::object>( std::string( key ) );
    if( !raw.valid() || raw.get_type() == sol::type::nil ) {
        return result;
    }
    if( raw.get_type() != sol::type::table ) {
        throw std::invalid_argument( std::string( description ) + " must be an array table" );
    }
    const sol::table arr = raw.as<sol::table>();
    const std::size_t count = require_dense_array( arr, description, 0, 256 );
    result.reserve( count );
    for( std::size_t index = 1; index <= count; ++index ) {
        const sol::object item = arr.raw_get<sol::object>( index );
        if( item.get_type() != sol::type::string ) {
            throw std::invalid_argument( std::string( description ) + " must contain strings" );
        }
        result.push_back( item.as<std::string>() );
    }
    return result;
}

mod_tileset_state_modifier_tile platform_tileset_state_modifier_tile(
    const sol::table &descriptor )
{
    validate_platform_tileset_descriptor_keys(
        descriptor, { "id", "fg", "offset_x", "offset_y" },
        "Lua-first tileset state modifier tile" );
    mod_tileset_state_modifier_tile tile;
    const sol::object raw_id = descriptor.raw_get<sol::object>( "id" );
    if( raw_id.get_type() != sol::type::string || raw_id.as<std::string>().empty() ) {
        throw std::invalid_argument(
            "Lua-first tileset state modifier tile requires a non-empty string id" );
    }
    tile.state_id = raw_id.as<std::string>();
    const sol::object raw_fg = descriptor.raw_get<sol::object>( "fg" );
    if( raw_fg.valid() && raw_fg.get_type() != sol::type::nil ) {
        if( !raw_fg.is<lua_Integer>() ) {
            throw std::invalid_argument(
                "Lua-first tileset state modifier tile fg must be an integer or nil" );
        }
        const std::int64_t fg_val = raw_fg.as<std::int64_t>();
        if( fg_val < 0 || fg_val > std::numeric_limits<int>::max() ) {
            throw std::invalid_argument(
                "Lua-first tileset state modifier tile fg is outside its supported range" );
        }
        tile.fg = static_cast<int>( fg_val );
    }
    const sol::object raw_ox = descriptor.raw_get<sol::object>( "offset_x" );
    if( raw_ox.valid() && raw_ox.get_type() != sol::type::nil ) {
        tile.offset_x = static_cast<int>( platform_tileset_integer(
                                              descriptor, "offset_x", 0, -4096, 4096 ) );
    }
    const sol::object raw_oy = descriptor.raw_get<sol::object>( "offset_y" );
    if( raw_oy.valid() && raw_oy.get_type() != sol::type::nil ) {
        tile.offset_y = static_cast<int>( platform_tileset_integer(
                                              descriptor, "offset_y", 0, -4096, 4096 ) );
    }
    return tile;
}

std::vector<mod_tileset_state_modifier_group> read_platform_tileset_state_modifiers(
    const sol::table &descriptor )
{
    std::vector<mod_tileset_state_modifier_group> result;
    const sol::object raw = descriptor.raw_get<sol::object>( "state_modifiers" );
    if( !raw.valid() || raw.get_type() == sol::type::nil ) {
        return result;
    }
    if( raw.get_type() != sol::type::table ) {
        throw std::invalid_argument(
            "Lua-first tileset state_modifiers must be an array table" );
    }
    const sol::table groups = raw.as<sol::table>();
    const std::size_t count = require_dense_array(
                                  groups, "Lua-first tileset state_modifiers", 0, 256 );
    result.reserve( count );
    for( std::size_t i = 1; i <= count; ++i ) {
        const sol::object raw_group = groups.raw_get<sol::object>( i );
        if( raw_group.get_type() != sol::type::table ) {
            throw std::invalid_argument(
                "Lua-first tileset state_modifiers entries must be tables" );
        }
        const sol::table tbl = raw_group.as<sol::table>();
        validate_platform_tileset_descriptor_keys(
            tbl, { "id", "override", "use_offset", "whitelist", "blacklist", "tiles" },
            "Lua-first tileset state modifier group" );
        mod_tileset_state_modifier_group group;
        const sol::object raw_id = tbl.raw_get<sol::object>( "id" );
        if( raw_id.get_type() != sol::type::string || raw_id.as<std::string>().empty() ) {
            throw std::invalid_argument(
                "Lua-first tileset state modifier group requires a non-empty string id" );
        }
        group.id = raw_id.as<std::string>();
        group.override_lower = platform_tileset_boolean( tbl, "override", false );
        group.use_offset = platform_tileset_boolean( tbl, "use_offset", true );
        group.whitelist = read_platform_tileset_string_array(
                              tbl, "whitelist", "Lua-first tileset state modifier whitelist" );
        group.blacklist = read_platform_tileset_string_array(
                              tbl, "blacklist", "Lua-first tileset state modifier blacklist" );
        const sol::object raw_tiles = tbl.raw_get<sol::object>( "tiles" );
        if( raw_tiles.get_type() != sol::type::table ) {
            throw std::invalid_argument(
                "Lua-first tileset state modifier group requires a tiles array" );
        }
        const sol::table tiles = raw_tiles.as<sol::table>();
        const std::size_t tile_count = require_dense_array(
                                           tiles, "Lua-first tileset state modifier tiles", 0, 256 );
        group.tiles.reserve( tile_count );
        for( std::size_t j = 1; j <= tile_count; ++j ) {
            const sol::object raw_tile = tiles.raw_get<sol::object>( j );
            if( raw_tile.get_type() != sol::type::table ) {
                throw std::invalid_argument(
                    "Lua-first tileset state modifier tiles must contain tables" );
            }
            group.tiles.push_back(
                platform_tileset_state_modifier_tile( raw_tile.as<sol::table>() ) );
        }
        result.push_back( std::move( group ) );
    }
    return result;
}

void read_atlas_transparency( const sol::table &descriptor, mod_tileset_atlas_definition &result )
{
    const sol::object transparency = descriptor.raw_get<sol::object>( "transparency" );
    if( !transparency.valid() || transparency.get_type() == sol::type::nil ) {
        return;
    }
    if( transparency.get_type() != sol::type::table ) {
        throw std::invalid_argument( "Lua-first tileset transparency must be a table" );
    }
    const sol::table color = transparency.as<sol::table>();
    validate_platform_tileset_descriptor_keys(
        color, { "r", "g", "b" }, "Lua-first tileset transparency" );
    result.transparency_r = static_cast<int>( platform_tileset_integer( color, "r", -1, -1, 255 ) );
    result.transparency_g = static_cast<int>( platform_tileset_integer( color, "g", -1, -1, 255 ) );
    result.transparency_b = static_cast<int>( platform_tileset_integer( color, "b", -1, -1, 255 ) );
    const bool disabled = result.transparency_r == -1 && result.transparency_g == -1 &&
                          result.transparency_b == -1;
    const bool enabled = result.transparency_r >= 0 && result.transparency_g >= 0 &&
                         result.transparency_b >= 0;
    if( !disabled && !enabled ) {
        throw std::invalid_argument(
            "Lua-first tileset transparency must provide all RGB channels or disable all" );
    }
}

template<typename ParseFn, typename OutVec>
void read_optional_table_array( const sol::table &descriptor, const char *key,
                                const char *array_desc, const char *elem_err,
                                const std::size_t max_count, const bool required,
                                OutVec &out, ParseFn &&parse_fn )
{
    const sol::object raw = descriptor.raw_get<sol::object>( key );
    if( !raw.valid() || raw.get_type() == sol::type::nil ) {
        if( required ) {
            throw std::invalid_argument( std::string( "Lua-first tileset atlas requires a " ) +
                                         key + " array" );
        }
        return;
    }
    if( raw.get_type() != sol::type::table ) {
        throw std::invalid_argument( std::string( "Lua-first tileset " ) + key +
                                     " must be an array table" );
    }
    const sol::table tbl = raw.as<sol::table>();
    const std::size_t count = require_dense_array( tbl, array_desc, 0, max_count );
    out.reserve( count );
    for( std::size_t i = 1; i <= count; ++i ) {
        const sol::object item = tbl.raw_get<sol::object>( i );
        if( item.get_type() != sol::type::table ) {
            throw std::invalid_argument( elem_err );
        }
        out.push_back( parse_fn( item.as<sol::table>() ) );
    }
}

void read_atlas_tiles_and_ascii(
    const sol::table &descriptor, mod_tileset_atlas_definition &result )
{
    read_optional_table_array( descriptor, "tiles", "Lua-first tileset atlas tiles",
                               "Lua-first tileset atlas tiles must contain tables", 65536,
                               result.spec_version < 2, result.tiles, []( const sol::table & t ) {
        return platform_tileset_tile( t, false );
    } );
    read_optional_table_array( descriptor, "ascii", "Lua-first tileset ascii",
                               "Lua-first tileset ascii must contain tables", 256,
                               false, result.ascii, []( const sol::table & t ) {
        return platform_tileset_ascii( t );
    } );
}

mod_tileset_atlas_definition platform_tileset_atlas(
    const sol::table &descriptor )
{
    validate_platform_tileset_descriptor_keys(
    descriptor, {
        "file", "spec_version", "sprite_width", "sprite_height", "sprite_offset_x",
        "sprite_offset_y", "sprite_offset_x_retracted",
        "sprite_offset_y_retracted", "pixelscale", "transparency", "tiles",
        "ascii", "state_modifiers", "global_warp_whitelist",
        "global_warp_blacklist"
    },
    "Lua-first tileset atlas" );
    mod_tileset_atlas_definition result;
    const auto read_int = [&]( const char *key, const std::int64_t def,
                               const std::int64_t lo, const std::int64_t hi ) {
        return static_cast<int>( platform_tileset_integer( descriptor, key, def, lo, hi ) );
    };
    result.spec_version = read_int( "spec_version", 1, 1, 100 );
    const sol::object file = descriptor.raw_get<sol::object>( "file" );
    if( file.get_type() != sol::type::string ) {
        throw std::invalid_argument( "Lua-first tileset atlas requires a relative file" );
    }
    std::filesystem::path relative;
    if( !platform_tileset_relative_file( file.as<std::string>(), relative ) ) {
        throw std::invalid_argument( "Lua-first tileset atlas file must stay within the Mod root" );
    }
    result.file = relative.generic_u8string();
    result.sprite_width = read_int( "sprite_width", 0, 0, 4096 );
    result.sprite_height = read_int( "sprite_height", 0, 0, 4096 );
    if( ( result.sprite_width == 0 ) != ( result.sprite_height == 0 ) ) {
        throw std::invalid_argument(
            "Lua-first tileset sprite_width and sprite_height must be provided together" );
    }
    result.sprite_offset_x = read_int( "sprite_offset_x", 0, -4096, 4096 );
    result.sprite_offset_y = read_int( "sprite_offset_y", 0, -4096, 4096 );
    result.sprite_offset_x_retracted =
        read_int( "sprite_offset_x_retracted", result.sprite_offset_x, -4096, 4096 );
    result.sprite_offset_y_retracted =
        read_int( "sprite_offset_y_retracted", result.sprite_offset_y, -4096, 4096 );
    result.pixelscale = static_cast<float>( platform_tileset_number(
            descriptor, "pixelscale", 1.0, 0.0001, 64.0 ) );
    read_atlas_transparency( descriptor, result );
    read_atlas_tiles_and_ascii( descriptor, result );
    result.state_modifiers = read_platform_tileset_state_modifiers( descriptor );
    result.global_warp_whitelist = read_platform_tileset_string_array(
                                       descriptor, "global_warp_whitelist",
                                       "Lua-first tileset global_warp_whitelist" );
    result.global_warp_blacklist = read_platform_tileset_string_array(
                                       descriptor, "global_warp_blacklist",
                                       "Lua-first tileset global_warp_blacklist" );
    if( result.spec_version < 2 && result.tiles.empty() && result.ascii.empty() &&
        result.state_modifiers.empty() ) {
        throw std::invalid_argument(
            "Lua-first tileset atlas requires tiles, ascii, or state_modifiers mappings" );
    }
    return result;
}

std::vector<mod_tileset_atlas_definition> read_platform_tileset_atlases(
    const sol::object &raw_atlases )
{
    std::vector<mod_tileset_atlas_definition> result;
    if( !raw_atlases.valid() || raw_atlases.get_type() == sol::type::nil ) {
        return result;
    }
    if( raw_atlases.get_type() != sol::type::table ) {
        throw std::invalid_argument( "Lua-first tileset atlases must be an array table" );
    }
    const sol::table atlases = raw_atlases.as<sol::table>();
    const std::size_t count = require_dense_array( atlases, "Lua-first tileset atlases", 0, 64 );
    result.reserve( count );
    for( std::size_t index = 1; index <= count; ++index ) {
        const sol::object raw_atlas = atlases.raw_get<sol::object>( index );
        if( raw_atlas.get_type() != sol::type::table ) {
            throw std::invalid_argument( "Lua-first tileset atlases must contain tables" );
        }
        result.push_back( platform_tileset_atlas( raw_atlas.as<sol::table>() ) );
    }
    return result;
}

std::vector<mod_tileset_overlay_ordering> read_platform_tileset_ordering(
    const sol::object &raw_ordering )
{
    std::vector<mod_tileset_overlay_ordering> result;
    if( !raw_ordering.valid() || raw_ordering.get_type() == sol::type::nil ) {
        return result;
    }
    if( raw_ordering.get_type() != sol::type::table ) {
        throw std::invalid_argument(
            "Lua-first tileset overlay_ordering must be an array table" );
    }
    const sol::table orderings = raw_ordering.as<sol::table>();
    const std::size_t count = require_dense_array(
                                  orderings, "Lua-first tileset overlay_ordering", 0, 4096 );
    result.reserve( count );
    for( std::size_t index = 1; index <= count; ++index ) {
        const sol::object raw_order = orderings.raw_get<sol::object>( index );
        if( raw_order.get_type() != sol::type::table ) {
            throw std::invalid_argument(
                "Lua-first tileset overlay_ordering must contain tables" );
        }
        const sol::table ordering = raw_order.as<sol::table>();
        validate_platform_tileset_descriptor_keys(
            ordering, { "id", "order" }, "Lua-first tileset overlay ordering entry" );
        mod_tileset_overlay_ordering entry;
        entry.ids = platform_tileset_ids(
                        ordering.raw_get<sol::object>( "id" ),
                        "Lua-first tileset overlay ordering id", false );
        if( entry.ids.empty() ) {
            throw std::invalid_argument( "Lua-first tileset overlay ordering requires id" );
        }
        entry.order = static_cast<int>( platform_tileset_integer(
                                            ordering, "order", 9999,
                                            std::numeric_limits<int>::min(),
                                            std::numeric_limits<int>::max() ) );
        result.push_back( std::move( entry ) );
    }
    return result;
}

void validate_tile_ids_unique( const mod_tileset_tile_definition &tile,
                               std::set<std::string> &mapped_ids )
{
    for( const std::string &id : tile.ids ) {
        if( !mapped_ids.insert( id ).second ) {
            throw std::invalid_argument(
                "Lua-first tileset contains duplicate tile id '" + id + "'" );
        }
        for( const mod_tileset_tile_definition &subtile : tile.additional_tiles ) {
            const std::string generated = id + "_" + subtile.ids.front();
            if( !mapped_ids.insert( generated ).second ) {
                throw std::invalid_argument(
                    "Lua-first tileset contains duplicate tile id '" + generated + "'" );
            }
        }
    }
}

void validate_platform_tileset_unique_ids( const mod_tileset_definition &result )
{
    std::set<std::string> mapped_ids;
    for( const mod_tileset_atlas_definition &atlas : result.atlases ) {
        for( const mod_tileset_tile_definition &tile : atlas.tiles ) {
            validate_tile_ids_unique( tile, mapped_ids );
        }
    }
    std::set<std::string> overlay_ids;
    for( const mod_tileset_overlay_ordering &ordering : result.overlay_ordering ) {
        for( const std::string &id : ordering.ids ) {
            if( !overlay_ids.insert( id ).second ) {
                throw std::invalid_argument(
                    "Lua-first tileset contains duplicate overlay ordering id '" + id + "'" );
            }
        }
    }
}

mod_tileset_definition platform_tileset_definition(
    const sol::table &descriptor )
{
    validate_platform_tileset_descriptor_keys(
        descriptor, { "id", "compatibility", "atlases", "overlay_ordering" },
        "ccb.services.tileset.register" );
    mod_tileset_definition result;
    result.id = descriptor.get_or( "id", std::string() );
    if( result.id.empty() || result.id.size() > 256 ||
        result.id.find( '\0' ) != std::string::npos ) {
        throw std::invalid_argument(
            "Lua-first tileset id must contain 1 to 256 non-NUL bytes" );
    }
    result.compatibility = platform_tileset_ids(
                               descriptor.raw_get<sol::object>( "compatibility" ),
                               "Lua-first tileset compatibility", false );
    if( result.compatibility.empty() ) {
        throw std::invalid_argument(
            "Lua-first tileset compatibility must not be empty" );
    }
    result.atlases = read_platform_tileset_atlases( descriptor.raw_get<sol::object>( "atlases" ) );
    result.overlay_ordering = read_platform_tileset_ordering(
                                  descriptor.raw_get<sol::object>( "overlay_ordering" ) );
    if( result.atlases.empty() && result.overlay_ordering.empty() ) {
        throw std::invalid_argument(
            "Lua-first tileset requires atlases or overlay_ordering" );
    }
    validate_platform_tileset_unique_ids( result );
    return result;
}

} // namespace

std::string register_platform_tileset( runtime &owner,
                                       const sol::table &descriptor )
{
    if( owner.world_is_ready ) {
        throw std::runtime_error(
            "ccb.services.tileset.register is only available during bootstrap" );
    }
    if( owner.mod_root.empty() ) {
        throw std::runtime_error(
            "ccb.services.tileset.register requires a filesystem-backed Mod runtime" );
    }
    mod_tileset_definition definition = platform_tileset_definition( descriptor );
    if( owner.native_tilesets.size() >= 256 ) {
        throw std::runtime_error(
            "Lua-first tileset registration limit reached" );
    }
    const auto existing = std::find_if(
                              owner.native_tilesets.begin(), owner.native_tilesets.end(),
    [&definition]( const mod_tileset_definition & entry ) {
        return entry.id == definition.id;
    } );
    if( existing != owner.native_tilesets.end() ) {
        throw std::invalid_argument(
            "duplicate Lua-first tileset id '" + definition.id + "'" );
    }
    const std::string result = definition.id;
    owner.native_tilesets.push_back( std::move( definition ) );
    return result;
}

} // namespace cata::lua_platform::rt_services_detail

#endif // CATA_ENABLE_LUA_PLATFORM
