#include "legacy_frontends/menus/android_native_ui.h"

#include "domains/systems/output_text.h"

#if defined(__ANDROID__)

    #include <cstddef>
    #include <jni.h>

    #include "legacy_frontends/sdl/sdl_wrappers.h"

#endif

namespace
{

std::string strip_trailing_newlines( std::string value )
{
    while( !value.empty() && value.back() == '\n' ) {
        value.pop_back();
    }
    return value;
}

} // namespace

std::string android_native_ui::sanitize_dialog_text( const std::string &text )
{
    return remove_color_tags( text );
}

std::string android_native_ui::format_list_header( const std::string &title,
        const std::string &text )
{
    const std::string clean_title = strip_trailing_newlines( remove_color_tags( title ) );
    const std::string clean_text = strip_trailing_newlines( remove_color_tags( text ) );
    if( clean_title.empty() ) {
        return clean_text;
    }
    if( clean_text.empty() ) {
        return clean_title;
    }
    return clean_title + "\n" + clean_text;
}

std::string android_native_ui::format_list_entry( const std::string &txt, const std::string &ctxt,
        const std::string &desc, const bool desc_enabled )
{
    std::string entry = remove_color_tags( txt );
    if( !ctxt.empty() ) {
        const std::string clean_ctxt = strip_trailing_newlines( remove_color_tags( ctxt ) );
        if( !clean_ctxt.empty() ) {
            entry += "\n";
            entry += clean_ctxt;
        }
    }
    if( desc_enabled ) {
        const std::string clean_desc = strip_trailing_newlines( remove_color_tags( desc ) );
        if( !clean_desc.empty() ) {
            entry += "\n";
            entry += clean_desc;
        }
    }
    return entry;
}

bool android_native_ui::can_use_native_single_choice_list(
    const native_list_eligibility &cfg ) noexcept
{
    return cfg.native_ui_enabled &&
           cfg.has_entries &&
           !cfg.has_desired_bounds &&
           !cfg.has_callback &&
           !cfg.has_additional_actions &&
           !cfg.allow_anykey &&
           !cfg.allow_additional &&
           !cfg.has_categories &&
           !cfg.allow_disabled &&
           cfg.allow_cancel &&
           !cfg.has_footer_text;
}

#if defined(__ANDROID__)

void android_native_ui::show_android_hud_manager()
{
    JNIEnv *env = static_cast<JNIEnv *>( GetAndroidJNIEnv() );
    jobject activity = static_cast<jobject>( GetAndroidActivity() );
    if( env == nullptr || activity == nullptr ) {
        return;
    }
    jclass activity_class = env->GetObjectClass( activity );
    if( activity_class == nullptr ) {
        env->DeleteLocalRef( activity );
        return;
    }
    jmethodID method = env->GetMethodID( activity_class, "showAndroidHudManager", "()V" );
    if( env->ExceptionCheck() ) {
        env->ExceptionClear();
    }
    if( method != nullptr ) {
        env->CallVoidMethod( activity, method );
        if( env->ExceptionCheck() ) {
            env->ExceptionClear();
        }
    }
    env->DeleteLocalRef( activity_class );
    env->DeleteLocalRef( activity );
}

std::optional<std::string> android_native_ui::text_input( const std::string &title,
        const std::string &initial_value, int max_length )
{
    JNIEnv *env = static_cast<JNIEnv *>( GetAndroidJNIEnv() );
    jobject activity = static_cast<jobject>( GetAndroidActivity() );
    jclass activity_class = env->GetObjectClass( activity );
    jmethodID get_native_ui = env->GetMethodID( activity_class, "getNativeUI",
                              "()Lcom/crimsoncrossbunker/cataclysmcb/NativeUI;" );
    jobject native_ui = env->CallObjectMethod( activity, get_native_ui );
    jclass native_ui_class = env->GetObjectClass( native_ui );
    jmethodID text_input_method = env->GetMethodID( native_ui_class, "textInput",
                                  "(Ljava/lang/String;Ljava/lang/String;I)Ljava/lang/String;" );
    const std::string clean_title = sanitize_dialog_text( title );
    jstring java_title = env->NewStringUTF( clean_title.c_str() );
    jstring java_initial_value = env->NewStringUTF( initial_value.c_str() );
    jstring java_result = static_cast<jstring>( env->CallObjectMethod(
                              native_ui, text_input_method, java_title, java_initial_value,
                              static_cast<jint>( max_length ) ) );

    std::optional<std::string> result;
    if( java_result != nullptr ) {
        const char *characters = env->GetStringUTFChars( java_result, nullptr );
        if( characters != nullptr ) {
            result = characters;
            env->ReleaseStringUTFChars( java_result, characters );
        }
        env->DeleteLocalRef( java_result );
    }
    env->DeleteLocalRef( java_initial_value );
    env->DeleteLocalRef( java_title );
    env->DeleteLocalRef( native_ui_class );
    env->DeleteLocalRef( native_ui );
    env->DeleteLocalRef( activity_class );
    env->DeleteLocalRef( activity );
    return result;
}

int android_native_ui::single_choice_list( const std::string &header,
        const std::vector<std::string> &options, const std::vector<bool> &enabled )
{
    JNIEnv *env = static_cast<JNIEnv *>( GetAndroidJNIEnv() );
    jobject activity = static_cast<jobject>( GetAndroidActivity() );
    if( env == nullptr || activity == nullptr ) {
        return -1;
    }
    jclass clazz = env->GetObjectClass( activity );
    jmethodID get_nativeui_method_id = env->GetMethodID( clazz, "getNativeUI",
                                       "()Lcom/crimsoncrossbunker/cataclysmcb/NativeUI;" );
    jobject native_ui_obj = env->CallObjectMethod( activity, get_nativeui_method_id );
    jclass native_ui_cls = env->GetObjectClass( native_ui_obj );
    jmethodID list_menu_method_id = env->GetMethodID( native_ui_cls, "singleChoiceList",
                                    "(Ljava/lang/String;[Ljava/lang/String;[Z)I" );
    jstring jstr_message = env->NewStringUTF( header.c_str() );
    jclass string_cls = env->FindClass( "java/lang/String" );
    jstring empty_str = env->NewStringUTF( "" );
    const jsize count = static_cast<jsize>( options.size() );
    jobjectArray j_options = env->NewObjectArray( count, string_cls, empty_str );
    jbooleanArray j_enabled = env->NewBooleanArray( count );
    std::vector<jboolean> n_enabled( options.size(), JNI_TRUE );
    for( std::size_t i = 0; i < options.size(); i++ ) {
        jstring j_entry = env->NewStringUTF( options[i].c_str() );
        env->SetObjectArrayElement( j_options, static_cast<jsize>( i ), j_entry );
        env->DeleteLocalRef( j_entry );
        n_enabled[i] = ( i < enabled.size() && enabled[i] ) ? JNI_TRUE : JNI_FALSE;
    }
    if( !n_enabled.empty() ) {
        env->SetBooleanArrayRegion( j_enabled, 0, count, n_enabled.data() );
    }
    const int j_ret = env->CallIntMethod( native_ui_obj, list_menu_method_id, jstr_message,
                                          j_options, j_enabled );
    env->DeleteLocalRef( j_enabled );
    env->DeleteLocalRef( j_options );
    env->DeleteLocalRef( empty_str );
    env->DeleteLocalRef( string_cls );
    env->DeleteLocalRef( jstr_message );
    env->DeleteLocalRef( native_ui_cls );
    env->DeleteLocalRef( native_ui_obj );
    env->DeleteLocalRef( clazz );
    env->DeleteLocalRef( activity );
    return j_ret;
}

#endif
