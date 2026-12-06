#pragma once
#ifndef CATA_SRC_COORDINATES_HDR_PROJECTION_H
#define CATA_SRC_COORDINATES_HDR_PROJECTION_H

namespace coords
{
template<typename Point, origin Origin, scale Scale>
constexpr inline coord_point_ob<Point, Origin, Scale> &operator+=
( coord_point_ob<Point, Origin, Scale>
  &me, const coord_point_ob<Point, origin::relative, Scale> &r )
{
    me.raw() += r.raw();
    return me;
}

template<typename Point, origin Origin, scale Scale>
constexpr inline coord_point_ob<Point, Origin, Scale> &operator-=
( coord_point_ob<Point, Origin, Scale>
  &me, const coord_point_ob<Point, origin::relative, Scale> &r )
{
    me.raw() -= r.raw();
    return me;
}

template<typename Point, origin Origin, scale Scale>
constexpr inline coord_point_ob<Point, Origin, Scale> &operator+=
( coord_point_ob<Point, Origin, Scale>
  &me, const point &r )
{
    me.raw() += r;
    return me;
}

template<typename Point, origin Origin, scale Scale>
constexpr inline coord_point_ob<Point, Origin, Scale> &operator-=
( coord_point_ob<Point, Origin, Scale>
  &me, const point &r )
{
    me.raw() -= r;
    return me;
}

template<typename Point, origin Origin, scale Scale>
constexpr inline coord_point_ob<Point, Origin, Scale> &operator+=
( coord_point_ob<Point, Origin, Scale>
  &me, const tripoint &r )
{
    me.raw() += r;
    return me;
}

template<typename Point, origin Origin, scale Scale>
constexpr inline coord_point_ob<Point, Origin, Scale> &operator-=
( coord_point_ob<Point, Origin, Scale>
  &me, const tripoint &r )
{
    me.raw() -= r;
    return me;
}

template<typename Point, origin Origin, scale Scale>
constexpr inline bool operator==( const coord_point_ob<Point, Origin, Scale> &l,
                                  const coord_point_ob<Point, Origin, Scale> &r )
{
    return l.raw() == r.raw();
}

template<typename Point, origin Origin, scale Scale>
constexpr inline bool operator!=( const coord_point_ob<Point, Origin, Scale> &l,
                                  const coord_point_ob<Point, Origin, Scale> &r )
{
    return l.raw() != r.raw();
}

template<typename Point, origin Origin, scale Scale>
constexpr inline bool operator<( const coord_point_ob<Point, Origin, Scale> &l,
                                 const coord_point_ob<Point, Origin, Scale> &r )
{
    return l.raw() < r.raw();
}

template<typename PointL, typename PointR, origin OriginL, scale Scale>
constexpr inline auto operator+(
    const coord_point_ob<PointL, OriginL, Scale> &l,
    const coord_point_ob<PointR, origin::relative, Scale> &r )
{
    using PointResult = decltype( PointL() + PointR() );
    return coord_point_ob<PointResult, OriginL, Scale>( l.raw() + r.raw() );
}

template < typename PointL, typename PointR, origin OriginR, scale Scale,
           // enable_if to prevent ambiguity with above when both args are
           // relative
           typename = std::enable_if_t < OriginR != origin::relative >>
constexpr inline auto operator+(
    const coord_point_ob<PointL, origin::relative, Scale> &l,
    const coord_point_ob<PointR, OriginR, Scale> &r )
{
    using PointResult = decltype( PointL() + PointR() );
    return coord_point_ob<PointResult, OriginR, Scale>( l.raw() + r.raw() );
}

template<typename PointL, typename PointR, origin OriginL, scale Scale>
constexpr inline auto operator-(
    const coord_point_ob<PointL, OriginL, Scale> &l,
    const coord_point_ob<PointR, origin::relative, Scale> &r )
{
    using PointResult = decltype( PointL() + PointR() );
    return coord_point_ob<PointResult, OriginL, Scale>( l.raw() - r.raw() );
}

template < typename PointL, typename PointR, origin Origin, scale Scale,
           // enable_if to prevent ambiguity with above when both args are
           // relative
           typename = std::enable_if_t < Origin != origin::relative >>
constexpr inline auto operator-(
    const coord_point_ob<PointL, Origin, Scale> &l,
    const coord_point_ob<PointR, Origin, Scale> &r )
{
    using PointResult = decltype( PointL() + PointR() );
    return coord_point_ob<PointResult, origin::relative, Scale>( l.raw() - r.raw() );
}

template<typename Point, origin Origin, scale Scale>
constexpr inline auto operator-(
    const coord_point_ob<Point, Origin, Scale> &l )
{
    using PointResult = decltype( Point() );
    return coord_point_ob<PointResult, Origin, Scale>( - l.raw() );
}

// Only relative points can be multiplied by a constant
template<typename Point, scale Scale>
constexpr inline coord_point_ob<Point, origin::relative, Scale> operator*(
    int l, const coord_point_ob<Point, origin::relative, Scale> &r )
{
    return coord_point_ob<Point, origin::relative, Scale>( l * r.raw() );
}

template<typename Point, scale Scale>
constexpr inline coord_point_ob<Point, origin::relative, Scale> operator*(
    const coord_point_ob<Point, origin::relative, Scale> &r, int l )
{
    return coord_point_ob<Point, origin::relative, Scale>( r.raw() * l );
}

template<typename Point, origin Origin, scale Scale>
inline std::ostream &operator<<( std::ostream &os,
                                 const coord_point_ob<Point, Origin, Scale> &p )
{
    return os << p.raw();
}

template <typename Point, origin Origin, scale Scale>
constexpr inline coord_point < Point, Origin, Scale>
coord_min( const coord_point_ob<Point, Origin, Scale> &l,
           const coord_point_ob<Point, Origin, Scale> &r )
{
    return coord_point < Point, Origin, Scale >::make_unchecked( std::min( l.x(), r.x() ),
            std::min( l.y(), r.y() ), std::min( l.z(),
                    r.z() ) );
}

template <typename Point, origin Origin, scale Scale>
constexpr inline coord_point < Point, Origin, Scale >
coord_max( const coord_point_ob<Point, Origin, Scale> &l,
           const coord_point_ob<Point, Origin, Scale> &r )
{
    return coord_point < Point, Origin, Scale >::make_unchecked( std::max( l.x(), r.x() ),
            std::max( l.y(), r.y() ), std::max( l.z(),
                    r.z() ) );
}

// Min and max of inbounds points results in an inbounds point.

template <typename Point, origin Origin, scale Scale>
constexpr inline coord_point_ib < Point, Origin, Scale>
coord_min( const coord_point_ib<Point, Origin, Scale> &l,
           const coord_point_ib<Point, Origin, Scale> &r )
{
    return coord_point_ib < Point, Origin, Scale >::make_unchecked( std::min( l.x(), r.x() ),
            std::min( l.y(), r.y() ), std::min( l.z(),
                    r.z() ) );
}

template <typename Point, origin Origin, scale Scale>
constexpr inline coord_point_ib < Point, Origin, Scale >
coord_max( const coord_point_ib<Point, Origin, Scale> &l,
           const coord_point_ib<Point, Origin, Scale> &r )
{
    return coord_point_ib < Point, Origin, Scale >::make_unchecked( std::max( l.x(), r.x() ),
            std::max( l.y(), r.y() ), std::max( l.z(),
                    r.z() ) );
}

template<int ScaleUp, int ScaleDown, scale ResultScale>
struct project_to_impl;

template<int ScaleUp, scale ResultScale>
struct project_to_impl<ScaleUp, 0, ResultScale> {
    template<template<class, origin, scale> class coord, typename Point, origin Origin, scale SourceScale>
    coord<Point, Origin, ResultScale> CATA_FORCEINLINE operator()(
        const coord<Point, Origin, SourceScale> src ) {
        // Inbounds points are guaranteed to be inbounds after scaling up.
        //
        // e.g. point_bub_sm_ib scaled up to point_bub_ms_ib points to the top
        // left of the submap, which is still inbounds.
        return coord<Point, Origin, ResultScale>::make_unchecked( multiply_xy( src.raw(),
                ScaleUp ) );
    }
};

template<int ScaleDown, scale ResultScale>
struct project_to_impl<0, ScaleDown, ResultScale> {
    template<typename Point, origin Origin, scale SourceScale>
    coord_point_ob<Point, Origin, ResultScale> CATA_FORCEINLINE operator()(
        const coord_point_ob<Point, Origin, SourceScale> src ) {
        return coord_point_ob<Point, Origin, ResultScale>(
                   divide_xy_round_to_minus_infinity( src.raw(), ScaleDown ) );
    }

    template<typename Point, origin Origin, scale SourceScale>
    coord_point_ib<Point, Origin, ResultScale> CATA_FORCEINLINE operator()(
        const coord_point_ib<Point, Origin, SourceScale> src ) {
        // Inbounds points are guaranteed to be inbounds after scaling down.
        //
        // They are also guaranteed to be >= 0, so we can use a more effecient method of scaling.
        return coord_point_ib<Point, Origin, ResultScale>::make_unchecked(
                   divide_xy_round_to_minus_infinity_non_negative( src.raw(), ScaleDown ) );
    }
};

template<scale ResultScale, typename Point, origin Origin, scale SourceScale>
CATA_FORCEINLINE auto project_to( const coord_point_ob<Point, Origin, SourceScale> src )
{
    constexpr int scale_down = map_squares_per( ResultScale ) / map_squares_per( SourceScale );
    constexpr int scale_up = map_squares_per( SourceScale ) / map_squares_per( ResultScale );
    return project_to_impl<scale_up, scale_down, ResultScale>()( src );
}

template<scale ResultScale, typename Point, origin Origin, scale SourceScale>
CATA_FORCEINLINE auto project_to( const coord_point_ib<Point, Origin, SourceScale> src )
{
    constexpr int scale_down = map_squares_per( ResultScale ) / map_squares_per( SourceScale );
    constexpr int scale_up = map_squares_per( SourceScale ) / map_squares_per( ResultScale );
    return project_to_impl<scale_up, scale_down, ResultScale>()( src );
}

// Resolves the remainer type for project_remain. In most cases the result shares
// the same InBounds as the source, however some cases let us get inbounds results
// from out of bounds input.
//
// This needs to be special cased, as due to the existance of tinymap we cannot
// do this for origin::reality_bubble
template<typename Point, origin RemainderOrigin, scale SourceScale, bool InBounds>
struct remainder_inbounds {
    using type =
        std::conditional_t<InBounds, coord_point_ib<Point, RemainderOrigin, SourceScale>, coord_point_ob<Point, RemainderOrigin, SourceScale>>;
};

// *_sm_ms are always inbounds as remainder.
template<typename Point, bool InBounds>
struct remainder_inbounds<Point, origin::submap, scale::map_square, InBounds> {
    using type = coord_point_ib<Point, origin::submap, scale::map_square>;
};

template<typename Point, origin RemainderOrigin, scale SourceScale, bool InBounds>
using remainder_inbounds_t = typename
                             remainder_inbounds<Point, RemainderOrigin, SourceScale, InBounds>::type;

template<typename Point, origin QuotientOrigin, scale SourceScale, bool InBounds>
using quotient_type_t =
    std::conditional_t<InBounds, coord_point_ib<Point, QuotientOrigin, SourceScale>, coord_point_ob<Point, QuotientOrigin, SourceScale>>;

template<origin Origin, scale CoarseScale, scale FineScale, bool InBounds>
struct quotient_remainder_helper {
    constexpr static origin RemainderOrigin = origin_from_scale( CoarseScale );
    using quotient_type = quotient_type_t<point, Origin, CoarseScale, InBounds>;
    using quotient_type_tripoint = quotient_type_t<tripoint, Origin, CoarseScale, InBounds>;
    using quotient_type_ob = quotient_type_t<point, Origin, CoarseScale, false>;
    using quotient_type_tripoint_ob = quotient_type_t<tripoint, Origin, CoarseScale, false>;
    using remainder_type = remainder_inbounds_t<point, RemainderOrigin, FineScale, InBounds>;
    using remainder_type_tripoint =
        remainder_inbounds_t<tripoint, RemainderOrigin, FineScale, InBounds>;
    using remainder_type_ob = remainder_inbounds_t<point, RemainderOrigin, FineScale, false>;
    using remainder_type_tripoint_ob =
        remainder_inbounds_t<tripoint, RemainderOrigin, FineScale, false>;
};

template<origin Origin, scale CoarseScale, scale FineScale, bool InBounds>
struct quotient_remainder_point {
    using helper = quotient_remainder_helper<Origin, CoarseScale, FineScale, InBounds>;
    using quotient_type = typename helper::quotient_type;
    using remainder_type = typename helper::remainder_type;

    quotient_type quotient;
    remainder_type remainder;

    // For assigning to std::tie( q, r );
    // NOLINTNEXTLINE(google-explicit-constructor)
    operator std::tuple<quotient_type &, remainder_type &>() {
        return std::tie( quotient, remainder );
    }
};

template<origin Origin, scale CoarseScale, scale FineScale, bool InBounds>
struct quotient_remainder_tripoint {
    using helper = quotient_remainder_helper<Origin, CoarseScale, FineScale, InBounds>;
    using quotient_type = typename helper::quotient_type;
    using quotient_type_tripoint = typename helper::quotient_type_tripoint;
    using quotient_type_ob = typename helper::quotient_type_ob;
    using quotient_type_tripoint_ob = typename helper::quotient_type_tripoint_ob;
    using remainder_type = typename helper::remainder_type;
    using remainder_type_tripoint = typename helper::remainder_type_tripoint;
    using remainder_type_ob = typename helper::remainder_type_ob;
    using remainder_type_tripoint_ob = typename helper::remainder_type_tripoint_ob;

    // Annoyingly, for the conversion operators below to work correctly, we
    // need to have point and tripoint version of both quotient and remainder
    // ready here, so that we can take references to any of them.
    // Luckily the entire lifetime of this struct should be pretty short, so
    // the compiler can do its magic to remove the overhead of initializing the
    // ones that don't actually get used.
    quotient_type quotient;
    remainder_type remainder;
    quotient_type_tripoint quotient_tripoint;
    remainder_type_tripoint remainder_tripoint;

    // For assigning to std::tie( q, r );
    // Exactly one of the two resulting types should be a tripoint, so that the
    // z-coordinate doesn't get duplicated.
    // NOLINTNEXTLINE(google-explicit-constructor)
    operator std::tuple<quotient_type_tripoint &, remainder_type &>() {
        return std::tie( quotient_tripoint, remainder );
    }
    // NOLINTNEXTLINE(google-explicit-constructor)
    operator std::tuple<quotient_type &, remainder_type_tripoint &>() {
        return std::tie( quotient, remainder_tripoint );
    }

    // Additional conversions that allow converting _ib results to _ob outputs.
    // The template trickery is to avoid ambiguous overloads

    template < typename quotient_tripoint_ob = quotient_type_tripoint_ob,
               std::enable_if_t < !std::is_same_v<quotient_type_tripoint, quotient_tripoint_ob >> * = nullptr >
    // NOLINTNEXTLINE(google-explicit-constructor)
    operator std::tuple<quotient_type_tripoint_ob &, remainder_type &>() {
        return std::tie( static_cast<quotient_type_tripoint_ob &>( quotient_tripoint ), remainder );
    }
    template < typename quotient_ob = quotient_type_ob,
               std::enable_if_t < !std::is_same_v<quotient_type, quotient_ob >> * = nullptr >
    // NOLINTNEXTLINE(google-explicit-constructor)
    operator std::tuple<quotient_ob &, remainder_type_tripoint &>() {
        return std::tie( static_cast<quotient_ob &>( quotient ), remainder_tripoint );
    }

    template < typename remainder_ob = remainder_type_ob,
               std::enable_if_t < !std::is_same_v<remainder_type, remainder_ob >> * = nullptr >
    // NOLINTNEXTLINE(google-explicit-constructor)
    operator std::tuple<quotient_type_tripoint &, remainder_ob &>() {
        return std::tie( quotient_tripoint, static_cast<remainder_ob &>( remainder ) );
    }
    template < typename remainder_tripoint_ob = remainder_type_tripoint_ob,
               std::enable_if_t < !std::is_same_v<remainder_type_tripoint, remainder_tripoint_ob >> * = nullptr >
    // NOLINTNEXTLINE(google-explicit-constructor)
    operator std::tuple<quotient_type &, remainder_tripoint_ob &>() {
        return std::tie( quotient, static_cast<remainder_tripoint_ob &>( remainder_tripoint ) );
    }

};

// project_remain returns a helper struct, intended to be used with std::tie
// to pull out the two components of the result.
// For example, when splitting a point:
//  point_abs_sm val;
//  point_abs_om quotient;
//  point_om_sm remainder;
//  std::tie( quotient, remainder ) = project_remain<coords::om>( val );
//
// If passing a tripoint to project_remain, you must choose exactly one of the
// quotient or remainder to get the z coordinate.  Both of these should work:
//  tripoint_abs_sm val;
//
//  tripoint_abs_om quotient;
//  point_om_sm remainder;
//  std::tie( quotient, remainder ) = project_remain<coords::om>( val );
//
//  point_abs_om quotient;
//  tripoint_om_sm remainder;
//  std::tie( quotient, remainder ) = project_remain<coords::om>( val );
template<scale ResultScale, origin Origin, scale SourceScale, template<class, origin, scale> class coord, bool InBounds = coord<point, Origin, SourceScale>::is_inbounds>
CATA_FORCEINLINE quotient_remainder_point<Origin, ResultScale, SourceScale, InBounds>
project_remain(
    const coord<point, Origin, SourceScale> src )
{
    constexpr int ScaleDown = map_squares_per( ResultScale ) / map_squares_per( SourceScale );
    static_assert( ScaleDown > 0, "You can only project to coarser coordinate systems" );
    constexpr static origin RemainderOrigin = origin_from_scale( ResultScale );
    coord_point<point, Origin, ResultScale, InBounds> quotient = project_to< ResultScale>( src );
    remainder_inbounds_t<point, RemainderOrigin, SourceScale, InBounds> remainder =
        remainder_inbounds_t<point, RemainderOrigin, SourceScale, InBounds>::make_unchecked(
            src.raw() - quotient.raw() * ScaleDown );

    return { quotient, remainder };
}

template<scale ResultScale, origin Origin, scale SourceScale, template<class, origin, scale> class coord, bool InBounds = coord<tripoint, Origin, SourceScale>::is_inbounds>
CATA_FORCEINLINE quotient_remainder_tripoint<Origin, ResultScale, SourceScale, InBounds>
project_remain(
    const coord<tripoint, Origin, SourceScale> src )
{
    using qrp = quotient_remainder_tripoint<Origin, ResultScale, SourceScale, InBounds>;
    using quotient_type_tripoint = typename qrp::quotient_type_tripoint;
    using remainder_type_tripoint = typename qrp::remainder_type_tripoint;
    quotient_remainder_point<Origin, ResultScale, SourceScale, InBounds> point_result =
        project_remain<ResultScale>( src.xy() );
    return { point_result.quotient, point_result.remainder,
             quotient_type_tripoint::make_unchecked( point_result.quotient, src.z() ),
             remainder_type_tripoint::make_unchecked( point_result.remainder, src.z() ) };
}

template<typename PointL, typename PointR, origin CoarseOrigin, scale CoarseScale,
         origin FineOrigin, scale FineScale>
inline auto project_combine(
    const coord_point_ob<PointL, CoarseOrigin, CoarseScale> &coarse,
    const coord_point_ob<PointR, FineOrigin, FineScale> &fine )
{
    static_assert( origin_from_scale( CoarseScale ) == FineOrigin,
                   "given point types are not compatible for combination" );
    static_assert( PointL::dimension != 3 || PointR::dimension != 3,
                   "two tripoints should not be combined; it's unclear how to handle z" );
    using PointResult = decltype( PointL() + PointR() );
    const coord_point_ob<PointL, CoarseOrigin, FineScale> refined_coarse =
        project_to<FineScale>( coarse );
    return coord_point < PointResult, CoarseOrigin, FineScale >::make_unchecked(
               refined_coarse.raw() + fine.raw() );
}

template<typename PointL, typename PointR, origin CoarseOrigin, scale CoarseScale,
         origin FineOrigin, scale FineScale>
inline auto project_combine(
    const coord_point_ib<PointL, CoarseOrigin, CoarseScale> &coarse,
    const coord_point_ib<PointR, FineOrigin, FineScale> &fine )
{
    using PointResult = decltype( PointL() + PointR() );
    return coord_point_ib<PointResult, CoarseOrigin, FineScale>::make_unchecked( project_combine(
                coarse.as_ob(), fine.as_ob() ).raw() );
}

template<scale FineScale, origin Origin, scale CoarseScale>
inline auto project_bounds( const coord_point_ob<point, Origin, CoarseScale> &coarse )
{
    constexpr point one( 1, 1 ); // NOLINT(cata-use-named-point-constants)
    return half_open_rectangle<coord_point_ob<point, Origin, FineScale>>(
               project_to<FineScale>( coarse ), project_to<FineScale>( coarse + one ) );
}

template<scale FineScale, origin Origin, scale CoarseScale>
inline auto project_bounds( const coord_point_ob<tripoint, Origin, CoarseScale> &coarse )
{
    constexpr point one( 1, 1 ); // NOLINT(cata-use-named-point-constants)
    return half_open_cuboid<coord_point_ob<tripoint, Origin, FineScale>>(
               project_to<FineScale>( coarse ), project_to<FineScale>( coarse + one ) );
}

} // namespace coords

template<typename Point, coords::origin Origin, coords::scale Scale>
// NOLINTNEXTLINE(cert-dcl58-cpp)
struct std::hash<coords::coord_point_ob<Point, Origin, Scale>> {
    std::size_t operator()( const coords::coord_point_ob<Point, Origin, Scale> &p ) const {
        const hash<Point> h{};
        return h( p.raw() );
    }
};

using coords::project_to;
using coords::project_remain;
using coords::project_combine;
using coords::project_bounds;

#endif // CATA_SRC_COORDINATES_HDR_PROJECTION_H
