#include "sim/session/legacy_runtime_bridge.h"

namespace ccb::sim::session
{

namespace
{

ILegacyRuntimeBridgePort *g_legacy_runtime_bridge_port = nullptr;

} // namespace

void register_legacy_runtime_bridge_port( ILegacyRuntimeBridgePort *const port ) noexcept
{
    g_legacy_runtime_bridge_port = port;
}

ILegacyRuntimeBridgePort *legacy_runtime_bridge_port() noexcept
{
    return g_legacy_runtime_bridge_port;
}

void *android_get_jni_env()
{
    if( g_legacy_runtime_bridge_port != nullptr ) {
        return g_legacy_runtime_bridge_port->android_get_jni_env();
    }
    return nullptr;
}

void *android_get_activity()
{
    if( g_legacy_runtime_bridge_port != nullptr ) {
        return g_legacy_runtime_bridge_port->android_get_activity();
    }
    return nullptr;
}

void android_handle_extra_buttons()
{
    if( g_legacy_runtime_bridge_port != nullptr ) {
        g_legacy_runtime_bridge_port->android_handle_extra_buttons();
    }
}

} // namespace ccb::sim::session
