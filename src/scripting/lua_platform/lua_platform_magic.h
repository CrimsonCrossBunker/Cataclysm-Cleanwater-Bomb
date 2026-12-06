#pragma once
#ifndef CATA_SRC_LUA_PLATFORM_MAGIC_H
#define CATA_SRC_LUA_PLATFORM_MAGIC_H

#include <cstddef>
#include <functional>

#include "scripting/lua_platform/lua_platform_sol.h"

namespace cata::lua_platform
{

class game_handle_runtime;

// Install detached spell definition and known-spell snapshots.  Native spell
// and known_magic instances never cross the Lua boundary.
void install_magic_api(
    sol::table &services,
    const std::function<game_handle_runtime()> &current_runtime_generation,
    const std::function<std::size_t()> &current_world_generation,
    const std::function<void()> &require_read,
    const std::function<void()> &require_write );

} // namespace cata::lua_platform

#endif // CATA_SRC_LUA_PLATFORM_MAGIC_H
