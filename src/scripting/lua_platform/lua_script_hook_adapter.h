#pragma once
#ifndef CATA_SRC_SCRIPTING_LUA_PLATFORM_LUA_SCRIPT_HOOK_ADAPTER_H
#define CATA_SRC_SCRIPTING_LUA_PLATFORM_LUA_SCRIPT_HOOK_ADAPTER_H

#include <string_view>

#include "sim/scripting/script_hook_registry.h"

namespace ccb::sim
{
class WorldRuntime;
} // namespace ccb::sim

namespace cata::lua_platform
{

/**
 * L2 adapter implementing the L1 IScriptHookRegistry port by delegating to
 * lua_platform_hooks. Safe to construct and mount in both Lua-enabled and
 * Lua-disabled builds.
 */
class LuaScriptHookAdapter final : public ccb::sim::IScriptHookRegistry
{
    public:
        bool has_hook( std::string_view hook_id ) const override;
        ccb::sim::HookResult invoke_item_use( std::string_view hook_id,
                                              const ccb::sim::HookArgs &args ) override;
        ccb::sim::HookResult invoke_mapgen_hook( std::string_view hook_id,
                const ccb::sim::HookArgs &args ) override;
        ccb::sim::HookResult invoke_event_hook( std::string_view hook_id,
                                                const ccb::sim::HookArgs &args ) override;
};

LuaScriptHookAdapter &shared_lua_script_hook_adapter() noexcept;
void mount_lua_script_hook_registry( ccb::sim::WorldRuntime *rt = nullptr ) noexcept;
void unmount_lua_script_hook_registry( ccb::sim::WorldRuntime *rt = nullptr ) noexcept;

} // namespace cata::lua_platform

#endif // CATA_SRC_SCRIPTING_LUA_PLATFORM_LUA_SCRIPT_HOOK_ADAPTER_H
