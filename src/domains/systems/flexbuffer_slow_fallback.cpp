#include "domains/systems/fast_flexbuffer_parser.h"

#include <cstdio>
#include <cstring>
#include <limits>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

#include <flatbuffers/flexbuffers.h>
#include <flatbuffers/idl.h>

#include "domains/systems/json.h"

namespace ccb::systems
{

namespace
{

void try_find_and_throw_json_error( TextJsonValue &jv )
{
    if( jv.test_object() ) {
        TextJsonObject jo = jv.get_object();
        for( TextJsonMember jm : jo ) {
            try_find_and_throw_json_error( jm );
        }
    } else if( jv.test_array() ) {
        TextJsonArray ja = jv.get_array();
        for( TextJsonValue jav : ja ) {
            try_find_and_throw_json_error( jav );
        }
    }
}

std::vector<std::uint8_t> parse_json_to_flexbuffer_slow(
    const char *buffer,
    const char *source_filename_opt )
{
    flatbuffers::IDLOptions opts;
    opts.strict_json = true;
    opts.use_flexbuffers = true;
    opts.no_warnings = true;
    flatbuffers::Parser parser{ opts };
    flexbuffers::Builder fbb;

    if( !parser.ParseFlexBuffer( buffer, source_filename_opt, &fbb ) ) {
        std::istringstream is{ buffer };
        TextJsonIn jsin{ is, source_filename_opt ? source_filename_opt : "<unknown source file>" };

        if( fbb.HasDuplicateKeys() ) {
            TextJsonValue jv = jsin.get_value();
            try_find_and_throw_json_error( jv );
            is.seekg( 0, std::ios_base::beg );
        }

        std::size_t line = 0;
        std::size_t col = 0;
        std::size_t error_offset = 0;
        if( ( error_offset = parser.error_.find( "EOF:" ) ) == std::string::npos ) {
            int scanned_chars = 0;
            // NOLINTNEXTLINE(cert-err34-c,bugprone-unchecked-string-to-number-conversion)
            if( sscanf( parser.error_.c_str(), "%*[^:]:%*[^:]:%zu:%zu: %n", &line, &col,
                        &scanned_chars ) != 2 &&
                // NOLINTNEXTLINE(cert-err34-c,bugprone-unchecked-string-to-number-conversion)
                sscanf( parser.error_.c_str(), "%*[^:]:%zu:%zu: %n", &line, &col,
                        &scanned_chars ) != 2 &&
                // NOLINTNEXTLINE(cert-err34-c,bugprone-unchecked-string-to-number-conversion)
                sscanf( parser.error_.c_str(), "%zu:%zu: %n", &line, &col,
                        &scanned_chars ) != 2 ) {
                line = 0;
                col = 0;
            }
            error_offset = static_cast<std::size_t>( scanned_chars );
        } else {
            error_offset += 5;
        }

        constexpr const char *kErrorPrefix = "error: ";
        if( strncmp( parser.error_.c_str() + error_offset, kErrorPrefix,
                     strlen( kErrorPrefix ) ) == 0 ) {
            error_offset += strlen( kErrorPrefix );
        }

        if( line != 0 ) {
            while( line > 1 ) {
                is.ignore( std::numeric_limits<std::streamsize>::max(), '\n' );
                --line;
            }
        } else {
            is.seekg( 0, std::ios_base::end );
            is.peek();
        }
        jsin.error( col ? col - 1 : 0, parser.error_.substr( error_offset ) );
    }

    return std::move( fbb ).GetBuffer();
}

} // namespace

std::vector<std::uint8_t> parse_json_slice_to_flexbuffer(
    const char *buffer,
    const std::size_t len,
    const char *null_terminated_opt,
    const char *source_filename_opt )
{
    std::vector<std::uint8_t> fast_fb;
    if( try_parse_json_to_flexbuffer_fast( buffer, len, fast_fb ) ) {
        return fast_fb;
    }
    if( null_terminated_opt != nullptr ) {
        return parse_json_to_flexbuffer_slow( null_terminated_opt, source_filename_opt );
    }
    std::string owned_copy( buffer, len );
    return parse_json_to_flexbuffer_slow( owned_copy.c_str(), source_filename_opt );
}

} // namespace ccb::systems
