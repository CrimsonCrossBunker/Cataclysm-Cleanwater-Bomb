#include "domains/savegame/async_save_writer.h"
#include "legacy_frontends/sdl/sdltiles_internal.h"

#if defined(TILES)

#include <chrono>
#include <climits>
#include <csignal>
#include <cstdlib>
#include <cstring>
#include <exception>
#include <string>

#include "domains/game/action.h"
#include "domains/systems/cached_options.h"
#include "domains/systems/catacharset.h"
#include "domains/systems/json.h"
#include "domains/systems/options.h"
#include "game.h"
#include "legacy_frontends/frontend_lifecycle.h"
#include "legacy_frontends/input/input.h"
#include "legacy_frontends/input/input_context.h"
#include "legacy_frontends/input/mouse_button_capture.h"
#include "legacy_frontends/menus/ui_manager.h"
#include "legacy_frontends/output.h"
#include "legacy_frontends/sdl/frame_clock.h"
#include "legacy_frontends/sdl/frame_profiler.h"
#include "legacy_frontends/sdl/sdl_gamepad.h"
#include "legacy_frontends/sdl/sdltiles_android_async.h"
#include "session/dev_bridge.h"
#include "session/input_replay.h"
#include "sim/session/sim_ui_marshal_port.h"
#if defined(SDL_SOUND)
    #include "legacy_frontends/audio/sdlsound.h"
#endif

using namespace sdltiles_shared;

namespace
{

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
    if( const input_event evt = sdl_keysym_to_keychar_evt( GetKeysym( ev ) );
        evt.type != input_event_t::error ) {
        last_input = evt;
#if defined(__ANDROID__)
        check_messages_android_keydown_shortcut( evt.get_first_input(), text_refresh );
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
    if( g ) {
        ( void )ccb::domains::savegame::flush_async_saves( &g->runtime() );
    }
    ccb::legacy_frontends::flush_deferred_options_save( true );
    dev_bridge::stop();
    Json::globally_report_unvisited_members( false );
    input_replay::finish();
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
    bool suppress_text_input = false;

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
            if( ev.type == CATA_KEYDOWN ) {
                suppress_text_input = false;
            } else if( suppress_text_input && ev.type == CATA_TEXTINPUT ) {
                continue;
            }
            if( imgui_owns_text_event ) {
                handle_imgui_owned_text_event( ev, text_refresh );
            } else if( IsWindowEvent( ev ) ) {
                handle_window_event_in_check_messages( ev, text_refresh );
            } else {
                dispatch_other_sdl_event( ev, ev_display, imgui_owns_mouse_button, ticks,
                                          text_refresh, is_repeat, quit );
                if( ev.type == CATA_KEYDOWN && !last_input.modifiers.empty() ) {
                    suppress_text_input = true;
                }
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
        if( ccb::sim::session::has_active_sim_thread() ) {
            ccb::sim::session::request_process_quit();
            throw ccb::sim::session::ProcessQuitRequested{};
        }
        handle_quit_cleanup();
    }
}

} // namespace sdltiles_shared

namespace
{

ccb::sim::session::QueuedGameplayInput encode_queued_gameplay_input(
    const input_event &evt, const std::string &action, const bool requires_ui_sync,
    const bool is_repeat = false )
{
    ccb::sim::session::QueuedGameplayInput out;
    out.event_type = static_cast<int>( evt.type );
    if( evt.modifiers.count( keymod_t::ctrl ) > 0 ) {
        out.modifiers_mask |= 1U;
    }
    if( evt.modifiers.count( keymod_t::alt ) > 0 ) {
        out.modifiers_mask |= 2U;
    }
    if( evt.modifiers.count( keymod_t::shift ) > 0 ) {
        out.modifiers_mask |= 4U;
    }
    out.sequence = evt.sequence;
    out.mouse_x = evt.mouse_pos.x;
    out.mouse_y = evt.mouse_pos.y;
    out.text = evt.text;
    out.action = action;
    out.requires_ui_sync = requires_ui_sync;
    out.is_repeat = is_repeat;
    return out;
}

bool enqueue_top_level_event_from_ui( const input_event &evt, const bool is_repeat = false )
{
    const input_context &ctxt = get_default_mode_input_context_for_mode(
                                    ccb::sim::session::is_top_level_driving_mode() );
    const std::string &act_str = ctxt.input_to_action( evt );
    bool hot = false;
    if( evt.type != input_event_t::mouse &&
        act_str != "ERROR" &&
        act_str != "toggle_language_to_en" &&
        act_str != "HELP_KEYBINDINGS" ) {
        const action_id aid = look_up_action( act_str );
        hot = is_nonmodal_instant_gameplay_action( aid );
    }
    if( !hot ) {
        // Pause forwarding before waking sim so menu keys stay in SDL / dev_bridge queues.
        ccb::sim::session::pause_top_level_input_from_ui();
    }
    if( !ccb::sim::session::push_gameplay_input_from_ui(
            encode_queued_gameplay_input( evt, act_str, !hot, is_repeat ) ) ) {
        ccb::sim::session::pause_top_level_input_from_ui();
        return false;
    }
    return hot;
}

void push_ui_sentinel_to_sim( const char *const sentinel_action )
{
    ccb::sim::session::pause_top_level_input_from_ui();
    ccb::sim::session::QueuedGameplayInput sentinel;
    sentinel.event_type = static_cast<int>( input_event_t::error );
    sentinel.action = sentinel_action;
    sentinel.requires_ui_sync = true;
    ( void )ccb::sim::session::push_gameplay_input_from_ui( std::move( sentinel ) );
}

bool pump_top_level_dev_bridge_events()
{
    if( !dev_bridge::is_active() ) {
        return true;
    }
    if( dev_bridge::has_pending_commands() ) {
        push_ui_sentinel_to_sim( "__DEV_BRIDGE_PUMP__" );
        return false;
    }
    int injected_count = 0;
    input_event injected;
    while( injected_count < 8 &&
           ccb::sim::session::is_top_level_input_ready() &&
           !dev_bridge::has_pending_commands() &&
           dev_bridge::try_pop_injected_key( injected ) ) {
        ++injected_count;
        if( !enqueue_top_level_event_from_ui( injected ) ) {
            return false;
        }
    }
    if( dev_bridge::has_pending_commands() ) {
        push_ui_sentinel_to_sim( "__DEV_BRIDGE_PUMP__" );
        return false;
    }
    return true;
}

// Returns true to keep draining SDL events, false to stop pumping immediately.
bool dispatch_top_level_sdl_event(
    const SDL_Event &ev, const SDL_Event &ev_display,
    mouse_button_capture &imgui_buttons,
    bool &had_mouse_move, point &last_mouse_move_pos )
{
    if( IsWindowEvent( ev ) ) {
        if( GetWindowEventID( ev ) == CATA_WINDOWEVENT_FOCUS_LOST ) {
            imgui_buttons.clear();
        }
        bool text_refresh = false;
        handle_window_event_in_check_messages( ev, text_refresh );
        return true;
    }
    if( ev.type == CATA_QUIT ) {
        ccb::sim::session::request_process_quit();
        push_ui_sentinel_to_sim( "__QUIT__" );
        return false;
    }
    if( ev.type == CATA_KEYDOWN || ev.type == CATA_KEYUP || ev.type == CATA_TEXTINPUT ) {
        if( ev.type == CATA_KEYDOWN && get_option<std::string>( "HIDE_CURSOR" ) != "show" &&
            IsCursorVisible() ) {
            HideCursor();
        }
        const keyboard_mode mode = input_manager::actual_keyboard_mode( keyboard_mode::keycode );
#if !defined(__ANDROID__) && !(defined(TARGET_OS_IPHONE) && TARGET_OS_IPHONE == 1)
        const bool text_input_active = IsTextInputActive( sdltiles_shared::window.get() );
        if( ev.type == CATA_KEYDOWN && mode == keyboard_mode::keychar && !text_input_active ) {
            window_focus = true;
            StartTextInput( sdltiles_shared::window.get() );
        }
#else
        const bool text_input_active = true;
#endif
        input_event key_evt;
        if( translate_top_level_sdl_key_event( ev, mode, text_input_active, key_evt ) ) {
            had_mouse_move = false;
#if defined(__ANDROID__)
            on_android_top_level_key_event( ev.type, key_evt );
#endif
            return enqueue_top_level_event_from_ui(
                       key_evt, ev.type != CATA_TEXTINPUT && ev.key.repeat != 0 );
        }
        return true;
    }
    if( ev.type == CATA_MOUSEBUTTONDOWN || ev.type == CATA_MOUSEBUTTONUP ) {
        const bool down = ev.type == CATA_MOUSEBUTTONDOWN;
        const bool imgui_owns = imgui_buttons.process( ev.button.button, down,
                                cataimgui::client::want_capture_mouse() );
        if( !cata::options::mouse.enabled || imgui_owns ) {
            return true;
        }
        if( down ? sdltiles_3d::handle_mouse_button_down( renderer.get(), ev.button.button )
            : sdltiles_3d::handle_mouse_button_up( ev.button.button ) ) {
            return true;
        }
        input_event mouse_evt = sdl_mouse_button_to_input_event( ev.button.button, down );
        if( mouse_evt.type == input_event_t::mouse ) {
            mouse_evt.mouse_pos = point( static_cast<int>( ev_display.button.x ),
                                         static_cast<int>( ev_display.button.y ) );
            enqueue_top_level_event_from_ui( mouse_evt );
            return false;
        }
        return true;
    }
    if( ev.type == CATA_MOUSEWHEEL ) {
        if( !cata::options::mouse.enabled || cataimgui::client::want_capture_mouse() ||
            sdltiles_3d::handle_mouse_wheel( static_cast<float>( ev.wheel.y ) ) ||
            ev.wheel.y == 0 ) {
            return true;
        }
        input_event wheel_evt( ev.wheel.y > 0 ? MouseInput::ScrollWheelUp
                               : MouseInput::ScrollWheelDown, input_event_t::mouse );
        wheel_evt.mouse_pos = point( static_cast<int>( ev_display.wheel.mouse_x ),
                                     static_cast<int>( ev_display.wheel.mouse_y ) );
        enqueue_top_level_event_from_ui( wheel_evt );
        return false;
    }
    if( ev.type == CATA_MOUSEMOTION ) {
        if( !cata::options::mouse.enabled || sdltiles_3d::handle_mouse_motion( ev, ev_display ) ) {
            return true;
        }
        const std::string &hide_cursor = get_option<std::string>( "HIDE_CURSOR" );
        if( hide_cursor == "show" || hide_cursor == "hidekb" ) {
            if( !IsCursorVisible() ) {
                ShowCursor();
            }
            if( !cataimgui::client::want_capture_mouse() ) {
                had_mouse_move = true;
                last_mouse_move_pos = point( static_cast<int>( ev_display.motion.x ),
                                             static_cast<int>( ev_display.motion.y ) );
            }
        }
        return true;
    }
    SDL_Event gamepad_ev = ev;
    if( gamepad::is_gamepad_event( gamepad_ev ) && gamepad::handle_event( gamepad_ev ) ) {
        push_ui_sentinel_to_sim( "__UI_FALLBACK__" );
        return false;
    }
    return true;
}

} // namespace

bool translate_top_level_sdl_key_event(
    const SDL_Event &ev, const keyboard_mode mode, const bool text_input_active, input_event &out )
{
    if( ev.type == CATA_KEYDOWN ) {
        if( mode == keyboard_mode::keychar ) {
            const input_event evt = sdl_keysym_to_keychar_evt( GetKeysym( ev ) );
            if( evt.type != input_event_t::error ) {
                out = evt;
                return true;
            }
            if( !text_input_active && sdl_keysym_to_curses( GetKeysym( ev ) ) == 0 ) {
                out = sdl_keysym_to_keycode_evt( GetKeysym( ev ) );
                return out.type != input_event_t::error;
            }
            return false;
        }
        out = sdl_keysym_to_keycode_evt( GetKeysym( ev ) );
        return out.type != input_event_t::error;
    }
    if( ev.type == CATA_KEYUP ) {
        if( mode == keyboard_mode::keychar ) {
            if( GetKeysym( ev ).sym == SDLK_LALT || GetKeysym( ev ).sym == SDLK_RALT ) {
                const int code = end_alt_code();
                if( code != 0 ) {
                    out = input_event( code, input_event_t::keyboard_char );
                    out.text = utf32_to_utf8( code );
                    return true;
                }
            }
            return false;
        }
        if( ev.key.repeat ) {
            out = sdl_keysym_to_keycode_evt( GetKeysym( ev ) );
            return out.type != input_event_t::error;
        }
        return false;
    }
    if( ev.type == CATA_TEXTINPUT ) {
        if( mode == keyboard_mode::keychar && ev.text.text != nullptr &&
            !add_alt_code( *ev.text.text ) && std::strlen( ev.text.text ) > 0 ) {
            const unsigned lc = UTF8_getch( ev.text.text );
            out = input_event( lc, input_event_t::keyboard_char );
            out.text = ev.text.text;
            return true;
        }
        return false;
    }
    return false;
}

void pump_top_level_gameplay_input_from_ui_loop()
{
    if( test_mode || !ccb::sim::session::is_top_level_input_ready() ) {
        return;
    }
    if( !use_tiles || !tilecontext ) {
        push_ui_sentinel_to_sim( "__UI_FALLBACK__" );
        return;
    }
    if( ui_adaptor::ui_stack_size() > 1 ||
        cataimgui::client::want_text_input() ||
        cataimgui::client::want_capture_keyboard() ||
        renderer_coordinator.lifecycle_paused() ) {
        push_ui_sentinel_to_sim( "__UI_FALLBACK__" );
        return;
    }
    if( !pump_top_level_dev_bridge_events() ) {
        return;
    }
#if defined(__ANDROID__)
    const uint32_t android_ticks = static_cast<uint32_t>( ccb::frame_clock::monotonic_now_ms() );
    if( !pump_android_top_level_pre_sdl_events(
            ccb::sim::session::is_top_level_driving_mode(), android_ticks ) ) {
        return;
    }
#endif

#if !defined(__ANDROID__) && !(defined(TARGET_OS_IPHONE) && TARGET_OS_IPHONE == 1)
    if( input_manager::actual_keyboard_mode( keyboard_mode::keycode ) == keyboard_mode::keychar ) {
        focus_aware_start_text_input();
    } else {
        focus_aware_stop_text_input();
    }
#endif

    static mouse_button_capture top_level_imgui_mouse_buttons;
    SDL_Event ev;
    bool had_mouse_move = false;
    point last_mouse_move_pos;
    int events_processed = 0;
    static point last_dispatched_mouse_pos( INT_MIN, INT_MIN );
    static std::chrono::steady_clock::time_point last_mouse_dispatch{};
    bool saw_reset_event = false;
    while( events_processed < 32 &&
           ccb::sim::session::is_top_level_input_ready() &&
           SDL_PollEvent( &ev ) ) {
        ++events_processed;
        if( ev.type == CATA_KEYDOWN || ev.type == CATA_TEXTINPUT ||
            ev.type == CATA_MOUSEBUTTONDOWN ) {
            saw_reset_event = true;
        }
        SDL_Event ev_display = ev;
        convert_event_to_display_buffer_coords( &ev_display );
        if( imclient ) {
            imclient->process_input( &ev_display );
        }
#if defined(__ANDROID__)
        if( IsWindowEvent( ev ) && GetWindowEventID( ev ) == CATA_WINDOWEVENT_FOCUS_LOST ) {
            top_level_imgui_mouse_buttons.clear();
        }
        bool android_keep_draining = true;
        if( dispatch_android_top_level_sdl_event( ev, android_ticks, android_keep_draining ) ) {
            if( !android_keep_draining ) {
                last_dispatched_mouse_pos = point( INT_MIN, INT_MIN );
                return;
            }
            continue;
        }
#endif
        if( !dispatch_top_level_sdl_event( ev, ev_display, top_level_imgui_mouse_buttons,
                                           had_mouse_move, last_mouse_move_pos ) ) {
            last_dispatched_mouse_pos = point( INT_MIN, INT_MIN );
            return;
        }
    }
    if( saw_reset_event ) {
        last_dispatched_mouse_pos = point( INT_MIN, INT_MIN );
    }
#if defined(__ANDROID__)
    pump_android_top_level_post_sdl_events( android_ticks );
#endif

    if( had_mouse_move && ccb::sim::session::is_top_level_input_ready() &&
        !ccb::sim::session::has_queued_hot_gameplay_input() &&
        last_mouse_move_pos != last_dispatched_mouse_pos ) {
        const auto now = std::chrono::steady_clock::now();
        if( last_mouse_dispatch.time_since_epoch().count() == 0 ||
            std::chrono::duration_cast<std::chrono::milliseconds>( now - last_mouse_dispatch ).count() >= 66 ) {
            last_dispatched_mouse_pos = last_mouse_move_pos;
            last_mouse_dispatch = now;
            input_event move_evt( MouseInput::Move, input_event_t::mouse );
            move_evt.mouse_pos = last_mouse_move_pos;
            enqueue_top_level_event_from_ui( move_evt );
        }
    }
}

namespace sdltiles_shared
{
bool enqueue_top_level_event_from_ui_bridge( const input_event &evt, const bool is_repeat )
{
    return enqueue_top_level_event_from_ui( evt, is_repeat );
}

void push_ui_sentinel_to_sim_bridge( const char *const sentinel_action )
{
    push_ui_sentinel_to_sim( sentinel_action );
}
} // namespace sdltiles_shared

#endif // TILES
