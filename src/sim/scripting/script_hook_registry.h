#pragma once
#ifndef CATA_SRC_SIM_SCRIPTING_SCRIPT_HOOK_REGISTRY_H
#define CATA_SRC_SIM_SCRIPTING_SCRIPT_HOOK_REGISTRY_H

#include <cstdint>
#include <string>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>

#include "protocol/handles.h"

namespace ccb::sim
{

using HookArgValue = std::variant <
                     bool,
                     std::int64_t,
                     double,
                     std::string,
                     protocol::entity_ref,
                     protocol::world_coord,
                     std::vector<std::string> >;

struct HookArgs {
    std::vector<std::pair<std::string, HookArgValue>> entries;

    void set( std::string key, HookArgValue value );
    const HookArgValue *find( std::string_view key ) const noexcept;
    bool empty() const noexcept;
};

struct HookResult {
    bool allowed = true;
    std::vector<std::string> results;
    std::string error;
};

/**
 * Pure L1 inversion boundary for script callbacks. L2 scripting mounts an
 * implementation on runtime startup; core/headless builds run with nullptr or
 * NullScriptHookRegistry without linking Lua.
 */
class IScriptHookRegistry
{
    public:
        virtual ~IScriptHookRegistry() = default;

        virtual bool has_hook( std::string_view hook_id ) const = 0;
        virtual HookResult invoke_item_use( std::string_view hook_id, const HookArgs &args ) = 0;
        virtual HookResult invoke_mapgen_hook( std::string_view hook_id, const HookArgs &args ) = 0;
        virtual HookResult invoke_event_hook( std::string_view hook_id, const HookArgs &args ) = 0;
};

class NullScriptHookRegistry final : public IScriptHookRegistry
{
    public:
        bool has_hook( std::string_view hook_id ) const override;
        HookResult invoke_item_use( std::string_view hook_id, const HookArgs &args ) override;
        HookResult invoke_mapgen_hook( std::string_view hook_id, const HookArgs &args ) override;
        HookResult invoke_event_hook( std::string_view hook_id, const HookArgs &args ) override;
};

void mount_default_script_hook_registry( IScriptHookRegistry *registry ) noexcept;
IScriptHookRegistry *default_script_hook_registry() noexcept;
HookResult dispatch_script_event_hook( IScriptHookRegistry *registry, std::string_view hook_id,
                                       const HookArgs &args );

} // namespace ccb::sim

#endif // CATA_SRC_SIM_SCRIPTING_SCRIPT_HOOK_REGISTRY_H
