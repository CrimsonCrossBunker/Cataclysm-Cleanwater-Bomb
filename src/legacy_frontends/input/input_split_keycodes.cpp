#include "legacy_frontends/input/input.h"

#include <string>
#include <utility>
#include <vector>

#include "domains/systems/input_enums.h"
#include "domains/systems/string_formatter.h"
#include "domains/systems/translations.h"
#include "legacy_frontends/curses/cursesdef.h"

static constexpr int char_key_beg = ' ';
static constexpr int char_key_end = '~';

void input_manager::add_keyboard_char_keycode_pair( int ch, const std::string &name )
{
    keyboard_char_keycode_to_keyname[ch] = name;
    keyboard_char_keyname_to_keycode[name] = ch;
}

void input_manager::add_keyboard_code_keycode_pair( const int ch, const std::string &name )
{
    keyboard_code_keycode_to_keyname[ch] = name;
    keyboard_code_keyname_to_keycode[name] = ch;
}

void input_manager::add_gamepad_keycode_pair( int ch, const std::string &name )
{
    gamepad_keycode_to_keyname[ch] = name;
    gamepad_keyname_to_keycode[name] = ch;
}

void input_manager::add_mouse_keycode_pair( const MouseInput mouse_input, const std::string &name )
{
    mouse_keycode_to_keyname[static_cast<int>( mouse_input )] = name;
    mouse_keyname_to_keycode[name] = static_cast<int>( mouse_input );
}

struct input_keycode_init
{

static void init_ascii_ctrl_and_fn_keycodes( input_manager &mgr )
{
    // Between space and tilde, all keys more or less map to themselves(see ASCII table)
    for( char c = char_key_beg; c <= char_key_end; c++ ) {
        const std::string name( 1, c );
        mgr.add_keyboard_char_keycode_pair( c, name );
        mgr.add_keyboard_code_keycode_pair( c, name );
    }

    mgr.add_keyboard_char_keycode_pair( '\t',          translate_marker_context( "key name", "TAB" ) );
    mgr.add_keyboard_char_keycode_pair( KEY_BTAB,      translate_marker_context( "key name", "BACKTAB" ) );
    mgr.add_keyboard_char_keycode_pair( ' ',           translate_marker_context( "key name", "SPACE" ) );
    mgr.add_keyboard_char_keycode_pair( KEY_UP,        translate_marker_context( "key name", "UP" ) );
    mgr.add_keyboard_char_keycode_pair( KEY_DOWN,      translate_marker_context( "key name", "DOWN" ) );
    mgr.add_keyboard_char_keycode_pair( KEY_LEFT,      translate_marker_context( "key name", "LEFT" ) );
    mgr.add_keyboard_char_keycode_pair( KEY_RIGHT,     translate_marker_context( "key name", "RIGHT" ) );
    mgr.add_keyboard_char_keycode_pair( KEY_NPAGE,     translate_marker_context( "key name", "NPAGE" ) );
    mgr.add_keyboard_char_keycode_pair( KEY_PPAGE,     translate_marker_context( "key name", "PPAGE" ) );
    mgr.add_keyboard_char_keycode_pair( KEY_ESCAPE,    translate_marker_context( "key name", "ESC" ) );
    mgr.add_keyboard_char_keycode_pair( KEY_BACKSPACE, translate_marker_context( "key name", "BACKSPACE" ) );
    mgr.add_keyboard_char_keycode_pair( KEY_DC,        translate_marker_context( "key name", "DELETE" ) );
    mgr.add_keyboard_char_keycode_pair( KEY_HOME,      translate_marker_context( "key name", "HOME" ) );
    mgr.add_keyboard_char_keycode_pair( KEY_BREAK,     translate_marker_context( "key name", "BREAK" ) );
    mgr.add_keyboard_char_keycode_pair( KEY_END,       translate_marker_context( "key name", "END" ) );
    mgr.add_keyboard_char_keycode_pair( '\n',          translate_marker_context( "key name", "RETURN" ) );
    mgr.add_keyboard_char_keycode_pair( KEY_ENTER,     translate_marker_context( "key name", "KEYPAD_ENTER" ) );

    for( int c = 0; IS_CTRL_CHAR( c ); c++ ) {
        if( !IS_NAMED_CTRL_CHAR( c ) ) {
            // NOLINTNEXTLINE(cata-translate-string-literal)
            mgr.add_keyboard_char_keycode_pair( c, string_format( "CTRL+%c", c + 64 ) );
        }
    }
    for( int i = F_KEY_NUM_BEG; i <= F_KEY_NUM_END; i++ ) {
        // NOLINTNEXTLINE(cata-translate-string-literal)
        mgr.add_keyboard_char_keycode_pair( KEY_F( i ), string_format( "F%d", i ) );
    }
}

static void init_keyboard_code_keycodes( input_manager &mgr )
{
    static const std::vector<std::pair<int, std::string>> keyboard_code_keycode_pair = {
        { keycode::backspace, translate_marker_context( "key name", "BACKSPACE" ) },
        { keycode::tab,       translate_marker_context( "key name", "TAB" ) },
        { keycode::return_,   translate_marker_context( "key name", "RETURN" ) },
        { keycode::escape,    translate_marker_context( "key name", "ESC" ) },
        { keycode::space,     translate_marker_context( "key name", "SPACE" ) },
        { keycode::f1,        translate_marker_context( "key name", "F1" ) },
        { keycode::f2,        translate_marker_context( "key name", "F2" ) },
        { keycode::f3,        translate_marker_context( "key name", "F3" ) },
        { keycode::f4,        translate_marker_context( "key name", "F4" ) },
        { keycode::f5,        translate_marker_context( "key name", "F5" ) },
        { keycode::f6,        translate_marker_context( "key name", "F6" ) },
        { keycode::f7,        translate_marker_context( "key name", "F7" ) },
        { keycode::f8,        translate_marker_context( "key name", "F8" ) },
        { keycode::f9,        translate_marker_context( "key name", "F9" ) },
        { keycode::f10,       translate_marker_context( "key name", "F10" ) },
        { keycode::f11,       translate_marker_context( "key name", "F11" ) },
        { keycode::f12,       translate_marker_context( "key name", "F12" ) },
        { keycode::ppage,     translate_marker_context( "key name", "PPAGE" ) },
        { keycode::home,      translate_marker_context( "key name", "HOME" ) },
        { keycode::end,       translate_marker_context( "key name", "END" ) },
        { keycode::npage,     translate_marker_context( "key name", "NPAGE" ) },
        { keycode::right,     translate_marker_context( "key name", "RIGHT" ) },
        { keycode::left,      translate_marker_context( "key name", "LEFT" ) },
        { keycode::down,      translate_marker_context( "key name", "DOWN" ) },
        { keycode::up,        translate_marker_context( "key name", "UP" ) },
        { keycode::kp_divide, translate_marker_context( "key name", "KEYPAD_DIVIDE" ) },
        { keycode::kp_multiply, translate_marker_context( "key name", "KEYPAD_MULTIPLY" ) },
        { keycode::kp_minus,  translate_marker_context( "key name", "KEYPAD_MINUS" ) },
        { keycode::kp_plus,   translate_marker_context( "key name", "KEYPAD_PLUS" ) },
        { keycode::kp_enter,  translate_marker_context( "key name", "KEYPAD_ENTER" ) },
        { keycode::kp_1,      translate_marker_context( "key name", "KEYPAD_1" ) },
        { keycode::kp_2,      translate_marker_context( "key name", "KEYPAD_2" ) },
        { keycode::kp_3,      translate_marker_context( "key name", "KEYPAD_3" ) },
        { keycode::kp_4,      translate_marker_context( "key name", "KEYPAD_4" ) },
        { keycode::kp_5,      translate_marker_context( "key name", "KEYPAD_5" ) },
        { keycode::kp_6,      translate_marker_context( "key name", "KEYPAD_6" ) },
        { keycode::kp_7,      translate_marker_context( "key name", "KEYPAD_7" ) },
        { keycode::kp_8,      translate_marker_context( "key name", "KEYPAD_8" ) },
        { keycode::kp_9,      translate_marker_context( "key name", "KEYPAD_9" ) },
        { keycode::kp_0,      translate_marker_context( "key name", "KEYPAD_0" ) },
        { keycode::kp_period, translate_marker_context( "key name", "KEYPAD_PERIOD" ) },
        { keycode::f13,       translate_marker_context( "key name", "F13" ) },
        { keycode::f14,       translate_marker_context( "key name", "F14" ) },
        { keycode::f15,       translate_marker_context( "key name", "F15" ) },
        { keycode::f16,       translate_marker_context( "key name", "F16" ) },
        { keycode::f17,       translate_marker_context( "key name", "F17" ) },
        { keycode::f18,       translate_marker_context( "key name", "F18" ) },
        { keycode::f19,       translate_marker_context( "key name", "F19" ) },
        { keycode::f20,       translate_marker_context( "key name", "F20" ) },
        { keycode::f21,       translate_marker_context( "key name", "F21" ) },
        { keycode::f22,       translate_marker_context( "key name", "F22" ) },
        { keycode::f23,       translate_marker_context( "key name", "F23" ) },
        { keycode::f24,       translate_marker_context( "key name", "F24" ) },
    };
    for( const auto &v : keyboard_code_keycode_pair ) {
        mgr.add_keyboard_code_keycode_pair( v.first, v.second );
    }
}

static void init_gamepad_stick_and_button_keycodes( input_manager &mgr )
{
    for( int i = 0; i <= 30; ++i ) {
        // NOLINTNEXTLINE(cata-translate-string-literal)
        mgr.add_gamepad_keycode_pair( JOY_0 + i, translate_marker_context( "key name", std::to_string( i ).c_str() ) );
    }
    static const std::vector<std::pair<int, std::string>> gamepad_pairs = {
        { JOY_LS_LEFT,       translate_marker_context( "key name", "LS_LEFT" ) },
        { JOY_LS_RIGHT,      translate_marker_context( "key name", "LS_RIGHT" ) },
        { JOY_LS_UP,         translate_marker_context( "key name", "LS_UP" ) },
        { JOY_LS_DOWN,       translate_marker_context( "key name", "LS_DOWN" ) },
        { JOY_LS_UP_LEFT,    translate_marker_context( "key name", "LS_UP_LEFT" ) },
        { JOY_LS_DOWN_LEFT,  translate_marker_context( "key name", "LS_DOWN_LEFT" ) },
        { JOY_LS_UP_RIGHT,   translate_marker_context( "key name", "LS_UP_RIGHT" ) },
        { JOY_LS_DOWN_RIGHT, translate_marker_context( "key name", "LS_DOWN_RIGHT" ) },
        { JOY_RS_LEFT,       translate_marker_context( "key name", "RS_LEFT" ) },
        { JOY_RS_RIGHT,      translate_marker_context( "key name", "RS_RIGHT" ) },
        { JOY_RS_UP,         translate_marker_context( "key name", "RS_UP" ) },
        { JOY_RS_DOWN,       translate_marker_context( "key name", "RS_DOWN" ) },
        { JOY_RS_UP_LEFT,    translate_marker_context( "key name", "RS_UP_LEFT" ) },
        { JOY_RS_DOWN_LEFT,  translate_marker_context( "key name", "RS_DOWN_LEFT" ) },
        { JOY_RS_UP_RIGHT,   translate_marker_context( "key name", "RS_UP_RIGHT" ) },
        { JOY_RS_DOWN_RIGHT, translate_marker_context( "key name", "RS_DOWN_RIGHT" ) },
        { JOY_A,             translate_marker_context( "key name", "A" ) },
        { JOY_B,             translate_marker_context( "key name", "B" ) },
        { JOY_X,             translate_marker_context( "key name", "X" ) },
        { JOY_Y,             translate_marker_context( "key name", "Y" ) },
        { JOY_LB,            translate_marker_context( "key name", "LB" ) },
        { JOY_RB,            translate_marker_context( "key name", "RB" ) },
        { JOY_LT,            translate_marker_context( "key name", "LT" ) },
        { JOY_RT,            translate_marker_context( "key name", "RT" ) },
        { JOY_LS,            translate_marker_context( "key name", "LS" ) },
        { JOY_RS,            translate_marker_context( "key name", "RS" ) },
        { JOY_UP,            translate_marker_context( "key name", "UP" ) },
        { JOY_DOWN,          translate_marker_context( "key name", "DOWN" ) },
        { JOY_LEFT,          translate_marker_context( "key name", "LEFT" ) },
        { JOY_RIGHT,         translate_marker_context( "key name", "RIGHT" ) },
        { JOY_START,         translate_marker_context( "key name", "START" ) },
        { JOY_BACK,          translate_marker_context( "key name", "BACK" ) },
        { JOY_ALT_A,         translate_marker_context( "key name", "ALT_A" ) },
        { JOY_ALT_B,         translate_marker_context( "key name", "ALT_B" ) },
        { JOY_ALT_X,         translate_marker_context( "key name", "ALT_X" ) },
        { JOY_ALT_Y,         translate_marker_context( "key name", "ALT_Y" ) },
        { JOY_ALT_RB,        translate_marker_context( "key name", "ALT_RB" ) },
        { JOY_ALT_LB,        translate_marker_context( "key name", "ALT_LB" ) },
        { JOY_ALT_RT,        translate_marker_context( "key name", "ALT_RT" ) },
        { JOY_ALT_LS,        translate_marker_context( "key name", "ALT_LS" ) },
        { JOY_ALT_RS,        translate_marker_context( "key name", "ALT_RS" ) },
        { JOY_ALT_UP,        translate_marker_context( "key name", "ALT_UP" ) },
        { JOY_ALT_DOWN,      translate_marker_context( "key name", "ALT_DOWN" ) },
        { JOY_ALT_LEFT,      translate_marker_context( "key name", "ALT_LEFT" ) },
        { JOY_ALT_RIGHT,     translate_marker_context( "key name", "ALT_RIGHT" ) },
        { JOY_ALT_START,     translate_marker_context( "key name", "ALT_START" ) },
        { JOY_ALT_BACK,      translate_marker_context( "key name", "ALT_BACK" ) },
        { JOY_L_RADIAL_N,    translate_marker_context( "key name", "L_RADIAL_N" ) },
        { JOY_L_RADIAL_NE,   translate_marker_context( "key name", "L_RADIAL_NE" ) },
        { JOY_L_RADIAL_E,    translate_marker_context( "key name", "L_RADIAL_E" ) },
        { JOY_L_RADIAL_SE,   translate_marker_context( "key name", "L_RADIAL_SE" ) },
        { JOY_L_RADIAL_S,    translate_marker_context( "key name", "L_RADIAL_S" ) },
        { JOY_L_RADIAL_SW,   translate_marker_context( "key name", "L_RADIAL_SW" ) },
        { JOY_L_RADIAL_W,    translate_marker_context( "key name", "L_RADIAL_W" ) },
        { JOY_L_RADIAL_NW,   translate_marker_context( "key name", "L_RADIAL_NW" ) },
        { JOY_R_RADIAL_N,    translate_marker_context( "key name", "R_RADIAL_N" ) },
        { JOY_R_RADIAL_NE,   translate_marker_context( "key name", "R_RADIAL_NE" ) },
        { JOY_R_RADIAL_E,    translate_marker_context( "key name", "R_RADIAL_E" ) },
        { JOY_R_RADIAL_SE,   translate_marker_context( "key name", "R_RADIAL_SE" ) },
        { JOY_R_RADIAL_S,    translate_marker_context( "key name", "R_RADIAL_S" ) },
        { JOY_R_RADIAL_SW,   translate_marker_context( "key name", "R_RADIAL_SW" ) },
        { JOY_R_RADIAL_W,    translate_marker_context( "key name", "R_RADIAL_W" ) },
        { JOY_R_RADIAL_NW,   translate_marker_context( "key name", "R_RADIAL_NW" ) },
    };
    for( const auto &p : gamepad_pairs ) {
        mgr.add_gamepad_keycode_pair( p.first, p.second );
    }
}

static void init_mouse_keycodes( input_manager &mgr )
{
    mgr.add_mouse_keycode_pair( MouseInput::LeftButtonPressed,
                                translate_marker_context( "key name", "MOUSE_LEFT_PRESSED" ) );
    mgr.add_mouse_keycode_pair( MouseInput::LeftButtonReleased,
                                translate_marker_context( "key name", "MOUSE_LEFT" ) );
    mgr.add_mouse_keycode_pair( MouseInput::RightButtonPressed,
                                translate_marker_context( "key name", "MOUSE_RIGHT_PRESSED" ) );
    mgr.add_mouse_keycode_pair( MouseInput::RightButtonReleased,
                                translate_marker_context( "key name", "MOUSE_RIGHT" ) );
    mgr.add_mouse_keycode_pair( MouseInput::ScrollWheelUp,
                                translate_marker_context( "key name", "SCROLL_UP" ) );
    mgr.add_mouse_keycode_pair( MouseInput::ScrollWheelDown,
                                translate_marker_context( "key name", "SCROLL_DOWN" ) );
    mgr.add_mouse_keycode_pair( MouseInput::Move,
                                translate_marker_context( "key name", "MOUSE_MOVE" ) );
    mgr.add_mouse_keycode_pair( MouseInput::X1ButtonPressed,
                                translate_marker_context( "key name", "MOUSE_BACK_PRESSED" ) );
    mgr.add_mouse_keycode_pair( MouseInput::X1ButtonReleased,
                                translate_marker_context( "key name", "MOUSE_BACK" ) );
    mgr.add_mouse_keycode_pair( MouseInput::X2ButtonPressed,
                                translate_marker_context( "key name", "MOUSE_FORWARD_PRESSED" ) );
    mgr.add_mouse_keycode_pair( MouseInput::X2ButtonReleased,
                                translate_marker_context( "key name", "MOUSE_FORWARD" ) );
}

};

void input_manager::init_keycode_mapping()
{
    input_keycode_init::init_ascii_ctrl_and_fn_keycodes( *this );
    input_keycode_init::init_keyboard_code_keycodes( *this );
    input_keycode_init::init_gamepad_stick_and_button_keycodes( *this );
    input_keycode_init::init_mouse_keycodes( *this );
}
