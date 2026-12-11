#include "sim/inspect/inspector.h"

#include <cctype>
#include <cerrno>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <limits>
#include <type_traits>
#include <utility>
#include <variant>
#include <vector>

namespace ccb::sim
{

namespace
{

inspect_apply_result fail_apply( const core::status_code code, std::string message )
{
    return inspect_apply_result{
        core::status::failure( code, std::move( message ) ),
        std::nullopt
    };
}

std::string trim_ascii( const std::string &input )
{
    std::size_t begin = 0;
    while( begin < input.size() &&
           std::isspace( static_cast<unsigned char>( input[begin] ) ) != 0 ) {
        ++begin;
    }
    std::size_t end = input.size();
    while( end > begin &&
           std::isspace( static_cast<unsigned char>( input[end - 1] ) ) != 0 ) {
        --end;
    }
    return input.substr( begin, end - begin );
}

bool parse_bool( const std::string &repr, bool &out_value )
{
    std::string lower = trim_ascii( repr );
    for( char &ch : lower ) {
        ch = static_cast<char>( std::tolower( static_cast<unsigned char>( ch ) ) );
    }
    if( lower == "true" || lower == "1" || lower == "yes" ) {
        out_value = true;
        return true;
    }
    if( lower == "false" || lower == "0" || lower == "no" ) {
        out_value = false;
        return true;
    }
    return false;
}

bool parse_int64( const std::string &repr, std::int64_t &out_value )
{
    const std::string trimmed = trim_ascii( repr );
    if( trimmed.empty() ) {
        return false;
    }
    errno = 0;
    char *end = nullptr;
    const long long parsed = std::strtoll( trimmed.c_str(), &end, 10 );
    if( end == trimmed.c_str() || *end != '\0' || errno == ERANGE ) {
        return false;
    }
    if( parsed < std::numeric_limits<std::int64_t>::min() ||
        parsed > std::numeric_limits<std::int64_t>::max() ) {
        return false;
    }
    out_value = static_cast<std::int64_t>( parsed );
    return true;
}

bool parse_double( const std::string &repr, double &out_value )
{
    const std::string trimmed = trim_ascii( repr );
    if( trimmed.empty() ) {
        return false;
    }
    errno = 0;
    char *end = nullptr;
    const double parsed = std::strtod( trimmed.c_str(), &end );
    if( end == trimmed.c_str() || *end != '\0' || !std::isfinite( parsed ) ) {
        return false;
    }
    if( errno == ERANGE && parsed == 0.0 ) {
        return false;
    }
    out_value = parsed;
    return true;
}

bool parse_coord_component( const std::string &token, int &out_value )
{
    std::int64_t parsed = 0;
    if( !parse_int64( token, parsed ) ) {
        return false;
    }
    if( parsed < std::numeric_limits<int>::min() ||
        parsed > std::numeric_limits<int>::max() ) {
        return false;
    }
    out_value = static_cast<int>( parsed );
    return true;
}

bool parse_world_coord( const std::string &repr, protocol::world_coord &out_coord )
{
    std::string body = trim_ascii( repr );
    if( body.empty() ) {
        return false;
    }
    if( body.front() == '(' || body.back() == ')' ) {
        if( body.size() < 2 || body.front() != '(' || body.back() != ')' ) {
            return false;
        }
        body = trim_ascii( body.substr( 1, body.size() - 2 ) );
        if( body.empty() ) {
            return false;
        }
    }

    std::vector<std::string> parts;
    if( body.find( ',' ) != std::string::npos ) {
        std::size_t start = 0;
        while( true ) {
            const std::size_t comma = body.find( ',', start );
            if( comma == std::string::npos ) {
                parts.push_back( trim_ascii( body.substr( start ) ) );
                break;
            }
            parts.push_back( trim_ascii( body.substr( start, comma - start ) ) );
            start = comma + 1;
        }
    } else {
        std::size_t idx = 0;
        while( idx < body.size() ) {
            while( idx < body.size() &&
                   std::isspace( static_cast<unsigned char>( body[idx] ) ) != 0 ) {
                ++idx;
            }
            if( idx >= body.size() ) {
                break;
            }
            const std::size_t start = idx;
            while( idx < body.size() &&
                   std::isspace( static_cast<unsigned char>( body[idx] ) ) == 0 ) {
                ++idx;
            }
            parts.push_back( body.substr( start, idx - start ) );
        }
    }

    if( parts.size() != 3 ) {
        return false;
    }

    int x = 0;
    int y = 0;
    int z = 0;
    if( !parse_coord_component( parts[0], x ) ||
        !parse_coord_component( parts[1], y ) ||
        !parse_coord_component( parts[2], z ) ) {
        return false;
    }
    out_coord = protocol::world_coord{ x, y, z };
    return true;
}

bool coerce_string_to_schema_type( const protocol::property_value &schema_value,
                                   const std::string &value_repr,
                                   protocol::property_value &out_value,
                                   std::string &out_error )
{
    return std::visit(
    [&]( const auto & current ) -> bool {
        using value_t = std::decay_t<decltype( current )>;
        if constexpr( std::is_same_v<value_t, bool> )
        {
            bool parsed = false;
            if( !parse_bool( value_repr, parsed ) ) {
                out_error = "Invalid boolean representation: " + value_repr;
                return false;
            }
            out_value = parsed;
            return true;
        } else if constexpr( std::is_same_v<value_t, std::int64_t> )
        {
            std::int64_t parsed = 0;
            if( !parse_int64( value_repr, parsed ) ) {
                out_error = "Invalid int64 representation: " + value_repr;
                return false;
            }
            out_value = parsed;
            return true;
        } else if constexpr( std::is_same_v<value_t, double> )
        {
            double parsed = 0.0;
            if( !parse_double( value_repr, parsed ) ) {
                out_error = "Invalid double representation: " + value_repr;
                return false;
            }
            out_value = parsed;
            return true;
        } else if constexpr( std::is_same_v<value_t, std::string> )
        {
            out_value = value_repr;
            return true;
        } else
        {
            protocol::world_coord parsed;
            if( !parse_world_coord( value_repr, parsed ) ) {
                out_error = "Invalid world_coord representation: " + value_repr;
                return false;
            }
            out_value = parsed;
            return true;
        }
    },
    schema_value );
}

core::status resolve_editable_field( const inspect_engine &engine,
                                     const inspect_target_iface &backend,
                                     const protocol::world_target &target,
                                     const std::string &key,
                                     protocol::property_field &out_field )
{
    protocol::inspect_snapshot snapshot;
    const core::status read_status = engine.read_snapshot( backend, target, snapshot );
    if( !read_status.ok() ) {
        return read_status;
    }

    if( key.empty() ) {
        return core::status::failure( core::status_code::invalid_argument,
                                      "Property key must not be empty" );
    }

    for( const protocol::property_field &field : snapshot.fields ) {
        if( field.key == key ) {
            if( field.read_only ) {
                return core::status::failure( core::status_code::precondition_failed,
                                              "Property is read-only: " + key );
            }
            out_field = field;
            return core::status::success();
        }
    }

    return core::status::failure( core::status_code::not_found,
                                  "Unknown property key: " + key );
}

inspect_apply_result commit_patch( inspect_target_iface &backend,
                                   const protocol::world_target &target,
                                   const protocol::property_patch &patch )
{
    protocol::property_value prev_value;
    std::string err;
    if( !backend.apply_patch( target, patch, prev_value, err ) ) {
        return fail_apply(
                   core::status_code::precondition_failed,
                   err.empty() ? "Failed to apply property patch" : std::move( err ) );
    }
    return inspect_apply_result{
        core::status::success(),
        protocol::property_patch{ patch.key, std::move( prev_value ) }
    };
}

} // namespace

core::status inspect_engine::read_snapshot( const inspect_target_iface &backend,
        const protocol::world_target &target,
        protocol::inspect_snapshot &out_snapshot ) const
{
    std::string err;
    if( !backend.inspect_target( target, out_snapshot, err ) ) {
        return core::status::failure(
                   core::status_code::not_found,
                   err.empty() ? "Failed to inspect target" : std::move( err ) );
    }
    return core::status::success();
}

inspect_apply_result inspect_engine::apply_typed_patch( inspect_target_iface &backend,
        const protocol::world_target &target,
        const protocol::property_patch &patch ) const
{
    protocol::property_field field;
    const core::status resolve_status =
        resolve_editable_field( *this, backend, target, patch.key, field );
    if( !resolve_status.ok() ) {
        return inspect_apply_result{ resolve_status, std::nullopt };
    }
    if( patch.value.index() != field.value.index() ) {
        return fail_apply( core::status_code::invalid_argument,
                           "Property type mismatch for key: " + patch.key );
    }
    return commit_patch( backend, target, patch );
}

inspect_apply_result inspect_engine::apply_string_edit( inspect_target_iface &backend,
        const protocol::world_target &target,
        const std::string &key,
        const std::string &value_repr ) const
{
    protocol::property_field field;
    const core::status resolve_status =
        resolve_editable_field( *this, backend, target, key, field );
    if( !resolve_status.ok() ) {
        return inspect_apply_result{ resolve_status, std::nullopt };
    }

    protocol::property_value parsed_value;
    std::string parse_err;
    if( !coerce_string_to_schema_type( field.value, value_repr, parsed_value, parse_err ) ) {
        return fail_apply( core::status_code::invalid_argument, std::move( parse_err ) );
    }

    return commit_patch( backend, target, protocol::property_patch{ key, std::move( parsed_value ) } );
}

} // namespace ccb::sim
