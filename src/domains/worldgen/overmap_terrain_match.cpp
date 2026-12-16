#include "domains/worldgen/omdata.h" // IWYU pragma: associated
#include "domains/worldgen/overmap.h" // IWYU pragma: associated

#include <array>
#include <cstddef>
#include <cstring>
#include <string>
#include <string_view>

#include "domains/systems/cata_utility.h"
#include "domains/worldgen/north_america_ecology.h"

namespace
{

constexpr std::array<std::string_view, 4> rotation_suffixes = {
    "_north", "_west", "_south", "_east"
};

bool is_ot_exact( const std::string &otype, const oter_id &oter )
{
    return otype == oter.id().str();
}

bool is_ot_type( const std::string &otype, const oter_id &oter )
{
    // Is a match if the base type is the same which will allow for handling rotations/linear features
    // but won't incorrectly match other locations that happen to contain the substring.
    return otype == oter->get_type_id().str();
}

bool is_ot_subtype( const std::string &otype, const oter_id &oter )
{
    // Is a match if the base type and linear subtype (end/straight/curved/tee/four_way) are the same which will allow for handling rotations of linear features
    // but won't incorrectly match other locations that happen to contain the substring.
    return otype == oter->get_mapgen_id();
}

bool is_ot_prefix( const std::string &otype, const oter_id &oter )
{
    const std::size_t oter_size = oter.id().str().size();
    const std::size_t compare_size = otype.size();
    if( compare_size > oter_size ) {
        return false;
    }

    const auto &oter_str = oter.id();
    if( oter_str.str().compare( 0, compare_size, otype ) != 0 ) {
        return false;
    }

    // check if it's a full match
    if( compare_size == oter_size ) {
        return true;
    }

    // only okay for partial if next char is an underscore
    return oter_str.str()[compare_size] == '_';
}

bool is_ot_contains( const std::string &otype, const oter_id &oter )
{
    // Checks for any partial match.
    return std::strstr( oter.id().c_str(), otype.c_str() ) != nullptr;
}

bool match_single_ot( const std::string &name, const oter_id &oter,
                      const ot_match_type match_type )
{
    switch( match_type ) {
        case ot_match_type::exact:
            return is_ot_exact( name, oter );
        case ot_match_type::type:
            return is_ot_type( name, oter );
        case ot_match_type::subtype:
            return is_ot_subtype( name, oter );
        case ot_match_type::prefix:
            return is_ot_prefix( name, oter );
        case ot_match_type::contains:
            return is_ot_contains( name, oter );
        default:
            return false;
    }
}

} // namespace

bool is_road( const oter_id &ter )
{
    return ter->is_road();
}

bool is_highway( const oter_id &ter )
{
    return ter->is_highway();
}

bool is_highway_reserved( const oter_id &ter )
{
    return ter->is_highway_reserved();
}

bool is_highway_special( const oter_id &ter )
{
    return ter->is_highway_special();
}

bool is_ot_match( const std::string &name, const oter_id &oter,
                  const ot_match_type match_type )
{
    if( match_single_ot( name, oter, match_type ) ) {
        return true;
    }
    if( match_type == ot_match_type::exact ) {
        return false;
    }
    const oter_id base = north_america::habitat_base_terrain( oter );
    return base != oter && match_single_ot( name, base, match_type );
}

std::string_view oter_no_dir( const oter_id &oter )
{
    std::string_view base_oter_id = oter.id().str();
    for( const std::string_view suffix : rotation_suffixes ) {
        if( string_ends_with( base_oter_id, suffix ) ) {
            base_oter_id = base_oter_id.substr( 0, base_oter_id.size() - suffix.size() );
        }
    }
    return base_oter_id;
}

std::string_view oter_no_dir_or_connections( const oter_id &oter )
{
    std::string_view base_oter_id = oter_no_dir( oter );
    for( const std::string &suffix : om_lines::mapgen_suffixes ) {
        if( string_ends_with( base_oter_id, suffix ) ) {
            base_oter_id = base_oter_id.substr( 0, base_oter_id.size() - suffix.size() );
        }
    }
    for( const auto &connection_type : om_lines::all ) {
        if( string_ends_with( base_oter_id, connection_type.suffix ) ) {
            base_oter_id = base_oter_id.substr( 0, base_oter_id.size() - connection_type.suffix.size() );
        }
    }
    return base_oter_id;
}

int oter_get_rotation( const oter_id &oter )
{
    const std::string_view base_oter_id = oter.id().str();
    for( std::size_t i = 0; i < rotation_suffixes.size(); ++i ) {
        if( string_ends_with( base_oter_id, rotation_suffixes[i] ) ) {
            return static_cast<int>( i );
        }
    }
    return 0;
}

std::string oter_get_rotation_string( const oter_id &oter )
{
    const std::string_view base_oter_id = oter.id().str();
    for( const std::string_view suffix : rotation_suffixes ) {
        if( string_ends_with( base_oter_id, suffix ) ) {
            return std::string( suffix );
        }
    }
    return "";
}
