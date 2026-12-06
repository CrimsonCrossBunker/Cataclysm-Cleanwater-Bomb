#include "legacy_frontends/menus/legacy_prompt_ports.h"

#include <algorithm>
#include <cstddef>
#include <functional>
#include <string>
#include <utility>
#include <vector>

#include "domains/systems/color.h"
#include "legacy_frontends/curses/cursesdef.h"
#include "legacy_frontends/menus/ui_manager.h"
#include "legacy_frontends/output_ui.h"
#include "legacy_frontends/output.h"
#include "domains/map/point.h"

namespace
{

catacurses::window init_computer_window()
{
    const int width = FULL_SCREEN_WIDTH;
    const int height = FULL_SCREEN_HEIGHT;
    const point p( std::max( 0, ( TERMX - width ) / 2 ), std::max( 0, ( TERMY - height ) / 2 ) );
    return catacurses::newwin( height, width, p );
}

catacurses::window *g_active_computer_terminal_win = nullptr;

} // namespace

namespace ccb::legacy_frontends::menus
{

void run_computer_terminal_session_ui(
    const std::function<void( int width, int height )> &run_body,
    const std::function<void()> &on_redraw )
{
    if( !run_body ) {
        return;
    }
    catacurses::window win = init_computer_window();
    catacurses::window *const prev_win = g_active_computer_terminal_win;
    g_active_computer_terminal_win = &win;
    struct ActiveTerminalRestorer {
        catacurses::window *prev;
        ~ActiveTerminalRestorer() {
            g_active_computer_terminal_win = prev;
        }
    } restore{ prev_win };

    ui_adaptor ui;
    ui.on_screen_resize( [&win]( ui_adaptor & adaptor ) {
        const int width = getmaxx( win );
        const int height = getmaxy( win );
        const point p( std::max( 0, ( TERMX - width ) / 2 ), std::max( 0, ( TERMY - height ) / 2 ) );
        win = catacurses::newwin( height, width, p );
        adaptor.position_from_window( win );
    } );
    ui.mark_resize();
    ui.on_redraw( [&on_redraw]( const ui_adaptor & ) {
        if( on_redraw ) {
            on_redraw();
        }
    } );
    run_body( getmaxx( win ) - 2, getmaxy( win ) - 2 );
}

void render_active_computer_terminal(
    const int left, const int top,
    const std::vector<std::pair<int, std::string>> &lines )
{
    if( g_active_computer_terminal_win == nullptr ) {
        return;
    }
    werase( *g_active_computer_terminal_win );
    draw_border( *g_active_computer_terminal_win );
    for( size_t i = 0; i < lines.size(); ++i ) {
        nc_color dummy = c_green;
        print_colored_text( *g_active_computer_terminal_win,
                            point( left + lines[i].first, top + static_cast<int>( i ) ),
                            dummy, dummy, lines[i].second );
    }
    wnoutrefresh( *g_active_computer_terminal_win );
}

} // namespace ccb::legacy_frontends::menus
