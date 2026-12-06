#pragma once
#ifndef CATA_SRC_LUA_PLATFORM_INTERACTION_H
#define CATA_SRC_LUA_PLATFORM_INTERACTION_H

#include <functional>

#include "scripting/lua_platform/lua_platform_sol.h"

namespace ccb::sim
{
class WorldRuntime;
} // namespace ccb::sim

namespace cata::lua_platform
{

// Install callback-scoped sound playback and interactive targeting services.
// Both namespaces require an active Platform mutation callback.
void install_game_interaction_api(
    sol::table &services,
    const std::function<void()> &require_actions,
    const std::function<bool()> &has_active_callback,
    const std::function<ccb::sim::WorldRuntime *()> &world_runtime );

// STEP3-LEGACY-WRAPPER (LF-ONLY)
void install_game_interaction_api(
    sol::table &services,
    const std::function<void()> &require_actions,
    const std::function<bool()> &has_active_callback );

} // namespace cata::lua_platform

#endif // CATA_SRC_LUA_PLATFORM_INTERACTION_H
