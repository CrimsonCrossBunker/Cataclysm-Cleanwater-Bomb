#pragma once
#ifndef CATA_SRC_SCRIPTING_LUA_PLATFORM_WEATHER_WEATHER_INTERNAL_H
#define CATA_SRC_SCRIPTING_LUA_PLATFORM_WEATHER_WEATHER_INTERNAL_H

#include <cstddef> // IWYU pragma: export
#include <optional> // IWYU pragma: export
#include <string> // IWYU pragma: export
#include <string_view> // IWYU pragma: export
#include <vector> // IWYU pragma: export

#include "domains/systems/calendar.h" // IWYU pragma: export
#include "domains/systems/coordinates.h" // IWYU pragma: export
#include "scripting/lua_platform/lua_platform_sol.h" // IWYU pragma: export
#include "domains/systems/type_id.h" // IWYU pragma: export

struct weather_type;

namespace ccb::sim
{
class WorldRuntime;
} // namespace ccb::sim

namespace cata::lua_platform
{
class script_game_id;
class script_tripoint_coord;
class script_unit_value;
namespace weather_detail
{
#if CATA_ENABLE_LUA_PLATFORM
constexpr int default_weather_limit = 64;
constexpr int maximum_weather_limit = 256;
constexpr int maximum_weather_offset = 1000000;
constexpr std::size_t maximum_query_bytes = 128;
constexpr std::size_t maximum_nested_values = 128;
constexpr int default_forecast_limit = 24;
constexpr int maximum_forecast_limit = 168;
constexpr time_duration minimum_forecast_step = 1_minutes;
constexpr time_duration maximum_forecast_step = 24_hours;
constexpr time_duration maximum_forecast_horizon = 14_days;
constexpr int maximum_wind_speed_mph = 300;
constexpr int maximum_wind_direction_degrees = 359;
constexpr double maximum_temperature_kelvin = 1000.0;
constexpr int maximum_custom_light_level = 1000000;
constexpr time_duration maximum_custom_light_duration = 10000_days;
constexpr std::size_t maximum_custom_light_key_bytes = 256;
constexpr std::size_t maximum_pending_custom_light_events = 256;


ccb::sim::WorldRuntime &require_active_game(
    ccb::sim::WorldRuntime *world,
    const std::string_view api_name );
void require_weather_id(
    const script_game_id &id,
    const std::string_view api_name );
sol::table nested_weather_ids(
    sol::state_view lua,
    const std::vector<weather_type_id> &entries );
sol::table snapshot_weather_definition( sol::state_view lua, const weather_type &entry );
const weather_type &resolve_weather(
    const script_game_id &id,
    const std::string_view api_name );
int require_nonnegative_integer(
    const sol::object &value,
    const std::string &api_name,
    const std::string &key );
bool require_boolean(
    const sol::object &value,
    const std::string &api_name,
    const std::string &key );
std::string require_string(
    const sol::object &value,
    const std::string &api_name,
    const std::string &key );
sol::table list_weather_types(
    sol::this_state lua,
    const sol::optional<sol::table> &requested );
sol::table get_weather_type(
    sol::this_state lua,
    const script_game_id &id );
sol::table snapshot_weather_point(
    sol::state_view lua,
    const w_point &point,
    const weather_type_id &condition,
    const time_point &at,
    const ccb::sim::WorldRuntime *world = nullptr );
sol::table snapshot_current_weather(
    sol::this_state lua,
    ccb::sim::WorldRuntime *world );
sol::table snapshot_generator(
    sol::this_state lua,
    ccb::sim::WorldRuntime *world );
sol::table forecast_weather(
    sol::this_state lua,
    ccb::sim::WorldRuntime *world,
    const sol::optional<sol::table> &requested );
sol::table refreshed_weather_result(
    sol::this_state lua,
    ccb::sim::WorldRuntime *world,
    weather_manager &weather );
sol::table set_weather_override(
    sol::this_state lua,
    ccb::sim::WorldRuntime *world,
    const script_game_id &id );
sol::table clear_weather_override(
    sol::this_state lua,
    ccb::sim::WorldRuntime *world );
sol::table set_current_temperature(
    sol::this_state lua,
    ccb::sim::WorldRuntime *world,
    const script_unit_value &temperature );
sol::table set_humidity(
    sol::this_state lua,
    ccb::sim::WorldRuntime *world,
    const double humidity );
sol::table set_pressure(
    sol::this_state lua,
    ccb::sim::WorldRuntime *world,
    const double pressure );
sol::table set_windpower(
    sol::this_state lua,
    ccb::sim::WorldRuntime *world,
    const double windpower );
sol::table set_temperature_override(
    sol::this_state lua,
    ccb::sim::WorldRuntime *world,
    const script_unit_value &temperature );
sol::table clear_temperature_override(
    sol::this_state lua,
    ccb::sim::WorldRuntime *world );
#endif
} // namespace weather_detail
} // namespace cata::lua_platform

#endif // CATA_SRC_SCRIPTING_LUA_PLATFORM_WEATHER_WEATHER_INTERNAL_H
