#include "domains/systems/json.h"
#include "domains/systems/json_internal.h"

#include <algorithm>
#include <array>
#include <bitset>
#include <charconv>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <istream>
#include <iterator>
#include <locale>
#include <ostream>
#include <sstream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>


json_error_output_colors_t json_error_output_colors = json_error_output_colors_t::unset;

// JSON parsing and serialization tools for Cataclysm-DDA.
// For documentation, see the included header, json.h.
// Thw following function would fit more logically in catacharset.cpp, but it's
// needed for the json formatter and we can't easily include that file in that
// binary.
std::string utf32_to_utf8( uint32_t ch )
{
    std::array<char, 5> out;
    char *buf = out.data();
    static constexpr std::array<unsigned char, 7> utf8FirstByte = {
        0x00, 0x00, 0xC0, 0xE0, 0xF0, 0xF8, 0xFC
    };
    int utf8Bytes;
    if( ch < 0x80 ) {
        utf8Bytes = 1;
    } else if( ch < 0x800 ) {
        utf8Bytes = 2;
    } else if( ch < 0x10000 ) {
        utf8Bytes = 3;
    } else if( ch <= 0x10FFFF ) {
        utf8Bytes = 4;
    } else {
        utf8Bytes = 3;
        ch = UNKNOWN_UNICODE;
    }

    buf += utf8Bytes;
    switch( utf8Bytes ) {
        case 4: // NOLINT(bugprone-branch-clone)
            *--buf = ( ch | 0x80 ) & 0xBF;
            ch >>= 6;
            [[fallthrough]];
        case 3:
            *--buf = ( ch | 0x80 ) & 0xBF;
            ch >>= 6;
            [[fallthrough]];
        case 2:
            *--buf = ( ch | 0x80 ) & 0xBF;
            ch >>= 6;
            [[fallthrough]];
        case 1:
            *--buf = ch | utf8FirstByte[utf8Bytes];
    }
    out[utf8Bytes] = '\0';
    return out.data();
}

void TextJsonValue::string_error( const std::string &err ) const
{
    string_error( 0, err );
}

void TextJsonValue::string_error( int offset, const std::string &err ) const
{
    seek().string_error( offset, err );
}

void TextJsonValue::throw_error( const std::string &err ) const
{
    throw_error( 0, err );
}

void TextJsonValue::throw_error( int offset, const std::string &err ) const
{
    seek().error( offset, err );
}

void TextJsonValue::throw_error_after( const std::string &err ) const
{
    seek().skip_value();
    jsin_.error( err );
}

namespace json_detail
{
namespace
{
bool read_unicode_escape( std::istream &stream, std::string &s, std::string &err )
{
    char ch = 0;
    uint32_t u = 0;
    for( int i = 0; i < 4; ++i ) {
        stream.get( ch );
        if( !stream.good() ) {
            err = "read operation failed";
            return false;
        }
        if( ch >= '0' && ch <= '9' ) {
            u = ( u << 4 ) | ( ch - '0' );
        } else if( ch >= 'a' && ch <= 'f' ) {
            u = ( u << 4 ) | ( ch - 'a' + 10 );
        } else if( ch >= 'A' && ch <= 'F' ) {
            u = ( u << 4 ) | ( ch - 'A' + 10 );
        } else {
            err = "expected hex digit";
            return false;
        }
    }
    s += utf32_to_utf8( u );
    return true;
}

bool read_escaped_char( std::istream &stream, std::string &s, std::string &err )
{
    char ch = 0;
    stream.get( ch );
    if( !stream.good() ) {
        err = "read operation failed";
        return false;
    }
    switch( ch ) {
        case '\\':
            s += '\\';
            return true;
        case '"':
            s += '"';
            return true;
        case '/':
            s += '/';
            return true;
        case 'b':
            s += '\b';
            return true;
        case 'f':
            s += '\f';
            return true;
        case 'n':
            s += '\n';
            return true;
        case 'r':
            s += '\r';
            return true;
        case 't':
            s += '\t';
            return true;
        case 'u':
            return read_unicode_escape( stream, s, err );
        default:
            err = "invalid escape sequence";
            return false;
    }
}

bool read_utf8_char( std::istream &stream, char first_ch, std::string &s, std::string &err )
{
    unsigned char uc = static_cast<unsigned char>( first_ch );
    uint32_t unicode = 0;
    int n = 0;
    if( uc >= 0xFC ) {
        unicode = uc & 0x01;
        n = 5;
    } else if( uc >= 0xF8 ) {
        unicode = uc & 0x03;
        n = 4;
    } else if( uc >= 0xF0 ) {
        unicode = uc & 0x07;
        n = 3;
    } else if( uc >= 0xE0 ) {
        unicode = uc & 0x0f;
        n = 2;
    } else if( uc >= 0xC0 ) {
        unicode = uc & 0x1f;
        n = 1;
    } else if( uc >= 0x80 ) {
        err = "invalid utf8 sequence";
        return false;
    } else {
        s += first_ch;
        return true;
    }
    s += first_ch;
    char ch = 0;
    for( ; n > 0; --n ) {
        stream.get( ch );
        if( !stream.good() ) {
            err = "read operation failed";
            return false;
        }
        uc = static_cast<unsigned char>( ch );
        if( uc < 0x80 || uc >= 0xC0 ) {
            err = "invalid utf8 sequence";
            return false;
        }
        unicode = ( unicode << 6 ) | ( uc & 0x3f );
        s += ch;
    }
    if( unicode > 0x10FFFF ) {
        err = "invalid unicode codepoint";
        return false;
    }
    return true;
}
} // namespace

bool get_escaped_or_unicode( std::istream &stream, std::string &s, std::string &err )
{
    if( !stream.good() ) {
        err = "stream not good";
        return false;
    }
    char ch;
    stream.get( ch );
    if( !stream.good() ) {
        err = "read operation failed";
        return false;
    }
    if( ch == '\\' ) {
        return read_escaped_char( stream, s, err );
    }
    if( ch == '\r' || ch == '\n' ) {
        err = "reached end of line without closing string";
        return false;
    }
    if( ch == '"' ) {
        // the caller is supposed to handle the ending quote
        err = "unexpected ending quote";
        return false;
    }
    if( static_cast<unsigned char>( ch ) < 0x20 ) {
        err = "invalid character inside string";
        return false;
    }
    return read_utf8_char( stream, ch, s, err );
}
} // namespace json_detail

JsonError::JsonError( const std::string &msg )
    : std::runtime_error( msg )
{
}

std::ostream &operator<<( std::ostream &stream, const JsonError &err )
{
    return stream << err.what();
}

TextJsonIn &TextJsonValue::seek() const
{
    jsin_.seek( pos_ );
    return jsin_;
}
