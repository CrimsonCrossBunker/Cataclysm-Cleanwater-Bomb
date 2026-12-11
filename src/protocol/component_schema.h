#pragma once
#ifndef CATA_SRC_PROTOCOL_COMPONENT_SCHEMA_H
#define CATA_SRC_PROTOCOL_COMPONENT_SCHEMA_H

#include <algorithm>
#include <cstdint>
#include <cstring>
#include <functional>
#include <iomanip>
#include <locale>
#include <optional>
#include <sstream>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>
#include <variant>
#include <vector>

namespace ccb::protocol
{

using schema_version_t = std::uint32_t;
using field_value = std::variant<bool, std::int64_t, std::uint64_t, double, std::string>;

struct legacy_scale_rule {
    schema_version_t max_legacy_version = 0;
    std::int64_t scale_num = 1;
    std::int64_t scale_den = 1;
    bool enabled = false;
};

inline field_value apply_legacy_scale( field_value val,
                                       const schema_version_t source_version,
                                       const legacy_scale_rule &rule )
{
    if( !rule.enabled || source_version > rule.max_legacy_version || rule.scale_den == 0 ) {
        return val;
    }
    if( const auto *iv = std::get_if<std::int64_t>( &val ) ) {
        return static_cast<std::int64_t>( ( *iv * rule.scale_num ) / rule.scale_den );
    }
    if( const auto *uv = std::get_if<std::uint64_t>( &val ) ) {
        const std::int64_t scaled =
            ( static_cast<std::int64_t>( *uv ) * rule.scale_num ) / rule.scale_den;
        return scaled >= 0 ? static_cast<std::uint64_t>( scaled ) : std::uint64_t{ 0 };
    }
    if( const auto *dv = std::get_if<double>( &val ) ) {
        return ( *dv * static_cast<double>( rule.scale_num ) ) /
               static_cast<double>( rule.scale_den );
    }
    return val;
}

template<typename Record>
struct field_descriptor {
    std::string_view name;
    std::string_view legacy_alias;
    schema_version_t min_schema_version = 1;
    field_value default_value;
    legacy_scale_rule scale_rule;
    std::function<field_value( const Record & )> getter;
    std::function<bool( Record &, const field_value & )> setter;
};

template<typename Record>
field_descriptor<Record> make_accessor_field(
    std::string_view name,
    std::function<field_value( const Record & )> getter,
    std::function<bool( Record &, const field_value & )> setter,
    field_value default_value,
    schema_version_t min_schema_version = 1,
    std::string_view legacy_alias = {},
    legacy_scale_rule scale_rule = {} )
{
    return field_descriptor<Record>{
        name,
        legacy_alias,
        min_schema_version,
        std::move( default_value ),
        scale_rule,
        std::move( getter ),
        std::move( setter )
    };
}

template<typename Record>
field_descriptor<Record> make_bool_field(
    std::string_view name,
    bool Record::*member,
    bool default_val = false,
    schema_version_t min_schema_version = 1,
    std::string_view legacy_alias = {} )
{
    return make_accessor_field<Record>(
        name,
    [member]( const Record & r ) -> field_value {
        return r.*member;
    },
    [member]( Record & r, const field_value & v ) -> bool {
        if( const auto *bv = std::get_if<bool>( &v ) ) {
            r.*member = *bv;
            return true;
        }
        return false;
    },
    field_value{ default_val },
    min_schema_version,
    legacy_alias );
}

template<typename Record, typename IntT>
field_descriptor<Record> make_int_field(
    std::string_view name,
    IntT Record::*member,
    IntT default_val = 0,
    schema_version_t min_schema_version = 1,
    std::string_view legacy_alias = {},
    legacy_scale_rule scale_rule = {} )
{
    if constexpr( std::is_unsigned_v<IntT> ) {
        return make_accessor_field<Record>(
            name,
        [member]( const Record & r ) -> field_value {
            return static_cast<std::uint64_t>( r.*member );
        },
        [member]( Record & r, const field_value & v ) -> bool {
            if( const auto *uv = std::get_if<std::uint64_t>( &v ) ) {
                r.*member = static_cast<IntT>( *uv );
                return true;
            }
            if( const auto *iv = std::get_if<std::int64_t>( &v ) ) {
                if( *iv < 0 ) {
                    return false;
                }
                r.*member = static_cast<IntT>( *iv );
                return true;
            }
            return false;
        },
        field_value{ static_cast<std::uint64_t>( default_val ) },
        min_schema_version,
        legacy_alias,
        scale_rule );
    } else {
        return make_accessor_field<Record>(
            name,
        [member]( const Record & r ) -> field_value {
            return static_cast<std::int64_t>( r.*member );
        },
        [member]( Record & r, const field_value & v ) -> bool {
            if( const auto *iv = std::get_if<std::int64_t>( &v ) ) {
                r.*member = static_cast<IntT>( *iv );
                return true;
            }
            if( const auto *uv = std::get_if<std::uint64_t>( &v ) ) {
                r.*member = static_cast<IntT>( *uv );
                return true;
            }
            return false;
        },
        field_value{ static_cast<std::int64_t>( default_val ) },
        min_schema_version,
        legacy_alias,
        scale_rule );
    }
}

template<typename Record, typename FloatT>
field_descriptor<Record> make_double_field(
    std::string_view name,
    FloatT Record::*member,
    FloatT default_val = 0,
    schema_version_t min_schema_version = 1,
    std::string_view legacy_alias = {} )
{
    return make_accessor_field<Record>(
        name,
    [member]( const Record & r ) -> field_value {
        return static_cast<double>( r.*member );
    },
    [member]( Record & r, const field_value & v ) -> bool {
        if( const auto *dv = std::get_if<double>( &v ) ) {
            r.*member = static_cast<FloatT>( *dv );
            return true;
        }
        if( const auto *iv = std::get_if<std::int64_t>( &v ) ) {
            r.*member = static_cast<FloatT>( *iv );
            return true;
        }
        return false;
    },
    field_value{ static_cast<double>( default_val ) },
    min_schema_version,
    legacy_alias );
}

template<typename Record>
field_descriptor<Record> make_string_field(
    std::string_view name,
    std::string Record::*member,
    std::string default_val = {},
    schema_version_t min_schema_version = 1,
    std::string_view legacy_alias = {} )
{
    return make_accessor_field<Record>(
        name,
    [member]( const Record & r ) -> field_value {
        return r.*member;
    },
    [member]( Record & r, const field_value & v ) -> bool {
        if( const auto *sv = std::get_if<std::string>( &v ) ) {
            r.*member = *sv;
            return true;
        }
        return false;
    },
    field_value{ std::move( default_val ) },
    min_schema_version,
    legacy_alias );
}

template<typename Record>
struct component_schema {
    std::string_view schema_name;
    schema_version_t current_version = 1;
    std::vector<field_descriptor<Record>> fields;

    void apply_defaults( Record &out ) const {
        for( const field_descriptor<Record> &f : fields ) {
            if( f.setter ) {
                f.setter( out, f.default_value );
            }
        }
    }

    const field_descriptor<Record> *find_field( std::string_view key ) const noexcept {
        for( const field_descriptor<Record> &f : fields ) {
            if( f.name == key || ( !f.legacy_alias.empty() && f.legacy_alias == key ) ) {
                return &f;
            }
        }
        return nullptr;
    }
};

namespace detail
{

inline constexpr std::uint8_t BIN_MAGIC[4] = { 'C', 'C', 'B', 'S' };
inline constexpr std::uint8_t TAG_BOOL = 0;
inline constexpr std::uint8_t TAG_I64 = 1;
inline constexpr std::uint8_t TAG_U64 = 2;
inline constexpr std::uint8_t TAG_F64 = 3;
inline constexpr std::uint8_t TAG_STR = 4;

inline void append_u8( std::vector<std::uint8_t> &out, std::uint8_t v )
{
    out.push_back( v );
}

inline void append_u16( std::vector<std::uint8_t> &out, std::uint16_t v )
{
    out.push_back( static_cast<std::uint8_t>( v & 0xFFU ) );
    out.push_back( static_cast<std::uint8_t>( ( v >> 8 ) & 0xFFU ) );
}

inline void append_u32( std::vector<std::uint8_t> &out, std::uint32_t v )
{
    for( int i = 0; i < 4; ++i ) {
        out.push_back( static_cast<std::uint8_t>( ( v >> ( i * 8 ) ) & 0xFFU ) );
    }
}

inline void append_u64( std::vector<std::uint8_t> &out, std::uint64_t v )
{
    for( int i = 0; i < 8; ++i ) {
        out.push_back( static_cast<std::uint8_t>( ( v >> ( i * 8 ) ) & 0xFFU ) );
    }
}

inline void append_str( std::vector<std::uint8_t> &out, std::string_view s )
{
    append_u32( out, static_cast<std::uint32_t>( s.size() ) );
    out.insert( out.end(), s.begin(), s.end() );
}

inline bool read_u8( const std::uint8_t *data, std::size_t size, std::size_t &offset,
                     std::uint8_t &out ) noexcept
{
    if( offset + 1 > size ) {
        return false;
    }
    out = data[offset++];
    return true;
}

inline bool read_u16( const std::uint8_t *data, std::size_t size, std::size_t &offset,
                      std::uint16_t &out ) noexcept
{
    if( offset + 2 > size ) {
        return false;
    }
    out = static_cast<std::uint16_t>( data[offset] ) |
          ( static_cast<std::uint16_t>( data[offset + 1] ) << 8 );
    offset += 2;
    return true;
}

inline bool read_u32( const std::uint8_t *data, std::size_t size, std::size_t &offset,
                      std::uint32_t &out ) noexcept
{
    if( offset + 4 > size ) {
        return false;
    }
    out = 0;
    for( int i = 0; i < 4; ++i ) {
        out |= static_cast<std::uint32_t>( data[offset + i] ) << ( i * 8 );
    }
    offset += 4;
    return true;
}

inline bool read_u64( const std::uint8_t *data, std::size_t size, std::size_t &offset,
                      std::uint64_t &out ) noexcept
{
    if( offset + 8 > size ) {
        return false;
    }
    out = 0;
    for( int i = 0; i < 8; ++i ) {
        out |= static_cast<std::uint64_t>( data[offset + i] ) << ( i * 8 );
    }
    offset += 8;
    return true;
}

inline bool read_str( const std::uint8_t *data, std::size_t size, std::size_t &offset,
                      std::string &out )
{
    std::uint32_t len = 0;
    if( !read_u32( data, size, offset, len ) || offset + len > size ) {
        return false;
    }
    out.assign( reinterpret_cast<const char *>( data + offset ), len );
    offset += len;
    return true;
}

inline void append_field_value( std::vector<std::uint8_t> &out, const field_value &val )
{
    if( const auto *bv = std::get_if<bool>( &val ) ) {
        append_u8( out, TAG_BOOL );
        append_u8( out, *bv ? 1 : 0 );
    } else if( const auto *iv = std::get_if<std::int64_t>( &val ) ) {
        append_u8( out, TAG_I64 );
        append_u64( out, static_cast<std::uint64_t>( *iv ) );
    } else if( const auto *uv = std::get_if<std::uint64_t>( &val ) ) {
        append_u8( out, TAG_U64 );
        append_u64( out, *uv );
    } else if( const auto *dv = std::get_if<double>( &val ) ) {
        static_assert( sizeof( double ) == sizeof( std::uint64_t ),
                       "IEC 559 double size expected" );
        std::uint64_t bits = 0;
        std::memcpy( &bits, dv, sizeof( bits ) );
        append_u8( out, TAG_F64 );
        append_u64( out, bits );
    } else if( const auto *sv = std::get_if<std::string>( &val ) ) {
        append_u8( out, TAG_STR );
        append_str( out, *sv );
    }
}

inline bool read_field_value( const std::uint8_t *data, std::size_t size, std::size_t &offset,
                              field_value &out )
{
    std::uint8_t tag = 0;
    if( !read_u8( data, size, offset, tag ) ) {
        return false;
    }
    switch( tag ) {
        case TAG_BOOL: {
            std::uint8_t b = 0;
            if( !read_u8( data, size, offset, b ) ) {
                return false;
            }
            out = ( b != 0 );
            return true;
        }
        case TAG_I64: {
            std::uint64_t raw = 0;
            if( !read_u64( data, size, offset, raw ) ) {
                return false;
            }
            out = static_cast<std::int64_t>( raw );
            return true;
        }
        case TAG_U64: {
            std::uint64_t raw = 0;
            if( !read_u64( data, size, offset, raw ) ) {
                return false;
            }
            out = raw;
            return true;
        }
        case TAG_F64: {
            std::uint64_t bits = 0;
            if( !read_u64( data, size, offset, bits ) ) {
                return false;
            }
            double dv = 0.0;
            std::memcpy( &dv, &bits, sizeof( dv ) );
            out = dv;
            return true;
        }
        case TAG_STR: {
            std::string s;
            if( !read_str( data, size, offset, s ) ) {
                return false;
            }
            out = std::move( s );
            return true;
        }
        default:
            return false;
    }
}

} // namespace detail

template<typename Record>
void append_encoded_component_binary(
    const component_schema<Record> &schema,
    const Record &rec,
    std::vector<std::uint8_t> &out,
    std::optional<schema_version_t> version_override = std::nullopt )
{
    const schema_version_t target_ver = version_override.value_or( schema.current_version );
    for( const std::uint8_t b : detail::BIN_MAGIC ) {
        detail::append_u8( out, b );
    }
    detail::append_str( out, schema.schema_name );
    detail::append_u32( out, target_ver );

    std::uint16_t count = 0;
    for( const field_descriptor<Record> &f : schema.fields ) {
        if( f.min_schema_version <= target_ver && f.getter ) {
            ++count;
        }
    }
    detail::append_u16( out, count );
    for( const field_descriptor<Record> &f : schema.fields ) {
        if( f.min_schema_version <= target_ver && f.getter ) {
            detail::append_u16( out, static_cast<std::uint16_t>( f.name.size() ) );
            out.insert( out.end(), f.name.begin(), f.name.end() );
            detail::append_field_value( out, f.getter( rec ) );
        }
    }
}

template<typename Record>
std::vector<std::uint8_t> encode_component_binary(
    const component_schema<Record> &schema,
    const Record &rec,
    std::optional<schema_version_t> version_override = std::nullopt )
{
    std::vector<std::uint8_t> out;
    out.reserve( 64 );
    append_encoded_component_binary( schema, rec, out, version_override );
    return out;
}

template<typename Record>
bool decode_component_binary_at(
    const component_schema<Record> &schema,
    const std::uint8_t *data,
    const std::size_t size,
    std::size_t &offset,
    Record &out,
    schema_version_t *out_decoded_version = nullptr )
{
    if( data == nullptr || offset + 4 > size ) {
        return false;
    }
    for( std::size_t i = 0; i < 4; ++i ) {
        if( data[offset + i] != detail::BIN_MAGIC[i] ) {
            return false;
        }
    }
    offset += 4;

    std::string encoded_name;
    if( !detail::read_str( data, size, offset, encoded_name ) ||
        encoded_name != schema.schema_name ) {
        return false;
    }

    schema_version_t decoded_version = 0;
    std::uint16_t field_count = 0;
    if( !detail::read_u32( data, size, offset, decoded_version ) ||
        !detail::read_u16( data, size, offset, field_count ) ) {
        return false;
    }

    schema.apply_defaults( out );
    if( out_decoded_version != nullptr ) {
        *out_decoded_version = decoded_version;
    }

    for( std::uint16_t i = 0; i < field_count; ++i ) {
        std::uint16_t key_len = 0;
        if( !detail::read_u16( data, size, offset, key_len ) || offset + key_len > size ) {
            return false;
        }
        const std::string_view key( reinterpret_cast<const char *>( data + offset ), key_len );
        offset += key_len;

        field_value val;
        if( !detail::read_field_value( data, size, offset, val ) ) {
            return false;
        }

        if( const field_descriptor<Record> *desc = schema.find_field( key ) ) {
            val = apply_legacy_scale( std::move( val ), decoded_version, desc->scale_rule );
            if( desc->setter && !desc->setter( out, val ) ) {
                return false;
            }
        }
    }
    return true;
}

template<typename Record>
bool decode_component_binary(
    const component_schema<Record> &schema,
    const std::vector<std::uint8_t> &bytes,
    Record &out,
    schema_version_t *out_decoded_version = nullptr )
{
    std::size_t offset = 0;
    if( !decode_component_binary_at(
            schema, bytes.data(), bytes.size(), offset, out, out_decoded_version ) ) {
        return false;
    }
    return offset == bytes.size();
}

inline std::string json_escape_string( std::string_view s )
{
    std::string out;
    out.reserve( s.size() + 4 );
    out.push_back( '"' );
    for( const unsigned char uc : s ) {
        switch( uc ) {
            case '"':
                out.append( "\\\"" );
                break;
            case '\\':
                out.append( "\\\\" );
                break;
            case '\b':
                out.append( "\\b" );
                break;
            case '\f':
                out.append( "\\f" );
                break;
            case '\n':
                out.append( "\\n" );
                break;
            case '\r':
                out.append( "\\r" );
                break;
            case '\t':
                out.append( "\\t" );
                break;
            default:
                if( uc < 0x20U ) {
                    static constexpr char hex[] = "0123456789abcdef";
                    out.append( "\\u00" );
                    out.push_back( hex[( uc >> 4 ) & 0xFU] );
                    out.push_back( hex[uc & 0xFU] );
                } else {
                    out.push_back( static_cast<char>( uc ) );
                }
                break;
        }
    }
    out.push_back( '"' );
    return out;
}

template<typename Record>
std::string encode_component_json_object(
    const component_schema<Record> &schema,
    const Record &rec,
    bool include_version = true )
{
    std::ostringstream os;
    os.imbue( std::locale::classic() );
    os << '{';
    bool first = true;
    if( include_version ) {
        os << "\"schema_version\":" << schema.current_version;
        first = false;
    }
    for( const field_descriptor<Record> &f : schema.fields ) {
        if( f.min_schema_version > schema.current_version || !f.getter ) {
            continue;
        }
        if( !first ) {
            os << ',';
        }
        first = false;
        os << json_escape_string( f.name ) << ':';
        const field_value val = f.getter( rec );
        if( const auto *bv = std::get_if<bool>( &val ) ) {
            os << ( *bv ? "true" : "false" );
        } else if( const auto *iv = std::get_if<std::int64_t>( &val ) ) {
            os << *iv;
        } else if( const auto *uv = std::get_if<std::uint64_t>( &val ) ) {
            os << *uv;
        } else if( const auto *dv = std::get_if<double>( &val ) ) {
            os << std::setprecision( 15 ) << *dv;
        } else if( const auto *sv = std::get_if<std::string>( &val ) ) {
            os << json_escape_string( *sv );
        }
    }
    os << '}';
    return os.str();
}

} // namespace ccb::protocol

#endif // CATA_SRC_PROTOCOL_COMPONENT_SCHEMA_H
