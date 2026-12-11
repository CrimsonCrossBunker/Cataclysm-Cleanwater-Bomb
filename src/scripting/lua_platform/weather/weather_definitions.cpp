#if CATA_ENABLE_LUA_PLATFORM

#include "scripting/lua_platform/lua_platform_weather.h"

extern "C" {
#include <lua.h>
}
#include "domains/worldgen/overmap_ui.h"
#include "domains/character/pimpl.h"
#include "domains/systems/string_id.h"
#include "domains/systems/translation.h"
#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <list>
#include <memory>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "domains/systems/calendar.h"
#include "domains/systems/coordinates.h"
#include "scripting/lua_platform/lua_platform_bindings_coords.h"
#include "scripting/lua_platform/lua_platform_bindings_values.h"
#include "scripting/lua_platform/lua_platform_handle.h"
#include "domains/map/point.h"
#include "domains/systems/timed_event.h"
#include "domains/systems/units.h"
#include "domains/worldgen/weather.h"
#include "domains/worldgen/weather_gen.h"
#include "domains/worldgen/weather_type.h"

#include "sim/world/world_runtime.h"
#include "scripting/lua_platform/weather/weather_internal.h"

namespace cata::lua_platform::weather_detail
{
namespace
{
std::string lowercase_ascii( std::string value )
{
    std::transform(
        value.begin(), value.end(),
        value.begin(),
    []( const unsigned char ch ) {
        return static_cast<char>(
                   std::tolower( ch ) );
    } );
    return value;
}

struct weather_list_options {
    int offset = 0;
    int limit = default_weather_limit;
    std::string query;
    std::optional<bool> dangerous;
    std::optional<bool> rains;
};

weather_list_options read_weather_list_options(
    const sol::optional<sol::table> &requested )
{
    constexpr std::string_view api_name =
        "services.weather.types";
    weather_list_options result;
    if( !requested ) {
        return result;
    }
    for( const auto &option : *requested ) {
        const sol::object key_object =
            option.first;
        if( key_object.get_type() !=
            sol::type::string ) {
            throw std::invalid_argument(
                "services.weather.types option keys "
                "must be strings" );
        }
        const std::string key =
            key_object.as<std::string>();
        const sol::object value =
            option.second;
        if( key == "offset" ) {
            result.offset =
                require_nonnegative_integer(
                    value,
                    std::string( api_name ),
                    key );
        } else if( key == "limit" ) {
            result.limit =
                std::min(
                    require_nonnegative_integer(
                        value,
                        std::string( api_name ),
                        key ),
                    maximum_weather_limit );
        } else if( key == "query" ) {
            result.query =
                require_string(
                    value,
                    std::string( api_name ),
                    key );
            if( result.query.size() >
                maximum_query_bytes ) {
                throw std::invalid_argument(
                    "services.weather.types option "
                    "'query' exceeds 128 bytes" );
            }
        } else if( key == "dangerous" ) {
            result.dangerous =
                require_boolean(
                    value,
                    std::string( api_name ),
                    key );
        } else if( key == "rains" ) {
            result.rains =
                require_boolean(
                    value,
                    std::string( api_name ),
                    key );
        } else {
            throw std::invalid_argument(
                "services.weather.types received "
                "unknown option '" + key + "'" );
        }
    }
    return result;
}

} // namespace

sol::table nested_weather_ids(
    sol::state_view lua,
    const std::vector<weather_type_id> &entries )
{
    const std::size_t returned =
        std::min(
            entries.size(),
            maximum_nested_values );
    sol::table items =
        lua.create_table(
            static_cast<int>(
                returned ), 0 );
    for( std::size_t index = 0;
         index < returned; ++index ) {
        items[index + 1] =
            script_game_id(
                "weather_type",
                entries[index].str() );
    }
    sol::table result =
        lua.create_table();
    result["items"] =
        std::move( items );
    result["total"] =
        entries.size();
    result["returned"] =
        returned;
    result["truncated"] =
        returned < entries.size();
    return result;
}

sol::table snapshot_weather_definition(
    sol::state_view lua,
    const weather_type &entry )
{
    sol::table result =
        lua.create_table();
    result["id"] =
        script_game_id(
            "weather_type",
            entry.id.str() );
    result["name"] =
        entry.name.translated();
    result["loaded"] =
        entry.was_loaded;
    result["symbol"] =
        entry.get_symbol();
    result["sun_symbol"] =
        entry.get_sun_symbol();
    result["ranged_penalty"] =
        entry.ranged_penalty;
    result["sight_penalty"] =
        entry.sight_penalty;
    result["light_modifier"] =
        entry.light_modifier;
    result["light_multiplier"] =
        entry.light_multiplier;
    result["sun_multiplier"] =
        entry.sun_multiplier;
    result["sound_attenuation"] =
        entry.sound_attn;
    result["dangerous"] =
        entry.dangerous;
    result["precipitation"] =
        io::enum_to_string(
            entry.precip );
    result["precipitation_mm_per_hour"] =
        precip_mm_per_hour(
            entry.precip );
    result["rains"] =
        entry.rains;
    result["temperature_modifier_c"] =
        units::to_kelvin_delta(
            entry.temperature_modifier );
    result["priority"] =
        entry.priority;
    result["tiles_animation"] =
        entry.tiles_animation;
    result["sound_category"] =
        io::enum_to_string(
            entry.sound_category );
    result["duration_min"] =
        script_time_duration::from_native(
            entry.duration_min );
    result["duration_max"] =
        script_time_duration::from_native(
            entry.duration_max );
    result["required_weathers"] =
        nested_weather_ids(
            lua,
            entry.required_weathers );

    const std::size_t source_returned =
        std::min(
            entry.src.size(),
            maximum_nested_values );
    sol::table source_items =
        lua.create_table(
            static_cast<int>(
                source_returned ), 0 );
    for( std::size_t index = 0;
         index < source_returned;
         ++index ) {
        sol::table source =
            lua.create_table();
        source["weather"] =
            script_game_id(
                "weather_type",
                entry.src[index].
                first.str() );
        source["mod"] =
            entry.src[index].
            second.str();
        source_items[index + 1] =
            std::move( source );
    }
    sol::table sources =
        lua.create_table();
    sources["items"] =
        std::move( source_items );
    sources["total"] =
        entry.src.size();
    sources["returned"] =
        source_returned;
    sources["truncated"] =
        source_returned <
        entry.src.size();
    result["sources"] =
        std::move( sources );
    return result;
}

ccb::sim::WorldRuntime &require_active_game(
    ccb::sim::WorldRuntime *world,
    const std::string_view api_name )
{
    if( world == nullptr ) {
        throw std::runtime_error(
            std::string( api_name ) +
            " requires an active game" );
    }
    return *world;
}

void require_weather_id(
    const script_game_id &id,
    const std::string_view api_name )
{
    if( id.kind() != "weather_type" ) {
        throw std::invalid_argument(
            std::string( api_name ) +
            " requires GameId<weather_type>" );
    }
    if( !id.is_valid() ) {
        throw std::invalid_argument(
            std::string( api_name ) +
            " requires a valid GameId<weather_type>" );
    }
}

const weather_type &resolve_weather(
    const script_game_id &id,
    const std::string_view api_name )
{
    require_weather_id(
        id, api_name );
    return weather_type_id(
               id.value() ).obj();
}

int require_nonnegative_integer(
    const sol::object &value,
    const std::string &api_name,
    const std::string &key )
{
    if( !value.is<lua_Integer>() ) {
        throw std::invalid_argument(
            api_name + " option '" + key +
            "' must be an integer" );
    }
    const lua_Integer number =
        value.as<lua_Integer>();
    if( number < 0 ||
        number >
        maximum_weather_offset ) {
        throw std::invalid_argument(
            api_name + " option '" + key +
            "' must be within 0..1000000" );
    }
    return static_cast<int>( number );
}

bool require_boolean(
    const sol::object &value,
    const std::string &api_name,
    const std::string &key )
{
    if( !value.is<bool>() ) {
        throw std::invalid_argument(
            api_name + " option '" + key +
            "' must be a boolean" );
    }
    return value.as<bool>();
}

std::string require_string(
    const sol::object &value,
    const std::string &api_name,
    const std::string &key )
{
    if( !value.is<std::string>() ) {
        throw std::invalid_argument(
            api_name + " option '" + key +
            "' must be a string" );
    }
    return value.as<std::string>();
}

sol::table list_weather_types(
    sol::this_state lua,
    const sol::optional<sol::table> &requested )
{
    const weather_list_options options =
        read_weather_list_options(
            requested );
    const std::string query =
        lowercase_ascii(
            options.query );
    std::vector<const weather_type *> matches;
    for( const weather_type &entry :
         weather_types::get_all() ) {
        if( options.dangerous &&
            entry.dangerous !=
            *options.dangerous ) {
            continue;
        }
        if( options.rains &&
            entry.rains !=
            *options.rains ) {
            continue;
        }
        if( !query.empty() ) {
            const std::string id =
                lowercase_ascii(
                    entry.id.str() );
            const std::string name =
                lowercase_ascii(
                    entry.name.translated() );
            if( id.find( query ) ==
                std::string::npos &&
                name.find( query ) ==
                std::string::npos ) {
                continue;
            }
        }
        matches.push_back( &entry );
    }
    std::sort(
        matches.begin(), matches.end(),
        []( const weather_type * lhs,
    const weather_type * rhs ) {
        // IDs retain byte order independently of the UI locale.
        // NOLINTNEXTLINE(cata-use-localized-sorting)
        return lhs->id.str() <
               rhs->id.str();
    } );

    const std::size_t offset =
        std::min<std::size_t>(
            static_cast<std::size_t>(
                options.offset ),
            matches.size() );
    const std::size_t returned =
        std::min<std::size_t>(
            static_cast<std::size_t>(
                options.limit ),
            matches.size() - offset );
    sol::state_view state( lua );
    sol::table items =
        state.create_table(
            static_cast<int>(
                returned ), 0 );
    for( std::size_t index = 0;
         index < returned; ++index ) {
        items[index + 1] =
            snapshot_weather_definition(
                state,
                *matches[offset + index] );
    }
    sol::table result =
        state.create_table();
    result["items"] =
        std::move( items );
    result["total"] =
        matches.size();
    result["returned"] =
        returned;
    result["offset"] =
        offset;
    result["limit"] =
        options.limit;
    result["truncated"] =
        offset + returned <
        matches.size();
    return result;
}

sol::table get_weather_type(
    sol::this_state lua,
    const script_game_id &id )
{
    const weather_type &entry =
        resolve_weather(
            id, "services.weather.type" );
    sol::state_view state( lua );
    return snapshot_weather_definition(
               state, entry );
}


} // namespace cata::lua_platform::weather_detail

#endif // CATA_ENABLE_LUA_PLATFORM
