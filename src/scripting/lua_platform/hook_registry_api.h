#pragma once
#ifndef CATA_SRC_SCRIPTING_LUA_PLATFORM_HOOK_REGISTRY_API_H
#define CATA_SRC_SCRIPTING_LUA_PLATFORM_HOOK_REGISTRY_API_H

#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM

#include <memory>

#include "scripting/lua_platform/lua_platform_sol.h"

namespace cata::lua_platform
{

struct runtime;

namespace detail
{

void install_hook_registry_api(
    const std::shared_ptr<runtime> &value, sol::state &lua,
    sol::table &ccb, sol::table &runtime_api );

} // namespace detail
} // namespace cata::lua_platform

#endif // CATA_ENABLE_LUA_PLATFORM
#endif // CATA_SRC_SCRIPTING_LUA_PLATFORM_HOOK_REGISTRY_API_H
