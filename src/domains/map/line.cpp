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


bool trigdist;

double iso_tangent( double distance, const units::angle &vertex )
{
    return tan( vertex / 2 )  * distance * 2;
}

void bresenham( const point_bub_ms &p1, const point_bub_ms &p2, int t,
                const std::function<bool( const point_bub_ms & )> &interact )
{
    bresenham_2d( p1, p2, t, interact );
}

void bresenham( const tripoint_bub_ms &loc1, const tripoint_bub_ms &loc2, int t, int t2,
                const std::function<bool( const tripoint_bub_ms & )> &interact )
{
    // The slope components.
    const tripoint_rel_ms d( loc2 - loc1 );
    // The signs of the slopes.
    const tripoint s( ( d.x() == 0 ? 0 : sgn( d.x() ) ), ( d.y() == 0 ? 0 : sgn( d.y() ) ),
                      ( d.z() == 0 ? 0 : sgn( d.z() ) ) );
    // Absolute values of slope components, x2 to avoid rounding errors.
    const tripoint a( std::abs( d.x() ) * 2, std::abs( d.y() ) * 2, std::abs( d.z() ) * 2 );

    tripoint_bub_ms cur( loc1 );

    if( a.z == 0 ) {
        if( a.x == a.y ) {
            while( cur.x() != loc2.x() ) {
                cur.y() += s.y;
                cur.x() += s.x;
                if( !interact( cur ) ) {
                    break;
                }
            }
        } else if( a.x > a.y ) {
            while( cur.x() != loc2.x() ) {
                if( t > 0 ) {
                    cur.y() += s.y;
                    t -= a.x;
                }
                cur.x() += s.x;
                t += a.y;
                if( !interact( cur ) ) {
                    break;
                }
            }
        } else {
            while( cur.y() != loc2.y() ) {
                if( t > 0 ) {
                    cur.x() += s.x;
                    t -= a.y;
                }
                cur.y() += s.y;
                t += a.x;
                if( !interact( cur ) ) {
                    break;
                }
            }
        }
    } else {
        if( a.x == a.y && a.y == a.z ) {
            while( cur.x() != loc2.x() ) {
                cur += s;
                if( !interact( cur ) ) {
                    break;
                }
            }
        } else if( ( a.z > a.x ) && ( a.z > a.y ) ) {
            while( cur.z() != loc2.z() ) {
                if( t > 0 ) {
                    cur.x() += s.x;
                    t -= a.z;
                }
                if( t2 > 0 ) {
                    cur.y() += s.y;
                    t2 -= a.z;
                }
                cur.z() += s.z;
                t += a.x;
                t2 += a.y;
                if( !interact( cur ) ) {
                    break;
                }
            }
        } else if( a.x == a.y ) {
            while( cur.x() != loc2.x() ) {
                if( t > 0 ) {
                    cur.z() += s.z;
                    t -= a.x;
                }
                cur.y() += s.y;
                cur.x() += s.x;
                t += a.z;
                if( !interact( cur ) ) {
                    break;
                }
            }
        } else if( a.x == a.z ) {
            while( cur.x() != loc2.x() ) {
                if( t > 0 ) {
                    cur.y() += s.y;
                    t -= a.x;
                }
                cur.z() += s.z;
                cur.x() += s.x;
                t += a.y;
                if( !interact( cur ) ) {
                    break;
                }
            }
        } else if( a.y == a.z ) {
            while( cur.y() != loc2.y() ) {
                if( t > 0 ) {
                    cur.x() += s.x;
                    t -= a.z;
                }
                cur.y() += s.y;
                cur.z() += s.z;
                t += a.x;
                if( !interact( cur ) ) {
                    break;
                }
            }
        } else if( a.x > a.y ) {
            while( cur.x() != loc2.x() ) {
                if( t > 0 ) {
                    cur.y() += s.y;
                    t -= a.x;
                }
                if( t2 > 0 ) {
                    cur.z() += s.z;
                    t2 -= a.x;
                }
                cur.x() += s.x;
                t += a.y;
                t2 += a.z;
                if( !interact( cur ) ) {
                    break;
                }
            }
        } else { //dy > dx >= dz
            while( cur.y() != loc2.y() ) {
                if( t > 0 ) {
                    cur.x() += s.x;
                    t -= a.y;
                }
                if( t2 > 0 ) {
                    cur.z() += s.z;
                    t2 -= a.y;
                }
                cur.y() += s.y;
                t += a.x;
                t2 += a.z;
                if( !interact( cur ) ) {
                    break;
                }
            }
        }
    }
}

//Trying to pull points out of a tripoint vector is messy and
//probably slow, so leaving two full functions for now
std::vector<point> line_to( const point &p1, const point &p2, int t )
{
    // Preallocate the number of cells we need instead of allocating them piecewise.
    const int numCells = square_dist( p1, p2 ) + 1;
    std::vector<point> line;
    line.reserve( numCells );
    if( numCells == 1 ) {
        line.push_back( p1 );
    } else {
        bresenham_2d( point_bub_ms( p1 ), point_bub_ms( p2 ), t, [&line]( const point_bub_ms & new_point ) {
            line.push_back( new_point.raw() );
            return true;
        } );
    }
    return line;
}

std::vector <tripoint> line_to( const tripoint &loc1, const tripoint &loc2, int t, int t2 )
{
    // Preallocate the number of cells we need instead of allocating them piecewise.
    const int numCells = square_dist( loc1, loc2 ) + 1;
    std::vector<tripoint> line;
    line.reserve( numCells );
    if( numCells == 1 ) {
        line.push_back( loc1 );
    } else {
        bresenham( tripoint_bub_ms( loc1 ), tripoint_bub_ms( loc2 ), t,
        t2, [&line]( const tripoint_bub_ms & new_point ) {
            line.push_back( new_point.raw() );
            return true;
        } );
    }
    return line;
}

std::vector<point_abs_om> orthogonal_line_to( const point_abs_om &p1, const point_abs_om &p2 )
{
    // Preallocate the number of cells we need instead of allocating them piecewise.
    const int numCells = manhattan_dist( p1, p2 ) + 1;
    std::vector<point_abs_om> points;
    points.reserve( numCells );
    point diff( p2.x() - p1.x(), p2.y() - p1.y() );
    point diff_abs = diff.abs();
    point diff_sign( diff.x > 0 ? 1 : -1, diff.y > 0 ? 1 : -1 );

    point_abs_om iter = p1;
    points.emplace_back( iter );
    point i;
    for( i.x = 0, i.y = 0; i.x < diff_abs.x || i.y < diff_abs.y; ) {
        if( ( 0.5 + i.x ) / diff_abs.x < ( 0.5 + i.y ) / diff_abs.y ) {
            // next step is horizontal
            iter.x() += diff_sign.x;
            i.x++;
        } else {
            // next step is vertical
            iter.y() += diff_sign.y;
            i.y++;
        }
        points.emplace_back( iter );
    }
    return points;
}

float rl_dist_exact( const tripoint &loc1, const tripoint &loc2 )
{
    if( trigdist ) {
        return trig_dist( loc1, loc2 );
    }
    return square_dist( loc1, loc2 );
}

int manhattan_dist( const point &loc1, const point &loc2 )
{
    const point d = ( loc1 - loc2 ).abs();
    return d.x + d.y;
}

int octile_dist( const point &loc1, const point &loc2, int multiplier )
{
    const point d = ( loc1 - loc2 ).abs();
    const int mind = std::min( d.x, d.y );
    // sqrt(2) is approximately 99 / 70
    return ( d.x + d.y - 2 * mind ) * multiplier + mind * multiplier * 99 / 70;
}

float octile_dist_exact( const point &loc1, const point &loc2 )
{
    const point d = ( loc1 - loc2 ).abs();
    const int mind = std::min( d.x, d.y );
    return d.x + d.y - 2 * mind + mind * M_SQRT2;
}

units::angle atan2( const point &p )
{
    return units::atan2( p.y, p.x );
}

units::angle atan2( const rl_vec2d &p )
{
    return units::atan2( p.y, p.x );
}

// This more general version of this function gives correct values for larger values.
unsigned make_xyz( const tripoint &p )
{
    static constexpr double sixteenth_arc = M_PI / 8;
    int vertical_position = ( ( p.z > 0 ) ? 2u : ( p.z < 0 ) ? 1u : 0u ) * 9u;
    if( p.xy() == point::zero ) {
        return vertical_position;
    }
    // Get the arctan of the angle and divide by approximately 22.5 deg to get the octant.
    // the angle is in, then truncate it and map to the right direction.
    // You can read 'octant' as being "number of 22.5 degree sections away from due south".
    // FIXME: atan2 normally takes arguments in ( y, x ) order.  This is
    // passing ( x, y ).
    int octant = atan2( p.x, p.y ) / sixteenth_arc;
    switch( octant ) {
        case 0:
            return direction::SOUTH + vertical_position;
        case 1:
        case 2:
            return direction::SOUTHEAST + vertical_position;
        case 3:
        case 4:
            return direction::EAST + vertical_position;
        case 5:
        case 6:
            return direction::NORTHEAST + vertical_position;
        case -1:
        case -2:
            return direction::SOUTHWEST + vertical_position;
        case -3:
        case -4:
            return direction::WEST + vertical_position;
        case -5:
        case -6:
            return direction::NORTHWEST + vertical_position;
        case 7:
        case 8:
        case -7:
        case -8:
        default:
            return direction::NORTH + vertical_position;
    }
}

// returns the normalized dx, dy, dz for the current line vector.
static std::tuple<double, double, double> slope_of( const std::vector<tripoint> &line )
{
    cata_assert( !line.empty() && line.front() != line.back() );
    const double len = trig_dist( line.front(), line.back() );
    double normDx = ( line.back().x - line.front().x ) / len;
    double normDy = ( line.back().y - line.front().y ) / len;
    double normDz = ( line.back().z - line.front().z ) / len;
    // slope of <x, y, z>
    return std::make_tuple( normDx, normDy, normDz );
}

// returns the normalized dx, dy, dz for the current line vector.
// todo: make it templated to work with all tripoint types?
static std::tuple<double, double, double> slope_of( const std::vector<tripoint_bub_ms> &line )
{
    cata_assert( !line.empty() && line.front() != line.back() );
    const double len = trig_dist( line.front(), line.back() );
    double normDx = ( line.back().x() - line.front().x() ) / len;
    double normDy = ( line.back().y() - line.front().y() ) / len;
    double normDz = ( line.back().z() - line.front().z() ) / len;
    // slope of <x, y, z>
    return std::make_tuple( normDx, normDy, normDz );
}

float get_normalized_angle( const point &start, const point &end )
{
    // Taking the abs value of the difference puts the values in the first quadrant.
    const float absx = std::abs( std::max( start.x, end.x ) - std::min( start.x, end.x ) );
    const float absy = std::abs( std::max( start.y, end.y ) - std::min( start.y, end.y ) );
    const float max = std::max( absx, absy );
    if( max == 0 ) {
        return 0;
    }
    const float min = std::min( absx, absy );
    return min / max;
}

tripoint move_along_line( const tripoint &loc, const std::vector<tripoint> &line,
                          const int distance )
{
    // May want to optimize this, but it's called fairly infrequently as part of specific attack
    // routines, erring on the side of readability.
    tripoint res( loc );
    const auto slope = slope_of( line );
    res.x += distance * std::get<0>( slope );
    res.y += distance * std::get<1>( slope );
    res.z += distance * std::get<2>( slope );
    return res;
}

tripoint_bub_ms move_along_line( const tripoint_bub_ms &loc,
                                 const std::vector<tripoint_bub_ms> &line, const int distance )
{
    // May want to optimize this, but it's called fairly infrequently as part of specific attack
    // routines, erring on the side of readability.
    tripoint_bub_ms res( loc );
    const auto slope = slope_of( line );
    res.x() += distance * std::get<0>( slope );
    res.y() += distance * std::get<1>( slope );
    res.z() += distance * std::get<2>( slope );
    return res;
}

std::vector<tripoint> continue_line( const std::vector<tripoint> &line, const int distance )
{
    return line_to( line.back(), move_along_line( line.back(), line, distance ) );
}

std::vector<tripoint_bub_ms> continue_line( const std::vector<tripoint_bub_ms> &line,
        const int distance )
{
    return line_to( line.back(), move_along_line( line.back(), line, distance ) );
}

rl_vec2d rl_vec3d::xy() const
{
    return rl_vec2d( x, y );
}

float rl_vec2d::magnitude() const
{
    return std::sqrt( x * x + y * y );
}

float rl_vec3d::magnitude() const
{
    return std::sqrt( x * x + y * y + z * z );
}

rl_vec2d rl_vec2d::normalized() const
{
    rl_vec2d ret;
    if( is_null() ) { // shouldn't happen?
        ret.x = ret.y = 1;
        return ret;
    }
    const float m = magnitude();
    ret.x = x / m;
    ret.y = y / m;
    return ret;
}

rl_vec3d rl_vec3d::normalized() const
{
    rl_vec3d ret;
    if( is_null() ) { // shouldn't happen?
        ret.x = ret.y = ret.z = 0;
        return ret;
    }
    const float m = magnitude();
    ret.x = x / m;
    ret.y = y / m;
    ret.z = z / m;
    return ret;
}

rl_vec2d rl_vec2d::rotated( float angle ) const
{
    return rl_vec2d(
               x * std::cos( angle ) - y * std::sin( angle ),
               x * std::sin( angle ) + y * std::cos( angle )
           );
}

rl_vec3d rl_vec3d::rotated( float angle ) const
{
    return rl_vec3d(
               x * std::cos( angle ) - y * std::sin( angle ),
               x * std::sin( angle ) + y * std::cos( angle )
           );
}

float rl_vec2d::dot_product( const rl_vec2d &v ) const
{
    return x * v.x + y * v.y;
}

float rl_vec3d::dot_product( const rl_vec3d &v ) const
{
    return x * v.x + y * v.y + y * v.z;
}

bool rl_vec2d::is_null() const
{
    return !( x || y );
}

point rl_vec2d::as_point() const
{
    return point(
               std::round( x ),
               std::round( y )
           );
}

bool rl_vec3d::is_null() const
{
    return !( x || y || z );
}

tripoint rl_vec3d::as_point() const
{
    return tripoint(
               std::round( x ),
               std::round( y ),
               std::round( z )
           );
}

// scale.
rl_vec2d rl_vec2d::operator*( const float rhs ) const
{
    rl_vec2d ret;
    ret.x = x * rhs;
    ret.y = y * rhs;
    return ret;
}

rl_vec3d &rl_vec3d::operator*=( const float rhs )
{
    x *= rhs;
    y *= rhs;
    z *= rhs;
    return *this;
}

rl_vec3d rl_vec3d::operator*( const float rhs ) const
{
    return rl_vec3d( *this ) *= rhs;
}

// subtract
rl_vec2d rl_vec2d::operator-( const rl_vec2d &rhs ) const
{
    rl_vec2d ret;
    ret.x = x - rhs.x;
    ret.y = y - rhs.y;
    return ret;
}

rl_vec3d rl_vec3d::operator-( const rl_vec3d &rhs ) const
{
    rl_vec3d ret;
    ret.x = x - rhs.x;
    ret.y = y - rhs.y;
    ret.z = z - rhs.z;
    return ret;
}

// unary negation
rl_vec2d rl_vec2d::operator-() const
{
    rl_vec2d ret;
    ret.x = -x;
    ret.y = -y;
    return ret;
}

rl_vec3d rl_vec3d::operator-() const
{
    rl_vec3d ret;
    ret.x = -x;
    ret.y = -y;
    ret.z = -z;
    return ret;
}

rl_vec2d rl_vec2d::operator+( const rl_vec2d &rhs ) const
{
    rl_vec2d ret;
    ret.x = x + rhs.x;
    ret.y = y + rhs.y;
    return ret;
}

rl_vec3d rl_vec3d::operator+( const rl_vec3d &rhs ) const
{
    rl_vec3d ret;
    ret.x = x + rhs.x;
    ret.y = y + rhs.y;
    ret.z = z + rhs.z;
    return ret;
}

rl_vec2d rl_vec2d::operator/( const float rhs ) const
{
    rl_vec2d ret;
    ret.x = x / rhs;
    ret.y = y / rhs;
    return ret;
}

rl_vec3d &rl_vec3d::operator/=( const float rhs )
{
    x /= rhs;
    y /= rhs;
    z /= rhs;
    return *this;
}

rl_vec3d rl_vec3d::operator/( const float rhs ) const
{
    return rl_vec3d( *this ) /= rhs;
}

void calc_ray_end( units::angle angle, const int range, const tripoint &p, tripoint &out )
{
    // forces input angle to be between 0 and 360, calculated from actual input
    angle = fmod( angle, 360_degrees );
    if( angle < 0_degrees ) {
        angle += 360_degrees;
    }
    out.z = p.z;
    if( trigdist ) {
        out.x = p.x + range * cos( angle );
        out.y = p.y + range * sin( angle );
    } else {
        int mult = 0;
        if( angle >= 135_degrees && angle <= 315_degrees ) {
            mult = -1;
        } else {
            mult = 1;
        }

        if( angle <= 45_degrees || ( 135_degrees <= angle && angle <= 215_degrees ) ||
            315_degrees < angle ) {
            out.x = p.x + range * mult;
            out.y = p.y + range * tan( angle ) * mult;
        } else {
            out.x = p.x + range * 1 / tan( angle ) * mult;
            out.y = p.y + range * mult;
        }
    }
}

units::angle coord_to_angle( const tripoint &a, const tripoint &b )
{
    units::angle rad = units::atan2( b.y - a.y, b.x - a.x );
    if( rad < 0_degrees ) {
        rad += 2_pi_radians;
    }
    return rad;
}

FastDistanceApproximation trig_dist_fast( const tripoint_bub_ms &loc1, const tripoint_bub_ms &loc2 )
{
    return FastDistanceApproximation(
               ( loc1.x() - loc2.x() ) * ( loc1.x() - loc2.x() ) +
               ( loc1.y() - loc2.y() ) * ( loc1.y() - loc2.y() ) +
               ( loc1.z() - loc2.z() ) * ( loc1.z() - loc2.z() ) );
}

FastDistanceApproximation square_dist_fast( const tripoint_bub_ms &loc1,
        const tripoint_bub_ms &loc2 )
{
    const tripoint_rel_ms d = ( loc1 - loc2 ).abs();
    return FastDistanceApproximation( std::max( { d.x(), d.y(), d.z() } ) );
}

FastDistanceApproximation rl_dist_fast( const point_bub_ms &a, const point_bub_ms &b )
{
    return rl_dist_fast( tripoint_bub_ms( a, 0 ), tripoint_bub_ms( b, 0 ) );
}

float trig_dist( const tripoint_bub_ms &loc1, const tripoint_bub_ms &loc2 )
{
    return std::sqrt( static_cast<double>( ( loc1.x() - loc2.x() ) * ( loc1.x() - loc2.x() ) ) +
                      ( ( loc1.y() - loc2.y() ) * ( loc1.y() - loc2.y() ) ) +
                      ( ( loc1.z() - loc2.z() ) * ( loc1.z() - loc2.z() ) ) );
}

float trig_dist( const point_bub_ms &loc1, const point_bub_ms &loc2 )
{
    return trig_dist( tripoint_bub_ms( loc1, 0 ), tripoint_bub_ms( loc2, 0 ) );
}
