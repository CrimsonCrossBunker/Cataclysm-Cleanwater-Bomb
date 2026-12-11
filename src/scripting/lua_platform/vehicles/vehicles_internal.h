#pragma once
#ifndef CATA_SRC_SCRIPTING_LUA_PLATFORM_VEHICLES_VEHICLES_INTERNAL_H
#define CATA_SRC_SCRIPTING_LUA_PLATFORM_VEHICLES_VEHICLES_INTERNAL_H

#include <cstddef> // IWYU pragma: export
#include <optional> // IWYU pragma: export
#include <string> // IWYU pragma: export
#include <string_view> // IWYU pragma: export
#include <utility> // IWYU pragma: export
#include <vector> // IWYU pragma: export

#include "domains/systems/coordinates.h" // IWYU pragma: export
#include "scripting/lua_platform/lua_platform_sol.h" // IWYU pragma: export

class npc;
class vehicle;
struct vehicle_prototype;
namespace ccb::sim
{
class WorldRuntime;
} // namespace ccb::sim

namespace cata::lua_platform
{
class game_handle;
class game_handle_runtime;
class script_game_id;
class script_tripoint_coord;
namespace vehicles_detail
{
#if CATA_ENABLE_LUA_PLATFORM
constexpr int default_definition_limit = 64;

constexpr int maximum_definition_limit = 256;

constexpr int maximum_definition_offset = 1000000;

constexpr std::size_t maximum_query_bytes = 128;

constexpr std::size_t maximum_prototype_parts = 256;

constexpr int default_part_limit = 128;

constexpr int maximum_part_limit = 256;

constexpr int maximum_part_offset = 1000000;

constexpr std::size_t maximum_fuel_entries = 128;

constexpr std::size_t maximum_vehicle_name_bytes = 256;

constexpr std::size_t maximum_vehicle_part_flag_bytes = 128;

constexpr int maximum_requested_velocity = 1000000;

constexpr int minimum_spawn_fuel = -1;

constexpr int maximum_spawn_fuel = 100;

extern const std::string vehicle_service_target;
extern const std::string vehicle_repair_multiplier;
extern const std::string vehicle_install_multiplier;

struct definition_options {
    int offset = 0;
    int limit = default_definition_limit;
    std::string query;
};

struct part_options {
    int offset = 0;
    int limit = default_part_limit;
    bool include_fake = false;
    bool include_removed = false;
};

struct stop_options {
    bool motion = true;
    bool engines = true;
    bool autopilot = true;
};

struct vehicle_spawn_options {
    int rotation_degrees = 0;
    int fuel_percent = -1;
    int status = -1;
    bool merge_wrecks = false;
    std::optional<faction_id> owner;
};

std::string lowercase_ascii( std::string value );
definition_options read_definition_options(
    const sol::optional<sol::table> &requested );
void require_vehicle_prototype_id(
    const script_game_id &id, const std::string_view api_name );
sol::table snapshot_prototype_parts(
    sol::state_view lua,
    const std::vector<vehicle_prototype::part_def> &parts );
sol::table snapshot_definition(
    sol::state_view lua, const vehicle_prototype &definition );
std::vector<const vehicle_prototype *> matching_definitions(
    const std::string &requested_query );
sol::table list_definitions(
    sol::this_state lua,
    const sol::optional<sol::table> &requested );
sol::table get_definition(
    sol::this_state lua, const script_game_id &id );
vehicle *resolve_vehicle(
    const game_handle &handle, const game_handle_runtime &runtime_generation,
    const std::size_t world_generation,
    std::optional<game_handle_error> &error );
npc *resolve_mechanic(
    const game_handle &handle, const game_handle_runtime &runtime_generation,
    const std::size_t world_generation,
    std::optional<game_handle_error> &error );
game_handle make_vehicle_handle(
    vehicle &entry, const game_handle_runtime &runtime_generation,
    const std::size_t world_generation );
std::optional<std::int64_t> vehicle_part_stable_id(
    const vehicle_part &part );
game_handle make_vehicle_part_handle(
    vehicle &entry, const int part_index,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation );
tripoint_bub_ms require_loaded_position(
    map &here, const script_tripoint_coord &position,
    const std::string_view api_name );
sol::table snapshot_motion(
    sol::state_view lua, map &here, const vehicle &entry );
sol::table snapshot_lift(
    sol::state_view lua, map &here, const vehicle &entry );
sol::table snapshot_live_vehicle(
    sol::state_view lua, const ccb::sim::WorldRuntime *world,
    map &here, const vehicle &entry );
sol::table get_live_vehicle(
    sol::this_state lua, const game_handle &handle,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation );
part_options read_part_options(
    const sol::optional<sol::table> &requested );
sol::table snapshot_live_part(
    sol::state_view lua, map &here, vehicle &entry,
    const int part_index,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation );
sol::table list_live_parts(
    sol::this_state lua, const game_handle &handle,
    const sol::optional<sol::table> &requested,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation );
sol::table list_vehicle_fuels(
    sol::this_state lua, const game_handle &handle,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation );
void validate_vehicle_name( const std::string_view name );
sol::table rename_vehicle(
    sol::this_state lua, const game_handle &handle,
    const std::string &requested_name,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation );
sol::table set_cruise_velocity(
    sol::this_state lua, const game_handle &handle,
    const int requested_velocity,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation );
stop_options read_stop_options(
    const sol::optional<sol::table> &requested );
sol::table stop_vehicle(
    sol::this_state lua, const game_handle &handle,
    const sol::optional<sol::table> &requested,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation );
sol::table set_vehicle_tracking(
    sol::this_state lua, const game_handle &handle,
    const bool enabled,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation );
sol::table set_vehicle_part_enabled(
    sol::this_state lua, const game_handle &vehicle_handle,
    const game_handle &part_handle, const bool enabled,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation );
int prototype_value( const script_game_id &id, const bool post_cataclysm );
sol::table live_vehicle_value(
    sol::this_state lua, const game_handle &handle,
    const sol::optional<sol::table> &requested,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation );
sol::table is_player_controlling_vehicle(
    sol::this_state lua, const game_handle &handle,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation );
vehicle_spawn_options read_vehicle_spawn_options(
    const sol::optional<sol::table> &requested );
sol::table spawn_vehicle(
    sol::this_state lua, const script_game_id &prototype,
    const script_tripoint_coord &position,
    const sol::optional<sol::table> &requested,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation );
sol::table destroy_live_vehicle(
    sol::this_state lua, const game_handle &handle,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation );
sol::table set_vehicle_owner(
    sol::this_state lua, const game_handle &handle,
    const script_game_id &owner,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation );
sol::table vehicle_has_part_flag(
    sol::this_state lua, const game_handle &handle,
    const std::string &flag, const bool enabled,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation );
void mark_vehicle_for_service( ccb::sim::WorldRuntime *world,
                               vehicle &target, const double repair_multiplier,
                               const double install_multiplier );
std::string npc_value_string( const npc &mechanic, const std::string &key );
int npc_value_integer( const npc &mechanic, const std::string &key );
sol::table full_repair_quote_value( sol::state_view state, const npc &mechanic );
std::pair<vehicle *, npc *> resolve_vehicle_service(
    const game_handle &vehicle_handle, const game_handle &mechanic_handle,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation,
    std::optional<game_handle_error> &error );
sol::table quote_full_repair(
    sol::this_state lua, const game_handle &vehicle_handle,
    const game_handle &mechanic_handle, const double repair_multiplier,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation );
sol::table start_full_repair(
    sol::this_state lua, const game_handle &vehicle_handle,
    const game_handle &mechanic_handle, const double repair_multiplier,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation );
sol::table open_part_service(
    sol::this_state lua, const game_handle &vehicle_handle,
    const game_handle &mechanic_handle, const double repair_multiplier,
    const double install_multiplier,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation );
sol::table list_loaded_vehicles(
    sol::this_state lua,
    const sol::optional<sol::table> &requested,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation );
sol::table teleport_live_vehicle(
    sol::this_state lua,
    const game_handle &handle,
    const script_tripoint_coord &destination,
    const sol::optional<sol::table> &requested,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation );
#endif
} // namespace vehicles_detail
} // namespace cata::lua_platform

#endif // CATA_SRC_SCRIPTING_LUA_PLATFORM_VEHICLES_VEHICLES_INTERNAL_H
