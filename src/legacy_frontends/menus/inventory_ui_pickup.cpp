#include "legacy_frontends/menus/inventory_ui.h"

#include "domains/systems/color.h"
#include "domains/systems/coordinates.h"
#include "legacy_frontends/curses/cursesdef.h"
#include "legacy_frontends/input/input_context.h"
#include "domains/items/item_location.h"
#include "domains/character/pimpl.h"
#include "domains/items/pocket_type.h"
#include <chrono>
#include <optional>
#include <stdexcept>
#include <tuple>
#include <unordered_set>

#include "activities/actor_defs_vehicle_leisure.h"
#include "domains/character/avatar_action.h"
#include "domains/camp/basecamp.h"
#include "domains/systems/cached_options.h"
#include "domains/systems/cata_assert.h"
#include "domains/systems/cata_utility.h"
#include "domains/systems/catacharset.h"
#include "domains/character/character_attire.h"
#include "domains/items/contents_change_handler.h"
#include "domains/map/cuboid_rectangle.h"
#include "domains/systems/debug.h"
#include "domains/systems/enum_conversions.h"
#include "domains/systems/enums.h"
#include "domains/items/flag.h"
#include "domains/systems/flat_set.h"
#include "domains/systems/flexbuffer_json.h"
#include "game.h"
#include "domains/items/game_inventory.h"
#include "legacy_frontends/input/input.h"
#include "domains/systems/input_enums.h"
#include "domains/items/inventory.h"
#include "item.h"
#include "domains/items/item_category.h"
#include "domains/items/item_contents.h"
#include "domains/items/item_pocket.h"
#include "domains/items/item_search.h"
#include "domains/items/item_stack.h"
#include "domains/items/item_tname.h"
#include "domains/items/itype.h"
#include "domains/systems/json.h"
#include "domains/map/line.h"
#include "domains/systems/localized_comparator.h"
#include "legacy_frontends/legacy_world_globals.h"
#include "domains/map/map_selector.h"
#include "domains/systems/memory_fast.h"
#include "domains/systems/messages.h"
#include "domains/systems/options.h"
#include "legacy_frontends/output.h"
#include "legacy_frontends/output_ui.h"
#include "domains/items/pickup.h"
#include "domains/map/point.h"
#include "domains/systems/ret_val.h"
#include "legacy_frontends/sdl/sdltiles.h"
#include "sim/world/world_runtime.h"
#include "domains/systems/string_formatter.h"
#include "legacy_frontends/menus/string_input_popup.h"
#include "domains/crafting/temp_crafting_inventory.h"
#include "legacy_frontends/menus/trade_ui.h"
#include "domains/systems/translation.h"
#include "domains/systems/translation_cache.h"
#include "domains/systems/translations.h"
#include "domains/systems/type_id.h"
#include "legacy_frontends/menus/ui_iteminfo.h"
#include "legacy_frontends/menus/ui_manager.h"
#include "legacy_frontends/menus/uilist.h"
#include "legacy_frontends/uistate.h"
#include "domains/systems/units.h"
#include "domains/systems/units_utility.h"
#include "domains/vehicles/vehicle_selector.h"
#include "domains/vehicles/vpart_position.h"
#include "domains/vehicles/vpart_range.h"
#include "domains/character/char_inventory_ops.h"
#include "domains/items/item_armor_ops.h"
#include "domains/items/item_combat_ops.h"
#include "domains/items/item_crafting_ops.h"
#include "domains/items/item_display_ops.h"
#include "domains/items/item_firearm_ops.h"
#include "domains/items/item_pockets_ops.h"
#include "domains/items/item_thermal_ops.h"
#include "domains/map/map_pathfinding_ops.h"

#if defined(__ANDROID__)
    #include <SDL_keyboard.h>
#endif

#include <algorithm>
#include <iterator>
#include <limits>
#include <map>
#include <numeric>
#include <set>
#include <string>
#include <type_traits>
#include <unordered_map>
#include <vector>

#include "legacy_frontends/menus/inventory_ui_internal.h"
#include "session/multiplayer/mp_client_conn.h"
#include "session/multiplayer/mp_equipment.h"
#include "session/multiplayer/mp_gamestate.h"

using namespace ccb::legacy_frontends::menus::inv_ui_detail;

void pickup_selector::apply_selection( std::vector<drop_location> selection )
{
    for( drop_location &loc : selection ) {
        if( !loc.first ) {
            continue;
        }
        inventory_entry *entry = find_entry_by_location( loc.first );
        if( entry != nullptr ) {
            set_chosen_count( *entry, loc.second + entry->chosen_count );
        }
    }
}

drop_locations pickup_selector::execute()
{
    shared_ptr_fast<ui_adaptor> ui = create_or_get_ui_adaptor();
    debug_print_timer( tp_start() );

    while( true ) {
        ui_manager::redraw();

        const inventory_input input = get_input();

        if( input.action == "CONFIRM" ) {
            if( to_use.empty() ) {
                popup_getkey( _( "No items were selected.  Use %s to select them." ),
                              ctxt.get_desc( "TOGGLE_ENTRY" ) );
                continue;
            }
            break;
        } else if( input.action == "WIELD" ) {
            if( wield( count ) ) {
                return drop_locations();
            }
        } else if( input.action == "WEAR" ) {
            if( wear() ) {
                return drop_locations();
            }
        } else if( input.action == "QUIT" ) {
            return drop_locations();
        } else {
            on_input( input );
        }
    }
    drop_locations dropped_pos_and_qty;
    for( const std::pair<item_location, int> &drop_pair : to_use ) {
        dropped_pos_and_qty.push_back( drop_pair );
    }

    return dropped_pos_and_qty;
}

namespace ccb::legacy_frontends::menus::inv_ui_detail
{
item_location get_item_to_highlight_after_use( inventory_column &column,
        item_location const &loc )
{
    bool found = false;
    for( const inventory_entry *entry : column.get_entries( return_item ) ) {
        for( const item_location &l : entry->locations ) {
            if( found ) {
                return l;
            }
            if( l == loc ) {
                found = true;
            }
        }
    }
    return item_location::nowhere;
}
} // namespace ccb::legacy_frontends::menus::inv_ui_detail


bool pickup_selector::wield( int &count )
{
    inventory_entry &selected = get_active_column().get_highlighted();
    if( !selected.is_item() ) {
        return false;
    }

    item_location it = selected.any_item();
    if( count == 0 ) {
        count = INT_MAX;
    }
    int charges = std::min( it->charges, count );

    if( u.can_wield( *it ).success() ) {
        remove_from_to_use( it );
        if( cata_mp::is_client_mode() ) {
            cata_mp::client_select_equipment( "wield", it, true,
                                              it->count_by_charges() ? charges : 0 );
            return true;
        }
        const item_location next_item = get_item_to_highlight_after_use( get_active_column(), it );
        reopen_menu( next_item );
        u.assign_activity( wield_activity_actor( it, charges ) );
        return true;
    } else {
        popup_getkey( "%s", u.can_wield( *it ).c_str() );
    }

    return false;
}

bool pickup_selector::wear()
{
    inventory_entry &selected = get_active_column().get_highlighted();
    if( !selected.is_item() ) {
        return false;
    }

    std::vector<item_location> items{ selected.any_item() };
    std::vector<int> quantities{ 0 };

    if( u.can_wear( *items.front() ).success() ) {
        remove_from_to_use( items.front() );
        if( cata_mp::is_client_mode() ) {
            cata_mp::client_select_wear( items, quantities );
            return true;
        }
        const item_location next_item = get_item_to_highlight_after_use( get_active_column(),
                                        items.front() );
        reopen_menu( next_item );
        u.assign_activity( wear_activity_actor( items, quantities ) );
        return true;
    } else {
        popup_getkey( _( "You can't wear the %s." ), items.front()->display_name() );
    }

    return false;
}

void pickup_selector::reopen_menu( const item_location &next_item )
{
    // copy the member variables to still be valid on call
    uistate.open_menu = [where = where, to_use = to_use, next_item]() {
        Pickup::pick_info pickup_info;
        pickup_info.highlight = next_item;
        get_player_character().pick_up( game_menus::inv::pickup( where, to_use, pickup_info ) );
    };
}

void pickup_selector::remove_from_to_use( item_location &it )
{
    for( auto iter = to_use.begin(); iter < to_use.end(); ) {
        if( iter->first == it ) {
            to_use.erase( iter );
            return;
        } else {
            iter++;
        }
    }
}

void pickup_selector::reassign_custom_invlets()
{
    if( invlet_type() == SELECTOR_INVLET_DEFAULT ) {
        set_invlet_type( SELECTOR_INVLET_ALPHA );
    }
    inventory_selector::reassign_custom_invlets();
}

inventory_selector::header_stats pickup_selector::get_raw_stats() const
{
    units::mass weight;
    units::volume volume;

    // sum selected items; this assumes that you can't have an item selected at the same time as its ancestor
    for( const drop_location &loc : to_use ) {
        if( !loc.first ) {
            continue;
        }
        if( loc.first->count_by_charges() ) {
            item copy( *loc.first.get_item() );
            copy.charges = loc.second;
            weight += copy.weight();
            volume += copy.volume();
        } else {
            weight += loc.first->weight() * loc.second;
            volume += loc.first->volume() * loc.second;
        }
    }

    // NOLINTNEXTLINE(bugprone-parent-virtual-call): yes, we do actually want the grandparent class' version of the func
    header_stats stats = inventory_selector::get_raw_stats();
    stats.push_back( build_selection_stats_line( volume, weight ) );
    return stats;
}

bool inventory_examiner::check_parent_item()
{
    return !( ccb::domains::items::is_container_empty( *( parent_item ) ) || empty() );
}

int inventory_examiner::cleanup() const
{
    if( changes_made ) {
        return EXAMINED_CONTENTS_WITH_CHANGES;
    } else {
        return EXAMINED_CONTENTS_UNCHANGED;
    }
}

void inventory_examiner::draw_item_details( const item_location &sitem )
{
    std::vector<iteminfo> vThisItem;
    std::vector<iteminfo> vDummy;

    ccb::domains::items::info( *( sitem ), true, vThisItem, u.world() );

    item_info_data data( sitem->tname( 1, tname::unprefixed_tname, true ), sitem->type_name(),
                         vThisItem, vDummy,
                         examine_window_scroll );
    data.without_getch = true;

    draw_item_info( w_examine, data );
}

void inventory_examiner::force_max_window_size()
{
    constexpr int border_width = 1;
    _fixed_size = { TERMX / 3 + 2 * border_width, TERMY };
    _fixed_origin = point::zero;
}

int inventory_examiner::execute()
{
    if( !check_parent_item() ) {
        return NO_CONTENTS_TO_EXAMINE;
    }
    shared_ptr_fast<ui_adaptor> ui = create_or_get_ui_adaptor();
    debug_print_timer( tp_start() );

    ui_adaptor ui_examine;

    ui_examine.on_screen_resize( [&]( ui_adaptor & ui_examine ) {
        force_max_window_size();
        ui->mark_resize();

        int const width = TERMX - _fixed_size.x;
        int const height = TERMY;
        point const start_position = point( TERMX - width, 0 );

        scroll_item_info_lines = TERMY / 2;

        w_examine = catacurses::newwin( height, width, start_position );
        ui_examine.position_from_window( w_examine );
    } );
    ui_examine.mark_resize();

    ui_examine.on_redraw( [&]( const ui_adaptor & ) {
        const inventory_entry &selected = get_active_column().get_highlighted();
        if( selected ) {
            if( selected_item != selected.any_item() ) {
                //A new item has been selected, reset scrolling
                examine_window_scroll = 0;
                selected_item = selected.any_item();
            }
            draw_item_details( selected_item );
        }
    } );

    while( true ) {
        /* Since ui_examine is the most recently created ui_adaptor, it will always be redrawn.
         The item list will only be redrawn when specifically invalidated */
        ui_manager::redraw();

        const inventory_input input = get_input();

        if( input.entry != nullptr ) {
            if( highlight( input.entry->any_item() ) ) {
                ui_manager::redraw();
            }
            if( input.action == "SELECT" ) {
                return cleanup();
            }
        }

        if( input.action == "QUIT" || input.action == "CONFIRM" ) {
            return cleanup();
        } else if( input.action == "PAGE_UP" || input.action == "SCROLL_UP" ) {
            examine_window_scroll -= scroll_item_info_lines;
        } else if( input.action == "PAGE_DOWN" || input.action == "SCROLL_DOWN" ) {
            examine_window_scroll += scroll_item_info_lines;
        } else {
            ui->invalidate_ui(); //The player is probably doing something that requires updating the base window
            if( input.action == "SHOW_HIDE_CONTENTS" ) {
                changes_made = true;
            }
            on_input( input );
        }
    }
}

void inventory_examiner::setup()
{
    if( parent_item == item_location::nowhere ) {
        set_title( "ERROR: Item not found" );
    } else {
        set_title( parent_item->display_name() );
    }
}

unload_selector::unload_selector( Character &p,
                                  const inventory_selector_preset &preset ) : inventory_pick_selector( p, preset )
{
    ctxt.register_action( "CONTAIN_MODE" );
    set_hint( hint_string() );
}

std::string unload_selector::hint_string()
{
    return string_format(
               _( "<color_yellow>%s</color> Confirm  <color_yellow>%s</color> Cancel  <color_yellow>%s</color> Select destination (<color_yellow>%s</color>)" ),
               ctxt.get_desc( "CONFIRM" ), ctxt.get_desc( "QUIT" ), ctxt.get_desc( "CONTAIN_MODE" ),
               uistate.unload_auto_contain ? _( "Auto" ) : _( "Manual" ) );
}

static std::optional<std::pair<item_location, bool>> handle_unload_entry_input(
            const inventory_input &input, Character &u, bool drag_enabled, bool &dragActive,
            item_location &startDragItem, const std::function<void()> &clear_fn,
            const std::function<void( Character & )> &add_char_fn,
            const std::function<bool( item *, item * )> &drag_drop_fn,
            const std::function<bool( const item_location & )> &hl_fn,
            const std::function<void( const inventory_input & )> &on_input_fn )
{
    if( drag_enabled && input.action == "CLICK_AND_DRAG" ) {
        if( input.entry->is_item() ) {
            dragActive = true;
            startDragItem = input.entry->locations.front();
        }
        return std::nullopt;
    }
    if( input.action == "MOUSE_MOVE" ) {
        if( !dragActive && hl_fn( input.entry->any_item() ) ) {
            ui_manager::redraw();
        }
        return std::nullopt;
    }
    if( input.action == "SELECT" ) {
        dragActive = false;
        item_location startDragItemCpy = startDragItem;
        startDragItem = item_location();
        if( !input.entry->is_item() ) {
            return std::nullopt;
        }
        item_location endDragItem = input.entry->locations.front();
        if( startDragItemCpy && endDragItem && startDragItemCpy != endDragItem ) {
            if( drag_drop_fn( startDragItemCpy.get_item(), endDragItem.get_item() ) ) {
                clear_fn();
                add_char_fn( u );
            }
            return std::nullopt;
        }
        return std::make_pair( input.entry->any_item(), uistate.unload_auto_contain );
    }
    if( input.action == "ANY_INPUT" ) {
        return std::make_pair( input.entry->any_item(), uistate.unload_auto_contain );
    }
    if( !dragActive && hl_fn( input.entry->any_item() ) ) {
        ui_manager::redraw();
    }
    on_input_fn( input );
    return std::nullopt;
}

std::pair<item_location, bool> unload_selector::execute()
{
    shared_ptr_fast<ui_adaptor> ui = create_or_get_ui_adaptor();
    item_location startDragItem;
    bool dragActive = false;
    while( true ) {
        ui_manager::redraw();
        const inventory_input input = get_input();

        if( input.entry != nullptr ) {
            if( const std::optional<std::pair<item_location, bool>> res = handle_unload_entry_input(
                        input, u, drag_enabled, dragActive, startDragItem,
            [this]() {
            clear_items();
            },
            [this]( Character & ch ) {
                add_character_items( ch );
            },
            [this]( item * a, item * b ) {
                return drag_drop_item( a, b );
            },
            [this]( const item_location & loc ) {
                return highlight( loc );
            },
            [this]( const inventory_input & in ) {
                on_input( in );
            } ) ) {
                return *res;
            }
        } else if( input.action == "QUIT" ) {
            return { item_location(), uistate.unload_auto_contain };
        } else if( input.action == "CONFIRM" ) {
            const inventory_entry &highlighted = get_active_column().get_highlighted();
            if( highlighted && highlighted.is_selectable() ) {
                item to_unload = *highlighted.any_item();
                if( !avatar_action::check_stealing( get_player_character(), to_unload ) ) {
                    return { item_location(), uistate.unload_auto_contain };
                }
                return { highlighted.any_item(), uistate.unload_auto_contain };
            }
        } else if( input.action == "CONTAIN_MODE" ) {
            uistate.unload_auto_contain = !uistate.unload_auto_contain;
            set_hint( hint_string() );
        } else {
            on_input( input );
        }
    }
}

trade_selector::trade_selector( trade_ui *parent, Character &u,
                                inventory_selector_preset const &preset,
                                std::string const &selection_column_title,
                                point const &size, point const &origin )
    : inventory_drop_selector( u, preset, selection_column_title ), _parent( parent ),
      _ctxt_trade( "INVENTORY", keyboard_mode::keychar )
{
    _ctxt_trade.register_action( ACTION_SWITCH_PANES );
    _ctxt_trade.register_action( ACTION_TRADE_CANCEL );
    _ctxt_trade.register_action( ACTION_TRADE_OK );
    _ctxt_trade.register_action( ACTION_AUTOBALANCE );
    _ctxt_trade.register_action( ACTION_BANKBALANCE );
    _ctxt_trade.register_action( "ANY_INPUT" );
    // duplicate this action in the parent ctxt so it shows up in the keybindings menu
    // CANCEL and OK are already set in inventory_selector
    ctxt.register_action( ACTION_SWITCH_PANES );
    ctxt.register_action( ACTION_AUTOBALANCE );
    ctxt.register_action( ACTION_BANKBALANCE );
    if( _parent ) {
        resize( size, origin );
        _ui = create_or_get_ui_adaptor();
    }
}

trade_selector::select_t trade_selector::to_trade() const
{
    return to_use;
}

std::vector<item_location> trade_selector::get_item_locations() const
{
    std::vector<item_location> result;
    std::unordered_set<const item *> seen;
    for( const inventory_column *column : get_all_columns() ) {
        for( const inventory_entry *entry : column->get_entries( []( const inventory_entry & candidate ) {
        return candidate.is_item();
        }, true ) ) {
            entry->cache_denial( preset );
            if( !entry->is_selectable() ) {
                continue;
            }
            for( const item_location &loc : entry->locations ) {
                if( loc && seen.insert( &*loc ).second ) {
                    result.push_back( loc );
                }
            }
        }
    }
    return result;
}

void trade_selector::execute()
{
    debug_print_timer( tp_start() );
    bool exit = false;

    get_active_column().on_activate();

    while( !exit ) {
        _ui->invalidate_ui();
        ui_manager::redraw_invalidated();
        std::string const &action = _ctxt_trade.handle_input();
        if( action == ACTION_SWITCH_PANES ) {
            _parent->pushevent( trade_ui::event::SWITCH );
            get_active_column().on_deactivate();
            exit = true;
        } else if( action == ACTION_TRADE_OK ) {
            _parent->pushevent( trade_ui::event::TRADEOK );
            exit = true;
        } else if( action == ACTION_TRADE_CANCEL ) {
            _parent->pushevent( trade_ui::event::TRADECANCEL );
            exit = true;
        } else if( action == ACTION_AUTOBALANCE ) {
            _parent->autobalance();
        } else if( action == ACTION_BANKBALANCE ) {
            _parent->bank_balance();
        } else {
            input_event const iev = _ctxt_trade.get_raw_input();
            inventory_input const input =
                process_input( ctxt.input_to_action( iev ), iev.get_first_input() );
            inventory_drop_selector::on_input( input );
            if( input.action == "HELP_KEYBINDINGS" ) {
                ctxt.display_menu();
            }
        }
    }
}

void trade_selector::on_toggle()
{
    _parent->recalc_values_cpane();
}

void trade_selector::resize( point const &size, point const &origin )
{
    _fixed_size = size;
    _fixed_origin = origin;
    if( _ui ) {
        _ui->mark_resize();
    }
}

shared_ptr_fast<ui_adaptor> trade_selector::get_ui() const
{
    return _ui;
}

input_context const *trade_selector::get_ctxt() const
{
    return &_ctxt_trade;
}

void inventory_selector::categorize_map_items( bool toggle )
{
    _categorize_map_items = toggle;
}

void inventory_selector::remove_duplicate_itypes( bool include_variants )
{
    for( inventory_column *&column : columns ) {
        column->remove_duplicate_itypes( include_variants );
    }
}

void inventory_selector::draw_columns( const catacurses::window &w )
{
    const auto columns = get_visible_columns();

    const int screen_width = getmaxx( w ) - 2 * ( border + 1 );
    const bool centered = are_columns_centered( screen_width );

    const int free_space = screen_width - get_columns_width( columns );
    const int max_gap = ( columns.size() > 1 ) ? free_space / ( static_cast<int>
                        ( columns.size() ) - 1 ) :
                        free_space;
    const int gap = centered ? max_gap : std::min<int>( max_gap, normal_column_gap );
    const int gap_rounding_error = centered && columns.size() > 1
                                   ? free_space % ( columns.size() - 1 ) : 0;

    size_t x = border + 1;
    size_t y = get_header_height() + border + 1;
    size_t active_x = 0;

    rect_entry_map.clear();
    for( inventory_column * const &elem : columns ) {
        if( &elem == &columns.back() ) {
            x += gap_rounding_error;
        }
        if( !is_active_column( *elem ) ) {
            elem->draw( w, point( x, y ), rect_entry_map );
        } else {
            active_x = x;
        }
        x += elem->get_width() + gap;
    }

    get_active_column().draw( w, point( active_x, y ), rect_entry_map );
    if( empty() ) {
        center_print( w, getmaxy( w ) / 2, c_dark_gray, _( "Your inventory is empty." ) );
    }
}

void inventory_selector::draw_frame( const catacurses::window &w ) const
{
    draw_border( w );

    const int y = border + get_header_height();
    wattron( w, BORDER_COLOR );
    mvwhline( w, point( 0, y ), LINE_XXXO, 1 );
    mvwhline( w, point( getmaxx( w ) - border, y ), LINE_XOXX, 1 );
    wattroff( w, BORDER_COLOR );
}

std::pair<std::string, nc_color> inventory_selector::get_footer( navigation_mode m ) const
{
    if( has_available_choices() ) {
        return std::make_pair( get_navigation_data( m ).name.translated(),
                               get_navigation_data( m ).color );
    }
    return std::make_pair( _( "There are no available choices" ), i_red );
}

void inventory_selector::draw_footer( const catacurses::window &w ) const
{
    if( spopup ) {
        mvwprintz( w_inv, point( 2, getmaxy( w_inv ) - 1 ), c_cyan, "< " );
        mvwprintz( w_inv, point( ( getmaxx( w_inv ) / 2 ) - 4, getmaxy( w_inv ) - 1 ), c_cyan, " >" );

        spopup->query_string( /*loop=*/false, /*draw_only=*/true );
    } else {
        int filter_offset = 0;
        if( has_available_choices() || !filter.empty() ) {
            std::string text = string_format( filter.empty() ? _( "[%s] Filter" ) : _( "[%s] Filter: " ),
                                              ctxt.get_desc( "INVENTORY_FILTER" ) );
            filter_offset = utf8_width( text + filter ) + 6;

            mvwprintz( w, point( 2, getmaxy( w ) - border ), c_light_gray, "< " );
            wprintz( w, c_light_gray, text );
            wprintz( w, c_white, filter );
            wprintz( w, c_light_gray, " >" );
        }

        right_print( w, getmaxy( w ) - border, border + 1, c_light_gray,
                     string_format( "< [%s] %s >", ctxt.get_desc( "VIEW_CATEGORY_MODE" ),
                                    _( io::enum_to_string( _uimode ) ) ) );
        const auto footer = get_footer( mode );
        if( !footer.first.empty() ) {
            const int string_width = utf8_width( footer.first );
            const int x1 = filter_offset + std::max( getmaxx( w ) - string_width - filter_offset, 0 ) / 2;
            const int x2 = x1 + string_width - 1;
            const int y = getmaxy( w ) - border;

            mvwprintz( w, point( x1, y ), footer.second, footer.first );
            wattron( w, c_light_gray );
            mvwaddch( w, point( x1 - 1, y ), ' ' );
            mvwaddch( w, point( x2 + 1, y ), ' ' );
            mvwaddch( w, point( x1 - 2, y ), LINE_XOXX );
            mvwaddch( w, point( x2 + 2, y ), LINE_XXXO );
            wattroff( w, c_light_gray );
        }
    }
}
