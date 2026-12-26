#pragma once
#ifndef CATA_SRC_LEGACY_FRONTENDS_SDL_ANDROID_KEY_PARSE_H
#define CATA_SRC_LEGACY_FRONTENDS_SDL_ANDROID_KEY_PARSE_H

#include <optional>
#include <string>
#include <string_view>

#include "domains/systems/catacharset.h"
#include "domains/systems/input_enums.h"
#include "legacy_frontends/input/input.h"

namespace sdltiles_shared
{

inline std::optional<int> parse_android_function_key( const std::string_view text )
{
    if( text.size() < 2 || text.size() > 3 ) {
        return std::nullopt;
    }
    if( text[0] != 'F' && text[0] != 'f' ) {
        return std::nullopt;
    }
    if( text[1] == '0' ) {
        return std::nullopt;
    }
    int num = 0;
    for( size_t i = 1; i < text.size(); ++i ) {
        const char c = text[i];
        if( c < '0' || c > '9' ) {
            return std::nullopt;
        }
        num = num * 10 + ( c - '0' );
    }
    if( num < 1 || num > 12 ) {
        return std::nullopt;
    }
    return KEY_F( num );
}

inline int parse_android_key_code( const std::string &text )
{
    if( text.empty() ) {
        return -1;
    }
    if( const std::optional<int> fkey = parse_android_function_key( text ) ) {
        return *fkey;
    }
    return static_cast<int>( UTF8_getch( text ) );
}

inline std::optional<input_event> parse_android_extra_button_event( const std::string &text )
{
    if( text.empty() ) {
        return std::nullopt;
    }
    if( const std::optional<int> fkey = parse_android_function_key( text ) ) {
        return input_event( *fkey, input_event_t::keyboard_char );
    }
    input_event event( static_cast<int>( UTF8_getch( text ) ), input_event_t::keyboard_char );
    event.text = text;
    return event;
}

} // namespace sdltiles_shared

#endif // CATA_SRC_LEGACY_FRONTENDS_SDL_ANDROID_KEY_PARSE_H
