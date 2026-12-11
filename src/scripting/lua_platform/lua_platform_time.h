#pragma once
#ifndef CATA_SRC_LUA_PLATFORM_TIME_H
#define CATA_SRC_LUA_PLATFORM_TIME_H

#include <functional>

#include "scripting/lua_platform/lua_platform_sol.h"

namespace ccb::sim
{
class WorldRuntime;
} // namespace ccb::sim

namespace cata::lua_platform
{

// Extend immutable services.time value factories with native calendar
// snapshots and checked world-clock controls.
void install_time_api(
    sol::table &services,
    const std::function<void()> &require_read,
    const std::function<void()> &require_write,
    const std::function<ccb::sim::WorldRuntime *()> &world_runtime );

} // namespace cata::lua_platform

#endif // CATA_SRC_LUA_PLATFORM_TIME_H
