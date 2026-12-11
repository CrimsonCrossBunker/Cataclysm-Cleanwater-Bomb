#include "legacy_frontends/menus/legacy_prompt_ports.h"

#include "sim/session/legacy_runtime_bridge.h"

#if defined(__ANDROID__)
    #include <jni.h>
    #include "legacy_frontends/menus/android_native_ui.h"
    #include "core/android_ui_mode.h"
    #include "legacy_frontends/sdl/sdl_wrappers.h"
#endif

namespace ccb::legacy_frontends::menus
{
namespace
{

namespace ss = ccb::sim::session;

class LegacyRuntimeBridgeAdapter final : public ss::ILegacyRuntimeBridgePort
{
    public:
        void *android_get_jni_env() override {
#if defined(__ANDROID__)
            return GetAndroidJNIEnv();
#else
            return nullptr;
#endif
        }
        void *android_get_activity() override {
#if defined(__ANDROID__)
            return GetAndroidActivity();
#else
            return nullptr;
#endif
        }
        void android_handle_extra_buttons() override {
#if defined(__ANDROID__)
            if( android_ui_mode::is_new_ui_build() ) {
                android_native_ui::show_android_hud_manager();
                return;
            }
            JNIEnv *const env = static_cast<JNIEnv *>( GetAndroidJNIEnv() );
            jobject activity = static_cast<jobject>( GetAndroidActivity() );
            if( env == nullptr || activity == nullptr ) {
                return;
            }
            jclass clazz( env->GetObjectClass( activity ) );
            if( clazz == nullptr ) {
                env->DeleteLocalRef( activity );
                return;
            }
            jmethodID method_id = env->GetMethodID( clazz, "showButtonManage", "()V" );
            if( env->ExceptionCheck() ) {
                env->ExceptionClear();
            }
            if( method_id != nullptr ) {
                env->CallVoidMethod( activity, method_id );
            }
            env->DeleteLocalRef( activity );
            env->DeleteLocalRef( clazz );
#endif
        }
};

LegacyRuntimeBridgeAdapter legacy_runtime_bridge_adapter;

} // namespace

void register_legacy_runtime_bridge() noexcept
{
    ss::register_legacy_runtime_bridge_port( &legacy_runtime_bridge_adapter );
}

void unregister_legacy_runtime_bridge() noexcept
{
    ss::register_legacy_runtime_bridge_port( nullptr );
}

} // namespace ccb::legacy_frontends::menus
