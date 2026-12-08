#pragma once
#ifndef CATA_SRC_COORDINATES_H
#define CATA_SRC_COORDINATES_H

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <functional>
#include <iosfwd>
#include <iterator>
#include <string>
#include <tuple>
#include <type_traits>
#include <utility>
#include <vector>

#include "domains/systems/cata_compiler_support.h"
#include "domains/map/coords_fwd.h"  // IWYU pragma: export
#include "domains/map/cuboid_rectangle.h"
#include "domains/systems/debug.h"
#include "domains/map/line.h"  // IWYU pragma: keep
#include "domains/map/map_scale_constants.h"
#include "domains/map/point.h"

class JsonOut;
class JsonValue;

namespace coords
{
template <typename Point, origin Origin, scale Scale> class coord_point_ob;

constexpr int map_squares_per( scale s )
{
    static_assert( SEEX == SEEY, "we assume submaps are square" );
    static_assert( OMAPX == OMAPY, "we assume overmaps are square" );

    switch( s ) {
        case scale::map_square:
            return 1;
        case scale::submap:
            return SEEX;
        case scale::overmap_terrain:
            return SEEX * 2;
        case scale::segment:
            return SEG_SIZE * map_squares_per( scale::overmap_terrain );
        case scale::overmap:
            return OMAPX * map_squares_per( scale::overmap_terrain );
        default:
            constexpr_fatal( 0, "Requested scale of %d", s );
    }
}

constexpr origin origin_from_scale( scale s )
{
    switch( s ) {
        case scale::submap:
            return origin::submap;
        case scale::overmap_terrain:
            return origin::overmap_terrain;
        case scale::overmap:
            return origin::overmap;
        default:
            constexpr_fatal( origin::abs, "Requested origin for scale %d", s );
    }
}

constexpr scale scale_from_origin( origin o )
{
    switch( o ) {
        case origin::submap:
            return scale::submap;
        case origin::overmap_terrain:
            return scale::overmap_terrain;
        case origin::overmap:
            return scale::overmap;
        default:
            constexpr_fatal( ms, "Requested scale for origin %d", o );
    }
}

/**
 * A generic coordinate-type-safe point.
 *
 * Generally you wouldn't use this class directly, but via the typedefs below
 * (point_abs_ms, etc.).
 *
 * Point should be the underlying representation type (either point or
 * tripoint).
 *
 * Origin and Scale define the coordinate system for the point.
 *
 * InBounds define if the point is guaranteed to be inbounds.
 *
 * For more details see doc/c++/POINTS_COORDINATES.md.
 */
template<typename Point>
class coord_point_base
{
    public:
        std::string to_string() const {
            return raw_.to_string();
        }
        std::string to_string_writable() const {
            return raw_.to_string_writable();
        }

        void serialize( JsonOut &jsout ) const {
            raw_.serialize( jsout );
        }

    protected:
        constexpr coord_point_base() = default;

        template <typename... Ts>
        explicit constexpr coord_point_base( Ts &&... ts ) : raw_( std::forward<Ts>( ts )... ) {}

        Point raw_;
};

template<typename Point, typename Subpoint>
class coord_point_mut : public coord_point_base<Point>
{
    protected:
        using base = coord_point_base<Point>;

    public:
        constexpr coord_point_mut() = default;
        explicit constexpr coord_point_mut( const Point &p ) : base( p ) {}
        template <typename T>
        constexpr coord_point_mut( const Subpoint &p, T z ) : base( p.raw(), z ) {}
        template<typename T>
        constexpr coord_point_mut( T x, T y ) : base( x, y ) {}
        template<typename T>
        constexpr coord_point_mut( T x, T y, T z ) : base( x, y, z ) {}

        // TODO: move the const accessors into base when cata-unsequenced-calls is fixed.
        constexpr const Point &raw() const {
            return this->raw_;
        }

        constexpr auto x() const {
            return raw().x;
        }
        constexpr auto y() const {
            return raw().y;
        }
        constexpr auto z() const {
            return raw().z;
        }

        constexpr Point &raw() {
            return this->raw_;
        }

        constexpr auto &x() {
            return raw().x;
        }
        constexpr auto &y() {
            return raw().y;
        }
        constexpr auto &z() {
            return raw().z;
        }

        void deserialize( const JsonValue &jv ) {
            raw().deserialize( jv );
        }
};

template<typename Point, origin Origin, scale Scale>
class coord_point_ob_rel
{
    public:
        static const coord_point_ob<Point, Origin, Scale> north;
        static const coord_point_ob<Point, Origin, Scale> north_east;
        static const coord_point_ob<Point, Origin, Scale> east;
        static const coord_point_ob<Point, Origin, Scale> south_east;
        static const coord_point_ob<Point, Origin, Scale> south;
        static const coord_point_ob<Point, Origin, Scale> south_west;
        static const coord_point_ob<Point, Origin, Scale> west;
        static const coord_point_ob<Point, Origin, Scale> north_west;
};

template<typename Point, origin Origin, scale Scale>
class coord_point_ob_3d
{
    public:
        static const coord_point_ob<Point, Origin, Scale> above;
        static const coord_point_ob<Point, Origin, Scale> below;
};

class coord_point_ob_not_rel {};
class coord_point_ob_not_3d {};

template<typename Point, origin Origin, scale Scale>
class coord_point_ob : public
    coord_point_mut<Point, coord_point_ob<point, Origin, Scale>>,
            public std::
            conditional_t<Origin == origin::relative, coord_point_ob_rel<Point, Origin, Scale>, coord_point_ob_not_rel>,
            public std::
            conditional_t < Origin == origin::relative &&Point::dimension == 3,
            coord_point_ob_3d<Point, Origin, Scale>, coord_point_ob_not_3d >
{
        using base = coord_point_mut<Point, coord_point_ob<point, Origin, Scale>>;

    public:
        using base::base;

        static constexpr int dimension = Point::dimension;
        // Coordinate representing the origin
        static const coord_point_ob zero;
        // Coordinate with minimum representable coordinates
        static const coord_point_ob min;
        // Coordinate with maximum representable coordinates
        static const coord_point_ob max;
        // Sentinel value for returning and detecting invalid coordinates.
        // Equal to @ref min for backward compatibility.
        static const coord_point_ob invalid;
        constexpr bool is_invalid() const {
            return *this == invalid;
        }

        static coord_point_ob from_string( const std::string &s ) {
            return coord_point_ob( Point::from_string( s ) );
        }

        static constexpr bool is_inbounds = false;
        using this_as_tripoint = coord_point_ob<tripoint, Origin, Scale>;
        using this_as_point = coord_point_ob<point, Origin, Scale>;
        using this_as_ob = coord_point_ob<Point, Origin, Scale>;
        using this_as_tripoint_ob = coord_point_ob<tripoint, Origin, Scale>;

        template <typename T>
        static constexpr coord_point_ob make_unchecked( T x, T y ) {
            return coord_point_ob( x, y );
        }
        template <typename T>
        static constexpr coord_point_ob make_unchecked( T x, T y, T z ) {
            return coord_point_ob( x, y, z );
        }
        static constexpr coord_point_ob make_unchecked( const base &other ) {
            return coord_point_ob( other );
        }
        static constexpr coord_point_ob make_unchecked( const Point &other ) {
            return coord_point_ob( other );
        }
        template <typename T>
        static constexpr coord_point_ob make_unchecked( const this_as_point &other, T z ) {
            return coord_point_ob( other, z );
        }
        template <typename T>
        static constexpr coord_point_ob make_unchecked( const point &other, T z ) {
            return coord_point_ob( other.x, other.y, z );
        }

        constexpr auto xy() const {
            return this_as_point( this->raw().xy() );
        }

        constexpr auto abs() const {
            return coord_point_ob( this->raw().abs() );
        }

        constexpr auto rotate( int turns, const point &dim = point::south_east ) const {
            return coord_point_ob( this->raw().rotate( turns, dim ) );
        }

        constexpr auto rotate_in_map( int turns ) const {
            return coord_point_ob( this->raw().rotate_in_map( turns ) );
        }

        friend inline this_as_ob operator+( const coord_point_ob &l, const point &r ) {
            return this_as_ob( l.raw() + r );
        }

        friend inline this_as_tripoint_ob operator+( const coord_point_ob &l, const tripoint &r ) {
            return this_as_tripoint_ob( l.raw() + r );
        }

        friend inline this_as_ob operator+( const point &l, const coord_point_ob &r ) {
            return this_as_ob( l + r.raw() );
        }

        friend inline this_as_tripoint_ob operator+( const tripoint &l, const coord_point_ob &r ) {
            return this_as_tripoint_ob( l + r.raw() );
        }

        friend inline this_as_ob operator-( const coord_point_ob &l, const point &r ) {
            return this_as_ob( l.raw() - r );
        }

        friend inline this_as_tripoint_ob operator-( const coord_point_ob &l, const tripoint &r ) {
            return this_as_tripoint_ob( l.raw() - r );
        }
};

// These definitions can go in the class in clang and gcc, and are much shorter there,
// but MSVC doesn't allow that, so...
template<typename Point, origin Origin, scale Scale>
const coord_point_ob<Point, Origin, Scale>
coord_point_ob<Point, Origin, Scale>::min =
    coord_point_ob<Point, Origin, Scale>( Point::min );
template<typename Point, origin Origin, scale Scale>
const coord_point_ob<Point, Origin, Scale>
coord_point_ob<Point, Origin, Scale>::max =
    coord_point_ob<Point, Origin, Scale>( Point::max );
template<typename Point, origin Origin, scale Scale>
const coord_point_ob<Point, Origin, Scale>
coord_point_ob<Point, Origin, Scale>::invalid =
    coord_point_ob<Point, Origin, Scale>( Point::invalid );
template<typename Point, origin Origin, scale Scale>
const coord_point_ob<Point, Origin, Scale>
coord_point_ob<Point, Origin, Scale>::zero =
    coord_point_ob<Point, Origin, Scale>( Point::zero );
template<typename Point, origin Origin, scale Scale>
const coord_point_ob<Point, Origin, Scale>
coord_point_ob_rel<Point, Origin, Scale>::north
    =
        coord_point_ob<Point, Origin, Scale>( Point::north );
template<typename Point, origin Origin, scale Scale>
const coord_point_ob<Point, Origin, Scale>
coord_point_ob_rel<Point, Origin, Scale>::north_east
    =
        coord_point_ob<Point, Origin, Scale>( Point::north_east );
template<typename Point, origin Origin, scale Scale>
const coord_point_ob<Point, Origin, Scale>
coord_point_ob_rel<Point, Origin, Scale>::east
    =
        coord_point_ob<Point, Origin, Scale>( Point::east );
template<typename Point, origin Origin, scale Scale>
const coord_point_ob<Point, Origin, Scale>
coord_point_ob_rel<Point, Origin, Scale>::south_east
    =
        coord_point_ob<Point, Origin, Scale>( Point::south_east );
template<typename Point, origin Origin, scale Scale>
const coord_point_ob<Point, Origin, Scale>
coord_point_ob_rel<Point, Origin, Scale>::south
    =
        coord_point_ob<Point, Origin, Scale>( Point::south );
template<typename Point, origin Origin, scale Scale>
const coord_point_ob<Point, Origin, Scale>
coord_point_ob_rel<Point, Origin, Scale>::south_west
    =
        coord_point_ob<Point, Origin, Scale>( Point::south_west );
template<typename Point, origin Origin, scale Scale>
const coord_point_ob<Point, Origin, Scale>
coord_point_ob_rel<Point, Origin, Scale>::west
    =
        coord_point_ob<Point, Origin, Scale>( Point::west );
template<typename Point, origin Origin, scale Scale>
const coord_point_ob<Point, Origin, Scale>
coord_point_ob_rel<Point, Origin, Scale>::north_west
    =
        coord_point_ob<Point, Origin, Scale>( Point::north_west );
template<typename Point, origin Origin, scale Scale>
const coord_point_ob<Point, Origin, Scale>
coord_point_ob_3d<Point, Origin, Scale>::above
    =
        coord_point_ob<Point, Origin, Scale>( Point::above );
template<typename Point, origin Origin, scale Scale>
const coord_point_ob<Point, Origin, Scale>
coord_point_ob_3d<Point, Origin, Scale>::below
    =
        coord_point_ob<Point, Origin, Scale>( Point::below );

template<typename Point, origin Origin, scale Scale>
class coord_point_ib : public coord_point_ob<Point, Origin, Scale>
{
        using base = coord_point_ob<Point, Origin, Scale>;
        using base::base;

    public:
        static constexpr bool is_inbounds = true;
        using this_as_tripoint = coord_point_ib<tripoint, Origin, Scale>;
        using this_as_point = coord_point_ib<point, Origin, Scale>;
        using this_as_tripoint_ob = coord_point_ob<tripoint, Origin, Scale>;
        using this_as_ob = base;

        // Explicit functions to construct inbounds versions without doing any
        // bounds checking. Only use these with a very good reason, when you
        // are completely sure the result will be inbounds.
        template <typename T>
        static constexpr coord_point_ib make_unchecked( T x, T y ) {
            return coord_point_ib( x, y );
        }
        template <typename T>
        static constexpr coord_point_ib make_unchecked( T x, T y, T z ) {
            return coord_point_ib( x, y, z );
        }
        static constexpr coord_point_ib make_unchecked( const base &other ) {
            return coord_point_ib( other );
        }
        static constexpr coord_point_ib make_unchecked( const Point &other ) {
            return coord_point_ib( other );
        }
        template <typename T>
        static constexpr coord_point_ib make_unchecked( const this_as_point &other, T z ) {
            return coord_point_ib( other, z );
        }
        template <typename T>
        static constexpr coord_point_ib make_unchecked( const point &other, T z ) {
            return coord_point_ib( other.x, other.y, z );
        }

        // Allow implicit conversions from inbounds to out of bounds.
        // NOLINTNEXTLINE(google-explicit-constructor)
        operator const this_as_ob &() const {
            return *this;
        }

        const this_as_ob &as_ob() const {
            return *this;
        }

        constexpr auto xy() const {
            return this_as_point::make_unchecked( this->raw().xy() );
        }
};

} // namespace coords

#include "domains/systems/coordinates_hdr_projection.h" // IWYU pragma: export
#include "domains/systems/coordinates_hdr_algorithms.h" // IWYU pragma: export

#endif // CATA_SRC_COORDINATES_H
