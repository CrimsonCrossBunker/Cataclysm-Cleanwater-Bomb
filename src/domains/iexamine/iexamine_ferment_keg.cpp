#include <cata_scope_helpers.h>
#include <item_uid.h>
#include <ret_val.h>
#include <safe_reference.h>
#include <tool_activity_target.h>
#include <type_id.h>
#include <algorithm>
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

#include "activity_actor_definitions.h"
#include "activity_handlers.h"
#include "ammo.h"
#include "arc_furnace.h"
#include "autoclave.h"
#include "avatar.h"
#include "basecamp.h"
#include "bionic_activation.h"
#include "bionics.h"
#include "bodypart.h"
#include "cached_options.h"
#include "calendar.h"
#include "cata_utility.h"
#include "charcoal_kiln.h"
#include "character.h"
#include "character_action_guard.h"
#include "color.h"
#include "condition.h"
#include "construction.h"
#include "coordinates.h"
#include "core/ui_prompt_hook.h"
#include "craft_command.h"
#include "craft_reservation.h"
#include "crafting.h"
#include "crafting_enums.h"
#include "creature.h"
#include "creature_tracker.h"
#include "damage.h"
#include "debug.h"
#include "deployed_furniture.h"
#include "dialogue.h"
#include "dialogue_helpers.h"
#include "effect.h"
#include "effect_on_condition.h"
#include "enums.h"
#include "event.h"
#include "event_bus.h"
#include "faction.h"
#include "farming.h"
#include "fermentation_vessel.h"
#include "field_type.h"
#include "finite_water.h"
#include "fireplace.h"
#include "flag.h"
#include "flat_set.h" // IWYU pragma: keep
#include "fungal_effects.h"
#include "furniture_reload.h"
#include "game.h"
#include "game_constants.h"
#include "game_inventory.h"
#include "handle_liquid.h"
#include "harvest.h"
#include "iexamine.h"
#include "input_context.h"
#include "input_enums.h"
#include "input_popup.h"
#include "inventory.h"
#include "item.h"
#include "item_components.h"
#include "item_consumption.h"
#include "item_location.h"
#include "item_source.h"
#include "item_unload.h"
#include "itype.h"
#include "tool_activity_target.h"
#include "terrain_examine.h"
#include "iuse.h"
#include "iuse_actor.h"
#include "keg.h"
#include "liquid_transfer.h"
#include "lua_platform_hooks.h"
#include "lua_platform_runtime.h"
#include "magic_teleporter_list.h"
#include "map.h"
#include "map_iterator.h"
#include "map_scale_constants.h"
#include "map_selector.h"
#include "mapdata.h"
#include "memory_fast.h"
#include "messages.h"
#include "mill.h"
#include "mission_companion.h"
#include "mp_client_conn.h"
#include "mp_inventory_activity.h"
#include "mtype.h"
#include "mutation.h"
#include "npc.h"
#include "npc_class.h"
#include "omdata.h"
#include "options.h"
#include "output.h"
#include "overmap.h"
#include "overmap_ui.h"
#include "overmapbuffer.h"
#include "pimpl.h"
#include "player_activity.h"
#include "point.h"
#include "recipe.h"
#include "requirements.h"
#include "rng.h"
#include "safecracking.h"
#include "smoking_rack.h"
#include "sounds.h"
#include "stook.h"
#include "string_formatter.h"
#include "talker.h"  // IWYU pragma: keep
#include "temp_crafting_inventory.h"
#include "tileray.h"
#include "timed_event.h"
#include "translation.h"
#include "translations.h"
#include "trap.h"
#include "try_parse_integer.h"
#include "ui_manager.h"
#include "uilist.h"
#include "uistate.h"
#include "units.h"
#include "units_utility.h"
#include "value_ptr.h"
#include "vehicle.h"
#include "vehicle_selector.h"
#include "vertical_movement.h"
#include "visitable.h"
#include "vpart_position.h"
#include "vpart_range.h"
#include "weather.h"
#include "weather_type.h"

#include "domains/iexamine/iexamine_internal.h"

namespace
{
using fermentation_vessel::operation;

void submit_vessel_command( Character &who, map &here, const fermentation_vessel::command &command )
{
    if( !who.is_avatar() || !cata_mp::client_fermentation_command( command ) ) {
        fermentation_vessel::execute( who, here, command );
    }
}

void examine_fermentation_vessel( Character &who, const tripoint_bub_ms &pos, bool closed,
                                  bool compost )
{
    map &here = get_map();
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
        item_location location( map_cursor( observed.target.position ), &it );
        if( !input && fermentation_vessel::accepts( vessel, it ) ) {
            input = location;
        }
        if( it.made_of( phase_id::LIQUID ) &&
            ( !closed || !fermentation_vessel::accepts( vessel, it ) ) ) {
            liquids.push_back( location );
        } else if( !it.made_of_from_type( phase_id::LIQUID ) &&
                   !fermentation_vessel::accepts( vessel, it ) ) {
            // Recover a stray object without emptying unrelated contents.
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
        auto command = fermentation_vessel::capture( who, here, pos, operation::finish, &*input );
        const time_duration remaining = fermentation_vessel::duration( vessel, *input ) - input->age();
        who.add_msg_if_player( compost ? _( "There's a tank of %s set to ferment there." ) :
                               _( "There's a vat of %s set to ferment there." ), input->tname() );
        if( remaining <= 0_turns ) {
            const std::string finish_prompt = compost ? _( "Finish fermenting?" ) : _( "Finish brewing?" );
            const std::optional<bool> finish_ans = who.is_avatar()
                                                   ? ccb::core::try_headless_confirm_yn( "iexamine::ferment_finish", finish_prompt )
                                                   : std::nullopt;
            if( ( finish_ans ? *finish_ans : who.query_yn( finish_prompt ) ) && still_there() ) {
                submit_vessel_command( who, here, command );
            }
        } else {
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
            if( compost && fermentation_vessel::gas_days_available( *input ) > 0 ) {
                const std::string biogas_prompt = _( "Gather biogas?  Can't stop once releasing started." );
                const std::optional<bool> biogas_ans = who.is_avatar()
                                                       ? ccb::core::try_headless_confirm_yn( "iexamine::ferment_biogas", biogas_prompt )
                                                       : std::nullopt;
                if( ( biogas_ans ? *biogas_ans : who.query_yn( biogas_prompt ) ) && still_there() ) {
                    command.action = operation::gather_gas;
                    submit_vessel_command( who, here, command );
                }
            }
        }
        return;
    }

    const auto drain = [&]() {
        if( liquids.empty() ) {
            return;
        }
        item_location source = liquids.front();
        if( liquids.size() > 1 ) {
            std::vector<std::string> choices;
            for( const item_location &liquid : liquids ) {
                choices.push_back( liquid->display_name() );
            }
            const std::string drain_title = _( "Which liquid do you want to remove?" );
            int index = UILIST_CANCEL;
            if( ccb::core::has_active_ui_prompt_hook() ) {
                std::vector<ccb::core::ui_prompt_option> options;
                options.reserve( choices.size() );
                for( size_t idx = 0; idx < choices.size(); ++idx ) {
                    options.push_back( {
                        static_cast<int>( idx ),
                        liquids[idx]->typeId().str(),
                        choices[idx],
                        true
                    } );
                }
                if( const std::optional<int> chosen = ccb::core::try_headless_choose(
                        "iexamine::ferment_drain_which", drain_title, options, true ) ) {
                    if( *chosen >= 0 && static_cast<size_t>( *chosen ) < liquids.size() ) {
                        index = *chosen;
                    }
                }
            } else {
                index = uilist( drain_title, choices );
            }
            if( index < 0 || static_cast<size_t>( index ) >= liquids.size() || !still_there() ) {
                return;
            }
            source = liquids[index];
        }
        if( !source ) {
            return;
        }
        auto command = fermentation_vessel::capture( who, here, pos, operation::drain, &*source );
        const auto choice = query_liquid_destination( *source, &*source, command.batch, true );
        if( !still_there() || !source || choice.kind == LD_NULL ||
            ( choice.kind == LD_CONSUME && !who.will_eat( *source, true ).success() ) ||
            !still_there() ) {
            return;
        }
        command.destination = choice;
        submit_vessel_command( who, here, command );
    };
    if( closed || ( !contents.empty() && ( !input || contents.size() != 1 ) ) ) {
        drain();
        return;
    }

    auto command = fermentation_vessel::capture( who, here, pos, operation::deposit,
        input ? &*input : nullptr );
    std::map<itype_id, std::vector<item_source>> supplies;
    const auto carried = compost ? who.cache_get_items_with( "is_compostable", &item::is_compostable ) :
                         who.cache_get_items_with( "is_brewable", &item::is_brewable );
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
        const std::string action_title = _( "Select an action" );
        const std::string opt_add = string_format(
                                        compost ? _( "Add more %s to the tank" ) : _( "Add more %s to the vat" ), name );
        const std::string opt_remove = string_format(
                                           compost ? _( "Remove %s from the tank" ) : _( "Remove %s from the vat" ), name );
        const std::string opt_start = compost ? _( "Start anaerobic digestion" ) :
                                      _( "Start fermenting cycle" );
        int ret = UILIST_CANCEL;
        if( ccb::core::has_active_ui_prompt_hook() ) {
            const std::vector<ccb::core::ui_prompt_option> options = {
                { add_input, "add_input", opt_add, !supplies.empty() },
                { remove_input, "remove_input", opt_remove, !liquids.empty() },
                { start, "start", opt_start, true },
            };
            if( const std::optional<int> chosen = ccb::core::try_headless_choose(
                    "iexamine::ferment_action", action_title, options, true ) ) {
                for( const ccb::core::ui_prompt_option &opt : options ) {
                    if( opt.enabled && opt.retval == *chosen ) {
                        ret = *chosen;
                        break;
                    }
                }
            }
        } else {
            uilist choices;
            choices.text = action_title;
            choices.addentry( add_input, !supplies.empty(), MENU_AUTOASSIGN, "%s", opt_add );
            choices.addentry( remove_input, !liquids.empty(), MENU_AUTOASSIGN, "%s", opt_remove );
            choices.addentry( start, true, MENU_AUTOASSIGN, "%s", opt_start );
            choices.query();
            ret = choices.ret;
        }
        if( !still_there() || !input ) {
            return;
        }
        if( ret == remove_input ) {
            drain();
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
            const std::string choose_title = compost ? _( "What do you want to use as biomass?" ) :
                                             _( "Use which brew?" );
            if( ccb::core::has_active_ui_prompt_hook() ) {
                index = UILIST_CANCEL;
                std::vector<ccb::core::ui_prompt_option> options;
                options.reserve( names.size() );
                for( size_t idx = 0; idx < names.size(); ++idx ) {
                    options.push_back( {
                        static_cast<int>( idx ),
                        types[idx].str(),
                        names[idx],
                        true
                    } );
                }
                if( const std::optional<int> chosen = ccb::core::try_headless_choose(
                        "iexamine::ferment_choose_input", choose_title, options, true ) ) {
                    if( *chosen >= 0 && static_cast<size_t>( *chosen ) < types.size() ) {
                        index = *chosen;
                    }
                }
            } else {
                index = uilist( choose_title, names );
            }
        } else {
            const std::string set_prompt = string_format(
                                               compost ? _( "Set %s in the tank?" ) : _( "Set %s in the vat?" ),
                                               names.front() );
            const std::optional<bool> set_ans = who.is_avatar()
                                                ? ccb::core::try_headless_confirm_yn( "iexamine::ferment_set_input", set_prompt )
                                                : std::nullopt;
            if( set_ans ? !*set_ans : !who.query_yn( set_prompt ) ) {
                return;
            }
        }
        if( index < 0 || static_cast<size_t>( index ) >= types.size() || !still_there() ) {
            return;
        }
        command.supplies = std::move( supplies.at( types[index] ) );
    }
    const std::string start_prompt = compost ? _( "Start anaerobic digestion?" ) :
                                     _( "Start fermenting cycle?" );
    const std::optional<bool> start_ans = who.is_avatar()
                                          ? ccb::core::try_headless_confirm_yn( "iexamine::ferment_start_after_deposit", start_prompt )
                                          : std::nullopt;
    command.start_after_deposit = start_ans ? *start_ans : who.query_yn( start_prompt );
    if( still_there() ) {
        submit_vessel_command( who, here, command );
    }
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

bool iexamine::has_keg( const tripoint_bub_ms &pos )
{
    return ::keg::capacity( get_map(), pos ) > 0_ml;
}

void iexamine::keg( Character &you, const tripoint_bub_ms &examp )
{
    map &here = get_map();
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
        if( still_there() && ( !you.is_avatar() || !cata_mp::client_keg_command( choice ) ) ) {
            ::keg::execute( you, here, choice, false );
        }
    };
    std::vector<item_location> batches;
    item_location stray;
    for( item &entry : here.i_at( examp ) ) {
        if( entry.made_of_from_type( phase_id::LIQUID ) ) {
            if( entry.charges > 0 ) {
                batches.emplace_back( map_cursor( choice.target.position ), &entry );
            }
        } else if( !stray ) {
            stray = item_location( map_cursor( choice.target.position ), &entry );
        }
    }
    item_location batch;
    if( !batches.empty() ) {
        size_t index = 0;
        if( batches.size() > 1 ) {
            std::vector<std::string> names;
            for( const item_location &liquid : batches ) {
                names.push_back( liquid->tname() );
            }
            const std::string title = _( "Which liquid?" );
            int selected = UILIST_CANCEL;
            if( ccb::core::has_active_ui_prompt_hook() ) {
                std::vector<ccb::core::ui_prompt_option> options;
                options.reserve( names.size() );
                for( size_t i = 0; i < names.size(); ++i ) {
                    options.push_back( {
                        static_cast<int>( i ),
                        batches[i]->typeId().str(),
                        names[i],
                        true
                    } );
                }
                if( const std::optional<int> chosen = ccb::core::try_headless_choose(
                        "iexamine::keg_which_liquid", title, options, true ) ) {
                    if( *chosen >= 0 && static_cast<size_t>( *chosen ) < batches.size() ) {
                        selected = *chosen;
                    }
                }
            } else {
                selected = uilist( title, names );
            }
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

    const auto fill = [&]() {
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
            std::vector<itype_id> supply_types;
            for( const auto &entry : supplies ) {
                supply_types.push_back( entry.first );
                names.push_back( item::nname( entry.first ) );
            }
            const std::string title = _( "Store which liquid?" );
            int index = UILIST_CANCEL;
            if( ccb::core::has_active_ui_prompt_hook() ) {
                std::vector<ccb::core::ui_prompt_option> options;
                options.reserve( names.size() );
                for( size_t i = 0; i < names.size(); ++i ) {
                    options.push_back( {
                        static_cast<int>( i ),
                        supply_types[i].str(),
                        names[i],
                        true
                    } );
                }
                if( const std::optional<int> chosen = ccb::core::try_headless_choose(
                        "iexamine::keg_store_liquid", title, options, true ) ) {
                    if( *chosen >= 0 && static_cast<size_t>( *chosen ) < supplies.size() ) {
                        index = *chosen;
                    }
                }
            } else {
                index = uilist( title, names );
            }
            if( index < 0 || static_cast<size_t>( index ) >= supplies.size() ) {
                return;
            }
            std::advance( selected, index );
        } else if( !batch ) {
            const std::string fill_prompt = string_format(
                                                _( "Fill the %1$s with %2$s?" ), name, item::nname( selected->first ) );
            const std::optional<bool> fill_ans = you.is_avatar()
                                                 ? ccb::core::try_headless_confirm_yn( "iexamine::keg_fill", fill_prompt )
                                                 : std::nullopt;
            if( fill_ans ? !*fill_ans : !you.query_yn( fill_prompt ) ) {
                return;
            }
        }
        choice.action = ::keg::operation::fill;
        choice.supplies = std::move( selected->second );
        submit();
    };

    if( !batch && !stray ) {
        fill();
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
    int ret = UILIST_CANCEL;
    if( ccb::core::has_active_ui_prompt_hook() ) {
        std::vector<ccb::core::ui_prompt_option> options;
        if( batch ) {
            options.push_back( {
                0, "dispense",
                string_format( _( "Dispense or dump %s" ), batch->tname() ),
                liquid
            } );
            options.push_back( {
                1, "drink",
                _( "Have a drink" ),
                liquid && batch->is_food()
            } );
        }
        options.push_back( {
            2, batch ? "refill" : "fill",
            batch ? _( "Refill" ) : _( "Fill" ),
            can_refill
        } );
        if( stray ) {
            options.push_back( {
                3, "remove",
                string_format( _( "Remove %s" ), stray->tname() ),
                true
            } );
        }
        if( const std::optional<int> chosen = ccb::core::try_headless_choose(
                "iexamine::keg_menu", menu_text, options, true ) ) {
            for( const ccb::core::ui_prompt_option &opt : options ) {
                if( opt.enabled && opt.retval == *chosen ) {
                    ret = *chosen;
                    break;
                }
            }
        }
    } else {
        uilist menu;
        menu.text = menu_text;
        if( batch ) {
            menu.addentry( 0, liquid, MENU_AUTOASSIGN, _( "Dispense or dump %s" ), batch->tname() );
            menu.addentry( 1, liquid && batch->is_food(), MENU_AUTOASSIGN, _( "Have a drink" ) );
        }
        menu.addentry( 2, can_refill,
                       MENU_AUTOASSIGN, batch ? _( "Refill" ) : _( "Fill" ) );
        if( stray ) {
            menu.addentry( 3, true, MENU_AUTOASSIGN, _( "Remove %s" ), stray->tname() );
        }
        menu.query();
        ret = menu.ret;
    }
    if( !still_there() ) {
        return;
    }
    switch( ret ) {
        case 0:
            if( batch ) {
                choice.action = ::keg::operation::dispense;
                choice.destination = query_liquid_destination( *batch, batch.get_item(), choice.batch, false );
                if( choice.destination->kind != LD_NULL ) {
                    submit();
                }
            }
            break;
        case 1:
            if( !batch ) {
                break;
            }
            if( you.is_avatar() && cata_mp::is_client_mode() ) {
                const restore_on_out_of_scope restore_rng( rng_get_engine() );
                if( !you.will_eat( *batch, true ).success() ) {
                    break;
                }
            }
            choice.action = ::keg::operation::drink;
            choice.allow_consequences = true;
            submit();
            break;
        case 2:
            fill();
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

bool iexamine::pour_into_keg( const tripoint_bub_ms &pos, item &liquid, bool silent )
{
    map &here = get_map();
    const std::string liquid_name = silent ? std::string() : liquid.tname();
    if( !::keg::pour( here, pos, liquid ) ) {
        return false;
    }
    if( !silent ) {
        add_msg( _( "You pour %1$s into the %2$s." ), liquid_name, here.name( pos ) );
    }
    return true;
}
