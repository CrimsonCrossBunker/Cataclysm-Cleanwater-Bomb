#include "legacy_frontends/sdl/sdltiles_internal.h"

#if defined(TILES)

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <optional>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

#include "domains/map/cuboid_rectangle.h"
#include "domains/map/map.h"
#include "domains/systems/cached_options.h"
#include "domains/systems/catacharset.h"
#include "domains/systems/options.h"
#include "game.h"
#include "legacy_frontends/curses/cursesport.h"
#include "legacy_frontends/game_windows.h"
#include "legacy_frontends/input/input.h"
#include "legacy_frontends/input/input_context.h"
#include "legacy_frontends/input/input_wait.h"
#include "legacy_frontends/menus/ui_manager.h"
#include "legacy_frontends/output.h"
#include "legacy_frontends/sdl/cata_tiles.h"
#include "legacy_frontends/sdl/frame_clock.h"
#include "legacy_frontends/sdl/frame_profiler.h"
#include "legacy_frontends/sdl/sdl_gamepad.h"
#include "session/dev_bridge.h"
#include "session/input_replay.h"
#include "sim/prompts/gameplay_bridge_port.h"
#if defined(SDL_SOUND)
    #include "legacy_frontends/audio/sdlsound.h"
#endif

#ifndef M_PI
    #define M_PI 3.14159265358979323846
#endif

using namespace sdltiles_shared;

namespace
{

int alt_buffer = 0;
bool alt_down = false;
int arrow_combo_modifier = 0;

SDL_Keycode sdl_keycode_opposite_arrow( const SDL_Keycode key )
{
    switch( key ) {
        case SDLK_UP:
            return SDLK_DOWN;
        case SDLK_DOWN:
            return SDLK_UP;
        case SDLK_LEFT:
            return SDLK_RIGHT;
        case SDLK_RIGHT:
            return SDLK_LEFT;
    }
    return 0;
}

bool sdl_keycode_is_arrow( const SDL_Keycode key )
{
    return static_cast<bool>( sdl_keycode_opposite_arrow( key ) );
}

int arrow_combo_to_numpad( const SDL_Keycode mod, const SDL_Keycode key )
{
    if( ( mod == SDLK_UP && key == SDLK_RIGHT ) || ( mod == SDLK_RIGHT && key == SDLK_UP ) ) {
        return KEY_NUM( 9 );
    }
    if( mod == SDLK_UP && key == SDLK_UP ) {
        return KEY_NUM( 8 );
    }
    if( ( mod == SDLK_UP && key == SDLK_LEFT ) || ( mod == SDLK_LEFT && key == SDLK_UP ) ) {
        return KEY_NUM( 7 );
    }
    if( mod == SDLK_RIGHT && key == SDLK_RIGHT ) {
        return KEY_NUM( 6 );
    }
    if( mod == sdl_keycode_opposite_arrow( key ) ) {
        return KEY_NUM( 5 );
    }
    if( mod == SDLK_LEFT && key == SDLK_LEFT ) {
        return KEY_NUM( 4 );
    }
    if( ( mod == SDLK_DOWN && key == SDLK_RIGHT ) || ( mod == SDLK_RIGHT && key == SDLK_DOWN ) ) {
        return KEY_NUM( 3 );
    }
    if( mod == SDLK_DOWN && key == SDLK_DOWN ) {
        return KEY_NUM( 2 );
    }
    if( ( mod == SDLK_DOWN && key == SDLK_LEFT ) || ( mod == SDLK_LEFT && key == SDLK_DOWN ) ) {
        return KEY_NUM( 1 );
    }
    return 0;
}

int handle_arrow_combo( const SDL_Keycode key )
{
    if( !arrow_combo_modifier ) {
        arrow_combo_modifier = key;
        return 0;
    }
    return arrow_combo_to_numpad( arrow_combo_modifier, key );
}

void end_arrow_combo()
{
    arrow_combo_modifier = 0;
}

std::optional<int> resolve_diag_mode2( const CataKeysym &keysym )
{
    if( keysym.mod & KMOD_SHIFT ) {
        switch( keysym.sym ) {
            case SDLK_LEFT:
                return inp_mngr.get_first_char_for_action( "LEFTUP" );
            case SDLK_RIGHT:
                return inp_mngr.get_first_char_for_action( "RIGHTDOWN" );
            case SDLK_UP:
                return inp_mngr.get_first_char_for_action( "RIGHTUP" );
            case SDLK_DOWN:
                return inp_mngr.get_first_char_for_action( "LEFTDOWN" );
        }
    }
    if( keysym.mod & KMOD_CTRL ) {
        switch( keysym.sym ) {
            case SDLK_LEFT:
                return inp_mngr.get_first_char_for_action( "LEFTDOWN" );
            case SDLK_RIGHT:
                return inp_mngr.get_first_char_for_action( "RIGHTUP" );
            case SDLK_UP:
                return inp_mngr.get_first_char_for_action( "LEFTUP" );
            case SDLK_DOWN:
                return inp_mngr.get_first_char_for_action( "RIGHTDOWN" );
        }
    }
    return std::nullopt;
}

std::optional<int> resolve_diag_mode3( const CataKeysym &keysym )
{
    if( keysym.mod & KMOD_SHIFT ) {
        if( keysym.sym == SDLK_LEFT ) {
            return inp_mngr.get_first_char_for_action( "LEFTUP" );
        }
        if( keysym.sym == SDLK_RIGHT ) {
            return inp_mngr.get_first_char_for_action( "RIGHTUP" );
        }
    }
    if( keysym.mod & KMOD_CTRL ) {
        if( keysym.sym == SDLK_LEFT ) {
            return inp_mngr.get_first_char_for_action( "LEFTDOWN" );
        }
        if( keysym.sym == SDLK_RIGHT ) {
            return inp_mngr.get_first_char_for_action( "RIGHTDOWN" );
        }
    }
    return std::nullopt;
}

std::optional<int> resolve_diag_mode4( const CataKeysym &keysym )
{
    if( !( keysym.mod & KMOD_SHIFT ) && !( keysym.mod & KMOD_CTRL ) ) {
        return std::nullopt;
    }
    const int count = IsScancodePressed( SDL_SCANCODE_LEFT )
                      + IsScancodePressed( SDL_SCANCODE_RIGHT )
                      + IsScancodePressed( SDL_SCANCODE_UP )
                      + IsScancodePressed( SDL_SCANCODE_DOWN );
    if( count == 0 ) {
        return std::nullopt;
    }
    if( count != 2 ) {
        return 0;
    }
    if( keysym.sym == SDLK_LEFT || keysym.sym == SDLK_RIGHT ) {
        const char *up_act = keysym.sym == SDLK_LEFT ? "LEFTUP" : "RIGHTUP";
        const char *down_act = keysym.sym == SDLK_LEFT ? "LEFTDOWN" : "RIGHTDOWN";
        if( IsScancodePressed( SDL_SCANCODE_UP ) ) {
            return inp_mngr.get_first_char_for_action( up_act );
        }
        if( IsScancodePressed( SDL_SCANCODE_DOWN ) ) {
            return inp_mngr.get_first_char_for_action( down_act );
        }
        return 0;
    }
    if( keysym.sym == SDLK_UP || keysym.sym == SDLK_DOWN ) {
        const char *left_act = keysym.sym == SDLK_UP ? "LEFTUP" : "LEFTDOWN";
        const char *right_act = keysym.sym == SDLK_UP ? "RIGHTUP" : "RIGHTDOWN";
        if( IsScancodePressed( SDL_SCANCODE_LEFT ) ) {
            return inp_mngr.get_first_char_for_action( left_act );
        }
        if( IsScancodePressed( SDL_SCANCODE_RIGHT ) ) {
            return inp_mngr.get_first_char_for_action( right_act );
        }
        return 0;
    }
    return std::nullopt;
}

int sdl_keypad_scancode_to_keycode( const SDL_Scancode scancode )
{
    static constexpr std::array<std::pair<SDL_Scancode, int>, 16> k_map = {{
            { SDL_SCANCODE_KP_DIVIDE, keycode::kp_divide },
            { SDL_SCANCODE_KP_MULTIPLY, keycode::kp_multiply },
            { SDL_SCANCODE_KP_MINUS, keycode::kp_minus },
            { SDL_SCANCODE_KP_PLUS, keycode::kp_plus },
            { SDL_SCANCODE_KP_ENTER, keycode::kp_enter },
            { SDL_SCANCODE_KP_1, keycode::kp_1 },
            { SDL_SCANCODE_KP_2, keycode::kp_2 },
            { SDL_SCANCODE_KP_3, keycode::kp_3 },
            { SDL_SCANCODE_KP_4, keycode::kp_4 },
            { SDL_SCANCODE_KP_5, keycode::kp_5 },
            { SDL_SCANCODE_KP_6, keycode::kp_6 },
            { SDL_SCANCODE_KP_7, keycode::kp_7 },
            { SDL_SCANCODE_KP_8, keycode::kp_8 },
            { SDL_SCANCODE_KP_9, keycode::kp_9 },
            { SDL_SCANCODE_KP_0, keycode::kp_0 },
            { SDL_SCANCODE_KP_PERIOD, keycode::kp_period },
        }
    };
    for( const auto &[sc, kc] : k_map ) {
        if( sc == scancode ) {
            return kc;
        }
    }
    return 0;
}

#if !defined(EMSCRIPTEN)
std::optional<uint32_t> android_touch_wait_ms( const uint32_t now )
{
#if defined(__ANDROID__)
    touch_timers t;
    t.now = now;
    t.initial_delay = static_cast<uint32_t>( get_option<int>( "ANDROID_INITIAL_DELAY" ) );
    t.finger_down_time = finger_down_time;
    t.finger_repeat_time = finger_repeat_time;
    t.finger_repeat_delay = finger_repeat_delay;
    t.last_tap_time = last_tap_time;
    t.back_down_time = ac_back_down_time;
    t.back_toggle_handled = quick_shortcuts_toggle_handled;
    t.quick_shortcut_touch = is_quick_shortcut_touch;
    t.multi_finger_touch = is_two_finger_touch || is_three_finger_touch;
    t.last_present = lastupdate;
    t.present_interval = ccb::frame_clock::present_interval_ms();
    return touch_wait_ms( t );
#else
    static_cast<void>( now );
    return std::nullopt;
#endif
}

int input_wait_ms( const std::optional<uint32_t> &input_ms )
{
    const uint32_t now = static_cast<uint32_t>( ccb::frame_clock::monotonic_now_ms() );
    input_wait_state s;
    s.input_ms = input_ms;
    if( needupdate ) {
        s.present_ms = ccb::frame_clock::ms_until_present_due();
    }
    s.platform_ms = android_touch_wait_ms( now );
#if defined(SDL_SOUND)
    s.sound_ms = sfx::queued_sound_wait_ms();
#endif
    return input_wait_timeout_ms( s );
}

std::optional<input_event> try_poll_dev_bridge_key( int &previously_pressed_key )
{
    if( !dev_bridge::is_active() ) {
        return std::nullopt;
    }
    dev_bridge::on_wait_poll_boundary();
    dev_bridge::pump_main_thread();
    input_event injected;
    if( dev_bridge::try_pop_injected_key( injected ) ) {
        previously_pressed_key = injected.get_first_input();
        input_replay::on_record( injected );
        return injected;
    }
    return std::nullopt;
}

std::optional<input_event> wait_for_native_input_event(
    int &previously_pressed_key, const uint32_t wait_origin_ms )
{
    if( inputdelay < 0 ) {
        CheckMessages();
        while( last_input.type == input_event_t::error ) {
            if( const std::optional<input_event> inj = try_poll_dev_bridge_key( previously_pressed_key ) ) {
                return inj;
            }
            const std::optional<uint32_t> slice = dev_bridge::is_active()
                                                  ? std::optional<uint32_t>( 25U )
                                                  : std::nullopt;
            const bool prof_on = ccb::frame_profiler::profiler().enabled();
            const int64_t wait_start_us = prof_on ? ccb::frame_clock::monotonic_now_us() : 0;
            WaitForEvent( input_wait_ms( slice ) );
            if( prof_on ) {
                ccb::frame_profiler::profiler().record_idle_sleep_ms(
                    static_cast<double>( ccb::frame_clock::monotonic_now_us() - wait_start_us ) / 1000.0 );
            }
            CheckMessages();
        }
        return std::nullopt;
    }
    if( inputdelay > 0 ) {
        const uint32_t starttime = wait_origin_ms;
        const uint32_t timeout = static_cast<uint32_t>( inputdelay );
        CheckMessages();
        while( last_input.type == input_event_t::error ) {
            if( const std::optional<input_event> inj = try_poll_dev_bridge_key( previously_pressed_key ) ) {
                return inj;
            }
            const uint32_t left = ms_until_elapsed_reaches(
                                      starttime,
                                      static_cast<uint32_t>( ccb::frame_clock::monotonic_now_ms() ),
                                      timeout );
            if( left == 0 ) {
                last_input.type = input_event_t::timeout;
                break;
            }
            const uint32_t wait_slice = dev_bridge::is_active() ? std::min<uint32_t>( left, 25U ) : left;
            const bool prof_on = ccb::frame_profiler::profiler().enabled();
            const int64_t wait_start_us = prof_on ? ccb::frame_clock::monotonic_now_us() : 0;
            WaitForEvent( input_wait_ms( wait_slice ) );
            if( prof_on ) {
                ccb::frame_profiler::profiler().record_idle_sleep_ms(
                    static_cast<double>( ccb::frame_clock::monotonic_now_us() - wait_start_us ) / 1000.0 );
            }
            CheckMessages();
        }
        return std::nullopt;
    }
    CheckMessages();
    return std::nullopt;
}
#else
void wait_for_emscripten_input_event()
{
    if( inputdelay < 0 ) {
        do {
            CheckMessages();
            if( last_input.type != input_event_t::error ) {
                break;
            }
            SDL_Delay( 1 );
        } while( last_input.type == input_event_t::error );
    } else if( inputdelay > 0 ) {
        const uint32_t starttime = static_cast<uint32_t>( ccb::frame_clock::monotonic_now_ms() );
        bool timedout = false;
        do {
            CheckMessages();
            const uint32_t endtime = static_cast<uint32_t>( ccb::frame_clock::monotonic_now_ms() );
            if( last_input.type != input_event_t::error ) {
                break;
            }
            SDL_Delay( 1 );
            timedout = endtime >= starttime + inputdelay;
            if( timedout ) {
                last_input.type = input_event_t::timeout;
            }
        } while( !timedout );
    } else {
        CheckMessages();
    }
}
#endif

} // namespace

namespace sdltiles_shared
{

void begin_alt_code()
{
    alt_buffer = 0;
    alt_down = true;
}

bool add_alt_code( const char c )
{
    if( alt_down && c >= '0' && c <= '9' ) {
        alt_buffer = alt_buffer * 10 + ( c - '0' );
        return true;
    }
    return false;
}

int end_alt_code()
{
    alt_down = false;
    return alt_buffer;
}

int sdl_keysym_to_curses( const CataKeysym &keysym )
{
    const std::string diag_mode = get_option<std::string>( "DIAG_MOVE_WITH_MODIFIERS_MODE" );
    if( diag_mode == "mode1" ) {
        if( ( keysym.mod & KMOD_CTRL ) && sdl_keycode_is_arrow( keysym.sym ) ) {
            return handle_arrow_combo( keysym.sym );
        }
        end_arrow_combo();
    } else if( diag_mode == "mode2" ) {
        if( const std::optional<int> r = resolve_diag_mode2( keysym ) ) {
            return *r;
        }
    } else if( diag_mode == "mode3" ) {
        if( const std::optional<int> r = resolve_diag_mode3( keysym ) ) {
            return *r;
        }
    } else if( diag_mode == "mode4" ) {
        if( const std::optional<int> r = resolve_diag_mode4( keysym ) ) {
            return *r;
        }
    }

    if( ( keysym.mod & KMOD_CTRL ) && keysym.sym >= 'a' && keysym.sym <= 'z' ) {
        return keysym.sym - 'a' + '\1';
    }
    if( keysym.sym == SDLK_RALT || keysym.sym == SDLK_LALT ) {
        begin_alt_code();
        return -1;
    }
    if( keysym.sym == SDLK_TAB ) {
        return ( keysym.mod & KMOD_SHIFT ) ? KEY_BTAB : '\t';
    }
    static constexpr std::array<std::pair<SDL_Keycode, int>, 30> k_curses_map = {{
            { SDLK_KP_ENTER, KEY_ENTER }, { SDLK_RETURN, '\n' }, { SDLK_RETURN2, '\n' },
            { SDLK_BACKSPACE, KEY_BACKSPACE }, { SDLK_KP_BACKSPACE, KEY_BACKSPACE },
            { SDLK_DELETE, KEY_DC }, { SDLK_ESCAPE, KEY_ESCAPE },
            { SDLK_LEFT, KEY_LEFT }, { SDLK_RIGHT, KEY_RIGHT },
            { SDLK_UP, KEY_UP }, { SDLK_DOWN, KEY_DOWN },
            { SDLK_PAGEUP, KEY_PPAGE }, { SDLK_PAGEDOWN, KEY_NPAGE },
            { SDLK_HOME, KEY_HOME }, { SDLK_END, KEY_END },
            { SDLK_F1, KEY_F( 1 ) }, { SDLK_F2, KEY_F( 2 ) }, { SDLK_F3, KEY_F( 3 ) },
            { SDLK_F4, KEY_F( 4 ) }, { SDLK_F5, KEY_F( 5 ) }, { SDLK_F6, KEY_F( 6 ) },
            { SDLK_F7, KEY_F( 7 ) }, { SDLK_F8, KEY_F( 8 ) }, { SDLK_F9, KEY_F( 9 ) },
            { SDLK_F10, KEY_F( 10 ) }, { SDLK_F11, KEY_F( 11 ) }, { SDLK_F12, KEY_F( 12 ) },
            { SDLK_F13, KEY_F( 13 ) }, { SDLK_F14, KEY_F( 14 ) }, { SDLK_F15, KEY_F( 15 ) },
        }
    };
    for( const auto &[sdlk, curses_key] : k_curses_map ) {
        if( sdlk == keysym.sym ) {
            return curses_key;
        }
    }
    return 0;
}

input_event sdl_keysym_to_keycode_evt( const CataKeysym &keysym )
{
    switch( keysym.sym ) {
        case SDLK_LCTRL:
        case SDLK_LSHIFT:
        case SDLK_LALT:
        case SDLK_RCTRL:
        case SDLK_RSHIFT:
        case SDLK_RALT:
            return input_event();
    }

    input_event evt;
    evt.type = input_event_t::keyboard_code;
    if( keysym.mod & KMOD_CTRL ) {
        evt.modifiers.emplace( keymod_t::ctrl );
    }
    if( keysym.mod & KMOD_ALT ) {
        evt.modifiers.emplace( keymod_t::alt );
    }
    if( keysym.mod & KMOD_SHIFT ) {
        evt.modifiers.emplace( keymod_t::shift );
    }
    const int keypad_keycode = sdl_keypad_scancode_to_keycode( keysym.scancode );
    evt.sequence.emplace_back( keypad_keycode ? keypad_keycode : keysym.sym );
    return evt;
}

void draw_gamepad_radial_menu()
{
    if( !gamepad::is_active() || !gamepad::is_alt_held() ) {
        return;
    }
    int stick_idx = -1;
    gamepad::direction selected_dir = gamepad::direction::NONE;
    if( gamepad::is_radial_left_open() ) {
        stick_idx = 0;
        selected_dir = gamepad::get_radial_left_direction();
    } else if( gamepad::is_radial_right_open() ) {
        stick_idx = 1;
        selected_dir = gamepad::get_radial_right_direction();
    }
    if( stick_idx == -1 ) {
        return;
    }
    input_context *ctxt = input_context::input_context_stack.back();
    if( !ctxt ) {
        return;
    }
    int w = 0;
    int h = 0;
    GetRendererOutputSize( renderer, &w, &h );
    SetRenderDrawBlendMode( renderer, SDL_BLENDMODE_BLEND );
    geometry->rect( renderer, { 0, 0, w, h }, { 0, 0, 0, 150 } );
    SetRenderDrawBlendMode( renderer, SDL_BLENDMODE_NONE );

    const point center( w / 2, h / 2 );
    const float radius = h * 0.8f / 2.0f;
    const float text_scale = static_cast<float>( h ) / 720.0f;
    RenderSetScale( renderer, text_scale, text_scale );

    static const std::vector<gamepad::direction> directions = {
        gamepad::direction::N, gamepad::direction::NE, gamepad::direction::E,
        gamepad::direction::SE, gamepad::direction::S, gamepad::direction::SW,
        gamepad::direction::W, gamepad::direction::NW
    };
    for( size_t i = 0; i < directions.size(); ++i ) {
        const gamepad::direction dir = directions[i];
        const int joy_code = gamepad::direction_to_radial_joy( dir, stick_idx );
        const std::string &action = ctxt->input_to_action( input_event( joy_code,
                                    input_event_t::gamepad ) );
        std::string label = action == "ERROR" ? "None" : ctxt->get_action_name( action );
        if( label.empty() ) {
            label = "None";
        }
        const float angle = i * ( 2.0f * M_PI / 8.0f );
        const float target_x = center.x + radius * std::sin( angle );
        const float target_y = center.y - radius * std::cos( angle );
        const point draw( static_cast<int>( target_x / text_scale ) - ( font->width * utf8_width(
                              label ) / 2 ),
                          static_cast<int>( target_y / text_scale ) - ( font->height / 2 ) );
        font->OutputChar( renderer, label, draw, dir == selected_dir ? 11 : 15, 1.0f );
    }
    RenderSetScale( renderer, 1.0f, 1.0f );
}

void focus_aware_start_text_input()
{
    if( IsTextInputActive( sdltiles_shared::window.get() ) ) {
        return;
    }
#if defined(__ANDROID__)
    StartTextInput( sdltiles_shared::window.get() );
#else
    if( !window_focus && sdltiles_shared::window &&
        ( SDL_GetWindowFlags( sdltiles_shared::window.get() ) & SDL_WINDOW_INPUT_FOCUS ) != 0 ) {
        window_focus = true;
    }
    if( window_focus ) {
        StartTextInput( sdltiles_shared::window.get() );
    } else {
        text_input_active_when_regaining_focus = true;
    }
#endif
}

void focus_aware_stop_text_input()
{
#if defined(__ANDROID__)
    StopTextInput( sdltiles_shared::window.get() );
#else
    if( window_focus ) {
        if( IsTextInputActive( sdltiles_shared::window.get() ) ) {
            StopTextInput( sdltiles_shared::window.get() );
        }
    } else {
        text_input_active_when_regaining_focus = false;
    }
#endif
}

input_event sdl_mouse_button_to_input_event( const Uint8 button, const bool down )
{
    switch( button ) {
        case SDL_BUTTON_LEFT:
            return input_event( down ? MouseInput::LeftButtonPressed
                                : MouseInput::LeftButtonReleased, input_event_t::mouse );
        case SDL_BUTTON_RIGHT:
            return input_event( down ? MouseInput::RightButtonPressed
                                : MouseInput::RightButtonReleased, input_event_t::mouse );
        case SDL_BUTTON_X1:
            return input_event( down ? MouseInput::X1ButtonPressed
                                : MouseInput::X1ButtonReleased, input_event_t::mouse );
        case SDL_BUTTON_X2:
            return input_event( down ? MouseInput::X2ButtonPressed
                                : MouseInput::X2ButtonReleased, input_event_t::mouse );
        default:
            return input_event();
    }
}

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

} // namespace sdltiles_shared

void input_manager::set_timeout( const int delay )
{
    input_timeout = delay;
    inputdelay = delay;
}

void input_manager::pump_events()
{
    if( test_mode ) {
        return;
    }
    static std::chrono::steady_clock::time_point last_pump{};
    const auto now = std::chrono::steady_clock::now();
    if( last_pump.time_since_epoch().count() != 0 &&
        now - last_pump < std::chrono::milliseconds( 16 ) ) {
        return;
    }
    last_pump = now;
    CheckMessages();
    last_input = input_event();
    previously_pressed_key = 0;
}

namespace dev_bridge
{
std::vector<std::string> capture_curses_screen_text()
{
    std::vector<std::string> lines;
    const cata_cursesport::WINDOW *const w = catacurses::stdscr.get<cata_cursesport::WINDOW>();
    if( w == nullptr ) {
        return lines;
    }
    lines.reserve( w->line.size() );
    for( const cata_cursesport::curseline &cl : w->line ) {
        std::string row;
        for( const cata_cursesport::cursecell &cell : cl.chars ) {
            row += cell.ch.empty() ? " " : cell.ch;
        }
        while( !row.empty() && row.back() == ' ' ) {
            row.pop_back();
        }
        lines.push_back( std::move( row ) );
    }
    return lines;
}
} // namespace dev_bridge

input_event input_manager::get_input_event( const keyboard_mode preferred_keyboard_mode )
{
    if( test_mode && !input_replay::is_replaying() ) {
        throw std::runtime_error( "input_manager::get_input_event called in test mode" );
    }
    SDL_PumpEvents();
    drain_renderer_recovery();
#if !defined(__ANDROID__)
    if( renderer_recovery_redraw_pending() ) {
        ui_manager::redraw_invalidated();
    }
#else
    android_service_display_refresh_requests();
#endif

#if !defined(__ANDROID__) && !(defined(TARGET_OS_IPHONE) && TARGET_OS_IPHONE == 1)
    if( actual_keyboard_mode( preferred_keyboard_mode ) == keyboard_mode::keychar ) {
        focus_aware_start_text_input();
    } else {
        focus_aware_stop_text_input();
    }
#else
    ( void ) preferred_keyboard_mode;
#endif

    previously_pressed_key = 0;
    wnoutrefresh( catacurses::stdscr );
    const uint32_t wait_origin_ms = static_cast<uint32_t>( ccb::frame_clock::monotonic_now_ms() );
    if( needupdate ) {
        refresh_display();
    } else if( ui_adaptor::has_imgui() &&
               !( inputdelay == 0 && ccb::sim::prompts::is_gameplay_wait_popup_active() ) ) {
        try_sdl_update();
    }

    if( input_replay::is_replaying() ) {
        const input_event replayed = input_replay::next_event();
        previously_pressed_key = replayed.get_first_input();
        return replayed;
    }
    if( dev_bridge::is_active() ) {
        dev_bridge::on_wait_poll_boundary();
        dev_bridge::pump_main_thread();
        input_event injected;
        if( dev_bridge::try_pop_injected_key( injected ) ) {
            previously_pressed_key = injected.get_first_input();
            input_replay::on_record( injected );
            return injected;
        }
    }

#if defined(EMSCRIPTEN)
    wait_for_emscripten_input_event();
#else
    if( const std::optional<input_event> inj =
            wait_for_native_input_event( previously_pressed_key, wait_origin_ms ) ) {
        return *inj;
    }
#endif

    if( !last_input_has_explicit_mouse_pos ) {
        point raw;
        GetMouseState( &raw.x, &raw.y );
        const SDL_Point buf_pt = window_to_display_buffer_coords( SDL_Point{ raw.x, raw.y } );
        last_input.mouse_pos.x = buf_pt.x;
        last_input.mouse_pos.y = buf_pt.y;
    }
#if defined(__ANDROID__)
    last_input_has_explicit_mouse_pos = false;
#endif
    if( last_input.type == input_event_t::keyboard_char ) {
        previously_pressed_key = last_input.get_first_input();
#if defined(__ANDROID__)
        android_vibrate();
#endif
    }
#if defined(__ANDROID__)
    else if( last_input.type == input_event_t::gamepad ) {
        android_vibrate();
    }
#endif
    input_replay::on_record( last_input );
    return last_input;
}

bool gamepad_available()
{
    return gamepad::is_active();
}

std::optional<tripoint_bub_ms> input_context::get_coordinates( const catacurses::window
        &capture_win_, const point &offset, const bool center_cursor ) const
{
    ( void ) center_cursor;
    if( !coordinate_input_received ) {
        return std::nullopt;
    }
    const catacurses::window &capture_win = capture_win_ ? capture_win_ : game_windows( *g ).w_terrain;
    const window_dimensions dim = get_window_dimensions_for_input( capture_win );
    const point &win_min = dim.window_pos_pixel;
    const point &win_size = dim.window_size_pixel;
    const half_open_rectangle<point> win_bounds( win_min, win_min + win_size );
    if( !win_bounds.contains( coordinate ) ) {
        return std::nullopt;
    }
    const point screen_pos = coordinate - win_min;

    if( use_tiles && g && capture_win == game_windows( *g ).w_terrain ) {
        if( const std::optional<tripoint_bub_ms> tile_3d =
                sdltiles_3d::try_screen_to_tile( coordinate ) ) {
            return tile_3d;
        }
    }
    const bool use_isometric = game_windows( *g ).w_overmap &&
                               capture_win == game_windows( *g ).w_overmap ? false : g->is_tileset_isometric();
    const point_bub_ms p = cata_tiles::screen_to_player(
                               screen_pos, dim.scaled_font_size, win_size,
                               point_bub_ms( offset ), use_isometric );
    return tripoint_bub_ms( p, get_map().get_abs_sub().z() );
}

#endif // TILES
