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
#include "creature.h"
#include "damage.h"
#include "debug.h"
#include "dialogue.h"
#include "dialogue_helpers.h"
#include "dispersion.h"
#include "effect.h"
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
#include "legacy_frontends/menus/gameplay_prompts.h"
#include "legacy_frontends/menus/item_prompts.h"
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
#include "units.h"
#include "value_ptr.h"
#include "vehicle.h"
#include "vehicle_control.h"
#include "viewer.h"
#include "vpart_position.h"
#include "weather.h"
#include "weather_gen.h"
#include "domains/character/char_bionics_ops.h"
#include "domains/character/char_health_ops.h"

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
    if( ccb::legacy_frontends::menus::is_gameplay_prompt_headless() ) {
        add_msg( m_info, "%s", msg );
    }
    ccb::legacy_frontends::menus::notify_gameplay_popup( source, msg );
}

bool character_confirm_yn_or_headless( const Character &who, const char *source,
                                       const std::string &msg )
{
    return ccb::legacy_frontends::menus::confirm_actor_yn_or_decline( who, source, msg );
}

int prompt_bio_remote_choice()
{
    const std::vector<std::string> labels = { _( "Control vehicle" ), _( "RC radio" ) };
    const std::vector<std::string> ids = { "control_vehicle", "rc_radio" };
    return ccb::legacy_frontends::menus::choose_gameplay_label(
               "bionics::bio_remote", _( "Perform which function:" ), labels, ids );
}
} // namespace ccb::internal::bionics_split

bool ccb::domains::character::has_enough_anesth( const Character &char_self,  const itype &cbm )
{
    if( char_self.has_bionic( bio_painkiller ) || char_self.has_flag( json_flag_PAIN_IMMUNE ) ||
        char_self.has_flag( json_flag_MANUAL_CBM_INSTALLATION ) || char_self.has_trait( trait_DEBUG_BIONICS ) ) {
        return true;
    }
    const int weight = units::to_kilogram( ccb::domains::character::bodyweight( char_self ) ) / 10;
    const requirement_data req_anesth = *requirement_data_anesthetic *
                                        cbm.bionic->difficulty * 2 * weight;
    if( !req_anesth.can_make_with_inventory( (&char_self), char_self.crafting_inventory(),
            is_crafting_component ) ) {
        std::string buffer = _( "You don't have enough anesthetic to perform the installation." );
        buffer += "\n";
        buffer += req_anesth.list_missing();
        if( ccb::legacy_frontends::menus::is_gameplay_prompt_headless() ) {
            add_msg( m_info, "%s", buffer );
        }
        ccb::legacy_frontends::menus::notify_gameplay_popup( "bionics::has_enough_anesth", buffer );
        return false;
    }
    return true;
}

bool ccb::domains::character::has_installation_requirement( const Character &char_self,  const bionic_id &bid )
{
    if( bid->installation_requirement.is_empty() ) {
        return false;
    }

    if( !bid->installation_requirement->can_make_with_inventory( (&char_self), char_self.crafting_inventory(),
            is_crafting_component ) ) {
        std::string buffer = _( "You don't have the required components to perform the installation." );
        buffer += "\n";
        buffer += bid->installation_requirement->list_missing();
        if( ccb::legacy_frontends::menus::is_gameplay_prompt_headless() ) {
            add_msg( m_info, "%s", buffer );
        }
        ccb::legacy_frontends::menus::notify_gameplay_popup(
            "bionics::has_installation_requirement", buffer );
        return false;
    }

    return true;
}

void bionic::toggle_safe_fuel_mod()
{
    if( !info().fuel_opts.empty() || info().is_remote_fueled ) {
        const std::vector<ccb::legacy_frontends::menus::gameplay_menu_option> options = {
            { 1, "100", _( "100 %%" ), true, '1' },
            { 2, "90", _( "90 %%" ), true, '2' },
            { 3, "70", _( "70 %%" ), true, '3' },
            { 4, "50", _( "50 %%" ), true, '4' },
            { 5, "30", _( "30 %%" ), true, '5' },
            { 6, "10", _( "10 %%" ), true, '6' },
            { 7, "disabled", _( "Disabled" ), true, 'd' }
        };
        ccb::legacy_frontends::menus::gameplay_menu_config cfg;
        cfg.text = _( "Stop power generation at" );
        const int tmenu_ret = ccb::legacy_frontends::menus::choose_gameplay_menu(
                                  "bionics::toggle_safe_fuel_mod", cfg, options );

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
