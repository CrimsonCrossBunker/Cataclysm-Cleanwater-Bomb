#include "domains/savegame/async_save_writer.h"
#include "legacy_frontends/sdl/sdltiles_internal.h"

#if defined(TILES)

#include <csignal>
#include <cstdlib>
#include <cstring>
#include <exception>
#include <string>

#include "domains/systems/cached_options.h"
#include "domains/systems/catacharset.h"
#include "domains/systems/json.h"
#include "domains/systems/options.h"
#include "game.h"
#include "legacy_frontends/input/input.h"
#include "legacy_frontends/input/mouse_button_capture.h"
#include "legacy_frontends/menus/ui_manager.h"
#include "legacy_frontends/output.h"
#include "legacy_frontends/sdl/frame_clock.h"
#include "legacy_frontends/sdl/frame_profiler.h"
#include "legacy_frontends/sdl/sdl_gamepad.h"
#include "session/input_replay.h"
#if defined(SDL_SOUND)
    #include "legacy_frontends/audio/sdlsound.h"
#endif

using namespace sdltiles_shared;

namespace
{

void handle_imgui_owned_text_event( const SDL_Event &ev, bool &text_refresh )
{
    const bool commit_or_cancel =
        ev.type == CATA_KEYDOWN &&
        ( GetKeysym( ev ).sym == SDLK_RETURN ||
          GetKeysym( ev ).sym == SDLK_RETURN2 ||
          GetKeysym( ev ).sym == SDLK_KP_ENTER ||
          GetKeysym( ev ).sym == SDLK_ESCAPE );
    if( commit_or_cancel ) {
        const int lc = sdl_keysym_to_curses( GetKeysym( ev ) );
        last_input = input_event( lc, input_event_t::keyboard_char );
        text_refresh = true;
    } else {
        last_input = input_event();
        last_input.type = input_event_t::timeout;
        text_refresh = true;
        ui_manager::redraw_invalidated();
    }
}

void handle_window_event_in_check_messages( const SDL_Event &ev, bool &text_refresh )
{
    switch( GetWindowEventID( ev ) ) {
        case CATA_WINDOWEVENT_FOCUS_LOST:
#if defined(__ANDROID__)
            check_messages_android_focus_lost();
#else
            window_focus = false;
            sdltiles_3d::on_window_focus_lost( renderer.get() );
            if( IsTextInputActive( sdltiles_shared::window.get() ) ) {
                text_input_active_when_regaining_focus = true;
                StopTextInput( sdltiles_shared::window.get() );
                last_input = input_event();
                last_input.type = input_event_t::keyboard_char;
                last_input.edit.clear();
                last_input.edit_refresh = true;
                text_refresh = true;
            } else {
                text_input_active_when_regaining_focus = false;
            }
#endif
            break;
#if !defined(__ANDROID__)
        case CATA_WINDOWEVENT_FOCUS_GAINED:
            window_focus = true;
            if( text_input_active_when_regaining_focus ) {
                StartTextInput( sdltiles_shared::window.get() );
            }
            break;
#endif
        case CATA_WINDOWEVENT_EXPOSED:
            needupdate = true;
            break;
        case CATA_WINDOWEVENT_RESIZED:
        case SDL_EVENT_WINDOW_DISPLAY_CHANGED:
            ccb::frame_clock::set_display_refresh_hz(
                GetWindowDisplayRefreshRate( sdltiles_shared::window.get() ) );
            break;
        case CATA_WINDOWEVENT_SAFE_AREA_CHANGED:
            needupdate = true;
            ui_manager::redraw_invalidated();
            break;
#if defined(__ANDROID__)
        case CATA_WINDOWEVENT_RESTORED:
            needs_sdl_surface_visibility_refresh = true;
            if( android_is_hardware_keyboard_available() ) {
                focus_aware_stop_text_input();
                focus_aware_start_text_input();
            }
            break;
#endif
        default:
            break;
    }
}

void handle_keydown_in_check_messages( const SDL_Event &ev, [[maybe_unused]] const uint32_t ticks,
                                       bool &text_refresh, bool &is_repeat )
{
#if defined(__ANDROID__)
    if( check_messages_android_keydown_back( ev, ticks ) ) {
        return;
    }
#endif
    is_repeat = ev.key.repeat;
    if( get_option<std::string>( "HIDE_CURSOR" ) != "show" && IsCursorVisible() ) {
        HideCursor();
    }
    keyboard_mode mode = keyboard_mode::keychar;
#if !defined(__ANDROID__) && !(defined(TARGET_OS_IPHONE) && TARGET_OS_IPHONE == 1)
    if( !IsTextInputActive( sdltiles_shared::window.get() ) ) {
        mode = keyboard_mode::keycode;
    }
#endif
    if( mode != keyboard_mode::keychar ) {
        last_input = sdl_keysym_to_keycode_evt( GetKeysym( ev ) );
        return;
    }
    const int lc = sdl_keysym_to_curses( GetKeysym( ev ) );
    if( lc <= 0 ) {
        return;
    }
    if( !add_alt_code( lc ) ) {
        last_input = input_event( lc, input_event_t::keyboard_char );
#if defined(__ANDROID__)
        check_messages_android_keydown_shortcut( lc, text_refresh );
#else
        ( void )text_refresh;
#endif
    }
}

void handle_keyup_in_check_messages( const SDL_Event &ev, [[maybe_unused]] const uint32_t ticks,
                                     bool &is_repeat )
{
#if defined(__ANDROID__)
    if( check_messages_android_keyup_back( ev, ticks ) ) {
        return;
    }
#endif
    keyboard_mode mode = keyboard_mode::keychar;
#if !defined(__ANDROID__) && !(defined(TARGET_OS_IPHONE) && TARGET_OS_IPHONE == 1)
    if( !IsTextInputActive( sdltiles_shared::window.get() ) ) {
        mode = keyboard_mode::keycode;
    }
#endif
    is_repeat = ev.key.repeat;
    if( mode == keyboard_mode::keychar ) {
        if( GetKeysym( ev ).sym == SDLK_LALT || GetKeysym( ev ).sym == SDLK_RALT ) {
            const int code = end_alt_code();
            if( code ) {
                last_input = input_event( code, input_event_t::keyboard_char );
                last_input.text = utf32_to_utf8( code );
            }
        }
    } else if( is_repeat ) {
        last_input = sdl_keysym_to_keycode_evt( GetKeysym( ev ) );
    }
}

void handle_text_event_in_check_messages( const SDL_Event &ev, bool &text_refresh )
{
    if( ev.type == CATA_TEXTINPUT ) {
        if( !add_alt_code( *ev.text.text ) ) {
            if( strlen( ev.text.text ) > 0 ) {
                const unsigned lc = UTF8_getch( ev.text.text );
                last_input = input_event( lc, input_event_t::keyboard_char );
#if defined(__ANDROID__)
                check_messages_android_textinput( lc );
#endif
            } else {
                last_input = input_event();
                last_input.type = input_event_t::keyboard_char;
            }
            last_input.text = ev.text.text;
            text_refresh = true;
        }
        return;
    }
    if( ev.type == CATA_TEXTEDITING ) {
        if( strlen( ev.edit.text ) > 0 ) {
            last_input = input_event( UTF8_getch( ev.edit.text ), input_event_t::keyboard_char );
        } else {
            last_input = input_event();
            last_input.type = input_event_t::keyboard_char;
        }
        last_input.edit = std::string( ev.edit.text );
        last_input.edit_refresh = true;
        text_refresh = true;
        return;
    }
#if defined(SDL_HINT_IME_SUPPORT_EXTENDED_TEXT)
    if( ev.type == SDL_TEXTEDITING_EXT && ev.editExt.text ) {
        if( strlen( ev.editExt.text ) > 0 ) {
            last_input = input_event( UTF8_getch( ev.editExt.text ), input_event_t::keyboard_char );
        } else {
            last_input = input_event();
            last_input.type = input_event_t::keyboard_char;
        }
        last_input.edit = std::string( ev.editExt.text );
        last_input.edit_refresh = true;
        text_refresh = true;
        SDL_free( ev.editExt.text );
    }
#endif
}

void handle_mouse_motion_in_check_messages( const SDL_Event &ev, const SDL_Event &ev_display )
{
    if( sdltiles_3d::handle_mouse_motion( ev, ev_display ) ) {
        return;
    }
    if( get_option<std::string>( "HIDE_CURSOR" ) == "show" ||
        get_option<std::string>( "HIDE_CURSOR" ) == "hidekb" ) {
        if( !IsCursorVisible() ) {
            ShowCursor();
        }
        if( !cataimgui::client::want_capture_mouse() ) {
            last_input = input_event( MouseInput::Move, input_event_t::mouse );
        }
    }
}

void handle_mouse_button_in_check_messages( const SDL_Event &ev,
        const bool imgui_owns_mouse_button )
{
    if( imgui_owns_mouse_button ) {
        return;
    }
    const bool down = ev.type == CATA_MOUSEBUTTONDOWN;
    if( down ? sdltiles_3d::handle_mouse_button_down( renderer.get(), ev.button.button )
        : sdltiles_3d::handle_mouse_button_up( ev.button.button ) ) {
        return;
    }
    switch( ev.button.button ) {
        case SDL_BUTTON_LEFT:
            last_input = input_event( down ? MouseInput::LeftButtonPressed
                                      : MouseInput::LeftButtonReleased, input_event_t::mouse );
            break;
        case SDL_BUTTON_RIGHT:
            last_input = input_event( down ? MouseInput::RightButtonPressed
                                      : MouseInput::RightButtonReleased, input_event_t::mouse );
            break;
        case SDL_BUTTON_X1:
            last_input = input_event( down ? MouseInput::X1ButtonPressed
                                      : MouseInput::X1ButtonReleased, input_event_t::mouse );
            break;
        case SDL_BUTTON_X2:
            last_input = input_event( down ? MouseInput::X2ButtonPressed
                                      : MouseInput::X2ButtonReleased, input_event_t::mouse );
            break;
        default:
            break;
    }
}

void handle_mouse_wheel_in_check_messages( const SDL_Event &ev )
{
    if( cataimgui::client::want_capture_mouse() ) {
        return;
    }
    if( sdltiles_3d::handle_mouse_wheel( static_cast<float>( ev.wheel.y ) ) ) {
        return;
    }
    if( ev.wheel.y > 0 ) {
        last_input = input_event( MouseInput::ScrollWheelUp, input_event_t::mouse );
    } else if( ev.wheel.y < 0 ) {
        last_input = input_event( MouseInput::ScrollWheelDown, input_event_t::mouse );
    }
}

void dispatch_other_sdl_event( const SDL_Event &ev, const SDL_Event &ev_display,
                               const bool imgui_owns_mouse_button, const uint32_t ticks,
                               bool &text_refresh, bool &is_repeat, bool &quit )
{
    switch( ev.type ) {
        case CATA_KEYDOWN:
            handle_keydown_in_check_messages( ev, ticks, text_refresh, is_repeat );
            break;
        case CATA_KEYUP:
            handle_keyup_in_check_messages( ev, ticks, is_repeat );
            break;
        case CATA_TEXTINPUT:
        case CATA_TEXTEDITING:
#if defined(SDL_HINT_IME_SUPPORT_EXTENDED_TEXT)
        case SDL_TEXTEDITING_EXT:
#endif
            handle_text_event_in_check_messages( ev, text_refresh );
            break;
        case CATA_MOUSEMOTION:
            if( cata::options::mouse.enabled ) {
                handle_mouse_motion_in_check_messages( ev, ev_display );
            }
            break;
        case CATA_MOUSEBUTTONDOWN:
        case CATA_MOUSEBUTTONUP:
            if( cata::options::mouse.enabled ) {
                handle_mouse_button_in_check_messages( ev, imgui_owns_mouse_button );
            }
            break;
        case CATA_MOUSEWHEEL:
            if( cata::options::mouse.enabled ) {
                handle_mouse_wheel_in_check_messages( ev );
            }
            break;
#if defined(__ANDROID__)
        case CATA_FINGERMOTION:
        case CATA_FINGERDOWN:
        case CATA_FINGERUP:
            handle_android_finger_event_in_check_messages( ev, ticks );
            break;
#endif
        case CATA_QUIT:
            quit = true;
            break;
        default: {
            SDL_Event gamepad_ev = ev;
            if( gamepad::is_gamepad_event( gamepad_ev ) && gamepad::handle_event( gamepad_ev ) ) {
                needupdate = true;
                ui_manager::redraw_invalidated();
            }
            break;
        }
    }
}

[[noreturn]] void handle_quit_cleanup()
{
#if !defined(_WIN32)
    std::signal( SIGINT, SIG_DFL );
#endif
    Json::globally_report_unvisited_members( false );
    input_replay::finish();
    if( g ) {
        ( void )ccb::domains::savegame::flush_async_saves( &g->runtime() );
    }
    g.reset();
    catacurses::endwin();
    exit( 0 );
}

} // namespace

namespace sdltiles_shared
{

void CheckMessages()
{
#if defined(SDL_SOUND)
    sfx::process_queued_sounds();
#endif
    static mouse_button_capture imgui_mouse_buttons;
    SDL_Event ev;
    bool quit = false;
    bool text_refresh = false;
    bool is_repeat = false;

    drain_renderer_recovery();

#if defined(__ANDROID__)
    const uint32_t ticks = static_cast<uint32_t>( ccb::frame_clock::monotonic_now_ms() );
    const bool allow_touch_repeat = !needupdate;
    if( check_messages_android_pre_poll( ticks, allow_touch_repeat ) ) {
        return;
    }
#else
    const uint32_t ticks = 0;
#endif

    last_input = input_event();
#if defined(__ANDROID__)
    if( check_messages_android_post_reset_wakeups( ticks ) ) {
        return;
    }
#endif

    {
        ccb::frame_profiler::scoped_phase prof_input( ccb::frame_profiler::frame_phase::input_poll );
        while( SDL_PollEvent( &ev ) ) {
#if defined(__ANDROID__)
        update_android_hover_mouse_source( ev );
#endif
        SDL_Event ev_display = ev;
        convert_event_to_display_buffer_coords( &ev_display );
        imclient->process_input( &ev_display );

        if( IsWindowEvent( ev ) && GetWindowEventID( ev ) == CATA_WINDOWEVENT_FOCUS_LOST ) {
            imgui_mouse_buttons.clear();
        }
        const bool imgui_owns_mouse_button =
            ( ev.type == CATA_MOUSEBUTTONDOWN || ev.type == CATA_MOUSEBUTTONUP ) &&
            imgui_mouse_buttons.process( ev.button.button, ev.type == CATA_MOUSEBUTTONDOWN,
                                         cataimgui::client::want_capture_mouse() );
        bool imgui_owns_text_event = cataimgui::client::want_text_input() &&
                                     ( ev.type == CATA_KEYDOWN || ev.type == CATA_KEYUP ||
                                       ev.type == CATA_TEXTINPUT || ev.type == CATA_TEXTEDITING );
#if defined(__ANDROID__)
        if( imgui_owns_text_event &&
            ( ev.type == CATA_KEYDOWN || ev.type == CATA_KEYUP ) &&
            GetKeysym( ev ).sym == SDLK_AC_BACK ) {
            imgui_owns_text_event = false;
        }
#endif

            if( imgui_owns_text_event ) {
                handle_imgui_owned_text_event( ev, text_refresh );
            } else if( IsWindowEvent( ev ) ) {
                handle_window_event_in_check_messages( ev, text_refresh );
            } else {
                dispatch_other_sdl_event( ev, ev_display, imgui_owns_mouse_button, ticks,
                                          text_refresh, is_repeat, quit );
            }
            if( text_refresh && !is_repeat ) {
                break;
            }
        }

#if defined(__ANDROID__)
    handle_android_touch_hold_repeat( ticks, allow_touch_repeat, quit );
#endif
    }
    sdltiles_3d::redraw_camera_if_due();
    if( needupdate ) {
        try_sdl_update();
    }
    if( quit ) {
        handle_quit_cleanup();
    }
}

} // namespace sdltiles_shared

#endif // TILES
