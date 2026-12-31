#include "domains/systems/fast_flexbuffer_parser.h"

#include <array>
#include <clocale>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <limits>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include <flatbuffers/flexbuffers.h>

namespace ccb::systems
{
namespace
{

constexpr int kMaxJsonNestingDepth = 64;
constexpr std::size_t kInitialKeySlots = 128U;
constexpr std::size_t kShortStringPoolMask = 511U;
constexpr std::size_t kMaxPooledStringLen = 24U;

std::uint64_t hash_bytes_fnv1a( const char *s, const std::size_t n ) noexcept
{
    std::uint64_t h = 0xcbf29ce484222325ULL;
    for( std::size_t i = 0; i < n; ++i ) {
        h ^= static_cast<unsigned char>( s[i] );
        h *= 0x100000001b3ULL;
    }
    return h == 0 ? 1ULL : h;
}

struct PooledKeySlot {
    std::uint64_t hash = 0;
    std::uint32_t arena_off = 0;
    std::uint32_t len = 0;
    flexbuffers::Builder::Value val{};
};

struct PooledShortString {
    std::uint64_t hash = 0;
    std::uint8_t len = 0;
    std::array < char, kMaxPooledStringLen + 1U > bytes{};
    flexbuffers::Builder::Value val{};
};

class FastKeyPool
{
    public:
        FastKeyPool() : slots_( kInitialKeySlots ) {
            arena_.reserve( 2048U );
        }

        void emit_key( flexbuffers::Builder &fbb, const std::string_view key ) {
            if( ( count_ + 1U ) * 10U > slots_.size() * 6U ) {
                rehash( slots_.size() * 2U );
            }
            const std::uint64_t h = hash_bytes_fnv1a( key.data(), key.size() );
            const std::size_t mask = slots_.size() - 1U;
            std::size_t idx = static_cast<std::size_t>( h ) & mask;
            for( ;; ) {
                PooledKeySlot &slot = slots_[idx];
                if( slot.hash == 0 ) {
                    const auto off = static_cast<std::uint32_t>( arena_.size() );
                    arena_.insert( arena_.end(), key.data(), key.data() + key.size() );
                    arena_.push_back( '\0' );
                    fbb.Key( arena_.data() + off, key.size() );
                    slot.hash = h;
                    slot.arena_off = off;
                    slot.len = static_cast<std::uint32_t>( key.size() );
                    slot.val = fbb.LastValue();
                    ++count_;
                    return;
                }
                if( slot.hash == h && slot.len == key.size() &&
                    ( key.empty() ||
                      std::memcmp( arena_.data() + slot.arena_off, key.data(), key.size() ) == 0 ) ) {
                    fbb.ReuseValue( slot.val );
                    return;
                }
                idx = ( idx + 1U ) & mask;
            }
        }

    private:
        void rehash( const std::size_t new_cap ) {
            std::vector<PooledKeySlot> next( new_cap );
            const std::size_t mask = new_cap - 1U;
            for( const PooledKeySlot &old : slots_ ) {
                if( old.hash == 0 ) {
                    continue;
                }
                std::size_t idx = static_cast<std::size_t>( old.hash ) & mask;
                while( next[idx].hash != 0 ) {
                    idx = ( idx + 1U ) & mask;
                }
                next[idx] = old;
            }
            slots_ = std::move( next );
        }

        std::vector<PooledKeySlot> slots_;
        std::vector<char> arena_;
        std::size_t count_ = 0;
};

int hex_nibble( const char c ) noexcept
{
    if( c >= '0' && c <= '9' ) {
        return c - '0';
    }
    if( c >= 'a' && c <= 'f' ) {
        return 10 + ( c - 'a' );
    }
    if( c >= 'A' && c <= 'F' ) {
        return 10 + ( c - 'A' );
    }
    return -1;
}

bool parse_hex4( const char *p, const char *end, std::uint32_t &out ) noexcept
{
    if( end - p < 4 ) {
        return false;
    }
    std::uint32_t acc = 0;
    for( int i = 0; i < 4; ++i ) {
        const int v = hex_nibble( p[i] );
        if( v < 0 ) {
            return false;
        }
        acc = ( acc << 4U ) | static_cast<std::uint32_t>( v );
    }
    out = acc;
    return true;
}

void append_utf8_codepoint( std::string &dst, const std::uint32_t cp )
{
    if( cp <= 0x7FU ) {
        dst.push_back( static_cast<char>( cp ) );
    } else if( cp <= 0x7FFU ) {
        dst.push_back( static_cast<char>( 0xC0U | ( cp >> 6U ) ) );
        dst.push_back( static_cast<char>( 0x80U | ( cp & 0x3FU ) ) );
    } else if( cp <= 0xFFFFU ) {
        dst.push_back( static_cast<char>( 0xE0U | ( cp >> 12U ) ) );
        dst.push_back( static_cast<char>( 0x80U | ( ( cp >> 6U ) & 0x3FU ) ) );
        dst.push_back( static_cast<char>( 0x80U | ( cp & 0x3FU ) ) );
    } else {
        dst.push_back( static_cast<char>( 0xF0U | ( cp >> 18U ) ) );
        dst.push_back( static_cast<char>( 0x80U | ( ( cp >> 12U ) & 0x3FU ) ) );
        dst.push_back( static_cast<char>( 0x80U | ( ( cp >> 6U ) & 0x3FU ) ) );
        dst.push_back( static_cast<char>( 0x80U | ( cp & 0x3FU ) ) );
    }
}

bool decode_unicode_escape( const char *&cur, const char *end, std::string &dst )
{
    std::uint32_t cp = 0;
    if( !parse_hex4( cur, end, cp ) ) {
        return false;
    }
    cur += 4;
    if( cp >= 0xD800U && cp <= 0xDBFFU ) {
        if( end - cur < 6 || cur[0] != '\\' || cur[1] != 'u' ) {
            return false;
        }
        std::uint32_t low = 0;
        if( !parse_hex4( cur + 2, end, low ) || low < 0xDC00U || low > 0xDFFFU ) {
            return false;
        }
        cur += 6;
        cp = 0x10000U + ( ( ( cp - 0xD800U ) << 10U ) | ( low - 0xDC00U ) );
    } else if( cp >= 0xDC00U && cp <= 0xDFFFU ) {
        return false;
    }
    append_utf8_codepoint( dst, cp );
    return true;
}

bool advance_valid_utf8_multibyte( const char *&cur, const char *end ) noexcept
{
    const unsigned char b0 = static_cast<unsigned char>( *cur );
    if( b0 >= 0xC2U && b0 <= 0xDFU ) {
        if( end - cur < 2 ) {
            return false;
        }
        const unsigned char b1 = static_cast<unsigned char>( cur[1] );
        if( ( b1 & 0xC0U ) != 0x80U ) {
            return false;
        }
        cur += 2;
        return true;
    }
    if( b0 >= 0xE0U && b0 <= 0xEFU ) {
        if( end - cur < 3 ) {
            return false;
        }
        const unsigned char b1 = static_cast<unsigned char>( cur[1] );
        const unsigned char b2 = static_cast<unsigned char>( cur[2] );
        if( ( b1 & 0xC0U ) != 0x80U || ( b2 & 0xC0U ) != 0x80U ||
            ( b0 == 0xE0U && b1 < 0xA0U ) || ( b0 == 0xEDU && b1 >= 0xA0U ) ) {
            return false;
        }
        cur += 3;
        return true;
    }
    if( b0 >= 0xF0U && b0 <= 0xF4U ) {
        if( end - cur < 4 ) {
            return false;
        }
        const unsigned char b1 = static_cast<unsigned char>( cur[1] );
        const unsigned char b2 = static_cast<unsigned char>( cur[2] );
        const unsigned char b3 = static_cast<unsigned char>( cur[3] );
        if( ( b1 & 0xC0U ) != 0x80U || ( b2 & 0xC0U ) != 0x80U ||
            ( b3 & 0xC0U ) != 0x80U ||
            ( b0 == 0xF0U && b1 < 0x90U ) || ( b0 == 0xF4U && b1 >= 0x90U ) ) {
            return false;
        }
        cur += 4;
        return true;
    }
    return false;
}

bool append_unescaped_utf8_chunk( const char *&cur, const char *end, std::string &dst )
{
    const char *const chunk_start = cur;
    while( cur < end ) {
        const unsigned char c2 = static_cast<unsigned char>( *cur );
        if( c2 == '"' || c2 == '\\' || c2 < 0x20U ) {
            break;
        }
        if( c2 >= 0x80U && !advance_valid_utf8_multibyte( cur, end ) ) {
            return false;
        }
        if( c2 < 0x80U ) {
            ++cur;
        }
    }
    dst.append( chunk_start, static_cast<std::size_t>( cur - chunk_start ) );
    return true;
}

bool decode_escaped_string_tail( const char *&cur, const char *end, std::string &dst )
{
    while( cur < end ) {
        const unsigned char ch = static_cast<unsigned char>( *cur );
        if( ch == '"' ) {
            ++cur;
            return true;
        }
        if( ch < 0x20U ) {
            return false;
        }
        if( ch != '\\' ) {
            if( !append_unescaped_utf8_chunk( cur, end, dst ) ) {
                return false;
            }
            continue;
        }
        ++cur;
        if( cur >= end ) {
            return false;
        }
        const char esc = *cur++;
        switch( esc ) {
            case '"':
            case '\\':
            case '/':
                dst.push_back( esc );
                break;
            case 'b':
                dst.push_back( '\b' );
                break;
            case 'f':
                dst.push_back( '\f' );
                break;
            case 'n':
                dst.push_back( '\n' );
                break;
            case 'r':
                dst.push_back( '\r' );
                break;
            case 't':
                dst.push_back( '\t' );
                break;
            case 'u':
                if( !decode_unicode_escape( cur, end, dst ) ) {
                    return false;
                }
                break;
            default:
                return false;
        }
    }
    return false;
}

bool is_number_continuation( const char c ) noexcept
{
    return ( c >= '0' && c <= '9' ) || ( c >= 'a' && c <= 'z' ) ||
           ( c >= 'A' && c <= 'Z' ) || c == '.' || c == '+' || c == '-' || c == '_';
}

bool parse_float_token( const char *start, const char *&cur, const char *end,
                        const bool negative, const std::uint64_t int_acc,
                        const int int_digits, double &out ) noexcept
{
    std::uint64_t mantissa = int_acc;
    int total_digits = int_digits;
    int frac_digits = 0;
    bool has_exp = false;

    if( cur < end && *cur == '.' ) {
        ++cur;
        if( cur >= end || *cur < '0' || *cur > '9' ) {
            return false;
        }
        while( cur < end && *cur >= '0' && *cur <= '9' ) {
            if( total_digits < 16 ) {
                mantissa = mantissa * 10ULL + static_cast<std::uint64_t>( *cur - '0' );
                ++frac_digits;
            }
            ++total_digits;
            ++cur;
        }
    }
    if( cur < end && ( *cur == 'e' || *cur == 'E' ) ) {
        has_exp = true;
        ++cur;
        if( cur < end && ( *cur == '+' || *cur == '-' ) ) {
            ++cur;
        }
        if( cur >= end || *cur < '0' || *cur > '9' ) {
            return false;
        }
        while( cur < end && *cur >= '0' && *cur <= '9' ) {
            ++cur;
        }
    }
    if( cur < end && is_number_continuation( *cur ) ) {
        return false;
    }
    if( !has_exp && total_digits <= 15 && frac_digits <= 9 ) {
        static constexpr std::array<double, 10> kPow10 = {
            1.0, 1e1, 1e2, 1e3, 1e4, 1e5, 1e6, 1e7, 1e8, 1e9
        };
        const double val = static_cast<double>( mantissa ) /
                           kPow10[static_cast<std::size_t>( frac_digits )];
        out = negative ? -val : val;
        return true;
    }
    const auto tok_len = static_cast<std::size_t>( cur - start );
    if( tok_len >= 120U ) {
        return false;
    }
    std::array<char, 128> buf{};
    std::memcpy( buf.data(), start, tok_len );
    buf[tok_len] = '\0';
    const lconv *const lc = std::localeconv();
    const char dp = ( lc != nullptr && lc->decimal_point != nullptr &&
                      lc->decimal_point[0] != '\0' ) ? lc->decimal_point[0] : '.';
    if( dp != '.' ) {
        for( std::size_t i = 0; i < tok_len; ++i ) {
            if( buf[i] == '.' ) {
                buf[i] = dp;
                break;
            }
        }
    }
    char *parse_end = nullptr;
    out = std::strtod( buf.data(), &parse_end );
    return parse_end == buf.data() + tok_len && std::isfinite( out );
}

class FastJsonFlexParser
{
    public:
        FastJsonFlexParser( const char *data, const std::size_t len )
            : cur_( data )
            , end_( data + len )
            , fbb_( std::max<std::size_t>( 256U, len / 2U ), flexbuffers::BUILDER_FLAG_NONE ) {
            scratch_.reserve( 256U );
        }

        bool parse( std::vector<std::uint8_t> &out_buffer ) {
            if( end_ - cur_ >= 3 &&
                static_cast<unsigned char>( cur_[0] ) == 0xEFU &&
                static_cast<unsigned char>( cur_[1] ) == 0xBBU &&
                static_cast<unsigned char>( cur_[2] ) == 0xBFU ) {
                cur_ += 3;
            }
            skip_ws();
            if( cur_ >= end_ || !parse_value( 0 ) ) {
                return false;
            }
            skip_ws();
            if( cur_ != end_ ) {
                return false;
            }
            fbb_.Finish();
            out_buffer = std::move( fbb_ ).GetBuffer();
            return true;
        }

    private:
        void skip_ws() noexcept {
            while( cur_ < end_ ) {
                const unsigned char c = static_cast<unsigned char>( *cur_ );
                if( c != ' ' && c != '\n' && c != '\r' && c != '\t' ) {
                    return;
                }
                ++cur_;
            }
        }

        bool scan_string_view( std::string_view &out_sv ) {
            if( cur_ >= end_ || *cur_ != '"' ) {
                return false;
            }
            const char *const start = ++cur_;
            while( cur_ < end_ ) {
                const unsigned char ch = static_cast<unsigned char>( *cur_ );
                if( ch == '"' ) {
                    out_sv = std::string_view( start, static_cast<std::size_t>( cur_ - start ) );
                    ++cur_;
                    return true;
                }
                if( ch == '\\' ) {
                    scratch_.assign( start, static_cast<std::size_t>( cur_ - start ) );
                    if( !decode_escaped_string_tail( cur_, end_, scratch_ ) ) {
                        return false;
                    }
                    out_sv = scratch_;
                    return true;
                }
                if( ch < 0x20U ) {
                    return false;
                }
                if( ch >= 0x80U ) {
                    if( !advance_valid_utf8_multibyte( cur_, end_ ) ) {
                        return false;
                    }
                    continue;
                }
                ++cur_;
            }
            return false;
        }

        void emit_string_value( const std::string_view sv ) {
            // flexbuffers::Builder::String(ptr, len) calls WriteBytes(ptr, len + 1),
            // reading ptr[len] as the trailing NUL terminator.
            if( sv.size() <= kMaxPooledStringLen ) {
                const std::uint64_t h = hash_bytes_fnv1a( sv.data(), sv.size() );
                PooledShortString &slot =
                    string_pool_[static_cast<std::size_t>( h ) & kShortStringPoolMask];
                if( slot.hash == h && slot.len == sv.size() &&
                    ( sv.empty() ||
                      std::memcmp( slot.bytes.data(), sv.data(), sv.size() ) == 0 ) ) {
                    fbb_.ReuseValue( slot.val );
                    return;
                }
                if( !sv.empty() ) {
                    std::memcpy( slot.bytes.data(), sv.data(), sv.size() );
                }
                slot.bytes[sv.size()] = '\0';
                fbb_.String( slot.bytes.data(), sv.size() );
                slot.hash = h;
                slot.len = static_cast<std::uint8_t>( sv.size() );
                slot.val = fbb_.LastValue();
                return;
            }
            if( sv.data() != scratch_.data() ) {
                scratch_.assign( sv.data(), sv.size() );
            }
            fbb_.String( scratch_.c_str(), scratch_.size() );
        }

        bool parse_number() {
            const char *const start = cur_;
            bool negative = false;
            if( *cur_ == '-' ) {
                negative = true;
                ++cur_;
                if( cur_ >= end_ ) {
                    return false;
                }
            }
            std::uint64_t acc = 0;
            int digits = 0;
            bool overflow = false;
            if( *cur_ == '0' ) {
                ++cur_;
                digits = 1;
                if( cur_ < end_ && *cur_ >= '0' && *cur_ <= '9' ) {
                    return false;
                }
            } else if( *cur_ >= '1' && *cur_ <= '9' ) {
                while( cur_ < end_ && *cur_ >= '0' && *cur_ <= '9' ) {
                    const auto d = static_cast<std::uint64_t>( *cur_ - '0' );
                    if( acc > ( std::numeric_limits<std::uint64_t>::max() - d ) / 10ULL ) {
                        overflow = true;
                    } else {
                        acc = acc * 10ULL + d;
                    }
                    ++digits;
                    ++cur_;
                }
            } else {
                return false;
            }

            if( cur_ < end_ && ( *cur_ == '.' || *cur_ == 'e' || *cur_ == 'E' ) ) {
                double dval = 0.0;
                if( !parse_float_token( start, cur_, end_, negative,
                                        overflow ? 0ULL : acc, digits, dval ) ) {
                    return false;
                }
                fbb_.Double( dval );
                return true;
            }
            if( cur_ < end_ && is_number_continuation( *cur_ ) ) {
                return false;
            }
            if( overflow ) {
                return false;
            }
            if( negative ) {
                constexpr std::uint64_t kMaxNegMag =
                    static_cast<std::uint64_t>( std::numeric_limits<std::int64_t>::max() ) + 1ULL;
                if( acc > kMaxNegMag ) {
                    return false;
                }
                const std::int64_t val =
                    ( acc == kMaxNegMag ) ? std::numeric_limits<std::int64_t>::min()
                    : -static_cast<std::int64_t>( acc );
                fbb_.Int( val );
                return true;
            }
            if( acc > static_cast<std::uint64_t>( std::numeric_limits<std::int64_t>::max() ) ) {
                fbb_.UInt( acc );
                return true;
            }
            fbb_.Int( static_cast<std::int64_t>( acc ) );
            return true;
        }

        bool parse_array( const int depth ) {
            ++cur_; // skip '['
            const std::size_t start = fbb_.StartVector();
            skip_ws();
            if( cur_ < end_ && *cur_ == ']' ) {
                ++cur_;
                fbb_.EndVector( start, false, false );
                return true;
            }
            for( ;; ) {
                if( cur_ >= end_ || !parse_value( depth + 1 ) ) {
                    return false;
                }
                skip_ws();
                if( cur_ >= end_ ) {
                    return false;
                }
                if( *cur_ == ',' ) {
                    ++cur_;
                    skip_ws();
                    continue;
                }
                if( *cur_ == ']' ) {
                    ++cur_;
                    fbb_.EndVector( start, false, false );
                    return true;
                }
                return false;
            }
        }

        bool parse_object( const int depth ) {
            ++cur_; // skip '{'
            const std::size_t start = fbb_.StartMap();
            skip_ws();
            if( cur_ < end_ && *cur_ == '}' ) {
                ++cur_;
                fbb_.EndMap( start );
                return true;
            }
            for( ;; ) {
                std::string_view key_sv;
                if( !scan_string_view( key_sv ) ) {
                    return false;
                }
                keys_.emit_key( fbb_, key_sv );
                skip_ws();
                if( cur_ >= end_ || *cur_ != ':' ) {
                    return false;
                }
                ++cur_;
                skip_ws();
                if( cur_ >= end_ || !parse_value( depth + 1 ) ) {
                    return false;
                }
                skip_ws();
                if( cur_ >= end_ ) {
                    return false;
                }
                if( *cur_ == ',' ) {
                    ++cur_;
                    skip_ws();
                    continue;
                }
                if( *cur_ == '}' ) {
                    ++cur_;
                    fbb_.EndMap( start );
                    return !fbb_.HasDuplicateKeys();
                }
                return false;
            }
        }

        bool parse_literal( const char *lit, const std::size_t lit_len ) noexcept {
            if( static_cast<std::size_t>( end_ - cur_ ) < lit_len ||
                std::memcmp( cur_, lit, lit_len ) != 0 ) {
                return false;
            }
            cur_ += lit_len;
            return cur_ >= end_ || !is_number_continuation( *cur_ );
        }

        bool parse_value( const int depth ) {
            if( depth > kMaxJsonNestingDepth || cur_ >= end_ ) {
                return false;
            }
            switch( *cur_ ) {
                case '{':
                    return parse_object( depth );
                case '[':
                    return parse_array( depth );
                case '"': {
                    std::string_view sv;
                    if( !scan_string_view( sv ) ) {
                        return false;
                    }
                    emit_string_value( sv );
                    return true;
                }
                case 't':
                    if( !parse_literal( "true", 4U ) ) {
                        return false;
                    }
                    fbb_.Bool( true );
                    return true;
                case 'f':
                    if( !parse_literal( "false", 5U ) ) {
                        return false;
                    }
                    fbb_.Bool( false );
                    return true;
                case 'n':
                    if( !parse_literal( "null", 4U ) ) {
                        return false;
                    }
                    fbb_.Null();
                    return true;
                default:
                    if( *cur_ == '-' || ( *cur_ >= '0' && *cur_ <= '9' ) ) {
                        return parse_number();
                    }
                    return false;
            }
        }

        const char *cur_ = nullptr;
        const char *end_ = nullptr;
        flexbuffers::Builder fbb_;
        FastKeyPool keys_;
        std::array < PooledShortString, kShortStringPoolMask + 1U > string_pool_{};
        std::string scratch_;
};

} // namespace

bool try_parse_json_to_flexbuffer_fast( const char *data, const std::size_t len,
                                        std::vector<std::uint8_t> &out_buffer )
{
    if( data == nullptr || len == 0 ) {
        return false;
    }
    FastJsonFlexParser parser( data, len );
    return parser.parse( out_buffer );
}

} // namespace ccb::systems
