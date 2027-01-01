#include "legacy_frontends/sdl/sdltiles_internal.h"

#if defined(TILES)

#include <array>
#include <set>
#include <string>
#include <utility>

#include "domains/systems/input_enums.h"
#include "domains/systems/options.h"
#include "legacy_frontends/input/input.h"

namespace
{

bool is_modifier_key( const SDL_Keycode sym )
{
    return sym == SDLK_LCTRL || sym == SDLK_RCTRL ||
           sym == SDLK_LSHIFT || sym == SDLK_RSHIFT ||
           sym == SDLK_LALT || sym == SDLK_RALT;
}

bool is_numpad_digit( const SDL_Scancode scancode )
{
    return scancode >= SDL_SCANCODE_KP_1 && scancode <= SDL_SCANCODE_KP_0;
}

bool is_diag_arrow( const SDL_Keycode sym )
{
    return sym == SDLK_LEFT || sym == SDLK_RIGHT || sym == SDLK_UP || sym == SDLK_DOWN;
}

bool is_shift_bindable_special( const SDL_Keycode sym )
{
    if( is_diag_arrow( sym ) || sym == SDLK_HOME || sym == SDLK_END ||
        sym == SDLK_PAGEUP || sym == SDLK_PAGEDOWN || sym == SDLK_DELETE ||
        sym == SDLK_SPACE ) {
        return true;
    }
    return ( sym >= SDLK_F1 && sym <= SDLK_F12 ) ||
           sym == SDLK_F13 || sym == SDLK_F14 || sym == SDLK_F15;
}

int map_special_curses_key( const SDL_Keycode sym )
{
    static constexpr std::array<std::pair<SDL_Keycode, int>, 30> k_curses_map = {{
            { SDLK_KP_ENTER, KEY_ENTER }, { SDLK_RETURN, '\n' }, { SDLK_RETURN2, '\n' },
            { SDLK_BACKSPACE, KEY_BACKSPACE }, { SDLK_KP_BACKSPACE, KEY_BACKSPACE },
            { SDLK_DELETE, KEY_DC }, { SDLK_ESCAPE, KEY_ESCAPE },
            { SDLK_LEFT, KEY_LEFT }, { SDLK_RIGHT, KEY_RIGHT },
            { SDLK_UP, KEY_UP }, { SDLK_DOWN, KEY_DOWN },
            { SDLK_PAGEUP, KEY_PPAGE }, { SDLK_PAGEDOWN, KEY_NPAGE },
            { SDLK_HOME, KEY_HOME }, { SDLK_END, KEY_END },
            { SDLK_TAB, '\t' },
            { SDLK_F1, KEY_F( 1 ) }, { SDLK_F2, KEY_F( 2 ) }, { SDLK_F3, KEY_F( 3 ) },
            { SDLK_F4, KEY_F( 4 ) }, { SDLK_F5, KEY_F( 5 ) }, { SDLK_F6, KEY_F( 6 ) },
            { SDLK_F7, KEY_F( 7 ) }, { SDLK_F8, KEY_F( 8 ) }, { SDLK_F9, KEY_F( 9 ) },
            { SDLK_F10, KEY_F( 10 ) }, { SDLK_F11, KEY_F( 11 ) }, { SDLK_F12, KEY_F( 12 ) },
            { SDLK_F13, KEY_F( 13 ) }, { SDLK_F14, KEY_F( 14 ) }, { SDLK_F15, KEY_F( 15 ) },
        }
    };
    for( const auto &[sdlk, curses_key] : k_curses_map ) {
        if( sdlk == sym ) {
            return curses_key;
        }
    }
    return 0;
}

std::set<keymod_t> collect_keymods( const uint16_t mod )
{
    std::set<keymod_t> mods;
    if( mod & KMOD_CTRL ) {
        mods.emplace( keymod_t::ctrl );
    }
    if( mod & KMOD_ALT ) {
        mods.emplace( keymod_t::alt );
    }
    if( mod & KMOD_SHIFT ) {
        mods.emplace( keymod_t::shift );
    }
    return mods;
}

} // namespace

namespace sdltiles_shared
{

input_event sdl_keysym_to_keychar_evt( const CataKeysym &keysym )
{
    const bool has_ctrl = ( keysym.mod & KMOD_CTRL ) != 0;
    const bool has_alt = ( keysym.mod & KMOD_ALT ) != 0;
    const bool has_shift = ( keysym.mod & KMOD_SHIFT ) != 0;

    if( keysym.sym == SDLK_RALT || keysym.sym == SDLK_LALT ) {
        begin_alt_code();
        return input_event();
    }
    if( is_modifier_key( keysym.sym ) ) {
        return input_event();
    }

    // Preserve DIAG_MOVE_WITH_MODIFIERS_MODE when enabled on arrow keys.
    if( ( has_ctrl || has_shift ) && is_diag_arrow( keysym.sym ) &&
        get_option<std::string>( "DIAG_MOVE_WITH_MODIFIERS_MODE" ) != "none" ) {
        const int lc = sdl_keysym_to_curses( keysym );
        return lc > 0 ? input_event( lc, input_event_t::keyboard_char ) : input_event();
    }

    // Preserve Alt+Numpad Unicode code entry.
    if( has_alt && !has_ctrl && !has_shift && is_numpad_digit( keysym.scancode ) ) {
        return input_event();
    }

    // Preserve legacy CTRL+a..z encodings (except i/j which collide with TAB/RETURN).
    if( has_ctrl && !has_alt && !has_shift && keysym.sym >= 'a' && keysym.sym <= 'z' &&
        keysym.sym != 'i' && keysym.sym != 'j' ) {
        const int lc = sdl_keysym_to_curses( keysym );
        return lc > 0 ? input_event( lc, input_event_t::keyboard_char ) : input_event();
    }

    const bool emit_modified_combo = has_ctrl || has_alt ||
                                     ( has_shift && is_shift_bindable_special( keysym.sym ) );
    if( emit_modified_combo ) {
        const int mapped = ( keysym.sym >= ' ' && keysym.sym <= '~' ) ?
                           static_cast<int>( keysym.sym ) :
                           map_special_curses_key( keysym.sym );
        if( mapped > 0 ) {
            return input_event( collect_keymods( keysym.mod ), mapped, input_event_t::keyboard_char );
        }
    }

    const int lc = sdl_keysym_to_curses( keysym );
    if( lc <= 0 || add_alt_code( lc ) ) {
        return input_event();
    }
    return input_event( lc, input_event_t::keyboard_char );
}

} // namespace sdltiles_shared

#endif // TILES
