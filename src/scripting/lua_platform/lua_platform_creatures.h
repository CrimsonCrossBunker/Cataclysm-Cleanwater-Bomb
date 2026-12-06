#pragma once
#ifndef CATA_SRC_LUA_PLATFORM_CREATURES_H
#define CATA_SRC_LUA_PLATFORM_CREATURES_H

#include <cstddef>
#include <functional>
#include <string>
#include <string_view>
#include <vector>

#include "domains/systems/coordinates.h"
#include "scripting/lua_platform/lua_platform_sol.h"
#include "domains/systems/type_id.h"

class Character;
class Creature;
class monster;
namespace ccb::sim
{
class WorldRuntime;
} // namespace ccb::sim

namespace cata::lua_platform
{

class game_handle_runtime;

namespace detail
{
std::string creature_kind( const Creature &creature );
std::size_t count_native_nearby_monsters( const ccb::sim::WorldRuntime *world,
        const tripoint_abs_ms &origin, int radius,
        std::string_view attitude, const std::function<bool( const monster & )> &matches );
std::size_t count_native_nearby_characters( const ccb::sim::WorldRuntime *world,
        const tripoint_abs_ms &origin, int radius,
        std::string_view attitude, const Character *observer, bool allow_hallucinations );
std::vector<matec_id> read_technique_blacklist( const sol::object &value,
        std::string_view api_name );
} // namespace detail

// Install bounded creature queries and detached snapshots. Live game objects
// cross the Lua boundary only through generation-checked GameHandle values;
// observer-dependent queries require an exact Character observer handle.
void install_creature_api(
    sol::table &services,
    const std::function<game_handle_runtime()> &current_runtime_generation,
    const std::function<std::size_t()> &current_world_generation,
    const std::function<void()> &require_read,
    const std::function<void()> &require_write );

} // namespace cata::lua_platform

#endif // CATA_SRC_LUA_PLATFORM_CREATURES_H
