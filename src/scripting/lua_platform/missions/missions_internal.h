#pragma once
#ifndef CATA_SRC_SCRIPTING_LUA_PLATFORM_MISSIONS_MISSIONS_INTERNAL_H
#define CATA_SRC_SCRIPTING_LUA_PLATFORM_MISSIONS_MISSIONS_INTERNAL_H

#include <cstddef> // IWYU pragma: export
#include <optional> // IWYU pragma: export
#include <string> // IWYU pragma: export

#include "domains/systems/coordinates.h" // IWYU pragma: export
#include "scripting/lua_platform/lua_platform_sol.h" // IWYU pragma: export
#include "domains/missions/mission.h" // IWYU pragma: export

class Character;

namespace cata::lua_platform
{
class game_handle;
class game_handle_runtime;
class mission_token;
class script_game_id;
class script_tripoint_coord;
namespace missions_detail
{
#if CATA_ENABLE_LUA_PLATFORM
constexpr int default_definition_limit = 64;
constexpr int maximum_definition_limit = 256;
constexpr int default_instance_limit = 64;
constexpr int maximum_instance_limit = 256;
constexpr std::size_t maximum_offset = 1000000;
constexpr std::size_t maximum_relation_values = 128;
constexpr int maximum_mission_step = 1000000;


struct page_options {
    std::size_t offset = 0;
    int limit = 0;
};

std::string mission_status_name( const mission &entry );
character_id requested_npc_id( const sol::optional<int> &requested );
void require_mission_id(
    const script_game_id &id, const std::string &api_name );
std::optional<game_handle_error> mission_token_error(
    const mission_token &token,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation );
sol::table list_definitions(
    sol::this_state lua,
    const sol::optional<sol::table> &requested_options );
sol::table get_definition(
    sol::this_state lua, const script_game_id &requested_id );
sol::table snapshot_instance(
    sol::state_view lua, const mission &source,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation,
    const std::optional<character_id> &selected_owner = std::nullopt );
sol::table active_instances(
    sol::this_state lua,
    const game_handle &owner_handle,
    const sol::optional<sol::table> &requested_options,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation );
sol::table list_instances(
    sol::this_state lua,
    const game_handle &owner_handle,
    const sol::optional<sol::table> &requested_options,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation );
sol::table get_instance(
    sol::this_state lua, const mission_token &token,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation );
sol::table selected_instance(
    sol::this_state lua,
    const game_handle &owner_handle,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation );
sol::table has_active_instance(
    sol::this_state lua, const game_handle &owner_handle,
    const script_game_id &requested_id,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation );
sol::table random_definition(
    sol::this_state lua, const script_enum_value &origin,
    const script_tripoint_coord &position );
sol::table reserve_instance(
    sol::this_state lua, const script_game_id &requested_id,
    const sol::optional<int> &npc_id,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation );
sol::table reserve_random_instance(
    sol::this_state lua, const script_enum_value &origin,
    const script_tripoint_coord &position,
    const sol::optional<int> &npc_id,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation );
sol::table assign_instance(
    sol::this_state lua, const game_handle &owner_handle,
    const mission_token &token,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation );
sol::table set_instance_deadline(
    sol::this_state lua, const mission_token &token,
    const sol::optional<script_time_point> &deadline,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation );
bool assigned_to_owner( const mission &entry, const Character &owner );
sol::table set_instance_target(
    sol::this_state lua, const game_handle &owner_handle,
    const mission_token &token, const script_tripoint_coord &position,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation );
sol::table select_instance(
    sol::this_state lua, const game_handle &owner_handle,
    const mission_token &token,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation );
#endif
} // namespace missions_detail
} // namespace cata::lua_platform

#endif // CATA_SRC_SCRIPTING_LUA_PLATFORM_MISSIONS_MISSIONS_INTERNAL_H
