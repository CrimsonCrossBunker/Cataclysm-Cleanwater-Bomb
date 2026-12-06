#include "legacy_frontends/frontend_lifecycle.h"

#include <string>

#include "domains/systems/cata_assert.h"
#include "domains/systems/color.h"
#include "legacy_frontends/curses/cursesdef.h"
#include "legacy_frontends/input/input.h"
#include "domains/systems/loading_ui.h"
#include "legacy_frontends/output.h"
#include "legacy_frontends/output_ui.h"
#include "domains/map/point.h"
#include "legacy_frontends/menus/ui_manager.h"

#if defined(__ANDROID__)
    #include "legacy_frontends/input/input_context.h"
#endif
#if defined(TILES)
    #include "legacy_frontends/sdl/sdl_wrappers.h"
#endif

namespace ccb::legacy_frontends::menus
{

bool has_curses_screen_bridge()
{
    return static_cast<bool>( catacurses::stdscr );
}

bool show_debug_error_prompt_ui( const std::string &formatted_report,
                                 const std::string &error_message,
                                 const std::string &instructions )
{
    cata_assert( catacurses::stdscr );
    // gui loading screen might be drawing an image, we need to clean it up
    loading_ui::done();

    std::string message = error_message + instructions;

    ui_adaptor ui( ui_adaptor::debug_message_ui{} );
    const auto init_window = []( ui_adaptor & ui ) {
        ui.position_from_window( catacurses::stdscr );
    };
    init_window( ui );
    ui.on_screen_resize( init_window );

    ui.on_redraw( [&]( const ui_adaptor & ) {
        catacurses::erase();
        fold_and_print( catacurses::stdscr, point::zero, getmaxx( catacurses::stdscr ), c_light_red,
                        "%s", message );
        wnoutrefresh( catacurses::stdscr );
    } );

#if defined(__ANDROID__)
    input_context ctxt( "DEBUG_MSG", keyboard_mode::keycode );
    ctxt.register_manual_key( 'C' );
    ctxt.register_manual_key( 'I' );
    ctxt.register_manual_key( ' ' );
#endif
    bool ignored = false;
    for( bool stop = false; !stop; ) {
        ui_manager::redraw();
        switch( inp_mngr.get_input_event().get_first_input() ) {
#if defined(TILES)
            case 'c':
            case 'C':
                SetClipboardText( formatted_report );
                break;
#endif // TILES
            case 'i':
            case 'I':
                ignored = true;
                [[fallthrough]];
            case ' ':
                stop = true;
                message = error_message;
                ui_manager::redraw();
                break;
        }
    }
#if !defined(TILES)
    ( void )formatted_report;
#endif
    return ignored;
}

} // namespace ccb::legacy_frontends::menus
