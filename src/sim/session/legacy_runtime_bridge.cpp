#include "sim/session/legacy_runtime_bridge.h"

namespace ccb::sim::session
{

namespace
{

ILegacyRuntimeBridgePort *&legacy_runtime_bridge_port_slot() noexcept
{
    static ILegacyRuntimeBridgePort *port = nullptr;
    return port;
}

} // namespace

void register_legacy_runtime_bridge_port( ILegacyRuntimeBridgePort *const port ) noexcept
{
    legacy_runtime_bridge_port_slot() = port;
}

ILegacyRuntimeBridgePort *legacy_runtime_bridge_port() noexcept
{
    return legacy_runtime_bridge_port_slot();
}

void *android_get_jni_env()
{
    if( ILegacyRuntimeBridgePort *const port = legacy_runtime_bridge_port_slot() ) {
        return port->android_get_jni_env();
    }
    return nullptr;
}

void *android_get_activity()
{
    if( ILegacyRuntimeBridgePort *const port = legacy_runtime_bridge_port_slot() ) {
        return port->android_get_activity();
    }
    return nullptr;
}

void android_handle_extra_buttons()
{
    if( ILegacyRuntimeBridgePort *const port = legacy_runtime_bridge_port_slot() ) {
        port->android_handle_extra_buttons();
    }
}

} // namespace ccb::sim::session
