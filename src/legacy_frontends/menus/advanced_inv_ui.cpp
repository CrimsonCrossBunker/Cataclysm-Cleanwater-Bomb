#include "legacy_frontends/menus/advanced_inv.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <memory>
#include <string>
#include <unordered_set>
#include <vector>

#include "avatar.h"
#include "domains/character/char_inventory_ops.h"
#include "domains/items/advanced_inv_area.h"
#include "domains/items/advanced_inv_listitem.h"
#include "domains/items/item_category.h"
#include "domains/items/item_combat_ops.h"
#include "domains/items/item_display_ops.h"
#include "domains/items/item_pockets_ops.h"
#include "domains/items/item_tname.h"
#include "domains/map/map_items_ops.h"
#include "domains/map/point.h"
#include "domains/systems/calendar.h"
#include "domains/systems/catacharset.h"
#include "domains/systems/color.h"
#include "domains/systems/options.h"
#include "domains/systems/string_formatter.h"
#include "domains/systems/translations.h"
#include "domains/systems/units.h"
#include "domains/systems/units_utility.h"
#include "game.h"
#include "item.h"
#include "legacy_frontends/curses/cursesdef.h"
#include "legacy_frontends/frontend_lifecycle.h"
#include "legacy_frontends/input/input_context.h"
#include "legacy_frontends/menus/advanced_inv_pagination.h"
#include "legacy_frontends/menus/panels.h"
#include "legacy_frontends/menus/string_input_popup.h"
#include "legacy_frontends/menus/ui_manager.h"
#include "legacy_frontends/menus/uilist.h"
#include "legacy_frontends/output.h"
#include "legacy_frontends/output_ui.h"
#include "legacy_frontends/uistate.h"
#include "domains/vehicles/vehicle.h"
#include "domains/items/inventory.h"

namespace
{
struct aim_row_layout {
    bool compact = false;
    size_t name_startpos = 4;
    size_t src_startpos = 0;
    int src_col_width = 2;
    size_t amt_startpos = 0;
    size_t weight_startpos = 0;
    size_t vol_startpos = 0;
    int max_name_length = 0;
};

int compute_aim_src_col_width(
    const std::array<advanced_inv_area, NUM_AIM_LOCATIONS> &squares )
{
    int max_width = 2;
    for( const advanced_inv_area &area : squares ) {
        if( area.id == AIM_ALL || area.id == AIM_PARENT ) {
            continue;
        }
        max_width = std::max( max_width, utf8_width( area.shortname ) );
    }
    return std::clamp( max_width, 2, 6 );
}

std::unordered_set<const item *> collect_other_pane_containers(
    const advanced_inventory_pane &other_pane )
{
    std::unordered_set<const item *> result;
    if( !other_pane.container ) {
        return result;
    }
    item_location parent_recursive = other_pane.container;
    result.insert( parent_recursive.get_item() );
    while( parent_recursive.has_parent() ) {
        parent_recursive = parent_recursive.parent_item();
        result.insert( parent_recursive.get_item() );
    }
    return result;
}

void print_pane_capacity( const advanced_inventory_pane &pane, const advanced_inv_area &square,
                          map &here, const Character &player_character,
                          int columns, nc_color norm )
{
    const catacurses::window &window = pane.window;
    if( pane.get_area() == AIM_INVENTORY || pane.get_area() == AIM_WORN ||
        ( pane.get_area() == AIM_CONTAINER && pane.container ) ) {
        double weight_carried = 0.0;
        double weight_capacity = 0.0;
        units::volume volume_carried;
        units::volume volume_capacity;
        if( pane.get_area() == AIM_CONTAINER ) {
            weight_carried = convert_weight( ccb::domains::items::get_total_contained_weight(
                                                 *( pane.container ) ) );
            weight_capacity = convert_weight( ccb::domains::items::get_total_weight_capacity(
                                                  *( pane.container ) ) );
            volume_carried = ccb::domains::items::get_contents_volume( *( pane.container ) );
            volume_capacity = ccb::domains::items::get_volume_capacity( *( pane.container ) );
        } else {
            weight_carried = convert_weight( player_character.weight_carried() );
            weight_capacity = convert_weight( player_character.weight_capacity() );
            volume_carried = ccb::domains::character::volume_capacity( player_character ) -
                             ccb::domains::character::free_space( player_character );
            volume_capacity = ccb::domains::character::volume_capacity( player_character );
        }
        const std::string formatted_head = string_format( "%.1f/%.1f %s  %s/%s %s",
                                           weight_carried, weight_capacity, weight_units(),
                                           format_volume( volume_carried ),
                                           format_volume( volume_capacity ),
                                           volume_units_abbr() );
        const int hrightcol = columns - 1 - utf8_width( formatted_head );
        nc_color color = weight_carried > weight_capacity ? c_red : c_light_green;
        mvwprintz( window, point( hrightcol, 4 ), color, "%.1f", weight_carried );
        wprintz( window, c_light_gray, "/%.1f %s  ", weight_capacity, weight_units() );
        color = volume_carried.value() > volume_capacity.value() ? c_red : c_light_green;
        wprintz( window, color, format_volume( volume_carried ) );
        wprintz( window, c_light_gray, "/%s %s", format_volume( volume_capacity ), volume_units_abbr() );
        return;
    }

    std::string formatted_head;
    if( pane.get_area() == AIM_ALL ) {
        formatted_head = string_format( "%3.1f %s  %s %s",
                                        convert_weight( square.weight ), weight_units(),
                                        format_volume( square.volume ), volume_units_abbr() );
    } else {
        units::volume maxvolume = 0_ml;
        if( pane.get_area() == AIM_CONTAINER && pane.container ) {
            maxvolume = ccb::domains::items::get_volume_capacity( *( pane.container ) );
        } else if( pane.in_vehicle() ) {
            for( const int part_idx : square.get_vehicle_cargo_parts() ) {
                maxvolume += square.veh->get_items( square.veh->part( part_idx ) ).max_volume();
            }
        } else {
            maxvolume = ccb::domains::maps::max_volume( here, square.pos );
        }
        formatted_head = string_format( "%3.1f %s  %s/%s %s",
                                        convert_weight( pane.in_vehicle() ? square.weight_veh : square.weight ),
                                        weight_units(),
                                        format_volume( pane.in_vehicle() ? square.volume_veh : square.volume ),
                                        format_volume( maxvolume ), volume_units_abbr() );
    }
    mvwprintz( window, point( columns - 1 - utf8_width( formatted_head ), 4 ), norm, formatted_head );
}

aim_row_layout compute_and_print_columns_header( const catacurses::window &window,
        const std::array<advanced_inv_area, NUM_AIM_LOCATIONS> &squares,
        bool show_src, int columns )
{
    aim_row_layout layout;
    layout.compact = TERMX <= 100;
    const int lastcol = columns - 2;
    layout.name_startpos = layout.compact ? 1 : 4;
    layout.src_col_width = compute_aim_src_col_width( squares );
    layout.amt_startpos = std::max( 0, lastcol - 15 );
    layout.src_startpos = std::max( 0, lastcol - 15 - layout.src_col_width - 1 );
    layout.weight_startpos = std::max( 0, lastcol - 10 );
    layout.vol_startpos = std::max( 0, lastcol - 4 );
    layout.max_name_length = std::max( 0,
                                       static_cast<int>( layout.amt_startpos ) -
                                       static_cast<int>( layout.name_startpos ) - 1 );

    //~ Items list header (length type 1). Table fields length without spaces: amt - 4, weight - 5, vol - 4.
    const int table_hdr_len1 = utf8_width( _( "amt weight vol" ) );
    //~ Items list header (length type 2). Table fields length without spaces: src - 2, amt - 4, weight - 5, vol - 4.
    const int table_hdr_len2 = utf8_width( _( "src amt weight vol" ) );

    mvwprintz( window, point( layout.compact ? 1 : 4, 5 ), c_light_gray, _( "Name" ) );
    if( show_src && !layout.compact ) {
        mvwprintz( window, point( lastcol - table_hdr_len2 + 1, 5 ), c_light_gray,
                   _( "src amt weight vol" ) );
        layout.max_name_length = std::max( 0,
                                           static_cast<int>( layout.src_startpos ) -
                                           static_cast<int>( layout.name_startpos ) - 1 );
    } else {
        mvwprintz( window, point( lastcol - table_hdr_len1 + 1, 5 ), c_light_gray,
                   _( "amt weight vol" ) );
    }
    return layout;
}

std::string build_aim_item_name( const advanced_inv_listitem &sitem,
                                 const Character &player_character )
{
    const item &it = *sitem.items.front();
    std::string item_name;
    std::string stolen_string;
    bool stolen = false;
    if( !it.is_owned_by( player_character, true ) ) {
        stolen_string = "<color_light_red>!</color>";
        stolen = true;
    }
    if( ccb::domains::items::is_money( it ) ) {
        unsigned int charges_total = 0;
        for( const item_location &loc : sitem.items ) {
            charges_total += loc->ammo_remaining();
        }
        const std::string money_str = ccb::domains::items::display_money( it, sitem.items.size(),
                                      charges_total );
        item_name = stolen ? string_format( "%s %s", stolen_string, money_str ) : money_str;
    } else {
        const std::string base_name = it.count_by_charges()
                                      ? ccb::domains::items::display_name_with_count( it, sitem.amount, true )
                                      : it.display_name( sitem.stacks, true );
        item_name = stolen ? string_format( "%s %s", stolen_string, base_name ) : base_name;
    }
    if( get_option<bool>( "ITEM_SYMBOLS" ) ) {
        item_name = string_format( "%s %s", it.symbol(), item_name );
    }
    return item_name;
}

void print_aim_item_metrics( const catacurses::window &window, const advanced_inv_listitem &sitem,
                             int item_line, bool selected, nc_color thiscolor,
                             nc_color thiscolordark, const aim_row_layout &layout )
{
    if( sitem.stacks >= 1 ) {
        mvwprintz( window, point( layout.amt_startpos, 6 + item_line ), thiscolor, "%4d", sitem.stacks );
    }

    double it_weight = convert_weight( sitem.weight );
    size_t w_precision;
    nc_color print_color = it_weight > 0 ? thiscolor : thiscolordark;
    if( it_weight >= 1000.0 ) {
        if( it_weight >= 10000.0 ) {
            print_color = selected ? hilite( c_red ) : c_red;
            it_weight = 9999.0;
        }
        w_precision = 0;
    } else if( it_weight >= 100.0 ) {
        w_precision = 1;
    } else {
        w_precision = 2;
    }
    mvwprintz( window, point( layout.weight_startpos, 6 + item_line ), print_color, "%5.*f",
               w_precision, it_weight );

    bool it_vol_truncated = false;
    double it_vol_value = 0.0;
    std::string it_vol = format_volume( sitem.volume, 5, &it_vol_truncated, &it_vol_value );
    if( it_vol_truncated && it_vol_value > 0.0 ) {
        print_color = selected ? hilite( c_red ) : c_red;
    } else {
        print_color = sitem.volume.value() > 0 ? thiscolor : thiscolordark;
    }
    mvwprintz( window, point( layout.vol_startpos, 6 + item_line ), print_color, it_vol );
}

void print_aim_item_row( advanced_inventory_pane &pane,
                         const std::array<advanced_inv_area, NUM_AIM_LOCATIONS> &squares,
                         const advanced_inv_listitem &sitem, int item_line,
                         bool active, bool selected, bool in_category_mode,
                         const std::unordered_set<const item *> &other_pane_conts,
                         const std::string &spaces, const aim_row_layout &layout,
                         const Character &player_character )
{
    const catacurses::window &window = pane.window;
    const item &it = *sitem.items.front();
    nc_color thiscolor = active ? c_white : c_dark_gray;
    if( active ) {
        if( ccb::domains::items::is_food_container( it ) && !it.is_craft() &&
            ccb::domains::items::num_item_stacks( it ) == 1 ) {
            thiscolor = ccb::domains::items::color_in_inventory(
                            *it.all_items_top().front(), &player_character );
        } else {
            thiscolor = ccb::domains::items::color_in_inventory( it, &player_character );
        }
    }
    nc_color thiscolordark = c_dark_gray;
    if( selected ) {
        if( !other_pane_conts.empty() && other_pane_conts.count( &it ) == 1 ) {
            pane.other_cont = item_line;
            thiscolor = c_white_yellow;
        } else {
            thiscolor = in_category_mode && pane.sortby == SORTBY_CATEGORY
                        ? c_white_red : hilite( c_white );
        }
        thiscolordark = hilite( thiscolordark );
        mvwprintz( window, point( 1, 6 + item_line ), thiscolor,
                   layout.compact ? "  %s" : ">>%s", spaces );
    } else if( !other_pane_conts.empty() && other_pane_conts.count( &it ) == 1 ) {
        pane.other_cont = item_line;
        thiscolor = i_brown;
        mvwprintz( window, point( 1, 6 + item_line ), thiscolor, spaces );
    }

    const std::string item_name = build_aim_item_name( sitem, player_character );
    trim_and_print( window, point( layout.compact ? 1 : 4, 6 + item_line ), layout.max_name_length,
                    thiscolor, selected ? remove_color_tags( item_name ) : item_name );
    if( pane.get_area() == AIM_ALL && !layout.compact ) {
        trim_and_print( window, point( layout.src_startpos, 6 + item_line ),
                        layout.src_col_width, thiscolor, squares[sitem.area].shortname );
    }
    print_aim_item_metrics( window, sitem, item_line, selected, thiscolor, thiscolordark, layout );
    if( active && sitem.autopickup ) {
        mvwprintz( window, point( 1, 6 + item_line ),
                   magenta_background( ccb::domains::items::color_in_inventory( it, &player_character ) ),
                   layout.compact ? it.tname().substr( 0, 1 ) : ">" );
    }
}
} // namespace

void advanced_inventory::print_items( side p, bool active )
{
    map &here = get_map();
    advanced_inventory_pane &pane = panes[p];
    const auto &items = pane.items;
    const catacurses::window &window = pane.window;
    const int index = pane.index;
    pane.other_cont = -1;
    const std::unordered_set<const item *> other_pane_conts =
        collect_other_pane_containers( panes[-p + 1] );
    const int columns = getmaxx( window );
    const std::string spaces( columns - 4, ' ' );
    const nc_color norm = active ? c_white : c_dark_gray;
    Character &player_character = get_player_character();

    print_pane_capacity( pane, squares[pane.get_area()], here, player_character, columns, norm );
    const aim_row_layout layout = compute_and_print_columns_header(
                                      window, squares, pane.get_area() == AIM_ALL, columns );

    int pageStart = 0;
    advanced_inventory_pagination pagination( linesPerPage, pane );
    if( !items.empty() ) {
        for( int i = 0; i <= index; i++ ) {
            if( pagination.step( i ) ) {
                pageStart = i;
            }
        }
    }

    pagination.reset_page();
    for( size_t i = pageStart; i < items.size(); i++ ) {
        const advanced_inv_listitem &sitem = items[i];
        const int line = pagination.line;
        int item_line = line;
        if( pane.sortby == SORTBY_CATEGORY && pagination.new_category( sitem.cat ) ) {
            if( line == linesPerPage - 1 ) {
                break;
            }
            mvwprintz( window, point( ( columns - utf8_width( sitem.cat->name_header() ) - 6 ) / 2,
                                      6 + line ), c_cyan, "[%s]", sitem.cat->name_header() );
            item_line = line + 1;
        }
        print_aim_item_row( pane, squares, sitem, item_line, active,
                            active && index == static_cast<int>( i ),
                            inCategoryMode, other_pane_conts, spaces, layout, player_character );
        if( pagination.step( i ) ) {
            break;
        }
    }
}

int advanced_inventory::print_header( advanced_inventory_pane &pane, aim_location sel )
{
    const catacurses::window &window = pane.window;
    int area = pane.get_area();
    int wwidth = getmaxx( window );
    int ofs = wwidth - 25 - 2 - 14;
    int min_x = wwidth;
    for( int i = 0; i < NUM_AIM_LOCATIONS; ++i ) {
        int data_location = screen_relative_location( static_cast<aim_location>( i ) );
        bool can_put_items = squares[data_location].canputitems( pane.get_cur_item_ptr() != nullptr ?
                             pane.get_cur_item_ptr()->items.front() : item_location::nowhere );
        const char *bracket = pane.container_base_loc == data_location ||
                              data_location == AIM_CONTAINER ? "><" :
                              squares[data_location].can_store_in_vehicle() ||
                              data_location == AIM_PARENT ? "<>" : "[]";
        bool in_vehicle = pane.in_vehicle() && data_location == area && sel == area &&
                          area != AIM_ALL;
        bool all_brackets = area == AIM_ALL && ( data_location >= AIM_SOUTHWEST &&
                            data_location <= AIM_NORTHEAST );
        nc_color bcolor = c_red;
        nc_color kcolor = c_red;
        if( can_put_items ) {
            bcolor = in_vehicle ? c_light_blue :
                     pane.container_base_loc == data_location ? c_brown :
                     data_location == AIM_CONTAINER ? c_dark_gray :
                     area == data_location || all_brackets ? c_light_gray : c_dark_gray;
            kcolor = data_location == AIM_CONTAINER ? c_dark_gray :
                     area == data_location ? c_white :
                     sel == data_location || pane.container_base_loc == data_location ? c_light_gray : c_dark_gray;
        } else if( data_location == AIM_PARENT && pane.container ) {
            bcolor = c_light_gray;
            kcolor = c_white;
        }
        const std::string key = get_location_key( static_cast<aim_location>( i ) );
        const point p( squares[i].hscreen + point( ofs, 0 ) );
        min_x = std::min( min_x, p.x );
        mvwprintz( window, p, bcolor, "%c", bracket[0] );
        wprintz( window, kcolor, "%s", in_vehicle && sel != AIM_DRAGGED ? "V" : key );
        wprintz( window, bcolor, "%c", bracket[1] );
    }
    return min_x;
}

void advanced_inventory::redraw_pane( side p )
{
    input_context ctxt( "ADVANCED_INVENTORY" );
    advanced_inventory_pane &pane = panes[p];
    if( recalc || pane.recalc ) {
        recalc_pane( p );
    }
    pane.fix_index();

    const bool active = p == src;
    const advanced_inv_area &square = squares[pane.get_area()];
    catacurses::window w = pane.window;
    werase( w );
    print_items( p, active );

    advanced_inv_listitem *itm = pane.get_cur_item_ptr();
    int width = print_header( pane, itm != nullptr ? itm->area : pane.get_area() );
    bool same_as_dragged = ( square.id >= AIM_SOUTHWEST && square.id <= AIM_NORTHEAST ) &&
                           square.id != AIM_CENTER && panes[p].in_vehicle() &&
                           square.off == squares[AIM_DRAGGED].off;
    const advanced_inv_area &sq = same_as_dragged ? squares[AIM_DRAGGED] : square;
    bool car = square.can_store_in_vehicle() && panes[p].in_vehicle() && sq.id != AIM_DRAGGED;
    std::string name = utf8_truncate( car ? sq.veh->name : sq.name, width );
    std::string desc = pane.container ? pane.container->tname( 1, false ) : sq.desc[car];
    width -= 2 + 1;
    trim_and_print( w, point( 2, 1 ), width, active ? c_green : c_light_gray, name );
    trim_and_print( w, point( 2, 2 ), width, active ? c_light_blue : c_dark_gray, desc );
    trim_and_print( w, point( 2, 3 ), width, active ? c_cyan : c_dark_gray, square.flags );

    if( active ) {
        advanced_inventory_pagination pagination( linesPerPage, pane );
        int cur_page = 0;
        for( int i = 0; i < static_cast<int>( pane.items.size() ); i++ ) {
            pagination.step( i );
            if( i == pane.index ) {
                cur_page = pagination.page;
            }
        }
        mvwprintz( w, point( 2, 4 ), c_light_blue, _( "[<] page %1$d of %2$d [>]" ), cur_page + 1,
                   pagination.page + 1 );
        wattron( w, c_cyan );
    }
    draw_border( w, active ? BORDER_COLOR : c_dark_gray );
    mvwprintw( w, point( 3, 0 ), _( "< [%s] Sort: %s >" ), ctxt.get_desc( "SORT" ),
               get_sortname( pane.sortby ) );
    int max = square.max_size;
    if( max > 0 ) {
        int itemcount = square.get_item_count( get_player_character() );
        int fmtw = 7 + ( itemcount > 99 ? 3 : itemcount > 9 ? 2 : 1 ) +
                   ( max > 99 ? 3 : max > 9 ? 2 : 1 );
        mvwprintz( w, point( w_width / 2 - fmtw, 0 ), active ? c_white : c_dark_gray, "< %d/%d >",
                   itemcount, max );
    }

    std::string fprefix = string_format( _( "[%s] Filter" ), ctxt.get_desc( "FILTER" ) );
    const std::string &filter = pane.get_filter();
    if( !filter_edit ) {
        if( !filter.empty() ) {
            mvwprintw( w, point( 2, getmaxy( w ) - 1 ), "< %s: %s >", fprefix, filter );
        } else {
            mvwprintw( w, point( 2, getmaxy( w ) - 1 ), "< %s >", fprefix );
        }
    }
    if( active ) {
        wattroff( w, c_white );
    }
    if( !filter_edit && !filter.empty() ) {
        std::string fsuffix = string_format( _( "[%s] Reset" ), ctxt.get_desc( "RESET_FILTER" ) );
        mvwprintz( w, point( 6 + utf8_width( fprefix ), getmaxy( w ) - 1 ), c_white, filter );
        mvwprintz( w, point( getmaxx( w ) - utf8_width( fsuffix ) - 2, getmaxy( w ) - 1 ), c_white, "%s",
                   fsuffix );
    }
}

bool advanced_inventory::show_sort_menu( advanced_inventory_pane &pane )
{
    uilist sm;
    sm.text = _( "Sort by…" );
    sm.addentry( SORTBY_NONE, true, 'u', _( "Unsorted (recently added first)" ) );
    sm.addentry( SORTBY_NAME, true, 'n', get_sortname( SORTBY_NAME ) );
    sm.addentry( SORTBY_WEIGHT, true, 'w', get_sortname( SORTBY_WEIGHT ) );
    sm.addentry( SORTBY_VOLUME, true, 'v', get_sortname( SORTBY_VOLUME ) );
    sm.addentry( SORTBY_DENSITY, true, 'd', get_sortname( SORTBY_DENSITY ) );
    sm.addentry( SORTBY_CHARGES, true, 'x', get_sortname( SORTBY_CHARGES ) );
    sm.addentry( SORTBY_CATEGORY, true, 'c', get_sortname( SORTBY_CATEGORY ) );
    sm.addentry( SORTBY_DAMAGE, true, 'o', get_sortname( SORTBY_DAMAGE ) );
    sm.addentry( SORTBY_AMMO, true, 'a', get_sortname( SORTBY_AMMO ) );
    sm.addentry( SORTBY_SPOILAGE, true, 's', get_sortname( SORTBY_SPOILAGE ) );
    sm.addentry( SORTBY_PRICE, true, 'b', get_sortname( SORTBY_PRICE ) );
    sm.addentry( SORTBY_PRICEPERVOLUME, true, 'r', get_sortname( SORTBY_PRICEPERVOLUME ) );
    sm.addentry( SORTBY_PRICEPERWEIGHT, true, 'g', get_sortname( SORTBY_PRICEPERWEIGHT ) );
    sm.addentry( SORTBY_STACKS, true, 't', get_sortname( SORTBY_STACKS ) );
    sm.selected = pane.sortby - SORTBY_NONE;
    sm.query();
    if( sm.ret < SORTBY_NONE ) {
        return false;
    }
    pane.sortby = static_cast<advanced_inv_sortby>( sm.ret );
    return true;
}

input_context advanced_inventory::register_ctxt() const
{
    input_context ctxt( "ADVANCED_INVENTORY" );
#if defined(__ANDROID__)
    ctxt.set_hud_scene( "inventory.advanced", _( "Advanced inventory" ) );
#endif
    for( const char *act : {
             "HELP_KEYBINDINGS", "QUIT", "UP", "DOWN", "LEFT", "RIGHT",
             "PAGE_DOWN", "PAGE_UP", "HOME", "END", "TOGGLE_TAB", "TOGGLE_VEH",
             "FILTER", "RESET_FILTER", "EXAMINE", "EXAMINE_CONTENTS", "UNLOAD_CONTAINER",
             "SORT", "TOGGLE_AUTO_PICKUP", "TOGGLE_FAVORITE", "MOVE_SINGLE_ITEM",
             "MOVE_VARIABLE_ITEM", "MOVE_ITEM_STACK", "MOVE_ALL_ITEMS", "CATEGORY_SELECTION",
             "ITEMS_NW", "ITEMS_N", "ITEMS_NE", "ITEMS_W", "ITEMS_CE", "ITEMS_E",
             "ITEMS_SW", "ITEMS_S", "ITEMS_SE", "ITEMS_INVENTORY", "ITEMS_WORN",
             "ITEMS_AROUND", "ITEMS_DRAGGED_CONTAINER", "ITEMS_CONTAINER", "ITEMS_PARENT",
             "ITEMS_DEFAULT", "SAVE_DEFAULT"
         } ) {
        ctxt.register_action( act );
    }
    return ctxt;
}

void advanced_inventory::redraw_sidebar()
{
    input_context ctxt( "ADVANCED_INVENTORY" );
    ctxt.register_action( "HELP_KEYBINDINGS" );

    werase( head );
    werase( minimap );
    werase( mm_border );
    draw_border( head );
    ccb::legacy_frontends::menus::display_messages_in_window( head, 2, 1, w_width - 1,
            head_height - 2 );
    draw_minimap();
    right_print( head, 0, +3, c_white, string_format(
                     _( "< [<color_yellow>%s</color>] keybindings >" ),
                     ctxt.get_desc( "HELP_KEYBINDINGS" ) ) );
    if( ccb::domains::character::has_watch( get_player_character() ) ) {
        const std::string time = to_string_time_of_day( calendar::turn );
        mvwprintz( head, point( 2, 0 ), c_white, time );
    }
    wnoutrefresh( head );
    refresh_minimap();
}

void advanced_inventory::layout_windows()
{
    constexpr int min_w_height = 10;
    const int min_w_width = FULL_SCREEN_WIDTH;
    const int max_w_width = get_option<bool>( "AIM_WIDTH" ) ? TERMX : std::max( 120,
                            TERMX - 2 * ( panel_manager::get_manager().get_width_right() +
                                          panel_manager::get_manager().get_width_left() ) );

    w_height = std::max( min_w_height, TERMY - head_height );
    w_width = std::clamp( TERMX, min_w_width, max_w_width );
    headstart = 0;
    colstart = TERMX > w_width ? ( TERMX - w_width ) / 2 : 0;

    head = catacurses::newwin( head_height, w_width - minimap_width, point( colstart, headstart ) );
    mm_border = catacurses::newwin( minimap_height + 2, minimap_width + 2,
                                    point( colstart + ( w_width - ( minimap_width + 2 ) ), headstart ) );
    minimap = catacurses::newwin( minimap_height, minimap_width,
                                  point( colstart + ( w_width - ( minimap_width + 1 ) ), headstart + 1 ) );
    panes[left].window = catacurses::newwin( w_height, w_width / 2, point( colstart,
                         headstart + head_height ) );
    panes[right].window = catacurses::newwin( w_height, w_width / 2, point( colstart + w_width / 2,
                          headstart + head_height ) );
    linesPerPage = w_height - 2 - 5;

    if( filter_edit && spopup ) {
        spopup->window( panes[src].window, point( 4, w_height - 1 ), w_width / 2 - 4 );
    }
}

void advanced_inventory::setup_display_ui()
{
    ui = std::make_unique<ui_adaptor>();
    ui->on_screen_resize( [&]( ui_adaptor & ui ) {
        layout_windows();
        ui.position( point( colstart, headstart ), point( w_width, head_height + w_height ) );
    } );
    ui->mark_resize();

    ui->on_redraw( [&]( const ui_adaptor & ) {
        if( always_recalc ) {
            recalc = true;
        }
        redraw_pane( advanced_inventory::side::left );
        redraw_pane( advanced_inventory::side::right );
        if( panes[0].other_cont > -1 && panes[0].other_cont < linesPerPage ) {
            mvwprintz( panes[0].window, point( w_width / 2 - 1, panes[0].other_cont + 6 ), i_brown, " " );
            mvwprintz( panes[1].window, point( 0, panes[0].other_cont + 6 ), c_brown, "▶" );
        } else if( panes[1].other_cont > -1 && panes[1].other_cont < linesPerPage ) {
            mvwprintz( panes[0].window, point( w_width / 2 - 1, panes[1].other_cont + 6 ), c_brown, "◀" );
            mvwprintz( panes[1].window, point( 0, panes[1].other_cont + 6 ), i_brown, " " );
        }
        wnoutrefresh( panes[src].window );
        wnoutrefresh( panes[dest].window );
        redraw_sidebar();

        if( filter_edit && spopup ) {
            draw_item_filter_rules( panes[dest].window, 1, w_height - 2, item_filter_type::FILTER );
            mvwprintz( panes[src].window, point( 2, getmaxy( panes[src].window ) - 1 ), c_cyan, "< " );
            mvwprintz( panes[src].window, point( w_width / 2 - 4, getmaxy( panes[src].window ) - 1 ),
                       c_cyan, " >" );
            spopup->query_string( /*loop=*/false, /*draw_only=*/true );
        }
    } );
}

void advanced_inventory::display()
{
    avatar &player_character = get_avatar();
    if( !shortcut_context ) {
        shortcut_context = std::make_shared<input_context>( "ADVANCED_INVENTORY" );
        *shortcut_context = register_ctxt();
    }
    const std::shared_ptr<input_context> active_shortcuts = shortcut_context;
    input_context &ctxt = *active_shortcuts;
    input_context::scoped_activation active_context( ctxt );

    exit = false;
    if( !is_processing() ) {
        player_character.inventory_state().inv->restack( player_character );
        recalc = true;
        g->wait_popup_reset();
    }
    if( !is_visible() ) {
        init();
        setup_display_ui();
    }

    while( !exit ) {
        if( player_character.get_moves() < 0 ) {
            do_return_entry();
            return;
        }
        if( ui ) {
            ui->invalidate_ui();
            if( recalc ) {
                g->invalidate_main_ui_adaptor();
            }
            ui_manager::redraw_invalidated();
        }
        if( !is_processing() && move_all_items_and_waiting_to_quit ) {
            break;
        }
        process_action( ctxt.handle_input() );
    }
}
