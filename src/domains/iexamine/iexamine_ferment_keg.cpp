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
#include <set>
#include <string>
#include <utility>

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
#include "sim/prompts/iexamine_prompt_port.h"
#include "sim/prompts/item_prompt_port.h"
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
#include "domains/character/char_health_ops.h"
#include "domains/character/char_inventory_ops.h"
#include "domains/items/item_crafting_ops.h"
#include "sim/world/world_session_hooks.h"
#include "sim/world/world_runtime.h"
#include "domains/character/character.h"

namespace
{
using fermentation_vessel::operation;

map &target_map( const Character &who )
{
    if( who.world() != nullptr && who.world()->active_map_context() != nullptr ) {
        return who.world()->current_map();
    }
    throw std::logic_error( "iexamine character has no bound WorldRuntime map context" );
}

void submit_vessel_command( Character &who, map &here, const fermentation_vessel::command &command )
{
    if( !( who.world() != nullptr && &who == &who.world()->player() &&
           who.world()->mp_hooks() != nullptr ) ||
        !who.world()->mp_hooks()->client_fermentation_command( *who.world(), command ) ) {
        fermentation_vessel::execute( who, here, command );
    }
}

void handle_closed_fermentation_input( Character &who, map &here, const tripoint_bub_ms &pos,
                                       const furn_id &vessel, const item_location &input,
                                       const bool compost,
                                       const std::function<bool()> &still_there )
{
    auto command = fermentation_vessel::capture( who, here, pos, operation::finish, &*input );
    const time_duration remaining = fermentation_vessel::duration( vessel, *input, here.world() ) -
                                    ccb::domains::items::age( *( input ), calendar::now( here.world() ) );
    who.add_msg_if_player( compost ? _( "There's a tank of %s set to ferment there." ) :
                           _( "There's a vat of %s set to ferment there." ), input->tname() );
    if( remaining <= 0_turns ) {
        const std::string finish_prompt = compost ? _( "Finish fermenting?" ) : _( "Finish brewing?" );
        if( ccb::sim::prompts::confirm_actor_yn_or_decline(
                who, "iexamine::ferment_finish", finish_prompt ) && still_there() ) {
            submit_vessel_command( who, here, command );
        }
        return;
    }
    const int hours = to_hours<int>( remaining );
    const int days = to_days<int>( remaining );
    if( hours < 1 ) {
        who.add_msg_if_player( compost ? _( "It will finish fermenting in less than an hour." ) :
                               _( "It will finish brewing in less than an hour." ) );
    } else if( compost && days > 0 ) {
        who.add_msg_if_player( n_gettext( "It will finish fermenting in about %d day.",
                                          "It will finish fermenting in about %d days.", days ), days );
    } else if( compost ) {
        who.add_msg_if_player( n_gettext( "It will finish fermenting in about %d hour.",
                                          "It will finish fermenting in about %d hours.", hours ), hours );
    } else {
        who.add_msg_if_player( n_gettext( "It will finish brewing in about %d hour.",
                                          "It will finish brewing in about %d hours.", hours ), hours );
    }
    if( compost &&
        fermentation_vessel::gas_days_available( *input, calendar::now( here.world() ) ) > 0 ) {
        const std::string biogas_prompt = _( "Gather biogas?  Can't stop once releasing started." );
        if( ccb::sim::prompts::confirm_actor_yn_or_decline(
                who, "iexamine::ferment_biogas", biogas_prompt ) && still_there() ) {
            command.action = operation::gather_gas;
            submit_vessel_command( who, here, command );
        }
    }
}

void drain_fermentation_liquids( Character &who, map &here, const tripoint_bub_ms &pos,
                                 const std::vector<item_location> &liquids,
                                 const std::function<bool()> &still_there )
{
    if( liquids.empty() ) {
        return;
    }
    item_location source = liquids.front();
    if( liquids.size() > 1 ) {
        std::vector<std::string> choices;
        std::vector<std::string> ids;
        choices.reserve( liquids.size() );
        ids.reserve( liquids.size() );
        for( const item_location &liquid : liquids ) {
            choices.push_back( liquid->display_name() );
            ids.push_back( liquid->typeId().str() );
        }
        const int index = ccb::sim::prompts::choose_iexamine_label(
                              "iexamine::ferment_drain_which",
                              _( "Which liquid do you want to remove?" ), choices, ids );
        if( index < 0 || static_cast<size_t>( index ) >= liquids.size() || !still_there() ) {
            return;
        }
        source = liquids[index];
    }
    if( !source ) {
        return;
    }
    auto command = fermentation_vessel::capture( who, here, pos, operation::drain, &*source );
    const auto choice = query_liquid_destination( who, *source, &*source, command.batch, true );
    if( !still_there() || !source || choice.kind == LD_NULL ||
        ( choice.kind == LD_CONSUME && !ccb::domains::character::will_eat( who, *source, true ).success() ) ||
        !still_there() ) {
        return;
    }
    command.destination = choice;
    submit_vessel_command( who, here, command );
}

void examine_fermentation_vessel( Character &who, const tripoint_bub_ms &pos, bool closed,
                                  bool compost )
{
    map &here = target_map( who );
    const furn_id vessel = here.furn( pos );
    const units::volume capacity = fermentation_vessel::capacity( vessel );
    if( capacity <= 0_ml ) {
        return;
    }
    const character_action_guard lifetime( who );
    const auto context = here.get_context_reference();
    const auto observed = fermentation_vessel::capture( who, here, pos, operation::recover );
    const auto still_there = [&]() {
        return lifetime && context && who.pos_abs() == observed.origin &&
               observed.target.matches( here );
    };

    const map_stack contents = here.i_at( pos );
    item_location input;
    std::vector<item_location> liquids;
    for( item &it : here.i_at( pos ) ) {
        item_location location( map_cursor( here, observed.target.position ), &it );
        if( !input && fermentation_vessel::accepts( vessel, it ) ) {
            input = location;
        }
        if( it.made_of( phase_id::LIQUID ) &&
            ( !closed || !fermentation_vessel::accepts( vessel, it ) ) ) {
            liquids.push_back( location );
        } else if( !it.made_of_from_type( phase_id::LIQUID ) &&
                   !fermentation_vessel::accepts( vessel, it ) ) {
            submit_vessel_command( who, here, fermentation_vessel::capture( who, here, pos,
                                   operation::recover, &it ) );
            return;
        }
    }
    if( closed && contents.empty() ) {
        submit_vessel_command( who, here, observed );
        return;
    }
    if( closed && input ) {
        handle_closed_fermentation_input( who, here, pos, vessel, input, compost, still_there );
        return;
    }
    if( closed || ( !contents.empty() && ( !input || contents.size() != 1 ) ) ) {
        drain_fermentation_liquids( who, here, pos, liquids, still_there );
        return;
    }

    auto command = fermentation_vessel::capture( who, here, pos, operation::deposit,
                   input ? &*input : nullptr );
    std::map<itype_id, std::vector<item_source>> supplies;
    const auto carried = compost ? ccb::domains::character::cache_get_items_with( who, "is_compostable",
                         &item::is_compostable ) :
                         ccb::domains::character::cache_get_items_with( who, "is_brewable", &item::is_brewable );
    for( const item_location &candidate : carried ) {
        if( candidate && candidate.held_by( who ) && ( !input ||
                candidate->typeId() == input->typeId() ) ) {
            supplies[candidate->typeId()].push_back( capture_item_source( who, candidate ) );
        }
    }
    if( input ) {
        enum { add_input, remove_input, start };
        const std::string name = input->tname();
        who.add_msg_if_player( compost ? _( "This tank contains %s (%d), %0.f%% full." ) :
                               _( "This keg contains %s (%d), %0.f%% full." ),
                               name, input->charges, input->volume() * 100.0 / capacity );
        const std::vector<ccb::sim::prompts::PromptMenuOption> options = {
            { add_input, "add_input", string_format( compost ? _( "Add more %s to the tank" ) : _( "Add more %s to the vat" ), name ), !supplies.empty() },
            { remove_input, "remove_input", string_format( compost ? _( "Remove %s from the tank" ) : _( "Remove %s from the vat" ), name ), !liquids.empty() },
            { start, "start", compost ? _( "Start anaerobic digestion" ) : _( "Start fermenting cycle" ), true },
        };
        ccb::sim::prompts::PromptMenuConfig menu_cfg;
        menu_cfg.text = _( "Select an action" );
        const int ret = ccb::sim::prompts::choose_iexamine_menu(
                            "iexamine::ferment_action", menu_cfg, options );
        if( !still_there() || !input ) {
            return;
        }
        if( ret == remove_input ) {
            drain_fermentation_liquids( who, here, pos, liquids, still_there );
            return;
        }
        if( ret == start ) {
            command.action = operation::start;
            submit_vessel_command( who, here, command );
            return;
        }
        if( ret != add_input || supplies.empty() ) {
            return;
        }
        command.supplies = std::move( supplies.begin()->second );
    } else {
        who.add_msg_if_player( compost ? _( "This tank is empty." ) : _( "This keg is empty." ) );
        if( supplies.empty() ) {
            who.add_msg_if_player( m_info,
                                   compost ? _( "You have nothing that could be used as biomass to ferment." ) :
                                   _( "You have no brew to ferment." ) );
            return;
        }
        std::vector<std::string> names;
        std::vector<itype_id> types;
        for( const auto &entry : supplies ) {
            types.push_back( entry.first );
            names.push_back( item::nname( entry.first ) );
        }
        int index = 0;
        if( names.size() > 1 ) {
            std::vector<std::string> ids;
            ids.reserve( types.size() );
            for( const itype_id &t : types ) {
                ids.push_back( t.str() );
            }
            index = ccb::sim::prompts::choose_iexamine_label(
                        "iexamine::ferment_choose_input",
                        compost ? _( "What do you want to use as biomass?" ) : _( "Use which brew?" ),
                        names, ids );
        } else {
            const std::string set_prompt = string_format(
                                               compost ? _( "Set %s in the tank?" ) : _( "Set %s in the vat?" ),
                                               names.front() );
            if( !ccb::sim::prompts::confirm_actor_yn_or_decline(
                    who, "iexamine::ferment_set_input", set_prompt ) ) {
                return;
            }
        }
        if( index < 0 || static_cast<size_t>( index ) >= types.size() || !still_there() ) {
            return;
        }
        command.supplies = std::move( supplies.at( types[index] ) );
    }
    command.start_after_deposit = ccb::sim::prompts::confirm_actor_yn_or_decline(
                                      who, "iexamine::ferment_start_after_deposit",
                                      compost ? _( "Start anaerobic digestion?" ) : _( "Start fermenting cycle?" ) );
    if( still_there() ) {
        submit_vessel_command( who, here, command );
    }
}

void prompt_and_fill_keg( Character &you, const std::string &name, const item_location &batch,
                          ::keg::command &choice, const std::function<void()> &submit )
{
    std::map<itype_id, std::vector<item_source>> supplies;
    for( const item_location &source : you.all_items_loc() ) {
        if( ::keg::available_supply( you, source ) && ( !batch || source->typeId() == batch->typeId() ) ) {
            supplies[source->typeId()].push_back( capture_item_source( you, source ) );
        }
    }
    if( supplies.empty() ) {
        you.add_msg_if_player( m_info, _( "You have no compatible liquid to fill the %s with." ), name );
        return;
    }
    auto selected = supplies.begin();
    if( supplies.size() > 1 ) {
        std::vector<std::string> names;
        std::vector<std::string> supply_types;
        for( const auto &entry : supplies ) {
            supply_types.push_back( entry.first.str() );
            names.push_back( item::nname( entry.first ) );
        }
        const int index = ccb::sim::prompts::choose_iexamine_label(
                              "iexamine::keg_store_liquid", _( "Store which liquid?" ), names, supply_types );
        if( index < 0 || static_cast<size_t>( index ) >= supplies.size() ) {
            return;
        }
        std::advance( selected, index );
    } else if( !batch ) {
        const std::string fill_prompt = string_format(
                                            _( "Fill the %1$s with %2$s?" ), name, item::nname( selected->first ) );
        if( !ccb::sim::prompts::confirm_actor_yn_or_decline(
                you, "iexamine::keg_fill", fill_prompt ) ) {
            return;
        }
    }
    choice.action = ::keg::operation::fill;
    choice.supplies = std::move( selected->second );
    submit();
}

} // namespace

void iexamine::fvat_empty( Character &who, const tripoint_bub_ms &pos )
{
    examine_fermentation_vessel( who, pos, false, false );
}

void iexamine::fvat_full( Character &who, const tripoint_bub_ms &pos )
{
    examine_fermentation_vessel( who, pos, true, false );
}

void iexamine::compost_empty( Character &who, const tripoint_bub_ms &pos )
{
    examine_fermentation_vessel( who, pos, false, true );
}

void iexamine::compost_full( Character &who, const tripoint_bub_ms &pos )
{
    examine_fermentation_vessel( who, pos, true, true );
}

bool iexamine::has_keg( const map &here, const tripoint_bub_ms &pos )
{
    return ::keg::capacity( here, pos ) > 0_ml;
}

void iexamine::keg( Character &you, const tripoint_bub_ms &examp )
{
    map &here = target_map( you );
    const character_action_guard lifetime( you );
    const auto context = here.get_context_reference();
    ::keg::command choice;
    choice.origin = you.pos_abs();
    choice.target = tool_activity_target::capture( here, here.get_abs( examp ) );
    const std::string name = here.name( examp );
    const auto still_there = [&]() {
        return lifetime && context && you.pos_abs() == choice.origin && choice.target.matches( here );
    };
    const auto submit = [&]() {
        if( still_there() &&
            ( !( you.world() != nullptr && &you == &you.world()->player() &&
                 you.world()->mp_hooks() != nullptr ) ||
              !you.world()->mp_hooks()->client_keg_command( *you.world(), choice ) ) ) {
            ::keg::execute( you, here, choice, false );
        }
    };
    std::vector<item_location> batches;
    item_location stray;
    for( item &entry : here.i_at( examp ) ) {
        if( entry.made_of_from_type( phase_id::LIQUID ) ) {
            if( entry.charges > 0 ) {
                batches.emplace_back( map_cursor( here, choice.target.position ), &entry );
            }
        } else if( !stray ) {
            stray = item_location( map_cursor( here, choice.target.position ), &entry );
        }
    }
    item_location batch;
    if( !batches.empty() ) {
        size_t index = 0;
        if( batches.size() > 1 ) {
            std::vector<std::string> names;
            std::vector<std::string> ids;
            names.reserve( batches.size() );
            ids.reserve( batches.size() );
            for( const item_location &liquid : batches ) {
                names.push_back( liquid->tname() );
                ids.push_back( liquid->typeId().str() );
            }
            const int selected = ccb::sim::prompts::choose_iexamine_label(
                                     "iexamine::keg_which_liquid", _( "Which liquid?" ), names, ids );
            if( selected < 0 || static_cast<size_t>( selected ) >= batches.size() || !still_there() ) {
                return;
            }
            index = selected;
        }
        batch = batches[index];
        if( !batch ) {
            return;
        }
        choice.batch = batch->uid().get_value();
    }

    if( !batch && !stray ) {
        prompt_and_fill_keg( you, name, batch, choice, submit );
        return;
    }
    const units::volume capacity = ::keg::capacity( here, examp );
    const bool liquid = batch && batch->made_of( phase_id::LIQUID );
    const std::string menu_text = batch ? string_format( _( "%1$s with %2$s (%3$d)    %4$s / %5$s" ),
                                  uppercase_first_letter( name ), batch->tname(), batch->charges,
                                  vol_to_string( batch->volume(), true, true ),
                                  vol_to_string( capacity, true, true ) ) :
                                  string_format( _( "The %s is empty." ), name );
    const bool can_refill = !batch || ( liquid && batches.size() == 1 && batch->volume() < capacity );
    std::vector<ccb::sim::prompts::PromptMenuOption> options;
    if( batch ) {
        options.emplace_back( 0, "dispense", string_format( _( "Dispense or dump %s" ), batch->tname() ),
                              liquid );
        options.emplace_back( 1, "drink", _( "Have a drink" ), liquid && batch->is_food() );
    }
    options.emplace_back( 2, batch ? "refill" : "fill", batch ? _( "Refill" ) : _( "Fill" ),
                          can_refill );
    if( stray ) {
        options.emplace_back( 3, "remove", string_format( _( "Remove %s" ), stray->tname() ), true );
    }
    ccb::sim::prompts::PromptMenuConfig menu_cfg;
    menu_cfg.text = menu_text;
    const int ret = ccb::sim::prompts::choose_iexamine_menu(
                        "iexamine::keg_menu", menu_cfg, options );
    if( !still_there() ) {
        return;
    }
    switch( ret ) {
        case 0:
            if( batch ) {
                choice.action = ::keg::operation::dispense;
                choice.destination = query_liquid_destination( you, *batch, batch.get_item(), choice.batch, false );
                if( choice.destination->kind != LD_NULL ) {
                    submit();
                }
            }
            break;
        case 1:
            if( !batch ) {
                break;
            }
            if( you.world() != nullptr && &you == &you.world()->player() &&
                you.world()->mp_hooks() != nullptr &&
                you.world()->mp_hooks()->is_client_mode( *you.world() ) ) {
                const restore_on_out_of_scope restore_rng( ccb::sim::random::engine( you.world() ) );
                if( !ccb::domains::character::will_eat( you, *batch, true ).success() ) {
                    break;
                }
            }
            choice.action = ::keg::operation::drink;
            choice.allow_consequences = true;
            submit();
            break;
        case 2:
            prompt_and_fill_keg( you, name, batch, choice, submit );
            break;
        case 3:
            if( stray ) {
                choice.action = ::keg::operation::recover;
                choice.batch = stray->uid().get_value();
                submit();
            }
            break;
        default:
            break;
    }
}

bool iexamine::pour_into_keg( map &here, const tripoint_bub_ms &pos, item &liquid, bool silent )
{
    const std::string liquid_name = silent ? std::string() : liquid.tname();
    if( !::keg::pour( here, pos, liquid ) ) {
        return false;
    }
    if( !silent ) {
        ccb::sim::messages::push( here.world(),  _( "You pour %1$s into the %2$s." ), liquid_name,
                                  here.name( pos ) );
    }
    return true;
}
