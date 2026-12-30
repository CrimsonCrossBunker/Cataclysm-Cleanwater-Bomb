#include "domains/systems/options.h"

#include <algorithm>
#include <istream>
#include <map>
#include <string>
#include <thread>
#include <utility>
#include <vector>

#include "domains/systems/cata_utility.h"
#include "domains/systems/debug.h"
#include "domains/systems/filesystem.h"
#include "domains/systems/output_text.h"
#include "domains/systems/path_info.h"
#include "domains/systems/rng.h"
#include "domains/systems/sounds.h"
#include "domains/systems/translations.h"
#include "legacy_frontends/legacy_world_globals.h"
#include "legacy_frontends/menus/legacy_prompt_ports.h"
#include "legacy_frontends/menus/options_helpers.h"
#if defined(SDL_SOUND)
    #include "legacy_frontends/audio/sdlsound.h"
#endif
#if defined(TILES)
    #include "legacy_frontends/sdl/frame_clock.h"
    #include "legacy_frontends/sdl/frame_profiler.h"
#endif

#if defined(__ANDROID__)
    #include <jni.h>
    #include "legacy_frontends/sdl/sdl_wrappers.h"
#endif

std::map<std::string, cata_path> TILESETS; // All found tilesets: <name, tileset_dir>
std::map<std::string, cata_path> SOUNDPACKS; // All found soundpacks: <name, soundpack_dir>

int option_slider::random_level() const
{
    return rng( 0, _levels.size() - 1 );
}

/** Fill a mapping with values.
 * Scans all directories in @p dirname directory for
 * a file named @p filename.
 * All found values added to resource_option as name, resource_dir.
 * Furthermore, it builds possible values list for cOpt class.
 */
static std::vector<options_manager::id_and_option> build_resource_list(
    std::map<std::string, std::string> &resource_option, const std::string &operation_name,
    const std::string &dirname, const std::string &filename )
{
    std::vector<options_manager::id_and_option> resource_names;

    resource_option.clear();
    const auto resource_dirs = get_directories_with( filename, dirname, true );
    const std::string slash_filename = "/" + filename;

    for( const std::string &resource_dir : resource_dirs ) {
        read_from_file( resource_dir + slash_filename, [&]( std::istream & fin ) {
            std::string resource_name;
            std::string view_name;
            // should only have 2 values inside it, otherwise is going to only load the last 2 values
            while( !fin.eof() ) {
                std::string sOption;
                fin >> sOption;

                if( sOption.empty() || sOption[0] == '#' ) {
                    getline( fin, sOption );    // Empty line or comment, chomp it
                } else {
                    if( sOption.find( "NAME" ) != std::string::npos ) {
                        resource_name.clear();
                        getline( fin, resource_name );
                        resource_name = trim( resource_name );
                    } else if( sOption.find( "VIEW" ) != std::string::npos ) {
                        view_name.clear();
                        getline( fin, view_name );
                        view_name = trim( view_name );
                        break;
                    }
                }
            }
            resource_names.emplace_back( resource_name,
                                         view_name.empty() ? no_translation( resource_name ) : to_translation( view_name ) );
            if( resource_option.count( resource_name ) != 0 ) {
                debugmsg( "Found \"%s\" duplicate with name \"%s\" (new definition will be ignored)",
                          operation_name, resource_name );
            } else {
                resource_option.insert( std::pair<std::string, std::string>( resource_name, resource_dir ) );
            }
        } );
    }

    return resource_names;
}

static std::vector<options_manager::id_and_option> build_resource_list(
    std::map<std::string, cata_path> &resource_option, const std::string &operation_name,
    const cata_path &dirname, const std::string &filename )
{
    std::vector<options_manager::id_and_option> resource_names;

    resource_option.clear();
    if( !dir_exist( dirname.get_unrelative_path() ) ) {
        return resource_names; // don't try to enumerate non-existing directories
    }
    const auto resource_dirs = get_directories_with( filename, dirname, true );

    for( const cata_path &resource_dir : resource_dirs ) {
        read_from_file( resource_dir / filename, [&]( std::istream & fin ) {
            std::string resource_name;
            std::string view_name;
            // should only have 2 values inside it, otherwise is going to only load the last 2 values
            while( !fin.eof() ) {
                std::string sOption;
                fin >> sOption;

                if( sOption.empty() || sOption[0] == '#' ) {
                    getline( fin, sOption );  // Empty line or comment, chomp it
                } else {
                    if( sOption.find( "NAME" ) != std::string::npos ) {
                        resource_name.clear();
                        getline( fin, resource_name );
                        resource_name = trim( resource_name );
                    } else if( sOption.find( "VIEW" ) != std::string::npos ) {
                        view_name.clear();
                        getline( fin, view_name );
                        view_name = trim( view_name );
                        break;
                    }
                }
            }
            resource_names.emplace_back( resource_name,
                                         view_name.empty() ? no_translation( resource_name ) : to_translation( view_name ) );
            if( resource_option.count( resource_name ) != 0 ) {
                debugmsg( "Found \"%s\" duplicate with name \"%s\" (new definition will be ignored)",
                          operation_name, resource_name );
            } else {
                resource_option.insert( std::pair<std::string, cata_path>( resource_name, resource_dir ) );
            }
        } );
    }

    return resource_names;
}

template<typename PathType>
static void search_resource_into(
    std::map<std::string, PathType> &storage,
    std::vector<options_manager::id_and_option> &option_list,
    const std::vector<PathType> &search_paths, const std::string &resource_name,
    const std::string &resource_filename )
{
    storage.clear();
    option_list.clear();
    for( const PathType &search_path : search_paths ) {
        std::map<std::string, PathType> resources;
        std::vector<options_manager::id_and_option> resource_names =
            build_resource_list( resources, resource_name, search_path, resource_filename );
        storage.insert( resources.begin(), resources.end() );
        for( const options_manager::id_and_option &name : resource_names ) {
            if( std::find( option_list.begin(), option_list.end(), name ) == option_list.end() ) {
                option_list.emplace_back( name );
            }
        }
    }
}

static std::vector<options_manager::id_and_option> legacy_build_soundpacks_list()
{
    std::vector<options_manager::id_and_option> result;
    search_resource_into( SOUNDPACKS, result,
                          std::vector<cata_path> { PATH_INFO::user_sound(), PATH_INFO::data_sound() },
                          "soundpack", PATH_INFO::soundpack_conf() );
    if( result.empty() ) {
        result.emplace_back( "Menu_Sound_Test", to_translation( "Menu_Sound_Test" ) );
    }
    return result;
}

void options_manager::search_resource(
    std::map<std::string, std::string> &storage, std::vector<id_and_option> &option_list,
    const std::vector<std::string> &search_paths, const std::string &resource_name,
    const std::string &resource_filename )
{
    search_resource_into( storage, option_list, search_paths, resource_name, resource_filename );
}

void options_manager::search_resource(
    std::map<std::string, cata_path> &storage, std::vector<id_and_option> &option_list,
    const std::vector<cata_path> &search_paths, const std::string &resource_name,
    const std::string &resource_filename )
{
    search_resource_into( storage, option_list, search_paths, resource_name, resource_filename );
}

std::vector<options_manager::id_and_option> options_manager::build_tilesets_list()
{
    std::vector<id_and_option> result;

    search_resource( TILESETS, result, { PATH_INFO::user_gfx(), PATH_INFO::gfxdir() },
                     "tileset",
                     PATH_INFO::tileset_conf() );

    // Default values
    if( result.empty() ) {
        result.emplace_back( "hoder", to_translation( "Hoder's" ) );
        result.emplace_back( "deon", to_translation( "Deon's" ) );
    }
    return result;
}

std::vector<options_manager::id_and_option> options_manager::build_soundpacks_list()
{
    return legacy_build_soundpacks_list();
}

#if defined(__ANDROID__)
bool android_get_default_setting( const char *settings_name, bool default_value )
{
    JNIEnv *env = ( JNIEnv * )GetAndroidJNIEnv();
    jobject activity = ( jobject )GetAndroidActivity();
    jclass clazz( env->GetObjectClass( activity ) );
    jmethodID method_id = env->GetMethodID( clazz, "getDefaultSetting", "(Ljava/lang/String;Z)Z" );
    jstring settings_name_arg = env->NewStringUTF( settings_name );
    jboolean ans = env->CallBooleanMethod( activity, method_id, settings_name_arg, default_value );
    env->DeleteLocalRef( settings_name_arg );
    env->DeleteLocalRef( activity );
    env->DeleteLocalRef( clazz );
    return ans;
}

std::string android_get_default_string_setting( const char *settings_name,
        const char *default_value )
{
    JNIEnv *env = ( JNIEnv * )GetAndroidJNIEnv();
    jobject activity = ( jobject )GetAndroidActivity();
    jclass clazz( env->GetObjectClass( activity ) );
    jmethodID method_id = env->GetMethodID( clazz, "getDefaultStringSetting",
                                            "(Ljava/lang/String;Ljava/lang/String;)Ljava/lang/String;" );
    jstring settings_name_arg = env->NewStringUTF( settings_name );
    jstring default_value_arg = env->NewStringUTF( default_value );
    jstring result = static_cast<jstring>( env->CallObjectMethod(
            activity, method_id, settings_name_arg, default_value_arg ) );
    const char *result_chars = result != nullptr ? env->GetStringUTFChars( result, nullptr ) : nullptr;
    std::string ans = result_chars != nullptr ? result_chars : default_value;
    if( result_chars != nullptr ) {
        env->ReleaseStringUTFChars( result, result_chars );
    }
    if( result != nullptr ) {
        env->DeleteLocalRef( result );
    }
    env->DeleteLocalRef( default_value_arg );
    env->DeleteLocalRef( settings_name_arg );
    env->DeleteLocalRef( activity );
    env->DeleteLocalRef( clazz );
    return ans;
}

void android_apply_system_ui_mode()
{
    JNIEnv *env = ( JNIEnv * )GetAndroidJNIEnv();
    jobject activity = ( jobject )GetAndroidActivity();
    jclass clazz( env->GetObjectClass( activity ) );
    jmethodID method_id = env->GetMethodID( clazz, "setSystemUiMode",
                                            "(Ljava/lang/String;)V" );
    jstring mode_arg = env->NewStringUTF(
                           ::get_option<std::string>( "ANDROID_SYSTEM_UI_MODE" ).c_str() );
    env->CallVoidMethod( activity, method_id, mode_arg );
    env->DeleteLocalRef( mode_arg );
    env->DeleteLocalRef( activity );
    env->DeleteLocalRef( clazz );
}

void android_apply_storage_location()
{
    JNIEnv *env = ( JNIEnv * )GetAndroidJNIEnv();
    jobject activity = ( jobject )GetAndroidActivity();
    jclass clazz( env->GetObjectClass( activity ) );
    jmethodID method_id = env->GetMethodID( clazz, "setStorageLocation",
                                            "(Ljava/lang/String;)V" );
    jstring location_arg = env->NewStringUTF(
                               ::get_option<std::string>( "ANDROID_STORAGE_LOCATION" ).c_str() );
    env->CallVoidMethod( activity, method_id, location_arg );
    env->DeleteLocalRef( location_arg );
    env->DeleteLocalRef( activity );
    env->DeleteLocalRef( clazz );
}

void android_sync_storage_location_from_prefs( options_manager &mgr )
{
    if( !mgr.has_option( "ANDROID_STORAGE_LOCATION" ) ) {
        return;
    }
    const std::string active_location =
        android_get_default_string_setting( "Android storage location", "app_data" );
    mgr.get_option( "ANDROID_STORAGE_LOCATION" ).setValue( active_location );
}
#endif

void options_manager::Page::removeRepeatedEmptyLines()
{
    const auto empty = [&]( const PageItem & it ) -> bool {
        return it.type == ItemType::BlankLine ||
        ( it.type == ItemType::Option && get_options().get_option( it.data ).is_hidden() );
    };

    while( !items_.empty() && empty( items_.front() ) ) {
        items_.erase( items_.begin() );
    }
    while( !items_.empty() && empty( items_.back() ) ) {
        items_.erase( items_.end() - 1 );
    }
    if( items_.size() < 2 ) {
        return;
    }
    for( auto iter = std::next( items_.begin() ); iter != items_.end(); ) {
        if( empty( *std::prev( iter ) ) && empty( *iter ) ) {
            iter = items_.erase( iter );
        } else {
            ++iter;
        }
    }
}

namespace
{
void register_legacy_frontend_option_pages( options_manager &mgr )
{
#if defined(TILES) && defined(USE_SDL3) && ( defined(__linux__) || defined(_WIN32) ) && !defined(__ANDROID__)
    if( std::thread::hardware_concurrency() >= 4 ) {
        mgr.set_int_option_default( "VISION_PREPARATION_WORKERS", 4 );
        mgr.set_int_option_default( "RENDER_PREPARATION_WORKERS", 4 );
        mgr.set_int_option_default( "AI_REACHABILITY_WORKERS", 2 );
    }
#endif
    mgr.add_options_graphics();
    mgr.add_options_android();
}

void post_load_legacy_options( options_manager &mgr )
{
#if defined(SDL_SOUND)
    sync_sound_enabled_state( mgr.get_option<bool>( "SOUND_ENABLED" ) );
#endif
#if defined(__ANDROID__)
    android_apply_system_ui_mode();
    android_sync_storage_location_from_prefs( mgr );
#endif
#if !defined(SDL_SOUND) && !defined(__ANDROID__)
    ( void )mgr;
#endif
}

void on_cache_update_legacy_options( const options_manager &mgr )
{
#if defined(TILES)
    ccb::frame_clock::sync_from_options( mgr );
    const bool overlay_on = mgr.has_option( "PERF_OVERLAY" ) &&
                            mgr.get_option<bool>( "PERF_OVERLAY" );
    ccb::frame_profiler::profiler().set_overlay_enabled( overlay_on );
#else
    ( void )mgr;
#endif
}

struct legacy_runtime_bridge_auto_registrar {
    legacy_runtime_bridge_auto_registrar() noexcept {
        ccb::legacy_frontends::menus::register_legacy_runtime_bridge();
    }
};
legacy_runtime_bridge_auto_registrar legacy_runtime_bridge_auto_registrar_instance;
} // namespace

void register_legacy_options_hooks( options_manager &mgr ) noexcept
{
    mgr.set_frontend_hooks( &legacy_build_soundpacks_list,
                            &register_legacy_frontend_option_pages,
                            &post_load_legacy_options,
                            &on_cache_update_legacy_options );
}
