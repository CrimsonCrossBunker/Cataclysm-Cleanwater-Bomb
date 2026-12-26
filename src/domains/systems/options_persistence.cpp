#include "domains/systems/options.h"

#include <algorithm>
#include <ios>
#include <limits>
#include <locale>
#include <map>
#include <optional>
#include <ostream>
#include <sstream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <type_traits>
#include <unordered_map>
#include <utility>
#include <variant>
#include <vector>

#include "domains/systems/cached_options.h"
#include "domains/systems/cata_path.h"
#include "domains/systems/cata_utility.h"
#include "domains/systems/catacharset.h"
#include "domains/systems/debug.h"
#include "domains/character/character_types.h"
#include "domains/map/line.h"
#include "domains/systems/mod_world_option.h"
#include "domains/systems/path_info.h"
#include "sim/prompts/gameplay_prompt_port.h"
#include "sim/session/viewport_presentation_port.h"
#include "domains/systems/translations.h"
#include "domains/systems/units.h"

namespace
{

const std::map<std::string, std::pair<std::string, std::map<std::string, std::string>>>
&get_migrated_options()
{
    static const std::map<std::string, std::pair<std::string, std::map<std::string, std::string>>> opt
    = {
        {"DELETE_WORLD", { "WORLD_END", { {"no", "keep" }, {"yes", "delete"} } } },
        {"MONSTER_UPGRADE_FACTOR", { "EVOLUTION_INVERSE_MULTIPLIER", {} }}
    };
    return opt;
}

options_manager::cOpt::COPT_VALUE_TYPE get_external_value_type( const std::string &sType )
{
    using CVT = options_manager::cOpt::COPT_VALUE_TYPE;

    static const std::unordered_map<std::string, CVT> vt_map = {
        { "float", CVT::CVT_FLOAT },
        { "bool", CVT::CVT_BOOL },
        { "int", CVT::CVT_INT },
        { "int_map", CVT::CVT_INT },
        { "string_select", CVT::CVT_STRING },
        { "string_input", CVT::CVT_STRING },
        { "VOID", CVT::CVT_VOID }
    };
    const auto result = vt_map.find( sType );
    return result != vt_map.end() ? result->second : options_manager::cOpt::CVT_UNKNOWN;
}

} // namespace

void options_manager::add_external( const std::string &sNameIn, const std::string &sPageIn,
                                    const std::string &sType )
{
    cOpt thisOpt;

    thisOpt.sName = sNameIn;
    thisOpt.sPage = sPageIn;
    thisOpt.sType = sType;
    thisOpt.verbose = false;

    thisOpt.eType = get_external_value_type( thisOpt.sType );

    switch( thisOpt.eType ) {
        case cOpt::CVT_BOOL:
            thisOpt.bSet = false;
            thisOpt.bDefault = false;
            break;
        case cOpt::CVT_INT:
            thisOpt.iMin = std::numeric_limits<int>::lowest();
            thisOpt.iMax = std::numeric_limits<int>::max();
            thisOpt.iDefault = 0;
            thisOpt.iSet = 0;
            break;
        case cOpt::CVT_FLOAT:
            thisOpt.fMin = std::numeric_limits<float>::lowest();
            thisOpt.fMax = std::numeric_limits<float>::max();
            thisOpt.fDefault = 0;
            thisOpt.fSet = 0;
            thisOpt.fStep = 1;
            break;
        default:
            break;
    }

    thisOpt.hide = COPT_ALWAYS_HIDE;
    thisOpt.owner_ = this;
    options[sNameIn] = thisOpt;
}

options_manager::Page &options_manager::find_page( const std::string &id )
{
    for( Page &p : pages_ ) {
        if( p.id_ == id ) {
            return p;
        }
    }
    debugmsg( "Option page with id '%s' does not exist.", id );
    static Page null_page( "This page is invalid", to_translation( "This page is invalid" ) );
    return null_page;
}

const options_manager::Page &options_manager::find_page( const std::string &id ) const
{
    for( const Page &p : pages_ ) {
        if( p.id_ == id ) {
            return p;
        }
    }
    debugmsg( "Option page with id '%s' does not exist.", id );
    static const Page null_page( "This page is invalid", to_translation( "This page is invalid" ) );
    return null_page;
}

const options_manager::Group &options_manager::find_group( const std::string &id ) const
{
    static const Group null_group;
    for( const Group &g : groups_ ) {
        if( g.id_ == id ) {
            return g;
        }
    }
    debugmsg( "Option group with id '%s' does not exist.", id );
    return null_group;
}

void options_manager::cOpt::setPrerequisites( const std::string &sOption,
        const std::vector<std::string> &sAllowedValues )
{
    if( owner_ == nullptr ) {
        return;
    }
    const bool hasOption = owner_->has_option( sOption );
    if( !hasOption ) {
        debugmsg( "setPrerequisite: unknown option %s", sType );
        return;
    }

    const cOpt &existingOption = owner_->get_option( sOption );
    const std::string &existingOptionType = existingOption.getType();
    bool isOfSupportType = false;
    for( const std::string &sSupportedType : getPrerequisiteSupportedTypes() ) {
        if( existingOptionType == sSupportedType ) {
            isOfSupportType = true;
            break;
        }
    }

    if( !isOfSupportType ) {
        debugmsg( "setPrerequisite: option %s not of supported type", sType );
        return;
    }

    sPrerequisite = sOption;
    sPrerequisiteAllowedValues = sAllowedValues;
}

std::string options_manager::cOpt::getPrerequisite() const
{
    return sPrerequisite;
}

bool options_manager::cOpt::hasPrerequisite() const
{
    return !sPrerequisite.empty();
}

bool options_manager::cOpt::checkPrerequisite() const
{
    if( !hasPrerequisite() || owner_ == nullptr ) {
        return true;
    }
    bool isPrerequisiteFulfilled = false;
    const std::string prerequisite_option_value = owner_->get_option( sPrerequisite ).getValue();
    for( const std::string &sAllowedPrerequisiteValue : sPrerequisiteAllowedValues ) {
        if( prerequisite_option_value == sAllowedPrerequisiteValue ) {
            isPrerequisiteFulfilled = true;
            break;
        }
    }
    return isPrerequisiteFulfilled;
}

std::string options_manager::cOpt::getGroupName() const
{
    if( owner_ == nullptr ) {
        return "";
    }
    for( const PageItem &i : owner_->find_page( getPage() ).items_ ) {
        if( i.type == ItemType::Option && i.data == getName() ) {
            return owner_->find_group( i.group ).name_.translated();
        }
    }
    return "";
}

void options_manager::serialize( JsonOut &json ) const
{
    json.start_array();

    for( const Page &p : pages_ ) {
        for( const PageItem &it : p.items_ ) {
            if( it.type != ItemType::Option ) {
                continue;
            }
            const auto iter = options.find( it.data );
            if( iter != options.end() ) {
                const options_manager::cOpt &opt = iter->second;
                if( opt.hide == COPT_ALWAYS_HIDE ) {
                    continue;
                }

                json.start_object();

                json.member( "info", opt.getTooltip() );
                json.member( "default", opt.getDefaultText( false ) );
                json.member( "name", opt.getName() );
                json.member( "value", opt.getValue( true ) );

                json.end_object();
            }
        }
    }

    json.end_array();
}

void options_manager::deserialize( const JsonArray &ja )
{
    for( JsonObject joOptions : ja ) {
        joOptions.allow_omitted_members();

        // yay hardcoded list! remove after 0.J
        std::vector<std::string> removed_options = { "DISTANCE_INITIAL_VISIBILITY", "FOV_3D_Z_RANGE", "SAFEMODE",
                                                     "INITIAL_STAT_POINTS", "INITIAL_TRAIT_POINTS", "INITIAL_SKILL_POINTS", "MAX_TRAIT_POINTS",
                                                     "PROFICIENCY_TRAINING_SPEED"
                                                   };

        const std::string name = migrateOptionName( joOptions.get_string( "name" ) );

        if( std::find( removed_options.begin(), removed_options.end(), name ) != removed_options.end() ) {
            continue;
        }
        const std::string value = migrateOptionValue( joOptions.get_string( "name" ),
                                  joOptions.get_string( "value" ) );

        add_retry( name, value );
        options[ name ].setValue( value );
    }
}

std::string options_manager::migrateOptionName( const std::string &name ) const
{
    const auto iter = get_migrated_options().find( name );
    return iter != get_migrated_options().end() ? iter->second.first : name;
}

std::string options_manager::migrateOptionValue( const std::string &name,
        const std::string &val ) const
{
    if( name == "MONSTER_UPGRADE_FACTOR" ) {
        const float new_value = svtod( val ).value_or( 4.0 ) / 4.0f;
        std::ostringstream ssTemp;
        ssTemp.imbue( std::locale::classic() );
        ssTemp.precision( 2 );
        ssTemp.setf( std::ios::fixed, std::ios::floatfield );
        ssTemp << new_value;
        return ssTemp.str();
    }

    const auto iter = get_migrated_options().find( name );
    if( iter == get_migrated_options().end() ) {
        return val;
    }

    const auto iter_val = iter->second.second.find( val );
    return iter_val != iter->second.second.end() ? iter_val->second : val;
}

void options_manager::update_options_cache() const
{
    trigdist = get_option<bool>( "CIRCLEDIST" );
    use_tiles = get_option<bool>( "USE_TILES" );

    if( has_option( "PLAYER_MAX_STR_VALUE" ) ) {
        character_max_str = get_option<int>( "PLAYER_MAX_STR_VALUE" );
    }
    if( has_option( "PLAYER_MAX_DEX_VALUE" ) ) {
        character_max_dex = get_option<int>( "PLAYER_MAX_DEX_VALUE" );
    }
    if( has_option( "PLAYER_MAX_PER_VALUE" ) ) {
        character_max_per = get_option<int>( "PLAYER_MAX_PER_VALUE" );
    }
    if( has_option( "PLAYER_MAX_INT_VALUE" ) ) {
        character_max_int = get_option<int>( "PLAYER_MAX_INT_VALUE" );
    }
    if( has_option( "COMBAT_SPEED_MODIFIER" ) ) {
        combat_speed_modifier = get_option<float>( "COMBAT_SPEED_MODIFIER" );
    }
    prevent_occlusion = get_option<int>( "PREVENT_OCCLUSION" );
    prevent_occlusion_retract = get_option<bool>( "PREVENT_OCCLUSION_RETRACT" );
    prevent_occlusion_transp = get_option<bool>( "PREVENT_OCCLUSION_TRANSP" );
    prevent_occlusion_min_dist = get_option<float>( "PREVENT_OCCLUSION_MIN_DIST" );
    prevent_occlusion_max_dist = get_option<float>( "PREVENT_OCCLUSION_MAX_DIST" );
    show_creature_overlay_icons = get_option<bool>( "CREATURE_OVERLAY_ICONS" );
    use_state_modifiers = get_option<bool>( "STATE_MODIFIERS" );

    use_far_tiles = get_option<bool>( "USE_DISTANT_TILES" ) ||
                    get_option<std::string>( "TILES" ) == get_option<std::string>( "DISTANT_TILES" );
    use_tiles_overmap = get_option<bool>( "USE_OVERMAP_TILES" );
    log_from_top = get_option<std::string>( "LOG_FLOW" ) == "new_top";
    message_ttl = get_option<int>( "MESSAGE_TTL" );
    message_cooldown = get_option<int>( "MESSAGE_COOLDOWN" );
    keycode_mode = get_option<std::string>( "SDL_KEYBOARD_MODE" ) == "keycode";
    cata::options::mouse.enabled = get_option<bool>( "ENABLE_MOUSE" );
    cata::options::mouse.hidekb = get_option<std::string>( "HIDE_CURSOR" ) == "hidekb";
    use_pinyin_search = get_option<bool>( "USE_PINYIN_SEARCH" );
    max_item_in_square = get_option<int>( "MAX_ITEM_IN_SQUARE" );
    default_tile_volume = units::from_liter( get_option<int>( "DEFAULT_TILE_VOLUME" ) );
    pickup_range = get_option<int>( "PICKUP_RANGE" );

    cata::options::damage_indicators.clear();
    for( int i = 0; i < 6; i++ ) {
        const std::string opt_name = "DAMAGE_INDICATOR_LEVEL_" + std::to_string( i );
        const std::string val = has_option( opt_name )
                                ? get_option<std::string>( opt_name )
                                : "<color_pink>\?\?</color>";
        cata::options::damage_indicators.emplace_back( val );
    }
    if( on_cache_update_fn_ != nullptr ) {
        on_cache_update_fn_( *this );
    }
}

bool options_manager::save() const
{
    const cata_path savefile = PATH_INFO::options();

    update_options_cache();

    ccb::sim::session::sync_music_volume();

    return write_to_file( savefile, [&]( std::ostream & fout ) {
        JsonOut jout( fout, true );
        serialize( jout );
    }, _( "options" ) );
}

void options_manager::apply_mod_world_options( const std::string_view mod,
        const mod_world_options &overrides )
{
    for( const auto &[name, value] : overrides ) {
        const auto existing = options.find( name );
        const char *inferred_type = std::visit( []( const auto & input ) {
            using value_type = std::decay_t<decltype( input )>;
            if constexpr( std::is_same_v<value_type, bool> ) {
                return "bool";
            } else if constexpr( std::is_same_v<value_type, int> ) {
                return "int";
            } else if constexpr( std::is_same_v<value_type, float> ) {
                return "float";
            } else {
                return "string_input";
            }
        }, value );
        if( existing == options.end() ) {
            mod_world_option_undo.try_emplace( name, std::nullopt );
            add_external( name, "external_options", inferred_type );
        } else if( existing->second.getPage() == "external_options" ) {
            mod_world_option_undo.try_emplace( name, existing->second );
        } else if( existing->second.getPage() != "world_default" ) {
            throw std::runtime_error( "Mod '" + std::string( mod ) + "' cannot override non-world option '" +
                                      name + "'" );
        }

        cOpt &option = get_option( name );
        const std::string type = option.getType();
        if( const bool *enabled = std::get_if<bool>( &value ); enabled && type == "bool" ) {
            option.setValue( std::string( *enabled ? "true" : "false" ) );
        } else if( const int *integer = std::get_if<int>( &value );
                   integer && ( type == "int" || type == "float" ) ) {
            if( type == "int" ) {
                option.setValue( *integer );
            } else {
                option.setValue( static_cast<float>( *integer ) );
            }
        } else if( const float *decimal = std::get_if<float>( &value ); decimal && type == "float" ) {
            option.setValue( *decimal );
        } else if( const std::string *str = std::get_if<std::string>( &value );
                   str && ( type == "string_input" || type == "string_select" ) ) {
            option.setValue( *str );
        } else {
            throw std::runtime_error( "Mod '" + std::string( mod ) + "' gave world option '" + name +
                                      "' a value incompatible with " + type );
        }
    }
    if( !overrides.empty() ) {
        update_options_cache();
    }
}

void options_manager::restore_mod_world_options()
{
    if( mod_world_option_undo.empty() ) {
        return;
    }
    for( auto &[name, original] : mod_world_option_undo ) {
        if( original ) {
            options.insert_or_assign( name, std::move( *original ) );
        } else {
            options.erase( name );
        }
    }
    mod_world_option_undo.clear();
    update_options_cache();
}

void options_manager::cOpt::setNext()
{
    if( sType == "string_select" ) {
        int iNext = getItemPos( sSet ) + 1;
        if( iNext >= static_cast<int>( vItems.size() ) ) {
            iNext = 0;
        }

        sSet = vItems[iNext].first;

    } else if( sType == "string_input" ) {
        const int iMenuTextLength = utf8_width( sMenuText.translated() );
        const int width = iMaxLength > 80 ? 80 :
                          iMaxLength < iMenuTextLength ? iMenuTextLength : iMaxLength + 1;
        const std::optional<std::string> edited = ccb::sim::prompts::prompt_gameplay_text(
                    "options::string_input", sMenuText.translated(), sSet, width, "", iMaxLength );
        if( edited.has_value() ) {
            sSet = *edited;
        }

    } else if( sType == "bool" ) {
        bSet = !bSet;

    } else if( sType == "int" ) {
        iSet++;
        if( iSet > iMax ) {
            iSet = iMin;
        }

    } else if( sType == "int_map" ) {
        unsigned int iNext = getIntPos( iSet ) + 1;
        if( iNext >= mIntValues.size() ) {
            iNext = 0;
        }
        iSet = mIntValues[iNext].first;

    } else if( sType == "float" ) {
        fSet += fStep;
        if( fSet > fMax ) {
            fSet = fMin;
        }
    }
}

options_manager::options_manager( const options_manager &other ) :
    post_json_verify( other.post_json_verify ),
    options( other.options ),
    mod_world_option_undo( other.mod_world_option_undo ),
    world_options( other.world_options ),
    pages_( other.pages_ ),
    adding_to_group_( other.adding_to_group_ ),
    groups_( other.groups_ )
{
    rebind_option_owners();
}

options_manager::options_manager( options_manager &&other ) noexcept :
    post_json_verify( std::move( other.post_json_verify ) ),
    options( std::move( other.options ) ),
    mod_world_option_undo( std::move( other.mod_world_option_undo ) ),
    world_options( std::move( other.world_options ) ),
    pages_( std::move( other.pages_ ) ),
    adding_to_group_( std::move( other.adding_to_group_ ) ),
    groups_( std::move( other.groups_ ) )
{
    rebind_option_owners();
}

options_manager &options_manager::operator=( const options_manager &other )
{
    if( this == &other ) {
        return *this;
    }
    post_json_verify = other.post_json_verify;
    options = other.options;
    mod_world_option_undo = other.mod_world_option_undo;
    world_options = other.world_options;
    pages_ = other.pages_;
    adding_to_group_ = other.adding_to_group_;
    groups_ = other.groups_;
    rebind_option_owners();
    return *this;
}

options_manager &options_manager::operator=( options_manager &&other ) noexcept
{
    if( this == &other ) {
        return *this;
    }
    post_json_verify = std::move( other.post_json_verify );
    options = std::move( other.options );
    mod_world_option_undo = std::move( other.mod_world_option_undo );
    world_options = std::move( other.world_options );
    pages_ = std::move( other.pages_ );
    adding_to_group_ = std::move( other.adding_to_group_ );
    groups_ = std::move( other.groups_ );
    rebind_option_owners();
    return *this;
}

void options_manager::rebind_option_owners() noexcept
{
    for( auto &entry : options ) {
        entry.second.owner_ = this;
    }
}

const options_manager::cOpt &options_manager::get_option( const std::string &name ) const
{
    std::unordered_map<std::string, cOpt>::const_iterator opt = options.find( name );
    if( opt == options.end() ) {
        debugmsg( "requested non-existing option %s", name );
        static const cOpt nullopt;
        return nullopt;
    }
    if( !world_options.has_value() ) {
        return opt->second;
    }
    std::unordered_map<std::string, cOpt>::const_iterator wopt = ( *world_options )->find( name );
    if( wopt == ( *world_options )->end() ) {
        return opt->second;
    }
    return wopt->second;
}
