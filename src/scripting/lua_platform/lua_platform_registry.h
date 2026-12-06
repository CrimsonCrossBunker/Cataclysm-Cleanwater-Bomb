#pragma once
#ifndef CATA_SRC_LUA_PLATFORM_REGISTRY_H
#define CATA_SRC_LUA_PLATFORM_REGISTRY_H

#include <functional>

#include "scripting/lua_platform/lua_platform_sol.h"

namespace cata::lua_platform
{

// Install bounded, detached snapshots of immutable game definition registries
// below ccb.services.registry. The Lua side never receives a pointer, userdata,
// or mutable game object, and no global registry table is created.
void install_registry_api(
    sol::state &lua, sol::table &services,
    const std::function<void()> &require_read,
    const std::function<void()> &require_typed_read );

} // namespace cata::lua_platform

#endif // CATA_SRC_LUA_PLATFORM_REGISTRY_H
