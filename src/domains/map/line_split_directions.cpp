#include "domains/map/line.h"

#include "domains/map/point.h"
#include <algorithm>
#include <array>
#include <cstdlib>
#include <tuple>
#include <utility>

#include "domains/map/bresenham.h"
#include "domains/systems/cata_assert.h"
#include "domains/systems/coordinates.h"
#include "domains/systems/debug.h"
#include "domains/systems/enums.h"
#include "domains/systems/math_defines.h"
#include "domains/systems/output_text.h"
#include "domains/systems/string_formatter.h"
#include "domains/systems/translations.h"
#include "domains/systems/units.h"


namespace io
{

template<>
std::string enum_to_string<direction>( direction data )
{
    switch( data ) {
        // *INDENT-OFF*
        case direction::ABOVENORTHWEST: return "above_north_west";
        case direction::NORTHWEST: return "north_west";
        case direction::BELOWNORTHWEST: return "below_north_west";
        case direction::ABOVENORTH: return "above_north";
        case direction::NORTH: return "north";
        case direction::BELOWNORTH: return "below_north";
        case direction::ABOVENORTHEAST: return "above_north_east";
        case direction::NORTHEAST: return "north_east";
        case direction::BELOWNORTHEAST: return "below_north_east";

        case direction::ABOVEWEST: return "above_west";
        case direction::WEST: return "west";
        case direction::BELOWWEST: return "below_west";
        case direction::ABOVECENTER: return "above";
        case direction::CENTER: return "center";
        case direction::BELOWCENTER: return "below";
        case direction::ABOVEEAST: return "above_east";
        case direction::EAST: return "east";
        case direction::BELOWEAST: return "below_east";

        case direction::ABOVESOUTHWEST: return "above_south_west";
        case direction::SOUTHWEST: return "south_west";
        case direction::BELOWSOUTHWEST: return "below_south_west";
        case direction::ABOVESOUTH: return "above_south";
        case direction::SOUTH: return "south";
        case direction::BELOWSOUTH: return "below_south";
        case direction::ABOVESOUTHEAST: return "above_south_east";
        case direction::SOUTHEAST: return "south_east";
        case direction::BELOWSOUTHEAST: return "below_south_east";
        // *INDENT-ON*
        case direction::last:
            break;
    }
    cata_fatal( "Invalid direction" );
}

} // namespace io

direction direction_from( const point &p ) noexcept
{
    return static_cast<direction>( make_xyz( tripoint( p, 0 ) ) );
}

direction direction_from( const tripoint &p ) noexcept
{
    return static_cast<direction>( make_xyz( p ) );
}

direction direction_from( const point &p1, const point &p2 ) noexcept
{
    return direction_from( p2 - p1 );
}

direction direction_from( const tripoint &p, const tripoint &q )
{
    return direction_from( q - p );
}

tripoint displace( direction dir )
{
    switch( dir ) {
        case direction::NORTHWEST:
            return tripoint::north_west;
        case direction::ABOVENORTHWEST:
            return point::north_west + tripoint::above;
        case direction::BELOWNORTHWEST:
            return point::north_west + tripoint::below;
        case direction::NORTH:
            return tripoint::north;
        case direction::ABOVENORTH:
            return point::north + tripoint::above;
        case direction::BELOWNORTH:
            return point::north + tripoint::below;
        case direction::NORTHEAST:
            return tripoint::north_east;
        case direction::ABOVENORTHEAST:
            return point::north_east + tripoint::above;
        case direction::BELOWNORTHEAST:
            return point::north_east + tripoint::below;
        case direction::WEST:
            return tripoint::west;
        case direction::ABOVEWEST:
            return point::west + tripoint::above;
        case direction::BELOWWEST:
            return point::west + tripoint::below;
        case direction::CENTER:
            return tripoint::zero;
        case direction::ABOVECENTER:
            return tripoint::above;
        case direction::BELOWCENTER:
            return tripoint::below;
        case direction::EAST:
            return tripoint::east;
        case direction::ABOVEEAST:
            return point::east + tripoint::above;
        case direction::BELOWEAST:
            return point::east + tripoint::below;
        case direction::SOUTHWEST:
            return tripoint::south_west;
        case direction::ABOVESOUTHWEST:
            return point::south_west + tripoint::above;
        case direction::BELOWSOUTHWEST:
            return point::south_west + tripoint::below;
        case direction::SOUTH:
            return tripoint::south;
        case direction::ABOVESOUTH:
            return point::south + tripoint::above;
        case direction::BELOWSOUTH:
            return point::south + tripoint::below;
        case direction::SOUTHEAST:
            return tripoint::south_east;
        case direction::ABOVESOUTHEAST:
            return point::south_east + tripoint::above;
        case direction::BELOWSOUTHEAST:
            return point::south_east + tripoint::below;
        case direction::last:
            cata_fatal( "Invalid direction" );
    }

    return tripoint::zero;
}

point displace_XY( const direction dir )
{
    switch( dir % 9 ) {
        case direction::NORTHWEST:
        case direction::ABOVENORTHWEST:
        case direction::BELOWNORTHWEST:
            return point::north_west;
        case direction::NORTH:
        case direction::ABOVENORTH:
        case direction::BELOWNORTH:
            return point::north;
        case direction::NORTHEAST:
        case direction::ABOVENORTHEAST:
        case direction::BELOWNORTHEAST:
            return point::north_east;
        case direction::WEST:
        case direction::ABOVEWEST:
        case direction::BELOWWEST:
            return point::west;
        case direction::CENTER:
        case direction::ABOVECENTER:
        case direction::BELOWCENTER:
            return point::zero;
        case direction::EAST:
        case direction::ABOVEEAST:
        case direction::BELOWEAST:
            return point::east;
        case direction::SOUTHWEST:
        case direction::ABOVESOUTHWEST:
        case direction::BELOWSOUTHWEST:
            return point::south_west;
        case direction::SOUTH:
        case direction::ABOVESOUTH:
        case direction::BELOWSOUTH:
            return point::south;
        case direction::SOUTHEAST:
        case direction::ABOVESOUTHEAST:
        case direction::BELOWSOUTHEAST:
            return point::south_east;
        case direction::last:
            cata_fatal( "Invalid direction" );
    }

    return point::zero;
}

namespace
{
std::string direction_name_impl( const direction dir, const bool short_name )
{
    enum : int { size = 3 * 3 * 3 };
    static const auto names = [] {
        using pair_t = std::pair<std::string, std::string>;
        std::array < pair_t, size + 1 > result;

        //~ abbreviated direction names and long direction names
        result[static_cast<size_t>( direction::NORTH )]          = pair_t {translate_marker( "N    " ), translate_marker( "north" )};
        result[static_cast<size_t>( direction::NORTHEAST )]      = pair_t {translate_marker( "NE   " ), translate_marker( "northeast" )};
        result[static_cast<size_t>( direction::EAST )]           = pair_t {translate_marker( "E    " ), translate_marker( "east" )};
        result[static_cast<size_t>( direction::SOUTHEAST )]      = pair_t {translate_marker( "SE   " ), translate_marker( "southeast" )};
        result[static_cast<size_t>( direction::SOUTH )]          = pair_t {translate_marker( "S    " ), translate_marker( "south" )};
        result[static_cast<size_t>( direction::SOUTHWEST )]      = pair_t {translate_marker( "SW   " ), translate_marker( "southwest" )};
        result[static_cast<size_t>( direction::WEST )]           = pair_t {translate_marker( "W    " ), translate_marker( "west" )};
        result[static_cast<size_t>( direction::NORTHWEST )]      = pair_t {translate_marker( "NW   " ), translate_marker( "northwest" )};
        result[static_cast<size_t>( direction::ABOVENORTH )]     = pair_t {translate_marker( "UP_N " ), translate_marker( "north and above" )};
        result[static_cast<size_t>( direction::ABOVENORTHEAST )] = pair_t {translate_marker( "UP_NE" ), translate_marker( "northeast and above" )};
        result[static_cast<size_t>( direction::ABOVEEAST )]      = pair_t {translate_marker( "UP_E " ), translate_marker( "east and above" )};
        result[static_cast<size_t>( direction::ABOVESOUTHEAST )] = pair_t {translate_marker( "UP_SE" ), translate_marker( "southeast and above" )};
        result[static_cast<size_t>( direction::ABOVESOUTH )]     = pair_t {translate_marker( "UP_S " ), translate_marker( "south and above" )};
        result[static_cast<size_t>( direction::ABOVESOUTHWEST )] = pair_t {translate_marker( "UP_SW" ), translate_marker( "southwest and above" )};
        result[static_cast<size_t>( direction::ABOVEWEST )]      = pair_t {translate_marker( "UP_W " ), translate_marker( "west and above" )};
        result[static_cast<size_t>( direction::ABOVENORTHWEST )] = pair_t {translate_marker( "UP_NW" ), translate_marker( "northwest and above" )};
        result[static_cast<size_t>( direction::BELOWNORTH )]     = pair_t {translate_marker( "DN_N " ), translate_marker( "north and below" )};
        result[static_cast<size_t>( direction::BELOWNORTHEAST )] = pair_t {translate_marker( "DN_NE" ), translate_marker( "northeast and below" )};
        result[static_cast<size_t>( direction::BELOWEAST )]      = pair_t {translate_marker( "DN_E " ), translate_marker( "east and below" )};
        result[static_cast<size_t>( direction::BELOWSOUTHEAST )] = pair_t {translate_marker( "DN_SE" ), translate_marker( "southeast and below" )};
        result[static_cast<size_t>( direction::BELOWSOUTH )]     = pair_t {translate_marker( "DN_S " ), translate_marker( "south and below" )};
        result[static_cast<size_t>( direction::BELOWSOUTHWEST )] = pair_t {translate_marker( "DN_SW" ), translate_marker( "southwest and below" )};
        result[static_cast<size_t>( direction::BELOWWEST )]      = pair_t {translate_marker( "DN_W " ), translate_marker( "west and below" )};
        result[static_cast<size_t>( direction::BELOWNORTHWEST )] = pair_t {translate_marker( "DN_NW" ), translate_marker( "northwest and below" )};
        result[static_cast<size_t>( direction::ABOVECENTER )]    = pair_t {translate_marker( "UP_CE" ), translate_marker( "above" )};
        result[static_cast<size_t>( direction::CENTER )]         = pair_t {translate_marker( "CE   " ), translate_marker( "center" )};
        result[static_cast<size_t>( direction::BELOWCENTER )]    = pair_t {translate_marker( "DN_CE" ), translate_marker( "below" )};

        result[size] = pair_t {"BUG.  (line.cpp:direction_name)", "BUG.  (line.cpp:direction_name)"};
        return result;
    }();

    int i = static_cast<int>( dir );
    if( i < 0 || i >= size ) {
        i = size;
    }

    return short_name ? _( names[i].first ) : _( names[i].second );
}
} //namespace

std::string direction_name( const direction dir )
{
    return direction_name_impl( dir, false );
}

std::string direction_name_short( const direction dir )
{
    return direction_name_impl( dir, true );
}

std::string direction_arrow( const direction dir )
{
    std::string arrow;
    if( dir == direction::NORTH ) {
        arrow = "\u21D1";
    } else if( dir == direction::NORTHEAST ) {
        arrow = "\u21D7";
    } else if( dir == direction::EAST ) {
        arrow = "\u21D2";
    } else if( dir == direction::SOUTHEAST ) {
        arrow = "\u21D8";
    } else if( dir == direction::SOUTH ) {
        arrow = "\u21D3";
    } else if( dir == direction::SOUTHWEST ) {
        arrow = "\u21D9";
    } else if( dir == direction::WEST ) {
        arrow = "\u21D0";
    } else if( dir == direction::NORTHWEST ) {
        arrow = "\u21D6";
    }
    return arrow;
}

std::string direction_suffix( const tripoint_bub_ms &p, const tripoint_bub_ms &q )
{
    int dist = square_dist( p, q );
    if( dist <= 0 ) {
        return std::string();
    }
    return string_format( "%d%s", dist, trim( direction_name_short( direction_from( p, q ) ) ) );
}

std::string direction_suffix( const tripoint_abs_ms &p, const tripoint_abs_ms &q )
{
    int dist = square_dist( p, q );
    if( dist <= 0 ) {
        return std::string();
    }
    return string_format( "%d%s", dist, trim( direction_name_short( direction_from( p, q ) ) ) );
}

// Cardinals are cardinals. Result is cardinal and adjacent sub-cardinals.
// Sub-Cardinals are sub-cardinals && abs(x) == abs(y). Result is sub-cardinal and adjacent cardinals.
// Sub-sub-cardinals are direction && abs(x) > abs(y) or vice versa.
// Result is adjacent cardinal and sub-cardinals, plus the nearest other cardinal.
// e.g. if the direction is NNE, also include E.
std::vector<tripoint> squares_closer_to( const tripoint &from,
        const tripoint &to )
{
    std::vector<tripoint> adjacent_closer_squares;
    adjacent_closer_squares.reserve( 5 );
    const tripoint d( to - from );
    const point a( std::abs( d.x ), std::abs( d.y ) );
    if( d.z != 0 ) {
        adjacent_closer_squares.push_back( from + tripoint( sgn( d.x ), sgn( d.y ), sgn( d.z ) ) );
    }
    if( a.x > a.y ) {
        // X dominant.
        adjacent_closer_squares.push_back( from + point( sgn( d.x ), 0 ) );
        adjacent_closer_squares.push_back( from + point( sgn( d.x ), 1 ) );
        adjacent_closer_squares.push_back( from + point( sgn( d.x ), -1 ) );
        if( d.y != 0 ) {
            adjacent_closer_squares.push_back( from + point( 0, sgn( d.y ) ) );
        }
    } else if( a.x < a.y ) {
        // Y dominant.
        adjacent_closer_squares.push_back( from + point( 0, sgn( d.y ) ) );
        adjacent_closer_squares.push_back( from + point( 1, sgn( d.y ) ) );
        adjacent_closer_squares.push_back( from + point( -1, sgn( d.y ) ) );
        if( d.x != 0 ) {
            adjacent_closer_squares.push_back( from + point( sgn( d.x ), 0 ) );
        }
    } else if( d.x != 0 ) {
        // Pure diagonal.
        adjacent_closer_squares.push_back( from + point( sgn( d.x ), sgn( d.y ) ) );
        adjacent_closer_squares.push_back( from + point( sgn( d.x ), 0 ) );
        adjacent_closer_squares.push_back( from + point( 0, sgn( d.y ) ) );
    }

    return adjacent_closer_squares;
}

// Returns a vector of the adjacent square in the direction of the target,
// and the two squares flanking it.
std::vector<point_bub_ms> squares_in_direction( const point_bub_ms &p1, const point_bub_ms &p2 )
{
    int junk = 0;
    point_bub_ms center_square = line_to( p1, p2, junk )[0];
    std::vector<point_bub_ms> adjacent_squares;
    adjacent_squares.reserve( 3 );
    adjacent_squares.push_back( center_square );
    if( p1.x() == center_square.x() ) {
        // Horizontally adjacent.
        adjacent_squares.emplace_back( p1.x() + 1, center_square.y() );
        adjacent_squares.emplace_back( p1.x() - 1, center_square.y() );
    } else if( p1.y() == center_square.y() ) {
        // Vertically adjacent.
        adjacent_squares.emplace_back( center_square.x(), p1.y() + 1 );
        adjacent_squares.emplace_back( center_square.x(), p1.y() - 1 );
    } else {
        // Diagonally adjacent.
        adjacent_squares.emplace_back( p1.x(), center_square.y() );
        adjacent_squares.emplace_back( center_square.x(), p1.y() );
    }
    return adjacent_squares;
}

std::vector<point_omt_ms> squares_in_direction( const point_omt_ms &p1, const point_omt_ms &p2 )
{
    const std::vector<point_bub_ms> tmp = squares_in_direction( rebase_bub( p1 ), rebase_bub( p2 ) );
    std::vector<point_omt_ms> result;
    result.reserve( tmp.size() );

    for( const point_bub_ms &point : tmp ) {
        const point_omt_ms work_around = point_omt_ms( point.raw() );
        result.emplace_back( work_around );
    }

    return result;
}

