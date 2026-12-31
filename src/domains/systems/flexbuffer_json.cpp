#include "domains/systems/flexbuffer_json.h"

#include <atomic>
#include <cstdint>
#include <cstring>
#include <istream>
#include <limits>
#include <memory>
#include <optional>
#include <sstream>
#include <vector>

#include "domains/systems/cata_unreachable.h"
#include "domains/systems/json.h"

namespace
{
std::atomic_bool report_unvisited_members{true};

std::unique_ptr<std::istream> source_stream_for_error(
    const std::shared_ptr<const parsed_flexbuffer> &root )
{
    std::unique_ptr<std::istream> original = root->get_source_stream();
    if( original ) {
        return original;
    }
    std::string rendered;
    flexbuffer_root_from_storage( root->get_storage() ).ToString( false, true, rendered );
    return std::make_unique<std::istringstream>( std::move( rendered ) );
}
} // namespace

bool Json::globally_report_unvisited_members( bool do_report )
{
    return report_unvisited_members.exchange( do_report );
}

const std::string &Json::flexbuffer_type_to_string( flexbuffers::Type t )
{
    static const std::array<std::string, 36> type_map = { {
            "null",
            "int",
            "uint",
            "float",
            "key",
            "string",
            "indirect_int",
            "indirect_uint",
            "indirect_float",
            "object",
            "array",
            "int_array",
            "uint_array",
            "float_array",
            "key_array",
            "string_array_deprecated",
            "int_tuple_array",
            "uint_tuple_array",
            "float_tuple_array",
            "int_triple_array",
            "uint_triple_array",
            "float_triple_array",
            "int_quad_array",
            "uint_quad_array",
            "float_quad_array",
            "blob",
            "bool",
            "bool_array",
        }
    };
    return type_map[static_cast<unsigned int>( t )];
}

// Advances the given jsin according to the passed JsonPath
static void advance_jsin( TextJsonIn *jsin, flexbuffers::Reference root, const JsonPath &path )
{
    for( JsonPath::index_type idx : path ) {
        if( root.IsMap() ) {
            std::string member = root.AsMap().Keys()[ idx ].AsString().str();
            jsin->start_object();
            while( !jsin->end_object() ) {
                if( jsin->get_member_name() == member ) {
                    break;
                }
                jsin->skip_value();
            }
            root = root.AsVector()[ idx ];
        } else if( root.IsVector() ) {
            jsin->start_array();
            for( size_t i = 0; i < idx && !jsin->end_array(); ++i ) {
                jsin->skip_value();
            }
            root = root.AsVector()[ idx ];
        } else {
            cata_unreachable();
        }
    }
}

std::string Json::get_root_source_path() const
{
    if( root_->get_source_path().empty() ) {
        return std::string{ "<unknown source file>" };
    }
    return root_->get_source_path().u8string();

}

void Json::throw_error( const JsonPath &path, int offset, const std::string &message ) const
{
    std::unique_ptr<std::istream> original_json = source_stream_for_error( root_ );
    std::string source_path = get_root_source_path();
    if( original_json ) {
        TextJsonIn jsin( *original_json, source_path );

        advance_jsin( &jsin, flexbuffer_root_from_storage( root_->get_storage() ), path );

        jsin.error( offset, message );
    } else {
        std::ifstream fake_stream;
        TextJsonIn jsin( fake_stream, source_path );
        jsin.error( offset, message );
    }
}

void Json::throw_error_after( const JsonPath &path, const std::string &message ) const
{
    std::unique_ptr<std::istream> original_json = source_stream_for_error( root_ );
    std::string source_path = get_root_source_path();
    TextJsonIn jsin( *original_json, source_path );

    advance_jsin( &jsin, flexbuffer_root_from_storage( root_->get_storage() ), path );
    jsin.skip_value();

    jsin.error( message );
}

void Json::string_error( const JsonPath &path, int offset, const std::string &message ) const
{
    std::unique_ptr<std::istream> original_json = source_stream_for_error( root_ );
    std::string source_path = get_root_source_path();
    TextJsonIn jsin( *original_json, source_path );

    advance_jsin( &jsin, flexbuffer_root_from_storage( root_->get_storage() ), path );

    jsin.string_error( offset, message );
}

std::string Json::str() const
{
    std::string ret;
    json_.ToString( false, true, ret );
    return ret;
}

JsonValue::operator uint64_t() const
{
    if( json_.IsUInt() ) {
        return json_.AsUInt64();
    }
    if( !json_.IsInt() ) {
        throw_error( "Expected a uint64_t, got " + flexbuffer_type_to_string( json_.GetType() ) );
    }
    const int64_t number = json_.AsInt64();
    if( number < 0 ) {
        throw_error( "uint64_t value out of range" );
    }
    if( number == 0 ) {
        // The FlexBuffers JSON parser stores unsigned values above INT64_MAX as zero.
        std::unique_ptr<std::istream> source = root_->get_source_stream();
        if( source ) {
            TextJsonIn jsin( *source, get_root_source_path() );
            JsonPath path;
            if( parent_path_ ) {
                path = *parent_path_ + path_index_;
            }
            advance_jsin( &jsin, flexbuffer_root_from_storage( root_->get_storage() ), path );
            return jsin.get_uint64();
        }
    }
    return static_cast<uint64_t>( number );
}

int JsonValue::get_int_exact() const
{
    if( !test_int() ) {
        throw_error( "Expected an integer" );
    }
    std::unique_ptr<std::istream> source = root_->get_source_stream();
    if( !source ) {
        // Precompiled FlexBuffers (for example, in an archive) have no JSON source.
        // Check the stored integer without narrowing it to int first.
        if( json_.IsUInt() ) {
            const uint64_t number = json_.AsUInt64();
            if( number > static_cast<uint64_t>( std::numeric_limits<int>::max() ) ) {
                throw_error( "Integer exceeds int range" );
            }
            return static_cast<int>( number );
        }
        const int64_t number = json_.AsInt64();
        if( number < std::numeric_limits<int>::min() ||
            number > std::numeric_limits<int>::max() ) {
            throw_error( "Integer exceeds int range" );
        }
        return static_cast<int>( number );
    }
    TextJsonIn jsin( *source, get_root_source_path() );
    JsonPath path;
    if( parent_path_ ) {
        path = *parent_path_ + path_index_;
    }
    advance_jsin( &jsin, flexbuffer_root_from_storage( root_->get_storage() ), path );
    return jsin.get_int();
}

bool JsonValue::read( bool &b, bool throw_on_error ) const
{
    if( !test_bool() ) {
        return error_or_false( throw_on_error, "Syntax error.  Expected bool" );
    }
    b = get_bool();
    return true;
}
bool JsonValue::read( char &c, bool throw_on_error ) const
{
    if( !test_int() ) {
        return error_or_false( throw_on_error, "Syntax error.  Expected integer" );
    }
    c = get_int();
    return true;
}
bool JsonValue::read( signed char &c, bool throw_on_error ) const
{
    if( !test_int() ) {
        return error_or_false( throw_on_error, "Syntax error.  Expected integer" );
    }
    // TODO: test for overflow
    c = get_int();
    return true;
}
bool JsonValue::read( unsigned char &c, bool throw_on_error ) const
{
    if( !test_int() ) {
        return error_or_false( throw_on_error, "Syntax error.  Expected integer" );
    }
    // TODO: test for overflow
    c = get_int();
    return true;
}
bool JsonValue::read( short unsigned int &s, bool throw_on_error ) const
{
    if( !test_int() ) {
        return error_or_false( throw_on_error, "Syntax error.  Expected integer" );
    }
    // TODO: test for overflow
    s = get_int();
    return true;
}
bool JsonValue::read( short int &s, bool throw_on_error ) const
{
    if( !test_int() ) {
        return error_or_false( throw_on_error, "Syntax error.  Expected integer" );
    }
    // TODO: test for overflow
    s = get_int();
    return true;
}
bool JsonValue::read( int &i, bool throw_on_error ) const
{
    if( !test_int() ) {
        return error_or_false( throw_on_error, "Syntax error.  Expected integer" );
    }
    i = get_int();
    return true;
}
bool JsonValue::read( int64_t &i, bool throw_on_error ) const
{
    if( !test_int() ) {
        return error_or_false( throw_on_error, "Syntax error.  Expected integer" );
    }
    i = get_int64();
    return true;
}
bool JsonValue::read( uint64_t &i, bool throw_on_error ) const
{
    if( !test_int() ) {
        return error_or_false( throw_on_error, "Syntax error.  Expected integer" );
    }
    i = get_uint64();
    return true;
}
bool JsonValue::read( unsigned int &u, bool throw_on_error ) const
{
    if( !test_int() ) {
        return error_or_false( throw_on_error, "Syntax error.  Expected integer" );
    }
    u = get_uint();
    return true;
}
bool JsonValue::read( float &f, bool throw_on_error ) const
{
    if( !test_number() ) {
        return error_or_false( throw_on_error, "Syntax error.  Expected number" );
    }
    f = get_float();
    return true;
}
bool JsonValue::read( double &d, bool throw_on_error ) const
{
    if( !test_number() ) {
        return error_or_false( throw_on_error, "Syntax error.  Expected number" );
    }
    d = get_float();
    return true;
}
bool JsonValue::read( std::string &s, bool throw_on_error ) const
{
    if( !test_string() ) {
        return error_or_false( throw_on_error, "Syntax error.  Expected string" );
    }
    s = get_string();
    return true;
}

void JsonObject::report_unvisited() const
{
#ifndef CATA_IN_TOOL
    if( !std::uncaught_exceptions() && report_unvisited_members && !visited_fields_bitset_.all() ) {
        std::vector<size_t> skipped_members;
        skipped_members.reserve( visited_fields_bitset_.size() );
        tiny_bitset::block_t *bits = visited_fields_bitset_.bits();
        size_t block_idx = 0;
        for( size_t last_whole_block = visited_fields_bitset_.size() / tiny_bitset::kBitsPerBlock;
             block_idx < last_whole_block; ++block_idx ) {
            tiny_bitset::block_t block = bits[block_idx];
            tiny_bitset::block_t mask = tiny_bitset::kLowBit << ( tiny_bitset::kBitsPerBlock - 1 );
            for( size_t bit_idx = 0; bit_idx < tiny_bitset::kBitsPerBlock; ++bit_idx ) {
                if( !( block & mask ) ) {
                    skipped_members.emplace_back( block_idx * tiny_bitset::kBitsPerBlock + bit_idx );
                }
                mask >>= 1;
            }
        }

        tiny_bitset::block_t block = bits[block_idx];
        tiny_bitset::block_t mask = tiny_bitset::kLowBit << ( tiny_bitset::kBitsPerBlock - 1 );
        for( size_t bit_idx = 0, end = visited_fields_bitset_.size() % tiny_bitset::kBitsPerBlock;
             bit_idx < end; ++bit_idx ) {
            if( !( block & mask ) ) {
                skipped_members.emplace_back( block_idx * tiny_bitset::kBitsPerBlock + bit_idx );
            }
            mask >>= 1;
        }

        // Don't error on skipped comments.
        skipped_members.erase( std::remove_if( skipped_members.begin(),
        skipped_members.end(), [this]( size_t idx ) {
            flexbuffers::String name = keys_[idx].AsString();
            return strncmp( "//", name.c_str(), 2 ) == 0 && strcmp( "//~", name.c_str() ) != 0;
        } ), skipped_members.end() );

        if( !skipped_members.empty() ) {
            error_skipped_members( skipped_members );
        }
        visited_fields_bitset_.set_all();
    }
#endif
}

void JsonObject::error_no_member( std::string_view member ) const
{
    std::unique_ptr<std::istream> original_json = source_stream_for_error( root_ );
    std::string source_path = get_root_source_path();
    TextJsonIn jsin( *original_json, source_path );

    advance_jsin( &jsin, flexbuffer_root_from_storage( root_->get_storage() ), path_ );

    TextJsonObject jo = jsin.get_object();
    jo.allow_omitted_members();
    jo.get_member( member );
    // Just to make sure the compiler understands we will error earlier.
    jo.throw_error( str_cat( "Failed to report missing member ", member ) );
}

void JsonObject::error_skipped_members( const std::vector<size_t> &skipped_members ) const
{
    std::unique_ptr<std::istream> original_json = source_stream_for_error( root_ );
    std::string source_path = get_root_source_path();
    TextJsonIn jsin( *original_json, source_path );

    advance_jsin( &jsin, flexbuffer_root_from_storage( root_->get_storage() ), path_ );

    TextJsonObject jo = jsin.get_object();
    jo.allow_omitted_members();
    for( size_t skipped_member_idx : skipped_members ) {
        flexbuffers::String name = keys_[skipped_member_idx].AsString();
        try {
            if( strcmp( "//~", name.c_str() ) == 0 ) {
                jo.throw_error_at(
                    name.c_str(),
                    "\"//~\" should be within a text object and contain comments for translators." );
            } else {
                jo.throw_error_at( name.c_str(),
                                   string_format( "Unread data.  Invalid or misplaced field name \"%s\" in JSON data",
                                                  name.c_str() ) );
            }
        } catch( const JsonError &e ) {
            debugmsg( "(json-error)\n%s", e.what() );
        }
        mark_visited( skipped_member_idx );
    }
}

void JsonObject::throw_error( const std::string &err ) const
{
    Json::throw_error( path_, 0, err );
}

void JsonObject::throw_error_at( std::string_view member, const std::string &err ) const
{
    std::optional<JsonValue> member_opt = get_member_opt( member );
    if( member_opt.has_value() ) {
        ( *member_opt ).throw_error( err );
    } else {
        throw_error( err );
    }
}
