#include <string>
#include "sim/session/viewport_presentation_port.h"

#include "domains/systems/debug.h"
#include "domains/systems/get_version.h"
#include "domains/systems/path_info.h"
#include "domains/systems/text_snippets.h"
#include "domains/systems/translations.h"
#if defined(LOCALIZE)
    #include "domains/systems/filesystem.h"
    #include "domains/systems/translation_manager.h"
#endif

int detail::get_current_language_version()
{
#if defined(LOCALIZE)
    return TranslationManager::GetInstance().GetLanguageVersion();
#else
    return INVALID_LANGUAGE_VERSION + 1;
#endif
}

#if defined(LOCALIZE)
#include "sim/prompts/gameplay_prompt_port.h"
#include "domains/game/init.h"
#include "domains/systems/options.h"
#include "domains/systems/system_locale.h"
#include "domains/systems/translation_gendered.h"

std::string select_language( const options_manager &opts )
{
    auto languages = opts.get_option( "USE_LANG" ).getItems();

    languages.erase( std::remove_if( languages.begin(),
                                     languages.end(), []( const options_manager::id_and_option & lang ) {
        return lang.first.empty() || lang.second.empty();
    } ), languages.end() );

    if( languages.empty() ) {
        return {};
    }

    ccb::sim::prompts::PromptMenuConfig cfg;
    cfg.allow_cancel = false;
    cfg.text = _( "Select your language" );
    std::vector<ccb::sim::prompts::PromptMenuOption> menu_opts;
    menu_opts.reserve( languages.size() );
    for( size_t i = 0; i < languages.size(); i++ ) {
        menu_opts.push_back( { static_cast<int>( i ), languages[i].first,
                               languages[i].second.translated(), true, -1 } );
    }
    const int ret = ccb::sim::prompts::choose_gameplay_menu(
                        "translations::select_language", cfg, menu_opts );
    if( ret < 0 || static_cast<size_t>( ret ) >= languages.size() ) {
        return languages.front().first;
    }

    return languages[ret].first;
}
#endif // LOCALIZE

std::string locale_dir()
{
    std::string loc_dir = PATH_INFO::langdir();
#if defined(LOCALIZE)

#if (defined(__DragonFly__) || defined(__FreeBSD__) || defined(__NetBSD__) || defined(__OpenBSD__)) && !defined(CATA_IS_ON_BSD)
#define CATA_IS_ON_BSD
#endif

#if !defined(__ANDROID__) && ((defined(__linux__) || defined(CATA_IS_ON_BSD) || (defined(MACOSX) && !defined(TILES))))
    if( !PATH_INFO::base_path().get_logical_root_path().empty() ) {
        const std::string installed_loc_dir =
            ( PATH_INFO::base_path() / "share" / "locale" ).generic_u8string();
        if( dir_exist( installed_loc_dir ) ) {
            loc_dir = installed_loc_dir;
        } else {
            loc_dir = PATH_INFO::langdir();
        }
    } else {
        loc_dir = PATH_INFO::langdir();
    }
#endif
#endif // LOCALIZE
    return loc_dir;
}

void set_language_from_options()
{
#if defined(LOCALIZE)
    const options_manager *const opts = DynamicDataLoader::get_instance().options();
    const std::string system_lang = SystemLocale::Language( opts ).value_or( "en" );
    const std::string configured_lang = opts != nullptr ?
                                        opts->get_option( "USE_LANG" ).value_as<std::string>() :
                                        std::string();
    const std::string lang_opt = configured_lang.empty() ? system_lang : configured_lang;
    set_language( lang_opt );
#else
    set_language( "en" );
#endif
}

void set_language( const std::string &lang )
{
#if defined(LOCALIZE)
    DebugLog( D_INFO, D_MAIN ) << "Setting language to: '" << lang << '\'';
    TranslationManager::GetInstance().SetLanguage( lang );
#if defined(_WIN32)
    // Use the ANSI code page 1252 to work around some language output bugs. (#8665)
    if( setlocale( LC_ALL, ".1252" ) == nullptr ) {
        DebugLog( D_WARNING, D_MAIN ) << "Error while setlocale(LC_ALL, '.1252').";
    }
#endif

    reset_sanity_check_genders();

    // increment version to invalidate translation cache
    TranslationManager::GetInstance().BumpLanguageVersion();

#else
    // Silence unused var warning
    ( void ) lang;
#endif // LOCALIZE

    // Names depend on the language settings. They are loaded from different files
    // based on the currently used language. If that changes, we have to reload the
    // names.
    SNIPPET.reload_names( PATH_INFO::names() );

    ccb::sim::session::set_window_title( string_format( _( "Cataclysm: Cleanwater Bomb - %s" ),
            getVersionString() ) );
}
