#include "scripting/lua_platform/lua_platform_state.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <ostream>
#include <sstream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>
#include <vector>

#include "domains/systems/flexbuffer_json.h"
#include "domains/map/point.h"

namespace ccb::sim::scripting
{

void script_null_value::serialize( JsonOut &json ) const
{
    json.write_null();
}

void script_persistent_tripoint::serialize( JsonOut &json ) const
{
    json.start_array();
    json.write( value.x );
    json.write( value.y );
    json.write( value.z );
    json.end_array();
}

script_array_value::script_array_value( script_persistent_array value ) :
    value_( std::make_shared<const script_persistent_array>( std::move( value ) ) ) {}

const script_persistent_array &script_array_value::get() const
{
    return *value_;
}

bool script_array_value::operator==( const script_array_value &other ) const
{
    return get().values == other.get().values;
}

bool script_array_value::operator!=( const script_array_value &other ) const
{
    return !( *this == other );
}

void script_array_value::serialize( JsonOut &json ) const
{
    json.start_array();
    for( const script_persistent_value &value : value_->values ) {
        json.start_object();
        detail::write_persistent_value( json, value );
        json.end_object();
    }
    json.end_array();
}

script_map_value::script_map_value( script_persistent_map value ) :
    value_( std::make_shared<const script_persistent_map>( std::move( value ) ) ) {}

const script_persistent_map &script_map_value::get() const
{
    return *value_;
}

bool script_map_value::operator==( const script_map_value &other ) const
{
    return get().values == other.get().values;
}

bool script_map_value::operator!=( const script_map_value &other ) const
{
    return !( *this == other );
}

void script_map_value::serialize( JsonOut &json ) const
{
    json.start_object();
    for( const auto &[key, value] : value_->values ) {
        json.member( key );
        json.start_object();
        detail::write_persistent_value( json, value );
        json.end_object();
    }
    json.end_object();
}

namespace
{

constexpr int persistent_state_format_version = 1;

std::size_t value_storage_size( const script_persistent_value &value )
{
    return std::visit( []( const auto & entry ) -> std::size_t {
        using value_type = std::decay_t<decltype( entry )>;
        if constexpr( std::is_same_v<value_type, std::string> )
        {
            return entry.size();
        } else if constexpr( std::is_same_v<value_type, script_array_value> )
        {
            std::size_t bytes = sizeof( entry );
            for( const auto &child : entry.get().values ) {
                bytes += value_storage_size( child );
            }
            return bytes;
        } else if constexpr( std::is_same_v<value_type, script_map_value> )
        {
            std::size_t bytes = sizeof( entry );
            for( const auto &[key, child] : entry.get().values ) {
                bytes += key.size() + value_storage_size( child );
            }
            return bytes;
        } else
        {
            return sizeof( entry );
        }
    }, value );
}

std::size_t state_storage_size( const script_persistent_state &state )
{
    std::size_t result = 0;
    for( const auto &[key, value] : state ) {
        result += key.size() + value_storage_size( value );
    }
    return result;
}

void validate_value( const script_persistent_value &value, const int depth, std::size_t &nodes )
{
    if( ++nodes > 512 || depth > 8 ) {
        throw std::invalid_argument( "Lua persistent array exceeds structural limits" );
    }
    if( const std::string *string_value = std::get_if<std::string>( &value ) ) {
        if( string_value->size() > persistent_state_max_string_bytes ) {
            throw std::invalid_argument( "Lua persistent state string exceeds 64 KiB" );
        }
    }
    if( const double *number = std::get_if<double>( &value ) ) {
        if( !std::isfinite( *number ) ) {
            throw std::invalid_argument( "Lua persistent state numbers must be finite" );
        }
    }
    if( const auto *array = std::get_if<script_array_value>( &value ) ) {
        for( const auto &child : array->get().values ) {
            validate_value( child, depth + 1, nodes );
        }
    }
    if( const auto *map_val = std::get_if<script_map_value>( &value ) ) {
        for( const auto &[child_key, child] : map_val->get().values ) {
            if( child_key.empty() || child_key.size() > persistent_state_max_key_bytes ) {
                throw std::invalid_argument( "Lua persistent map key exceeds structural limits" );
            }
            validate_value( child, depth + 1, nodes );
        }
    }
}

void validate_key_and_value( std::string_view key, const script_persistent_value &value )
{
    if( key.empty() ) {
        throw std::invalid_argument( "Lua persistent state keys cannot be empty" );
    }
    if( key.size() > persistent_state_max_key_bytes ) {
        throw std::invalid_argument( "Lua persistent state key exceeds 256 bytes" );
    }
    std::size_t nodes = 0;
    validate_value( value, 0, nodes );
}

void validate_state( const script_persistent_state &state )
{
    if( state.size() > persistent_state_max_keys ) {
        throw std::invalid_argument( "Lua persistent state exceeds 1024 keys" );
    }
    for( const auto &[key, value] : state ) {
        validate_key_and_value( key, value );
    }
    if( state_storage_size( state ) > persistent_state_max_value_bytes ) {
        throw std::invalid_argument( "Lua persistent state exceeds 512 KiB" );
    }
}

} // namespace

detail::bounded_state_output_buffer::bounded_state_output_buffer(
    const std::size_t maximum_bytes, std::string limit_error ) :
    maximum_bytes_( maximum_bytes ), limit_error_( std::move( limit_error ) )
{}

const std::string &detail::bounded_state_output_buffer::str() const noexcept
{
    return output_;
}

std::streamsize detail::bounded_state_output_buffer::xsputn( const char *data,
        const std::streamsize count )
{
    if( count < 0 || static_cast<std::uintmax_t>( count ) > maximum_bytes_ - output_.size() ) {
        throw std::invalid_argument( limit_error_ );
    }
    if( count != 0 ) {
        output_.append( data, static_cast<std::size_t>( count ) );
    }
    return count;
}

std::streambuf::int_type detail::bounded_state_output_buffer::overflow( const int_type ch )
{
    if( traits_type::eq_int_type( ch, traits_type::eof() ) ) {
        return traits_type::not_eof( ch );
    }
    const char value = traits_type::to_char_type( ch );
    xsputn( &value, 1 );
    return ch;
}

void detail::write_persistent_value( JsonOut &json, const script_persistent_value &value )
{
    std::visit( [&json]( const auto & entry ) {
        using value_type = std::decay_t<decltype( entry )>;
        if constexpr( std::is_same_v<value_type, bool> ) {
            json.member( "type", "boolean" );
        } else if constexpr( std::is_same_v<value_type, std::int64_t> ) {
            json.member( "type", "integer" );
        } else if constexpr( std::is_same_v<value_type, double> ) {
            json.member( "type", "float" );
        } else if constexpr( std::is_same_v<value_type, script_null_value> ) {
            json.member( "type", "null" );
        } else if constexpr( std::is_same_v<value_type, script_array_value> ) {
            json.member( "type", "array" );
        } else if constexpr( std::is_same_v<value_type, script_map_value> ) {
            json.member( "type", "map" );
        } else if constexpr( std::is_same_v<value_type, script_persistent_tripoint> ) {
            json.member( "type", "tripoint_abs_ms" );
        } else {
            json.member( "type", "string" );
        }
        json.member( "value", entry );
    }, value );
}

static script_persistent_value read_persistent_value_impl( const JsonObject &entry, const int depth,
        std::size_t &nodes )
{
    if( depth > 8 || ++nodes > 512 ) {
        throw std::invalid_argument( "Lua persistent array nesting exceeds 8 levels" );
    }
    const std::string type = entry.get_string( "type" );
    script_persistent_value result;
    if( type == "null" ) {
        if( !entry.get_member( "value" ).test_null() ) {
            throw std::invalid_argument( "Lua null state value must be null" );
        }
        result = script_null_value{};
    } else if( type == "tripoint_abs_ms" ) {
        const JsonArray coordinate = entry.get_array( "value" );
        if( coordinate.size() != 3 ) {
            throw std::invalid_argument( "Persistent tripoint must contain three integers" );
        }
        const auto component = [&coordinate]( const std::size_t index ) {
            const JsonValue value = coordinate[index];
            if( !value.test_int() ) {
                throw std::invalid_argument( "Persistent tripoint component exceeds integer range" );
            }
            return value.get_int_exact();
        };
        result = script_persistent_tripoint{
            tripoint( component( 0 ), component( 1 ), component( 2 ) )
        };
    } else if( type == "array" ) {
        script_persistent_array array;
        for( const JsonObject child : entry.get_array( "value" ) ) {
            if( array.values.size() >= 512 ) {
                throw std::invalid_argument( "Lua persistent array exceeds 512 elements" );
            }
            array.values.push_back( read_persistent_value_impl( child, depth + 1, nodes ) );
        }
        result = script_array_value( std::move( array ) );
    } else if( type == "map" ) {
        script_persistent_map map_val;
        for( const JsonMember member : entry.get_object( "value" ) ) {
            const std::string key = member.name();
            if( key.empty() || key.size() > persistent_state_max_key_bytes ) {
                throw std::invalid_argument( "Lua persistent map key exceeds limits" );
            }
            if( map_val.values.size() >= 512 ) {
                throw std::invalid_argument( "Lua persistent map exceeds 512 entries" );
            }
            map_val.values.emplace( key, read_persistent_value_impl( member.get_object(), depth + 1, nodes ) );
        }
        result = script_map_value( std::move( map_val ) );
    } else if( type == "boolean" ) {
        result = entry.get_bool( "value" );
    } else if( type == "integer" ) {
        result = entry.get_int64( "value" );
    } else if( type == "float" ) {
        result = entry.get_float( "value" );
    } else if( type == "string" ) {
        result = entry.get_string( "value" );
    } else {
        throw std::invalid_argument( "Unknown Lua persistent state value type '" + type + "'" );
    }
    entry.allow_omitted_members();
    return result;
}

script_persistent_value detail::read_persistent_value( const JsonObject &entry )
{
    std::size_t nodes = 0;
    return read_persistent_value_impl( entry, 0, nodes );
}

void assign_persistent_value( script_persistent_state &state, const std::string &key,
                              const script_persistent_value &value )
{
    validate_key_and_value( key, value );
    const auto existing = state.find( key );
    if( existing == state.end() && state.size() >= persistent_state_max_keys ) {
        throw std::invalid_argument( "Lua persistent state exceeds 1024 keys" );
    }

    std::size_t next_size = state_storage_size( state );
    if( existing != state.end() ) {
        next_size -= key.size() + value_storage_size( existing->second );
    }
    next_size += key.size() + value_storage_size( value );
    if( next_size > persistent_state_max_value_bytes ) {
        throw std::invalid_argument( "Lua persistent state exceeds 512 KiB" );
    }
    state[key] = value;
}

void write_persistent_state( std::ostream &output, const script_persistent_state &state )
{
    validate_state( state );

    std::vector<std::string> keys;
    keys.reserve( state.size() );
    for( const auto &[key, value] : state ) {
        static_cast<void>( value );
        keys.push_back( key );
    }
    std::sort( keys.begin(), keys.end() );

    detail::bounded_state_output_buffer storage( persistent_state_max_file_bytes,
            "Lua persistent state file exceeds 1 MiB after JSON encoding" );
    std::ostream buffer( &storage );
    buffer.exceptions( std::ios::badbit | std::ios::failbit );
    JsonOut json( buffer, true );
    // JsonOut defaults to fixed precision; persistent doubles must round-trip.
    buffer.unsetf( std::ios_base::floatfield );
    buffer.precision( std::numeric_limits<double>::max_digits10 );
    json.start_object();
    json.member( "version", persistent_state_format_version );
    json.member( "values" );
    json.start_object();
    for( const std::string &key : keys ) {
        const script_persistent_value &value = state.at( key );
        json.member( key );
        json.start_object();
        detail::write_persistent_value( json, value );
        json.end_object();
    }
    json.end_object();
    json.end_object();

    const std::string &serialized = storage.str();
    output << serialized;
    if( !output ) {
        throw std::runtime_error( "Unable to write Lua persistent state" );
    }
}

script_persistent_state read_persistent_state( const JsonValue &input )
{
    if( !input.test_object() ) {
        throw std::invalid_argument( "Lua persistent state root must be an object" );
    }
    const JsonObject root = input.get_object();
    if( root.get_int( "version" ) != persistent_state_format_version ) {
        throw std::invalid_argument( "Unsupported Lua persistent state version" );
    }
    const JsonObject values = root.get_object( "values" );
    if( values.size() > persistent_state_max_keys ) {
        throw std::invalid_argument( "Lua persistent state exceeds 1024 keys" );
    }

    script_persistent_state result;
    for( const JsonMember member : values ) {
        const std::string key = member.name();
        const JsonObject entry = member.get_object();
        assign_persistent_value( result, key, detail::read_persistent_value( entry ) );
    }
    root.allow_omitted_members();
    return result;
}

script_persistent_state &character_script_state::for_mod( const std::string &mod_id )
{
    ++revision_;
    return mods_[mod_id];
}

const script_persistent_state *character_script_state::find_for_mod(
    const std::string &mod_id ) const noexcept
{
    const auto found = mods_.find( mod_id );
    return found != mods_.end() ? &found->second : nullptr;
}

// try_emplace forwards and moves this state when the mod has no existing entry.
void character_script_state::migrate_legacy( const std::string &mod_id,
        script_persistent_state values ) // NOLINT(performance-unnecessary-value-param)
{
    if( mods_.try_emplace( mod_id, std::move( values ) ).second ) {
        ++revision_;
    }
}

void character_script_state::serialize( JsonOut &json ) const
{
    json.start_object();
    for( const auto &[mod_id, values] : mods_ ) {
        std::ostringstream encoded;
        write_persistent_state( encoded, values );
        json.member( mod_id );
        json.write_raw_value( encoded.str() );
    }
    json.end_object();
}

void character_script_state::deserialize( const JsonObject &json )
{
    std::map<std::string, script_persistent_state> candidate;
    for( const JsonMember member : json ) {
        candidate.emplace( member.name(), read_persistent_state( member ) );
    }
    mods_ = std::move( candidate );
    ++revision_;
}

} // namespace ccb::sim::scripting
