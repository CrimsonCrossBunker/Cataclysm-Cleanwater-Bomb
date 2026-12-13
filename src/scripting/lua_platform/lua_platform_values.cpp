#include "scripting/lua_platform/lua_platform_values.h"
#include <algorithm>
#include <locale>
#include <sstream>
#include <vector>
#include "domains/systems/hsv_color.h"
#include "scripting/lua_platform/lua_platform_bindings_coords.h"
#include "domains/systems/math_parser_diag_value.h"

#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM
extern "C" {
#include <lua.h>
}
#endif
#include "scripting/lua_platform/lua_platform_state.h"
#include "domains/systems/coordinates.h"
#include "domains/map/point.h"
#include <cmath>
#include <cstdint>
#include <stdexcept>
#include <utility>
#include <variant>
#include <type_traits>

namespace cata::lua_platform
{

sol::optional<sol::table> read_optional_table(
    const sol::object &value, const std::string &description )
{
    if( !value.valid() || value.get_type() == sol::type::nil ) {
        return sol::nullopt;
    }
    if( value.get_type() != sol::type::table ) {
        throw std::invalid_argument( description + " must be a table or nil" );
    }
    return value.as<sol::table>();
}

namespace
{

uint8_t read_lua_rgb_channel(
    const sol::table &rgb, const int index, const std::string &description )
{
    const sol::object channel = rgb.raw_get<sol::object>( index );
    if( channel.get_type() != sol::type::number ) {
        throw std::invalid_argument( description + " RGB channels must be integers from 0 to 255" );
    }
    const double number = channel.as<double>();
    if( !std::isfinite( number ) || number < 0.0 || number > 255.0 ||
        std::floor( number ) != number ) {
        throw std::invalid_argument( description + " RGB channels must be integers from 0 to 255" );
    }
    return static_cast<uint8_t>( number );
}

float read_lua_fraction(
    const sol::table &table, const char *key, const std::string &description )
{
    const sol::object value = table[key];
    if( !value.valid() || value.get_type() == sol::type::nil ) {
        return 1.0f;
    }
    if( value.get_type() != sol::type::number ) {
        throw std::invalid_argument( std::string( description ).append( " " ).append( key ).append(
                                         " must be a finite number from 0 to 1" ) );
    }
    const double number = value.as<double>();
    if( !std::isfinite( number ) || number < 0.0 || number > 1.0 ) {
        throw std::invalid_argument( std::string( description ).append( " " ).append( key ).append(
                                         " must be a finite number from 0 to 1" ) );
    }
    return static_cast<float>( number );
}

RGBColor read_lua_mask_rgb( const sol::table &rgb, const std::string &description )
{
    std::size_t entries = 0;
    for( const auto &entry : rgb ) {
        if( entry.first.get_type() != sol::type::number ) {
            throw std::invalid_argument( description + " color must have three RGB channels" );
        }
        const double key = entry.first.as<double>();
        if( key != 1.0 && key != 2.0 && key != 3.0 ) {
            throw std::invalid_argument( description + " color must have three RGB channels" );
        }
        ++entries;
    }
    if( entries != 3 ) {
        throw std::invalid_argument( description + " color must have three RGB channels" );
    }
    return RGBColor{
        read_lua_rgb_channel( rgb, 1, description ),
        read_lua_rgb_channel( rgb, 2, description ),
        read_lua_rgb_channel( rgb, 3, description ),
        255
    };
}

std::optional<RGBColor> read_lua_mask_color(
    const sol::object &color, const std::string &description )
{
    if( !color.valid() || color.get_type() == sol::type::nil ) {
        return std::nullopt;
    }
    if( color.get_type() == sol::type::string ) {
        const std::optional<RGBColor> parsed = color_grading_mask::parse_color(
                color.as<std::string>() );
        if( !parsed ) {
            throw std::invalid_argument( description + " color must be opaque RGB" );
        }
        return parsed;
    }
    if( color.get_type() == sol::type::table ) {
        return read_lua_mask_rgb( color.as<sol::table>(), description );
    }
    throw std::invalid_argument( description + " color must be a color string or RGB array" );
}

} // namespace

std::optional<color_grading_mask> color_grading_mask_from_lua(
    const sol::object &value, const std::string &description )
{
    const sol::optional<sol::table> input = read_optional_table( value, description );
    if( !input ) {
        return std::nullopt;
    }
    const sol::table &table = *input;
    for( const auto &entry : table ) {
        if( entry.first.get_type() != sol::type::string ) {
            throw std::invalid_argument( description + " keys must be strings" );
        }
        const std::string key = entry.first.as<std::string>();
        if( key != "color" && key != "intensity" && key != "opacity" ) {
            throw std::invalid_argument( std::string( description ).append( " has an unknown member: " ).append(
                                             key ) );
        }
    }
    color_grading_mask mask;
    mask.color = read_lua_mask_color( table["color"], description );
    mask.intensity = read_lua_fraction( table, "intensity", description );
    mask.opacity = read_lua_fraction( table, "opacity", description );
    return mask;
}

sol::object color_grading_mask_to_lua(
    sol::state_view lua, const std::optional<color_grading_mask> &mask )
{
    if( !mask ) {
        return sol::make_object( lua, sol::nil );
    }
    sol::table result = lua.create_table();
    if( mask->color ) {
        result["color"] = mask->color->to_hex();
    }
    result["intensity"] = mask->intensity;
    result["opacity"] = mask->opacity;
    return sol::make_object( lua, result );
}

std::string color_grading_mask_fingerprint( const color_grading_mask &mask )
{
    std::ostringstream value;
    value.imbue( std::locale::classic() );
    if( mask.color ) {
        value << mask.color->to_hex();
    }
    value << ':' << std::hexfloat << mask.intensity << ':' << mask.opacity;
    return value.str();
}

namespace
{

constexpr std::size_t maximum_diag_value_nodes = 512;
constexpr std::size_t maximum_diag_value_string_bytes = 8192;
constexpr int maximum_diag_value_depth = 8;

diag_value read_diag_value(
    const sol::object &value, const std::string &description,
    const std::size_t maximum_array_entries, const script_diag_value_read_policy policy,
    const int depth, std::size_t &nodes, std::vector<const void *> &ancestors )
{
    const bool bounded = policy == script_diag_value_read_policy::bounded;
    if( bounded && ( ++nodes > maximum_diag_value_nodes || depth > maximum_diag_value_depth ) ) {
        throw std::invalid_argument( description + " exceeds its structural limits" );
    }
    if( value.get_type() == sol::type::nil || value.is<script_null_value>() ) {
        return diag_value();
    }
    if( value.get_type() == sol::type::boolean ) {
        return diag_value( value.as<bool>() ? 1.0 : 0.0 );
    }
    if( value.get_type() == sol::type::number ) {
        const double number = value.as<double>();
        if( bounded && !std::isfinite( number ) ) {
            throw std::invalid_argument( description + " must be finite" );
        }
        return diag_value( number );
    }
    if( value.get_type() == sol::type::string ) {
        const std::string text = value.as<std::string>();
        if( bounded && text.size() > maximum_diag_value_string_bytes ) {
            throw std::invalid_argument( description + " exceeds 8192 bytes" );
        }
        return diag_value( text );
    }
    if( value.is<script_tripoint_coord>() ) {
        const script_tripoint_coord position = value.as<script_tripoint_coord>();
        if( position.native_origin() != coords::origin::abs ||
            position.native_scale() != coords::scale::map_square ) {
            throw std::invalid_argument( description +
                                         " coordinates must be absolute map-square coordinates" );
        }
        return diag_value( tripoint_abs_ms( position.to_native() ) );
    }
    if( value.get_type() == sol::type::table ) {
        const sol::table table = value.as<sol::table>();
        const void *identity = nullptr;
        if( !bounded ) {
            lua_State *const state = table.lua_state();
            const int stack_top = lua_gettop( state );
            table.push();
            identity = lua_topointer( state, -1 );
            lua_settop( state, stack_top );
            if( std::find( ancestors.begin(), ancestors.end(), identity ) != ancestors.end() ) {
                throw std::invalid_argument( description + " arrays must not contain cycles" );
            }
            ancestors.push_back( identity );
        }
        std::size_t count = 0;
        for( const auto &entry : table ) {
            if( ++count > maximum_array_entries || entry.first.get_type() != sol::type::number ) {
                throw std::invalid_argument( description + " requires bounded dense array keys" );
            }
            const double index = entry.first.as<double>();
            if( index < 1 || index > maximum_array_entries || std::floor( index ) != index ) {
                throw std::invalid_argument( description + " requires bounded dense array keys" );
            }
        }
        diag_array result;
        result.reserve( count );
        for( std::size_t index = 1; index <= count; ++index ) {
            const sol::object element = table.raw_get<sol::object>( index );
            if( !element.valid() || element.get_type() == sol::type::nil ) {
                throw std::invalid_argument( description + " arrays require explicit NullValue slots" );
            }
            result.push_back( read_diag_value(
                                  element, description, maximum_array_entries, policy, depth + 1, nodes, ancestors ) );
        }
        if( !bounded ) {
            ancestors.pop_back();
        }
        return diag_value( std::move( result ) );
    }
    throw std::invalid_argument( description +
                                 " must be nil, NullValue, boolean, number, string, TripointCoord, or a dense array" );
}

sol::object write_diag_value(
    sol::state_view lua, const diag_value &value, const std::string &description,
    const std::size_t maximum_array_entries, const int depth, std::size_t &nodes )
{
    if( ++nodes > maximum_diag_value_nodes || depth > maximum_diag_value_depth ) {
        throw std::runtime_error( description + " exceeds its structural limits" );
    }
    if( value.is_empty() ) {
        // Nil would remove a leading, trailing, or nested array slot.
        return depth == 0 ? sol::make_object( lua, sol::nil ) :
               sol::make_object( lua, script_null_value{} );
    }
    if( value.is_dbl() ) {
        return sol::make_object( lua, value.dbl() );
    }
    if( value.is_str() ) {
        const std::string &text = value.str();
        if( text.size() > maximum_diag_value_string_bytes ) {
            throw std::runtime_error( description + " string exceeds 8192 bytes" );
        }
        return sol::make_object( lua, text );
    }
    if( value.is_tripoint() ) {
        return sol::make_object( lua, script_tripoint_coord::from_native(
                                     coords::origin::abs, coords::scale::map_square,
                                     value.tripoint().raw() ) );
    }
    if( value.is_array() ) {
        const diag_array &entries = value.array();
        if( entries.size() > maximum_array_entries ) {
            throw std::runtime_error( description + " array exceeds " +
                                      std::to_string( maximum_array_entries ) + " entries" );
        }
        sol::table result = lua.create_table( static_cast<int>( entries.size() ), 0 );
        for( std::size_t index = 0; index < entries.size(); ++index ) {
            result[index + 1] = write_diag_value(
                                    lua, entries[index], description, maximum_array_entries, depth + 1, nodes );
        }
        return sol::make_object( lua, std::move( result ) );
    }
    return sol::make_object( lua, value.to_string() );
}

std::size_t value_storage_size( const script_persistent_value &value )
{
    if( const std::string *text = std::get_if<std::string>( &value ) ) {
        return text->size();
    }
    if( const auto *array = std::get_if<script_array_value>( &value ) ) {
        std::size_t size = sizeof( value );
        for( const auto &child : array->get().values ) {
            size += value_storage_size( child );
        }
        return size;
    }
    if( const auto *map_val = std::get_if<script_map_value>( &value ) ) {
        std::size_t size = sizeof( value );
        for( const auto &[key, child] : map_val->get().values ) {
            size += key.size() + value_storage_size( child );
        }
        return size;
    }
    return sizeof( value );
}

} // namespace

diag_value script_diag_value_from_lua(
    const sol::object &value, const std::string &description,
    const std::size_t maximum_array_entries, const script_diag_value_read_policy policy )
{
    std::size_t nodes = 0;
    std::vector<const void *> ancestors;
    return read_diag_value( value, description, maximum_array_entries, policy, 0, nodes, ancestors );
}

sol::object script_diag_value_to_lua(
    sol::state_view lua, const diag_value &value, const std::string &description,
    const std::size_t maximum_array_entries )
{
    std::size_t nodes = 0;
    return write_diag_value( std::move( lua ), value, description, maximum_array_entries, 0, nodes );
}

static script_persistent_value read_value( const sol::object &value, const std::string &api_name,
        const std::size_t string_bytes, const int depth, std::size_t &nodes,
        const bool allow_nested_maps, std::vector<const void *> &ancestors );

static const void *lua_table_pointer( const sol::table &table )
{
    lua_State *const state = table.lua_state();
    const int stack_top = lua_gettop( state );
    table.push();
    const void *const identity = lua_topointer( state, -1 );
    lua_settop( state, stack_top );
    return identity;
}

static script_persistent_value read_persistent_table_value(
    const sol::table &table, const std::string &api_name,
    const std::size_t string_bytes, const int depth, std::size_t &nodes,
    const bool allow_nested_maps, std::vector<const void *> &ancestors )
{
    const void *const identity = lua_table_pointer( table );
    if( identity != nullptr &&
        std::find( ancestors.begin(), ancestors.end(), identity ) != ancestors.end() ) {
        throw std::invalid_argument( api_name + " cannot contain table cycles" );
    }
    ancestors.push_back( identity );
    struct ancestor_pop {
        std::vector<const void *> &vec;
        ~ancestor_pop() {
            vec.pop_back();
        }
    } pop_guard{ ancestors };

    bool has_string_keys = false;
    bool has_number_keys = false;
    std::size_t count = 0;
    for( const auto &entry : table ) {
        ++count;
        const sol::type key_type = entry.first.get_type();
        if( key_type == sol::type::number ) {
            has_number_keys = true;
            const double index = entry.first.as<double>();
            if( count > 512 || index < 1 || index > 512 || std::floor( index ) != index ) {
                throw std::invalid_argument( api_name + " requires dense array keys" );
            }
        } else if( allow_nested_maps && key_type == sol::type::string ) {
            has_string_keys = true;
            if( count > 512 ) {
                throw std::invalid_argument( api_name + " exceeds map limits" );
            }
        } else {
            throw std::invalid_argument( api_name + " requires dense array keys" );
        }
    }
    if( has_string_keys && has_number_keys ) {
        throw std::invalid_argument( api_name + " cannot mix string and integer keys" );
    }
    if( has_string_keys ) {
        script_persistent_map map_val;
        for( const auto &entry : table ) {
            const std::string key = entry.first.as<std::string>();
            if( key.empty() || key.size() > persistent_state_max_key_bytes ) {
                throw std::invalid_argument( api_name + " map key exceeds limits" );
            }
            map_val.values.emplace(
                key, read_value( entry.second, api_name, string_bytes, depth + 1,
                                 nodes, allow_nested_maps, ancestors ) );
        }
        return script_map_value( std::move( map_val ) );
    }
    script_persistent_array array;
    array.values.reserve( count );
    for( std::size_t index = 1; index <= count; ++index ) {
        const sol::object child = table.raw_get<sol::object>( index );
        if( child.get_type() == sol::type::nil ) {
            throw std::invalid_argument( api_name + " requires dense array keys" );
        }
        array.values.push_back( read_value( child, api_name, string_bytes, depth + 1,
                                            nodes, allow_nested_maps, ancestors ) );
    }
    return script_array_value( std::move( array ) );
}

static script_persistent_value read_value( const sol::object &value, const std::string &api_name,
        const std::size_t string_bytes, const int depth, std::size_t &nodes,
        const bool allow_nested_maps, std::vector<const void *> &ancestors )
{
    if( ++nodes > 512 || depth > 8 ) {
        throw std::invalid_argument( api_name + " exceeds array structural limits" );
    }
    if( value.is<script_null_value>() ) {
        return script_null_value{};
    }
    if( value.is<script_tripoint_coord>() ) {
        const script_tripoint_coord coordinate = value.as<script_tripoint_coord>();
        if( coordinate.origin() != "abs" || coordinate.scale() != "ms" ) {
            throw std::invalid_argument( api_name + " persistent coordinates must be absolute map squares" );
        }
        return script_persistent_tripoint{
            tripoint( coordinate.x(), coordinate.y(), coordinate.z() )
        };
    }
    switch( value.get_type() ) {
        case sol::type::boolean:
            return value.as<bool>();
        case sol::type::number:
            if( value.is<lua_Integer>() ) {
                return static_cast<std::int64_t>( value.as<lua_Integer>() );
            }
            if( const double number = value.as<double>(); std::isfinite( number ) ) {
                return number;
            }
            throw std::invalid_argument( api_name + " numbers must be finite" );
        case sol::type::string: {
            const std::string text = value.as<std::string>();
            if( text.size() > string_bytes ) {
                throw std::invalid_argument( api_name + " string size exceeds its limit" );
            }
            return text;
        }
        case sol::type::table:
            return read_persistent_table_value(
                       value.as<sol::table>(), api_name, string_bytes, depth,
                       nodes, allow_nested_maps, ancestors );
        default:
            throw std::invalid_argument( api_name + " only accepts scalar values, NullValue, or dense arrays" );
    }
}

script_persistent_value script_persistent_value_from_lua( const sol::object &value,
        const std::string &api_name, const std::size_t string_bytes,
        const bool allow_nested_maps )
{
    std::size_t nodes = 0;
    std::vector<const void *> ancestors;
    return read_value( value, api_name, string_bytes, 0, nodes, allow_nested_maps, ancestors );
}

sol::object script_persistent_value_to_lua( sol::state_view lua,
        const script_persistent_value &value )
{
    return std::visit( [&lua]( const auto & entry ) -> sol::object {
        using value_type = std::decay_t<decltype( entry )>;
        if constexpr( std::is_same_v<value_type, script_array_value> )
        {
            sol::table result = lua.create_table();
            std::size_t index = 1;
            for( const auto &child : entry.get().values ) {
                result[index++] = script_persistent_value_to_lua( lua, child );
            }
            return sol::make_object( lua, result );
        } else if constexpr( std::is_same_v<value_type, script_map_value> )
        {
            sol::table result = lua.create_table();
            for( const auto &[key, child] : entry.get().values ) {
                result[key] = script_persistent_value_to_lua( lua, child );
            }
            return sol::make_object( lua, result );
        } else if constexpr( std::is_same_v<value_type, script_persistent_tripoint> )
        {
            return sol::make_object( lua, script_tripoint_coord::from(
                                         "abs", "ms",
                                         entry.value.x, entry.value.y, entry.value.z ) );
        } else
        {
            return sol::make_object( lua, entry );
        }
    }, value );
}

script_value_map read_script_value_map(
    const sol::optional<sol::table> &input, const script_value_map_limits &limits,
    const std::string &api_name )
{
    script_value_map result;
    if( !input ) {
        return result;
    }

    std::size_t storage_size = 0;
    for( const auto &entry : *input ) {
        const sol::object key_object = entry.first;
        const sol::object value_object = entry.second;
        if( key_object.get_type() != sol::type::string ) {
            throw std::invalid_argument( api_name + " keys must be strings" );
        }
        const std::string key = key_object.as<std::string>();
        if( key.empty() || key.size() > limits.key_bytes ) {
            throw std::invalid_argument( api_name + " key size is outside its limit" );
        }
        if( result.size() >= limits.entries ) {
            throw std::invalid_argument( api_name + " has too many entries" );
        }

        script_persistent_value value = script_persistent_value_from_lua(
                                            value_object, api_name, limits.string_bytes );

        storage_size += key.size() + value_storage_size( value );
        if( storage_size > limits.storage_bytes ) {
            throw std::invalid_argument( api_name + " exceeds its storage limit" );
        }
        if( !result.emplace( key, std::move( value ) ).second ) {
            throw std::invalid_argument( api_name + " keys must be unique" );
        }
    }
    return result;
}

sol::table script_value_map_to_lua( sol::state_view lua,
                                    const script_value_map &values )
{
    sol::table result = lua.create_table();
    for( const auto &value_entry : values ) {
        const std::string &key = value_entry.first;
        const auto &value = value_entry.second;
        result[key] = script_persistent_value_to_lua( lua, value );
    }
    return result;
}

} // namespace cata::lua_platform
