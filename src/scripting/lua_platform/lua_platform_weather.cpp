#if CATA_ENABLE_LUA_PLATFORM

#include "lua_platform_weather.h"

extern "C" {
#include <lua.h>
}
#include <overmap_ui.h>
#include <pimpl.h>
#include <string_id.h>
#include <translation.h>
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

#include "calendar.h"
#include "coordinates.h"
#include "lua_platform_bindings_coords.h"
#include "lua_platform_bindings_values.h"
#include "lua_platform_handle.h"
#include "point.h"
#include "timed_event.h"
#include "units.h"
#include "weather.h"
#include "weather_gen.h"
#include "weather_type.h"

#include "scripting/lua_platform/weather/weather_internal.h"
#include "character.h"
#include "game.h" // STEP3-LEGACY-WRAPPER (LF-ONLY)
#include "sim/world/world_runtime.h"

namespace cata::lua_platform
{
using namespace weather_detail;

namespace
{
struct wind_options {
    std::optional<int> speed;
    std::optional<int> direction;
    bool clear_speed = false;
    bool clear_direction = false;
    bool changed = false;
};

int require_wind_integer(
    const sol::object &value,
    const std::string &key,
    const int maximum )
{
    if( !value.is<lua_Integer>() ) {
        throw std::invalid_argument(
            "services.weather.set_wind option '" +
            key + "' must be an integer" );
    }
    const lua_Integer number =
        value.as<lua_Integer>();
    if( number < 0 ||
        number > maximum ) {
        throw std::invalid_argument(
            "services.weather.set_wind option '" +
            key + "' is outside its supported range" );
    }
    return static_cast<int>( number );
}

wind_options read_wind_options(
    const sol::table &requested )
{
    wind_options result;
    for( const auto &option : requested ) {
        const sol::object key_object =
            option.first;
        if( key_object.get_type() !=
            sol::type::string ) {
            throw std::invalid_argument(
                "services.weather.set_wind option keys "
                "must be strings" );
        }
        const std::string key =
            key_object.as<std::string>();
        const sol::object value =
            option.second;
        if( key == "speed_mph" ) {
            result.speed =
                require_wind_integer(
                    value, key,
                    maximum_wind_speed_mph );
            result.changed = true;
        } else if( key ==
                   "direction_degrees" ) {
            result.direction =
                require_wind_integer(
                    value, key,
                    maximum_wind_direction_degrees );
            result.changed = true;
        } else if( key ==
                   "clear_speed" ) {
            result.clear_speed =
                require_boolean(
                    value,
                    "services.weather.set_wind",
                    key );
            result.changed =
                result.changed ||
                result.clear_speed;
        } else if( key ==
                   "clear_direction" ) {
            result.clear_direction =
                require_boolean(
                    value,
                    "services.weather.set_wind",
                    key );
            result.changed =
                result.changed ||
                result.clear_direction;
        } else {
            throw std::invalid_argument(
                "services.weather.set_wind received "
                "unknown option '" + key + "'" );
        }
    }
    if( result.speed &&
        result.clear_speed ) {
        throw std::invalid_argument(
            "services.weather.set_wind cannot set and "
            "clear speed together" );
    }
    if( result.direction &&
        result.clear_direction ) {
        throw std::invalid_argument(
            "services.weather.set_wind cannot set and "
            "clear direction together" );
    }
    if( !result.changed ) {
        throw std::invalid_argument(
            "services.weather.set_wind requires at "
            "least one override change" );
    }
    return result;
}

sol::table set_wind(
    sol::this_state lua,
    ccb::sim::WorldRuntime *world,
    const sol::table &requested )
{
    const wind_options options =
        read_wind_options(
            requested );
    ccb::sim::WorldRuntime &rt = require_active_game(
                                     world, "services.weather.set_wind" );
    weather_manager &weather =
        ( *rt.weather() );
    if( options.speed ) {
        weather.windspeed_override =
            options.speed;
    } else if( options.clear_speed ) {
        weather.windspeed_override =
            std::nullopt;
    }
    if( options.direction ) {
        weather.wind_direction_override =
            options.direction;
    } else if( options.clear_direction ) {
        weather.wind_direction_override =
            std::nullopt;
    }
    return refreshed_weather_result(
               lua, world, weather );
}

sol::table clear_overrides(
    sol::this_state lua,
    ccb::sim::WorldRuntime *world )
{
    ccb::sim::WorldRuntime &rt = require_active_game(
                                     world, "services.weather.clear_overrides" );
    weather_manager &weather =
        ( *rt.weather() );
    weather.weather_override =
        WEATHER_NULL;
    weather.forced_temperature =
        std::nullopt;
    weather.windspeed_override =
        std::nullopt;
    weather.wind_direction_override =
        std::nullopt;
    weather.clear_temp_cache();
    return refreshed_weather_result(
               lua, world, weather );
}

sol::table refresh_weather(
    sol::this_state lua,
    ccb::sim::WorldRuntime *world )
{
    ccb::sim::WorldRuntime &rt = require_active_game(
                                     world, "services.weather.refresh" );
    return refreshed_weather_result(
               lua, world, ( *rt.weather() ) );
}

sol::table activate_lightning(
    sol::this_state lua,
    ccb::sim::WorldRuntime *world )
{
    ccb::sim::WorldRuntime &rt = require_active_game(
                                     world, "services.weather.activate_lightning" );
    weather_manager &weather =
        ( *rt.weather() );
    // Preserve the legacy lightning EOC's altitude gate.  The effect only
    // arms lightning for an above-ground player; it never clears a pending
    // strike when the player is underground.
    if( rt.player().posz() >= 0 ) {
        weather.lightning_active = true;
    }
    sol::state_view state( lua );
    return make_game_value_result(
               state,
               sol::make_object(
                   state,
                   snapshot_current_weather(
                       lua, world ) ) );
}

sol::table override_light(
    sol::this_state lua,
    ccb::sim::WorldRuntime *world,
    const int level,
    const script_time_duration &requested_duration,
    const sol::optional<std::string> &requested_key )
{
    constexpr std::string_view api_name =
        "services.weather.override_light";
    ccb::sim::WorldRuntime &rt = require_active_game( world, api_name );
    if( level < 0 ||
        level > maximum_custom_light_level ) {
        throw std::invalid_argument(
            "services.weather.override_light level must be within 0..1000000" );
    }
    const time_duration duration =
        requested_duration.to_native();
    if( duration < 0_turns ||
        duration > maximum_custom_light_duration ) {
        throw std::invalid_argument(
            "services.weather.override_light duration must be within 0 turns..10000 days" );
    }
    const std::string key =
        requested_key.value_or( std::string() );
    if( key.size() >
        maximum_custom_light_key_bytes ||
        key.find( '\0' ) != std::string::npos ) {
        throw std::invalid_argument(
            "services.weather.override_light key exceeds 256 bytes" );
    }
    const std::int64_t requested_when_turn =
        to_turn<std::int64_t>( calendar::now( rt ) ) +
        to_turns<std::int64_t>( duration );
    if( requested_when_turn < std::numeric_limits<int>::min() ||
        requested_when_turn > std::numeric_limits<int>::max() ) {
        throw std::overflow_error(
            "services.weather.override_light expiration exceeds the engine time range" );
    }
    const std::int64_t expires_at_turn =
        requested_when_turn + to_turns<std::int64_t>( 1_seconds );
    if( expires_at_turn < std::numeric_limits<int>::min() ||
        expires_at_turn > std::numeric_limits<int>::max() ) {
        throw std::overflow_error(
            "services.weather.override_light expiration exceeds the engine time range" );
    }
    const time_point expires_at = time_point::from_turn(
                                      static_cast<int>( expires_at_turn ) );
    timed_event_manager &timed_events =
        ( *rt.timed_events() );
    bool replaced = false;
    if( !key.empty() ) {
        if( timed_event *event = timed_events.get(
                                     timed_event_type::CUSTOM_LIGHT_LEVEL, key ) ) {
            event->when = expires_at;
            event->strength = level;
            replaced = true;
        }
    }
    if( !replaced ) {
        const std::size_t pending =
            static_cast<std::size_t>( std::count_if(
                                          timed_events.get_all().begin(),
                                          timed_events.get_all().end(),
        []( const timed_event & event ) {
            return event.type ==
                   timed_event_type::CUSTOM_LIGHT_LEVEL;
        } ) );
        if( pending >= maximum_pending_custom_light_events ) {
            throw std::invalid_argument(
                "services.weather.override_light pending "
                "custom light event limit reached" );
        }
        timed_events.add(
            timed_event_type::CUSTOM_LIGHT_LEVEL,
            expires_at, -1, level, key );
    }

    sol::state_view state( lua );
    sol::table value = state.create_table();
    value["level"] = level;
    value["duration"] = requested_duration;
    value["expires_at"] =
        script_time_point::from_native(
            expires_at );
    value["key"] = key;
    value["accepted"] = true;
    value["replaced"] = replaced;
    return make_game_value_result(
               state, sol::make_object(
                   state, std::move( value ) ) );
}

sol::table append_light_event(
    sol::this_state lua,
    ccb::sim::WorldRuntime *world,
    const int level,
    const script_time_duration &requested_duration,
    const sol::optional<std::string> &requested_key )
{
    constexpr std::string_view api_name =
        "services.weather.append_light_event";
    ccb::sim::WorldRuntime &rt = require_active_game( world, api_name );
    const time_duration duration =
        requested_duration.to_native();
    const std::int64_t requested_when_turn =
        to_turn<std::int64_t>( calendar::now( rt ) ) +
        to_turns<std::int64_t>( duration );
    if( requested_when_turn < std::numeric_limits<int>::min() ||
        requested_when_turn > std::numeric_limits<int>::max() ) {
        throw std::overflow_error(
            "services.weather.append_light_event expiration exceeds the engine time range" );
    }
    const std::int64_t expires_at_turn =
        requested_when_turn + to_turns<std::int64_t>( 1_seconds );
    if( expires_at_turn < std::numeric_limits<int>::min() ||
        expires_at_turn > std::numeric_limits<int>::max() ) {
        throw std::overflow_error(
            "services.weather.append_light_event expiration exceeds the engine time range" );
    }
    const time_point expires_at = time_point::from_turn(
                                      static_cast<int>( expires_at_turn ) );
    const std::string key =
        requested_key.value_or( std::string() );

    // Match f_custom_light_level: every call appends an event, even when its
    // key matches an existing event.  Natural-light lookup consumes the first
    // queued event of this type, so keyed replacement would change behavior.
    ( *rt.timed_events() ).add(
        timed_event_type::CUSTOM_LIGHT_LEVEL,
        expires_at, -1, level, key );

    sol::state_view state( lua );
    sol::table value = state.create_table();
    value["level"] = level;
    value["duration"] = requested_duration;
    value["expires_at"] =
        script_time_point::from_native( expires_at );
    value["key"] = key;
    value["accepted"] = true;
    value["replaced"] = false;
    return make_game_value_result(
               state, sol::make_object(
                   state, std::move( value ) ) );
}

sol::table weather_limits(
    sol::this_state lua )
{
    sol::state_view state( lua );
    sol::table result =
        state.create_table();
    result["catalog_limit"] =
        maximum_weather_limit;
    result["maximum_catalog_offset"] =
        maximum_weather_offset;
    result["maximum_nested_values"] =
        maximum_nested_values;
    result["forecast_limit"] =
        maximum_forecast_limit;
    result["forecast_minimum_step"] =
        script_time_duration::from_native(
            minimum_forecast_step );
    result["forecast_maximum_step"] =
        script_time_duration::from_native(
            maximum_forecast_step );
    result["forecast_maximum_horizon"] =
        script_time_duration::from_native(
            maximum_forecast_horizon );
    result["maximum_wind_speed_mph"] =
        maximum_wind_speed_mph;
    result["maximum_wind_direction_degrees"] =
        maximum_wind_direction_degrees;
    result["maximum_temperature_kelvin"] =
        maximum_temperature_kelvin;
    result["maximum_custom_light_level"] =
        maximum_custom_light_level;
    result["maximum_custom_light_duration"] =
        script_time_duration::from_native(
            maximum_custom_light_duration );
    result["maximum_custom_light_key_bytes"] =
        maximum_custom_light_key_bytes;
    result["maximum_pending_custom_light_events"] =
        maximum_pending_custom_light_events;
    return result;
}

void install_weather_read_functions(
    sol::table &weather,
    const std::function<void()> &require_read,
    const std::function<ccb::sim::WorldRuntime *()> &world_runtime )
{
    weather.set_function(
        "types",
        [require_read](
            sol::this_state state,
    const sol::optional<sol::table> &options ) {
        require_read();
        return list_weather_types( state, options );
    } );
    weather.set_function(
        "type",
        [require_read](
            sol::this_state state,
    const script_game_id & id ) {
        require_read();
        return get_weather_type( state, id );
    } );
    weather.set_function(
        "current",
        [require_read, world_runtime]( sol::this_state state ) {
        require_read();
        return snapshot_current_weather(
                   state, world_runtime ? world_runtime() : nullptr );
    } );
    weather.set_function(
        "generator",
        [require_read, world_runtime]( sol::this_state state ) {
        require_read();
        return snapshot_generator(
                   state, world_runtime ? world_runtime() : nullptr );
    } );
    weather.set_function(
        "forecast",
        [require_read, world_runtime](
            sol::this_state state,
    const sol::optional<sol::table> &options ) {
        require_read();
        return forecast_weather(
                   state, world_runtime ? world_runtime() : nullptr, options );
    } );
    weather.set_function(
        "limits",
        [require_read]( sol::this_state state ) {
        require_read();
        return weather_limits( state );
    } );
}

void install_weather_climate_writes(
    sol::table &weather,
    const std::function<void()> &require_write,
    const std::function<ccb::sim::WorldRuntime *()> &world_runtime )
{
    weather.set_function(
        "set_override",
        [require_write, world_runtime](
            sol::this_state state,
    const script_game_id & id ) {
        require_write();
        return set_weather_override(
                   state, world_runtime ? world_runtime() : nullptr, id );
    } );
    weather.set_function(
        "clear_override",
        [require_write, world_runtime]( sol::this_state state ) {
        require_write();
        return clear_weather_override(
                   state, world_runtime ? world_runtime() : nullptr );
    } );
    weather.set_function(
        "set_current_temperature",
        [require_write, world_runtime](
    sol::this_state state, const script_unit_value & temperature ) {
        require_write();
        return set_current_temperature(
                   state, world_runtime ? world_runtime() : nullptr, temperature );
    } );
    weather.set_function(
        "set_humidity",
    [require_write, world_runtime]( sol::this_state state, const double humidity ) {
        require_write();
        return set_humidity(
                   state, world_runtime ? world_runtime() : nullptr, humidity );
    } );
    weather.set_function(
        "set_pressure",
    [require_write, world_runtime]( sol::this_state state, const double pressure ) {
        require_write();
        return set_pressure(
                   state, world_runtime ? world_runtime() : nullptr, pressure );
    } );
    weather.set_function(
        "set_windpower",
    [require_write, world_runtime]( sol::this_state state, const double windpower ) {
        require_write();
        return set_windpower(
                   state, world_runtime ? world_runtime() : nullptr, windpower );
    } );
    weather.set_function(
        "set_temperature_override",
        [require_write, world_runtime](
            sol::this_state state,
    const script_unit_value & temperature ) {
        require_write();
        return set_temperature_override(
                   state, world_runtime ? world_runtime() : nullptr, temperature );
    } );
    weather.set_function(
        "clear_temperature_override",
        [require_write, world_runtime]( sol::this_state state ) {
        require_write();
        return clear_temperature_override(
                   state, world_runtime ? world_runtime() : nullptr );
    } );
}

void install_weather_event_writes(
    sol::table &weather,
    const std::function<void()> &require_write,
    const std::function<ccb::sim::WorldRuntime *()> &world_runtime )
{
    weather.set_function(
        "set_wind",
        [require_write, world_runtime](
            sol::this_state state,
    const sol::table & options ) {
        require_write();
        return set_wind( state, world_runtime ? world_runtime() : nullptr, options );
    } );
    weather.set_function(
        "clear_overrides",
        [require_write, world_runtime]( sol::this_state state ) {
        require_write();
        return clear_overrides( state, world_runtime ? world_runtime() : nullptr );
    } );
    weather.set_function(
        "refresh",
        [require_write, world_runtime]( sol::this_state state ) {
        require_write();
        return refresh_weather( state, world_runtime ? world_runtime() : nullptr );
    } );
    weather.set_function( "request_update", [require_write, world_runtime]() {
        require_write();
        ccb::sim::WorldRuntime &rt = require_active_game(
                                         world_runtime ? world_runtime() : nullptr,
                                         "services.weather.request_update" );
        ( *rt.weather() ).set_nextweather( calendar::now( rt ) );
    } );
    weather.set_function(
        "activate_lightning",
        [require_write, world_runtime]( sol::this_state state ) {
        require_write();
        return activate_lightning( state, world_runtime ? world_runtime() : nullptr );
    } );
    weather.set_function(
        "override_light",
        [require_write, world_runtime](
            sol::this_state state, const int level,
            const script_time_duration & duration,
    const sol::optional<std::string> &key ) {
        require_write();
        return override_light(
                   state, world_runtime ? world_runtime() : nullptr, level, duration, key );
    } );
    weather.set_function(
        "append_light_event",
        [require_write, world_runtime](
            sol::this_state state, const int level,
            const script_time_duration & duration,
    const sol::optional<std::string> &key ) {
        require_write();
        return append_light_event(
                   state, world_runtime ? world_runtime() : nullptr, level, duration, key );
    } );
}

} // namespace

void install_weather_api(
    sol::table &services,
    const std::function<void()> &require_read,
    const std::function<void()> &require_write,
    const std::function<ccb::sim::WorldRuntime *()> &world_runtime )
{
    sol::state_view lua( services.lua_state() );
    sol::table weather = lua.create_table();
    install_weather_read_functions( weather, require_read, world_runtime );
    install_weather_climate_writes( weather, require_write, world_runtime );
    install_weather_event_writes( weather, require_write, world_runtime );
    services["weather"] = std::move( weather );
}

// STEP3-LEGACY-WRAPPER (LF-ONLY)
void install_weather_api(
    sol::table &services,
    const std::function<void()> &require_read,
    const std::function<void()> &require_write )
{
    install_weather_api(
        services, require_read, require_write,
    []() -> ccb::sim::WorldRuntime * {
        return g != nullptr ? &g->runtime() : nullptr;
    } );
}

} // namespace cata::lua_platform

#endif // CATA_ENABLE_LUA_PLATFORM
