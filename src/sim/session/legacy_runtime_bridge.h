#pragma once
#ifndef CATA_SRC_SIM_SESSION_LEGACY_RUNTIME_BRIDGE_H
#define CATA_SRC_SIM_SESSION_LEGACY_RUNTIME_BRIDGE_H

#include <optional>
#include <string>

namespace ccb::sim::session
{

using ReplayProfileIdentityFn =
    std::optional<std::string>( * )( const std::string &legacy_save_slot );
using DevRecordDebugmsgFn =
    void ( * )( const char *filename, const char *line, const char *funcname,
                const std::string &text );
using DevSuppressErrorPopupsFn = bool ( * )();

/**
 * Pure-L1 platform service bridge for Android JNI hooks still residing in
 * src/legacy_frontends/. Unconditionally registered on full engine binaries;
 * returns safe no-ops/nullptr when unregistered.
 */
class ILegacyRuntimeBridgePort
{
    public:
        virtual ~ILegacyRuntimeBridgePort() = default;

        // Platform / Android JNI bridges
        virtual void *android_get_jni_env() = 0;
        virtual void *android_get_activity() = 0;
        virtual void android_handle_extra_buttons() = 0;
};

void register_legacy_runtime_bridge_port( ILegacyRuntimeBridgePort *port ) noexcept;
ILegacyRuntimeBridgePort *legacy_runtime_bridge_port() noexcept;

void register_replay_profile_identity_provider( ReplayProfileIdentityFn fn ) noexcept;
std::optional<std::string> next_replay_profile_identity( const std::string &legacy_save_slot );

void register_dev_debug_hooks(
    DevRecordDebugmsgFn record_fn, DevSuppressErrorPopupsFn suppress_fn ) noexcept;
void record_dev_debugmsg(
    const char *filename, const char *line, const char *funcname, const std::string &text );
bool suppress_dev_error_popups();

void *android_get_jni_env();
void *android_get_activity();
void android_handle_extra_buttons();

} // namespace ccb::sim::session

#endif // CATA_SRC_SIM_SESSION_LEGACY_RUNTIME_BRIDGE_H
