#include "domains/systems/options.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <ios>
#include <iterator>
#include <locale>
#include <optional>
#include <set>
#include <sstream>
#include <string>
#include <type_traits>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

#include "domains/systems/cata_utility.h"
#include "domains/systems/debug.h"
#include "domains/systems/flexbuffer_json.h"
#include "domains/systems/generic_factory.h"
#include "domains/systems/lang_stats.h"
#include "sim/scripting/domain_content_registries.h"
#include "domains/map/mapsharing.h"
#include "domains/systems/output_text.h"
#include "domains/systems/ret_val.h"
#include "domains/systems/string_formatter.h"
#include "domains/systems/translation.h"
#include "domains/systems/translations.h"
#include "domains/systems/try_parse_integer.h"

options_manager::options_manager()
{
    pages_.emplace_back( "general", to_translation( "General" ) );
    pages_.emplace_back( "interface", to_translation( "Interface" ) );
    pages_.emplace_back( "graphics", to_translation( "Graphics" ) );
    pages_.emplace_back( "performance", to_translation( "Performance" ) );
    // when sharing maps only admin is allowed to change these.
    if( !MAP_SHARING::isCompetitive() || MAP_SHARING::isAdmin() ) {
        pages_.emplace_back( "world_default", to_translation( "World Defaults" ) );
        pages_.emplace_back( "debug", to_translation( "Debug" ) );
    }

#if defined(__ANDROID__)
    pages_.emplace_back( "android", to_translation( "Android" ) );
#endif

    enable_json( "DEFAULT_REGION" );
}

static const std::string blank_value( 1, 001 ); // because "" might be valid

void options_manager::enable_json( const std::string &lvar )
{
    post_json_verify[ lvar ] = blank_value;
}

void options_manager::add_retry( const std::string &lvar, const std::string &lval )
{
    std::map<std::string, std::string>::const_iterator it = post_json_verify.find( lvar );
    if( it != post_json_verify.end() && it->second == blank_value ) {
        post_json_verify[ lvar ] = lval;
    }
}

void options_manager::add_value( const std::string &lvar, const std::string &lval,
                                 const translation &lvalname )
{
    std::map<std::string, std::string>::const_iterator it = post_json_verify.find( lvar );
    if( it != post_json_verify.end() ) {
        auto ot = options.find( lvar );
        if( ot != options.end() && ot->second.sType == "string_select" ) {
            for( auto &vItem : ot->second.vItems ) {
                if( vItem.first == lval ) {
                    return;
                }
            }
            ot->second.vItems.emplace_back( lval, lvalname );
            if( it->second == lval ) {
                options[ lvar ].setValue( lval );
            }
        }
    }
}

options_manager::cOpt::cOpt()
{
    sType = "VOID";
    eType = CVT_VOID;
    hide = COPT_NO_HIDE;
}

bool options_manager::cOpt::is_hidden() const
{
    switch( hide ) {
        case COPT_NO_HIDE: // NOLINT(bugprone-branch-clone)
            return false;

        case COPT_SDL_HIDE:
#if defined(TILES)
            return true;
#else
            return false;
#endif

        case COPT_CURSES_HIDE: // NOLINT(bugprone-branch-clone)
#if !defined(TILES) // If not defined, it's the curses interface.
            return true;
#else
            return false;
#endif

        case COPT_POSIX_CURSES_HIDE:
            // Check if we on windows and using wincurses.
#if defined(TILES) || defined(_WIN32)
            return false;
#else
            return true;
#endif

        case COPT_NO_SOUND_HIDE:
#if !defined(SDL_SOUND) // If not defined, we have no sound support.
            return true;
#else
            return false;
#endif

        case COPT_ALWAYS_HIDE:
            return true;
    }
    // Make compiler happy, this is unreachable.
    return false;
}

bool options_manager::cOpt::is_visible() const
{
    return !is_hidden() && ( !hide_when_prerequisite_unmet || checkPrerequisite() );
}

std::string options_manager::cOpt::getName() const
{
    return sName;
}

std::string options_manager::cOpt::getPage() const
{
    return sPage;
}

std::string options_manager::cOpt::getMenuText() const
{
    return sMenuText.translated();
}

std::string options_manager::cOpt::getTooltip() const
{
    return sTooltip.translated();
}

std::string options_manager::cOpt::getType() const
{
    return sType;
}

bool options_manager::cOpt::operator==( const cOpt &rhs ) const
{
    if( sType != rhs.sType ) {
        return false;
    } else if( sType == "string_select" || sType == "string_input" ) {
        return sSet == rhs.sSet;
    } else if( sType == "bool" ) {
        return bSet == rhs.bSet;
    } else if( sType == "int" || sType == "int_map" ) {
        return iSet == rhs.iSet;
    } else if( sType == "float" ) {
        return fSet == rhs.fSet;
    } else if( sType == "VOID" ) {
        return true;
    } else {
        debugmsg( "unknown option type %s", sType );
        return false;
    }
}

std::string options_manager::cOpt::getValue( bool classis_locale ) const
{
    if( sType == "string_select" || sType == "string_input" ) {
        return sSet;

    } else if( sType == "bool" ) {
        return bSet ? "true" : "false";

    } else if( sType == "int" || sType == "int_map" ) {
        return string_format( format, iSet );

    } else if( sType == "float" ) {
        std::ostringstream ssTemp;
        ssTemp.imbue( classis_locale ? std::locale::classic() : std::locale() );
        ssTemp.precision( 2 );
        ssTemp.setf( std::ios::fixed, std::ios::floatfield );
        ssTemp << fSet;
        return ssTemp.str();
    }

    return "";
}

template<typename T>
std::optional<T> options_manager::cOpt::_convert() const
{
    if constexpr( std::is_same_v<T, std::string> ) {
        return getValue( true );
    } else {
        if( eType == CVT_BOOL ) {
            return static_cast<T>( bSet );
        } else if( eType == CVT_FLOAT ) {
            return static_cast<T>( fSet );
        } else if( eType == CVT_INT ) {
            return static_cast<T>( iSet );
        }
    }
    return std::nullopt;
}

template<>
std::string options_manager::cOpt::value_as<std::string>( bool convert ) const
{
    if( std::optional<std::string> ret = _convert<std::string>(); convert && ret ) {
        return *ret;
    }
    if( eType != CVT_STRING ) {
        debugmsg( "%s tried to get string value from option of type %s", sName, sType );
    }
    return sSet;
}

template<>
bool options_manager::cOpt::value_as<bool>( bool convert ) const
{
    if( std::optional<bool> ret = _convert<bool>(); convert && ret ) {
        return *ret;
    }
    if( eType != CVT_BOOL ) {
        debugmsg( "%s tried to get boolean value from option of type %s", sName, sType );
    }
    return bSet;
}

template<>
float options_manager::cOpt::value_as<float>( bool convert ) const
{
    if( std::optional<float> ret = _convert<float>(); convert && ret ) {
        return *ret;
    }
    if( eType != CVT_FLOAT ) {
        debugmsg( "%s tried to get float value from option of type %s", sName, sType );
    }
    return fSet;
}

template<>
int options_manager::cOpt::value_as<int>( bool convert ) const
{
    if( std::optional<int> ret = _convert<int>(); convert && ret ) {
        return *ret;
    }
    if( eType != CVT_INT ) {
        debugmsg( "%s tried to get integer value from option of type %s", sName, sType );
    }
    return iSet;
}

std::string options_manager::cOpt::getValueName() const
{
    if( sType == "string_select" ) {
        const auto iter = std::find_if( vItems.begin(),
        vItems.end(), [&]( const id_and_option & e ) {
            return e.first == sSet;
        } );
        if( iter != vItems.end() ) {
            return iter->second.translated();
        }

    } else if( sType == "bool" ) {
        return bSet ? _( "True" ) : _( "False" );

    } else if( sType == "int_map" ) {
        const std::optional<int_and_option> opt = findInt( iSet );
        if( opt ) {
            if( verbose ) {
                return string_format( _( "%d: %s" ), iSet, opt->second );
            } else {
                return opt->second.translated();
            }
        }
    }

    return getValue();
}

std::string options_manager::cOpt::getDefaultText( const bool bTranslated ) const
{
    if( sType == "string_select" ) {
        const auto iter = std::find_if( vItems.begin(), vItems.end(),
        [this]( const id_and_option & elem ) {
            return elem.first == sDefault;
        } );
        const std::string defaultName = iter == vItems.end() ? std::string() :
                                        bTranslated ? iter->second.translated() : iter->first;
        const std::string &sItems = enumerate_as_string( vItems.begin(), vItems.end(),
        [bTranslated]( const id_and_option & elem ) {
            return bTranslated ? elem.second.translated() : elem.first;
        }, enumeration_conjunction::none );
        return string_format( _( "Default: %s - Values: %s" ), defaultName, sItems );

    } else if( sType == "string_input" ) {
        return string_format( _( "Default: %s" ), sDefault );

    } else if( sType == "bool" ) {
        return bDefault ? _( "Default: True" ) : _( "Default: False" );

    } else if( sType == "int" ) {
        return string_format( _( "Default: %d - Min: %d, Max: %d" ), iDefault, iMin, iMax );

    } else if( sType == "int_map" ) {
        const std::optional<int_and_option> opt = findInt( iDefault );
        if( opt ) {
            if( verbose ) {
                return string_format( _( "Default: %d: %s" ), iDefault, opt->second );
            } else {
                return string_format( _( "Default: %s" ), opt->second );
            }
        }

    } else if( sType == "float" ) {
        return string_format( _( "Default: %.2f - Min: %.2f, Max: %.2f" ), fDefault, fMin, fMax );
    }

    return "";
}

int options_manager::cOpt::getItemPos( const std::string &sSearch ) const
{
    if( sType == "string_select" ) {
        for( size_t i = 0; i < vItems.size(); i++ ) {
            if( vItems[i].first == sSearch ) {
                return i;
            }
        }
    }

    return -1;
}

std::vector<options_manager::id_and_option> options_manager::cOpt::getItems() const
{
    return vItems;
}

int options_manager::cOpt::getIntPos( const int iSearch ) const
{
    if( sType == "int_map" ) {
        for( size_t i = 0; i < mIntValues.size(); i++ ) {
            if( mIntValues[i].first == iSearch ) {
                return i;
            }
        }
    }

    return -1;
}

std::optional<options_manager::int_and_option> options_manager::cOpt::findInt(
    const int iSearch ) const
{
    int i = static_cast<int>( getIntPos( iSearch ) );
    if( i == -1 ) {
        return std::nullopt;
    }
    return mIntValues[i];
}

int options_manager::cOpt::getMaxLength() const
{
    if( sType == "string_input" ) {
        return iMaxLength;
    }

    return 0;
}

std::unordered_set<std::string> options_manager::get_langs_with_translation_files()
{
#if defined(LOCALIZE)
    std::unordered_set<std::string> lang_list;
    const auto add_langs_from = [&lang_list]( const std::string & start_str ) {
        if( start_str.empty() || !dir_exist( start_str ) ) {
            return;
        }
        std::vector<std::string> lang_dirs =
            get_directories_with( PATH_INFO::lang_file(), start_str, true );
        for( const std::string &dir : lang_dirs ) {
            const std::size_t end = dir.rfind( "/LC_MESSAGES" );
            if( end == std::string::npos ) {
                continue;
            }
            const std::size_t sep = dir.rfind( '/', end - 1 );
            if( sep == std::string::npos ) {
                continue;
            }
            lang_list.emplace( dir.substr( sep + 1, end - sep - 1 ) );
        }
    };

    add_langs_from( locale_dir() );
    add_langs_from( PATH_INFO::langdir() );
    return lang_list;
#else // !LOCALIZE
    return std::unordered_set<std::string>();
#endif // LOCALIZE
}

std::vector<options_manager::id_and_option> options_manager::get_lang_options()
{
    std::vector<id_and_option> lang_options = {
        { "", to_translation( "System language" ) },
    };

    constexpr std::array<std::pair<const char *, const char *>, 26> language_names = {{
            // Note: language names are in their own language and are *not* translated at all.
            // Note: Somewhere in Github PR was better link to msdn.microsoft.com with language names.
            // http://en.wikipedia.org/wiki/List_of_language_names
            { "en", R"(English)" },
            { "ar", R"(العربية)" },
            { "cs", R"(Český Jazyk)" },
            { "da", R"(Dansk)" },
            { "de", R"(Deutsch)" },
            { "el", R"(Ελληνικά)" },
            { "es_AR", R"(Español (Argentina))" },
            { "es_ES", R"(Español (España))" },
            { "fr", R"(Français)" },
            { "hu", R"(Magyar)" },
            { "id", R"(Bahasa Indonesia)" },
            { "is", R"(Íslenska)" },
            { "it_IT", R"(Italiano)" },
            { "ja", R"(日本語)" },
            { "ko", R"(한국어)" },
            { "nb", R"(Norsk)" },
            { "nl", R"(Nederlands)" },
            { "pl", R"(Polski)" },
            { "pt", R"(Português (Portugal))" },
            { "pt_BR", R"(Português (Brasil))" },
            { "ru", R"(Русский)" },
            { "sr", R"(Српски)" },
            { "tr", R"(Türkçe)" },
            { "uk_UA", R"(Українська)" },
            { "zh_CN", R"(中文 (中国))" },
            { "zh_TW", R"(中文 (台灣))" },
        }
    };

    for( const auto& [lang_id, lang_name] : language_names ) {
        std::string name = lang_name;
        if( const lang_stats *stats = lang_stats_for( lang_id ) ) {
            name += string_format( _( " <color_dark_gray>(%.1f%%)</color>" ),
                                   stats->percent_translated() );
        }
        lang_options.emplace_back( lang_id, no_translation( name ) );
    }

    std::unordered_set<std::string> lang_list = get_langs_with_translation_files();

    std::vector<id_and_option> options;

    lang_list.insert( "" ); // for System language option
    lang_list.insert( "en" ); // for English option

    std::copy_if( lang_options.begin(), lang_options.end(), std::back_inserter( options ),
    [&lang_list]( const options_manager::id_and_option & pair ) {
        return lang_list.count( pair.first );
    } );
    return options;
}

bool options_manager::has_option( const std::string &name ) const
{
    return options.count( name );
}

options_manager::cOpt &options_manager::get_option( const std::string &name )
{
    std::unordered_map<std::string, cOpt>::iterator opt = options.find( name );
    if( opt == options.end() ) {
        debugmsg( "requested non-existing option %s", name );
        fallback_null_option_ = cOpt();
        return fallback_null_option_;
    }
    if( !world_options.has_value() ) {
        // Global options contains the default for new worlds, which is good enough here.
        return opt->second;
    }
    std::unordered_map<std::string, cOpt>::iterator wopt = ( *world_options )->find( name );
    if( wopt == ( *world_options )->end() ) {
        if( opt->second.getPage() != "world_default" ) {
            // Requested a non-world option, deliver it.
            return opt->second;
        }
        // May be a new option and an old world - import default from global options.
        cOpt &new_world_option = ( **world_options )[name];
        new_world_option = opt->second;
        new_world_option.owner_ = this;
        return new_world_option;
    }
    return wopt->second;
}

options_manager::options_container options_manager::get_raw_options()
{
    return options;
}

options_manager::options_container options_manager::get_world_defaults() const
{
    std::unordered_map<std::string, cOpt> result;
    for( const auto &elem : options ) {
        if( elem.second.getPage() == "world_default" ) {
            result.insert( elem );
        }
    }
    return result;
}

void options_manager::set_world_options( options_container *options )
{
    if( options == nullptr ) {
        world_options.reset();
    } else {
        world_options = options;
    }
}

const options_manager::options_container *options_manager::get_world_options() const
{
    return world_options.value_or( nullptr );
}

namespace
{

generic_factory<option_slider> option_slider_factory( "option slider" );

} // namespace

generic_factory<option_slider> &ccb::domains::registries::option_slider_registry()
{
    return option_slider_factory;
}

option_slider ccb::domains::registries::make_option_slider_native(
    const ccb::domains::registries::OptionSliderNativeDefinition &definition )
{
    option_slider result;
    result.id = option_slider_id( definition.id );
    result._name = to_translation( definition.name );
    result._context = definition.context;
    result._default_level = static_cast<int>( definition.default_level );
    result._levels.reserve( definition.levels.size() );
    for( const ccb::domains::registries::OptionSliderNativeLevel &source_level : definition.levels ) {
        result._levels.emplace_back(
            to_translation( source_level.name ),
            to_translation( source_level.description ),
            static_cast<int>( source_level.level ) );
        option_slider::option_slider_level &native_level = result._levels.back();
        for( const ccb::domains::registries::OptionSliderNativeOption &source_option :
             source_level.options ) {
            native_level.add( source_option.option, source_option.type, source_option.value );
        }
    }
    result.was_loaded = true;
    return result;
}

/** @relates string_id */
template<>
const option_slider &string_id<option_slider>::obj() const
{
    return option_slider_factory.obj( *this );
}

/** @relates string_id */
template<>
bool string_id<option_slider>::is_valid() const
{
    return option_slider_factory.is_valid( *this );
}

void option_slider::reset()
{
    option_slider_factory.reset();
}

const std::vector<option_slider> &option_slider::get_all()
{
    return option_slider_factory.get_all();
}

void option_slider::load_option_sliders( const JsonObject &jo, const std::string &src )
{
    option_slider_factory.load( jo, src );
}

void option_slider::finalize()
{
    reorder_opts();
}

void option_slider::finalize_all()
{
    option_slider_factory.finalize();
}

void option_slider::check_consistency()
{
    for( const option_slider &opt : option_slider::get_all() ) {
        opt.check();
    }
}

void option_slider::load( const JsonObject &jo, std::string_view )
{
    mandatory( jo, was_loaded, "name", _name );
    optional( jo, was_loaded, "default", _default_level, 0 );
    optional( jo, was_loaded, "context", _context );
    mandatory( jo, was_loaded, "levels", _levels );
}

void option_slider::option_slider_level::deserialize( const JsonObject &jo )
{
    mandatory( jo, false, "level", _level );
    mandatory( jo, false, "name", _name );
    optional( jo, false, "description", _desc );
    _opts.clear();
    for( JsonObject jobj : jo.get_array( "options" ) ) {
        const std::string stype = jobj.get_string( "type" );
        std::stringstream valss;
        if( stype == "int" ) {
            valss << jobj.get_int( "val" );
        } else if( stype == "float" ) {
            valss << jobj.get_float( "val" );
        } else if( stype == "bool" ) {
            valss << ( jobj.get_bool( "val" ) ? "true" : "false" );
        } else if( stype == "string" ) {
            valss << jobj.get_string( "val" );
        }
        _opts.emplace_back( jobj.get_string( "option" ), stype, valss.str() );
    }
}

void option_slider::check() const
{
    std::set<int> lvls;
    for( const option_slider_level &lvl : _levels ) {
        if( lvl.level() < 0 || lvl.level() >= static_cast<int>( _levels.size() ) ) {
            debugmsg( "Option slider level \"%s\" (from option slider \"%s\") has a numeric "
                      "level of %d, but must be between 0 and %d (total number of levels minus 1)",
                      lvl.name().translated().c_str(), id.c_str(), lvl.level(),
                      static_cast<int>( _levels.size() ) - 1 );
        }
        lvls.emplace( lvl.level() );
    }

    if( lvls.size() != _levels.size() ) {
        debugmsg( "Option slider \"%s\" has duplicate slider levels.  Each slider level must "
                  "be unique, from 0 (zero) to %d (total number of levels minus 1)",
                  id.c_str(), static_cast<int>( _levels.size() ) - 1 );
    }

    if( lvls.count( _default_level ) == 0 ) {
        debugmsg( "Default slider level (%d) for option slider \"%s\" does not match any of the "
                  "defined levels", _default_level, id.c_str() );
    }
}

bool option_slider::option_slider_level::remove( const std::string &opt )
{
    auto iter = std::find_if( _opts.begin(), _opts.end(), [&opt]( const opt_slider_option & o ) {
        return o._opt == opt;
    } );
    if( iter == _opts.end() ) {
        return false;
    }
    _opts.erase( iter );
    return true;
}

void option_slider::option_slider_level::apply_opts( options_manager::options_container &OPTIONS )
const
{
    for( const opt_slider_option &opt : _opts ) {
        auto iter = OPTIONS.find( opt._opt );
        if( iter != OPTIONS.end() ) {
            iter->second.setValue( opt._val );
        }
    }
}

void options_manager::cOpt::setValue( float fSetIn )
{
    if( sType != "float" ) {
        debugmsg( "tried to set a float value to a %s option", sType );
        return;
    }
    fSet = fSetIn;
    if( fSet < fMin || fSet > fMax ) {
        fSet = fDefault;
    }
}

void options_manager::cOpt::setValue( int iSetIn )
{
    if( sType != "int" ) {
        debugmsg( "tried to set an int value to a %s option", sType );
        return;
    }
    iSet = iSetIn;
    if( iSet < iMin || iSet > iMax ) {
        iSet = iDefault;
    }
}

void options_manager::cOpt::setValue( const std::string &sSetIn )
{
    if( sType == "string_select" ) {
        if( getItemPos( sSetIn ) != -1 ) {
            sSet = sSetIn;
        }
    } else if( sType == "string_input" ) {
        sSet = iMaxLength > 0 ? sSetIn.substr( 0, iMaxLength ) : sSetIn;
    } else if( sType == "bool" ) {
        bSet = sSetIn == "True" || sSetIn == "true" || sSetIn == "T" || sSetIn == "t";
    } else if( sType == "int" ) {
        std::string without_percent = sSetIn;
        if( string_ends_with( without_percent, "%" ) ) {
            without_percent.erase( without_percent.end() - 1 );
        }
        ret_val<int> val = try_parse_integer<int>( without_percent, false );
        if( val.success() ) {
            iSet = val.value();
            if( iSet < iMin || iSet > iMax ) {
                iSet = iDefault;
            }
        } else {
            debugmsg( "Error parsing option as integer: %s", val.str() );
            iSet = iDefault;
        }
    } else if( sType == "int_map" ) {
        ret_val<int> val = try_parse_integer<int>( sSetIn, false );
        if( val.success() ) {
            iSet = val.value();
            auto item = findInt( iSet );
            if( !item ) {
                iSet = iDefault;
            }
        } else {
            debugmsg( "Error parsing option as integer: %s", val.str() );
            iSet = iDefault;
        }
    } else if( sType == "float" ) {
        std::istringstream ssTemp( sSetIn );
        ssTemp.imbue( std::locale::classic() );
        float tmpFloat;
        ssTemp >> tmpFloat;
        if( ssTemp ) {
            setValue( tmpFloat );
        } else {
            debugmsg( "invalid floating point option: %s", sSetIn );
        }
    }
}
