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

ReplayProfileIdentityFn &replay_profile_identity_fn_slot() noexcept
{
    static ReplayProfileIdentityFn fn = nullptr;
    return fn;
}

DevRecordDebugmsgFn &dev_record_debugmsg_fn_slot() noexcept
{
    static DevRecordDebugmsgFn fn = nullptr;
    return fn;
}

DevSuppressErrorPopupsFn &dev_suppress_error_popups_fn_slot() noexcept
{
    static DevSuppressErrorPopupsFn fn = nullptr;
    return fn;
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

void register_replay_profile_identity_provider( const ReplayProfileIdentityFn fn ) noexcept
{
    replay_profile_identity_fn_slot() = fn;
}

std::optional<std::string> next_replay_profile_identity( const std::string &legacy_save_slot )
{
    if( const ReplayProfileIdentityFn fn = replay_profile_identity_fn_slot() ) {
        return fn( legacy_save_slot );
    }
    return std::nullopt;
}

void register_dev_debug_hooks(
    const DevRecordDebugmsgFn record_fn, const DevSuppressErrorPopupsFn suppress_fn ) noexcept
{
    dev_record_debugmsg_fn_slot() = record_fn;
    dev_suppress_error_popups_fn_slot() = suppress_fn;
}

void record_dev_debugmsg(
    const char *const filename, const char *const line, const char *const funcname,
    const std::string &text )
{
    if( const DevRecordDebugmsgFn fn = dev_record_debugmsg_fn_slot() ) {
        fn( filename, line, funcname, text );
    }
}

bool suppress_dev_error_popups()
{
    if( const DevSuppressErrorPopupsFn fn = dev_suppress_error_popups_fn_slot() ) {
        return fn();
    }
    return false;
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
