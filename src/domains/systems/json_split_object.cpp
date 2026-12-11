#include "domains/systems/json.h"

#include <cstddef>
#include <exception>
#include <map>
#include <set>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "domains/systems/cata_utility.h"
#include "domains/systems/debug.h"
#include "domains/systems/string_formatter.h"

/* class TextJsonObject
 * represents a JSON object,
 * providing access to the underlying data.
 */
TextJsonObject::TextJsonObject( TextJsonIn &j )
{
    jsin = &j;
    start = jsin->tell();
    // cache the position of the value for each member
    jsin->start_object();
    while( !jsin->end_object() ) {
        std::string n = jsin->get_member_name();
        int p = jsin->tell();
        if( positions.count( n ) > 0 ) {
            j.error( "duplicate entry in json object" );
        }
        positions[n] = p;
        jsin->skip_value();
    }
    end_ = jsin->tell();
    final_separator = jsin->get_ate_separator();
}

void TextJsonObject::mark_visited( std::string_view name ) const
{
#ifndef CATA_IN_TOOL
    visited_members.emplace( name );
#else
    static_cast<void>( name );
#endif
}

void TextJsonObject::report_unvisited() const
{
#ifndef CATA_IN_TOOL
    if( report_unvisited_members && !reported_unvisited_members &&
        !std::uncaught_exceptions() ) {
        reported_unvisited_members = true;
        for( const std::pair<const std::string, int> &p : positions ) {
            const std::string &name = p.first;
            if( !visited_members.count( name ) ) {
                try {
                    if( !string_starts_with( name, "//" ) ) {
                        throw_error_at(
                            name,
                            string_format( "Invalid or misplaced field name \"%s\" in JSON data, or "
                                           "value in unexpected format.", name ) );
                    } else if( name == "//~" ) {
                        throw_error_at(
                            name,
                            "\"//~\" should be within a text object and contain comments for translators." );
                    }
                } catch( const JsonError &e ) {
                    debugmsg( "(json-error)\n%s", e.what() );
                }
            }
        }
    }
#endif
}

void TextJsonObject::finish()
{
    report_unvisited();
    if( jsin && jsin->good() ) {
        jsin->seek( end_ );
        jsin->set_ate_separator( final_separator );
    }
}

size_t TextJsonObject::size() const
{
    return positions.size();
}
bool TextJsonObject::empty() const
{
    return positions.empty();
}

void TextJsonObject::allow_omitted_members() const
{
#ifndef CATA_IN_TOOL
    report_unvisited_members = false;
#endif
}

void TextJsonObject::copy_visited_members( const TextJsonObject &rhs ) const
{
#ifndef CATA_IN_TOOL
    visited_members = rhs.visited_members;
#else
    static_cast<void>( rhs );
#endif
}

int TextJsonObject::verify_position( std::string_view name,
                                     const bool throw_exception ) const
{
    if( !jsin ) {
        if( throw_exception ) {
            throw JsonError( str_cat( "member lookup on empty object: ", name ) );
        }
        // 0 is always before the opening brace,
        // so it will never indicate a valid member position
        return 0;
    }
    const auto iter = positions.find( name );
    if( iter == positions.end() ) {
        if( throw_exception ) {
            jsin->seek( start );
            jsin->error( str_cat( "member not found: ", name ) );
        }
        // 0 is always before the opening brace,
        // so it will never indicate a valid member position
        return 0;
    }
    return iter->second;
}

bool TextJsonObject::has_member( const std::string &name ) const
{
    return positions.count( name ) > 0;
}

std::string TextJsonObject::line_number() const
{
    jsin->seek( start );
    return jsin->line_number();
}

std::string TextJsonObject::str() const
{
    // If we're getting the string form, we might be re-parsing later, so don't
    // complain about unvisited members.
    allow_omitted_members();

    if( jsin && end_ >= start ) {
        return jsin->substr( start, end_ - start );
    } else {
        return "{}";
    }
}

void TextJsonObject::throw_error_at( std::string_view name, const std::string &err ) const
{
    mark_visited( name );
    if( !jsin ) {
        throw JsonError( err );
    }
    const int pos = verify_position( name, false );
    if( pos ) {
        jsin->seek( pos );
    }
    jsin->error( err );
}

void TextJsonObject::throw_error( const std::string &err ) const
{
    if( !jsin ) {
        throw JsonError( err );
    }
    jsin->error( err );
}

TextJsonIn *TextJsonObject::get_raw( std::string_view name ) const
{
    int pos = verify_position( name );
    mark_visited( name );
    jsin->seek( pos );
    return jsin;
}

json_source_location TextJsonObject::get_source_location() const
{
    if( !jsin ) {
        throw JsonError( "TextJsonObject::get_source_location called when stream is null" );
    }
    json_source_location loc;
    loc.path = jsin->get_path();
    if( !loc.path ) {
        jsin->seek( start );
        jsin->error( "TextJsonObject::get_source_location called but the path is unknown" );
    }
    loc.offset = start;
    return loc;
}

/* returning values by name */

bool TextJsonObject::get_bool( std::string_view name ) const
{
    return get_member( name ).get_bool();
}

bool TextJsonObject::get_bool( std::string_view name, const bool fallback ) const
{
    int pos = verify_position( name, false );
    if( !pos ) {
        return fallback;
    }
    mark_visited( name );
    jsin->seek( pos );
    return jsin->get_bool();
}

int TextJsonObject::get_int( std::string_view name ) const
{
    return get_member( name ).get_int();
}

int TextJsonObject::get_int( std::string_view name, const int fallback ) const
{
    int pos = verify_position( name, false );
    if( !pos ) {
        return fallback;
    }
    mark_visited( name );
    jsin->seek( pos );
    return jsin->get_int();
}

double TextJsonObject::get_float( std::string_view name ) const
{
    return get_member( name ).get_float();
}

double TextJsonObject::get_float( std::string_view name, const double fallback ) const
{
    int pos = verify_position( name, false );
    if( !pos ) {
        return fallback;
    }
    mark_visited( name );
    jsin->seek( pos );
    return jsin->get_float();
}

std::string TextJsonObject::get_string( std::string_view name ) const
{
    return get_member( name ).get_string();
}

std::string TextJsonObject::get_string( std::string_view name,
                                        const std::string &fallback ) const
{
    int pos = verify_position( name, false );
    if( !pos ) {
        return fallback;
    }
    mark_visited( name );
    jsin->seek( pos );
    return jsin->get_string();
}

/* returning containers by name */

TextJsonArray TextJsonObject::get_array( std::string_view name ) const
{
    int pos = verify_position( name, false );
    if( !pos ) {
        return TextJsonArray();
    }
    mark_visited( name );
    jsin->seek( pos );
    return TextJsonArray( *jsin );
}

std::vector<int> TextJsonObject::get_int_array( std::string_view name ) const
{
    std::vector<int> ret;
    for( const int entry : get_array( name ) ) {
        ret.push_back( entry );
    }
    return ret;
}

std::vector<std::string> TextJsonObject::get_string_array( std::string_view name ) const
{
    std::vector<std::string> ret;
    for( const std::string entry : get_array( name ) ) {
        ret.push_back( entry );
    }
    return ret;
}

std::vector<std::string> TextJsonObject::get_as_string_array( std::string_view name ) const
{
    std::vector<std::string> ret;
    if( has_array( name ) ) {
        for( const std::string entry : get_array( name ) ) {
            ret.push_back( entry );
        }
    } else {
        ret.push_back( get_string( name ) );
    }
    return ret;
}

TextJsonObject TextJsonObject::get_object( std::string_view name ) const
{
    int pos = verify_position( name, false );
    if( !pos ) {
        return TextJsonObject();
    }
    mark_visited( name );
    jsin->seek( pos );
    return jsin->get_object();
}

/* non-fatal member existence and type testing */

bool TextJsonObject::has_null( std::string_view name ) const
{
    int pos = verify_position( name, false );
    if( !pos ) {
        return false;
    }
    mark_visited( name );
    jsin->seek( pos );
    return jsin->test_null();
}

bool TextJsonObject::has_bool( std::string_view name ) const
{
    int pos = verify_position( name, false );
    if( !pos ) {
        return false;
    }
    jsin->seek( pos );
    return jsin->test_bool();
}

bool TextJsonObject::has_number( std::string_view name ) const
{
    int pos = verify_position( name, false );
    if( !pos ) {
        return false;
    }
    jsin->seek( pos );
    return jsin->test_number();
}

bool TextJsonObject::has_string( std::string_view name ) const
{
    int pos = verify_position( name, false );
    if( !pos ) {
        return false;
    }
    jsin->seek( pos );
    return jsin->test_string();
}

bool TextJsonObject::has_array( std::string_view name ) const
{
    int pos = verify_position( name, false );
    if( !pos ) {
        return false;
    }
    jsin->seek( pos );
    return jsin->test_array();
}

bool TextJsonObject::has_object( std::string_view name ) const
{
    int pos = verify_position( name, false );
    if( !pos ) {
        return false;
    }
    jsin->seek( pos );
    return jsin->test_object();
}

void add_array_to_set( std::set<std::string> &s, const TextJsonObject &json,
                       std::string_view name )
{
    for( const std::string line : json.get_array( name ) ) {
        s.insert( line );
    }
}

TextJsonValue TextJsonObject::get_member( std::string_view name ) const
{
    const auto iter = positions.find( name );
    if( !jsin || iter == positions.end() ) {
        throw_error( str_cat( "missing required field \"", name, "\" in object: ", str() ) );
    }
    mark_visited( name );
    return TextJsonValue( *jsin, iter->second );
}
