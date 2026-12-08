#pragma once
#ifndef CATA_SRC_SCRIPTING_LUA_PLATFORM_SNAPSHOTS_SNAPSHOTS_INTERNAL_H
#define CATA_SRC_SCRIPTING_LUA_PLATFORM_SNAPSHOTS_SNAPSHOTS_INTERNAL_H

#include <cstddef> // IWYU pragma: export
#include <optional> // IWYU pragma: export
#include <string> // IWYU pragma: export

#include "scripting/lua_platform/lua_platform_sol.h" // IWYU pragma: export

class Character;
class time_point;

namespace ccb::sim
{
class WorldRuntime;
} // namespace ccb::sim

namespace cata::lua_platform
{
class game_handle;
class game_handle_runtime;
namespace snapshots_detail
{
#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM
int bounded_limit( const sol::optional<int> &requested, int fallback, int maximum,
                   const std::string &api_name );
sol::table character_snapshot( sol::this_state lua, const Character &player );
sol::table movement_modes_snapshot( sol::this_state lua, const Character &player );
sol::table time_snapshot( sol::this_state lua, const ccb::sim::WorldRuntime *world,
                          const ::time_point &now );
sol::table weather_snapshot( sol::this_state lua, const ccb::sim::WorldRuntime *world );
sol::table inventory_snapshot( sol::this_state lua, const Character &player,
                               sol::optional<int> requested_limit );
sol::table effects_snapshot( sol::this_state lua, const Character &player,
                             sol::optional<int> requested_limit );
sol::table skills_snapshot( sol::this_state lua, const Character &player,
                            sol::optional<int> requested_limit );
sol::table equipment_snapshot( sol::this_state lua, const Character &player,
                               sol::optional<int> requested_limit );
sol::table item_contents_snapshot( sol::this_state lua, const Character &player,
                                   const game_handle &item_handle, const game_handle_runtime &runtime_generation,
                                   std::size_t world_generation, std::optional<int> requested_offset,
                                   sol::optional<int> requested_limit );
#endif
} // namespace snapshots_detail
} // namespace cata::lua_platform

#endif // CATA_SRC_SCRIPTING_LUA_PLATFORM_SNAPSHOTS_SNAPSHOTS_INTERNAL_H
