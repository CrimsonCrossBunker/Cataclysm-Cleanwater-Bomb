#include "legacy_frontends/menus/advanced_inv.h"

#include <algorithm>
#include <array>
#include <memory>
#include <string>
#include <vector>

#include "activities/activity_actor_definitions.h"
#include "activities/player_activity.h"
#include "avatar.h"
#include "domains/character/char_combat_ops.h"
#include "domains/character/char_inventory_ops.h"
#include "domains/character/pimpl.h"
#include "domains/items/advanced_inv_area.h"
#include "domains/items/advanced_inv_listitem.h"
#include "domains/items/auto_pickup.h"
#include "domains/items/item_display_ops.h"
#include "domains/items/item_combat_ops.h"
#include "domains/items/item_location.h"
#include "domains/items/item_move.h"
#include "domains/items/item_pockets_ops.h"
#include "domains/items/item_tname.h"
#include "domains/items/itype.h"
#include "domains/map/point.h"
#include "domains/systems/cata_assert.h"
#include "domains/systems/enums.h"
#include "domains/systems/messages.h"
#include "domains/systems/options.h"
#include "domains/systems/ret_val.h"
#include "domains/systems/string_formatter.h"
#include "domains/systems/translations.h"
#include "domains/systems/type_id.h"
#include "domains/systems/units.h"
#include "game.h"
#include "item.h"
#include "legacy_frontends/curses/cursesdef.h"
#include "legacy_frontends/frontend_lifecycle.h"
#include "legacy_frontends/input/input.h"
#include "legacy_frontends/legacy_world_globals.h"
#include "legacy_frontends/menus/choice_spec_ui.h"
#include "legacy_frontends/menus/inventory_ui.h"
#include "legacy_frontends/menus/string_input_popup.h"
#include "legacy_frontends/menus/ui_iteminfo.h"
#include "legacy_frontends/menus/ui_manager.h"
#include "legacy_frontends/output.h"
#include "legacy_frontends/output_ui.h"
#include "legacy_frontends/uistate.h"
#include "domains/map/map.h"
#include "session/multiplayer/mp_client_conn.h"
#include "session/multiplayer/mp_equipment.h"
#include "session/multiplayer/mp_gamestate.h"
#include "domains/vehicles/vehicle.h"
#include "domains/items/inventory.h"

namespace
{
const flag_id json_flag_NO_RELOAD( "NO_RELOAD" );
const flag_id json_flag_NO_UNLOAD( "NO_UNLOAD" );

bool handle_aim_container_change( advanced_inventory_pane &spane, advanced_inventory_pane &dpane,
                                  aim_location change_square, bool &did_swap )
{
    did_swap = false;
    if( change_square == AIM_CONTAINER ) {
        item_location &target_container = spane.get_cur_item_ptr()->items.front();
        if( target_container == dpane.container ) {
            did_swap = true;
            return true;
        }
        spane.container = target_container;
        if( spane.get_area() != AIM_CONTAINER ) {
            spane.container_base_loc = spane.get_area();
        }
        dpane.recalc = true;
        return false;
    }
    spane.container = item_location::nowhere;
    if( spane.get_area() == AIM_CONTAINER ) {
        spane.container_base_loc = NUM_AIM_LOCATIONS;
        dpane.recalc = true;
    }
    return false;
}

void toggle_item_autopickup_rule( advanced_inv_listitem *sitem, bool &recalc )
{
    if( sitem == nullptr ) {
        return;
    }
    if( sitem->autopickup ) {
        get_auto_pickup().remove_rule( &*sitem->items.front() );
        sitem->autopickup = false;
    } else {
        get_auto_pickup().add_rule( &*sitem->items.front(), true );
        if( !get_options().get_option( "AUTO_PICKUP" ).value_as<bool>() &&
            query_yn( _( "Auto pickup is not enabled in the options.  Enable it now?" ) ) ) {
            get_options().get_option( "AUTO_PICKUP" ).setNext();
            get_options().save();
        }
        sitem->autopickup = true;
    }
    recalc = true;
}

bool query_move_amount_popup( int have_count, int input_amount,
                              const std::string &action, int &amount )
{
    if( action != "MOVE_VARIABLE_ITEM" && amount >= input_amount ) {
        return true;
    }
    std::string popupmsg;
    if( amount >= input_amount ) {
        popupmsg = string_format( _( "How many do you want to move?  [Have %d] (0 to cancel)" ),
                                  have_count );
    } else {
        popupmsg = string_format(
                       _( "Destination can only hold %d!  Move how many?  [Have %d] (0 to cancel)" ),
                       amount, have_count );
    }
    const int possible_max = std::min( input_amount, amount );
    if( amount <= 0 ) {
        popup_getkey( _( "The destination is already full." ) );
    } else {
        test_mode ? amount = possible_max : query_int( amount, false, popupmsg );
    }
    if( amount <= 0 ) {
        return false;
    }
    amount = std::min( amount, possible_max );
    return true;
}

item_location first_surviving_item( const advanced_inv_listitem &row,
                                    const std::vector<item_location> &moved_items )
{
    for( const item_location &loc : row.items ) {
        if( !loc ) {
            continue;
        }
        const bool moved = std::any_of( moved_items.begin(), moved_items.end(),
        [&loc]( const item_location & m ) {
            return loc == m || m.eventually_contains( loc );
        } );
        if( !moved ) {
            return loc;
        }
    }
    return item_location::nowhere;
}

void remember_cursor_target_after_move( advanced_inventory_pane &spane,
                                        const advanced_inv_listitem &sitem,
                                        aim_location destarea, int amount_to_move )
{
    spane.target_item_after_recalc = item_location::nowhere;
    spane.fallback_target_item_after_recalc = item_location::nowhere;
    spane.expected_removed_item_after_recalc = item_location::nowhere;
    if( sitem.items.empty() ) {
        return;
    }

    int remaining = ( destarea == AIM_WIELD && !sitem.items.front()->count_by_charges() )
                    ? 1 : amount_to_move;
    std::vector<item_location> moved_items;
    item_location remaining_in_row = item_location::nowhere;
    for( const item_location &loc : sitem.items ) {
        if( !loc ) {
            continue;
        }
        const int take = loc->count_by_charges() ? loc->charges : 1;
        if( loc->count_by_charges() ? ( loc->charges > remaining ) : ( remaining <= 0 ) ) {
            remaining_in_row = loc;
            break;
        }
        moved_items.push_back( loc );
        remaining -= take;
    }

    size_t cur_idx = spane.items.size();
    for( size_t i = 0; i < spane.items.size(); ++i ) {
        if( &spane.items[i] == &sitem ) {
            cur_idx = i;
            break;
        }
    }
    if( cur_idx >= spane.items.size() ) {
        spane.target_item_after_recalc = remaining_in_row;
        return;
    }

    item_location next_target = item_location::nowhere;
    for( size_t j = cur_idx + 1; j < spane.items.size() && !next_target; ++j ) {
        next_target = first_surviving_item( spane.items[j], moved_items );
    }
    item_location prev_target = item_location::nowhere;
    for( size_t j = cur_idx; j > 0 && !prev_target; --j ) {
        prev_target = first_surviving_item( spane.items[j - 1], moved_items );
    }

    if( remaining_in_row ) {
        spane.target_item_after_recalc = remaining_in_row;
        spane.fallback_target_item_after_recalc = next_target ? next_target : prev_target;
    } else if( next_target ) {
        spane.target_item_after_recalc = next_target;
        spane.fallback_target_item_after_recalc = prev_target;
        if( !moved_items.empty() ) {
            spane.expected_removed_item_after_recalc = moved_items.back();
        }
    } else {
        spane.target_item_after_recalc = prev_target;
        if( !moved_items.empty() ) {
            spane.expected_removed_item_after_recalc = moved_items.back();
        }
    }
}
} // namespace

static bool has_vehicle_cargo_items( const advanced_inv_area &sq )
{
    for( const int part_idx : sq.get_vehicle_cargo_parts() ) {
        if( !sq.veh->get_items( sq.veh->part( part_idx ) ).empty() ) {
            return true;
        }
    }
    return false;
}

void advanced_inventory::change_square( const aim_location changeSquare,
                                        advanced_inventory_pane &dpane, advanced_inventory_pane &spane )
{
    if( ( panes[left].get_area() == changeSquare || panes[right].get_area() == changeSquare ) &&
        changeSquare != AIM_CONTAINER && changeSquare != AIM_PARENT ) {
        if( !squares[changeSquare].can_store_in_vehicle() || changeSquare == AIM_DRAGGED ) {
            swap_panes();
            return;
        }
        if( spane.get_area() == AIM_CONTAINER ) {
            spane.container = item_location::nowhere;
            spane.container_base_loc = NUM_AIM_LOCATIONS;
            dpane.recalc = true;
        }
        if( spane.get_area() == dpane.get_area() ) {
            spane.set_area( squares[spane.get_area()], !spane.in_vehicle() );
            dpane.set_area( squares[dpane.get_area()], !dpane.in_vehicle() );
            recalc = true;
        } else if( dpane.get_area() == changeSquare ) {
            spane.set_area( squares[changeSquare], !dpane.in_vehicle() );
            spane.recalc = true;
        } else {
            spane.set_area( squares[spane.get_area()], !spane.in_vehicle() );
            spane.recalc = true;
        }
        return;
    }
    if( changeSquare == AIM_PARENT && spane.container ) {
        spane.target_item_after_recalc = spane.container;
        spane.fallback_target_item_after_recalc = item_location::nowhere;
        spane.expected_removed_item_after_recalc = item_location::nowhere;
        if( !spane.container.has_parent() ) {
            change_square( spane.container_base_loc, dpane, spane );
        } else if( spane.container_base_loc == AIM_INVENTORY &&
                   !spane.container.parent_item().has_parent() ) {
            change_square( AIM_INVENTORY, dpane, spane );
        } else if( spane.container.parent_item() == dpane.container ) {
            swap_panes();
            return;
        } else {
            spane.container = spane.container.parent_item();
            spane.set_area( squares[AIM_CONTAINER], false );
        }
        spane.recalc = true;
        spane.index = 0;
        dpane.recalc = true;
        return;
    }
    const item_location target_it = changeSquare == AIM_CONTAINER && spane.get_cur_item_ptr() != nullptr
                                    ? spane.get_cur_item_ptr()->items.front() : item_location::nowhere;
    if( squares[changeSquare].canputitems( target_it ) ) {
        bool did_swap = false;
        handle_aim_container_change( spane, dpane, changeSquare, did_swap );
        if( did_swap ) {
            swap_panes();
            return;
        }
        bool in_vehicle_cargo = false;
        if( squares[changeSquare].can_store_in_vehicle() && spane.get_area() != changeSquare ) {
            if( changeSquare == AIM_DRAGGED ) {
                in_vehicle_cargo = true;
            } else {
                const advanced_inv_area &sq = squares[changeSquare];
                in_vehicle_cargo = has_vehicle_cargo_items( sq ) || get_map().i_at( sq.pos ).empty();
            }
        }
        spane.set_area( squares[changeSquare], in_vehicle_cargo );
        spane.index = 0;
        spane.target_item_after_recalc = item_location::nowhere;
        spane.fallback_target_item_after_recalc = item_location::nowhere;
        spane.expected_removed_item_after_recalc = item_location::nowhere;
        spane.recalc = true;
        if( dpane.get_area() == AIM_ALL ) {
            dpane.recalc = true;
        }
        return;
    }
    switch( changeSquare ) {
        case AIM_DRAGGED:
            popup_getkey( _( "You aren't dragging a vehicle." ) );
            break;
        case AIM_CONTAINER:
            popup_getkey( _( "That isn't a container." ) );
            break;
        case AIM_PARENT:
            popup_getkey( _( "You aren't in a container." ) );
            break;
        default:
            popup_getkey( _( "You can't put items there." ) );
            break;
    }
}

bool advanced_inventory::validate_move_item_locations( const advanced_inv_listitem &sitem,
        const advanced_inventory_pane &dpane, const advanced_inventory_pane &spane,
        aim_location &destarea ) const
{
    const aim_location srcarea = sitem.area;
    if( spane.container ) {
        if( spane.container == dpane.container ) {
            popup_getkey( _( "The %1$s is already in the %2$s." ),
                          sitem.items.front()->type_name(), dpane.container->type_name() );
            return false;
        }
    } else if( squares[srcarea].is_same( squares[destarea] ) &&
               spane.get_area() != AIM_ALL && spane.in_vehicle() == dpane.in_vehicle() ) {
        popup_getkey( _( "The %1$s is already there." ), sitem.items.front()->type_name() );
        return false;
    }
    if( destarea != AIM_WORN ) {
        return true;
    }
    avatar &player_character = get_avatar();
    const item &itm = *sitem.items.front().get_item();
    ret_val<void> can_wear = player_character.can_wear( itm );
    ret_val<void> can_wield = player_character.can_wield( itm );
    if( can_wear.success() ) {
        return true;
    }
    if( can_wield.success() ) {
        destarea = AIM_WIELD;
        std::string err = can_wear.c_str();
        err += "\n";
        err += _( "Wield instead?" );
        return query_yn( err );
    }
    std::string err = can_wear.c_str();
    err += "\n";
    err += can_wield.c_str();
    popup_getkey( err.c_str(), PF_GET_KEY );
    return false;
}

bool advanced_inventory::validate_move_item_container( const advanced_inv_listitem &sitem,
        const advanced_inventory_pane &dpane, const advanced_inventory_pane &spane,
        aim_location destarea, const item &it_copy ) const
{
    if( spane.get_area() == AIM_CONTAINER &&
        spane.container.get_item()->has_flag( json_flag_NO_UNLOAD ) ) {
        popup_getkey( _( "Source container can't be unloaded." ) );
        return false;
    }
    if( destarea != AIM_CONTAINER ) {
        return true;
    }
    if( dpane.container.get_item()->has_flag( json_flag_NO_RELOAD ) ) {
        popup_getkey( _( "Destination container can't be reloaded." ) );
        return false;
    }
    ret_val<void> can_contain = ccb::domains::items::can_contain( *( dpane.container ), it_copy );
    if( can_contain.success() ) {
        can_contain = dpane.container.parents_can_contain_recursive( const_cast<item *>( &it_copy ) );
    }
    if( can_contain.success() ) {
        return true;
    }
    popup_getkey( can_contain.str().empty() ?
                  //~ %1$s: item we failed to put in the container, %2$s: container to put item in
                  string_format( _( "Could not put %1$s into %2$s." ),
                                 sitem.items.front()->tname(), dpane.container->tname() ).c_str() :
                  //~ %1$s: item we failed to put in the container, %2$s: container to put item in, %3$s: reason it failed
                  string_format( _( "Could not put %1$s into %2$s, %3$s." ),
                                 sitem.items.front()->tname(), dpane.container->tname(),
                                 can_contain.str() ).c_str() );
    return false;
}

void advanced_inventory::execute_inventory_or_worn_move( advanced_inv_listitem *sitem,
        aim_location destarea, aim_location srcarea, int amount_to_move,
        bool from_vehicle, bool to_vehicle )
{
    avatar &player_character = get_avatar();
    cata_assert( destarea != AIM_WIELD );
    do_return_entry();
    if( srcarea == AIM_WORN && destarea == AIM_INVENTORY ) {
        if( cata_mp::is_client_mode() ) {
            cata_mp::client_select_equipment( "takeoff", sitem->items.front() );
        } else {
            player_character.takeoff( ccb::domains::character::worn_position_to_index( sitem->idx ) + 1 );
        }
        return;
    }
    item it_copy = *sitem->items.front();
    if( !player_character.can_drop( it_copy ).success() ) {
        return;
    }
    if( destarea == AIM_CONTAINER ) {
        do_return_entry();
        start_activity( destarea, srcarea, sitem, amount_to_move, from_vehicle, to_vehicle );
        return;
    }
    const tripoint_rel_ms placement = squares[destarea].off;
    const bool force_ground = !to_vehicle;
    std::vector<drop_or_stash_item_info> to_drop;
    int remaining_amount = amount_to_move;
    for( const item_location &itm : sitem->items ) {
        if( remaining_amount <= 0 ) {
            break;
        }
        const int move_amount = itm->count_by_charges()
                                ? std::min( remaining_amount, itm->charges ) : 1;
        to_drop.emplace_back( itm, move_amount );
        remaining_amount -= move_amount;
    }
    if( !submit_advanced_drop( player_character, to_drop, placement, force_ground ) ) {
        player_character.assign_activity( drop_activity_actor( to_drop, placement, force_ground ) );
    }
}

bool advanced_inventory::action_move_item( advanced_inv_listitem *sitem,
        advanced_inventory_pane &dpane, advanced_inventory_pane &spane,
        const std::string &action )
{
    if( sitem == nullptr ) {
        return false;
    }
    aim_location destarea = dpane.get_area();
    const aim_location srcarea = sitem->area;
    const bool restore_area = destarea == AIM_ALL;
    if( !query_destination( destarea ) ) {
        return false;
    }
    const bool from_vehicle = sitem->from_vehicle;
    const bool to_vehicle = dpane.in_vehicle();

    cata_assert( !sitem->items.empty() );
    if( !validate_move_item_locations( *sitem, dpane, spane, destarea ) ) {
        return false;
    }
    int amount_to_move = 0;
    if( !query_charges( destarea, *sitem, action, amount_to_move ) ) {
        return false;
    }
    item it_copy = *sitem->items.front();
    if( it_copy.count_by_charges() ) {
        it_copy.charges = std::min( amount_to_move, sitem->items.front()->charges );
    }
    if( !validate_move_item_container( *sitem, dpane, spane, destarea, it_copy ) ) {
        return false;
    }
    recalc = true;
    cata_assert( amount_to_move > 0 );

    bool should_exit = false;
    avatar &player_character = get_avatar();
    if( srcarea == AIM_CONTAINER && destarea == AIM_INVENTORY &&
        spane.container.held_by( player_character ) ) {
        popup_getkey( _( "The %s is already in your inventory.  You may want to (U)nload" ),
                      sitem->items.front()->tname() );
    } else if( srcarea == AIM_INVENTORY && ( destarea == AIM_WORN || destarea == AIM_WIELD ) ) {
        remember_cursor_target_after_move( spane, *sitem, destarea, amount_to_move );
        do_return_entry();
        if( cata_mp::is_client_mode() ) {
            start_activity( destarea, srcarea, sitem, amount_to_move, from_vehicle, to_vehicle );
        } else if( destarea == AIM_WORN ) {
            player_character.assign_activity( wear_activity_actor( { sitem->items.front() },
            { amount_to_move } ) );
        } else {
            player_character.assign_activity( wield_activity_actor( sitem->items.front(), amount_to_move ) );
        }
        should_exit = true;
    } else if( srcarea == AIM_INVENTORY ||
               ( srcarea == AIM_WORN && sitem->items.front() != player_character.get_wielded_item() ) ) {
        remember_cursor_target_after_move( spane, *sitem, destarea, amount_to_move );
        execute_inventory_or_worn_move( sitem, destarea, srcarea, amount_to_move,
                                        from_vehicle, to_vehicle );
        should_exit = true;
    } else {
        if( destarea == AIM_INVENTORY &&
            !ccb::domains::character::can_stash( player_character, it_copy ) ) {
            popup_getkey( _( "You have no space for the %s." ), sitem->items.front()->tname() );
            return false;
        }
        remember_cursor_target_after_move( spane, *sitem, destarea, amount_to_move );
        do_return_entry();
        start_activity( destarea, srcarea, sitem, amount_to_move, from_vehicle, to_vehicle );
        should_exit = true;
    }

    if( restore_area ) {
        dpane.restore_area();
    }
    return should_exit;
}

void advanced_inventory::action_examine( advanced_inv_listitem *sitem,
        advanced_inventory_pane &spane )
{
    int ret = 0;
    const auto info_width = [this]() -> int {
        return w_width / 2;
    };
    const auto info_startx = [this]() -> int {
        return colstart + ( src == advanced_inventory::side::left ? w_width / 2 : 0 );
    };
    avatar &player_character = get_avatar();
    if( spane.get_area() == AIM_INVENTORY || spane.get_area() == AIM_WORN ||
        ( spane.container && spane.container.carrier() == player_character.as_character() ) ) {
        const item_location &loc = sitem->items.front();
        activity_id last_activity = player_character.mind().activity.id();
        always_recalc = true;
        ret = g->inventory_item_menu( loc, info_startx, info_width,
                                      src == advanced_inventory::side::left ? game::LEFT_OF_INFO : game::RIGHT_OF_INFO );
        always_recalc = false;
        if( g != nullptr ) {
            flush_pending_world_ui_requests_to_uistate( g->runtime() );
        }
        if( ret == 'E' || uistate.open_menu ) {
            exit = true;
            return;
        }
        if( last_activity != player_character.mind().activity.id() || !ui ) {
            exit = true;
            do_return_entry();
        } else {
            uistate.transfer_save.exit_code = aim_exit::none;
        }
        if( spane.get_area() == AIM_INVENTORY ) {
            player_character.inventory_state().inv->restack( player_character );
        }
        recalc = true;
    } else {
        item &it = *sitem->items.front();
        std::vector<iteminfo> vThisItem;
        std::vector<iteminfo> vDummy;
        ccb::domains::items::info( it, true, vThisItem, player_character.world() );

        item_info_data data( it.tname( 1, tname::unprefixed_tname, true ), it.type_name(), vThisItem,
                             vDummy );
        data.handle_scrolling = true;
        data.arrow_scrolling = true;

        iteminfo_window info_window( data, point( info_startx(), 0 ), info_width(), TERMY );
        info_window.execute();
    }
    if( ret == KEY_NPAGE || ret == KEY_DOWN ) {
        spane.scroll_by( +1 );
    } else if( ret == KEY_PPAGE || ret == KEY_UP ) {
        spane.scroll_by( -1 );
    }
}

bool advanced_inventory::action_unload( advanced_inv_listitem *sitem,
                                        advanced_inventory_pane &/*spane*/, advanced_inventory_pane &dpane )
{
    avatar &u = get_avatar();
    item_location dest_loc = dpane.container;
    if( !sitem ) {
        add_msg( m_info, _( "Nothing to unload." ) );
        return false;
    }
    item_location src_loc = sitem->items.front();
    do_return_entry();
    exit = true;
    return ccb::legacy_frontends::menus::run_with_interactive_choices( g->runtime(), [&]() {
        return ccb::domains::character::unload( u, src_loc, false, dest_loc );
    } );
}

void advanced_inventory::edit_pane_filter( advanced_inventory_pane &spane )
{
    const std::string &filter = spane.get_filter();
    filter_edit = true;
    if( ui ) {
        spopup = std::make_unique<string_input_popup>();
        spopup->max_length( 256 ).text( filter );
        spopup->identifier( "item_filter" ).hist_use_uilist( false );
        ui->mark_resize();
    }
    do {
        if( ui ) {
            ui_manager::redraw();
        }
        std::string new_filter = spopup->query_string( false );
        spane.set_filter( spopup->canceled() ? filter : new_filter );
    } while( !spopup->canceled() && !spopup->confirmed() );
    filter_edit = false;
    spopup = nullptr;
}

void advanced_inventory::toggle_pane_vehicle( advanced_inventory_pane &spane,
        advanced_inventory_pane &dpane )
{
    if( !squares[spane.get_area()].can_store_in_vehicle() ) {
        popup_getkey( _( "There's no vehicle storage space there." ) );
        return;
    }
    if( spane.get_area() == dpane.get_area() && spane.in_vehicle() != dpane.in_vehicle() ) {
        swap_panes();
        return;
    }
    if( spane.get_area() != AIM_DRAGGED ) {
        spane.set_area( squares[spane.get_area()], !spane.in_vehicle() );
        spane.index = 0;
        spane.recalc = true;
        if( dpane.get_area() == AIM_ALL ) {
            dpane.recalc = true;
        }
    }
}

void advanced_inventory::process_action( const std::string &input_action )
{
    recalc = false;
    advanced_inventory_pane &spane = panes[src];
    advanced_inventory_pane &dpane = panes[dest];
    advanced_inv_listitem *sitem = spane.get_cur_item_ptr();
    aim_location changeSquare = NUM_AIM_LOCATIONS;
    avatar &u = get_avatar();

    const std::string &action = is_processing() ? "MOVE_ALL_ITEMS" : input_action;
    if( action == "CATEGORY_SELECTION" ) {
        inCategoryMode = !inCategoryMode;
    } else if( action == "ITEMS_DEFAULT" ) {
        for( side cside : {
                 left, right
             } ) {
            advanced_inventory_pane &pane = panes[cside];
            int i_location = cside == left ? save_state->saved_area : save_state->saved_area_right;
            aim_location location = static_cast<aim_location>( i_location );
            if( pane.get_area() != location || location == AIM_ALL ) {
                pane.recalc = true;
            }
            pane.set_area( squares[location] );
        }
    } else if( action == "SAVE_DEFAULT" ) {
        save_state->saved_area = panes[left].get_area();
        save_state->saved_area_right = panes[right].get_area();
        popup( _( "Default layout was saved." ) );
    } else if( get_square( action, changeSquare ) ) {
        change_square( changeSquare, dpane, spane );
    } else if( action == "TOGGLE_FAVORITE" ) {
        if( sitem == nullptr ) {
            return;
        }
        for( item_location &loc : sitem->items ) {
            ccb::domains::items::set_favorite( *loc, !loc->is_favorite );
        }
        recalc = true;
    } else if( action == "MOVE_SINGLE_ITEM" || action == "MOVE_VARIABLE_ITEM" ||
               action == "MOVE_ITEM_STACK" ) {
        exit = action_move_item( sitem, dpane, spane, action );
    } else if( action == "MOVE_ALL_ITEMS" ) {
        exit = move_all_items();
        recalc = true;
        if( exit && get_option<bool>( "CLOSE_ADV_INV" ) ) {
            move_all_items_and_waiting_to_quit = true;
        }
    } else if( action == "SORT" ) {
        recalc = show_sort_menu( spane );
    } else if( action == "FILTER" ) {
        edit_pane_filter( spane );
    } else if( action == "RESET_FILTER" ) {
        spane.set_filter( "" );
    } else if( action == "TOGGLE_AUTO_PICKUP" ) {
        toggle_item_autopickup_rule( sitem, recalc );
    } else if( action == "EXAMINE" ) {
        if( sitem != nullptr ) {
            action_examine( sitem, spane );
        }
    } else if( action == "EXAMINE_CONTENTS" ) {
        if( sitem == nullptr ) {
            return;
        }
        item_location sitem_location = sitem->items.front();
        inventory_examiner examine_contents( u, sitem_location );
        examine_contents.add_contained_items( sitem_location );
        if( examine_contents.execute() == NO_CONTENTS_TO_EXAMINE ) {
            action_examine( sitem, spane );
        }
    } else if( action == "UNLOAD_CONTAINER" ) {
        recalc = action_unload( sitem, spane, dpane );
    } else if( action == "QUIT" ) {
        exit = true;
    } else if( action == "PAGE_DOWN" ) {
        spane.scroll_page( linesPerPage, +1 );
    } else if( action == "PAGE_UP" ) {
        spane.scroll_page( linesPerPage, -1 );
    } else if( action == "HOME" ) {
        spane.scroll_to_start();
    } else if( action == "END" ) {
        spane.scroll_to_end();
    } else if( action == "DOWN" ) {
        inCategoryMode ? spane.scroll_category( +1 ) : spane.scroll_by( +1 );
    } else if( action == "UP" ) {
        inCategoryMode ? spane.scroll_category( -1 ) : spane.scroll_by( -1 );
    } else if( action == "LEFT" ) {
        src = left;
    } else if( action == "RIGHT" ) {
        src = right;
    } else if( action == "TOGGLE_TAB" ) {
        src = dest;
    } else if( action == "TOGGLE_VEH" ) {
        toggle_pane_vehicle( spane, dpane );
    }
    dest = src == advanced_inventory::side::left ? advanced_inventory::side::right :
           advanced_inventory::side::left;
}

bool advanced_inventory::query_charges( aim_location destarea, const advanced_inv_listitem &sitem,
                                        const std::string &action, int &amount )
{
    cata_assert( destarea != AIM_ALL );
    cata_assert( !sitem.items.empty() );
    const item &it = *sitem.items.front();
    const bool by_charges = it.count_by_charges();
    const int input_amount = by_charges ? it.charges : action == "MOVE_SINGLE_ITEM" ? 1 : sitem.stacks;
    cata_assert( input_amount > 0 );
    amount = input_amount;

    if( it.made_of_from_type( phase_id::LIQUID ) && !ccb::domains::items::is_frozen_liquid( it ) ) {
        popup_getkey( _( "Spilt liquids cannot be picked back up.  Try mopping them up instead." ) );
        return false;
    }
    if( it.made_of_from_type( phase_id::GAS ) ) {
        popup_getkey( _( "Spilt gasses cannot be picked up.  They will disappear over time." ) );
        return false;
    }
    Character &player_character = get_player_character();
    if( destarea == AIM_INVENTORY ) {
        int copies_remaining = amount;
        ccb::domains::character::can_stash_partial( player_character, it, copies_remaining, false );
        amount -= copies_remaining;
        if( amount <= 0 ) {
            popup_getkey( _( "No pocket can contain the %s." ), it.tname() );
            return false;
        }
    } else if( destarea != AIM_WIELD && destarea != AIM_WORN ) {
        const units::volume free_volume = panes[dest].free_volume( squares[destarea] );
        const units::mass free_mass = panes[dest].free_weight_capacity();
        const int room_for = std::min( ccb::domains::items::charges_per_volume( it, free_volume ),
                                       ccb::domains::items::charges_per_weight( it, free_mass ) );
        if( room_for <= 0 ) {
            popup_getkey( _( "Destination area is full.  Remove some items first." ) );
            return false;
        }
        amount = std::min( room_for, amount );
    }
    if( destarea != AIM_INVENTORY && destarea != AIM_WORN &&
        destarea != AIM_WIELD && destarea != AIM_CONTAINER ) {
        advanced_inv_area &p = squares[destarea];
        const int cntmax = p.max_size - p.get_item_count( player_character );
        const bool adds0 = by_charges && std::any_of( panes[dest].items.begin(), panes[dest].items.end(),
        [&it]( const advanced_inv_listitem & li ) {
            return li.items.front()->stacks_with( it );
        } );
        if( cntmax <= 0 && !adds0 ) {
            popup_getkey( _( "Destination area has too many items.  Remove some first." ) );
            return false;
        }
        if( !by_charges ) {
            amount = std::min( cntmax, amount );
        }
    }
    if( destarea == AIM_INVENTORY || destarea == AIM_WORN || destarea == AIM_WIELD ) {
        const units::mass unitweight = it.weight() / ( by_charges ? it.charges : 1 );
        const units::mass max_weight = ccb::domains::character::max_pickup_capacity( player_character ) -
                                       player_character.weight_carried();
        if( unitweight > 0_gram && unitweight * amount > max_weight ) {
            const int weightmax = max_weight / unitweight;
            if( weightmax <= 0 ) {
                popup_getkey( _( "This is too heavy!" ) );
                return false;
            }
            amount = std::min( weightmax, amount );
        }
    }
    if( destarea == AIM_WORN ) {
        const itype_id &id = sitem.items.front()->typeId();
        const int slots_available = id->max_worn - player_character.amount_worn( id );
        amount = std::min( slots_available, input_amount );
    }
    return query_move_amount_popup( by_charges ? it.charges : sitem.stacks,
                                    input_amount, action, amount );
}
