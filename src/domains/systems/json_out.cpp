#include "domains/systems/json.h"
#include "domains/systems/json_out_tuples.h"

#include <algorithm>
#include <bitset>
#include <charconv>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <iterator>
#include <locale>
#include <ostream>
#include <sstream>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace
{

constexpr std::size_t kJsonFastStackThreshold = 240;

std::size_t find_first_escape_char( const std::string_view val ) noexcept
{
    for( std::size_t i = 0; i < val.size(); ++i ) {
        const unsigned char ch = static_cast<unsigned char>( val[i] );
        if( ch < 0x20 || ch == '"' || ch == '\\' ) {
            return i;
        }
    }
    return val.size();
}

char *append_chars_int( char *p, const int v ) noexcept
{
    const auto res = std::to_chars( p, p + 16, v );
    return res.ptr;
}

} // namespace

void json_append_escaped( std::string &out, const std::string_view val )
{
    const std::size_t esc_pos = find_first_escape_char( val );
    if( esc_pos == val.size() ) {
        if( val.size() <= kJsonFastStackThreshold ) {
            char buf[256];
            buf[0] = '"';
            if( !val.empty() ) {
                std::memcpy( buf + 1, val.data(), val.size() );
            }
            buf[val.size() + 1] = '"';
            out.append( buf, val.size() + 2 );
            return;
        }
        out.push_back( '"' );
        out.append( val.data(), val.size() );
        out.push_back( '"' );
        return;
    }

    out.push_back( '"' );
    std::size_t chunk_start = 0;
    for( std::size_t i = esc_pos; i < val.size(); ++i ) {
        const unsigned char ch = static_cast<unsigned char>( val[i] );
        if( ch >= 0x20 && ch != '"' && ch != '\\' ) {
            continue;
        }
        if( i > chunk_start ) {
            out.append( val.data() + chunk_start, i - chunk_start );
        }
        switch( ch ) {
            case '"':
                out.append( "\\\"", 2 );
                break;
            case '\\':
                out.append( "\\\\", 2 );
                break;
            case '\b':
                out.append( "\\b", 2 );
                break;
            case '\f':
                out.append( "\\f", 2 );
                break;
            case '\n':
                out.append( "\\n", 2 );
                break;
            case '\r':
                out.append( "\\r", 2 );
                break;
            case '\t':
                out.append( "\\t", 2 );
                break;
            default: {
                char esc[6] = { '\\', 'u', '0', '0',
                                ( ch < 0x10 ) ? '0' : '1', '0'
                              };
                const char remainder = static_cast<char>( ch & 0x0F );
                esc[5] = remainder < 0x0A
                         ? static_cast<char>( '0' + remainder )
                         : static_cast<char>( 'A' + ( remainder - 0x0A ) );
                out.append( esc, 6 );
                break;
            }
        }
        chunk_start = i + 1;
    }
    if( val.size() > chunk_start ) {
        out.append( val.data() + chunk_start, val.size() - chunk_start );
    }
    out.push_back( '"' );
}

JsonOut::JsonOut( std::ostream &s, bool pretty, int depth ) :
    stream( &s ), direct_out( nullptr ), pretty_print( pretty ), indent_level( depth )
{
    // ensure consistent and locale-independent formatting of numerals
    stream->imbue( std::locale::classic() );
    stream->setf( std::ios_base::showpoint );
    stream->setf( std::ios_base::dec, std::ostream::basefield );
    stream->setf( std::ios_base::fixed, std::ostream::floatfield );

    // automatically stringify bool to "true" or "false"
    stream->setf( std::ios_base::boolalpha );
}

JsonOut::JsonOut( std::string &target, bool pretty, int depth ) :
    stream( nullptr ), direct_out( &target ), pretty_print( pretty ), indent_level( depth )
{
}

int JsonOut::tell()
{
    if( direct_out != nullptr ) {
        return static_cast<int>( direct_out->size() );
    }
    return stream->tellp();
}

void JsonOut::seek( int pos )
{
    if( direct_out != nullptr ) {
        direct_out->resize( pos > 0 ? static_cast<std::size_t>( pos ) : 0 );
    } else {
        stream->clear();
        stream->seekp( pos );
    }
    need_separator = false;
}

void JsonOut::write_indent()
{
    if( indent_level <= 0 ) {
        return;
    }
    if( direct_out != nullptr ) {
        direct_out->append( static_cast<std::size_t>( indent_level ) * 2U, ' ' );
    } else {
        std::fill_n( std::ostream_iterator<char>( *stream ), indent_level * 2, ' ' );
    }
}

void JsonOut::write_separator()
{
    if( !need_separator ) {
        return;
    }
    if( pretty_print ) {
        // Wrap after separator between objects and between members of top-level objects.
        if( indent_level < 2 || need_wrap.back() ) {
            write_raw( ",\n", 2 );
            write_indent();
        } else {
            // Otherwise pad after commas.
            write_raw( ", ", 2 );
        }
    } else {
        write_char( ',' );
    }
    need_separator = false;
}

void JsonOut::write_member_separator()
{
    if( pretty_print ) {
        write_raw( ": ", 2 );
    } else {
        write_char( ':' );
    }
    need_separator = false;
}

void JsonOut::start_pretty()
{
    if( pretty_print ) {
        indent_level += 1;
        // Wrap after top level object and array opening.
        if( indent_level < 2 || need_wrap.back() ) {
            write_char( '\n' );
            write_indent();
        } else {
            // Otherwise pad after opening.
            write_char( ' ' );
        }
    }
}

void JsonOut::end_pretty()
{
    if( pretty_print ) {
        indent_level -= 1;
        // Wrap after ending top level array and object.
        // Also wrap in the special case of exiting an array containing an object.
        if( indent_level < 1 || need_wrap.back() ) {
            write_char( '\n' );
            write_indent();
        } else {
            // Otherwise pad after ending.
            write_char( ' ' );
        }
    }
}

void JsonOut::start_object( bool wrap )
{
    if( !pretty_print ) {
        if( need_separator ) {
            write_raw( ",{", 2 );
        } else {
            write_char( '{' );
        }
        need_separator = false;
        return;
    }
    if( need_separator ) {
        write_separator();
    }
    write_char( '{' );
    need_wrap.push_back( wrap );
    start_pretty();
    need_separator = false;
}

void JsonOut::end_object()
{
    if( !pretty_print ) {
        write_char( '}' );
        need_separator = true;
        return;
    }
    end_pretty();
    need_wrap.pop_back();
    write_char( '}' );
    need_separator = true;
}

void JsonOut::start_array( bool wrap )
{
    if( !pretty_print ) {
        if( need_separator ) {
            write_raw( ",[", 2 );
        } else {
            write_char( '[' );
        }
        need_separator = false;
        return;
    }
    if( need_separator ) {
        write_separator();
    }
    write_char( '[' );
    need_wrap.push_back( wrap );
    start_pretty();
    need_separator = false;
}

void JsonOut::end_array()
{
    if( !pretty_print ) {
        write_char( ']' );
        need_separator = true;
        return;
    }
    end_pretty();
    need_wrap.pop_back();
    write_char( ']' );
    need_separator = true;
}

void JsonOut::write_null()
{
    if( need_separator ) {
        if( !pretty_print ) {
            write_raw( ",null", 5 );
            need_separator = true;
            return;
        }
        write_separator();
    }
    write_raw( "null", 4 );
    need_separator = true;
}

void JsonOut::write_floating( double val )
{
    if( need_separator ) {
        write_separator();
    }
    if( direct_out != nullptr ) {
#if defined(__cpp_lib_to_chars) && __cpp_lib_to_chars >= 201611L
        if( std::isfinite( val ) ) {
            char buf[512];
            const auto res = std::to_chars(
                                 buf, buf + sizeof( buf ), val, std::chars_format::fixed, 6 );
            if( res.ec == std::errc{} ) {
                write_raw( buf, static_cast<std::size_t>( res.ptr - buf ) );
                need_separator = true;
                return;
            }
        }
#endif
        std::ostringstream ss;
        ss.imbue( std::locale::classic() );
        ss.setf( std::ios_base::showpoint );
        ss.setf( std::ios_base::dec, std::ostream::basefield );
        ss.setf( std::ios_base::fixed, std::ostream::floatfield );
        ss << val;
        const std::string formatted = std::move( ss ).str();
        write_raw( formatted.data(), formatted.size() );
    } else {
        *stream << val;
    }
    need_separator = true;
}

void JsonOut::write_general_double( double val )
{
    if( need_separator ) {
        write_separator();
    }
    if( direct_out != nullptr ) {
        std::ostringstream ss;
        ss.imbue( std::locale::classic() );
        ss.setf( std::ios_base::showpoint );
        ss.setf( std::ios_base::dec, std::ostream::basefield );
        ss.precision( 17 );
        ss << val;
        const std::string formatted = std::move( ss ).str();
        write_raw( formatted.data(), formatted.size() );
    } else {
        const std::ios_base::fmtflags prev_flags = stream->flags();
        const std::streamsize prev_precision = stream->precision();
        stream->unsetf( std::ios_base::floatfield );
        stream->precision( 17 );
        *stream << val;
        stream->flags( prev_flags );
        stream->precision( prev_precision );
    }
    need_separator = true;
}

void JsonOut::write_point_array( const int x, const int y )
{
    if( pretty_print ) {
        start_array();
        write( x );
        write( y );
        end_array();
        return;
    }
    char buf[40];
    char *p = buf;
    if( need_separator ) {
        *p++ = ',';
    }
    *p++ = '[';
    p = append_chars_int( p, x );
    *p++ = ',';
    p = append_chars_int( p, y );
    *p++ = ']';
    write_raw( buf, static_cast<std::size_t>( p - buf ) );
    need_separator = true;
}

void JsonOut::write_tripoint_array( const int x, const int y, const int z )
{
    if( pretty_print ) {
        start_array();
        write( x );
        write( y );
        write( z );
        end_array();
        return;
    }
    char buf[56];
    char *p = buf;
    if( need_separator ) {
        *p++ = ',';
    }
    *p++ = '[';
    p = append_chars_int( p, x );
    *p++ = ',';
    p = append_chars_int( p, y );
    *p++ = ',';
    p = append_chars_int( p, z );
    *p++ = ']';
    write_raw( buf, static_cast<std::size_t>( p - buf ) );
    need_separator = true;
}

void JsonOut::write_string_int_pair( const std::string_view str, const int count )
{
    if( pretty_print ) {
        start_array();
        write( str );
        write( count );
        end_array();
        return;
    }
    if( direct_out != nullptr ) {
        const std::size_t esc_pos = find_first_escape_char( str );
        if( esc_pos == str.size() && str.size() <= kJsonFastStackThreshold ) {
            char buf[300];
            char *p = buf;
            if( need_separator ) {
                *p++ = ',';
            }
            *p++ = '[';
            *p++ = '"';
            if( !str.empty() ) {
                std::memcpy( p, str.data(), str.size() );
                p += str.size();
            }
            *p++ = '"';
            *p++ = ',';
            p = append_chars_int( p, count );
            *p++ = ']';
            direct_out->append( buf, static_cast<std::size_t>( p - buf ) );
            need_separator = true;
            return;
        }
        if( need_separator ) {
            direct_out->append( ",[", 2 );
        } else {
            direct_out->push_back( '[' );
        }
        json_append_escaped( *direct_out, str );
        char buf[20];
        buf[0] = ',';
        char *p = append_chars_int( buf + 1, count );
        *p++ = ']';
        direct_out->append( buf, static_cast<std::size_t>( p - buf ) );
        need_separator = true;
        return;
    }
    start_array();
    write( str );
    write( count );
    end_array();
}

void JsonOut::write_tripoint_int_pair( const int x, const int y, const int z, const int value )
{
    if( pretty_print ) {
        start_array();
        write_tripoint_array( x, y, z );
        write( value );
        end_array();
        return;
    }
    char buf[72];
    char *p = buf;
    if( need_separator ) {
        *p++ = ',';
    }
    *p++ = '[';
    *p++ = '[';
    p = append_chars_int( p, x );
    *p++ = ',';
    p = append_chars_int( p, y );
    *p++ = ',';
    p = append_chars_int( p, z );
    *p++ = ']';
    *p++ = ',';
    p = append_chars_int( p, value );
    *p++ = ']';
    if( direct_out != nullptr ) {
        direct_out->append( buf, static_cast<std::size_t>( p - buf ) );
    } else {
        stream->write( buf, static_cast<std::streamsize>( p - buf ) );
    }
    need_separator = true;
}

void json_write_tagged_tripoint_object( JsonOut &jsout, const std::string_view key,
                                        const int x, const int y, const int z )
{
    if( key.size() <= 64U && find_first_escape_char( key ) == key.size() ) {
        char buf[160];
        char *p = buf;
        *p++ = '{';
        *p++ = '"';
        if( !key.empty() ) {
            std::memcpy( p, key.data(), key.size() );
            p += key.size();
        }
        *p++ = '"';
        *p++ = ':';
        *p++ = '[';
        p = append_chars_int( p, x );
        *p++ = ',';
        p = append_chars_int( p, y );
        *p++ = ',';
        p = append_chars_int( p, z );
        *p++ = ']';
        *p++ = '}';
        jsout.write_raw_value( std::string_view( buf, static_cast<std::size_t>( p - buf ) ) );
        return;
    }
    jsout.start_object();
    jsout.member( key );
    jsout.write_tripoint_array( x, y, z );
    jsout.end_object();
}

void json_write_tripoint_and_three_ints( JsonOut &jsout, const int x, const int y, const int z,
        const int a, const int b, const int c )
{
    char buf[112];
    char *p = buf;
    *p++ = '[';
    p = append_chars_int( p, x );
    *p++ = ',';
    p = append_chars_int( p, y );
    *p++ = ',';
    p = append_chars_int( p, z );
    *p++ = ']';
    *p++ = ',';
    p = append_chars_int( p, a );
    *p++ = ',';
    p = append_chars_int( p, b );
    *p++ = ',';
    p = append_chars_int( p, c );
    jsout.write_raw_value( std::string_view( buf, static_cast<std::size_t>( p - buf ) ) );
}

void json_write_tripoint_string_list_pair( JsonOut &jsout, const int x, const int y, const int z,
        const std::vector<std::string_view> &strings )
{
    std::string buf;
    buf.reserve( 32U + strings.size() * 24U );
    char head[48];
    char *p = head;
    *p++ = '[';
    *p++ = '[';
    p = append_chars_int( p, x );
    *p++ = ',';
    p = append_chars_int( p, y );
    *p++ = ',';
    p = append_chars_int( p, z );
    *p++ = ']';
    *p++ = ',';
    *p++ = '[';
    buf.append( head, static_cast<std::size_t>( p - head ) );
    for( std::size_t i = 0; i < strings.size(); ++i ) {
        if( i > 0 ) {
            buf.push_back( ',' );
        }
        json_append_escaped( buf, strings[i] );
    }
    buf.append( "]]", 2 );
    jsout.write_raw_value( buf );
}

void JsonOut::write( std::string_view val )
{
    if( direct_out != nullptr && !pretty_print ) {
        if( need_separator ) {
            direct_out->push_back( ',' );
        }
        json_append_escaped( *direct_out, val );
        need_separator = true;
        return;
    }
    const std::size_t esc_pos = find_first_escape_char( val );
    if( esc_pos == val.size() ) {
        if( !pretty_print && val.size() <= kJsonFastStackThreshold ) {
            char buf[256];
            std::size_t pos = 0;
            if( need_separator ) {
                buf[pos++] = ',';
            }
            buf[pos++] = '"';
            if( !val.empty() ) {
                std::memcpy( buf + pos, val.data(), val.size() );
                pos += val.size();
            }
            buf[pos++] = '"';
            write_raw( buf, pos );
            need_separator = true;
            return;
        }
        if( need_separator ) {
            write_separator();
        }
        write_char( '"' );
        write_raw( val.data(), val.size() );
        write_char( '"' );
        need_separator = true;
        return;
    }

    if( need_separator ) {
        write_separator();
    }
    if( direct_out != nullptr ) {
        json_append_escaped( *direct_out, val );
    } else {
        std::string escaped;
        escaped.reserve( val.size() + 8 );
        json_append_escaped( escaped, val );
        write_raw( escaped.data(), escaped.size() );
    }
    need_separator = true;
}

template<size_t N>
void JsonOut::write( const std::bitset<N> &b )
{
    if( need_separator ) {
        write_separator();
    }
    const std::string converted = b.to_string();
    write_char( '"' );
    write_raw( converted.data(), converted.size() );
    write_char( '"' );
    need_separator = true;
}

void JsonOut::member( std::string_view name )
{
    if( direct_out != nullptr && !pretty_print ) {
        if( need_separator ) {
            direct_out->push_back( ',' );
        }
        json_append_escaped( *direct_out, name );
        direct_out->push_back( ':' );
        need_separator = false;
        return;
    }
    if( !pretty_print && name.size() <= kJsonFastStackThreshold &&
        find_first_escape_char( name ) == name.size() ) {
        char buf[256];
        std::size_t pos = 0;
        if( need_separator ) {
            buf[pos++] = ',';
        }
        buf[pos++] = '"';
        if( !name.empty() ) {
            std::memcpy( buf + pos, name.data(), name.size() );
            pos += name.size();
        }
        buf[pos++] = '"';
        buf[pos++] = ':';
        write_raw( buf, pos );
        need_separator = false;
        return;
    }
    write( name );
    write_member_separator();
}

void JsonOut::null_member( std::string_view name )
{
    member( name );
    write_null();
}

// Need to instantiate those template to make them available for other compilation units.
// Currently only bitsets of size 12 are loaded / stored, if you need other sizes, either explicitly
// instantiate them here, or move the templated read/write functions into the header.
template void JsonOut::write<12>( const std::bitset<12> & );
