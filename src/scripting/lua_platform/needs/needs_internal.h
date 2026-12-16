#pragma once
#ifndef CATA_SRC_SCRIPTING_LUA_PLATFORM_NEEDS_NEEDS_INTERNAL_H
#define CATA_SRC_SCRIPTING_LUA_PLATFORM_NEEDS_NEEDS_INTERNAL_H

#include <cstddef> // IWYU pragma: export
#include <cstdint> // IWYU pragma: export
#include <string> // IWYU pragma: export

#include "scripting/lua_platform/lua_platform_sol.h" // IWYU pragma: export

class Character;

namespace cata::lua_platform
{
class game_handle;
class game_handle_runtime;
class script_game_id;
class script_time_duration;
namespace needs_detail
{
#if CATA_ENABLE_LUA_PLATFORM
constexpr int maximum_need_magnitude = 1000000;
constexpr int maximum_stored_kcal = 2000000;
constexpr std::int64_t maximum_sleep_adjustment_turns = 31622400;
constexpr int maximum_morale_magnitude = 1000000;


sol::table snapshot_needs( sol::state_view lua, const Character &character );
sol::table set_calories(
    sol::this_state lua, const game_handle &handle,
    const int requested_kcal,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation );
sol::table modify_calories(
    sol::this_state lua, const game_handle &handle,
    const int requested_delta, const bool ignore_weariness,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation );
sol::table get_gut_calories(
    sol::this_state lua, const game_handle &handle,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation );
sol::table set_gut_calories(
    sol::this_state lua, const game_handle &handle,
    const int requested_kcal,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation );
sol::table modify_gut_calories(
    sol::this_state lua, const game_handle &handle,
    const int requested_delta,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation );
sol::table get_gut_vitamin(
    sol::this_state lua, const game_handle &handle,
    const script_game_id &id,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation );
sol::table set_gut_vitamin(
    sol::this_state lua, const game_handle &handle,
    const script_game_id &id, const int requested_amount,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation );
sol::table modify_gut_vitamin(
    sol::this_state lua, const game_handle &handle,
    const script_game_id &id, const int requested_delta,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation );
sol::table get_vitamin(
    sol::this_state lua, const game_handle &handle,
    const script_game_id &id,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation );
sol::table set_vitamin(
    sol::this_state lua, const game_handle &handle,
    const script_game_id &id, const int requested_amount,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation );
sol::table modify_vitamin(
    sol::this_state lua, const game_handle &handle,
    const script_game_id &id, const int requested_delta,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation );
sol::table get_daily_calories(
    sol::this_state lua, const game_handle &handle,
    const sol::optional<int> &requested_day,
    const sol::optional<std::string> &requested_type,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation );
sol::table get_morale(
    sol::this_state lua, const game_handle &handle,
    const sol::optional<script_game_id> &requested_type,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation );
sol::table add_morale(
    sol::this_state lua, const game_handle &handle,
    const script_game_id &requested_type, const int bonus,
    const sol::optional<sol::table> &requested_options,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation );
sol::table remove_morale(
    sol::this_state lua, const game_handle &handle,
    const script_game_id &requested_type,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation );
sol::table clear_morale(
    sol::this_state lua, const game_handle &handle,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation );
sol::table modify_sleep(
    sol::this_state lua, const game_handle &handle,
    const sol::table &requested_adjustments,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation );
sol::table reset_sleep(
    sol::this_state lua, const game_handle &handle,
    const std::string &scope,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation );
sol::table set_health(
    sol::this_state lua, const game_handle &handle,
    const sol::table &requested_adjustments,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation );
sol::table modify_health(
    sol::this_state lua, const game_handle &handle,
    const sol::table &requested_deltas,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation );
sol::table modify_raw_pain_character(
    sol::this_state lua_state, const game_handle &handle, int delta,
    const game_handle_runtime &runtime_generation,
    std::size_t world_generation );
sol::table modify_pain_character(
    sol::this_state lua_state, const game_handle &handle, int delta,
    const game_handle_runtime &runtime_generation,
    std::size_t world_generation );
sol::table get_base_pain_creature(
    sol::this_state lua_state, const game_handle &handle,
    const game_handle_runtime &runtime_generation,
    std::size_t world_generation );
sol::table set_base_pain_creature(
    sol::this_state lua_state, const game_handle &handle, int amount,
    const game_handle_runtime &runtime_generation,
    std::size_t world_generation );
sol::table modify_base_pain_creature(
    sol::this_state lua_state, const game_handle &handle, int delta,
    const game_handle_runtime &runtime_generation,
    std::size_t world_generation );
sol::table relieve_pain_character(
    sol::this_state lua_state, const game_handle &handle, int amount,
    const script_game_id &thermal_relief, const script_time_duration &duration,
    const game_handle_runtime &runtime_generation,
    std::size_t world_generation );
#endif
} // namespace needs_detail
} // namespace cata::lua_platform

#endif // CATA_SRC_SCRIPTING_LUA_PLATFORM_NEEDS_NEEDS_INTERNAL_H
