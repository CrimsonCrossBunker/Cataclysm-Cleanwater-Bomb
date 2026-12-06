#pragma once
#ifndef CATA_SRC_SCRIPTING_LUA_PLATFORM_LUA_PLATFORM_ACTIVITIES_HELPERS_H
#define CATA_SRC_SCRIPTING_LUA_PLATFORM_LUA_PLATFORM_ACTIVITIES_HELPERS_H

#if CATA_ENABLE_LUA_PLATFORM

#include <cstddef>
#include <functional>
#include <optional>
#include <string>

#include "scripting/lua_platform/lua_platform_handle.h"
#include "scripting/lua_platform/lua_platform_sol.h"

class npc;

namespace cata::lua_platform
{

struct activity_api_context {
    std::function<game_handle_runtime()> current_runtime_generation;
    std::function<std::size_t()> current_world_generation;
    std::function<void()> require_read;
    std::function<void()> require_write;
};

std::optional<sol::table> assign_npc_find_mount_job(
    const activity_api_context &ctx,
    sol::state_view state,
    const game_handle &handle,
    npc *&worker,
    std::optional<game_handle_error> &error );

bool dispatch_simple_npc_job( npc &worker, const std::string &job );

} // namespace cata::lua_platform

#endif // CATA_ENABLE_LUA_PLATFORM

#endif // CATA_SRC_SCRIPTING_LUA_PLATFORM_LUA_PLATFORM_ACTIVITIES_HELPERS_H
