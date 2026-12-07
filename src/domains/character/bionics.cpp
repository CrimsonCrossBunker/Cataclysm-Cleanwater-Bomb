#include "domains/character/bionics.h"
#include "domains/systems/systems_internal.h"

#include "domains/vehicles/radio_car_control.h"
#include "domains/systems/flat_set.h"
#include "domains/systems/magic.h"
#include "domains/systems/translation.h"
#include "domains/systems/type_id.h"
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

#include "domains/game/action.h"
#include "activities/activity_actor_definitions.h"
#include "domains/character/avatar_action.h"
#include "domains/combat/ballistics.h"
#include "domains/character/bionics.h"
#include "domains/character/bionic_activation.h"
#include "domains/items/item_disposition.h"
#include "domains/character/bionic_water_activity.h"
#include "domains/character/bionic_world_effects.h"
#include "domains/character/character_action_guard.h"
#include "domains/character/bodypart.h"
#include "domains/systems/calendar.h"
#include "domains/systems/cata_utility.h"
#include "domains/character/character.h"
#include "domains/character/character_attire.h"
#include "domains/character/character_martial_arts.h"
#include "domains/systems/color.h"
#include "domains/dialogue/condition.h"
#include "domains/systems/coordinates.h"
#include "domains/creatures/creature.h"
#include "domains/combat/damage.h"
#include "domains/systems/debug.h"
#include "domains/dialogue/dialogue.h"
#include "domains/dialogue/dialogue_helpers.h"
#include "domains/combat/dispersion.h"
#include "domains/character/effect.h"
#include "domains/character/effect_source.h"
#include "domains/systems/enums.h"
#include "domains/systems/event.h"
#include "domains/systems/event_bus.h"
#include "domains/combat/explosion.h"
#include "domains/map/field_type.h"
#include "domains/items/flag.h"
#include "domains/systems/flexbuffer_json.h"
#include "domains/systems/generic_factory.h"
#include "domains/items/handle_liquid.h"
#include "domains/items/item_location.h"
#include "domains/items/itype.h"
#include "domains/systems/json.h"
#include "protocol/command.h"
#include "sim/world/choice_session.h"
#include "domains/systems/magic_enchantment.h"
#include "domains/map/map_iterator.h"
#include "domains/map/mapdata.h"
#include "domains/items/material.h"
#include "domains/systems/messages.h"
#include "domains/creatures/monster.h"
#include "domains/character/mutation.h"
#include "domains/systems/options.h"
#include "domains/systems/output_text.h"
#include "domains/systems/overmapbuffer.h"
#include "domains/character/pimpl.h"
#include "domains/items/pocket_type.h"
#include "domains/map/point.h"
#include "domains/combat/projectile.h"
#include "domains/crafting/requirements.h"
#include "domains/systems/ret_val.h"
#include "domains/systems/rng.h"
#include "domains/systems/safe_reference.h"
#include "domains/systems/sounds.h"
#include "domains/systems/string_formatter.h"
#include "domains/dialogue/talker.h"
#include "domains/combat/teleport.h"
#include "domains/systems/translations.h"
#include "domains/systems/units.h"
#include "domains/systems/value_ptr.h"
#include "domains/vehicles/vehicle_control.h"
#include "domains/game/viewer.h"
#include "domains/vehicles/vpart_position.h"
#include "domains/worldgen/weather.h"
#include "domains/worldgen/weather_gen.h"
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
int prompt_bio_remote_choice( ccb::sim::WorldRuntime *const world )
{
    const std::vector<ccb::protocol::ChoiceOption> opts = {
        { "control_vehicle", _( "Control vehicle" ), true },
        { "rc_radio", _( "RC radio" ), true }
    };
    const ccb::protocol::ChoiceAnswer *const ans = ccb::sim::ChoiceSession::query_active(
                world, ccb::protocol::ChoiceSpec::select_one(
                    "bionics::bio_remote", _( "Perform which function:" ), opts, true ) );
    if( ans == nullptr || ans->cancelled || !ans->selected_index ||
        *ans->selected_index < 0 || *ans->selected_index > 1 ) {
        return -1;
    }
    return *ans->selected_index;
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
        ccb::sim::messages::push( char_self.world(), m_info, "%s", buffer );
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
        ccb::sim::messages::push( char_self.world(), m_info, "%s", buffer );
        return false;
    }

    return true;
}

void bionic::toggle_safe_fuel_mod( ccb::sim::WorldRuntime *const world )
{
    if( !info().fuel_opts.empty() || info().is_remote_fueled ) {
        const std::vector<ccb::protocol::ChoiceOption> options = {
            { "100", _( "100 %%" ), true },
            { "90", _( "90 %%" ), true },
            { "70", _( "70 %%" ), true },
            { "50", _( "50 %%" ), true },
            { "30", _( "30 %%" ), true },
            { "10", _( "10 %%" ), true },
            { "disabled", _( "Disabled" ), true }
        };
        const ccb::protocol::ChoiceAnswer *const ans = ccb::sim::ChoiceSession::query_active(
                    world, ccb::protocol::ChoiceSpec::select_one(
                        "bionics::toggle_safe_fuel_mod", _( "Stop power generation at" ), options, true ) );
        if( ans == nullptr || ans->cancelled || !ans->selected_index ) {
            return;
        }
        switch( *ans->selected_index ) {
            case 0:
                set_safe_fuel_thresh( 1.0f );
                break;
            case 1:
                set_safe_fuel_thresh( 0.90f );
                break;
            case 2:
                set_safe_fuel_thresh( 0.70f );
                break;
            case 3:
                set_safe_fuel_thresh( 0.50f );
                break;
            case 4:
                set_safe_fuel_thresh( 0.30f );
                break;
            case 5:
                set_safe_fuel_thresh( 0.10f );
                break;
            case 6:
                set_safe_fuel_thresh( -1.0f );
                break;
            default:
                break;
        }
    }
}
