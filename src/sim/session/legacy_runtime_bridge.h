#pragma once
#ifndef CATA_SRC_SIM_SESSION_LEGACY_RUNTIME_BRIDGE_H
#define CATA_SRC_SIM_SESSION_LEGACY_RUNTIME_BRIDGE_H

namespace ccb::sim::session
{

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

void *android_get_jni_env();
void *android_get_activity();
void android_handle_extra_buttons();

} // namespace ccb::sim::session

#endif // CATA_SRC_SIM_SESSION_LEGACY_RUNTIME_BRIDGE_H
