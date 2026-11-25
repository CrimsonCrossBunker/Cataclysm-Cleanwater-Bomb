#include "bionics.h"
#include "domains/systems/systems_internal.h"

#include "radio_car_control.h"
#include <flat_set.h>
#include <magic.h>
#include <translation.h>
#include <type_id.h>
#include <algorithm>
#include <climits>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <forward_list>
#include <functional>
#include <iterator>
#include <list>
#include <memory>
#include <optional>
#include <ostream>
#include <set>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

#include "action.h"
#include "activity_actor_definitions.h"
#include "avatar.h"
#include "avatar_action.h"
#include "ballistics.h"
#include "bionics.h"
#include "bionic_activation.h"
#include "item_disposition.h"
#include "bionic_water_activity.h"
#include "bionic_world_effects.h"
#include "character_action_guard.h"
#include "mp_inventory_activity.h"
#include "bodypart.h"
#include "calendar.h"
#include "cata_utility.h"
#include "character.h"
#include "character_attire.h"
#include "character_martial_arts.h"
#include "color.h"
#include "condition.h"
#include "coordinates.h"
#include "core/ui_prompt_hook.h"
#include "creature.h"
#include "damage.h"
#include "debug.h"
#include "dialogue.h"
#include "dialogue_helpers.h"
#include "dispersion.h"
#include "effect.h"
#include "effect_on_condition.h"
#include "effect_source.h"
#include "enums.h"
#include "event.h"
#include "event_bus.h"
#include "explosion.h"
#include "field_type.h"
#include "flag.h"
#include "flexbuffer_json.h"
#include "game.h"
#include "generic_factory.h"
#include "handle_liquid.h"
#include "item.h"
#include "item_location.h"
#include "itype.h"
#include "json.h"
#include "lua_platform_content.h"
#include "lua_platform_hooks.h"
#include "magic_enchantment.h"
#include "map.h"
#include "map_iterator.h"
#include "mapdata.h"
#include "material.h"
#include "messages.h"
#include "monster.h"
#include "mutation.h"
#include "npc.h"
#include "options.h"
#include "output.h"
#include "overmap_ui.h"
#include "overmapbuffer.h"
#include "pimpl.h"
#include "pocket_type.h"
#include "point.h"
#include "projectile.h"
#include "requirements.h"
#include "ret_val.h"
#include "rng.h"
#include "safe_reference.h"
#include "sounds.h"
#include "string_formatter.h"
#include "talker.h"
#include "teleport.h"
#include "translations.h"
#include "uilist.h"
#include "units.h"
#include "value_ptr.h"
#include "vehicle.h"
#include "vehicle_control.h"
#include "viewer.h"
#include "vpart_position.h"
#include "weather.h"
#include "weather_gen.h"

static const bionic_id bio_painkiller( "bio_painkiller" );
static const bionic_id bio_remote( "bio_remote" );
static const json_character_flag json_flag_MANUAL_CBM_INSTALLATION( "MANUAL_CBM_INSTALLATION" );
static const json_character_flag json_flag_PAIN_IMMUNE( "PAIN_IMMUNE" );
static const requirement_id requirement_data_anesthetic( "anesthetic" );
static const trait_id trait_DEBUG_BIONICS( "DEBUG_BIONICS" );

namespace ccb::internal::bionics_split
{
void notify_popup_or_headless( const char *source, const std::string &msg )
{
    if( ccb::core::try_headless_notify_popup( source, msg ) ) {
        add_msg( m_info, "%s", msg );
        return;
    }
    popup( "%s", msg );
}

bool character_confirm_yn_or_headless( const Character &who, const char *source,
                                       const std::string &msg )
{
    if( who.is_avatar() ) {
        if( const std::optional<bool> ans = ccb::core::try_headless_confirm_yn( source, msg ) ) {
            return *ans;
        }
    }
    return who.query_yn( msg );
}

int prompt_bio_remote_choice()
{
    int choice = UILIST_CANCEL;
    if( ccb::core::has_active_ui_prompt_hook() ) {
        const std::vector<ccb::core::ui_prompt_option> options = {
            { 0, "control_vehicle", _( "Control vehicle" ), true },
            { 1, "rc_radio", _( "RC radio" ), true }
        };
        const std::optional<int> chosen = ccb::core::try_headless_choose(
                                              "bionics::bio_remote", _( "Perform which function:" ), options, true );
        if( chosen.has_value() && ( *chosen == 0 || *chosen == 1 ) ) {
            choice = *chosen;
        }
    } else {
        choice = uilist( _( "Perform which function:" ), {
            _( "Control vehicle" ), _( "RC radio" )
        } );
    }
    return choice;
}
} // namespace ccb::internal::bionics_split

bool Character::has_enough_anesth( const itype &cbm ) const
{
    if( has_bionic( bio_painkiller ) || has_flag( json_flag_PAIN_IMMUNE ) ||
        has_flag( json_flag_MANUAL_CBM_INSTALLATION ) || has_trait( trait_DEBUG_BIONICS ) ) {
        return true;
    }
    const int weight = units::to_kilogram( bodyweight() ) / 10;
    const requirement_data req_anesth = *requirement_data_anesthetic *
                                        cbm.bionic->difficulty * 2 * weight;
    if( !req_anesth.can_make_with_inventory( this, crafting_inventory(),
            is_crafting_component ) ) {
        std::string buffer = _( "You don't have enough anesthetic to perform the installation." );
        buffer += "\n";
        buffer += req_anesth.list_missing();
        if( !ccb::core::try_headless_notify_popup( "bionics::has_enough_anesth", buffer ) ) {
            popup( buffer, PF_NONE );
        } else {
            add_msg( m_info, "%s", buffer );
        }
        return false;
    }
    return true;
}

bool Character::has_installation_requirement( const bionic_id &bid ) const
{
    if( bid->installation_requirement.is_empty() ) {
        return false;
    }

    if( !bid->installation_requirement->can_make_with_inventory( this, crafting_inventory(),
            is_crafting_component ) ) {
        std::string buffer = _( "You don't have the required components to perform the installation." );
        buffer += "\n";
        buffer += bid->installation_requirement->list_missing();
        if( !ccb::core::try_headless_notify_popup( "bionics::has_installation_requirement", buffer ) ) {
            popup( buffer, PF_NONE );
        } else {
            add_msg( m_info, "%s", buffer );
        }
        return false;
    }

    return true;
}

void bionic::toggle_safe_fuel_mod()
{
    if( !info().fuel_opts.empty() || info().is_remote_fueled ) {
        const std::string prompt_text = _( "Stop power generation at" );
        int tmenu_ret = UILIST_CANCEL;
        if( ccb::core::has_active_ui_prompt_hook() ) {
            const std::vector<ccb::core::ui_prompt_option> options = {
                { 1, "100", _( "100 %%" ), true },
                { 2, "90", _( "90 %%" ), true },
                { 3, "70", _( "70 %%" ), true },
                { 4, "50", _( "50 %%" ), true },
                { 5, "30", _( "30 %%" ), true },
                { 6, "10", _( "10 %%" ), true },
                { 7, "disabled", _( "Disabled" ), true }
            };
            const std::optional<int> chosen = ccb::core::try_headless_choose(
                                                  "bionics::toggle_safe_fuel_mod", prompt_text, options, true );
            if( chosen.has_value() && *chosen >= 1 && *chosen <= 7 ) {
                tmenu_ret = *chosen;
            }
        } else {
            uilist tmenu;
            tmenu.text = prompt_text;
            tmenu.addentry( 1, true, '1', _( "100 %%" ) );
            tmenu.addentry( 2, true, '2', _( "90 %%" ) );
            tmenu.addentry( 3, true, '3', _( "70 %%" ) );
            tmenu.addentry( 4, true, '4', _( "50 %%" ) );
            tmenu.addentry( 5, true, '5', _( "30 %%" ) );
            tmenu.addentry( 6, true, '6', _( "10 %%" ) );
            tmenu.addentry( 7, true, 'd', _( "Disabled" ) );
            tmenu.query();
            tmenu_ret = tmenu.ret;
        }

        switch( tmenu_ret ) {
            case 1:
                set_safe_fuel_thresh( 1.0f );
                break;
            case 2:
                set_safe_fuel_thresh( 0.90f );
                break;
            case 3:
                set_safe_fuel_thresh( 0.70f );
                break;
            case 4:
                set_safe_fuel_thresh( 0.50f );
                break;
            case 5:
                set_safe_fuel_thresh( 0.30f );
                break;
            case 6:
                set_safe_fuel_thresh( 0.10f );
                break;
            case 7:
                set_safe_fuel_thresh( -1.0f );
                break;
            default:
                break;
        }
    }
}
