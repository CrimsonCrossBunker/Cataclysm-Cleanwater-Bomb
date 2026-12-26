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

#include "scripting/lua_platform/weather/weather_internal.h"
#include "sim/world/world_runtime.h"
#include "sim/world/world_sim_ops.h"
#include "domains/character/character.h"

namespace cata::lua_platform::weather_detail
{
namespace
{
script_unit_value temperature_value(
    const units::temperature temperature )
{
    return script_unit_value::
           from_canonical_number(
               "temperature", "kelvin",
               units::to_kelvin(
                   temperature ) );
}

template<typename T>
sol::table bounded_strings(
    sol::state_view lua,
    const T &entries )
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
            entries[index];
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

tripoint_abs_ms require_forecast_position(
    const script_tripoint_coord &position )
{
    if( position.native_origin() !=
        coords::origin::abs ||
        position.native_scale() !=
        coords::scale::map_square ) {
        throw std::invalid_argument(
            "services.weather.forecast option 'position' "
            "must be an absolute map-square Tripoint" );
    }
    return tripoint_abs_ms(
               position.to_native() );
}

struct forecast_options {
    time_point start = calendar::turn_zero;
    tripoint_abs_ms position;
    time_duration step = 1_hours;
    int limit = default_forecast_limit;
    bool respect_override = true;
};

forecast_options read_forecast_options(
    ccb::sim::WorldRuntime *world,
    const sol::optional<sol::table> &requested )
{
    const ccb::sim::WorldRuntime &rt = require_active_game(
                                           world, "services.weather.forecast" );
    forecast_options result;
    result.start = calendar::now( rt );
    result.position =
        rt.u().pos_abs();
    if( !requested ) {
        return result;
    }
    for( const auto &option : *requested ) {
        const sol::object key_object =
            option.first;
        if( key_object.get_type() !=
            sol::type::string ) {
            throw std::invalid_argument(
                "services.weather.forecast option keys "
                "must be strings" );
        }
        const std::string key =
            key_object.as<std::string>();
        const sol::object value =
            option.second;
        if( key == "start" ) {
            if( !value.is<script_time_point>() ) {
                throw std::invalid_argument(
                    "services.weather.forecast option "
                    "'start' must be a TimePoint" );
            }
            result.start =
                value.as<script_time_point>().
                to_native();
        } else if( key == "position" ) {
            if( !value.is<script_tripoint_coord>() ) {
                throw std::invalid_argument(
                    "services.weather.forecast option "
                    "'position' must be a TripointCoord" );
            }
            result.position =
                require_forecast_position(
                    value.as <
                    script_tripoint_coord > () );
        } else if( key == "step" ) {
            if( !value.is<script_time_duration>() ) {
                throw std::invalid_argument(
                    "services.weather.forecast option "
                    "'step' must be a TimeDuration" );
            }
            result.step =
                value.as<script_time_duration>().
                to_native();
        } else if( key == "limit" ) {
            result.limit =
                require_nonnegative_integer(
                    value,
                    "services.weather.forecast",
                    key );
            if( result.limit >
                maximum_forecast_limit ) {
                result.limit =
                    maximum_forecast_limit;
            }
        } else if( key == "respect_override" ) {
            result.respect_override =
                require_boolean(
                    value,
                    "services.weather.forecast",
                    key );
        } else {
            throw std::invalid_argument(
                "services.weather.forecast received "
                "unknown option '" + key + "'" );
        }
    }
    const std::int64_t step_turns =
        to_turns<std::int64_t>(
            result.step );
    if( result.step <
        minimum_forecast_step ||
        result.step >
        maximum_forecast_step ) {
        throw std::invalid_argument(
            "services.weather.forecast option 'step' "
            "must be within 1 minute..24 hours" );
    }
    const std::int64_t horizon =
        result.limit == 0 ? 0 :
        step_turns *
        static_cast<std::int64_t>(
            result.limit - 1 );
    if( horizon >
        to_turns<std::int64_t>(
            maximum_forecast_horizon ) ) {
        throw std::invalid_argument(
            "services.weather.forecast horizon "
            "exceeds 14 days" );
    }
    const std::int64_t start_turn =
        to_turn<std::int64_t>(
            result.start );
    if( start_turn < 0 ||
        start_turn >
        to_turn<std::int64_t>(
            calendar::turn_max ) -
        horizon ) {
        throw std::invalid_argument(
            "services.weather.forecast range is "
            "outside turn_zero..turn_max" );
    }
    return result;
}

units::temperature read_weather_temperature( const script_unit_value &temperature,
        std::string_view api )
{
    if( temperature.kind() != "temperature" ) {
        throw std::invalid_argument( std::string( api ) + " requires UnitValue<temperature>" );
    }
    const double kelvin = temperature.value_as( "kelvin" );
    if( !std::isfinite( kelvin ) || kelvin < 0.0 || kelvin > maximum_temperature_kelvin ) {
        throw std::invalid_argument( std::string( api ) + " must be within 0..1000 kelvin" );
    }
    return units::from_kelvin( static_cast<float>( kelvin ) );
}

} // namespace

sol::table snapshot_weather_point(
    sol::state_view lua,
    const w_point &point,
    const weather_type_id &condition,
    const time_point &at,
    const ccb::sim::WorldRuntime *const world )
{
    sol::table result =
        lua.create_table();
    result["at"] =
        script_time_point::from_native(
            at, world );
    result["weather"] =
        script_game_id(
            "weather_type",
            condition.str() );
    result["temperature"] =
        temperature_value(
            point.temperature );
    result["temperature_c"] =
        units::to_celsius(
            point.temperature );
    result["humidity"] =
        point.humidity;
    result["pressure"] =
        point.pressure;
    result["wind_speed_mph"] =
        point.windpower;
    result["wind_direction_degrees"] =
        point.winddirection;
    result["wind_description"] =
        point.wind_desc;
    result["position"] =
        script_tripoint_coord::from_native(
            coords::origin::abs,
            coords::scale::map_square,
            point.location.raw() );
    if( condition.is_valid() ) {
        result["precipitation_mm_per_hour"] =
            precip_mm_per_hour(
                condition->precip );
        result["sunlight"] =
            incident_sunlight(
                world, condition, at );
        result["sun_irradiance"] =
            incident_sun_irradiance(
                world, condition, at );
        result["moonlight"] =
            incident_moonlight(
                world, condition, at );
    } else {
        result["precipitation_mm_per_hour"] =
            0.0;
        result["sunlight"] =
            0.0;
        result["sun_irradiance"] =
            0.0;
        result["moonlight"] =
            0.0;
    }
    result["is_day"] =
        is_day( world, at );
    result["is_night"] =
        is_night( world, at );
    return result;
}

sol::table snapshot_current_weather(
    sol::this_state lua,
    ccb::sim::WorldRuntime *world )
{
    ccb::sim::WorldRuntime &rt = require_active_game(
                                     world, "services.weather.current" );
    const weather_manager &weather =
        ( *rt.weather() );
    sol::state_view state( lua );
    sol::table result =
        state.create_table();
    result["weather"] =
        script_game_id(
            "weather_type",
            weather.weather_id.str() );
    if( weather.weather_id.is_valid() ) {
        result["type"] =
            snapshot_weather_definition(
                state,
                weather.weather_id.obj() );
    } else {
        result["type"] =
            sol::nil;
    }
    result["temperature"] =
        temperature_value(
            weather.temperature );
    result["temperature_c"] =
        units::to_celsius(
            weather.temperature );
    result["wind_speed_mph"] =
        weather.windspeed;
    result["wind_direction_degrees"] =
        weather.winddirection;
    result["next_update"] =
        script_time_point::from_native(
            weather.nextweather );
    result["changed"] =
        weather.weather_changed;
    result["lightning_active"] =
        weather.lightning_active;
    if( weather.weather_override !=
        WEATHER_NULL ) {
        result["weather_override"] =
            script_game_id(
                "weather_type",
                weather.weather_override.str() );
    } else {
        result["weather_override"] =
            sol::nil;
    }
    if( weather.forced_temperature ) {
        result["temperature_override"] =
            temperature_value(
                *weather.forced_temperature );
    } else {
        result["temperature_override"] =
            sol::nil;
    }
    if( weather.windspeed_override ) {
        result["wind_speed_override_mph"] =
            *weather.windspeed_override;
    } else {
        result["wind_speed_override_mph"] =
            sol::nil;
    }
    if( weather.wind_direction_override ) {
        result["wind_direction_override_degrees"] =
            *weather.wind_direction_override;
    } else {
        result["wind_direction_override_degrees"] =
            sol::nil;
    }
    result["precise"] =
        snapshot_weather_point(
            state,
            *weather.weather_precise,
            weather.weather_id,
            calendar::now( weather.world() ),
            weather.world() );
    return result;
}

sol::table snapshot_generator(
    sol::this_state lua,
    ccb::sim::WorldRuntime *world )
{
    ccb::sim::WorldRuntime &rt = require_active_game(
                                     world, "services.weather.generator" );
    const weather_generator &generator =
        ( *rt.weather() ).
        get_cur_weather_gen();
    sol::state_view state( lua );
    sol::table result =
        state.create_table();
    result["id"] =
        script_game_id(
            "weather_generator",
            generator.id.str() );
    result["loaded"] =
        generator.was_loaded;
    result["climate_station"] = generator.climate_station;
    result["base_temperature_c"] =
        generator.base_temperature;
    result["base_humidity"] =
        generator.base_humidity;
    result["base_pressure"] =
        generator.base_pressure;
    result["base_wind_mph"] =
        generator.base_wind;
    result["wind_distribution_peaks"] =
        generator.base_wind_distrib_peaks;
    result["wind_season_variation"] =
        generator.base_wind_season_variation;

    sol::table seasonal =
        state.create_table();
    sol::table spring =
        state.create_table();
    spring["temperature_modifier"] =
        generator.spring_temp_manual_mod;
    spring["humidity_modifier"] =
        generator.spring_humidity_manual_mod;
    seasonal["spring"] =
        std::move( spring );
    sol::table summer =
        state.create_table();
    summer["temperature_modifier"] =
        generator.summer_temp_manual_mod;
    summer["humidity_modifier"] =
        generator.summer_humidity_manual_mod;
    seasonal["summer"] =
        std::move( summer );
    sol::table autumn =
        state.create_table();
    autumn["temperature_modifier"] =
        generator.autumn_temp_manual_mod;
    autumn["humidity_modifier"] =
        generator.autumn_humidity_manual_mod;
    seasonal["autumn"] =
        std::move( autumn );
    sol::table winter =
        state.create_table();
    winter["temperature_modifier"] =
        generator.winter_temp_manual_mod;
    winter["humidity_modifier"] =
        generator.winter_humidity_manual_mod;
    seasonal["winter"] =
        std::move( winter );
    result["seasonal"] =
        std::move( seasonal );
    result["blacklist"] =
        bounded_strings(
            state,
            generator.weather_black_list );
    result["whitelist"] =
        bounded_strings(
            state,
            generator.weather_white_list );
    result["sorted_weather"] =
        nested_weather_ids(
            state,
            generator.sorted_weather );
    return result;
}

sol::table forecast_weather(
    sol::this_state lua,
    ccb::sim::WorldRuntime *world,
    const sol::optional<sol::table> &requested )
{
    const forecast_options options =
        read_forecast_options(
            world, requested );
    const ccb::sim::WorldRuntime &rt = require_active_game(
                                           world, "services.weather.forecast" );
    const weather_manager &manager =
        ( *rt.weather() );
    const weather_generator &generator =
        manager.get_cur_weather_gen();
    const unsigned seed =
        rt.sim_ops()->seed();

    sol::state_view state( lua );
    sol::table items =
        state.create_table(
            options.limit, 0 );
    for( int index = 0;
         index < options.limit;
         ++index ) {
        const time_point at =
            options.start +
            options.step * index;
        const w_point point =
            generator.sample_weather(
                options.position,
                at, seed, true, nullptr, &rt );
        weather_type_id condition =
            generator.get_weather_conditions(
                const_cast<ccb::sim::WorldRuntime *>( &rt ),
                point );
        if( options.respect_override &&
            manager.weather_override !=
            WEATHER_NULL ) {
            condition =
                manager.weather_override;
        }
        items[index + 1] =
            snapshot_weather_point(
                state, point,
                condition, at, &rt );
    }
    sol::table result =
        state.create_table();
    result["items"] =
        std::move( items );
    result["returned"] =
        options.limit;
    result["limit"] =
        options.limit;
    result["start"] =
        script_time_point::from_native(
            options.start );
    result["step"] =
        script_time_duration::from_native(
            options.step );
    result["position"] =
        script_tripoint_coord::from_native(
            coords::origin::abs,
            coords::scale::map_square,
            options.position.raw() );
    result["respected_override"] =
        options.respect_override &&
        manager.weather_override !=
        WEATHER_NULL;
    return result;
}

sol::table refreshed_weather_result(
    sol::this_state lua,
    ccb::sim::WorldRuntime *world,
    weather_manager &weather )
{
    weather.set_nextweather(
        calendar::now( weather.world() ) );
    sol::state_view state( lua );
    return make_game_value_result(
               state,
               sol::make_object(
                   state,
                   snapshot_current_weather(
                       lua, world ) ) );
}

sol::table set_weather_override(
    sol::this_state lua,
    ccb::sim::WorldRuntime *world,
    const script_game_id &id )
{
    const weather_type &entry =
        resolve_weather(
            id,
            "services.weather.set_override" );
    ccb::sim::WorldRuntime &rt = require_active_game(
                                     world, "services.weather.set_override" );
    weather_manager &weather =
        ( *rt.weather() );
    weather.weather_override =
        entry.id;
    return refreshed_weather_result(
               lua, world, weather );
}

sol::table clear_weather_override(
    sol::this_state lua,
    ccb::sim::WorldRuntime *world )
{
    ccb::sim::WorldRuntime &rt = require_active_game(
                                     world, "services.weather.clear_override" );
    weather_manager &weather =
        ( *rt.weather() );
    weather.weather_override =
        WEATHER_NULL;
    return refreshed_weather_result(
               lua, world, weather );
}

sol::table set_current_temperature(
    sol::this_state lua,
    ccb::sim::WorldRuntime *world,
    const script_unit_value &temperature )
{
    constexpr std::string_view api = "services.weather.set_current_temperature";
    const units::temperature value = read_weather_temperature( temperature, api );
    ccb::sim::WorldRuntime &rt = require_active_game( world, api );
    weather_manager &weather = ( *rt.weather() );
    weather.weather_precise->temperature = value;
    weather.temperature = value;
    weather.clear_temp_cache();
    sol::state_view state( lua );
    return make_game_value_result( state, sol::make_object( state, true ) );
}

sol::table set_humidity(
    sol::this_state lua,
    ccb::sim::WorldRuntime *world,
    const double humidity )
{
    constexpr std::string_view api = "services.weather.set_humidity";
    if( !std::isfinite( humidity ) || humidity < -1000.0 || humidity > 1000.0 ) {
        throw std::invalid_argument( std::string( api ) +
                                     " humidity must be finite and within -1000..1000" );
    }
    ccb::sim::WorldRuntime &rt = require_active_game( world, api );
    weather_manager &weather = ( *rt.weather() );
    weather.weather_precise->humidity = humidity;
    weather.clear_temp_cache();
    sol::state_view state( lua );
    return make_game_value_result( state, sol::make_object( state, true ) );
}

sol::table set_pressure(
    sol::this_state lua,
    ccb::sim::WorldRuntime *world,
    const double pressure )
{
    constexpr std::string_view api = "services.weather.set_pressure";
    if( !std::isfinite( pressure ) || pressure < -10000.0 || pressure > 100000.0 ) {
        throw std::invalid_argument( std::string( api ) +
                                     " pressure must be finite and within -10000..100000" );
    }
    ccb::sim::WorldRuntime &rt = require_active_game( world, api );
    weather_manager &weather = ( *rt.weather() );
    weather.weather_precise->pressure = pressure;
    weather.clear_temp_cache();
    sol::state_view state( lua );
    return make_game_value_result( state, sol::make_object( state, true ) );
}

sol::table set_windpower(
    sol::this_state lua,
    ccb::sim::WorldRuntime *world,
    const double windpower )
{
    constexpr std::string_view api = "services.weather.set_windpower";
    if( !std::isfinite( windpower ) || windpower < -1000.0 || windpower > 1000.0 ) {
        throw std::invalid_argument( std::string( api ) +
                                     " windpower must be finite and within -1000..1000" );
    }
    ccb::sim::WorldRuntime &rt = require_active_game( world, api );
    weather_manager &weather = ( *rt.weather() );
    weather.weather_precise->windpower = windpower;
    weather.clear_temp_cache();
    sol::state_view state( lua );
    return make_game_value_result( state, sol::make_object( state, true ) );
}

sol::table set_temperature_override(
    sol::this_state lua,
    ccb::sim::WorldRuntime *world,
    const script_unit_value &temperature )
{
    constexpr std::string_view api = "services.weather.set_temperature_override";
    const units::temperature value = read_weather_temperature( temperature, api );
    ccb::sim::WorldRuntime &rt = require_active_game( world, api );
    weather_manager &weather = ( *rt.weather() );
    weather.forced_temperature = value;
    weather.clear_temp_cache();
    sol::state_view state( lua );
    return make_game_value_result(
               state,
               sol::make_object(
                   state,
                   snapshot_current_weather(
                       lua, world ) ) );
}

sol::table clear_temperature_override(
    sol::this_state lua,
    ccb::sim::WorldRuntime *world )
{
    ccb::sim::WorldRuntime &rt = require_active_game(
                                     world, "services.weather.clear_temperature_override" );
    weather_manager &weather =
        ( *rt.weather() );
    weather.forced_temperature =
        std::nullopt;
    weather.clear_temp_cache();
    sol::state_view state( lua );
    return make_game_value_result(
               state,
               sol::make_object(
                   state,
                   snapshot_current_weather(
                       lua, world ) ) );
}


} // namespace cata::lua_platform::weather_detail

#endif // CATA_ENABLE_LUA_PLATFORM
