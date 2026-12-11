#include "sim/world/blueprint.h"
#include "sim/world/component_codec.h"

#include <algorithm>
#include <cctype>
#include <cerrno>
#include <cstdlib>
#include <limits>
#include <sstream>
#include <tuple>
#include <utility>

namespace ccb::sim
{

namespace
{

std::string escape_lua_string( const std::string &input )
{
    std::string out;
    out.reserve( input.size() + 4 );
    for( const char ch : input ) {
        switch( ch ) {
            case '\\':
                out += "\\\\";
                break;
            case '"':
                out += "\\\"";
                break;
            case '\n':
                out += "\\n";
                break;
            case '\r':
                out += "\\r";
                break;
            case '\t':
                out += "\\t";
                break;
            default:
                out.push_back( ch );
                break;
        }
    }
    return out;
}

class lua_bp_parser
{
    public:
        explicit lua_bp_parser( const std::string &src )
            : src_( src ) {
        }

        bool parse( blueprint &out_bp, std::string &out_error ) {
            skip_ws_and_comments();
            if( try_consume_keyword( "return" ) ) {
                skip_ws_and_comments();
            }
            if( !consume_char( '{' ) ) {
                out_error = make_error( "Expected '{' at start of blueprint table" );
                return false;
            }

            blueprint_header_record hdr;
            const auto &hdr_schema = blueprint_header_schema();
            hdr_schema.apply_defaults( hdr );
            blueprint bp;
            while( true ) {
                skip_ws_and_comments();
                if( try_consume_char( '}' ) ) {
                    break;
                }

                std::string key;
                if( !parse_key( key, out_error ) ) {
                    return false;
                }
                skip_ws_and_comments();
                if( !consume_char( '=' ) ) {
                    out_error = make_error( "Expected '=' after key '" + key + "'" );
                    return false;
                }
                skip_ws_and_comments();

                if( key == "cells" ) {
                    if( !parse_cells( bp.cells, out_error ) ) {
                        return false;
                    }
                } else if( const auto *desc = hdr_schema.find_field( key ) ) {
                    if( std::holds_alternative<std::string>( desc->default_value ) ) {
                        std::string sv;
                        if( !parse_string( sv, out_error ) ) {
                            return false;
                        }
                        desc->setter( hdr, ccb::protocol::field_value{ std::move( sv ) } );
                    } else {
                        int iv = 0;
                        if( !parse_int( iv, out_error ) ) {
                            return false;
                        }
                        if( std::holds_alternative<std::uint64_t>( desc->default_value ) ) {
                            if( iv < 0 ) {
                                out_error = make_error( "Unsigned blueprint field '" + key + "' cannot be negative" );
                                return false;
                            }
                            desc->setter( hdr, ccb::protocol::field_value{ static_cast<std::uint64_t>( iv ) } );
                        } else {
                            desc->setter( hdr, ccb::protocol::field_value{ static_cast<std::int64_t>( iv ) } );
                        }
                    }
                } else {
                    out_error = make_error( "Unknown blueprint field '" + key + "'" );
                    return false;
                }

                skip_separator();
            }
            bp.id = std::move( hdr.id );
            bp.width = hdr.width;
            bp.height = hdr.height;
            bp.min_dz = hdr.min_dz;
            bp.max_dz = hdr.max_dz;
            bp.schema_version = hdr.schema_version;

            skip_ws_and_comments();
            if( pos_ != src_.size() ) {
                out_error = make_error( "Unexpected trailing tokens after blueprint table" );
                return false;
            }
            if( bp.width < 0 || bp.height < 0 ) {
                out_error = "Blueprint width and height must be non-negative";
                return false;
            }
            if( bp.min_dz > bp.max_dz ) {
                out_error = "Blueprint min_dz cannot exceed max_dz";
                return false;
            }

            out_bp = std::move( bp );
            return true;
        }

    private:
        const std::string &src_;
        std::size_t pos_ = 0;

        std::string make_error( const std::string &msg ) const {
            return msg + " at offset " + std::to_string( pos_ );
        }

        static bool is_ident_start( const char ch ) noexcept {
            const unsigned char uch = static_cast<unsigned char>( ch );
            return std::isalpha( uch ) != 0 || ch == '_';
        }

        static bool is_ident_char( const char ch ) noexcept {
            const unsigned char uch = static_cast<unsigned char>( ch );
            return std::isalnum( uch ) != 0 || ch == '_';
        }

        void skip_ws_and_comments() {
            while( pos_ < src_.size() ) {
                const unsigned char ch = static_cast<unsigned char>( src_[pos_] );
                if( std::isspace( ch ) != 0 ) {
                    ++pos_;
                    continue;
                }
                if( src_[pos_] == '-' && pos_ + 1 < src_.size() && src_[pos_ + 1] == '-' ) {
                    pos_ += 2;
                    if( pos_ + 1 < src_.size() && src_[pos_] == '[' && src_[pos_ + 1] == '[' ) {
                        pos_ += 2;
                        while( pos_ + 1 < src_.size() &&
                               !( src_[pos_] == ']' && src_[pos_ + 1] == ']' ) ) {
                            ++pos_;
                        }
                        if( pos_ + 1 < src_.size() ) {
                            pos_ += 2;
                        } else {
                            pos_ = src_.size();
                        }
                    } else {
                        while( pos_ < src_.size() && src_[pos_] != '\n' ) {
                            ++pos_;
                        }
                    }
                    continue;
                }
                break;
            }
        }

        void skip_separator() {
            skip_ws_and_comments();
            if( pos_ < src_.size() && ( src_[pos_] == ',' || src_[pos_] == ';' ) ) {
                ++pos_;
            }
        }

        bool try_consume_char( const char expected ) noexcept {
            if( pos_ < src_.size() && src_[pos_] == expected ) {
                ++pos_;
                return true;
            }
            return false;
        }

        bool consume_char( const char expected ) noexcept {
            return try_consume_char( expected );
        }

        bool try_consume_keyword( const std::string &kw ) {
            if( pos_ + kw.size() > src_.size() ) {
                return false;
            }
            if( src_.compare( pos_, kw.size(), kw ) != 0 ) {
                return false;
            }
            if( pos_ + kw.size() < src_.size() && is_ident_char( src_[pos_ + kw.size()] ) ) {
                return false;
            }
            pos_ += kw.size();
            return true;
        }

        bool parse_key( std::string &out_key, std::string &out_error ) {
            if( pos_ >= src_.size() ) {
                out_error = make_error( "Unexpected end of input while expecting key" );
                return false;
            }
            if( try_consume_char( '[' ) ) {
                skip_ws_and_comments();
                if( !parse_string( out_key, out_error ) ) {
                    return false;
                }
                skip_ws_and_comments();
                if( !consume_char( ']' ) ) {
                    out_error = make_error( "Expected ']' after bracketed key" );
                    return false;
                }
                return true;
            }
            if( !is_ident_start( src_[pos_] ) ) {
                out_error = make_error( "Expected identifier key" );
                return false;
            }
            const std::size_t start = pos_;
            while( pos_ < src_.size() && is_ident_char( src_[pos_] ) ) {
                ++pos_;
            }
            out_key = src_.substr( start, pos_ - start );
            return true;
        }

        bool parse_string( std::string &out_str, std::string &out_error ) {
            if( pos_ >= src_.size() || ( src_[pos_] != '"' && src_[pos_] != '\'' ) ) {
                out_error = make_error( "Expected string literal" );
                return false;
            }
            const char quote = src_[pos_++];
            std::string value;
            while( pos_ < src_.size() ) {
                const char ch = src_[pos_++];
                if( ch == quote ) {
                    out_str = std::move( value );
                    return true;
                }
                if( ch == '\\' ) {
                    if( pos_ >= src_.size() ) {
                        out_error = make_error( "Unterminated escape sequence in string" );
                        return false;
                    }
                    const char esc = src_[pos_++];
                    switch( esc ) {
                        case '\\':
                        case '"':
                        case '\'':
                            value.push_back( esc );
                            break;
                        case 'n':
                            value.push_back( '\n' );
                            break;
                        case 'r':
                            value.push_back( '\r' );
                            break;
                        case 't':
                            value.push_back( '\t' );
                            break;
                        case '0':
                            value.push_back( '\0' );
                            break;
                        default:
                            out_error = make_error( "Unsupported escape sequence in string" );
                            return false;
                    }
                } else {
                    value.push_back( ch );
                }
            }
            out_error = make_error( "Unterminated string literal" );
            return false;
        }

        bool parse_int( int &out_val, std::string &out_error ) {
            if( pos_ >= src_.size() ) {
                out_error = make_error( "Expected integer literal" );
                return false;
            }
            const std::size_t start = pos_;
            if( src_[pos_] == '-' || src_[pos_] == '+' ) {
                ++pos_;
            }
            const std::size_t digits_start = pos_;
            while( pos_ < src_.size() &&
                   std::isdigit( static_cast<unsigned char>( src_[pos_] ) ) != 0 ) {
                ++pos_;
            }
            if( pos_ == digits_start ) {
                out_error = make_error( "Expected integer digits" );
                return false;
            }
            if( pos_ < src_.size() && ( src_[pos_] == '.' || is_ident_char( src_[pos_] ) ) ) {
                out_error = make_error( "Invalid numeric literal" );
                return false;
            }

            const std::string token = src_.substr( start, pos_ - start );
            errno = 0;
            char *end_ptr = nullptr;
            const long long parsed = std::strtoll( token.c_str(), &end_ptr, 10 );
            if( errno == ERANGE || end_ptr != token.c_str() + token.size() ||
                parsed < std::numeric_limits<int>::min() ||
                parsed > std::numeric_limits<int>::max() ) {
                out_error = make_error( "Integer literal out of range" );
                return false;
            }
            out_val = static_cast<int>( parsed );
            return true;
        }

        bool parse_cells( std::vector<blueprint_cell> &out_cells, std::string &out_error ) {
            if( !consume_char( '{' ) ) {
                out_error = make_error( "Expected '{' for cells array" );
                return false;
            }
            while( true ) {
                skip_ws_and_comments();
                if( try_consume_char( '}' ) ) {
                    return true;
                }
                blueprint_cell cell;
                if( !parse_cell( cell, out_error ) ) {
                    return false;
                }
                out_cells.push_back( std::move( cell ) );
                skip_separator();
            }
        }

        bool parse_cell( blueprint_cell &out_cell, std::string &out_error ) {
            if( !consume_char( '{' ) ) {
                out_error = make_error( "Expected '{' for blueprint cell" );
                return false;
            }
            while( true ) {
                skip_ws_and_comments();
                if( try_consume_char( '}' ) ) {
                    return true;
                }

                std::string key;
                if( !parse_key( key, out_error ) ) {
                    return false;
                }
                skip_ws_and_comments();
                if( !consume_char( '=' ) ) {
                    out_error = make_error( "Expected '=' after cell key '" + key + "'" );
                    return false;
                }
                skip_ws_and_comments();

                if( const auto *desc = blueprint_cell_schema().find_field( key ) ) {
                    if( std::holds_alternative<std::string>( desc->default_value ) ) {
                        std::string sv;
                        if( !parse_string( sv, out_error ) ) {
                            return false;
                        }
                        desc->setter( out_cell, ccb::protocol::field_value{ std::move( sv ) } );
                    } else {
                        int iv = 0;
                        if( !parse_int( iv, out_error ) ) {
                            return false;
                        }
                        desc->setter( out_cell, ccb::protocol::field_value{ static_cast<std::int64_t>( iv ) } );
                    }
                } else {
                    out_error = make_error( "Unknown blueprint cell field '" + key + "'" );
                    return false;
                }

                skip_separator();
            }
        }
};

} // namespace

blueprint rotate_blueprint( const blueprint &src, const int rotation_steps )
{
    int steps = rotation_steps % 4;
    if( steps < 0 ) {
        steps += 4;
    }

    blueprint rotated;
    rotated.id = src.id;
    rotated.min_dz = src.min_dz;
    rotated.max_dz = src.max_dz;

    if( steps == 0 ) {
        rotated.width = src.width;
        rotated.height = src.height;
        rotated.cells = src.cells;
        return rotated;
    }

    if( steps == 1 || steps == 3 ) {
        rotated.width = src.height;
        rotated.height = src.width;
    } else {
        rotated.width = src.width;
        rotated.height = src.height;
    }

    rotated.cells.reserve( src.cells.size() );
    for( const blueprint_cell &cell : src.cells ) {
        blueprint_cell mapped = cell;
        if( steps == 1 ) {
            mapped.dx = src.height - 1 - cell.dy;
            mapped.dy = cell.dx;
        } else if( steps == 2 ) {
            mapped.dx = src.width - 1 - cell.dx;
            mapped.dy = src.height - 1 - cell.dy;
        } else {
            mapped.dx = cell.dy;
            mapped.dy = src.width - 1 - cell.dx;
        }
        rotated.cells.push_back( std::move( mapped ) );
    }
    return rotated;
}

std::vector<std::uint8_t> export_blueprint_binary( const blueprint &bp )
{
    return encode_blueprint_binary( bp );
}

bool parse_blueprint_binary( const std::vector<std::uint8_t> &bytes,
                             blueprint &out_bp,
                             std::string &out_error )
{
    return decode_blueprint_binary( bytes, out_bp, out_error );
}

std::string export_blueprint_lua( const blueprint &bp )
{
    std::vector<blueprint_cell> sorted_cells = bp.cells;
    std::sort( sorted_cells.begin(), sorted_cells.end(),
    []( const blueprint_cell & a, const blueprint_cell & b ) {
        return std::tie( a.dz, a.dy, a.dx, a.terrain_id, a.furniture_id ) <
               std::tie( b.dz, b.dy, b.dx, b.terrain_id, b.furniture_id );
    } );

    const blueprint_header_record hdr{
        bp.id,
        bp.width,
        bp.height,
        bp.min_dz,
        bp.max_dz,
        bp.schema_version != 0 ? bp.schema_version : 1U
    };
    std::ostringstream out;
    out << "return {\n";
    for( const auto &f : blueprint_header_schema().fields ) {
        const ccb::protocol::field_value val = f.getter( hdr );
        out << "    " << f.name << " = ";
        if( const auto *sv = std::get_if<std::string>( &val ) ) {
            out << "\"" << escape_lua_string( *sv ) << "\"";
        } else if( const auto *iv = std::get_if<std::int64_t>( &val ) ) {
            out << *iv;
        } else if( const auto *uv = std::get_if<std::uint64_t>( &val ) ) {
            out << *uv;
        }
        out << ",\n";
    }
    out << "    cells = {\n";
    const auto &cell_schema = blueprint_cell_schema();
    for( const blueprint_cell &cell : sorted_cells ) {
        out << "        { ";
        for( std::size_t idx = 0; idx < cell_schema.fields.size(); ++idx ) {
            const auto &cf = cell_schema.fields[idx];
            if( idx > 0 ) {
                out << ", ";
            }
            const ccb::protocol::field_value val = cf.getter( cell );
            out << cf.name << " = ";
            if( const auto *sv = std::get_if<std::string>( &val ) ) {
                out << "\"" << escape_lua_string( *sv ) << "\"";
            } else if( const auto *iv = std::get_if<std::int64_t>( &val ) ) {
                out << *iv;
            }
        }
        out << " },\n";
    }
    out << "    },\n";
    out << "}\n";
    return out.str();
}

bool parse_blueprint_lua( const std::string &lua_source,
                          blueprint &out_bp,
                          std::string &out_error )
{
    out_error.clear();
    lua_bp_parser parser( lua_source );
    return parser.parse( out_bp, out_error );
}

} // namespace ccb::sim
