#include "legacy_frontends/worldfactory_ui.h"
#include "legacy_frontends/menus/worldfactory_split_internal.h"
#include "legacy_frontends/menus/worldfactory_split_mods_imgui.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <iterator>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "core/android_ui_mode.h"
#include "domains/game/worldfactory.h"
#include "domains/map/cuboid_rectangle.h"
#include "domains/map/point.h"
#include "domains/systems/cata_utility.h"
#include "domains/systems/catacharset.h"
#include "domains/systems/color.h"
#include "domains/systems/mod_manager.h"
#include "domains/systems/string_formatter.h"
#include "domains/systems/translations.h"
#include "domains/systems/type_id.h"
#include "legacy_frontends/curses/cursesdef.h"
#include "legacy_frontends/input/input.h"
#include "legacy_frontends/input/input_context.h"
#include "legacy_frontends/imgui/adaptive_imgui_dialog.h"
#include "legacy_frontends/menus/input_popup.h"
#include "legacy_frontends/menus/popup.h"
#include "legacy_frontends/menus/string_input_popup.h"
#include "legacy_frontends/menus/ui_manager.h"
#include "legacy_frontends/menus/uilist.h"
#include "legacy_frontends/output.h"
#include "legacy_frontends/output_ui.h"

namespace
{

using namespace ccb::legacy_frontends::menus::worldfactory_detail;

struct mod_tab {
    std::string id;
    std::vector<mod_id> mods;
    std::vector<mod_id> mods_unfiltered;
};

struct modselection_state {
    modselection_state(
        worldfactory &wf_, const catacurses::window &win_,
        std::vector<mod_id> &active_mod_order_, bool with_tabs_,
        input_context &ctxt_, ui_adaptor &ui_ )
        : wf( wf_ ),
          win( win_ ),
          active_mod_order( active_mod_order_ ),
          with_tabs( with_tabs_ ),
          ctxt( ctxt_ ),
          ui( ui_ ) {}

    worldfactory &wf;
    const catacurses::window &win;
    std::vector<mod_id> &active_mod_order;
    bool with_tabs = false;
    input_context &ctxt;
    ui_adaptor &ui;

    point filter_pos = point::zero;
    int filter_view_len = 0;
    std::string current_filter = "init me!";
    std::unique_ptr<string_input_popup> fpopup;
    bool recalc_start = false;

    catacurses::window w_header1;
    catacurses::window w_header2;
    catacurses::window w_shift;
    catacurses::window w_list;
    catacurses::window w_active;
    catacurses::window w_description;
    std::vector<catacurses::window> header_windows;
    std::vector<std::string> headers;

    size_t active_header = 0;
    std::array<int, 2> startsel = { 0, 0 };
    std::array<size_t, 2> cursel = { 0, 0 };
    size_t current_tab_idx = 0;
    size_t sel_top_tab = 0;
    std::map<int, inclusive_rectangle<point>> inact_mod_map;
    std::map<int, inclusive_rectangle<point>> act_mod_map;
    std::map<int, inclusive_rectangle<point>> mod_tab_map;
    std::map<size_t, inclusive_rectangle<point>> top_tab_map;
    std::vector<mod_tab> all_tabs;
};

const MOD_INFORMATION *get_selected_mod_info( const modselection_state &s )
{
    const std::vector<mod_id> &current_tab_mods = s.all_tabs[s.current_tab_idx].mods;
    if( current_tab_mods.empty() ) {
        return nullptr;
    }
    if( s.active_header == 0 ) {
        return s.wf.get_mod_manager().find_mod( current_tab_mods[s.cursel[0]] );
    }
    if( !s.active_mod_order.empty() ) {
        return s.wf.get_mod_manager().find_mod( s.active_mod_order[s.cursel[1]] );
    }
    return nullptr;
}

void build_mod_tabs_list( worldfactory &wf, std::vector<mod_tab> &all_tabs )
{
    for( const std::pair<std::string, translation> &tab : get_mod_list_tabs() ) {
        all_tabs.push_back( { tab.first, {}, {} } );
    }
    const std::map<std::string, std::string> &cat_tab_map = get_mod_list_cat_tab();
    for( const mod_id &mod : wf.get_mod_manager().get_usable_mods() ) {
        const MOD_INFORMATION *const mod_info = wf.get_mod_manager().find_mod( mod );
        if( mod_info == nullptr ) {
            continue;
        }
        const std::string &cat_id = get_mod_list_categories()[mod_info->category.first].first;
        const auto iter = cat_tab_map.find( cat_id );
        const std::string &dest_tab = ( iter != cat_tab_map.end() ) ? iter->second :
                                      std::string( "tab_default" );
        for( mod_tab &tab : all_tabs ) {
            if( tab.id == dest_tab ) {
                tab.mods_unfiltered.push_back( mod );
                break;
            }
        }
    }
}

void apply_mod_filter( modselection_state &s, const std::string &filter_str )
{
    if( filter_str == s.current_filter ) {
        return;
    }
    const MOD_INFORMATION *selected_mod = ( s.active_header == 0 ) ?
                                          get_selected_mod_info( s ) : nullptr;
    for( mod_tab &tab : s.all_tabs ) {
        if( filter_str.empty() ) {
            tab.mods = tab.mods_unfiltered;
        } else {
            tab.mods.clear();
            for( const mod_id &mod : tab.mods_unfiltered ) {
                const MOD_INFORMATION *const mod_info = s.wf.get_mod_manager().find_mod( mod );
                if( mod_info != nullptr && lcmatch( mod_info->name(), filter_str ) ) {
                    tab.mods.push_back( mod );
                }
            }
        }
    }
    s.startsel[0] = 0;
    s.cursel[0] = 0;
    const std::vector<mod_id> &curr_tab = s.all_tabs[s.current_tab_idx].mods;
    for( size_t i = 0; i < curr_tab.size(); i++ ) {
        if( s.wf.get_mod_manager().find_mod( curr_tab[i] ) == selected_mod ) {
            s.cursel[0] = i;
            break;
        }
    }
    s.current_filter = filter_str;
}

void redraw_modselection_screen( modselection_state &s )
{
    s.mod_tab_map.clear();
    if( s.with_tabs ) {
        s.top_tab_map = worldfactory_ui::draw_worldgen_tabs( s.win, s.sel_top_tab );
    } else {
        werase( s.win );
        draw_border_below_tabs( s.win );
        wattron( s.win, c_light_gray );
        mvwaddch( s.win, point( 0, 2 ), LINE_OXXO );
        mvwhline( s.win, point( 1, 2 ), LINE_OXOX, getmaxx( s.win ) - 2 );
        mvwaddch( s.win, point( getmaxx( s.win ) - 1, 2 ), LINE_OOXX );
        wattroff( s.win, c_light_gray );
    }
    worldfactory_ui::draw_modselection_borders( s.win, s.ctxt );

    for( size_t i = 0; i < s.headers.size(); ++i ) {
        werase( s.header_windows[i] );
        const int header_x = ( getmaxx( s.header_windows[i] ) - utf8_width( s.headers[i] ) ) / 2;
        mvwprintz( s.header_windows[i], point( header_x, 0 ), c_cyan, s.headers[i] );
        if( s.active_header == i ) {
            mvwputch( s.header_windows[i], point( header_x - 3, 0 ), c_red, '<' );
            mvwputch( s.header_windows[i],
                      point( header_x + utf8_width( s.headers[i] ) + 2, 0 ), c_red, '>' );
        }
        wnoutrefresh( s.header_windows[i] );
    }

    werase( s.w_description );
    if( const MOD_INFORMATION *selmod = get_selected_mod_info( s ) ) {
        // NOLINTNEXTLINE(cata-use-named-point-constants)
        const int num_lines = fold_and_print( s.w_description, point( 1, 0 ),
                                              getmaxx( s.w_description ) - 1, c_white,
                                              make_mod_ui( s.wf ).get_information( selmod ) );
        const int window_height = catacurses::getmaxy( s.w_description );
        const int window_width = catacurses::getmaxx( s.w_description );
        if( num_lines > window_height ) {
            const std::string message = string_format( _( "…%s = View full description " ),
                                        s.ctxt.get_desc( "VIEW_MOD_DESCRIPTION" ) );
            nc_color color = c_green;
            print_colored_text( s.w_description,
                                point( window_width - utf8_width( message ), window_height - 1 ),
                                color, color, message );
        }
    }

    int xpos = 0;
    wmove( s.win, point( 2, 4 ) );
    for( size_t i = 0; i < get_mod_list_tabs().size(); i++ ) {
        wprintz( s.win, c_white, "[" );
        wprintz( s.win, ( s.current_tab_idx == i ) ? hilite( c_light_green ) : c_light_green,
                 "%s", get_mod_list_tabs()[i].second );
        wprintz( s.win, c_white, "]" );
        wputch( s.win, BORDER_COLOR, LINE_OXOX );
        const point tabpos( 2 + ++xpos, 4 );
        const int tabwidth = utf8_width( get_mod_list_tabs()[i].second.translated(), true );
        s.mod_tab_map.emplace( static_cast<int>( i ),
                               inclusive_rectangle<point>( tabpos, tabpos + point( tabwidth, 0 ) ) );
        xpos += tabwidth + 2;
    }

    if( s.fpopup ) {
        mvwprintz( s.win, s.filter_pos, c_cyan, "< " );
        mvwprintz( s.win, s.filter_pos + point( s.filter_view_len + 2, 0 ), c_cyan, " >" );
        s.fpopup->query_string( false, true );
    } else {
        mvwprintz( s.win, s.filter_pos, c_light_gray, "< " );
        const char *help = s.current_filter.empty() ? _( "[%s] Filter" ) : _( "[%s] Filter: " );
        wprintz( s.win, c_light_gray, help, s.ctxt.get_desc( "FILTER" ) );
        wprintz( s.win, c_white, s.current_filter );
        wprintz( s.win, c_light_gray, " >" );
    }

    wnoutrefresh( s.w_description );
    wnoutrefresh( s.win );

    const mod_tab &current_tab = s.all_tabs[s.current_tab_idx];
    const char *msg = current_tab.mods_unfiltered.empty() ?
                      _( "--NO AVAILABLE MODS--" ) : _( "--NO RESULTS FOUND--" );
    s.inact_mod_map = worldfactory_ui::draw_mod_list(
                          s.wf, s.w_list, s.startsel[0], s.cursel[0], current_tab.mods,
                          s.active_header == 0, msg, catacurses::window(), s.recalc_start, s.active_mod_order );
    s.act_mod_map = worldfactory_ui::draw_mod_list(
                        s.wf, s.w_active, s.startsel[1], s.cursel[1], s.active_mod_order,
                        s.active_header == 1, _( "--NO ACTIVE MODS--" ), s.w_shift, s.recalc_start );
}

bool handle_modselection_list_mouse( modselection_state &s, const catacurses::window &wnd,
                                     const std::map<int, inclusive_rectangle<point>> &btn_map,
                                     const size_t header_idx, std::string &action )
{
    const std::optional<point> coord = s.ctxt.get_coordinates_text( wnd );
    if( !coord ) {
        return false;
    }
    const bool found = run_for_point_in<int, point>( btn_map, *coord,
    [&s, header_idx]( const std::pair<int, inclusive_rectangle<point>> &p ) {
        s.cursel[header_idx] = p.first;
    } ) > 0;
    if( found ) {
        s.active_header = header_idx;
        if( action == "SELECT" ) {
            action = "CONFIRM";
        }
    }
    return found;
}

void handle_modselection_mouse( modselection_state &s, std::string &action, int &tab_output )
{
    bool found_opt = false;
    s.sel_top_tab = 0;
    const std::optional<point> coord = s.ctxt.get_coordinates_text( s.win );
    if( coord ) {
        bool new_val = false;
        found_opt = run_for_point_in<int, point>( s.mod_tab_map, *coord,
        [&s, &new_val]( const std::pair<int, inclusive_rectangle<point>> &p ) {
            if( static_cast<int>( s.current_tab_idx ) != p.first ) {
                new_val = true;
                s.current_tab_idx = clamp<int>( p.first, 0, get_mod_list_tabs().size() - 1 );
            }
        } ) > 0;
        if( new_val ) {
            s.active_header = 0;
            s.startsel[0] = 0;
            s.cursel[0] = 0;
            s.recalc_start = true;
        }
    }
    if( !found_opt && coord && s.with_tabs ) {
        found_opt = run_for_point_in<size_t, point>( s.top_tab_map, *coord,
        [&s]( const std::pair<size_t, inclusive_rectangle<point>> &p ) {
            s.sel_top_tab = p.first;
        } ) > 0;
        if( found_opt && action == "SELECT" ) {
            tab_output = s.sel_top_tab;
        }
    }
    if( !found_opt ) {
        found_opt = handle_modselection_list_mouse( s, s.w_list, s.inact_mod_map, 0, action );
    }
    if( !found_opt ) {
        handle_modselection_list_mouse( s, s.w_active, s.act_mod_map, 1, action );
    }
}

void run_modselection_filter_popup( modselection_state &s )
{
    s.fpopup = std::make_unique<string_input_popup>();
    s.fpopup->max_length( 256 );
    // NOLINTNEXTLINE(performance-unnecessary-copy-initialization)
    const std::string old_filter = s.current_filter;
    s.fpopup->text( s.current_filter );
    s.ui.mark_resize();

    for( ;; ) {
        ui_manager::redraw();
        s.fpopup->query_string( false );
        if( s.fpopup->canceled() ) {
            apply_mod_filter( s, old_filter );
            break;
        }
        if( s.fpopup->confirmed() ) {
            break;
        }
        apply_mod_filter( s, s.fpopup->text() );
    }
    s.fpopup.reset();
}

void step_modselection_action( modselection_state &s, const std::string &action,
                               const size_t scroll_rate, const size_t recmax, int &tab_output )
{
    if( navigate_ui_list( action, s.cursel[s.active_header], scroll_rate, recmax, true ) ) {
        s.recalc_start = true;
    } else if( action == "LEFT" || action == "RIGHT" ) {
        s.active_header = inc_clamp_wrap( s.active_header, action == "RIGHT", s.headers.size() );
        s.recalc_start = true;
    } else if( action == "CONFIRM" ) {
        const std::vector<mod_id> &current_tab_mods = s.all_tabs[s.current_tab_idx].mods;
        if( s.active_header == 0 && !current_tab_mods.empty() ) {
            make_mod_ui( s.wf ).try_add( current_tab_mods[s.cursel[0]], s.active_mod_order, true );
        } else if( s.active_header == 1 && !s.active_mod_order.empty() ) {
            make_mod_ui( s.wf ).try_rem( s.cursel[1], s.active_mod_order );
            if( s.active_mod_order.empty() ) {
                s.active_header = 0;
            }
        }
    } else if( action == "MOVE_MOD_DOWN" || action == "MOVE_MOD_UP" ) {
        if( s.active_header == 1 && s.active_mod_order.size() > 1 ) {
            make_mod_ui( s.wf ).try_shift( action == "MOVE_MOD_DOWN" ? '+' : '-',
                                           s.cursel[1], s.active_mod_order );
        }
        s.recalc_start = true;
    } else if( action == "NEXT_CATEGORY_TAB" && s.active_header == 0 ) {
        if( ++s.current_tab_idx >= get_mod_list_tabs().size() ) {
            s.current_tab_idx = 0;
        }
        s.startsel[0] = 0;
        s.cursel[0] = 0;
        s.recalc_start = true;
    } else if( action == "PREV_CATEGORY_TAB" && s.active_header == 0 ) {
        if( --s.current_tab_idx > get_mod_list_tabs().size() ) {
            s.current_tab_idx = get_mod_list_tabs().size() - 1;
        }
        s.startsel[0] = 0;
        s.cursel[0] = 0;
        s.recalc_start = true;
    } else if( action == "NEXT_TAB" ) {
        tab_output = 1;
    } else if( action == "PREV_TAB" ) {
        tab_output = -1;
    } else if( action == "SAVE_DEFAULT_MODS" ) {
        if( s.wf.get_mod_manager().set_default_mods( s.active_mod_order ) ) {
            popup( _( "Saved list of active mods as default" ) );
            worldfactory_ui::draw_modselection_borders( s.win, s.ctxt );
        }
    } else if( action == "VIEW_MOD_DESCRIPTION" ) {
        if( const MOD_INFORMATION *selmod = get_selected_mod_info( s ) ) {
            popup( "%s", make_mod_ui( s.wf ).get_information( selmod ) );
        }
    } else if( action == "QUIT" ) {
        tab_output = -999;
    } else if( action == "FILTER" ) {
        run_modselection_filter_popup( s );
        s.recalc_start = true;
    }
}

#if defined(__ANDROID__)
std::vector<mod_tab> build_android_mod_tabs( worldfactory &wf )
{
    std::vector<mod_tab> adaptive_tabs;
    for( const std::pair<std::string, translation> &tab : get_mod_list_tabs() ) {
        adaptive_tabs.push_back( { tab.first, {}, {} } );
    }
    const std::map<std::string, std::string> &category_tabs = get_mod_list_cat_tab();
    for( const mod_id &mod : wf.get_mod_manager().get_usable_mods() ) {
        const MOD_INFORMATION *const mod_info = wf.get_mod_manager().find_mod( mod );
        if( mod_info == nullptr ) {
            continue;
        }
        const int category_index = mod_info->category.first;
        if( category_index < 0 ||
            static_cast<size_t>( category_index ) >= get_mod_list_categories().size() ) {
            continue;
        }
        const std::string &category_id = get_mod_list_categories()[category_index].first;
        const auto destination_it = category_tabs.find( category_id );
        const std::string destination = destination_it != category_tabs.end() ?
                                        destination_it->second : "tab_default";
        const auto tab_it = std::find_if( adaptive_tabs.begin(), adaptive_tabs.end(),
        [&]( const mod_tab & tab ) {
            return tab.id == destination;
        } );
        if( tab_it != adaptive_tabs.end() ) {
            tab_it->mods.push_back( mod );
        }
    }
    return adaptive_tabs;
}

void show_android_mod_message( const std::string &title, const std::string &message )
{
    const std::vector<adaptive_imgui_dialog::entry> entries = {
        { _( "OK" ), std::string(), true, false }
    };
    adaptive_imgui_dialog::select( title, entries, message );
}

adaptive_mod_snapshot build_android_mod_snapshot(
    worldfactory &wf, const std::vector<mod_id> &active_mod_order,
    const std::vector<mod_id> &visible_mods, const std::string &filter,
    const int selected_category, const int selected_available,
    const int selected_active, const bool active_pane, const bool with_tabs )
{
    adaptive_mod_snapshot snapshot;
    snapshot.title = _( "World mods" );
    snapshot.filter = filter;
    snapshot.selected_category = selected_category;
    snapshot.selected_available = selected_available;
    snapshot.selected_active = selected_active;
    snapshot.active_pane = active_pane;
    snapshot.with_tabs = with_tabs;
    for( const std::pair<std::string, translation> &tab : get_mod_list_tabs() ) {
        snapshot.categories.push_back( tab.second.translated() );
    }
    for( const mod_id &mod : visible_mods ) {
        const MOD_INFORMATION *const mod_info = wf.get_mod_manager().find_mod( mod );
        snapshot.available.push_back( {
            mod_info ? mod_info->name() : mod.c_str(),
            mod_info ? mod_info->category.second.translated() : _( "Missing mod" ),
            std::find( active_mod_order.begin(), active_mod_order.end(), mod ) !=
            active_mod_order.end(),
            make_mod_ui( wf ).find_mod_conflict( mod, active_mod_order ).has_value(),
            false, false } );
    }
    for( size_t index = 0; index < active_mod_order.size(); ++index ) {
        const mod_id &mod = active_mod_order[index];
        const MOD_INFORMATION *const mod_info = wf.get_mod_manager().find_mod( mod );
        snapshot.active.push_back( {
            mod_info ? mod_info->name() : mod.c_str(),
            mod_info ? mod_info->category.second.translated() : _( "Missing mod" ),
            false, mod_info == nullptr,
            make_mod_ui( wf ).can_shift_up( index, active_mod_order ),
            make_mod_ui( wf ).can_shift_down( index, active_mod_order ) } );
    }
    const MOD_INFORMATION *selected_mod = nullptr;
    if( active_pane && selected_active >= 0 ) {
        selected_mod = wf.get_mod_manager().find_mod( active_mod_order[selected_active] );
    } else if( selected_available >= 0 ) {
        selected_mod = wf.get_mod_manager().find_mod( visible_mods[selected_available] );
    }
    if( selected_mod ) {
        snapshot.description = remove_color_tags( make_mod_ui( wf ).get_information( selected_mod ) );
    }
    return snapshot;
}

void try_add_android_mod( worldfactory &wf, std::vector<mod_id> &active_mod_order,
                          const mod_id selected, int &selected_active, bool &active_pane )
{
    if( const std::optional<mod_id> conflict =
            make_mod_ui( wf ).find_mod_conflict( selected, active_mod_order ) ) {
        const MOD_INFORMATION *const sel_info = wf.get_mod_manager().find_mod( selected );
        const MOD_INFORMATION *const con_info = wf.get_mod_manager().find_mod( *conflict );
        show_android_mod_message(
            _( "Mod conflict" ),
            string_format( _( "Unable to add %s. It conflicts with %s." ),
                           sel_info ? sel_info->name() : selected.c_str(),
                           con_info ? con_info->name() : conflict->c_str() ) );
        return;
    }
    const size_t previous_size = active_mod_order.size();
    make_mod_ui( wf ).try_add( selected, active_mod_order, true );
    const auto active_it = std::find( active_mod_order.begin(),
                                      active_mod_order.end(), selected );
    if( active_it != active_mod_order.end() ) {
        selected_active = static_cast<int>( std::distance( active_mod_order.begin(), active_it ) );
        active_pane = true;
    } else if( active_mod_order.size() == previous_size ) {
        show_android_mod_message(
            _( "Unable to add mod" ),
            _( "This mod or one of its dependencies is unavailable. See the description for details." ) );
    }
}

std::optional<int> handle_android_mod_action(
    worldfactory &wf, std::vector<mod_id> &active_mod_order,
    const adaptive_mod_action &ui_action, const std::vector<mod_id> &visible_mods,
    const bool with_tabs, int &selected_category, int &selected_available,
    int &selected_active, bool &active_pane, std::string &filter )
{
    switch( ui_action.type ) {
        case adaptive_mod_action_type::select_category:
            selected_category = ui_action.index;
            selected_available = -1;
            active_pane = false;
            break;
        case adaptive_mod_action_type::select_available:
            selected_available = ui_action.index;
            active_pane = false;
            break;
        case adaptive_mod_action_type::select_active:
            selected_active = ui_action.index;
            active_pane = true;
            break;
        case adaptive_mod_action_type::add:
            if( selected_available >= 0 &&
                static_cast<size_t>( selected_available ) < visible_mods.size() ) {
                try_add_android_mod( wf, active_mod_order, visible_mods[selected_available],
                                     selected_active, active_pane );
            }
            break;
        case adaptive_mod_action_type::remove:
            if( selected_active >= 0 ) {
                make_mod_ui( wf ).try_rem( static_cast<size_t>( selected_active ), active_mod_order );
                if( active_mod_order.empty() ) {
                    selected_active = -1;
                    active_pane = false;
                } else {
                    selected_active = std::min( selected_active,
                                                static_cast<int>( active_mod_order.size() ) - 1 );
                }
            }
            break;
        case adaptive_mod_action_type::move_up:
        case adaptive_mod_action_type::move_down:
            if( selected_active >= 0 ) {
                size_t selection = static_cast<size_t>( selected_active );
                make_mod_ui( wf ).try_shift(
                    ui_action.type == adaptive_mod_action_type::move_up ? '-' : '+',
                    selection, active_mod_order );
                selected_active = static_cast<int>( selection );
                active_pane = true;
            }
            break;
        case adaptive_mod_action_type::filter: {
            string_input_popup_imgui popup( 60, filter );
            popup.set_label( _( "Filter mods" ) );
            popup.set_max_input_length( 256 );
            filter = popup.query();
            selected_available = -1;
            active_pane = false;
            break;
        }
        case adaptive_mod_action_type::save_default:
            if( wf.get_mod_manager().set_default_mods( active_mod_order ) ) {
                show_android_mod_message( _( "Default mods" ),
                                          _( "Saved list of active mods as default." ) );
            }
            break;
        case adaptive_mod_action_type::previous_tab:
            return -1;
        case adaptive_mod_action_type::next_tab:
            return 1;
        case adaptive_mod_action_type::close:
            return with_tabs ? -999 : 0;
    }
    return std::nullopt;
}

int run_android_modselection( worldfactory &wf, std::vector<mod_id> &active_mod_order,
                              const bool with_tabs )
{
    using namespace ccb::legacy_frontends::menus::worldfactory_detail;
    std::vector<mod_tab> adaptive_tabs = build_android_mod_tabs( wf );
    int selected_category = 0;
    int selected_available = -1;
    int selected_active = active_mod_order.empty() ? -1 : 0;
    bool active_pane = false;
    std::string filter;
    adaptive_mod_imgui viewer;
    input_context imgui_ctxt( "MODMANAGER_DIALOG" );
    imgui_ctxt.register_action( "QUIT" );

    while( true ) {
        std::vector<mod_id> visible_mods;
        if( !adaptive_tabs.empty() ) {
            selected_category = clamp( selected_category, 0,
                                       static_cast<int>( adaptive_tabs.size() ) - 1 );
            for( const mod_id &mod : adaptive_tabs[selected_category].mods ) {
                const MOD_INFORMATION *const mod_info = wf.get_mod_manager().find_mod( mod );
                if( filter.empty() || ( mod_info != nullptr && lcmatch( mod_info->name(), filter ) ) ) {
                    visible_mods.push_back( mod );
                }
            }
        }
        selected_available = visible_mods.empty() ? -1 :
                             clamp( selected_available, 0, static_cast<int>( visible_mods.size() ) - 1 );
        selected_active = active_mod_order.empty() ? -1 :
                          clamp( selected_active, 0, static_cast<int>( active_mod_order.size() ) - 1 );

        viewer.set_snapshot( build_android_mod_snapshot(
                                 wf, active_mod_order, visible_mods, filter, selected_category,
                                 selected_available, selected_active, active_pane, with_tabs ) );
        ui_manager::redraw();

        const std::optional<adaptive_mod_action> ui_action = viewer.take_action();
        if( !ui_action ) {
            if( imgui_ctxt.handle_input() == "QUIT" ) {
                return -999;
            }
            continue;
        }
        if( const std::optional<int> result = handle_android_mod_action(
                wf, active_mod_order, *ui_action, visible_mods, with_tabs,
                selected_category, selected_available, selected_active, active_pane, filter ) ) {
            return *result;
        }
    }
}
#endif

} // namespace

int worldfactory_ui::show_worldgen_tab_modselection( worldfactory &wf,
        const catacurses::window &win, WORLD *world, bool with_tabs )
{
    std::vector<mod_id> &active_mod_order = world->active_mod_order;
    {
        std::vector<mod_id> tmp_mod_order;
        tmp_mod_order.swap( active_mod_order );
        for( auto &elem : tmp_mod_order ) {
            make_mod_ui( wf ).try_add( elem, active_mod_order );
        }
    }

#if defined(__ANDROID__)
    if( android_ui_mode::is_new_ui_build() ) {
        return run_android_modselection( wf, active_mod_order, with_tabs );
    }
#endif

    input_context ctxt( "MODMANAGER_DIALOG" );
    ctxt.register_navigate_ui_list();
    ctxt.register_action( "LEFT", to_translation( "Switch to other list" ) );
    ctxt.register_action( "RIGHT", to_translation( "Switch to other list" ) );
    ctxt.register_action( "HELP_KEYBINDINGS" );
    ctxt.register_action( "QUIT" );
    if( with_tabs ) {
        ctxt.register_action( "NEXT_TAB" );
        ctxt.register_action( "PREV_TAB" );
    }
    ctxt.register_action( "NEXT_CATEGORY_TAB" );
    ctxt.register_action( "PREV_CATEGORY_TAB" );
    ctxt.register_action( "CONFIRM", to_translation( "Activate / deactivate mod" ) );
    ctxt.register_action( "MOVE_MOD_UP" );
    ctxt.register_action( "MOVE_MOD_DOWN" );
    ctxt.register_action( "SAVE_DEFAULT_MODS" );
    ctxt.register_action( "VIEW_MOD_DESCRIPTION" );
    ctxt.register_action( "FILTER" );
    ctxt.register_action( "SELECT" );
    ctxt.register_action( "MOUSE_MOVE" );

    ui_adaptor ui;
    modselection_state state{ wf, win, active_mod_order, with_tabs, ctxt, ui };
    state.headers = { _( "Mod List" ), _( "Mod Load Order" ) };

    const auto init_windows = [&]( ui_adaptor & adaptor ) {
        state.recalc_start = true;
        const int iMinScreenWidth = std::max( FULL_SCREEN_WIDTH, TERMX / 2 );
        const int iOffsetX = TERMX > FULL_SCREEN_WIDTH ? ( TERMX - iMinScreenWidth ) / 2 : 0;
        state.w_header1 = catacurses::newwin( 1, iMinScreenWidth / 2 - 5,
                                              point( 1 + iOffsetX, 3 ) );
        state.w_header2 = catacurses::newwin( 1, iMinScreenWidth / 2 - 4,
                                              point( iMinScreenWidth / 2 + 3 + iOffsetX, 3 ) );
        state.w_shift = catacurses::newwin( TERMY - 14, 5,
                                            point( iMinScreenWidth / 2 - 3 + iOffsetX, 3 ) );
        state.w_list = catacurses::newwin( TERMY - 16, iMinScreenWidth / 2 - 4,
                                           point( iOffsetX, 5 ) );
        state.w_active = catacurses::newwin( TERMY - 16, iMinScreenWidth / 2 - 4,
                                             point( iMinScreenWidth / 2 + 2 + iOffsetX, 5 ) );
        state.w_description = catacurses::newwin( 5, iMinScreenWidth - 4,
                              point( 1 + iOffsetX, TERMY - 6 ) );
        state.header_windows = { state.w_header1, state.w_header2 };
        state.filter_pos = point( 2, TERMY - 11 );
        state.filter_view_len = iMinScreenWidth / 2 - 11;
        if( state.fpopup ) {
            const point inner_pos = state.filter_pos + point( 2, 0 );
            state.fpopup->window( win, inner_pos, inner_pos.x + state.filter_view_len );
        }
        adaptor.position_from_window( win );
    };
    init_windows( ui );
    ui.on_screen_resize( init_windows );

    build_mod_tabs_list( wf, state.all_tabs );
    apply_mod_filter( state, "" );
    ui.on_redraw( [&]( const ui_adaptor & ) {
        redraw_modselection_screen( state );
    } );

    int tab_output = 0;
    while( tab_output == 0 ) {
        ui_manager::redraw();
        state.recalc_start = false;
        std::string action = ctxt.handle_input();
        const size_t recmax = state.active_header == 0 ?
                              state.all_tabs[state.current_tab_idx].mods.size() :
                              active_mod_order.size();
        const size_t scroll_rate = recmax > 20 ? 10 : 3;
        if( action == "MOUSE_MOVE" || action == "SELECT" ) {
            handle_modselection_mouse( state, action, tab_output );
        }
        step_modselection_action( state, action, scroll_rate, recmax, tab_output );
        if( active_mod_order.empty() ) {
            state.cursel[1] = 0;
        } else if( state.active_header == 1 ) {
            if( state.cursel[1] > active_mod_order.size() * 10 ) {
                state.cursel[1] = 0;
            } else if( state.cursel[1] >= active_mod_order.size() ) {
                state.cursel[1] = active_mod_order.size() - 1;
            }
        }
    }
    return tab_output;
}
