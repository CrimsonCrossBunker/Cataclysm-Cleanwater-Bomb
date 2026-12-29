#include "domains/systems/options.h"

#include <algorithm>
#include <cstddef>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

#include "core/android_ui_mode.h"
#include "domains/game/worldfactory.h"
#include "domains/map/cuboid_rectangle.h"
#include "domains/map/point.h"
#include "domains/systems/cata_utility.h"
#include "domains/systems/catacharset.h"
#include "domains/systems/color.h"
#include "domains/systems/debug.h"
#include "domains/systems/game_constants.h"
#include "domains/systems/output_text.h"
#include "domains/systems/sounds.h"
#include "domains/systems/translations.h"
#include "legacy_frontends/curses/cursesdef.h"
#include "legacy_frontends/frontend_lifecycle.h"
#include "legacy_frontends/input/input_context.h"
#include "legacy_frontends/legacy_world_globals.h"
#include "legacy_frontends/menus/input_popup.h"
#include "legacy_frontends/menus/options_helpers.h"
#include "legacy_frontends/menus/popup.h"
#include "legacy_frontends/menus/ui_manager.h"
#include "legacy_frontends/output.h"
#include "legacy_frontends/output_ui.h"
#include "legacy_frontends/worldfactory_ui.h"

#if defined(__ANDROID__)
    #include "legacy_frontends/menus/android_native_ui.h"
#endif

namespace
{
using ccb::legacy_frontends::options_split::format_ui_item_tooltip;
using ccb::legacy_frontends::options_split::options_show_state;
using ccb::legacy_frontends::options_split::ui_item_kind;
using ccb::legacy_frontends::options_split::ui_options_page;
using ccb::legacy_frontends::options_split::ui_page_item;

struct string_col {
    std::string s;
    nc_color col = c_black;
    string_col() = default;
    string_col( const std::string &s, nc_color col ) : s( s ), col( col ) { }
};

struct options_loop_ui {
    options_show_state &state;
    int iCurrentPage = 0;
    int iCurrentLine = 0;
    int iStartPos = 0;
    int iWorldOffset = 0;
    int iMinScreenWidth = 0;
    static constexpr int iTooltipHeight = 7;
    int iContentHeight = 0;
    bool recalc_startpos = false;
    size_t sel_worldgen_tab = 1;
    std::map<size_t, inclusive_rectangle<point>> worldgen_tab_map;
    std::map<int, inclusive_rectangle<point>> opt_tab_map;
    std::map<int, inclusive_rectangle<point>> opt_line_map;
    std::set<int> vert_lines{ 4, 60 };
    catacurses::window w_options_border;
    catacurses::window w_options_tooltip;
    catacurses::window w_options_header;
    catacurses::window w_options;

    explicit options_loop_ui( options_show_state &s )
        : state( s ),
          iCurrentPage( s.world_options_only ? s.world_opt_page : 0 ),
          iWorldOffset( s.world_options_only ? 2 : 0 ) {
    }
};

void draw_borders_external( const catacurses::window &w, int horizontal_level,
                            const std::set<int> &vert_lines, const bool world_options_only )
{
    if( !world_options_only ) {
        draw_border( w, BORDER_COLOR, _( "Options" ) );
    }
    wattron( w, BORDER_COLOR );
    mvwaddch( w, point( 0, horizontal_level ), LINE_XXXO );
    mvwaddch( w, point( getmaxx( w ) - 1, horizontal_level ), LINE_XOXX );
    for( const int &x : vert_lines ) {
        mvwaddch( w, point( x + 1, getmaxy( w ) - 1 ), LINE_XXOX );
    }
    wattroff( w, BORDER_COLOR );
    wnoutrefresh( w );
}

void draw_borders_internal( const catacurses::window &w, const std::set<int> &vert_lines )
{
    wattron( w, BORDER_COLOR );
    mvwhline( w, point::zero, LINE_OXOX, getmaxx( w ) );
    for( const int &x : vert_lines ) {
        mvwaddch( w, point( x, 0 ), LINE_OXXX );
    }
    wattroff( w, BORDER_COLOR );
    wnoutrefresh( w );
}

options_manager::options_container &active_page_options( options_show_state &state,
        int current_page )
{
    return ( state.ingame || state.world_options_only ) && current_page == state.world_opt_page
           ? state.active_world_options : state.options;
}

bool is_ui_item_visible( const options_show_state &state, const ui_page_item &it )
{
    switch( it.kind ) {
        case ui_item_kind::group_header:
            return true;
        case ui_item_kind::blank_line:
            return state.groups_state.at( it.group );
        case ui_item_kind::option:
            return state.groups_state.at( it.group ) && state.show_option( it.data );
    }
    return false;
}

bool is_ui_item_selectable( const options_show_state &state, const ui_page_item &it )
{
    return it.kind != ui_item_kind::blank_line && is_ui_item_visible( state, it );
}

std::pair<string_col, string_col> fmt_ui_name_value(
    const options_show_state &state, const options_manager::options_container &cOPTIONS,
    const ui_page_item &it, bool is_selected )
{
    const char *in_group_prefix = ": ";
    switch( it.kind ) {
        case ui_item_kind::blank_line:
            return { string_col( it.group.empty() ? "" : in_group_prefix, c_white ), string_col() };
        case ui_item_kind::group_header: {
            const bool expanded = state.groups_state.at( it.group );
            return { string_col( ( expanded ? "- " : "+ " ) + it.group_name, c_white ), string_col() };
        }
        case ui_item_kind::option: {
            const options_manager::cOpt &opt = cOPTIONS.find( it.data )->second;
            const bool has_prereq = opt.hasPrerequisite();
            const bool prereq_met = opt.checkPrerequisite();
            const std::string name_prefix = it.group.empty() ? "" : in_group_prefix;
            string_col name( name_prefix + opt.getMenuText(),
                             !has_prereq || prereq_met ? c_white : c_light_gray );
            nc_color line_color = c_light_green;
            if( has_prereq && !prereq_met ) {
                line_color = c_light_gray;
            } else if( opt.getValue() == "false" || opt.getValue() == "disabled" ||
                       opt.getValue() == "off" ) {
                line_color = c_light_red;
            }
            return { name, string_col( opt.getValueName(), is_selected ? hilite( line_color ) : line_color ) };
        }
    }
    return {};
}

void init_options_windows( options_loop_ui &ui_state, ui_adaptor &ui )
{
    ui_state.recalc_startpos = true;
    auto sync_term_opt = [&]( const char *opt_name ) {
        if( ui_state.state.options.find( opt_name ) == ui_state.state.options.end() ) {
            return;
        }
        if( ui_state.state.options_old.find( opt_name ) != ui_state.state.options_old.end() ) {
            ui_state.state.options_old[opt_name] = ui_state.state.options[opt_name];
        }
        if( ui_state.state.woptions_old.find( opt_name ) != ui_state.state.woptions_old.end() ) {
            ui_state.state.woptions_old[opt_name] = ui_state.state.options[opt_name];
        }
    };
    sync_term_opt( "TERMINAL_X" );
    sync_term_opt( "TERMINAL_Y" );

    ui_state.iMinScreenWidth = std::max( FULL_SCREEN_WIDTH, TERMX / 2 );
    const int iOffsetX = TERMX > FULL_SCREEN_WIDTH ? ( TERMX - ui_state.iMinScreenWidth ) / 2 : 0;
    ui_state.iContentHeight = TERMY - 3 - ui_state.iTooltipHeight - ui_state.iWorldOffset;

    ui_state.w_options_border = catacurses::newwin( TERMY, ui_state.iMinScreenWidth,
                                point( iOffsetX, 0 ) );
    ui_state.w_options_tooltip = catacurses::newwin( ui_state.iTooltipHeight,
                                 ui_state.iMinScreenWidth - 2,
                                 point( 1 + iOffsetX, 1 + ui_state.iWorldOffset ) );
    ui_state.w_options_header = catacurses::newwin( 1, ui_state.iMinScreenWidth - 2,
                                point( 1 + iOffsetX, 1 + ui_state.iTooltipHeight + ui_state.iWorldOffset ) );
    ui_state.w_options = catacurses::newwin( ui_state.iContentHeight, ui_state.iMinScreenWidth - 2,
                         point( 1 + iOffsetX, ui_state.iTooltipHeight + 2 + ui_state.iWorldOffset ) );
    ui.position_from_window( ui_state.w_options_border );
}

void draw_options_frame( options_loop_ui &u )
{
    werase( u.w_options_header );
    werase( u.w_options_border );
    werase( u.w_options_tooltip );
    werase( u.w_options );
    u.opt_line_map.clear();
    u.opt_tab_map.clear();

    if( u.state.world_options_only ) {
        if( u.state.with_tabs ) {
            u.worldgen_tab_map = worldfactory_ui::draw_worldgen_tabs( u.w_options_border, u.sel_worldgen_tab );
        } else {
            draw_border( u.w_options_border );
        }
    }
    draw_borders_external( u.w_options_border, u.iTooltipHeight + 1 + u.iWorldOffset,
                           u.vert_lines, u.state.world_options_only );
    draw_borders_internal( u.w_options_header, u.vert_lines );

    const options_manager::options_container &cOPTIONS = active_page_options( u.state, u.iCurrentPage );
    const std::vector<ui_page_item> &page_items = u.state.pages[u.iCurrentPage].items;

    std::vector<int> visible_items;
    visible_items.reserve( page_items.size() );
    int curr_line_visible = 0;
    for( int i = 0; i < static_cast<int>( page_items.size() ); i++ ) {
        if( is_ui_item_visible( u.state, page_items[i] ) ) {
            if( i == u.iCurrentLine ) {
                curr_line_visible = static_cast<int>( visible_items.size() );
            }
            visible_items.push_back( i );
        }
    }

    wattron( u.w_options, BORDER_COLOR );
    for( const int &x : u.vert_lines ) {
        mvwvline( u.w_options, point( x, 0 ), LINE_XOXO, u.iContentHeight );
    }
    wattroff( u.w_options, BORDER_COLOR );

    if( u.recalc_startpos ) {
        calcStartPos( u.iStartPos, curr_line_visible, u.iContentHeight,
                      static_cast<int>( visible_items.size() ) );
    }

    constexpr size_t name_col = 5;
    constexpr size_t value_col = 62;
    constexpr size_t name_width = value_col - name_col - 2 - 3;
    const size_t value_width = getmaxx( u.w_options ) - value_col;
    const int max_draw = std::min( u.iContentHeight, static_cast<int>( visible_items.size() ) );
    for( int i = u.iStartPos; i < u.iStartPos + max_draw; i++ ) {
        const int line_pos = i - u.iStartPos;
        mvwprintz( u.w_options, point( 1, line_pos ), c_white, "%d", visible_items[i] + 1 );
        const bool is_selected = visible_items[i] == u.iCurrentLine;
        if( is_selected ) {
            mvwprintz( u.w_options, point( name_col, line_pos ), c_yellow, ">>" );
        }
        const auto name_value = fmt_ui_name_value( u.state, cOPTIONS, page_items[visible_items[i]],
                                is_selected );
        mvwprintz( u.w_options, point( name_col + 3, line_pos ), name_value.first.col,
                   utf8_truncate( name_value.first.s, name_width ) );
        trim_and_print( u.w_options, point( value_col, line_pos ), value_width,
                        name_value.second.col, name_value.second.s );
        u.opt_line_map.emplace( visible_items[i], inclusive_rectangle<point>(
                                    point( name_col, line_pos ), point( value_col + value_width - 1, line_pos ) ) );
    }

    scrollbar()
    .offset_x( 0 )
    .offset_y( u.iTooltipHeight + 2 + u.iWorldOffset )
    .content_size( static_cast<int>( visible_items.size() ) )
    .viewport_pos( u.iStartPos )
    .viewport_size( u.iContentHeight )
    .apply( u.w_options_border );
    wnoutrefresh( u.w_options_border );

    if( !u.state.world_options_only ) {
        int tab_x = 0;
        mvwprintz( u.w_options_header, point( 7, 0 ), c_white, "" );
        for( int i = 0; i < static_cast<int>( u.state.pages.size() ); i++ ) {
            wprintz( u.w_options_header, c_white, "[" );
            const std::string label = u.state.ingame && i == u.state.world_opt_page
                                      ? _( "Current world" ) : u.state.pages[i].name;
            wprintz( u.w_options_header, u.iCurrentPage == i ? hilite( c_light_green ) : c_light_green,
                     "%s", label );
            wprintz( u.w_options_header, c_white, "]" );
            wputch( u.w_options_header, BORDER_COLOR, LINE_OXOX );
            tab_x++;
            const int tab_w = utf8_width( u.state.pages[i].name, true );
            u.opt_tab_map.emplace( i, inclusive_rectangle<point>(
                                       point( 7 + tab_x, 0 ), point( 6 + tab_x + tab_w, 0 ) ) );
            tab_x += tab_w + 2;
        }
    }
    wnoutrefresh( u.w_options_header );

    const std::string tooltip = format_ui_item_tooltip( page_items[u.iCurrentLine], cOPTIONS );
    fold_and_print( u.w_options_tooltip, point::zero, u.iMinScreenWidth - 2, c_white, tooltip );
    if( u.state.ingame && u.iCurrentPage == u.state.world_opt_page ) {
        mvwprintz( u.w_options_tooltip, point( 3, 5 ), c_light_red, "%s", _( "Note: " ) );
        wprintz( u.w_options_tooltip, c_white, "%s",
                 _( "Some of these options may produce unexpected results if changed." ) );
    }
    wnoutrefresh( u.w_options_tooltip );
    wnoutrefresh( u.w_options );
}

#if defined(__ANDROID__)
ccb::legacy_frontends::options_split::options_snapshot make_android_options_snapshot(
    options_loop_ui &u )
{
    using ccb::legacy_frontends::options_split::option_row_snapshot;
    using ccb::legacy_frontends::options_split::options_snapshot;
    options_snapshot snapshot;
    snapshot.title = u.state.world_options_only ? _( "World options" ) : _( "Options" );
    snapshot.world_options_only = u.state.world_options_only;
    snapshot.with_tabs = u.state.with_tabs;
    snapshot.selected_tab = u.iCurrentPage;
    snapshot.has_hud_editor = !u.state.world_options_only;
    if( !u.state.world_options_only ) {
        snapshot.tabs.reserve( u.state.pages.size() );
        for( size_t index = 0; index < u.state.pages.size(); ++index ) {
            snapshot.tabs.emplace_back(
                u.state.ingame && static_cast<int>( index ) == u.state.world_opt_page
                ? _( "Current world" ) : u.state.pages[index].name );
        }
    }

    const options_manager::options_container &current_options =
        active_page_options( u.state, u.iCurrentPage );
    const std::vector<ui_page_item> &items = u.state.pages[u.iCurrentPage].items;
    snapshot.rows.reserve( items.size() );
    for( size_t index = 0; index < items.size(); ++index ) {
        const ui_page_item &item = items[index];
        if( item.kind == ui_item_kind::blank_line ) {
            continue;
        }
        option_row_snapshot row;
        row.source_index = static_cast<int>( index );
        row.tooltip = format_ui_item_tooltip( item, current_options );
        if( item.kind == ui_item_kind::group_header ) {
            row.group = true;
            row.expanded = u.state.groups_state[item.data];
            row.name = item.group_name;
            snapshot.rows.push_back( std::move( row ) );
            continue;
        }
        if( !u.state.groups_state[item.group] || !u.state.show_option( item.data ) ) {
            continue;
        }
        const options_manager::cOpt &option = current_options.find( item.data )->second;
        row.name = option.getMenuText();
        row.value = option.getValueName();
        row.enabled = !option.hasPrerequisite() || option.checkPrerequisite();
        snapshot.rows.push_back( std::move( row ) );
    }
    return snapshot;
}

bool consume_android_options_action(
    ccb::legacy_frontends::options_split::options_imgui_page &options_ui, options_loop_ui &u,
    std::string &action, std::optional<int> &imgui_row_target )
{
    using ccb::legacy_frontends::options_split::options_action;
    using ccb::legacy_frontends::options_split::options_action_type;
    const std::optional<options_action> ui_action = options_ui.take_action();
    if( !ui_action ) {
        return false;
    }
    switch( ui_action->type ) {
        case options_action_type::select_tab:
            u.iCurrentPage = clamp( ui_action->index, 0, static_cast<int>( u.state.pages.size() ) - 1 );
            u.iCurrentLine = 0;
            u.iStartPos = 0;
            u.recalc_startpos = true;
            sfx::play_variant_sound( "menu_move", "default", 100 );
            return true;
        case options_action_type::activate_row:
            imgui_row_target = ui_action->index;
            action = "CONFIRM";
            return false;
        case options_action_type::previous_value:
            imgui_row_target = ui_action->index;
            action = "LEFT";
            return false;
        case options_action_type::next_value:
            imgui_row_target = ui_action->index;
            action = "RIGHT";
            return false;
        case options_action_type::previous_tab:
            action = "PREV_TAB";
            return false;
        case options_action_type::next_tab:
            action = "NEXT_TAB";
            return false;
        case options_action_type::open_hud_editor:
            android_native_ui::show_android_hud_manager();
            return true;
        case options_action_type::close:
            action = "QUIT";
            return false;
    }
    return false;
}
#endif

std::optional<std::string> handle_options_mouse(
    options_loop_ui &u, const input_context &ctxt, const std::vector<ui_page_item> &page_items,
    std::string &action )
{
    bool found_opt = false;
    u.sel_worldgen_tab = 1;
    std::optional<point> coord = ctxt.get_coordinates_text( u.w_options_border );
    if( u.state.world_options_only && u.state.with_tabs && coord.has_value() ) {
        found_opt = run_for_point_in<size_t, point>( u.worldgen_tab_map, *coord,
        [&u]( const std::pair<size_t, inclusive_rectangle<point>> &p ) {
            u.sel_worldgen_tab = p.first;
        } ) > 0;
        if( found_opt && action == "SELECT" && u.sel_worldgen_tab != 1 ) {
            return u.sel_worldgen_tab == 0 ? std::string( "PREV_TAB" ) : std::string( "NEXT_TAB" );
        }
    }
    coord = ctxt.get_coordinates_text( u.w_options_header );
    if( !found_opt && coord.has_value() ) {
        bool new_val = false;
        const int psize = u.state.pages.size();
        found_opt = run_for_point_in<int, point>( u.opt_tab_map, *coord,
        [&u, &new_val, &psize]( const std::pair<int, inclusive_rectangle<point>> &p ) {
            if( p.first != u.iCurrentPage ) {
                new_val = true;
                u.iCurrentPage = clamp<int>( p.first, 0, psize - 1 );
            }
        } ) > 0;
        if( new_val ) {
            u.iCurrentLine = 0;
            u.iStartPos = 0;
            u.recalc_startpos = true;
            sfx::play_variant_sound( "menu_move", "default", 100 );
        }
    }
    coord = ctxt.get_coordinates_text( u.w_options );
    if( !found_opt && coord.has_value() ) {
        const int psize = page_items.size();
        found_opt = run_for_point_in<int, point>( u.opt_line_map, *coord,
        [&u, &psize]( const std::pair<int, inclusive_rectangle<point>> &p ) {
            u.iCurrentLine = clamp<int>( p.first, 0, psize - 1 );
        } ) > 0;
        if( found_opt && action == "SELECT" ) {
            action = "CONFIRM";
        }
    }
    return std::nullopt;
}

void apply_selected_option( options_manager::cOpt &current_opt, const std::string &action,
                            bool has_android_imgui_ui )
{
#if defined(LOCALIZE)
    if( current_opt.getName() == "USE_LANG" ) {
        current_opt.setValue( select_language( get_options() ) );
        return;
    }
#endif
    if( current_opt.hasPrerequisite() && !current_opt.checkPrerequisite() ) {
        popup( _( "Prerequisite for this option not met!\n(%s)" ),
               get_options().get_option( current_opt.getPrerequisite() ).getMenuText() );
        return;
    }
#if defined(__ANDROID__)
    if( has_android_imgui_ui && current_opt.getType() == "string_input" ) {
        if( const auto value = android_native_ui::text_input(
                                   current_opt.getMenuText(), current_opt.getValue(),
                                   current_opt.getMaxLength() ) ) {
            current_opt.setValue( *value );
        }
        return;
    }
#else
    ( void )has_android_imgui_ui;
#endif
    if( action == "LEFT" ) {
        current_opt.setPrev();
    } else if( action == "RIGHT" ) {
        current_opt.setNext();
    } else if( action == "CONFIRM" ) {
        if( current_opt.getType() == "bool" || current_opt.getType() == "string_select" ||
            current_opt.getType() == "string_input" || current_opt.getType() == "int_map" ) {
            current_opt.setNext();
        } else if( current_opt.getType() == "int" ) {
            number_input_popup<int> popup( 0, current_opt.value_as<int>() );
            popup.set_label( current_opt.getMenuText() );
            current_opt.setValue( popup.query() );
        } else {
            number_input_popup<float> popup( 0, current_opt.value_as<float>() );
            popup.set_label( current_opt.getMenuText() );
            current_opt.setValue( popup.query() );
        }
    }
}

void handle_options_action( options_loop_ui &u, const std::string &action,
                            const std::vector<ui_page_item> &page_items,
                            bool has_android_imgui_ui )
{
    const int recmax = static_cast<int>( page_items.size() );
    const int scroll_rate = recmax > 20 ? 10 : 3;

    if( action == "DOWN" || action == "SCROLL_DOWN" ) {
        do {
            u.iCurrentLine = ( u.iCurrentLine + 1 ) >= recmax ? 0 : u.iCurrentLine + 1;
        } while( !is_ui_item_selectable( u.state, page_items[u.iCurrentLine] ) );
        u.recalc_startpos = true;
    } else if( action == "UP" || action == "SCROLL_UP" ) {
        do {
            u.iCurrentLine = u.iCurrentLine <= 0 ? static_cast<int>( page_items.size() ) - 1 : u.iCurrentLine -
                             1;
        } while( !is_ui_item_selectable( u.state, page_items[u.iCurrentLine] ) );
        u.recalc_startpos = true;
    } else if( action == "PAGE_DOWN" ) {
        if( u.iCurrentLine == recmax - 1 ) {
            u.iCurrentLine = 0;
        } else if( u.iCurrentLine + scroll_rate >= recmax ) {
            u.iCurrentLine = recmax - 1;
        } else {
            u.iCurrentLine += scroll_rate;
            while( u.iCurrentLine < recmax && !is_ui_item_selectable( u.state, page_items[u.iCurrentLine] ) ) {
                u.iCurrentLine++;
            }
        }
        u.recalc_startpos = true;
    } else if( action == "PAGE_UP" ) {
        if( u.iCurrentLine == 0 ) {
            u.iCurrentLine = recmax - 1;
        } else if( u.iCurrentLine <= scroll_rate ) {
            u.iCurrentLine = 0;
        } else {
            u.iCurrentLine -= scroll_rate;
            while( u.iCurrentLine > 0 && !is_ui_item_selectable( u.state, page_items[u.iCurrentLine] ) ) {
                u.iCurrentLine--;
            }
        }
        u.recalc_startpos = true;
    } else if( action == "NEXT_TAB" ) {
        u.iCurrentLine = 0;
        u.iStartPos = 0;
        u.recalc_startpos = true;
        u.iCurrentPage = ( u.iCurrentPage + 1 ) >= static_cast<int>( u.state.pages.size() ) ? 0 :
                         u.iCurrentPage + 1;
        sfx::play_variant_sound( "menu_move", "default", 100 );
    } else if( action == "PREV_TAB" ) {
        u.iCurrentLine = 0;
        u.iStartPos = 0;
        u.recalc_startpos = true;
        u.iCurrentPage = u.iCurrentPage <= 0 ? static_cast<int>( u.state.pages.size() ) - 1 : u.iCurrentPage
                         - 1;
        sfx::play_variant_sound( "menu_move", "default", 100 );
    } else if( action == "RIGHT" || action == "LEFT" || action == "CONFIRM" ) {
        const ui_page_item &curr_item = page_items[u.iCurrentLine];
        if( curr_item.kind == ui_item_kind::option ) {
            if( is_ui_item_selectable( u.state, curr_item ) ) {
                options_manager::options_container &cOPTIONS = active_page_options( u.state, u.iCurrentPage );
                apply_selected_option( cOPTIONS[curr_item.data], action, has_android_imgui_ui );
            }
        } else if( curr_item.kind == ui_item_kind::group_header ) {
            bool &grp_state = u.state.groups_state[curr_item.data];
            grp_state = !grp_state;
            u.recalc_startpos = true;
        }
    }
}

std::optional<std::string> run_options_ui_loop( options_show_state &state )
{
    input_context ctxt( "OPTIONS" );
    ctxt.register_cardinal();
    ctxt.register_action( "PAGE_UP", to_translation( "Fast scroll up" ) );
    ctxt.register_action( "PAGE_DOWN", to_translation( "Fast scroll down" ) );
    ctxt.register_action( "QUIT" );
    if( state.with_tabs || !state.world_options_only ) {
        ctxt.register_action( "NEXT_TAB" );
        ctxt.register_action( "PREV_TAB" );
    }
    ctxt.register_action( "CONFIRM" );
    ctxt.register_action( "HELP_KEYBINDINGS" );
    ctxt.register_action( "SELECT" );
    ctxt.register_action( "MOUSE_MOVE" );
    ctxt.register_action( "SCROLL_UP" );
    ctxt.register_action( "SCROLL_DOWN" );

    options_loop_ui u( state );
    ui_adaptor ui;
    ui.on_screen_resize( [&u]( ui_adaptor & adaptor ) {
        init_options_windows( u, adaptor );
    } );
    init_options_windows( u, ui );
    ui.on_redraw( [&u]( const ui_adaptor & ) {
        draw_options_frame( u );
    } );

#if defined(__ANDROID__)
    std::unique_ptr<ccb::legacy_frontends::options_split::options_imgui_page> options_ui;
    if( android_ui_mode::is_new_ui_build() ) {
        options_ui = std::make_unique<ccb::legacy_frontends::options_split::options_imgui_page>();
    }
#endif

    while( true ) {
#if defined(__ANDROID__)
        if( options_ui ) {
            options_ui->set_snapshot( make_android_options_snapshot( u ) );
        }
#endif
        ui_manager::redraw();
        u.recalc_startpos = false;
        std::string action;
        std::optional<int> imgui_row_target;
        bool has_android_imgui_ui = false;
#if defined(__ANDROID__)
        if( options_ui ) {
            has_android_imgui_ui = true;
            if( consume_android_options_action( *options_ui, u, action, imgui_row_target ) ) {
                continue;
            }
        }
#endif
        if( action.empty() ) {
            action = ctxt.handle_input();
        }
        const std::vector<ui_page_item> &page_items = state.pages[u.iCurrentPage].items;
        if( imgui_row_target ) {
            u.iCurrentLine = clamp( *imgui_row_target, 0, static_cast<int>( page_items.size() ) - 1 );
        }
        if( state.world_options_only &&
            ( action == "NEXT_TAB" || action == "PREV_TAB" || action == "QUIT" ) ) {
            return action;
        }
        if( action == "MOUSE_MOVE" || action == "SELECT" ) {
            if( const auto early = handle_options_mouse( u, ctxt, page_items, action ) ) {
                return early;
            }
        }
        if( action == "QUIT" ) {
            break;
        }
        handle_options_action( u, action, page_items, has_android_imgui_ui );
    }
    return std::nullopt;
}
} // namespace

std::string options_manager::show( bool ingame, const bool world_options_only, bool with_tabs )
{
    ccb::legacy_frontends::flush_deferred_options_save( true );
    const int iWorldOptPage = std::find_if( pages_.begin(), pages_.end(), [&]( const Page & p ) {
        return p.id_ == "world_default";
    } ) - pages_.begin();

    options_container &OPTIONS = options;
    options_container &ACTIVE_WORLD_OPTIONS = world_options.has_value() ? *world_options.value() :
            OPTIONS;
    options_container OPTIONS_OLD = OPTIONS;
    options_container WOPTIONS_OLD = ACTIVE_WORLD_OPTIONS;
    if( world_generator->current_world == nullptr ) {
        ingame = false;
    }

    const auto show_option = [ingame, world_options_only, with_tabs]( const std::string & name ) {
        // The basic creation screen has its own selector; an existing world cannot change modes.
        return !( name == "WORLD_MAP_GENERATION" &&
                  ( ingame || ( world_options_only && !with_tabs ) ) ) &&
               get_options().get_option( name ).is_visible();
    };

    std::unordered_map<std::string, bool> groups_state;
    groups_state.emplace( "", true );
    for( const Group &g : groups_ ) {
        groups_state.emplace( g.id_, false );
    }

    std::vector<ui_options_page> ui_pages;
    ui_pages.reserve( pages_.size() );
    for( const Page &p : pages_ ) {
        ui_options_page upage{ p.id_, p.name_.translated(), {} };
        upage.items.reserve( p.items_.size() );
        for( const PageItem &it : p.items_ ) {
            ui_page_item uitem;
            uitem.data = it.data;
            uitem.group = it.group;
            if( it.type == ItemType::BlankLine ) {
                uitem.kind = ui_item_kind::blank_line;
            } else if( it.type == ItemType::GroupHeader ) {
                uitem.kind = ui_item_kind::group_header;
                const Group &grp = find_group( it.group );
                uitem.group_name = grp.name_.translated();
                uitem.group_tooltip = grp.tooltip_.translated();
            } else if( it.type == ItemType::Option ) {
                uitem.kind = ui_item_kind::option;
            } else {
                cata_fatal( "invalid ItemType" );
            }
            upage.items.push_back( std::move( uitem ) );
        }
        ui_pages.push_back( std::move( upage ) );
    }

    ccb::legacy_frontends::options_split::options_show_state state{
        *this, std::move( ui_pages ), OPTIONS, ACTIVE_WORLD_OPTIONS,
        std::move( OPTIONS_OLD ), std::move( WOPTIONS_OLD ), std::move( groups_state ),
        show_option, ingame, world_options_only, with_tabs, iWorldOptPage
    };
    if( const std::optional<std::string> early_ret = run_options_ui_loop( state ) ) {
        return *early_ret;
    }
    ccb::legacy_frontends::options_split::finalize_options_changes( state );
    return "";
}
