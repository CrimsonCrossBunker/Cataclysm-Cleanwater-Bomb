#include "computer_session.h"

#include <algorithm>
#include <cstddef>
#include <functional>
#include <memory>
#include <utility>

#include "color.h"
#include "cursesdef.h"
#include "legacy_frontends/menus/gameplay_prompts.h"
#include "output.h"
#include "legacy_frontends/output_ui.h"
#include "point.h"
#include "legacy_frontends/menus/ui_manager.h"

struct computer_terminal_window {
    catacurses::window w;
};

namespace
{

catacurses::window init_computer_window()
{
    const int width = FULL_SCREEN_WIDTH;
    const int height = FULL_SCREEN_HEIGHT;
    const point p( std::max( 0, ( TERMX - width ) / 2 ), std::max( 0, ( TERMY - height ) / 2 ) );
    return catacurses::newwin( height, width, p );
}

void destroy_computer_terminal_window( computer_terminal_window *ptr )
{
    delete ptr;
}

} // namespace

computer_session::computer_session( computer &comp ) : comp( comp ),
    win( new computer_terminal_window{ init_computer_window() }, &destroy_computer_terminal_window ),
    left( 1 ), top( 1 ), width( getmaxx( win->w ) - 2 ),
    height( getmaxy( win->w ) - 2 )
{
}

void computer_session::refresh()
{
    werase( win->w );
    draw_border( win->w );
    for( size_t i = 0; i < lines.size(); ++i ) {
        nc_color dummy = c_green;
        print_colored_text( win->w, point( left + lines[i].first, top + static_cast<int>( i ) ),
                            dummy, dummy, lines[i].second );
    }
    wnoutrefresh( win->w );
}

namespace ccb::legacy_frontends::menus
{

struct scoped_computer_terminal_ui::impl {
    ui_adaptor ui;
};

scoped_computer_terminal_ui::scoped_computer_terminal_ui(
    computer_terminal_window &win, std::function<void()> on_redraw )
    : pimpl_( std::make_unique<impl>() )
{
    pimpl_->ui.on_screen_resize( [&win]( ui_adaptor & ui ) {
        const int width = getmaxx( win.w );
        const int height = getmaxy( win.w );
        const point p( std::max( 0, ( TERMX - width ) / 2 ), std::max( 0, ( TERMY - height ) / 2 ) );
        win.w = catacurses::newwin( height, width, p );
        ui.position_from_window( win.w );
    } );
    pimpl_->ui.mark_resize();
    pimpl_->ui.on_redraw( [on_redraw = std::move( on_redraw )]( const ui_adaptor & ) {
        if( on_redraw ) {
            on_redraw();
        }
    } );
}

scoped_computer_terminal_ui::~scoped_computer_terminal_ui() = default;

} // namespace ccb::legacy_frontends::menus
