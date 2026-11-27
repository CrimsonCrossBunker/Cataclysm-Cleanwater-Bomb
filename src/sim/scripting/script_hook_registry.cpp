#include "sim/scripting/script_hook_registry.h"

namespace ccb::sim
{

namespace
{
IScriptHookRegistry *g_default_script_hook_registry = nullptr;
} // namespace

void HookArgs::set( std::string key, HookArgValue value )
{
    for( std::pair<std::string, HookArgValue> &entry : entries ) {
        if( entry.first == key ) {
            entry.second = std::move( value );
            return;
        }
    }
    entries.emplace_back( std::move( key ), std::move( value ) );
}

const HookArgValue *HookArgs::find( const std::string_view key ) const noexcept
{
    for( const std::pair<std::string, HookArgValue> &entry : entries ) {
        if( entry.first == key ) {
            return &entry.second;
        }
    }
    return nullptr;
}

bool HookArgs::empty() const noexcept
{
    return entries.empty();
}

bool NullScriptHookRegistry::has_hook( std::string_view ) const
{
    return false;
}

HookResult NullScriptHookRegistry::invoke_item_use( std::string_view, const HookArgs & )
{
    return HookResult{};
}

HookResult NullScriptHookRegistry::invoke_mapgen_hook( std::string_view, const HookArgs & )
{
    return HookResult{};
}

HookResult NullScriptHookRegistry::invoke_event_hook( std::string_view, const HookArgs & )
{
    return HookResult{};
}

void mount_default_script_hook_registry( IScriptHookRegistry *registry ) noexcept
{
    g_default_script_hook_registry = registry;
}

IScriptHookRegistry *default_script_hook_registry() noexcept
{
    return g_default_script_hook_registry;
}

HookResult dispatch_script_event_hook( IScriptHookRegistry *registry, const std::string_view hook_id,
                                       const HookArgs &args )
{
    if( registry == nullptr ) {
        return HookResult{};
    }
    return registry->invoke_event_hook( hook_id, args );
}

} // namespace ccb::sim
