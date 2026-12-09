#include "domains/game/worldfactory.h"
#include "legacy_frontends/legacy_world_globals.h"
#include "legacy_frontends/worldfactory_ui.h"
#include "legacy_frontends/menus/worldfactory_split_internal.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <functional>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include "core/android_ui_mode.h"
#if defined(__ANDROID__)
    #include "legacy_frontends/imgui/adaptive_imgui_dialog.h"
#endif
#include "domains/map/cuboid_rectangle.h"
#include "domains/map/point.h"
#include "domains/systems/cata_utility.h"
#include "domains/systems/catacharset.h"
#include "domains/systems/color.h"
#include "domains/systems/mod_manager.h"
#include "domains/systems/rng.h"
#include "domains/systems/sounds.h"
#include "domains/systems/string_formatter.h"
#include "domains/systems/text_snippets.h"
#include "domains/systems/translations.h"
#include "legacy_frontends/curses/cursesdef.h"
#include "legacy_frontends/input/input.h"
#include "legacy_frontends/input/input_context.h"
#include "legacy_frontends/menus/input_popup.h"
#include "legacy_frontends/menus/popup.h"
#include "legacy_frontends/menus/string_input_popup.h"
#include "legacy_frontends/menus/ui_manager.h"
#include "legacy_frontends/menus/uilist.h"
#include "legacy_frontends/output.h"
#include "legacy_frontends/output_ui.h"

namespace ccb::legacy_frontends::menus::worldfactory_detail
{

mod_ui make_mod_ui( worldfactory &wf )
{
    return mod_ui( wf.get_mod_manager() );
}

std::optional<std::string> prompt_world_name( const std::string &title,
        const std::string &cur_worldname )
{
    string_input_popup_imgui popup( 50, cur_worldname );
    popup.set_max_input_length( max_worldname_len );
    popup.set_label( title );

    input_context ctxt( "STRING_INPUT" );
    popup.set_description( string_format(
                               _( "Press [<color_c_yellow>%s</color>] to randomize the world name." ),
                               ctxt.get_desc( "PICK_RANDOM_WORLDNAME", 1U ) ) );

    popup.add_callback( callback_input{ "PICK_RANDOM_WORLDNAME" }, [&popup]() {
        popup.set_text( SNIPPET.expand( "<world_name>", legacy_rng_world() ) );
        return true;
    } );
    std::string message = popup.query();
    if( popup.cancelled() && android_ui_mode::is_new_ui_build() ) {
        return std::nullopt;
    }
    return message;
}

std::string get_opt_slider( int width, int current, int max, bool no_color, bool no_selector )
{
    std::string ret;
    std::string opt_on_clr;
    std::string opt_off_clr;
    std::string opt_sel_clr;
    if( !no_color ) {
        opt_on_clr = "<color_light_blue>";
        opt_off_clr = "<color_dark_gray>";
        opt_sel_clr = "<color_white>";
    }
    int cur = static_cast<int>( static_cast<double>( current ) / max * width + 0.5 );
    if( !no_selector ) {
        ret = opt_on_clr;
        for( int i = 0; i < width; i++ ) {
            if( i == cur ) {
                ret += opt_sel_clr + "0" + opt_off_clr;
            } else {
                ret += "-";
            }
        }
    } else {
        ret = opt_off_clr + std::string( width, '-' );
    }
    return !no_color ? ret + "</color>" : ret;
}

} // namespace ccb::legacy_frontends::menus::worldfactory_detail

namespace
{

using ccb::legacy_frontends::menus::worldfactory_detail::prompt_world_name;

struct pick_world_state {
    pick_world_state( worldfactory &wf_, const std::vector<std::string> &world_names_ )
        : wf( wf_ ), world_names( world_names_ ) {}

    worldfactory &wf;
    const std::vector<std::string> &world_names;
    const int iTooltipHeight = 3;
    int iContentHeight = 0;
    int iMinScreenWidth = 0;
    size_t num_pages = 1;
    std::set<int> mapLines{ 3 };
    std::map<int, std::vector<std::string>> world_pages;
    std::map<int, inclusive_rectangle<point>> button_map;
    point world_list_top_left;
    int world_list_width = 0;
    int sel = 0;
    size_t selpage = 0;
    catacurses::window w_worlds_border;
    catacurses::window w_worlds_tooltip;
    catacurses::window w_worlds_header;
    catacurses::window w_worlds;
};

void play_pick_world_move_sound( const bool is_error )
{
    sfx::play_variant_sound( is_error ? "menu_error" : "menu_move", "default", 100 );
}

void init_pick_world_windows( pick_world_state &s, ui_adaptor &ui )
{
    s.iContentHeight = TERMY - 3 - s.iTooltipHeight;
    s.iMinScreenWidth = std::max( FULL_SCREEN_WIDTH, TERMX / 2 );
    const int iOffsetX = TERMX > FULL_SCREEN_WIDTH ? ( TERMX - s.iMinScreenWidth ) / 2 : 0;
    s.num_pages = s.world_names.size() / s.iContentHeight + 1;

    s.world_pages.clear();
    size_t worldnum = 0;
    for( size_t i = 0; i < s.num_pages; ++i ) {
        for( int j = 0; j < s.iContentHeight && worldnum < s.world_names.size(); ++j ) {
            s.world_pages[i].push_back( s.world_names[worldnum++] );
        }
    }

    s.w_worlds_border = catacurses::newwin( TERMY, s.iMinScreenWidth, point( iOffsetX, 0 ) );
    s.w_worlds_tooltip = catacurses::newwin( s.iTooltipHeight, s.iMinScreenWidth - 2,
                         point( 1 + iOffsetX, 1 ) );
    s.w_worlds_header = catacurses::newwin( 1, s.iMinScreenWidth - 2,
                                            point( 1 + iOffsetX, 1 + s.iTooltipHeight ) );
    s.w_worlds = catacurses::newwin( s.iContentHeight, s.iMinScreenWidth - 2,
                                     point( 1 + iOffsetX, s.iTooltipHeight + 2 ) );
    s.world_list_top_left = point( getbegx( s.w_worlds ), getbegy( s.w_worlds ) );
    s.world_list_width = s.iMinScreenWidth - 2;
    ui.position_from_window( s.w_worlds_border );
}

void redraw_pick_world_screen( pick_world_state &s )
{
    s.button_map.clear();
    draw_border( s.w_worlds_border, BORDER_COLOR, _( "World selection" ) );
    wattron( s.w_worlds_border, BORDER_COLOR );
    mvwaddch( s.w_worlds_border, point( 0, 4 ), LINE_XXXO );
    mvwaddch( s.w_worlds_border, point( s.iMinScreenWidth - 1, 4 ), LINE_XOXX );
    for( const int &mapLine : s.mapLines ) {
        mvwaddch( s.w_worlds_border, point( mapLine + 1, TERMY - 1 ), LINE_XXOX );
    }
    wattroff( s.w_worlds_border, BORDER_COLOR );
    wnoutrefresh( s.w_worlds_border );

    wattron( s.w_worlds_header, BORDER_COLOR );
    mvwhline( s.w_worlds_header, point::zero, LINE_OXOX, getmaxx( s.w_worlds_border ) );
    for( const int &mapLine : s.mapLines ) {
        mvwaddch( s.w_worlds_header, point( mapLine, 0 ), LINE_OXXX );
    }
    wattroff( s.w_worlds_header, BORDER_COLOR );

    mvwrectf( s.w_worlds, point::zero, c_black, ' ', getmaxx( s.w_worlds ), s.iContentHeight );
    for( const int &mapLine : s.mapLines ) {
        mvwvline( s.w_worlds, point( mapLine, 1 ), BORDER_COLOR, LINE_XOXO, s.iContentHeight - 2 );
    }
    mvwrectf( s.w_worlds_tooltip, point::zero, c_black, ' ', getmaxx( s.w_worlds ),
              s.iTooltipHeight );

    for( size_t i = 0; i < s.world_pages[s.selpage].size(); ++i ) {
        const bool sel_this = static_cast<int>( i ) == s.sel;
        const inclusive_rectangle<point> btn(
            s.world_list_top_left + point( 4, i ),
            s.world_list_top_left + point( s.world_list_width - 1, i ) );
        s.button_map.emplace( static_cast<int>( i ), btn );
        mvwprintz( s.w_worlds, point( 0, static_cast<int>( i ) ), c_white, "%d", i + 1 );
        wmove( s.w_worlds, point( 4, static_cast<int>( i ) ) );
        const std::string &world_name = s.world_pages[s.selpage][i];
        const size_t saves_num = s.wf.get_world( world_name )->world_saves.size();
        wprintz( s.w_worlds, sel_this ? hilite( c_yellow ) : c_yellow, sel_this ? "» " : "  " );
        const std::string txt = string_format( "%s (%lu)", world_name, saves_num );
        const int remaining = s.world_list_width - ( utf8_width( txt, true ) + 6 );
        wprintz( s.w_worlds, sel_this ? hilite( c_white ) : c_white, txt );
        if( sel_this && remaining > 0 ) {
            wprintz( s.w_worlds, hilite( c_white ), std::string( remaining, ' ' ) );
        }
    }

    wmove( s.w_worlds_header, point( 7, 0 ) );
    for( size_t i = 0; i < s.num_pages; ++i ) {
        if( !s.world_pages[i].empty() ) {
            const nc_color tabcolor = ( s.selpage == i ) ? hilite( c_white ) : c_white;
            wprintz( s.w_worlds_header, c_white, "[" );
            wprintz( s.w_worlds_header, tabcolor, _( "Page %lu" ), i + 1 );
            wprintz( s.w_worlds_header, c_white, "]" );
            wputch( s.w_worlds_header, BORDER_COLOR, LINE_OXOX );
        }
    }
    wnoutrefresh( s.w_worlds_header );
    fold_and_print( s.w_worlds_tooltip, point::zero, 78, c_white, _( "Pick a world to enter game" ) );
    wnoutrefresh( s.w_worlds_tooltip );
    wnoutrefresh( s.w_worlds );
}

void handle_pick_world_mouse( pick_world_state &s, const input_context &ctxt,
                             std::string &action )
{
    if( action != "SELECT" && action != "MOUSE_MOVE" ) {
        return;
    }
    const std::optional<point> coord = ctxt.get_coordinates_text( catacurses::stdscr );
    if( !coord ) {
        return;
    }
    const int cnt = run_for_point_in<int, point>( s.button_map, *coord,
    [&s]( const std::pair<int, inclusive_rectangle<point>> &p ) {
        if( s.sel != p.first ) {
            play_pick_world_move_sound( false );
            s.sel = p.first;
        }
    } );
    if( cnt > 0 ) {
        if( action == "SELECT" ) {
            action = "CONFIRM";
        }
        ui_manager::redraw();
    }
}

void switch_pick_world_page( pick_world_state &s, const bool next )
{
    s.sel = 0;
    do {
        s.selpage = next ?
                    ( s.selpage + 1 >= s.world_pages.size() ? 0 : s.selpage + 1 ) :
                    ( s.selpage != 0 ? s.selpage - 1 : s.world_pages.size() - 1 );
    } while( s.world_pages[s.selpage].empty() );
}

#if defined(__ANDROID__)
WORLD *pick_world_android( worldfactory &wf, const std::vector<std::string> &world_names )
{
    std::vector<adaptive_imgui_dialog::entry> entries;
    entries.reserve( world_names.size() );
    for( const std::string &name : world_names ) {
        const size_t save_count = wf.get_world( name )->world_saves.size();
        entries.push_back( {
            string_format( "%s (%zu)", name, save_count ),
            save_count == 0 ? _( "Empty world" ) :
            string_format( n_gettext( "%zu saved character", "%zu saved characters", save_count ),
                           save_count ),
            true, false } );
    }
    const std::optional<int> selected = adaptive_imgui_dialog::select(
                                            _( "World selection" ), entries,
                                            _( "Pick a world to enter game" ) );
    if( selected && *selected >= 0 && static_cast<size_t>( *selected ) < world_names.size() ) {
        return wf.get_world( world_names[*selected] );
    }
    return nullptr;
}
#endif

} // namespace

int worldfactory_ui::show_worldgen_advanced( worldfactory &wf, WORLD *world )
{
#if defined(__ANDROID__)
    if( android_ui_mode::is_new_ui_build() ) {
        const int width = std::max( FULL_SCREEN_WIDTH, TERMX / 2 );
        const int offset_x = TERMX > FULL_SCREEN_WIDTH ? ( TERMX - width ) / 2 : 0;
        const catacurses::window bridge = catacurses::newwin( TERMY, width, point( offset_x, 0 ) );
        int current_page = 0;
        while( current_page >= 0 ) {
            if( current_page == 0 ) {
                current_page += show_worldgen_tab_modselection( wf, bridge, world, true );
                continue;
            }
            if( current_page == 1 ) {
                current_page += show_worldgen_tab_options( bridge, world, true );
                continue;
            }
            const std::optional<std::string> result = prompt_world_name(
                    _( "Choose a new name for this world." ), world->world_name );
            if( !result ) {
                current_page = 1;
                continue;
            }
            if( result->empty() ) {
                if( !adaptive_imgui_dialog::confirm(
                        _( "World name" ), _( "World name is empty. Randomize the name?" ),
                        _( "Randomize" ), _( "Back" ) ) ) {
                    current_page = 1;
                    continue;
                }
                world->world_name = wf.pick_random_name();
            } else {
                world->world_name = *result;
            }
            return current_page;
        }
        return current_page;
    }
#endif
    catacurses::window wf_win;
    ui_adaptor ui;
    const auto init_windows = [&]( ui_adaptor & adaptor ) {
        const int iMinScreenWidth = std::max( FULL_SCREEN_WIDTH, TERMX / 2 );
        const int iOffsetX = TERMX > FULL_SCREEN_WIDTH ? ( TERMX - iMinScreenWidth ) / 2 : 0;
        wf_win = catacurses::newwin( TERMY, iMinScreenWidth, point( iOffsetX, 0 ) );
        adaptor.position_from_window( wf_win );
    };
    init_windows( ui );
    ui.on_screen_resize( init_windows );

    int curtab = 0;
    ui.on_redraw( [&]( const ui_adaptor & ) {
        draw_worldgen_tabs( wf_win, static_cast<size_t>( curtab ) );
        wnoutrefresh( wf_win );
    } );

    const std::array<std::function<int ( const catacurses::window &, WORLD *, bool )>, 2> tabs = {{
            [&wf]( const catacurses::window & win, WORLD * w, bool b )
            {
                return show_worldgen_tab_modselection( wf, win, w, b );
            },
            []( const catacurses::window & win, WORLD * w, bool b )
            {
                return show_worldgen_tab_options( win, w, b );
            }
        }
    };
    const size_t numtabs = tabs.size();
    bool done = false;
    while( !done ) {
        while( static_cast<size_t>( curtab ) < numtabs ) {
            ui_manager::redraw();
            curtab += tabs[curtab]( wf_win, world, true );
        }
        if( curtab < 0 ) {
            break;
        }
        const std::optional<std::string> ret = prompt_world_name(
                _( "Choose a new name for this world." ), world->world_name );
        if( !ret.has_value() ) {
            curtab = 1;
        } else if( ret.value().empty() ) {
            if( query_yn( _( "World name is empty.  Randomize the name?" ) ) ) {
                world->world_name = wf.pick_random_name();
            }
        } else {
            world->world_name = ret.value();
            done = true;
        }
    }
    return curtab;
}

WORLD *worldfactory::pick_world( bool show_prompt, bool empty_only )
{
    std::vector<std::string> world_names = all_worldnames();
    for( auto it = world_names.begin(); it != world_names.end(); ) {
        if( *it == "TUTORIAL" || *it == "DEFENSE" ||
            ( empty_only && !get_world( *it )->world_saves.empty() ) ) {
            it = world_names.erase( it );
        } else {
            ++it;
        }
    }
    if( world_names.size() == 1 ) {
        return get_world( world_names[0] );
    }
    if( world_names.empty() ) {
        return make_new_world( show_prompt );
    }
    if( !show_prompt ) {
        for( const std::string &name : world_names ) {
            if( get_world( name )->world_saves.empty() ) {
                return get_world( name );
            }
        }
        return get_world( world_names[0] );
    }

#if defined(__ANDROID__)
    if( android_ui_mode::is_new_ui_build() ) {
        return pick_world_android( *this, world_names );
    }
#endif

    pick_world_state state{ *this, world_names };
    ui_adaptor ui;
    init_pick_world_windows( state, ui );
    ui.on_screen_resize( [&]( ui_adaptor & adaptor ) {
        init_pick_world_windows( state, adaptor );
    } );
    ui.on_redraw( [&]( const ui_adaptor & ) {
        redraw_pick_world_screen( state );
    } );

    input_context ctxt( "PICK_WORLD_DIALOG" );
    ctxt.register_navigate_ui_list();
    ctxt.register_action( "HELP_KEYBINDINGS" );
    ctxt.register_action( "QUIT" );
    ctxt.register_action( "NEXT_TAB" );
    ctxt.register_action( "PREV_TAB" );
    ctxt.register_action( "CONFIRM" );
    ctxt.register_action( "SELECT" );
    ctxt.register_action( "MOUSE_MOVE" );

    while( true ) {
        ui_manager::redraw();
        std::string action = ctxt.handle_input();
        const size_t recmax = state.world_pages[state.selpage].size();
        const size_t scroll_rate = recmax > 20 ? 10 : 3;

        handle_pick_world_mouse( state, ctxt, action );

        if( action == "QUIT" ) {
            break;
        } else if( !state.world_pages[state.selpage].empty() &&
                   navigate_ui_list( action, state.sel, scroll_rate, recmax, true ) ) {
            play_pick_world_move_sound( recmax < 2 );
        } else if( action == "NEXT_TAB" || action == "PREV_TAB" ) {
            switch_pick_world_page( state, action == "NEXT_TAB" );
        } else if( action == "CONFIRM" ) {
            return get_world( state.world_pages[state.selpage][state.sel] );
        }
    }
    return nullptr;
}

int worldfactory_ui::show_worldgen_tab_options( const catacurses::window &, WORLD *world,
        bool with_tabs )
{
    get_options().set_world_options( &world->WORLD_OPTIONS );
    const std::string action = get_options().show( false, true, with_tabs );
    get_options().set_world_options( nullptr );
    if( action == "PREV_TAB" ) {
        return -1;
    } else if( action == "NEXT_TAB" ) {
        return 1;
    } else if( action == "QUIT" ) {
        return -999;
    }
    return 0;
}

void worldfactory_ui::draw_modselection_borders( const catacurses::window &win,
        const input_context &ctxtp )
{
    const int iMinScreenWidth = std::max( FULL_SCREEN_WIDTH, TERMX / 2 );
    std::array<int, 5> xs = {{ 1, 1, iMinScreenWidth / 2 + 2, iMinScreenWidth / 2 - 4, iMinScreenWidth / 2 + 2 }};
    std::array<int, 5> ys = {{ TERMY - 11, 4, 4, 3, 3 }};
    std::array<int, 5> ls = {{ iMinScreenWidth - 2, iMinScreenWidth / 2 - 4, iMinScreenWidth / 2 - 2, TERMY - 14, 1 }};
    std::array<bool, 5> hv = {{ true, true, true, false, false }};

    wattron( win, BORDER_COLOR );
    for( int i = 0; i < 5; ++i ) {
        const point p( xs[i], ys[i] );
        hv[i] ? mvwhline( win, p, LINE_OXOX, ls[i] ) : mvwvline( win, p, LINE_XOXO, ls[i] );
    }
    mvwaddch( win, point( 0, 4 ), LINE_XXXO );
    mvwaddch( win, point( 0, TERMY - 11 ), LINE_XXXO );
    mvwaddch( win, point( iMinScreenWidth / 2 + 2, 4 ), LINE_XXXO );
    mvwaddch( win, point( iMinScreenWidth - 1, 4 ), LINE_XOXX );
    mvwaddch( win, point( iMinScreenWidth - 1, TERMY - 11 ), LINE_XOXX );
    mvwaddch( win, point( iMinScreenWidth / 2 - 4, 4 ), LINE_XOXX );
    mvwaddch( win, point( iMinScreenWidth / 2 - 4, 2 ), LINE_OXXX );
    mvwaddch( win, point( iMinScreenWidth / 2 + 2, 2 ), LINE_OXXX );
    mvwaddch( win, point( iMinScreenWidth / 2 - 4, TERMY - 11 ), LINE_XXOX );
    mvwaddch( win, point( iMinScreenWidth / 2 + 2, TERMY - 11 ), LINE_XXOX );
    wattroff( win, BORDER_COLOR );

    fold_and_print( win, point( 2, TERMY - 10 ), getmaxx( win ) - 4, c_light_gray,
                    _( "[<color_yellow>%s</color>] = save <color_cyan>Mod Load Order</color> as default <color_red>|</color> "
                       "[<color_yellow>%s</color>/<color_yellow>%s</color>] = switch Main-Tab <color_red>|</color> "
                       "[<color_yellow>%s</color>/<color_yellow>%s</color>] = switch "
                       "<color_cyan>Mod List</color> and <color_cyan>Mod Load Order</color> <color_red>|</color> "
                       "[<color_yellow>%s</color>/<color_yellow>%s</color>] = switch <color_cyan>Mod List</color> Tab <color_red>|</color> "
                       "[<color_yellow>%s</color>] = keybindings" ),
                    ctxtp.get_desc( "SAVE_DEFAULT_MODS" ), ctxtp.get_desc( "PREV_TAB" ),
                    ctxtp.get_desc( "NEXT_TAB" ), ctxtp.get_desc( "LEFT" ), ctxtp.get_desc( "RIGHT" ),
                    ctxtp.get_desc( "PREV_CATEGORY_TAB" ), ctxtp.get_desc( "NEXT_CATEGORY_TAB" ),
                    ctxtp.get_desc( "HELP_KEYBINDINGS" ) );
    wnoutrefresh( win );
}

std::map<size_t, inclusive_rectangle<point>> worldfactory_ui::draw_worldgen_tabs(
    const catacurses::window &w, size_t current )
{
    werase( w );
    static const std::vector<std::string> tab_strings {
        translate_marker( "World Mods" ),
        translate_marker( "World Options" )
    };
    std::vector<std::string> tab_strings_translated( tab_strings );
    std::for_each( tab_strings_translated.begin(),
    tab_strings_translated.end(), []( std::string & str ) {
        str = _( str );
    } );
    std::map<size_t, inclusive_rectangle<point>> tab_map =
        draw_tabs( w, tab_strings_translated, current );
    draw_border_below_tabs( w );
    return tab_map;
}
