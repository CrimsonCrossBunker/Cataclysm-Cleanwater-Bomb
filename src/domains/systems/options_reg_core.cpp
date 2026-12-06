#include "domains/systems/options.h"

#include <algorithm>
#include <array>
#include <clocale>
#include <functional>
#include <iterator>
#include <locale>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "domains/systems/debug.h"
#include "domains/systems/flexbuffer_json.h"
#include "domains/systems/json.h"
#include "domains/systems/path_info.h"
#include "domains/systems/translation.h"
#include "domains/systems/translations.h"

namespace
{

options_manager::cOpt::COPT_VALUE_TYPE get_value_type( const std::string_view sType )
{
    using CVT = options_manager::cOpt::COPT_VALUE_TYPE;
    constexpr std::array<std::pair<std::string_view, CVT>, 7> vt_map = {{
        { "float", CVT::CVT_FLOAT },
        { "bool", CVT::CVT_BOOL },
        { "int", CVT::CVT_INT },
        { "int_map", CVT::CVT_INT },
        { "string_select", CVT::CVT_STRING },
        { "string_input", CVT::CVT_STRING },
        { "VOID", CVT::CVT_VOID }
    }};
    for( const auto &[key, val] : vt_map ) {
        if( key == sType ) {
            return val;
        }
    }
    return CVT::CVT_UNKNOWN;
}

const char *locale_name_for_lang( const std::string_view lang ) noexcept
{
    constexpr std::array<std::pair<std::string_view, const char *>, 22> kLocales = {{
        { "en", "en_US.UTF-8" },
        { "ar", "ar_SA.UTF-8" },
        { "cs", "cs_CZ.UTF-8" },
        { "da", "da_DK.UTF-8" },
        { "de", "de_DE.UTF-8" },
        { "el", "el_GR.UTF-8" },
        { "es_AR", "es_AR.UTF-8" },
        { "es_ES", "es_ES.UTF-8" },
        { "fr", "fr_FR.UTF-8" },
        { "hu", "hu_HU.UTF-8" },
        { "id", "id_ID.UTF-8" },
        { "is", "is_IS.UTF-8" },
        { "it_IT", "it_IT.UTF-8" },
        { "ja", "ja_JP.UTF-8" },
        { "ko", "ko_KR.UTF-8" },
        { "nb", "no_NO.UTF-8" },
        { "nl", "nl_NL.UTF-8" },
        { "pl", "pl_PL.UTF-8" },
        { "pt", "pt_PT.UTF-8" },
        { "pt_BR", "pt_BR.UTF-8" },
        { "ru", "ru_RU.UTF-8" },
        { "sr", "sr_CS.UTF-8" }
    }};
    for( const auto &[code, loc] : kLocales ) {
        if( code == lang ) {
            return loc;
        }
    }
    if( lang == "tr" ) {
        return "tr_TR.UTF-8";
    }
    if( lang == "uk_UA" ) {
        return "uk_UA.UTF-8";
    }
    if( lang == "zh_CN" ) {
        return "zh_CN.UTF-8";
    }
    if( lang == "zh_TW" ) {
        return "zh_TW.UTF-8";
    }
    return nullptr;
}

void add_headless_graphics_defaults( options_manager &mgr )
{
    mgr.add( "USE_TILES", "graphics", to_translation( "Use tiles" ),
             to_translation( "If true, replaces some TTF rendered text with tiles." ),
             true, options_manager::COPT_CURSES_HIDE );
    mgr.add( "TILES", "graphics", to_translation( "Choose tileset" ),
             to_translation( "Choose the tileset you want to use." ),
             { { "UltimateCataclysm", to_translation( "UltimateCataclysm" ) } },
             "UltimateCataclysm", options_manager::COPT_CURSES_HIDE );
    mgr.add( "USE_DISTANT_TILES", "graphics", to_translation( "Use separate tileset for far" ),
             to_translation( "If true, when very zoomed out you will use a separate tileset." ),
             false, options_manager::COPT_CURSES_HIDE );
    mgr.add( "DISTANT_TILES", "graphics", to_translation( "Choose distant tileset" ),
             to_translation( "Choose the tileset you want to use for far zoom." ),
             { { "UltimateCataclysm", to_translation( "UltimateCataclysm" ) } },
             "UltimateCataclysm", options_manager::COPT_CURSES_HIDE );
    mgr.add( "CREATURE_OVERLAY_ICONS", "graphics",
             to_translation( "Show overlay icons over creatures" ),
             to_translation( "If true, show overlay icons over creatures such as effects, move mode and whether creatures can see the player." ),
             true, options_manager::COPT_CURSES_HIDE );
    mgr.add( "USE_OVERMAP_TILES", "graphics", to_translation( "Use tiles to display overmap" ),
             to_translation( "If true, replaces some TTF-rendered text with tiles for overmap display." ),
             true, options_manager::COPT_CURSES_HIDE );
}

} // namespace

void options_manager::addOptionToPage( const std::string &name, const std::string &page )
{
    Page &p = find_page( page );
    for( const PageItem &i : p.items_ ) {
        if( i.type == ItemType::Option && i.data == name ) {
            debugmsg( "Option with id '%s' already assigned.", page );
            return;
        }
    }
    p.items_.emplace_back( ItemType::Option, name, adding_to_group_ );
}

void options_manager::add( const std::string &sNameIn, const std::string &sPageIn,
                           const translation &sMenuTextIn, const translation &sTooltipIn,
                           const std::vector<id_and_option> &sItemsIn, std::string sDefaultIn,
                           copt_hide_t opt_hide )
{
    cOpt thisOpt;
    thisOpt.sName = sNameIn;
    thisOpt.sPage = sPageIn;
    thisOpt.sMenuText = sMenuTextIn;
    thisOpt.sTooltip = sTooltipIn;
    thisOpt.sType = "string_select";
    thisOpt.eType = get_value_type( thisOpt.sType );
    thisOpt.hide = opt_hide;
    thisOpt.vItems = sItemsIn;
    if( thisOpt.getItemPos( sDefaultIn ) == -1 ) {
        sDefaultIn = thisOpt.vItems[0].first;
    }
    thisOpt.sDefault = sDefaultIn;
    thisOpt.sSet = sDefaultIn;
    addOptionToPage( sNameIn, sPageIn );
    thisOpt.owner_ = this;
    options[sNameIn] = thisOpt;
}

void options_manager::add( const std::string &sNameIn, const std::string &sPageIn,
                           const translation &sMenuTextIn, const translation &sTooltipIn,
                           const std::string &sDefaultIn, const int iMaxLengthIn,
                           copt_hide_t opt_hide )
{
    cOpt thisOpt;
    thisOpt.sName = sNameIn;
    thisOpt.sPage = sPageIn;
    thisOpt.sMenuText = sMenuTextIn;
    thisOpt.sTooltip = sTooltipIn;
    thisOpt.sType = "string_input";
    thisOpt.eType = get_value_type( thisOpt.sType );
    thisOpt.hide = opt_hide;
    thisOpt.iMaxLength = iMaxLengthIn;
    thisOpt.sDefault = thisOpt.iMaxLength > 0 ? sDefaultIn.substr( 0, thisOpt.iMaxLength ) : sDefaultIn;
    thisOpt.sSet = thisOpt.sDefault;
    addOptionToPage( sNameIn, sPageIn );
    thisOpt.owner_ = this;
    options[sNameIn] = thisOpt;
}

void options_manager::add( const std::string &sNameIn, const std::string &sPageIn,
                           const translation &sMenuTextIn, const translation &sTooltipIn,
                           const bool bDefaultIn, copt_hide_t opt_hide )
{
    cOpt thisOpt;
    thisOpt.sName = sNameIn;
    thisOpt.sPage = sPageIn;
    thisOpt.sMenuText = sMenuTextIn;
    thisOpt.sTooltip = sTooltipIn;
    thisOpt.sType = "bool";
    thisOpt.eType = get_value_type( thisOpt.sType );
    thisOpt.hide = opt_hide;
    thisOpt.bDefault = bDefaultIn;
    thisOpt.bSet = bDefaultIn;
    addOptionToPage( sNameIn, sPageIn );
    thisOpt.owner_ = this;
    options[sNameIn] = thisOpt;
}

void options_manager::add( const std::string &sNameIn, const std::string &sPageIn,
                           const translation &sMenuTextIn, const translation &sTooltipIn,
                           const int iMinIn, int iMaxIn, int iDefaultIn,
                           copt_hide_t opt_hide, const std::string &format )
{
    cOpt thisOpt;
    thisOpt.sName = sNameIn;
    thisOpt.sPage = sPageIn;
    thisOpt.sMenuText = sMenuTextIn;
    thisOpt.sTooltip = sTooltipIn;
    thisOpt.sType = "int";
    thisOpt.eType = get_value_type( thisOpt.sType );
    thisOpt.format = format;
    thisOpt.hide = opt_hide;
    if( iMinIn > iMaxIn ) {
        iMaxIn = iMinIn;
    }
    thisOpt.iMin = iMinIn;
    thisOpt.iMax = iMaxIn;
    if( iDefaultIn < iMinIn || iDefaultIn > iMaxIn ) {
        iDefaultIn = iMinIn;
    }
    thisOpt.iDefault = iDefaultIn;
    thisOpt.iSet = iDefaultIn;
    addOptionToPage( sNameIn, sPageIn );
    thisOpt.owner_ = this;
    options[sNameIn] = thisOpt;
}

void options_manager::add( const std::string &sNameIn, const std::string &sPageIn,
                           const translation &sMenuTextIn, const translation &sTooltipIn,
                           const std::vector<int_and_option> &mIntValuesIn,
                           int iInitialIn, int iDefaultIn, copt_hide_t opt_hide, const bool verbose )
{
    cOpt thisOpt;
    thisOpt.sName = sNameIn;
    thisOpt.sPage = sPageIn;
    thisOpt.sMenuText = sMenuTextIn;
    thisOpt.sTooltip = sTooltipIn;
    thisOpt.sType = "int_map";
    thisOpt.eType = get_value_type( thisOpt.sType );
    thisOpt.verbose = verbose;
    thisOpt.format = "%i";
    thisOpt.hide = opt_hide;
    thisOpt.mIntValues = mIntValuesIn;
    auto item = thisOpt.findInt( iInitialIn );
    if( !item ) {
        iInitialIn = mIntValuesIn[0].first;
    }
    item = thisOpt.findInt( iDefaultIn );
    if( !item ) {
        iDefaultIn = mIntValuesIn[0].first;
    }
    thisOpt.iDefault = iDefaultIn;
    thisOpt.iSet = iInitialIn;
    addOptionToPage( sNameIn, sPageIn );
    thisOpt.owner_ = this;
    options[sNameIn] = thisOpt;
}

void options_manager::add( const std::string &sNameIn, const std::string &sPageIn,
                           const translation &sMenuTextIn, const translation &sTooltipIn,
                           const float fMinIn, float fMaxIn, float fDefaultIn,
                           float fStepIn, copt_hide_t opt_hide, const std::string &format )
{
    cOpt thisOpt;
    thisOpt.sName = sNameIn;
    thisOpt.sPage = sPageIn;
    thisOpt.sMenuText = sMenuTextIn;
    thisOpt.sTooltip = sTooltipIn;
    thisOpt.sType = "float";
    thisOpt.eType = get_value_type( thisOpt.sType );
    thisOpt.format = format;
    thisOpt.hide = opt_hide;
    if( fMinIn > fMaxIn ) {
        fMaxIn = fMinIn;
    }
    thisOpt.fMin = fMinIn;
    thisOpt.fMax = fMaxIn;
    thisOpt.fStep = fStepIn;
    if( fDefaultIn < fMinIn || fDefaultIn > fMaxIn ) {
        fDefaultIn = fMinIn;
    }
    thisOpt.fDefault = fDefaultIn;
    thisOpt.fSet = fDefaultIn;
    addOptionToPage( sNameIn, sPageIn );
    thisOpt.owner_ = this;
    options[sNameIn] = thisOpt;
}

void options_manager::add_empty_line( const std::string &sPageIn )
{
    find_page( sPageIn ).items_.emplace_back( ItemType::BlankLine, "", adding_to_group_ );
}

void options_manager::add_option_group( const std::string &page_id,
                                        const options_manager::Group &group,
                                        const std::function<void( const std::string & )> &entries )
{
    if( !adding_to_group_.empty() ) {
        debugmsg( "Tried to create option group '%s' from within group '%s'.",
                  group.id_, adding_to_group_ );
        return;
    }
    for( Group &g : groups_ ) {
        if( g.id_ == group.id_ ) {
            debugmsg( "Option group with id '%s' already exists", group.id_ );
            return;
        }
    }
    groups_.push_back( group );
    adding_to_group_ = groups_.back().id_;
    find_page( page_id ).items_.emplace_back( ItemType::GroupHeader, group.id_, adding_to_group_ );
    entries( page_id );
    adding_to_group_.clear();
}

void options_manager::cOpt::setPrev()
{
    if( sType == "string_select" ) {
        int iPrev = static_cast<int>( getItemPos( sSet ) ) - 1;
        if( iPrev < 0 ) {
            iPrev = vItems.size() - 1;
        }
        sSet = vItems[iPrev].first;
    } else if( sType == "string_input" ) {
        setNext();
    } else if( sType == "bool" ) {
        bSet = !bSet;
    } else if( sType == "int" ) {
        iSet--;
        if( iSet < iMin ) {
            iSet = iMax;
        }
    } else if( sType == "int_map" ) {
        int iPrev = static_cast<int>( getIntPos( iSet ) ) - 1;
        if( iPrev < 0 ) {
            iPrev = mIntValues.size() - 1;
        }
        iSet = mIntValues[iPrev].first;
    } else if( sType == "float" ) {
        fSet -= fStep;
        if( fSet < fMin ) {
            fSet = fMax;
        }
    }
}

void options_manager::init()
{
    options.clear();
    groups_.clear();
    for( Page &p : pages_ ) {
        p.items_.clear();
    }

    add_options_general();
    add_options_interface();
    add_options_performance();
    add_options_world_default();
    add_options_debug();
    if( add_frontend_pages_fn_ != nullptr ) {
        add_frontend_pages_fn_( *this );
    } else {
        add_headless_graphics_defaults( *this );
    }

    const auto empty = [this]( const PageItem & it ) -> bool {
        return it.type == ItemType::BlankLine ||
        ( it.type == ItemType::Option && this->get_option( it.data ).is_hidden() );
    };
    for( Page &p : pages_ ) {
        while( !p.items_.empty() && empty( p.items_.front() ) ) {
            p.items_.erase( p.items_.begin() );
        }
        while( !p.items_.empty() && empty( p.items_.back() ) ) {
            p.items_.erase( p.items_.end() - 1 );
        }
        if( p.items_.size() < 2 ) {
            continue;
        }
        for( auto iter = std::next( p.items_.begin() ); iter != p.items_.end(); ) {
            if( empty( *std::prev( iter ) ) && empty( *iter ) ) {
                iter = p.items_.erase( iter );
            } else {
                ++iter;
            }
        }
    }
    rebind_option_owners();
}

void options_manager::load()
{
    const cata_path file = PATH_INFO::options();
    read_from_file_optional_json( file, [&]( const JsonArray & jsin ) {
        deserialize( jsin );
    } );

    update_global_locale();
    update_options_cache();

    if( post_load_fn_ != nullptr ) {
        post_load_fn_( *this );
    }
}

void options_manager::update_global_locale()
{
    const std::string lang = get_option<std::string>( "USE_LANG" );
    try {
        if( const char *const loc_name = locale_name_for_lang( lang ) ) {
            std::locale::global( std::locale( loc_name ) );
        }
    } catch( std::runtime_error & ) {
        std::locale::global( std::locale() );
    }

    DebugLog( D_INFO, DC_ALL ) << "[options] C locale set to " << setlocale( LC_ALL, nullptr );
    DebugLog( D_INFO, DC_ALL ) << "[options] C++ locale set to " << std::locale().name();
}
