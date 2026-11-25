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
#include "cursesdef.h"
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

static const itype_id itype_cash_card( "cash_card" );

/**
 * Nothing player can interact with here.
 */
void iexamine::none( Character &/*p*/, const tripoint_bub_ms &examp )
{
    add_msg( _( "That is a %s." ), get_map().name( examp ) );
}

bool iexamine::always_false( const tripoint_bub_ms &/*examp*/ )
{
    return false;
}

bool iexamine::false_and_debugmsg( const tripoint_bub_ms &examp )
{
    debugmsg( "Called false_and_debugmsg on %s - was a terrain with an actor configured incorrectly?",
              get_map().tername( examp ) );
    return false;
}

bool iexamine::always_true( const tripoint_bub_ms &/*examp*/ )
{
    return true;
}

bool iexamine::harvestable_now( const tripoint_bub_ms &examp )
{
    const harvest_id hid = get_map().get_harvest( examp );
    return !hid->is_null() && !hid->empty();
}

/**
 * Generates vending machine UI and allows players to purchase contained items with a cash card.
 */
void iexamine::vending( Character &you, const tripoint_bub_ms &examp )
{
    map &here = get_map();

    constexpr int moves_cost = to_moves<int>( 5_seconds );
    int money = you.charges_of( itype_cash_card );
    map_stack vend_items = here.i_at( examp );

    bool use_bank = here.has_flag_furn( "BANK_NETWORKED", examp );

    if( use_bank ) {
        money = you.cash + you.charges_of( itype_cash_card );
    }

    if( vend_items.empty() ) {
        add_msg( m_info, _( "The vending machine is empty." ) );
        return;
    }

    if( !money ) {
        const std::string msg = _( "You need some money on a cash card to buy things." );
        if( !ccb::core::try_headless_notify_popup( "iexamine::vending_no_money", msg ) ) {
            popup( msg );
        } else {
            add_msg( m_info, msg );
        }
    }

    bool used_machine = false;

    // Collate identical items.
    // First, build a map {item::tname} => {item_it, item_it, item_it...}
    using iterator_t = decltype( std::begin( vend_items ) ); // map_stack::iterator doesn't exist.

    std::map<std::string, std::vector<iterator_t>> item_map;
    for( auto it = std::begin( vend_items ); it != std::end( vend_items ); ++it ) {
        // |# {name}|
        // 123      4
        std::string suffix = it->count() > 1 ? string_format( " (%d)", it->count() ) : "";
        item_map[it->tname() + suffix].push_back( it );
    }

    // Next, put pointers to the pairs in the map in a vector to allow indexing.
    std::vector<std::map<std::string, std::vector<iterator_t>>::value_type *> item_list;
    item_list.reserve( item_map.size() );
    for( auto &pair : item_map ) {
        item_list.emplace_back( &pair );
    }

    if( ccb::core::has_active_ui_prompt_hook() ) {
        while( !item_list.empty() ) {
            std::vector<ccb::core::ui_prompt_option> options;
            options.reserve( item_list.size() );
            for( size_t i = 0; i < item_list.size(); ++i ) {
                const auto &elem = item_list[i];
                const int iprice = elem->second.back()->price( false );
                const std::string label = string_format( "%d x %s (%s)",
                    static_cast<int>( elem->second.size() ),
                    elem->first, format_money( iprice ) );
                options.push_back( {
                    static_cast<int>( i ),
                    elem->second.back()->typeId().str(),
                    label,
                    iprice <= money
                } );
            }
            const std::string title = string_format( _( "Money left: %s" ), format_money( money ) );
            const std::optional<int> chosen = ccb::core::try_headless_choose(
                                                  "iexamine::vending", title, options, true );
            if( !chosen || *chosen < 0 || static_cast<size_t>( *chosen ) >= item_list.size() ) {
                break;
            }
            const int idx = *chosen;
            auto &cur_items = item_list[static_cast<size_t>( idx )]->second;
            auto &cur_item = cur_items.back();
            const int iprice = cur_item->price( false );
            if( iprice > money ) {
                const std::string msg = _( "You can't afford that item." );
                ccb::core::try_headless_notify_popup( "iexamine::vending_cant_afford", msg );
                add_msg( m_info, msg );
                break;
            }

            if( !used_machine ) {
                used_machine = true;
                you.mod_moves( -moves_cost );
            }

            money -= iprice;
            if( iprice < you.charges_of( itype_cash_card ) ) {
                you.use_charges( itype_cash_card, iprice );
            } else if( use_bank ) {
                you.cash -= iprice;
            }
            you.i_add_or_drop( *cur_item );

            vend_items.erase( cur_item );
            cur_items.pop_back();
            if( !cur_items.empty() ) {
                continue;
            }

            item_list.erase( std::begin( item_list ) + idx );
            if( item_list.empty() ) {
                add_msg( _( "With a beep, the empty vending machine shuts down." ) );
                return;
            }
        }
        return;
    }

    int w_items_w = 0;
    int w_info_w = 0;
    int list_lines = 0;
    int lines_above = 0;
    int lines_below = 0;
    constexpr int first_item_offset = 3; // header size

    catacurses::window w;
    catacurses::window w_item_info;

    ui_adaptor ui;
    ui.on_screen_resize( [&]( ui_adaptor & ui ) {
        const point padding( std::max( 0, TERMX - FULL_SCREEN_WIDTH ) / 4, std::max( 0,
                TERMY - FULL_SCREEN_HEIGHT ) / 6 );
        const int window_h   = FULL_SCREEN_HEIGHT + std::max( 0, TERMY - FULL_SCREEN_HEIGHT ) * 2 / 3;
        const int window_w   = FULL_SCREEN_WIDTH + std::max( 0, TERMX - FULL_SCREEN_WIDTH ) / 2;
        w_items_w  = window_w / 2;
        w_info_w   = window_w - w_items_w;
        list_lines = window_h - 4; // minus for header and footer

        lines_above = list_lines / 2;                  // lines above the selector
        lines_below = list_lines / 2 + list_lines % 2; // lines below the selector

        w = catacurses::newwin( window_h, w_items_w,
                                padding );
        w_item_info = catacurses::newwin( window_h, w_info_w,
                                          padding + point( w_items_w, 0 ) );

        ui.position( padding, point( window_w, window_h ) );
    } );
    ui.mark_resize();

    input_context ctxt( "VENDING_MACHINE" );
    ctxt.register_navigate_ui_list();
    ctxt.register_action( "SCROLL_ITEM_INFO_UP" );
    ctxt.register_action( "SCROLL_ITEM_INFO_DOWN" );
    ctxt.register_action( "CONFIRM" );
    ctxt.register_action( "QUIT" );
    ctxt.register_action( "HELP_KEYBINDINGS" );

    int cur_pos = 0;
    int item_info_scroll_pos = 0;
    const int &item_info_scroll_delta = list_lines;

    ui.on_redraw( [&]( const ui_adaptor & ) {
        const int num_items = item_list.size();
        const int page_size = std::min( num_items, list_lines );

        werase( w );
        draw_border( w );
        wattron( w, BORDER_COLOR );
        mvwhline( w, point( 1, first_item_offset - 1 ), LINE_OXOX, w_items_w - 2 );
        mvwaddch( w, point( 0, first_item_offset - 1 ), LINE_XXXO ); // |-
        mvwaddch( w, point( w_items_w - 1, first_item_offset - 1 ), LINE_XOXX ); // -|
        wattroff( w, BORDER_COLOR );

        trim_and_print( w, point( 2, 1 ), w_items_w - 3, c_light_gray,
                        _( "Money left: %s" ), format_money( money ) );

        // Keep the item selector centered in the page.
        int page_beg;
        if( cur_pos < num_items - cur_pos ) {
            page_beg = std::max( 0, cur_pos - lines_above );
        } else {
            int page_end = std::min( num_items, cur_pos + lines_below );
            page_beg = std::max( 0, page_end - list_lines );
        }

        for( int line = 0; line < page_size; ++line ) {
            const int i = page_beg + line;
            const nc_color color = ( i == cur_pos ) ? h_light_gray : c_light_gray;
            const auto &elem = item_list[i];
            const int count = elem->second.size();
            const char c = ( count < 10 ) ? ( '0' + count ) : '*';
            trim_and_print( w, point( 1, first_item_offset + line ), w_items_w - 3, color, "%c %s", c,
                            elem->first.c_str() );
        }

        draw_scrollbar( w, cur_pos, list_lines, num_items, point( 0, first_item_offset ) );
        wnoutrefresh( w );

        // Item info
        auto &cur_items = item_list[static_cast<size_t>( cur_pos )]->second;
        auto &cur_item  = cur_items.back();

        std::vector<iteminfo> cur_item_info;
        cur_item->info( true, cur_item_info );

        item_info_data data( cur_item->display_name(), "", cur_item_info, {}, item_info_scroll_pos );
        data.without_getch = true;
        draw_item_info( w_item_info, data );
    } );

    for( ;; ) {
        ui_manager::redraw();

        const int num_items = item_list.size();

        // Item info
        auto &cur_items = item_list[static_cast<size_t>( cur_pos )]->second;
        auto &cur_item  = cur_items.back();

        const std::string &action = ctxt.handle_input();
        if( navigate_ui_list( action, cur_pos, 3, num_items, true ) ) {
            item_info_scroll_pos = 0;
        } else if( action == "SCROLL_ITEM_INFO_UP" ) {
            // clamping to min/max is done in draw_item_info
            item_info_scroll_pos -= item_info_scroll_delta;
        } else if( action == "SCROLL_ITEM_INFO_DOWN" ) {
            item_info_scroll_pos += item_info_scroll_delta;
        } else if( action == "CONFIRM" ) {
            const int iprice = cur_item->price( false );

            if( iprice > money ) {
                const std::string msg = _( "You can't afford that item." );
                if( !ccb::core::try_headless_notify_popup( "iexamine::vending_cant_afford", msg ) ) {
                    popup( msg );
                } else {
                    add_msg( m_info, msg );
                }
                continue;
            }

            if( !used_machine ) {
                used_machine = true;
                you.mod_moves( -moves_cost );
            }

            money -= iprice;

            if( iprice < you.charges_of( itype_cash_card ) ) {
                // necessary to check just your cash card charges here because aftershock charges your cards first then your bank
                you.use_charges( itype_cash_card, iprice );
            } else if( use_bank ) {
                you.cash -= iprice;
            }
            you.i_add_or_drop( *cur_item );

            vend_items.erase( cur_item );
            cur_items.pop_back();
            if( !cur_items.empty() ) {
                continue;
            }

            item_info_scroll_pos = 0;
            item_list.erase( std::begin( item_list ) + cur_pos );
            if( item_list.empty() ) {
                add_msg( _( "With a beep, the empty vending machine shuts down." ) );
                return;
            } else if( cur_pos == num_items - 1 ) {
                cur_pos--;
            }
        } else if( action == "QUIT" ) {
            break;
        }
    }
}

void iexamine::invalid( Character &/*you*/, const tripoint_bub_ms &examp )
{
    debugmsg( "Called invalid iexamine function on %s!", get_map().tername( examp ) );
}

std::optional<iexamine_functions> find_iexamine_functions( const std::string &function_name )
{
    struct function_data {
        translation name;
        iexamine_examine_function function;
    };

    static const std::map<std::string, function_data> function_map = {{
            { "none", { no_translation( "none" ), &iexamine::none } },
            { "deployed_furniture", { to_translation( "Take down or deploy furniture" ), &iexamine::deployed_furniture } },
            { "cvdmachine", { to_translation( "Use CVD machine" ), &iexamine::cvdmachine } },
            { "iso_recycler", { to_translation( "Use recycler" ), &iexamine::iso_recycler } },
            { "change_appearance", { to_translation( "Change your appearance" ), &iexamine::change_appearance } },
            { "genemill", { to_translation( "Use genemill" ), &iexamine::genemill } },
            { "nanofab", { to_translation( "Use nanofab" ), &iexamine::nanofab } },
            { "nanoforge", { to_translation( "Use nanoforge" ), &iexamine::nanoforge } },
            { "gaspump", { to_translation( "Use gas pump" ), &iexamine::gaspump } },
            { "atm", { to_translation( "Use ATM" ), &iexamine::atm } },
            { "vending", { to_translation( "Use vending machine" ), &iexamine::vending } },
            { "elevator", { to_translation( "Use elevator" ), &iexamine::elevator } },
            { "controls_gate", { to_translation( "Use control gate" ), &iexamine::controls_gate } },
            { "cardreader_robofac", { to_translation( "Use card reader" ), &iexamine::cardreader_robofac } },
            { "cardreader_fp", { to_translation( "Use card reader" ), &iexamine::cardreader_foodplace } },
            { "intercom", { to_translation( "Use intercom" ), &iexamine::intercom } },
            { "intercom_balthazar", { to_translation( "Use intercom" ), &iexamine::intercom_balthazar } },
            { "rubble", { to_translation( "Clear rubble" ), &iexamine::rubble } },
            { "chainfence", { to_translation( "Hop over" ), &iexamine::chainfence } },
            { "bars", { to_translation( "Try to slip through the bars" ), &iexamine::bars } },
            { "portable_structure", { to_translation( "Take down" ), &iexamine::portable_structure } },
            { "pit", { to_translation( "Cover the pit" ), &iexamine::pit } },
            { "pit_covered", { to_translation( "Uncover the pit" ), &iexamine::pit_covered } },
            { "thin_ice", { to_translation( "Check the thickness of ice" ), &iexamine::thin_ice } },
            { "safe", { to_translation( "Attempt to crack a safe" ), &iexamine::safe } },
            { "bulletin_board", { to_translation( "Arrange tasks of faction camp" ), &iexamine::bulletin_board } },
            { "pedestal_wyrm", { to_translation( "Interact with pedestal" ), &iexamine::pedestal_wyrm } },
            { "pedestal_temple", { to_translation( "Interact with pedestal" ), &iexamine::pedestal_temple } },
            { "door_peephole", { to_translation( "Use a peephole" ), &iexamine::door_peephole } },
            { "fswitch", { to_translation( "Flip the switch" ), &iexamine::fswitch } },
            { "flower_poppy", { to_translation( "Pick the poppy" ), &iexamine::flower_poppy } },
            { "flower_cactus", { to_translation( "Pick the cactus" ), &iexamine::flower_cactus } },
            { "fungus", { to_translation( "Touch the fungus" ), &iexamine::fungus } },
            { "flower_dahlia", { to_translation( "Check the dahlia" ), &iexamine::flower_dahlia } },
            { "flower_marloss", { to_translation( "Pick the marloss flower" ), &iexamine::flower_marloss } },
            { "dirtmound", { to_translation( "Plant seeds" ), &iexamine::dirtmound } },
            { "aggie_plant", { to_translation( "Harvest plants" ), &iexamine::aggie_plant } },
            { "fvat_empty", { to_translation( "Use fermenting vat (empty)" ), &iexamine::fvat_empty } },
            { "fvat_full", { to_translation( "Use fermenting vat (full)" ), &iexamine::fvat_full } },
            { "compost_empty", { to_translation( "Use composter (empty)" ), &iexamine::compost_empty } },
            { "compost_full", { to_translation( "Use composter (full)" ), &iexamine::compost_full } },
            { "keg", { to_translation( "Use keg" ), &iexamine::keg } },
            { "harvest_furn_nectar", { to_translation( "Harvest nectar" ), &iexamine::harvest_furn_nectar } },
            { "harvest_furn", { to_translation( "Harvest" ), &iexamine::harvest_furn } },
            { "harvest_ter_nectar", { to_translation( "Harvest nectar" ), &iexamine::harvest_ter_nectar } },
            { "harvest_ter", { to_translation( "Harvest" ), &iexamine::harvest_ter } },
            { "fertilize_terrain", { to_translation( "Fertilize" ), &iexamine::fertilize_terrain } },
            { "clear_overgrown", { to_translation( "Clear overgrown plants" ), &iexamine::clear_overgrown } },
            { "harvest_plant_ex", { to_translation( "Harvest" ), &iexamine::harvest_plant_ex } },
            { "harvested_plant", { to_translation( "Harvest" ), &iexamine::harvested_plant } },
            { "shrub_marloss", { to_translation( "Pick marloss bush" ), &iexamine::shrub_marloss } },
            { "translocator", { to_translation( "Use translocator" ), &iexamine::translocator } },
            { "tree_marloss", { to_translation( "Pick marloss tree" ), &iexamine::tree_marloss } },
            { "tree_hickory", { to_translation( "Pick hickory tree" ), &iexamine::tree_hickory } },
            { "tree_maple", { to_translation( "Tap the maple tree" ), &iexamine::tree_maple } },
            { "tree_maple_tapped", { to_translation( "Harvest maple sap" ), &iexamine::tree_maple_tapped } },
            { "shrub_wildveggies", { to_translation( "Harvest wild veggies" ), &iexamine::shrub_wildveggies } },
            { "water_source", { to_translation( "Use provided liquid" ), &iexamine::water_source } },
            { "finite_water_source", { to_translation( "Use provided liquid" ), &iexamine::finite_water_source } },
            { "reload_furniture", { to_translation( "Reload" ), &iexamine::reload_furniture } },
            { "curtains", { to_translation( "Use curtains" ), &iexamine::curtains } },
            { "sign", { to_translation( "Read sign" ), &iexamine::sign } },
            { "pay_gas", { to_translation( "Pay for fuel" ), &iexamine::pay_gas } },
            { "gunsafe_el", { to_translation( "Try to hack e-safe" ), &iexamine::gunsafe_el } },
            { "locked_object", { to_translation( "Try to open" ), &iexamine::locked_object } },
            { "locked_object_pickable", { to_translation( "Try to lockpick" ), &iexamine::locked_object_pickable } },
            { "kiln_empty", { to_translation( "Use kiln (empty)" ), &iexamine::kiln_empty } },
            { "kiln_full", { to_translation( "Use kiln (full)" ), &iexamine::kiln_full } },
            { "stook_empty", { to_translation( "Use stook" ), &iexamine::stook_empty } },
            { "stook_full", { to_translation( "Use stook" ), &iexamine::stook_full } },
            { "arcfurnace_empty", { to_translation( "Use arc furnace (empty)" ), &iexamine::arcfurnace_empty } },
            { "arcfurnace_full", { to_translation( "Use arc furnace (full)" ), &iexamine::arcfurnace_full } },
            { "autoclave_empty", { to_translation( "Use autoclave (empty)" ), &iexamine::autoclave_empty } },
            { "autoclave_full", { to_translation( "Use autoclave (full)" ), &iexamine::autoclave_full } },
            { "fireplace", { to_translation( "Set some fire" ), &iexamine::fireplace } },
            { "ledge", { to_translation( "Check the ledge" ), &iexamine::ledge } },
            { "autodoc", { to_translation( "Use autodoc" ), &iexamine::autodoc } },
            { "quern_examine", { to_translation( "Use quern" ), &iexamine::quern_examine } },
            { "smoker_options", { to_translation( "Use smoker" ), &iexamine::smoker_options } },
            { "open_safe", { to_translation( "Open the safe" ), &iexamine::open_safe } },
            { "workbench", { to_translation( "Craft something" ), &iexamine::workbench } },
            { "workout", { to_translation( "Workout" ), &iexamine::workout } },
            { "invalid", { no_translation( "invalid" ), &iexamine::invalid } },
        }
    };

    static const std::set<std::string> harvestable_functions = {
        "harvest_furn_nectar",
        "harvest_furn",
        "harvest_ter_nectar",
        "harvest_ter",
        "harvest_plant",
    };

    auto iter = function_map.find( function_name );
    if( iter != function_map.end() ) {
        function_data func = iter->second;
        if( function_name == "none" ) {
            return iexamine_functions{&iexamine::always_false, func.function, func.name};
        } else if( function_name == "invalid" ) {
            return iexamine_functions{&iexamine::false_and_debugmsg, func.function, func.name};
        } else if( harvestable_functions.find( function_name ) != harvestable_functions.end() ) {
            return iexamine_functions{&iexamine::harvestable_now, func.function, func.name};
        } else {
            return iexamine_functions{&iexamine::always_true, func.function, func.name};
        }
    }

    return std::nullopt;
}

iexamine_functions iexamine_functions_from_string( const std::string &function_name )
{
    if( auto functions = find_iexamine_functions( function_name ) ) {
        return *functions;
    }
    debugmsg( "Could not find an iexamine function matching '%s'!", function_name );
    return iexamine_functions{&iexamine::always_false, &iexamine::none, no_translation( "invalid" ) };
}
