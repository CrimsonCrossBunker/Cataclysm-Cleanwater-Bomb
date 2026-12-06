#pragma once
#ifndef CATA_SRC_LUA_PLATFORM_ACHIEVEMENTS_H
#define CATA_SRC_LUA_PLATFORM_ACHIEVEMENTS_H

#include <functional>

#include "scripting/lua_platform/lua_platform_sol.h"
#include "domains/systems/calendar.h"

namespace ccb::sim
{
class WorldRuntime;
} // namespace ccb::sim

namespace cata::lua_platform
{

// Install native achievement definitions, live progress, and manual controls.
void install_achievement_api(
    sol::table &services,
    std::function<void()> require_read,
    std::function<void()> require_write,
    std::function<time_point()> current_time,
    std::function<ccb::sim::WorldRuntime *()> world_runtime );

} // namespace cata::lua_platform

#endif // CATA_SRC_LUA_PLATFORM_ACHIEVEMENTS_H
