#pragma once
#ifndef CATA_SRC_LUA_PLATFORM_WEATHER_H
#define CATA_SRC_LUA_PLATFORM_WEATHER_H

#include <functional>

#include "scripting/lua_platform/lua_platform_sol.h"

namespace ccb::sim
{
class WorldRuntime;
} // namespace ccb::sim

namespace cata::lua_platform
{

// Install bounded weather catalogs, deterministic forecasts, live weather
// snapshots, and checked native override controls.
void install_weather_api(
    sol::table &services,
    const std::function<void()> &require_read,
    const std::function<void()> &require_write,
    const std::function<ccb::sim::WorldRuntime *()> &world_runtime );

// STEP3-LEGACY-WRAPPER (LF-ONLY)
void install_weather_api(
    sol::table &services,
    const std::function<void()> &require_read,
    const std::function<void()> &require_write );

} // namespace cata::lua_platform

#endif // CATA_SRC_LUA_PLATFORM_WEATHER_H
