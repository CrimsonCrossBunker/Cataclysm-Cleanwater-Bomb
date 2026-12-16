#include "domains/systems/path_info.h"

#include <cstdlib>
#include <filesystem>
#include <string>

#include "domains/systems/debug.h"
#include "domains/systems/debug_internal.h"
#include "domains/systems/enums.h"
#include "domains/systems/filesystem.h" // IWYU pragma: keep
#include "domains/game/init.h"
#include "domains/systems/options.h"
#include "domains/systems/rng.h"
#include "domains/systems/system_locale.h"
#include "domains/systems/translations.h"

#if defined(_WIN32)
    #include <windows.h>
#endif
#if defined(__ANDROID__)
    #include <jni.h>
    #include "sim/session/legacy_runtime_bridge.h" // for android_get_jni_env(), android_get_activity()
#endif

/**
 * Return a locale specific path, or if there is no path for the current
 * locale, return the default path.
 * @param path The local path is based on that value.
 * @param extension File name extension, is automatically added to the path
 * of the translated file. Can be empty, but must otherwise include the
 * initial '.', e.g. ".json"
 * @param fallback The path of the fallback filename.
 * It is used if no translated file can be found.
 */
static std::string find_translated_file( const std::string &path, const std::string &extension,
        const std::string &fallback );
static cata_path find_translated_file( const cata_path &base_path, const std::string &extension,
                                       const cata_path &fallback );

namespace ccb::internal::debug_split
{
struct PathInfoState {
    const std::string empty_path;
    std::string motd_value;
    std::string gfxdir_value;
    std::string config_dir_value;
    std::string user_dir_value;
    std::string datadir_value;
    std::string base_path_value;
    std::string savedir_value;
    std::string autopickup_value;
    std::string autonote_value;
    std::string keymap_value;
    std::string options_value;
    std::string memorialdir_value;
    std::string achievementdir_value;
    std::string langdir_value;
    cata_path autonote_path_value;
    cata_path autopickup_path_value;
    cata_path base_path_path_value;
    cata_path config_dir_path_value;
    cata_path datadir_path_value;
    cata_path gfxdir_path_value;
    cata_path keymap_path_value;
    cata_path langdir_path_value;
    cata_path memorialdir_path_value;
    cata_path achievementdir_path_value;
    cata_path motd_path_value;
    cata_path options_path_value;
    cata_path savedir_path_value;
    cata_path user_dir_path_value;
};
} // namespace ccb::internal::debug_split

namespace
{
ccb::internal::debug_split::PathInfoState &paths()
{
    auto &slot = ccb::internal::debug_split::process_state().path_info;
    if( !slot ) {
        slot = std::make_shared<ccb::internal::debug_split::PathInfoState>();
    }
    return *slot;
}
} // namespace

// Get the given env var, or abort the program if it is not set
#if !defined(__ANDROID__)
static const char *getenv_or_abort( const char *name )
{
    const char *result = getenv( name );
    if( !result ) {
        cata_fatal( "Required environment variable %s was not set", name );
    }
    return result;
}
#endif

void PATH_INFO::init_base_path( const std::string &path )
{
    auto &p = paths();
    p.base_path_value = as_norm_dir( path );
    p.base_path_path_value = cata_path{ cata_path::root_path::base, std::filesystem::path{} };
}

void PATH_INFO::init_user_dir( std::string dir )
{
#if defined(__ANDROID__)
    JNIEnv *env = static_cast<JNIEnv *>( ccb::sim::session::android_get_jni_env() );
    jobject activity = static_cast<jobject>( ccb::sim::session::android_get_activity() );
    jclass clazz = env->GetObjectClass( activity );
    jmethodID method_id = env->GetMethodID( clazz, "getUserDirectory",
                                            "()Ljava/lang/String;" );
    jstring jpath = static_cast<jstring>( env->CallObjectMethod( activity, method_id ) );
    const char *chars = env->GetStringUTFChars( jpath, nullptr );
    dir = chars;
    env->ReleaseStringUTFChars( jpath, chars );
    env->DeleteLocalRef( jpath );
    env->DeleteLocalRef( clazz );
    env->DeleteLocalRef( activity );
#else
    if( dir.empty() ) {
        const char *user_dir;
#if defined(_WIN32)
        user_dir = getenv_or_abort( "LOCALAPPDATA" );
        // On Windows userdir without dot
        dir = std::string( user_dir ) + "/cataclysm-dda/";
#elif defined(MACOSX)
        user_dir = getenv_or_abort( "HOME" );
        dir = std::string( user_dir ) + "/Library/Application Support/Cataclysm/";
#elif defined(USE_XDG_DIR)
        if( ( user_dir = getenv( "XDG_DATA_HOME" ) ) ) {
            dir = std::string( user_dir ) + "/cataclysm-dda/";
        } else {
            user_dir = getenv_or_abort( "HOME" );
            dir = std::string( user_dir ) + "/.local/share/cataclysm-dda/";
        }
#else
        user_dir = getenv_or_abort( "HOME" );
        dir = std::string( user_dir ) + "/.cataclysm-dda/";
#endif
    }
#endif

    auto &p = paths();
    p.user_dir_value = as_norm_dir( dir );
    p.user_dir_path_value = cata_path{ cata_path::root_path::user, std::filesystem::path{} };
}

void PATH_INFO::set_standard_filenames()
{
    auto &p = paths();
    // Special: data_dir and gfx_dir
    std::string prefix;
    cata_path prefix_path;

    // Data is always relative to itself. Also, the base path might not be writeable.
    p.datadir_path_value = cata_path{ cata_path::root_path::data, std::filesystem::path{} };

    if( !p.base_path_value.empty() ) {
#if defined(DATA_DIR_PREFIX)
        p.datadir_value = p.base_path_value + "share/cataclysm-dda/";
        prefix = p.datadir_value;
        prefix_path = p.datadir_path_value;
#else
        p.datadir_value = p.base_path_value + "data/";
        prefix = p.base_path_value;
        prefix_path = p.base_path_path_value;
#endif
    } else {
        p.datadir_value = "data/";
        // Base path is empty here but everything else is still relative to base, which is empty.
        prefix_path = p.base_path_path_value;
    }

    p.gfxdir_value = prefix + "gfx/";
    p.gfxdir_path_value = prefix_path / "gfx";
    p.langdir_value = prefix + "lang/mo/";
    p.langdir_path_value = prefix_path / "lang" / "mo";

    // Shared dirs

    // Shared files
    p.motd_value = p.datadir_value + "motd/" + "en.motd";

    p.savedir_value = p.user_dir_value + "save/";
    // Special: savedir is always relative to itself even if in the user dir location.
    p.savedir_path_value = cata_path{ cata_path::root_path::save, std::filesystem::path{} };
    p.memorialdir_value = p.user_dir_value + "memorial/";
    p.memorialdir_path_value = p.user_dir_path_value / "memorial";
    p.achievementdir_value = p.user_dir_value + "achievements/";
    p.achievementdir_path_value = p.user_dir_path_value / "achievements";

#if defined(USE_XDG_DIR)
    const char *user_dir;
    std::string dir;
    if( ( user_dir = getenv( "XDG_CONFIG_HOME" ) ) ) {
        dir = std::string( user_dir ) + "/cataclysm-dda/";
    } else {
        user_dir = getenv_or_abort( "HOME" );
        dir = std::string( user_dir ) + "/.config/cataclysm-dda/";
    }
    p.config_dir_value = dir;
    p.config_dir_path_value = cata_path{ cata_path::root_path::config, std::filesystem::path{} };
#else
    p.config_dir_value = p.user_dir_value + "config/";
    p.config_dir_path_value = p.user_dir_path_value / "config";
#endif
    p.options_value = p.config_dir_value + "options.json";
    p.options_path_value = p.config_dir_path_value / "options.json";
    p.keymap_value = p.config_dir_value + "keymap.txt";
    p.autopickup_value = p.config_dir_value + "auto_pickup.json";
    p.autopickup_path_value = p.config_dir_path_value / "auto_pickup.json";
    p.autonote_value = p.config_dir_value + "auto_note.json";
    p.autonote_path_value = p.config_dir_path_value / "auto_note.json";
}

std::string find_translated_file( const std::string &base_path, const std::string &extension,
                                  const std::string &fallback )
{
#if defined(LOCALIZE) && !defined(__CYGWIN__)
    const options_manager *const opts = DynamicDataLoader::get_instance().options();
    const std::string language_option = options_manager::get_option<std::string>( opts, "USE_LANG" );
    const std::string loc_name = language_option.empty() ?
                                 SystemLocale::Language( opts ).value_or( "" ) :
                                 language_option;
    if( !loc_name.empty() ) {
        std::string local_path = base_path + loc_name + extension;
        if( file_exist( local_path ) ) {
            return local_path;
        }
    }
#else
    ( void ) base_path;
    ( void ) extension;
#endif
    return fallback;
}

cata_path find_translated_file( const cata_path &base_path, const std::string &extension,
                                const cata_path &fallback )
{
#if defined(LOCALIZE) && !defined(__CYGWIN__)
    const options_manager *const opts = DynamicDataLoader::get_instance().options();
    const std::string language_option = options_manager::get_option<std::string>( opts, "USE_LANG" );
    const std::string loc_name = language_option.empty() ?
                                 SystemLocale::Language( opts ).value_or( "" ) :
                                 language_option;
    if( !loc_name.empty() ) {
        cata_path local_path = base_path / ( loc_name + extension );
        if( file_exist( local_path ) ) {
            return local_path;
        }
    }
#else
    ( void )base_path;
    ( void )extension;
#endif
    return fallback;
}

cata_path PATH_INFO::autopickup()
{
    return paths().autopickup_path_value;
}
cata_path PATH_INFO::autonote()
{
    return paths().autonote_path_value;
}
cata_path PATH_INFO::base_colors()
{
    return paths().config_dir_path_value / "base_colors.json";
}
cata_path PATH_INFO::base_path()
{
    return paths().base_path_path_value;
}
std::string PATH_INFO::cache_dir()
{
    return paths().datadir_value + "cache/";
}
cata_path PATH_INFO::colors()
{
    return paths().datadir_path_value / "raw" / "colors.json";
}
cata_path PATH_INFO::color_templates()
{
    return paths().datadir_path_value / "raw" / "color_templates";
}
cata_path PATH_INFO::color_themes()
{
    return paths().datadir_path_value / "raw" / "color_themes";
}
std::string PATH_INFO::config_dir()
{
    return paths().config_dir_value;
}
cata_path PATH_INFO::config_dir_path()
{
    return paths().config_dir_path_value;
}
cata_path PATH_INFO::custom_colors()
{
    return paths().config_dir_path_value / "custom_colors.json";
}
std::string PATH_INFO::datadir()
{
    return paths().datadir_value;
}
cata_path PATH_INFO::datadir_path()
{
    return paths().datadir_path_value;
}
cata_path PATH_INFO::debug()
{
    return paths().config_dir_path_value / "debug.log";
}
cata_path PATH_INFO::defaultsounddir()
{
    return paths().datadir_path_value / "sound";
}
std::string PATH_INFO::defaulttilejson()
{
    return "tile_config.json";
}
std::string PATH_INFO::defaultlayeringjson()
{
    return "layering.json";
}
std::string PATH_INFO::defaulttilepng()
{
    return "tinytile.png";
}
cata_path PATH_INFO::fontdata()
{
    return paths().config_dir_path_value / "fonts.json";
}
std::string PATH_INFO::fontdir()
{
    return paths().datadir_value + "font/";
}
std::string PATH_INFO::user_font()
{
    return paths().user_dir_value + "font/";
}
cata_path PATH_INFO::graveyarddir_path()
{
    return paths().user_dir_path_value / "graveyard";
}
cata_path PATH_INFO::keybindings()
{
    return paths().datadir_path_value / "raw" / "keybindings.json";
}
cata_path PATH_INFO::keybindings_vehicle()
{
    return paths().datadir_path_value / "raw" / "keybindings" / "vehicle.json";
}
std::string PATH_INFO::keymap()
{
    return paths().keymap_value;
}
cata_path PATH_INFO::lastworld()
{
    return paths().config_dir_path_value / "lastworld.json";
}
cata_path PATH_INFO::legacy_fontdata()
{
    return paths().datadir_path_value / "fontdata.json";
}
std::string PATH_INFO::memorialdir()
{
    return paths().memorialdir_value;
}
std::string PATH_INFO::achievementdir()
{
    return paths().achievementdir_value;
}
cata_path PATH_INFO::memorialdir_path()
{
    return paths().memorialdir_path_value;
}
cata_path PATH_INFO::achievementdir_path()
{
    return paths().achievementdir_path_value;
}
cata_path PATH_INFO::jsondir()
{
    return paths().datadir_path_value / "core";
}
cata_path PATH_INFO::compression_folder_path()
{
    return paths().datadir_path_value / "raw" / "compression";
}
cata_path PATH_INFO::moddir()
{
    return paths().datadir_path_value / "mods";
}
cata_path PATH_INFO::options()
{
    return paths().options_path_value;
}
cata_path PATH_INFO::panel_options()
{
    return paths().config_dir_path_value / "panel_options.json";
}
cata_path PATH_INFO::pocket_presets()
{
    return paths().config_dir_path_value / "pocket_presets.json";
}
cata_path PATH_INFO::safemode()
{
    return paths().config_dir_path_value / "safemode.json";
}
std::string PATH_INFO::savedir()
{
    return paths().savedir_value;
}
cata_path PATH_INFO::savedir_path()
{
    return paths().savedir_path_value;
}
std::string PATH_INFO::sokoban()
{
    return paths().datadir_value + "raw/" + "sokoban.txt";
}
std::string PATH_INFO::templatedir()
{
    return paths().user_dir_value + "templates/";
}
cata_path PATH_INFO::templatedir_path()
{
    return paths().user_dir_path_value / "templates";
}
std::string PATH_INFO::user_dir()
{
    return paths().user_dir_value;
}
cata_path PATH_INFO::user_dir_path()
{
    return paths().user_dir_path_value;
}
cata_path PATH_INFO::user_gfx()
{
    return paths().user_dir_path_value / "gfx";
}
cata_path PATH_INFO::user_keybindings()
{
    return paths().config_dir_path_value / "keybindings.json";
}
std::string PATH_INFO::user_moddir()
{
    return paths().user_dir_value + "mods/";
}
cata_path PATH_INFO::user_moddir_path()
{
    return paths().user_dir_path_value / "mods";
}
cata_path PATH_INFO::user_sound()
{
    return paths().user_dir_path_value / "sound";
}
std::string PATH_INFO::worldoptions()
{
    return "worldoptions.json";
}
std::string PATH_INFO::external_options()
{
    return "external_options.json";
}
std::string PATH_INFO::world_timestamp()
{
    return "world_timestamp.json";
}
std::string PATH_INFO::crash()
{
    return paths().config_dir_value + "crash.log";
}
std::string PATH_INFO::tileset_conf()
{
    return "tileset.txt";
}
cata_path PATH_INFO::mods_dev_default()
{
    return paths().datadir_path_value / "mods" / "default.json";
}
cata_path PATH_INFO::mods_user_default()
{
    return paths().config_dir_path_value / "user-default-mods.json";
}
std::string PATH_INFO::soundpack_conf()
{
    return "soundpack.txt";
}
cata_path PATH_INFO::gfxdir()
{
    return paths().gfxdir_path_value;
}
std::string PATH_INFO::langdir()
{
    return paths().langdir_value;
}
cata_path PATH_INFO::langdir_path()
{
    return paths().langdir_path_value;
}
std::string PATH_INFO::lang_file()
{
    return "cataclysm-dda.mo";
}
cata_path PATH_INFO::data_sound()
{
    return paths().datadir_path_value / "sound";
}

std::string PATH_INFO::credits()
{
    const std::string &datadir = paths().datadir_value;
    return find_translated_file( datadir + "credits/", ".credits",
                                 datadir + "credits/" + "en.credits" );
}

std::string PATH_INFO::motd()
{
    const auto &p = paths();
    return find_translated_file( p.datadir_value + "motd/", ".motd", p.motd_value );
}

std::string PATH_INFO::title( const holiday current_holiday )
{
    // Menu redraws and loading screens must not perturb simulation choices.
    const options_manager *const opts = DynamicDataLoader::get_instance().options();
    const bool alternate = options_manager::get_option<bool>( opts, "ENABLE_ASCII_TITLE" ) &&
                           rng_visual( 0, 99 ) < options_manager::get_option<int>( opts, "ALT_TITLE" );
    return title( current_holiday, alternate );
}

std::string PATH_INFO::title( const holiday current_holiday, const bool alternate )
{
    const std::string &datadir = paths().datadir_value;
    std::string theme_basepath = datadir + "title/";
    std::string theme_extension = ".title";
    std::string theme_fallback = theme_basepath + "en.title";

    const options_manager *const opts = DynamicDataLoader::get_instance().options();
    if( !options_manager::get_option<bool>( opts, "ENABLE_ASCII_TITLE" ) ) {
        return _( "Cataclysm: Cleanwater Bomb" );
    }

    if( alternate ) {
        theme_extension = ".alt1";
        theme_fallback = datadir + "title/" + "en.alt1";
    }

    if( !options_manager::get_option<bool>( opts, "SEASONAL_TITLE" ) ) {
        return find_translated_file( theme_basepath, theme_extension, theme_fallback );
    }

    switch( current_holiday ) {
        case holiday::new_year:
            theme_extension = ".new_year";
            theme_fallback = datadir + "title/" + "en.new_year";
            break;
        case holiday::easter:
            theme_extension = ".easter";
            theme_fallback = datadir + "title/" + "en.easter";
            break;
        case holiday::independence_day:
            theme_extension = ".independence_day";
            theme_fallback = datadir + "title/" + "en.independence_day";
            break;
        case holiday::halloween:
            theme_extension = ".halloween";
            theme_fallback = datadir + "title/" + "en.halloween";
            break;
        case holiday::thanksgiving:
            theme_extension = ".thanksgiving";
            theme_fallback = datadir + "title/" + "en.thanksgiving";
            break;
        case holiday::christmas:
            theme_extension = ".christmas";
            theme_fallback = datadir + "title/" + "en.christmas";
            break;
        case holiday::none:
        case holiday::num_holiday:
        default:
            break;
    }
    return find_translated_file( theme_basepath, theme_extension, theme_fallback );
}

cata_path PATH_INFO::names()
{
    const cata_path &datadir_path = paths().datadir_path_value;
    return find_translated_file( datadir_path / "names", ".json",
                                 datadir_path / "names" / "en.json" );
}

void PATH_INFO::set_datadir( const std::string &datadir )
{
    auto &p = paths();
    p.datadir_value = as_norm_dir( datadir );
    p.datadir_path_value = cata_path{ cata_path::root_path::data, std::filesystem::path{} };
    // Shared dirs
    p.gfxdir_value = p.datadir_value + "gfx/";
    p.gfxdir_path_value = p.datadir_path_value / "gfx";

    // Shared files
    p.motd_value = p.datadir_value + "motd/" + "en.motd";
    p.motd_path_value = p.datadir_path_value / "motd" / "en.motd";
}

void PATH_INFO::set_config_dir( const std::string &config_dir )
{
    auto &p = paths();
    p.config_dir_value = as_norm_dir( config_dir );
    p.config_dir_path_value = cata_path{ cata_path::root_path::config, std::filesystem::path{} };
    p.options_value = p.config_dir_value + "options.json";
    p.options_path_value = p.config_dir_path_value / "options.json";
    p.keymap_value = p.config_dir_value + "keymap.txt";
    p.keymap_path_value = p.config_dir_path_value / "keymap.txt";
    p.autopickup_value = p.config_dir_value + "auto_pickup.json";
    p.autopickup_path_value = p.config_dir_path_value / "auto_pickup.json";
    p.autonote_value = p.config_dir_value + "auto_note.json";
    p.autonote_path_value = p.config_dir_path_value / "auto_note.json";
}

void PATH_INFO::set_savedir( const std::string &savedir )
{
    auto &p = paths();
    p.savedir_value = as_norm_dir( savedir );
    p.savedir_path_value = cata_path{ cata_path::root_path::save, std::filesystem::path{} };
}

void PATH_INFO::set_memorialdir( const std::string &memorialdir )
{
    auto &p = paths();
    p.memorialdir_value = as_norm_dir( memorialdir );
    p.memorialdir_path_value = cata_path{ cata_path::root_path::memorial, std::filesystem::path{} };
}

void PATH_INFO::set_options( const std::string &options )
{
    auto &p = paths();
    p.options_value = options;
    p.options_path_value = cata_path{ cata_path::root_path::unknown, p.options_value };
}

void PATH_INFO::set_keymap( const std::string &keymap )
{
    paths().keymap_value = keymap;
}

void PATH_INFO::set_autopickup( const std::string &autopickup )
{
    auto &p = paths();
    p.autopickup_value = autopickup;
    p.autopickup_path_value = cata_path{ cata_path::root_path::unknown, p.autopickup_value };
}

void PATH_INFO::set_motd( const std::string &motd )
{
    paths().motd_value = motd;
}

std::filesystem::path cata_path::get_logical_root_path() const
{
    const auto &p = paths();
    const std::string &path_value = ( [&p]( cata_path::root_path root ) -> const std::string& {
        switch( root )
        {
            case cata_path::root_path::base:
                return p.base_path_value;
            case cata_path::root_path::config:
                return p.config_dir_value;
            case cata_path::root_path::data:
                return p.datadir_value;
            case cata_path::root_path::memorial:
                return p.memorialdir_value;
            case cata_path::root_path::save:
                return p.savedir_value;
            case cata_path::root_path::user:
                return p.user_dir_value;
            case cata_path::root_path::unknown:
            default:
                return p.empty_path;
        }
    } )( logical_root_ );
    return std::filesystem::u8path( path_value );
}
