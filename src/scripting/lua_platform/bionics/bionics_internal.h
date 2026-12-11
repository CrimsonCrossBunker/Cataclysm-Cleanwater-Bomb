#pragma once
#ifndef CATA_SRC_SCRIPTING_LUA_PLATFORM_BIONICS_BIONICS_INTERNAL_H
#define CATA_SRC_SCRIPTING_LUA_PLATFORM_BIONICS_BIONICS_INTERNAL_H

#include <cstddef> // IWYU pragma: export
#include <optional> // IWYU pragma: export
#include <string> // IWYU pragma: export
#include <vector> // IWYU pragma: export

#include "scripting/lua_platform/lua_platform_sol.h" // IWYU pragma: export
#include "domains/systems/type_id.h" // IWYU pragma: export
#include "domains/systems/units.h" // IWYU pragma: export

struct bionic;
class Character;

namespace cata::lua_platform
{
class game_handle;
class game_handle_runtime;
class script_game_id;
class script_unit_value;
namespace bionics_detail
{
#if CATA_ENABLE_LUA_PLATFORM
constexpr int default_definition_limit = 64;
constexpr int maximum_definition_limit = 256;
constexpr int default_instance_limit = 128;
constexpr int maximum_instance_limit = 256;
constexpr std::size_t maximum_relation_values = 128;
constexpr std::size_t maximum_body_part_values = 64;
constexpr std::size_t maximum_protection_values = 128;
constexpr std::size_t maximum_definition_offset = 1000000;
constexpr std::int64_t maximum_power_millijoule =
    1000000000000000LL;

struct bionic_instance_snapshot {
    bionic_uid uid = 0;
    bionic_uid parent_uid = 0;
    std::string id;
    std::string name;
    std::string description;
    char invlet = ' ';
    bool powered = false;
    bool active = false;
    bool activatable = false;
    bool included = false;
    bool show_sprite = false;
    bool auto_shutdown = false;
    time_duration charge_timer = 0_turns;
    time_duration incapacitated_time = 0_turns;
    float safe_fuel_threshold = 0.0f;
    bool safe_fuel_enabled = false;
    bool has_weapon = false;
};

void require_id_kind( const script_game_id &id, const std::string &kind,
                      const std::string &api_name );
script_unit_value energy_value( const units::energy &value );
units::energy native_energy(
    const script_unit_value &value, const std::string &api_name );
sol::table list_definitions(
    sol::this_state lua,
    const sol::optional<sol::table> &requested_options );
sol::table get_definition(
    sol::this_state lua, const script_game_id &requested_id );
bionic_instance_snapshot capture_instance( const bionic &installed );
sol::table snapshot_instance(
    sol::state_view lua, const bionic_instance_snapshot &installed );
sol::table snapshot_instance(
    sol::state_view lua, const bionic &installed );
sol::table list_instances(
    sol::this_state lua, const game_handle &handle,
    const sol::optional<int> &requested_limit,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation );
std::optional<bionic *> find_instance(
    Character &character, const std::uint64_t requested_uid );
sol::table get_instance(
    sol::this_state lua, const game_handle &handle,
    const std::uint64_t uid,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation );
sol::table has_instance(
    sol::this_state lua, const game_handle &handle,
    const script_game_id &requested_id,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation );
#endif
} // namespace bionics_detail
} // namespace cata::lua_platform

#endif // CATA_SRC_SCRIPTING_LUA_PLATFORM_BIONICS_BIONICS_INTERNAL_H
