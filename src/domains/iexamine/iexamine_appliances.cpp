#include "domains/systems/cata_scope_helpers.h"
#include "domains/items/item_uid.h"
#include "domains/systems/ret_val.h"
#include "domains/systems/safe_reference.h"
#include "activities/tool_activity_target.h"
#include "domains/systems/type_id.h"
#include <algorithm>
#include <stdexcept>
#include <array>
#include <climits>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <functional>
#include <iterator>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include "activities/activity_actor_definitions.h"
#include "domains/items/ammo.h"
#include "domains/crafting/arc_furnace.h"
#include "domains/crafting/autoclave.h"
#include "domains/camp/basecamp.h"
#include "domains/character/bionic_activation.h"
#include "domains/character/bionics.h"
#include "domains/character/bodypart.h"
#include "domains/systems/cached_options.h"
#include "domains/systems/calendar.h"
#include "domains/systems/cata_utility.h"
#include "domains/crafting/charcoal_kiln.h"
#include "domains/character/character_action_guard.h"
#include "domains/systems/color.h"
#include "domains/dialogue/condition.h"
#include "domains/crafting/construction.h"
#include "domains/systems/coordinates.h"
#include "domains/crafting/craft_command.h"
#include "domains/crafting/craft_reservation.h"
#include "domains/crafting/crafting.h"
#include "domains/crafting/crafting_enums.h"
#include "domains/creatures/creature.h"
#include "domains/creatures/creature_tracker.h"
#include "domains/combat/damage.h"
#include "domains/systems/debug.h"
#include "domains/map/deployed_furniture.h"
#include "domains/dialogue/dialogue.h"
#include "domains/dialogue/dialogue_helpers.h"
#include "domains/character/effect.h"
#include "domains/systems/enums.h"
#include "domains/systems/event.h"
#include "domains/systems/event_bus.h"
#include "domains/npc/faction.h"
#include "domains/crafting/farming.h"
#include "domains/crafting/fermentation_vessel.h"
#include "domains/map/field_type.h"
#include "domains/map/finite_water.h"
#include "domains/crafting/fireplace.h"
#include "domains/items/flag.h"
#include "domains/systems/flat_set.h" // IWYU pragma: keep
#include "domains/creatures/fungal_effects.h"
#include "domains/items/furniture_reload.h"
#include "domains/systems/game_constants.h"
#include "domains/items/game_inventory.h"
#include "domains/items/handle_liquid.h"
#include "domains/items/harvest.h"
#include "domains/iexamine/iexamine.h"
#include "domains/systems/input_enums.h"
#include "domains/items/inventory.h"
#include "domains/items/item_components.h"
#include "domains/items/item_consumption.h"
#include "domains/items/item_location.h"
#include "domains/items/item_source.h"
#include "domains/items/item_unload.h"
#include "domains/items/itype.h"
#include "protocol/command.h"
#include "sim/world/choice_session.h"
#include "activities/tool_activity_target.h"
#include "domains/iexamine/terrain_examine.h"
#include "domains/iuse/iuse.h"
#include "domains/iuse/iuse_actor.h"
#include "domains/crafting/keg.h"
#include "domains/items/liquid_transfer.h"
#include "domains/systems/magic_teleporter_list.h"
#include "domains/map/map_iterator.h"
#include "domains/map/map_scale_constants.h"
#include "domains/map/map_selector.h"
#include "domains/map/mapdata.h"
#include "domains/systems/memory_fast.h"
#include "domains/systems/messages.h"
#include "domains/crafting/mill.h"
#include "domains/missions/mission_companion.h"
#include "domains/creatures/mtype.h"
#include "domains/character/mutation.h"
#include "domains/npc/npc_class.h"
#include "domains/worldgen/omdata.h"
#include "domains/systems/options.h"
#include "domains/systems/output_text.h"
#include "domains/systems/overmapbuffer.h"
#include "domains/character/pimpl.h"
#include "activities/player_activity.h"
#include "domains/map/point.h"
#include "domains/crafting/recipe.h"
#include "domains/crafting/requirements.h"
#include "domains/systems/rng.h"
#include "domains/systems/safecracking.h"
#include "domains/crafting/smoking_rack.h"
#include "domains/systems/sounds.h"
#include "domains/crafting/stook.h"
#include "domains/systems/string_formatter.h"
#include "domains/dialogue/talker.h"  // IWYU pragma: keep
#include "domains/crafting/temp_crafting_inventory.h"
#include "domains/map/tileray.h"
#include "domains/systems/timed_event.h"
#include "domains/systems/translation.h"
#include "domains/systems/translations.h"
#include "domains/map/trap.h"
#include "domains/systems/try_parse_integer.h"
#include "domains/systems/units.h"
#include "domains/systems/units_utility.h"
#include "domains/systems/value_ptr.h"
#include "domains/vehicles/vehicle_selector.h"
#include "domains/movement/vertical_movement.h"
#include "domains/items/visitable.h"
#include "domains/vehicles/vpart_position.h"
#include "domains/vehicles/vpart_range.h"
#include "domains/worldgen/weather.h"
#include "domains/worldgen/weather_type.h"

#include "domains/iexamine/iexamine_internal.h"
#include "domains/character/char_inventory_ops.h"
#include "domains/items/item_combat_ops.h"
#include "domains/map/map_fields_scent_ops.h"
#include "domains/game/world_ops.h"
#include "sim/world/world_session_hooks.h"
#include "sim/world/world_runtime.h"

namespace
{
map &target_map( const Character &who )
{
    if( who.world() != nullptr && who.world()->active_map_context() != nullptr ) {
        return who.world()->current_map();
    }
    throw std::logic_error( "iexamine character has no bound WorldRuntime map context" );
}
} // namespace

static const furn_str_id furn_f_arcfurnace_empty( "f_arcfurnace_empty" );
static const furn_str_id furn_f_arcfurnace_full( "f_arcfurnace_full" );
static const itype_id itype_chem_carbide( "chem_carbide" );
static const itype_id itype_unfinished_cac2( "unfinished_cac2" );
static const material_id material_cac2powder( "cac2powder" );
static const skill_id skill_fabrication( "fabrication" );

using ccb::internal::iexamine_split::pick_firestarter_and_fire;

// Highly modified fermenting vat functions
void iexamine::kiln_empty( Character &you, const tripoint_bub_ms &examp )
{
    if( !charcoal_kiln::prepare( you, target_map( you ), examp ) ) {
        return;
    }

    pick_firestarter_and_fire( you, examp, firestarter_actor::start_type::KILN );
}

void iexamine::kiln_full( Character &you, const tripoint_bub_ms &examp )
{
    map &here = target_map( you );
    if( you.world() != nullptr && &you == &you.world()->player() &&
        you.world()->mp_hooks() != nullptr &&
        you.world()->mp_hooks()->client_kiln_command(
            *you.world(), charcoal_kiln::capture( you, here, examp, charcoal_kiln::operation::inspect ) ) ) {
        return;
    }
    charcoal_kiln::inspect( you, here, examp );
}

//arc furnance start
void iexamine::arcfurnace_empty( Character &you, const tripoint_bub_ms &examp )
{
    map &here = target_map( you );
    const furn_id &cur_arcfurnace_type = here.furn( examp );
    furn_id next_arcfurnace_type = furn_str_id::NULL_ID();
    if( cur_arcfurnace_type == furn_f_arcfurnace_empty ) {
        next_arcfurnace_type = furn_f_arcfurnace_full;
    } else {
        debugmsg( "Examined furniture has action arcfurnace_empty, but is of type %s",
                  cur_arcfurnace_type.id().c_str() );
        return;
    }

    static const std::set<material_id> arcfurnaceable{ material_cac2powder };
    bool fuel_present = false;
    map_stack items = here.i_at( examp );
    for( const item &i : items ) {
        if( i.typeId() == itype_chem_carbide ) {
            ccb::sim::messages::push( you.world(),  _( "This furnace already contains calcium carbide." ) );
            ccb::sim::messages::push( you.world(),  _( "Remove it before activating the arc furnace again." ) );
            return;
        } else if( ccb::domains::items::made_of_any( i,  arcfurnaceable ) ) {
            fuel_present = true;
        } else {
            ccb::sim::messages::push( you.world(),  m_bad,
                                      _( "This furnace contains %s, which can't be made into calcium carbide!" ),
                                      i.tname( 1, false ) );
            return;
        }
    }

    if( !fuel_present ) {
        ccb::sim::messages::push( you.world(),
                                  _( "This furnace is empty.  Fill it with powdered coke and lime mix, and try again." ) );
        return;
    }

    ///\EFFECT_FABRICATION decreases loss when firing a furnace
    const float skill = you.get_skill_level( skill_fabrication );
    int loss = 60 - 2 *
               skill; // Inefficiency is still fine, coal and limestone is abundant

    // Burn stuff that should get charred, leave out the rest
    units::volume total_volume = 0_ml;
    for( const item &i : items ) {
        total_volume += i.volume();
    }

    const itype *char_type = item::find_type( itype_unfinished_cac2 );
    int char_charges = char_type->charges_per_volume( ( 100 - loss ) * total_volume / 100 );
    if( char_charges < 1 ) {
        ccb::sim::messages::push( you.world(),
                                  _( "The batch in this furnace is too small to yield usable calcium carbide." ) );
        return;
    }
    //arc furnaces require a huge amount of current, so 1 full storage battery would work as a stand in
    if( ccb::domains::character::available_ups( you ) < 1250_kJ ) {
        ccb::sim::messages::push( you.world(),
                                  _( "This furnace is ready to be turned on, but you lack a UPS with sufficient power." ) );
        return;
    } else {
        if( !ccb::internal::iexamine_split::has_choice_answer(
                you.world(), "iexamine::arcfurnace_turn_on" ) ) {
            ccb::sim::messages::push( you.world(),
                                      _( "This furnace contains %s %s of material, and is ready to be turned on." ),
                                      format_volume( total_volume ), volume_units_abbr() );
        }
        const std::string prompt_msg = _( "Turn on the furnace?" );
        const std::optional<bool> turn_on_ans = ccb::internal::iexamine_split::query_confirm(
                you.world(), "iexamine::arcfurnace_turn_on", prompt_msg );
        if( !turn_on_ans || !*turn_on_ans ) {
            return;
        }
    }

    ccb::domains::character::consume_ups( you,  1250_kJ );
    here.i_clear( examp );
    here.furn_set( examp, next_arcfurnace_type );
    item result( itype_unfinished_cac2, calendar::now( you.world() ) );
    result.charges = char_charges;
    here.add_item( examp, result );
    ccb::sim::messages::push( you.world(),  _( "You turn on the furnace." ) );
}

void iexamine::arcfurnace_full( Character &you, const tripoint_bub_ms &examp )
{
    map &here = target_map( you );
    arc_furnace::completion choice;
    if( arc_furnace::inspect( you, here, examp, choice ) &&
        ( !( you.world() != nullptr && &you == &you.world()->player() &&
             you.world()->mp_hooks() != nullptr ) ||
          !you.world()->mp_hooks()->client_finish_arc_furnace( *you.world(), choice ) ) ) {
        arc_furnace::finish( you, here, choice );
    }
}

static void examine_stook( Character &who, const tripoint_bub_ms &tile, stook::operation action )
{
    map &here = target_map( who );
    const auto choice = stook::inspect( who, here, tile, action );
    if( !choice ) {
        return;
    }
    const character_action_guard lifetime( who );
    const auto context = here.get_context_reference();
    if( action == stook::operation::stand ) {
        const std::string prompt_msg = _( "Stand the grain up to dry?" );
        const std::optional<bool> stand_ans = ccb::internal::iexamine_split::query_actor_confirm(
                who, "iexamine::stook_stand", prompt_msg );
        if( !stand_ans || !*stand_ans ) {
            return;
        }
    }
    if( lifetime && context && who.pos_abs() == choice->origin &&
        ( !( who.world() != nullptr && &who == &who.world()->player() &&
             who.world()->mp_hooks() != nullptr ) ||
          !who.world()->mp_hooks()->client_stook_command( *who.world(), *choice ) ) ) {
        stook::execute( who, here, *choice );
    }
}

void iexamine::stook_empty( Character &you, const tripoint_bub_ms &examp )
{
    examine_stook( you, examp, stook::operation::stand );
}

void iexamine::stook_full( Character &you, const tripoint_bub_ms &examp )
{
    examine_stook( you, examp, stook::operation::harvest );
}

static void examine_autoclave( Character &who, const tripoint_bub_ms &tile,
                               autoclave::operation action )
{
    map &here = target_map( who );
    auto choice = autoclave::inspect( who, here, tile, action );
    if( !choice ) {
        return;
    }
    if( action == autoclave::operation::start && !autoclave::confirm_start( who, *choice ) ) {
        return;
    }
    if( !( who.world() != nullptr && &who == &who.world()->player() &&
           who.world()->mp_hooks() != nullptr ) ||
        !who.world()->mp_hooks()->client_autoclave_command( *who.world(), *choice ) ) {
        autoclave::execute( who, here, *choice );
    }
}

void iexamine::autoclave_empty( Character &you, const tripoint_bub_ms &examp )
{
    examine_autoclave( you, examp, autoclave::operation::start );
}

void iexamine::autoclave_full( Character &you, const tripoint_bub_ms &examp )
{
    examine_autoclave( you, examp, autoclave::operation::finish );
}

void iexamine::fireplace( Character &you, const tripoint_bub_ms &examp )
{
    map &here = target_map( you );
    const character_action_guard lifetime( you );
    const auto context = here.get_context_reference();
    fireplace_selection choice{ fireplace_action::light_with_tool, you.pos_abs(),
                                tool_activity_target::capture( here, here.get_abs( examp ) ),
                                std::nullopt, std::nullopt };
    const bool burning = here.get_field( examp, fd_fire ) != nullptr;
    const bool hot = ccb::domains::maps::has_nearby_fire( here,  examp, 0 );
    const bool can_pack = item::type_is_defined( here.furn( examp )->deployed_item );
    const item_location tool = hot ? item_location() : find_fireplace_firestarter( you, here, examp );
    const std::string menu_title = _( "Select an action" );
    const bool has_items = here.has_items( examp );
    const bool can_bionic = !hot && can_light_fireplace_with_bionic( you );
    const bool can_quench = hot && burning && has_fireplace_quencher( you, here, examp );
    const std::string opt_get = _( "Get items" );
    const std::string opt_fire = tool ? _( "Start a fire" ) :
                                 _( "Start a fire… you'll need a fire source." );
    const std::string opt_bionic = _( "Use a CBM to start a fire" );
    const std::string opt_extinguish = can_quench ? _( "Extinguish fire" ) :
                                       _( "Extinguish fire (bashing item required)" );
    const std::string opt_pack = can_pack ?
                                 string_format( _( "Take down the %s" ), here.furnname( examp ) ) :
                                 std::string();
    std::vector<ccb::protocol::ChoiceOption> options;
    if( has_items ) {
        options.push_back( { "get_items", opt_get, true } );
    }
    if( !hot ) {
        options.push_back( { "start_fire", opt_fire, !!tool } );
        if( can_bionic ) {
            options.push_back( { "bionic_fire", opt_bionic, true } );
        }
    } else if( burning ) {
        options.push_back( { "extinguish", opt_extinguish, can_quench } );
    }
    if( can_pack ) {
        options.push_back( { "take_down", opt_pack, true } );
    }
    const std::string chosen = ccb::internal::iexamine_split::query_menu_id(
                                   you.world(), "iexamine::fireplace", menu_title, std::move( options ), true );
    if( !lifetime || !context || you.pos_abs() != choice.origin || !choice.target.matches( here ) ) {
        return;
    }
    if( chosen == "get_items" ) {
        none( you, examp );
        if( you.world() != nullptr ) {
            ccb::domains::game::pickup( *you.world(), examp );
        }
        return;
    } else if( chosen == "start_fire" ) {
        if( !query_fireplace_ignition( you, here, tool, choice ) ) {
            return;
        }
    } else if( chosen == "bionic_fire" ) {
        choice.action = fireplace_action::light_with_bionic;
    } else if( chosen == "take_down" ) {
        const bool burning_now = here.get_field( examp, fd_fire ) != nullptr;
        if( burning_now ) {
            const std::string prompt_msg = string_format(
                                               _( "Really take down the %s while it's on fire?" ),
                                               here.furnname( examp ) );
            const std::optional<bool> burn_ans = ccb::internal::iexamine_split::query_confirm(
                    you.world(), "iexamine::fireplace_teardown_burning", prompt_msg );
            if( !burn_ans || !*burn_ans ) {
                return;
            }
        }
        const deployed_furniture_selection teardown{ choice.origin, choice.target.position,
                choice.target.furniture, burning_now };
        if( lifetime && context && can_take_down_deployed_furniture( you, here, teardown ) &&
            ( !( you.world() != nullptr && &you == &you.world()->player() &&
                 you.world()->mp_hooks() != nullptr ) ||
              !you.world()->mp_hooks()->client_take_down_furniture( *you.world(), teardown ) ) ) {
            take_down_deployed_furniture( you, here, teardown );
        }
        return;
    } else if( chosen == "extinguish" ) {
        choice.action = fireplace_action::extinguish;
    } else {
        const ccb::sim::ChoiceSession *const session = ccb::sim::active_choice_session( you.world() );
        if( session == nullptr || !session->has_pending_choice() ) {
            none( you, examp );
        }
        return;
    }
    if( !( you.world() != nullptr && &you == &you.world()->player() &&
           you.world()->mp_hooks() != nullptr ) ||
        !you.world()->mp_hooks()->client_fireplace_selection( *you.world(), choice ) ) {
        execute_fireplace_selection( you, here, choice, activity_execution::local );
    }
}
