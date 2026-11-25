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

static const itype_id itype_charcoal( "charcoal" );

using ccb::internal::iexamine_split::pick_firestarter_and_fire;
using ccb::internal::iexamine_split::submit_smoking_rack_choice;

static std::optional<comp_selection<item_comp>> choose_mill_input(
    Character &who, map &here, units::volume remaining )
{
    const restore_on_out_of_scope restore_rng( rng_get_engine() );
    const character_action_guard lifetime( who );
    const auto context = here.get_context_reference();
    const tripoint_abs_ms origin = who.pos_abs();
    const auto filter = [&]( const item & entry ) {
        return mill::accepts( entry ) && entry.is_owned_by( who, true ) &&
               !craft_reservation::contains_reserved( entry );
    };
    temp_crafting_inventory combined = who.crafting_inventory();
    combined.remove_items_with( [&]( const item & entry ) {
        return !filter( entry );
    } );

    const std::string menu_title = _( "Load mill with what kind of product?" );
    std::vector<item_comp> choices;
    std::vector<std::string> choice_labels;
    std::set<itype_id> listed;
    for( const item *entry : combined.items_with( []( const item & ) {
    return true;
} ) ) {
        const itype_id &type = entry->typeId();
        if( !listed.insert( type ).second ) {
            continue;
        }
        const int available = entry->count_by_charges() ? combined.charges_of( type ) :
                              combined.amount_of( type );
        const units::volume unit_volume = entry->base_volume();
        const int fitting = unit_volume > 0_ml ? std::min<int>( available, remaining / unit_volume ) :
                            available;
        choice_labels.push_back( string_format( "%d %s", available, item::nname( type, available ) ) );
        choices.emplace_back( type, fitting );
    }
    if( choices.empty() ) {
        who.add_msg_if_player( _( "You don't have any products that can be milled." ) );
        return std::nullopt;
    }
    int menu_ret = UILIST_CANCEL;
    if( ccb::core::has_active_ui_prompt_hook() ) {
        std::vector<ccb::core::ui_prompt_option> options;
        options.reserve( choices.size() );
        for( size_t i = 0; i < choices.size(); ++i ) {
            options.push_back( {
                static_cast<int>( i ),
                choices[i].type.str(),
                choice_labels[i],
                choices[i].count > 0
            } );
        }
        if( const std::optional<int> chosen = ccb::core::try_headless_choose(
                "iexamine::mill_input", menu_title, options, true ) ) {
            if( *chosen >= 0 && static_cast<size_t>( *chosen ) < choices.size() &&
                choices[*chosen].count > 0 ) {
                menu_ret = *chosen;
            }
        }
    } else {
        uilist menu;
        menu.text = menu_title;
        for( size_t i = 0; i < choices.size(); ++i ) {
            menu.addentry( static_cast<int>( i ), choices[i].count > 0, MENU_AUTOASSIGN,
                           "%s", choice_labels[i] );
        }
        menu.query();
        menu_ret = menu.ret;
    }
    if( !lifetime || !context || who.pos_abs() != origin ||
        menu_ret < 0 || static_cast<size_t>( menu_ret ) >= choices.size() ) {
        return std::nullopt;
    }
    item_comp choice = choices[menu_ret];
    int amount = choice.count;
    const std::string qty_prompt = string_format( _( "Insert how many %s into the mill?" ),
        item::nname( choice.type, choice.count ) );
    bool got_amount = false;
    if( ccb::core::has_active_ui_prompt_hook() ) {
        const std::optional<double> val = ccb::core::try_headless_number_input(
                                              "iexamine::mill_amount", qty_prompt,
                                              static_cast<double>( amount ) );
        if( val && std::isfinite( *val ) && *val >= 0.0 &&
            *val <= static_cast<double>( INT_MAX ) ) {
            amount = static_cast<int>( *val );
            got_amount = true;
        }
    } else {
        got_amount = query_int( amount, true, "%s", qty_prompt );
    }
    if( !got_amount || !lifetime || !context ||
        who.pos_abs() != origin || amount <= 0 ) {
        return std::nullopt;
    }
    if( amount > choice.count ) {
        who.add_msg_if_player( m_info, _( "You can't place that many." ) );
        return std::nullopt;
    }
    choice.count = amount;
    temp_crafting_inventory nearby;
    nearby.form_from_map( who.pos_bub( here ), pickup_range, &who );
    const auto selected = who.select_item_component( { choice }, 1, nearby, true, filter );
    if( selected.use_from == usage_from::cancel || !lifetime || !context || who.pos_abs() != origin ) {
        return std::nullopt;
    }
    return selected;
}

void iexamine::quern_examine( Character &who, const tripoint_bub_ms &tile )
{
    map &here = get_map();
    if( !mill::can_operate( who, here, tile ) ) {
        return;
    }
    mill::command choice = mill::inspect( who, here, tile );
    const auto dispatch = [&]() {
        if( !who.is_avatar() || !cata_mp::client_mill_command( choice ) ) {
            mill::execute( who, here, choice );
        }
    };
    if( mill::needs_recovery( here, tile ) ) {
        choice.action = mill::operation::recover;
        dispatch();
        return;
    }

    const bool active = mill::is_active( here, tile );
    time_duration time_left = 0_turns;
    units::volume occupied = 0_ml;
    for( const item &entry : here.i_at( tile ) ) {
        if( entry.typeId() == mill::clock_type ) {
            time_left = time_duration::from_turns( entry.item_counter );
        } else {
            occupied += entry.volume();
        }
    }
    const bool empty = choice.contents.empty();
    const units::volume remaining = mill::capacity - occupied;

    const std::string menu_title = _( "What to do with the mill?" );
    struct quern_entry {
        int retval = 0;
        bool enabled = true;
        int hotkey = -1;
        std::string id;
        std::string label;
        std::string desc;
    };
    std::vector<quern_entry> entries;
    entries.push_back( { 0, true, 'i', "inspect", _( "Inspect mill" ), "" } );
    if( active ) {
        entries.push_back( {
            4, true, 'x', "stop", _( "Apply brake to mill" ),
            _( "Applying the brake will stop milling process." )
        } );
    } else {
        entries.push_back( {
            1, !empty, 'r', "start", _( "Remove brake and start milling" ),
            string_format( _( "Remove brake and start milling, milling will take about %s." ),
            to_string( mill::duration ) )
        } );
        entries.push_back( {
            2, remaining > 0_ml, 'p', "load",
            remaining <= 0_ml ? _( "Insert products for milling… mill is full" ) :
            string_format( _( "Insert products for milling… remaining capacity is %s %s" ),
                           format_volume( remaining ), volume_units_abbr() ),
            _( "Fill the mill with starchy products such as wheat, barley or oats." )
        } );
        entries.push_back( { 3, !empty, 'e', "unload", _( "Remove products from mill" ), "" } );
    }
    const character_action_guard lifetime( who );
    const auto context = here.get_context_reference();
    int ret = UILIST_CANCEL;
    if( ccb::core::has_active_ui_prompt_hook() ) {
        std::vector<ccb::core::ui_prompt_option> options;
        options.reserve( entries.size() );
        for( const quern_entry &entry : entries ) {
            options.push_back( { entry.retval, entry.id, entry.label, entry.enabled } );
        }
        if( const std::optional<int> chosen = ccb::core::try_headless_choose(
                "iexamine::quern", menu_title, options, true ) ) {
            for( const quern_entry &entry : entries ) {
                if( entry.enabled && entry.retval == *chosen ) {
                    ret = *chosen;
                    break;
                }
            }
        }
    } else {
        uilist menu;
        menu.text = menu_title;
        menu.desc_enabled = true;
        for( const quern_entry &entry : entries ) {
            if( entry.desc.empty() ) {
                menu.addentry( entry.retval, entry.enabled, entry.hotkey, "%s", entry.label );
            } else {
                menu.addentry_desc( entry.retval, entry.enabled, entry.hotkey, entry.label, entry.desc );
            }
        }
        menu.query();
        ret = menu.ret;
    }
    if( !lifetime || !context || who.pos_abs() != choice.origin ) {
        return;
    }
    switch( ret ) {
        case 0: {
            const restore_on_out_of_scope restore_rng( rng_get_engine() );
            std::string details = colorize( active ? _( "There's a mill here.  It is turning and milling." ) :
                                            _( "There's a mill here." ), c_green ) + "\n";
            if( active && time_left > 0_turns ) {
                details += string_format( _( "It should take about %s to finish milling." ),
                                          to_string_clipped( time_left ) ) + "\n";
            }
            details += colorize( _( "You inspect its contents and find: " ), c_green ) + "\n\n";
            const map_stack contents = here.i_at( tile );
            if( contents.empty() ) {
                details += _( "…that it is empty." );
            }
            for( const item &entry : contents ) {
                if( entry.typeId() != mill::clock_type ) {
                    details += "-> " + entry.display_name() + "\n";
                }
            }
            if( !ccb::core::try_headless_notify_popup( "iexamine::quern_inspect", details ) ) {
                popup( details, PF_NONE );
            } else {
                add_msg( m_info, "%s", details );
            }
            return;
        }
        case 1:
            choice.action = mill::operation::start;
            break;
        case 2:
            choice.action = mill::operation::load;
            choice.input = choose_mill_input( who, here, remaining );
            if( !choice.input ) {
                return;
            }
            break;
        case 3:
            choice.action = mill::operation::unload;
            break;
        case 4:
            choice.action = mill::operation::stop;
            break;
        default:
            return;
    }
    dispatch();
}

void iexamine::smoker_options( Character &you, const tripoint_bub_ms &examp )
{
    map &here = get_map();
    using smoking_rack::operation;
    const bool remote = you.is_avatar() && cata_mp::is_client_mode();
    if( smoking_rack::needs_recovery( here, examp ) ) {
        if( remote ) {
            submit_smoking_rack_choice( you, here, smoking_rack::capture( you, here, examp,
                    operation::recover ) );
            return;
        }
        smoking_rack::reconcile( here, examp );
    }
    const furn_id f = here.furn( examp );
    const bool active = smoking_rack::is_active( f );
    const bool portable = smoking_rack::is_portable( f );
    if( !active && !smoking_rack::is_idle( f ) ) {
        return;
    }
    const character_action_guard lifetime( you );
    const auto context = here.get_context_reference();
    const auto observed = smoking_rack::capture( you, here, examp, operation::recover );
    const auto still_at_rack = [&]() {
        return lifetime && context && you.pos_abs() == observed.origin &&
               observed.target.matches( here ) &&
               smoking_rack::capture( you, here, examp, operation::recover ).batch == observed.batch;
    };
    const auto submit = [&]( operation action ) {
        if( still_at_rack() ) {
            submit_smoking_rack_choice( you, here, smoking_rack::capture( you, here, examp, action ) );
        }
    };
    const map_stack items_here = here.i_at( examp );

    time_duration time_left = 0_turns;
    int hours_left = 0;
    int minutes_left = 0;
    units::volume f_volume = 0_ml;
    bool f_check = false;

    for( const item &it : items_here ) {
        if( it.is_food() ) {
            f_check = true;
            f_volume += it.volume();
        }
        if( active && smoking_rack::is_embers( it ) ) {
            time_left = time_duration::from_turns( it.item_counter );
            hours_left = to_hours<int>( time_left );
            minutes_left = to_minutes<int>( time_left ) + 1;
        }
    }

    const units::volume capacity = smoking_rack::food_capacity( f );
    const auto remaining_capacity = capacity - f_volume;
    const bool empty = f_volume == 0_ml;
    const bool full = remaining_capacity <= 0_ml;
    const bool has_coal_in_inventory = you.crafting_inventory().charges_of( itype_charcoal ) > 0;
    const int coal_charges = count_charges_in_list( item::find_type( itype_charcoal ), items_here );
    const int need_charges = smoking_rack::fuel_required( f_volume );
    const int max_charges = smoking_rack::fuel_capacity( f );
    const bool has_coal = coal_charges > 0;
    const bool has_enough_coal = coal_charges >= need_charges;

    const std::string menu_title = _( "What to do with the smoking rack:" );
    struct smoker_entry {
        int retval = 0;
        bool enabled = true;
        int hotkey = -1;
        std::string id;
        std::string label;
        bool has_desc = false;
        std::string desc;
    };
    std::vector<smoker_entry> entries;
    entries.push_back( { 0, true, 'i', "inspect", _( "Inspect smoking rack" ), false, "" } );

    if( !active ) {
        entries.push_back( {
            1, !empty && has_enough_coal, 'l', "light",
            empty ?  _( "Light up and smoke food… insert some food for smoking first" ) :
            !has_enough_coal ? string_format(
            _( "Light up and smoke food… need extra %d charges of charcoal" ),
            need_charges - coal_charges ) :
            _( "Light up and smoke food" ),
            true,
            _( "Light up the smoking rack and start smoking.  Smoking will take about 6 hours." )
        } );
        entries.push_back( {
            2, !full, 'f', "load_food",
            full ? _( "Insert food for smoking… smoking rack is full" ) :
            string_format( _( "Insert food for smoking… remaining capacity is %s %s" ),
            format_volume( remaining_capacity ), volume_units_abbr() ),
            true,
            _( "Fill the smoking rack with raw meat, fish or sausages for smoking or fruit or vegetable or smoked meat for drying." )
        } );
        if( portable ) {
            entries.push_back( { 8, true, 'z', "disassemble", _( "Disassemble the smoking rack" ), true, "" } );
        }

        if( f_check ) {
            entries.push_back( { 4, f_check, 'e', "remove_food", _( "Remove food from smoking rack" ), false, "" } );
        }

        entries.push_back( {
            3, has_coal_in_inventory && coal_charges < max_charges, 'r', "load_fuel",
            !has_coal_in_inventory ? _( "Reload with charcoal… you don't have any" ) :
            ( coal_charges >= max_charges ? _( "Reload with charcoal… at maximum capacity" ) :
              _( "Reload with charcoal" ) ),
            true,
            string_format(
                _( "You need %d charges of charcoal for %s %s of food.  Minimal amount of charcoal is %d charges." ),
                smoking_rack::fuel_per_liter, format_volume( 1_liter ), volume_units_long(),
                smoking_rack::minimum_fuel )
        } );

    } else {
        entries.push_back( {
            7, true, 'x', "quench",
            _( "Quench burning charcoal" ),
            true,
            _( "Quenching will stop smoking process, but also destroy all used charcoal." )
        } );
    }

    if( has_coal ) {
        entries.push_back( {
            5, true, 'c', "remove_fuel",
            active ? string_format( _( "Rake out %d excess charges of charcoal from smoking rack" ),
            coal_charges ) :
            string_format( _( "Remove %d charges of charcoal from smoking rack" ), coal_charges ),
            false, ""
        } );
    }

    int smenu_ret = UILIST_CANCEL;
    if( ccb::core::has_active_ui_prompt_hook() ) {
        std::vector<ccb::core::ui_prompt_option> options;
        options.reserve( entries.size() );
        for( const smoker_entry &entry : entries ) {
            options.push_back( { entry.retval, entry.id, entry.label, entry.enabled } );
        }
        if( const std::optional<int> chosen = ccb::core::try_headless_choose(
                "iexamine::smoker", menu_title, options, true ) ) {
            for( const smoker_entry &entry : entries ) {
                if( entry.enabled && entry.retval == *chosen ) {
                    smenu_ret = *chosen;
                    break;
                }
            }
        }
    } else {
        uilist smenu;
        smenu.text = menu_title;
        smenu.desc_enabled = true;
        for( const smoker_entry &entry : entries ) {
            if( entry.has_desc ) {
                smenu.addentry_desc( entry.retval, entry.enabled, entry.hotkey, entry.label, entry.desc );
            } else {
                smenu.addentry( entry.retval, entry.enabled, entry.hotkey, "%s", entry.label );
            }
        }
        smenu.query();
        smenu_ret = smenu.ret;
    }
    if( !still_at_rack() ) {
        return;
    }

    switch( smenu_ret ) {
        case 0: { //inspect smoking rack
            std::string pop;
            if( active ) {
                pop += colorize( _( "There's a smoking rack here.  It is lit and smoking." ), c_green ) + "\n";
                if( time_left > 0_turns ) {
                    if( minutes_left > 60 ) {
                        pop += string_format( n_gettext( "It will finish smoking in about %d hour.",
                                                         "It will finish smoking in about %d hours.",
                                                         hours_left ), hours_left ) + "\n\n";
                    } else if( minutes_left > 30 ) {
                        pop += _( "It will finish smoking in less than an hour." ) + std::string( "\n" );
                    } else {
                        pop += string_format( n_gettext( "It should take about %d minute to finish smoking.",
                                                         "It should take about %d minutes to finish smoking.",
                                                         minutes_left ), minutes_left ) + "\n ";
                    }
                }
            } else {
                pop += colorize( _( "There's a smoking rack here." ), c_green ) + "\n";
            }
            pop += colorize( _( "You inspect its contents and find: " ), c_green ) + "\n";
            if( items_here.empty() ) {
                pop += _( "…that it is empty." );
            } else {
                for( const item &it : items_here ) {
                    if( smoking_rack::is_embers( it ) ) {
                        pop += "\n" + colorize( _( "You see some smoldering embers there." ), c_red ) + "\n";
                        continue;
                    }
                    pop += "-> " + it.display_name() + "\n";
                }
            }
            if( !ccb::core::try_headless_notify_popup( "iexamine::smoker_inspect", pop ) ) {
                popup( pop, PF_NONE );
            } else {
                add_msg( m_info, "%s", pop );
            }
            break;
        }
        case 1:
            if( !active && ( remote || smoking_rack::prepare( you, here, examp, true ) ==
                             smoking_rack::preparation::ready ) ) {
                pick_firestarter_and_fire( you, examp, firestarter_actor::start_type::SMOKER );
            }
            break;
        case 2: {
            const drop_locations selected = game_menus::inv::smoke_food( you, capacity, f_volume );
            if( !still_at_rack() ) {
                return;
            }
            auto command = observed;
            command.action = operation::load_food;
            for( const auto &selection : selected ) {
                if( selection.first ) {
                    command.items.push_back( { capture_item_source( you, selection.first ), selection.second } );
                }
            }
            if( !command.items.empty() ) {
                submit_smoking_rack_choice( you, here, command );
            }
            break;
        }
        case 3: {
            const itype *type = f->crafting_pseudo_item_type();
            if( !type ) {
                return;
            }
            item pseudo( type );
            item_location target( map_cursor( observed.target.position ), &pseudo );
            const item::reload_option selected = game_menus::inv::select_ammo( you, target );
            if( !still_at_rack() || !selected || selected.ammo->typeId() != itype_charcoal ) {
                return;
            }
            const int maximum = std::min( selected.qty(), max_charges - coal_charges );
            int quantity = maximum;
            const item_source source = capture_item_source( you, selected.ammo );
            if( maximum > 0 ) {
                const std::string qty_prompt = string_format(
                                                   _( "Put how many of the %s into the %s?" ),
                                                   itype_charcoal->nname( maximum ), f->name() );
                bool got_qty = false;
                if( ccb::core::has_active_ui_prompt_hook() ) {
                    const std::optional<double> val = ccb::core::try_headless_number_input(
                                                          "iexamine::smoker_charcoal_qty", qty_prompt,
                                                          static_cast<double>( quantity ) );
                    if( val && std::isfinite( *val ) && *val >= 0.0 &&
                        *val <= static_cast<double>( INT_MAX ) ) {
                        quantity = static_cast<int>( *val );
                        got_qty = true;
                    }
                } else {
                    got_qty = query_int( quantity, true, "%s", qty_prompt );
                }
                if( got_qty && still_at_rack() && quantity > 0 && quantity <= maximum ) {
                    auto command = observed;
                    command.action = operation::load_fuel;
                    command.items.push_back( { source, quantity } );
                    submit_smoking_rack_choice( you, here, command );
                }
            }
            break;
        }
        case 4:
            submit( operation::remove_food );
            break;
        case 5:
            submit( operation::remove_fuel );
            break;
        default:
            add_msg( m_info, _( "Never mind." ) );
            break;
        case 7:
            submit( operation::quench );
            break;
        case 8:
            deployed_furniture( you, examp );
            break;
    }
}
