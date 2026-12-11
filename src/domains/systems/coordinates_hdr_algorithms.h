#pragma once
#ifndef CATA_SRC_COORDINATES_HDR_ALGORITHMS_H
#define CATA_SRC_COORDINATES_HDR_ALGORITHMS_H

// Rebase relative coordinates to the base you know they're actually relative to.
point_rel_ms rebase_rel( point_sm_ms );
point_rel_ms rebase_rel( point_omt_ms p );
point_rel_ms rebase_rel( point_bub_ms p );
point_rel_sm rebase_rel( point_bub_sm p );
point_sm_ms rebase_sm( point_rel_ms p );
point_omt_ms rebase_omt( point_rel_ms p );
point_bub_ms rebase_bub( point_rel_ms p );
point_bub_sm rebase_bub( point_rel_sm p );

tripoint_rel_ms rebase_rel( tripoint_sm_ms p );
tripoint_rel_ms rebase_rel( tripoint_omt_ms p );
tripoint_rel_ms rebase_rel( tripoint_bub_ms p );
tripoint_rel_sm rebase_rel( tripoint_bub_sm p );
tripoint_sm_ms rebase_sm( tripoint_rel_ms p );
tripoint_omt_ms rebase_omt( tripoint_rel_ms p );
tripoint_bub_ms rebase_bub( tripoint_rel_ms p );
tripoint_bub_sm rebase_bub( tripoint_rel_sm p );

// 'Glue' rebase operations for when a tinymap is using the underlying map operation and when a tinymap
// has to be cast to a map to access common functionality. Note that this doesn't actually change anything
// as the reference remains the same location regardless, and the map operation still knows how large the map is.
point_bub_ms rebase_bub( point_omt_ms p );
tripoint_bub_ms rebase_bub( tripoint_omt_ms p );
tripoint_omt_ms rebase_omt( tripoint_bub_ms p );

template<typename Point, coords::origin Origin, coords::scale Scale>
inline int square_dist( const coords::coord_point_ob<Point, Origin, Scale> &loc1,
                        const coords::coord_point_ob<Point, Origin, Scale> &loc2 )
{
    return square_dist( loc1.raw(), loc2.raw() );
}

template<typename Point, coords::origin Origin, coords::scale Scale>
inline int trig_dist( const coords::coord_point_ob<Point, Origin, Scale> &loc1,
                      const coords::coord_point_ob<Point, Origin, Scale> &loc2 )
{
    return trig_dist( loc1.raw(), loc2.raw() );
}

template<typename Point, coords::origin Origin, coords::scale Scale>
inline int rl_dist( const coords::coord_point_ob<Point, Origin, Scale> &loc1,
                    const coords::coord_point_ob<Point, Origin, Scale> &loc2 )
{
    return rl_dist( loc1.raw(), loc2.raw() );
}

template<typename Point, coords::origin Origin, coords::scale Scale>
inline int rl_dist_exact( const coords::coord_point_ob<Point, Origin, Scale> &loc1,
                          const coords::coord_point_ob<Point, Origin, Scale> &loc2 )
{
    return rl_dist_exact( loc1.raw(), loc2.raw() );
}

template<typename Point, coords::origin Origin, coords::scale Scale>
inline int manhattan_dist( const coords::coord_point_ob<Point, Origin, Scale> &loc1,
                           const coords::coord_point_ob<Point, Origin, Scale> &loc2 )
{
    return manhattan_dist( loc1.raw(), loc2.raw() );
}

template<typename Point, coords::origin Origin, coords::scale Scale>
inline int octile_dist( const coords::coord_point_ob<Point, Origin, Scale> &loc1,
                        const coords::coord_point_ob<Point, Origin, Scale> &loc2, int multiplier = 1 )
{
    return octile_dist( loc1.raw(), loc2.raw(), multiplier );
}

template<typename Point, coords::origin Origin, coords::scale Scale>
direction direction_from( const coords::coord_point_ob<Point, Origin, Scale> &loc1,
                          const coords::coord_point_ob<Point, Origin, Scale> &loc2 )
{
    return direction_from( loc1.raw(), loc2.raw() );
}

// line from loc1 to loc2, including loc2 but not loc1
template<typename Point, coords::origin Origin, coords::scale Scale, std::enable_if_t<std::is_same_v<Point, point>, int> = 0>
std::vector < coords::coord_point < Point, Origin, Scale >>
        line_to( const coords::coord_point_ob<Point, Origin, Scale> &loc1,
                 const coords::coord_point_ob<Point, Origin, Scale> &loc2,
                 const int t = 0 )
{
    std::vector<Point> raw_result = line_to( loc1.raw(), loc2.raw(), t );
    std::vector < coords::coord_point < Point, Origin, Scale >> result;
    std::transform( raw_result.begin(), raw_result.end(), std::back_inserter( result ),
    []( const Point & p ) {
        return coords::coord_point < Point, Origin, Scale >::make_unchecked( p );
    } );
    return result;
}

// line from loc1 to loc2, including loc2 but not loc1
template<typename Point, coords::origin Origin, coords::scale Scale, std::enable_if_t<std::is_same_v<Point, point>, int> = 0>
std::vector < coords::coord_point_ib < Point, Origin, Scale >>
        line_to( const coords::coord_point_ib<Point, Origin, Scale> &loc1,
                 const coords::coord_point_ib<Point, Origin, Scale> &loc2,
                 const int t = 0 )
{
    std::vector<Point> raw_result = line_to( loc1.raw(), loc2.raw(), t );
    std::vector < coords::coord_point_ib < Point, Origin, Scale >> result;
    std::transform( raw_result.begin(), raw_result.end(), std::back_inserter( result ),
    []( const Point & p ) {
        return coords::coord_point_ib < Point, Origin, Scale >::make_unchecked( p );
    } );
    return result;
}

// line from loc1 to loc2, including loc2 but not loc1
template<typename Tripoint, coords::origin Origin, coords::scale Scale,
         std::enable_if_t<std::is_same_v<Tripoint, tripoint>, int> = 0>
std::vector < coords::coord_point < Tripoint, Origin, Scale >>
        line_to( const coords::coord_point_ob<Tripoint, Origin, Scale> &loc1,
                 const coords::coord_point_ob<Tripoint, Origin, Scale> &loc2,
                 const int t = 0, const int t2 = 0 )
{
    std::vector<Tripoint> raw_result = line_to( loc1.raw(), loc2.raw(), t, t2 );
    std::vector < coords::coord_point < Tripoint, Origin, Scale>> result;
    std::transform( raw_result.begin(), raw_result.end(), std::back_inserter( result ),
    []( const Tripoint & p ) {
        return coords::coord_point < Tripoint, Origin, Scale >::make_unchecked( p );
    } );
    return result;
}

// line from loc1 to loc2, including loc2 but not loc1
template<typename Tripoint, coords::origin Origin, coords::scale Scale,
         std::enable_if_t<std::is_same_v<Tripoint, tripoint>, int> = 0>
std::vector < coords::coord_point_ib < Tripoint, Origin, Scale>>
        line_to( const coords::coord_point_ib<Tripoint, Origin, Scale> &loc1,
                 const coords::coord_point_ib<Tripoint, Origin, Scale> &loc2,
                 const int t = 0, const int t2 = 0 )
{
    std::vector<Tripoint> raw_result = line_to( loc1.raw(), loc2.raw(), t, t2 );
    std::vector < coords::coord_point_ib < Tripoint, Origin, Scale >> result;
    std::transform( raw_result.begin(), raw_result.end(), std::back_inserter( result ),
    []( const Tripoint & p ) {
        return coords::coord_point_ib < Tripoint, Origin, Scale >::make_unchecked( p );
    } );
    return result;
}

// Returns the coordinates adjacent to loc1 that are closer to loc2 than loc1 is.
// Out-of-bounds version.
template<typename Tripoint, coords::origin Origin, coords::scale Scale,
         std::enable_if_t<std::is_same_v<Tripoint, tripoint>, int> = 0>
std::vector < coords::coord_point < Tripoint, Origin, Scale >>
        squares_closer_to( const coords::coord_point_ob<Tripoint, Origin, Scale> &loc1,
                           const coords::coord_point_ob<Tripoint, Origin, Scale> &loc2 )
{
    std::vector<Tripoint> raw_result = squares_closer_to( loc1.raw(), loc2.raw() );
    std::vector < coords::coord_point < Tripoint, Origin, Scale>> result;
    std::transform( raw_result.begin(), raw_result.end(), std::back_inserter( result ),
    []( const Tripoint & p ) {
        return coords::coord_point < Tripoint, Origin, Scale >::make_unchecked( p );
    } );
    return result;
}

// Returns the coordinates adjacent to loc1 that are closer to loc2 than loc1 is.
// Out-of-bounds version.
template<typename Tripoint, coords::origin Origin, coords::scale Scale,
         std::enable_if_t<std::is_same_v<Tripoint, tripoint>, int> = 0>
std::vector < coords::coord_point_ib < Tripoint, Origin, Scale>>
        squares_closer_to( const coords::coord_point_ib<Tripoint, Origin, Scale> &loc1,
                           const coords::coord_point_ib<Tripoint, Origin, Scale> &loc2 )
{
    std::vector<Tripoint> raw_result = squares_closer_to( loc1.raw(), loc2.raw() );
    std::vector < coords::coord_point_ib < Tripoint, Origin, Scale >> result;
    std::transform( raw_result.begin(), raw_result.end(), std::back_inserter( result ),
    []( const Tripoint & p ) {
        return coords::coord_point_ib < Tripoint, Origin, Scale >::make_unchecked( p );
    } );
    return result;
}

template<typename Point, coords::origin Origin, coords::scale Scale>
coords::coord_point < Point, Origin, Scale >
midpoint( const coords::coord_point_ob<Point, Origin, Scale> &loc1,
          const coords::coord_point_ob<Point, Origin, Scale> &loc2 )
{
    return coords::coord_point < Point, Origin, Scale >::make_unchecked( (
                loc1.raw() + loc2.raw() ) / 2 );
}

template<typename Point, coords::origin Origin, coords::scale Scale>
coords::coord_point_ib < Point, Origin, Scale >
midpoint( const coords::coord_point_ib<Point, Origin, Scale> &loc1,
          const coords::coord_point_ib<Point, Origin, Scale> &loc2 )
{
    return coords::coord_point_ib < Point, Origin, Scale >::make_unchecked( (
                loc1.raw() + loc2.raw() ) / 2 );
}

template<typename Point>
Point midpoint( const inclusive_rectangle<Point> &box )
{
    constexpr point one( 1, 1 ); // NOLINT(cata-use-named-point-constants)
    return midpoint( box.p_min, box.p_max + one );
}

template<typename Point>
Point midpoint( const half_open_rectangle<Point> &box )
{
    return midpoint( box.p_min, box.p_max );
}

template<typename Tripoint>
Tripoint midpoint( const inclusive_cuboid<Tripoint> &box )
{
    constexpr tripoint one( 1, 1, 1 );
    return midpoint( box.p_min, box.p_max + one );
}

template<typename Tripoint>
Tripoint midpoint( const half_open_cuboid<Tripoint> &box )
{
    return midpoint( box.p_min, box.p_max );
}

template<typename Point, coords::origin Origin, coords::scale Scale>
coords::coord_point<Point, Origin, Scale>
midpoint_round_to_nearest( std::vector<coords::coord_point_ob<Point, Origin, Scale>> &locs )
{
    tripoint mid;
    for( const auto &loc : locs ) {
        mid += loc.raw();
    }

    float num = locs.size();
    mid.x = std::round( mid.x / num );
    mid.y = std::round( mid.y / num );
    mid.z = std::round( mid.z / num );

    return coords::coord_point_ib < Point, Origin, Scale >::make_unchecked( mid );
}

template<typename Point, coords::origin Origin, coords::scale Scale>
std::vector<coords::coord_point_ob<Point, Origin, Scale>>
        closest_points_first( const coords::coord_point_ob<Point, Origin, Scale> &loc,
                              int min_dist, int max_dist )
{
    std::vector<Point> raw_result = closest_points_first( loc.raw(), min_dist, max_dist );
    std::vector<coords::coord_point_ob<Point, Origin, Scale>> result;
    result.reserve( raw_result.size() );
    std::transform( raw_result.begin(), raw_result.end(), std::back_inserter( result ),
    []( const Point & p ) {
        return coords::coord_point_ob<Point, Origin, Scale>( p );
    } );
    return result;
}
template<typename Point, coords::origin Origin, coords::scale Scale>
std::vector<coords::coord_point_ob<Point, Origin, Scale>>
        closest_points_first( const coords::coord_point_ob<Point, Origin, Scale> &loc,
                              int max_dist )
{
    return closest_points_first( loc, 0, max_dist );
}

template<typename Point, coords::origin Origin, coords::scale Scale>
std::vector<coords::coord_point_ib<Point, Origin, Scale>>
        closest_points_first( const coords::coord_point_ib<Point, Origin, Scale> &loc,
                              int max_dist )
{
    return closest_points_first( loc, 0, max_dist );
}

// construct a maximum point using the maximum value of every dimension from a set of points
template<typename Point, coords::origin Origin, coords::scale Scale>
coords::coord_point_ob<Point, Origin, Scale> construct_max( const
        std::vector< coords::coord_point_ob<Point, Origin, Scale>> &locs )
{
    if( locs.empty() ) {
        return coords::coord_point_ob<Point, Origin, Scale>();
    }
    coords::coord_point_ob<Point, Origin, Scale> constructed_max( locs.begin()->x(), locs.begin()->y(),
            locs.begin()->z() );
    for( const coords::coord_point_ob<Point, Origin, Scale> &p : locs ) {
        if( p.x() > constructed_max.x() ) {
            constructed_max.x() = p.x();
        }
        if( p.y() > constructed_max.y() ) {
            constructed_max.y() = p.y();
        }
        if( p.z() > constructed_max.z() ) {
            constructed_max.z() = p.z();
        }
    }
    return constructed_max;
}

// construct a minimum point using the minimum value of every dimension from a set of points
template<typename Point, coords::origin Origin, coords::scale Scale>
coords::coord_point_ob<Point, Origin, Scale> construct_min( const
        std::vector< coords::coord_point_ob<Point, Origin, Scale>> &locs )
{
    if( locs.empty() ) {
        return coords::coord_point_ob<Point, Origin, Scale>();
    }
    coords::coord_point_ob<Point, Origin, Scale> constructed_min( locs.begin()->x(), locs.begin()->y(),
            locs.begin()->z() );
    for( const coords::coord_point_ob<Point, Origin, Scale> &p : locs ) {
        if( p.x() < constructed_min.x() ) {
            constructed_min.x() = p.x();
        }
        if( p.y() < constructed_min.y() ) {
            constructed_min.y() = p.y();
        }
        if( p.z() < constructed_min.z() ) {
            constructed_min.z() = p.z();
        }
    }
    return constructed_min;
}

/* find appropriate subdivided coordinates for absolute tile coordinate.
 * This is less obvious than one might think, for negative coordinates, so this
 * was created to give a definitive answer.
 *
 * 'absolute' is defined as the -actual- submap x,y * SEEX + position in submap, and
 * can be obtained from map.getabs(x, y);
 *   usage:
 *    real_coords rc( g->m.getabs(g->u.posx(), g->u.posy() ) );
 */
struct real_coords {
    static const int tiles_in_sub = SEEX;
    static const int tiles_in_sub_n = tiles_in_sub - 1;
    static const int subs_in_om = OMAPX * 2;
    static const int subs_in_om_n = subs_in_om - 1;

    point abs_pos;     // 1 per tile, starting from tile 0,0 of submap 0,0 of overmap 0,0
    point abs_sub;     // submap: 12 tiles.
    point abs_om;      // overmap: 360 submaps.

    point sub_pos;     // coordinate (0-11) in submap / abs_pos constrained to % 12.

    point om_pos;      // overmap tile: 2x2 submaps.
    point om_sub;      // submap (0-359) in overmap / abs_sub constrained to % 360. equivalent to g->levx

    real_coords() = default;

    explicit real_coords( const point &ap ) {
        fromabs( ap );
    }

    void fromabs( const point &abs );

    // specifically for the subjective position returned by overmap::draw
    void fromomap( const point &rel_om, const point &rel_om_pos );

    point_abs_omt abs_omt() const {
        return project_to<coords::omt>( point_abs_sm( abs_sub ) );
    }

    // helper functions to return abs_pos of submap/overmap tile/overmap's start

    point begin_sub() const {
        return point( abs_sub.x * tiles_in_sub, abs_sub.y * tiles_in_sub );
    }
    point begin_om_pos() const {
        return point( ( abs_om.x * subs_in_om * tiles_in_sub ) + ( om_pos.x * 2 * tiles_in_sub ),
                      ( abs_om.y * subs_in_om * tiles_in_sub ) + ( om_pos.y * 2 * tiles_in_sub ) );
    }
    point begin_om() const {
        return point( abs_om.x * subs_in_om * tiles_in_sub, abs_om.y * subs_in_om * tiles_in_sub );
    }
};

#endif // CATA_SRC_COORDINATES_HDR_ALGORITHMS_H
