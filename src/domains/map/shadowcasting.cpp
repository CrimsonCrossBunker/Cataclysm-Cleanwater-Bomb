#include "domains/map/shadowcasting.h"

#include <chrono>
#include <cstdint>
#include <cstdlib>
#include <iterator>

#include "domains/systems/coordinates.h"
#include "domains/map/cuboid_rectangle.h"
#include "domains/combat/fragment_cloud.h" // IWYU pragma: keep
#include "domains/map/line.h"
#include "domains/systems/list.h"
#include "domains/systems/profiling.h"
#include "domains/systems/vision_preparation.h"

// historically 8 bits is enough for rise and run, as a shadowcasting radius of 60
// readily fits within that space. larger shadowcasting volumes may require larger
// storage units; a radius of 120 definitely will not fit.
namespace
{
struct slope {
    slope( int_least8_t rise, int_least8_t run ) {
        // Ensure run is always positive for the inequality operators
        this->run = std::abs( run );
        if( run < 0 ) {
            this->rise = -rise;
        } else {
            this->rise = rise;
        }
    }

    // see above for commentary on types.
    int_least8_t rise;
    int_least8_t run;
};

bool operator<( const slope &lhs, const slope &rhs )
{
    // a/b < c/d <=> a*d < c*b if b and d have the same sign.
    return lhs.rise * rhs.run < rhs.rise * lhs.run;
}
bool operator>( const slope &lhs, const slope &rhs )
{
    return rhs < lhs;
}
bool operator==( const slope &lhs, const slope &rhs )
{
    // a/b == c/d <=> a*d == c*b
    return lhs.rise * rhs.run == rhs.rise * lhs.run;
}

template<typename T>
struct span {
    span( const slope &s_major, const slope &e_major,
          const slope &s_minor, const slope &e_minor,
          const T &value, bool skip_first_row = false, bool skip_first_column = false ) :
        start_major( s_major ), end_major( e_major ), start_minor( s_minor ), end_minor( e_minor ),
        cumulative_value( value ), skip_first_row( skip_first_row ),
        skip_first_column( skip_first_column ) {}
    slope start_major;
    slope end_major;
    slope start_minor;
    slope end_minor;
    T cumulative_value;
    bool skip_first_row;
    bool skip_first_column;
};

inline int slope_min_index( const slope &s, const int distance ) noexcept
{
    if( s.rise <= 0 ) {
        return 0;
    }
    const int rhs_min = static_cast<int>( s.rise ) * ( 2 * distance - 1 ) - static_cast<int>( s.run );
    if( rhs_min <= 0 ) {
        return 0;
    }
    const int denom = 2 * static_cast<int>( s.run );
    const int k = ( rhs_min + denom - 1 ) / denom;
    return k > 1 ? k - 1 : 0;
}

template<typename T, T( *calc )( const T &, const T &, const int & )>
struct span_calc_cache {
    std::uint64_t mask = 0;
    int base_dist = 0;
    std::array<T, 64> vals;

    explicit span_calc_cache( const int base ) noexcept : base_dist( base ) {}

    T get( const T &numerator, const T &cumulative, const int dist ) {
        const int rel = dist - base_dist;
        if( static_cast<unsigned>( rel ) < 64U ) {
            const std::uint64_t bit = std::uint64_t{ 1 } << rel;
            if( ( mask & bit ) == 0 ) {
                vals[rel] = calc( numerator, cumulative, dist );
                mask |= bit;
            }
            return vals[rel];
        }
        return calc( numerator, cumulative, dist );
    }
};
} // namespace

/**
 * Handle splitting the current span in cast_horizontal_zlight_segment and
 * cast_vertical_zlight_segment to avoid as much code duplication as possible
 */
template<typename T, bool( *is_transparent )( const T &, const T & ), T( *accumulate )( const T &, const T &, const int & )>
static void split_span( cata::list<span<T>> &spans,
                        typename cata::list<span<T>>::iterator &this_span,
                        T &current_transparency, const T &new_transparency, const T &last_intensity,
                        const int distance, slope &new_start_minor,
                        const slope &trailing_edge_major, const slope &leading_edge_major,
                        const slope &trailing_edge_minor, const slope &leading_edge_minor )
{
    const T next_cumulative_transparency = accumulate( this_span->cumulative_value,
                                           current_transparency, distance );
    // We split the span into up to 4 sub-blocks (sub-frustums actually,
    // this is the view from the origin looking out):
    // +-------+ <- end major
    // |   D   |
    // +---+---+ <- leading edge major
    // | B | C |
    // +---+---+ <- trailing edge major
    // |   A   |
    // +-------+ <- start major
    // ^       ^
    // |       end minor
    // start minor
    // A is previously processed row(s). This might be empty.
    // B is already-processed tiles from current row. This must exist.
    // C is remainder of current row. This must exist.
    // D is not yet processed row(s). Might be empty.
    // A, B and D have the previous transparency, C has the new transparency,
    //   which might be opaque.
    // One we processed fully in 2D and only need to extend in last D
    // Only emit a new span horizontally if previous span was not opaque.
    // If end_minor is <= trailing_edge_minor, A, B, C remain one span and
    //  D becomes a new span if present.
    // If this is the first row processed in the current span, there is no A span.
    // If this is the last row processed, there is no D span.
    // If check returns false, A and B are opaque and have no spans.
    if( is_transparent( current_transparency, last_intensity ) ) {
        // Emit the A span if present, placing it before the current span in the list
        // If the parent span is to skip the first column, inherit it.
        if( trailing_edge_major > this_span->start_major ) {
            spans.emplace( this_span,
                           this_span->start_major, trailing_edge_major,
                           this_span->start_minor, this_span->end_minor,
                           next_cumulative_transparency, false, this_span->skip_first_column );
        }

        // Emit the B span if present, placing it before the current span in the list
        // If the parent span is to skip the first column, inherit it.
        if( trailing_edge_minor > this_span->start_minor ) {
            spans.emplace( this_span,
                           std::max( this_span->start_major, trailing_edge_major ),
                           std::min( this_span->end_major, leading_edge_major ),
                           this_span->start_minor, trailing_edge_minor,
                           next_cumulative_transparency, false, this_span->skip_first_column );
        }

        // Overwrite new_start_minor since previous tile is transparent.
        new_start_minor = trailing_edge_minor;
    }

    // Emit the D span if present, placing it after the current span in the list
    // If the parent span is to skip the first column, inherit it.
    if( leading_edge_major < this_span->end_major ) {
        // Pass true to the span constructor to set skip_first_row to true
        // This prevents the same row we are currently checking being checked by the
        // new D span
        spans.emplace( std::next( this_span ),
                       leading_edge_major, this_span->end_major,
                       this_span->start_minor, this_span->end_minor,
                       this_span->cumulative_value, true, this_span->skip_first_column );
    }
    // If the split is due to two transparent squares with different transparency, set skip_first_column to true
    // This prevents the last column of B span being checked by the new C span
    if( is_transparent( current_transparency, last_intensity ) &&
        is_transparent( new_transparency, last_intensity ) ) {
        this_span->skip_first_column = true;
    } else {
        this_span->skip_first_column = false;

    }

    // Truncate this_span to the current block.
    this_span->start_major = std::max( this_span->start_major, trailing_edge_major );
    this_span->end_major = std::min( this_span->end_major, leading_edge_major );

    // The new span starts at the leading edge of the previous square if it is opaque,
    // and at the trailing edge of the current square if it is transparent.
    this_span->start_minor = new_start_minor;

    new_start_minor = leading_edge_minor;
    current_transparency = new_transparency;
}

namespace
{

template<typename T,
         T( *calc )( const T &, const T &, const int & ),
         bool( *is_transparent )( const T &, const T & ),
         T( *accumulate )( const T &, const T &, const int & )>
void process_zlight_tile(
    const array_of_grids_of<T> &output_caches,
    const array_of_grids_of<const T> &input_arrays,
    const array_of_grids_of<const bool> &floor_caches,
    const array_of_grids_of<T> *floor_blocked_caches,
    const tripoint_bub_ms &offset, const int offset_distance,
    const T numerator, const bool use_trig_distance,
    const tripoint_bub_ms &current, const tripoint_rel_ms &delta,
    const int dy2_dz2, const int z_index, const int distance,
    span_calc_cache<T, calc> &calc_cache,
    cata::list<span<T>> &spans, typename cata::list<span<T>>::iterator &this_span,
    bool &started_block, bool &started_span,
    T &current_transparency, T &last_intensity, slope &new_start_minor,
    const slope &trailing_edge_major, const slope &leading_edge_major,
    const slope &trailing_edge_minor, const slope &leading_edge_minor,
    std::uint32_t *touched_out_z_mask, std::uint32_t *touched_blocked_z_mask )
{
    T new_transparency = ( *input_arrays[z_index] )[current.x()][current.y()];

    // If we're looking at a tile with floor or roof from the floor/roof side,
    // that tile is actually invisible to us.
    // TODO: Revisit this logic and differentiate between "can see bottom of tile"
    // and "can see majority of tile".
    bool floor_block = false;
    if( current.z() < offset.z() ) {
        if( ( *floor_caches[z_index + 1] )[current.x()][current.y()] ) {
            floor_block = true;
            new_transparency = LIGHT_TRANSPARENCY_SOLID;
        }
    } else if( current.z() > offset.z() ) {
        if( ( *floor_caches[z_index] )[current.x()][current.y()] ) {
            floor_block = true;
            new_transparency = LIGHT_TRANSPARENCY_SOLID;
        }
    }

    if( !started_block ) {
        started_block = true;
        current_transparency = new_transparency;
    }

    const int dist = ( use_trig_distance ?
                       static_cast<int>( static_cast<float>( std::sqrt(
                               static_cast<double>( delta.x() * delta.x() + dy2_dz2 ) ) ) ) :
                       distance ) + offset_distance;
    last_intensity = calc_cache.get( numerator, this_span->cumulative_value, dist );

    if( floor_block ) {
        if( floor_blocked_caches != nullptr ) {
            cata::mdarray<T, point_bub_ms> &walls = *( *floor_blocked_caches )[z_index];
            walls[current.x()][current.y()] =
                std::max( walls[current.x()][current.y()], last_intensity );
            if constexpr( std::is_floating_point_v<T> ) {
                if( touched_blocked_z_mask != nullptr && last_intensity > T{ 0 } ) {
                    *touched_blocked_z_mask |= ( std::uint32_t{ 1 } << z_index );
                }
            }
        }
    } else {
        ( *output_caches[z_index] )[current.x()][current.y()] =
            std::max( ( *output_caches[z_index] )[current.x()][current.y()], last_intensity );
        if constexpr( std::is_floating_point_v<T> ) {
            if( touched_out_z_mask != nullptr && last_intensity > T{ 0 } ) {
                *touched_out_z_mask |= ( std::uint32_t{ 1 } << z_index );
            }
        }
    }

    if( !started_span ) {
        // Need to reset minor slope, because we're starting a new line
        new_start_minor = leading_edge_minor;
        started_span = true;
    }

    if( new_transparency == current_transparency ) {
        // All in order, no need to split the span.
        new_start_minor = leading_edge_minor;
        return;
    }

    // Handle splitting the span into up to 4 separate spans
    split_span<T, is_transparent, accumulate>( spans, this_span, current_transparency,
            new_transparency, last_intensity,
            distance, new_start_minor,
            trailing_edge_major, leading_edge_major,
            trailing_edge_minor, leading_edge_minor );
}

template<typename T,
         bool( *is_transparent )( const T &, const T & ),
         T( *accumulate )( const T &, const T &, const int & )>
void advance_zlight_span(
    cata::list<span<T>> &spans, typename cata::list<span<T>>::iterator &this_span,
    bool started_block, const T &current_transparency, const T &last_intensity, int distance )
{
    if( // If we didn't scan at least 1 z-level, don't iterate further
        // Otherwise we may "phase" through tiles without checking them or waste time
        // checking spans that are out of bounds.
        !started_block ||
        // If we reach the end of the span with terrain being opaque, we don't iterate
        // further.
        // This means that any encountered transparent tiles from the current span have been
        // split off into new spans
        !is_transparent( current_transparency, last_intensity )
    ) {
        this_span = spans.erase( this_span );
    } else {
        // Cumulative average of the values encountered.
        this_span->cumulative_value = accumulate( this_span->cumulative_value,
                                      current_transparency, distance );
        ++this_span;
    }
}

} // namespace

template<int xx_transform, int xy_transform, int yx_transform, int yy_transform, typename T,
         T( *calc )( const T &, const T &, const int & ),
         bool( *is_transparent )( const T &, const T & ),
         T( *accumulate )( const T &, const T &, const int & )>
static void cast_horizontal_zlight_row(
    const half_open_rectangle<point_bub_ms> &bounds,
    const array_of_grids_of<T> &output_caches,
    const array_of_grids_of<const T> &input_arrays,
    const array_of_grids_of<const bool> &floor_caches,
    const array_of_grids_of<T> *floor_blocked_caches,
    const tripoint_bub_ms &offset, const int offset_distance,
    const T numerator, const bool use_trig_distance,
    const int distance, const int dy2_dz2, const int z_index,
    span_calc_cache<T, calc> &calc_cache,
    const slope &trailing_edge_major, const slope &leading_edge_major,
    cata::list<span<T>> &spans, typename cata::list<span<T>>::iterator &this_span,
    tripoint_bub_ms &current, tripoint_rel_ms &delta,
    bool &started_block, T &current_transparency, T &last_intensity, slope &new_start_minor,
    std::uint32_t *touched_out_z_mask, std::uint32_t *touched_blocked_z_mask )
{
    bool started_span = false;
    bool fixed_inbounds = true;
    int dx_end = distance;
    if constexpr( xx_transform == 0 ) {
        const int fixed_x = offset.x() + delta.y() * xy_transform;
        fixed_inbounds = fixed_x >= 0 && fixed_x < MAPSIZE_X;
        if( fixed_inbounds ) {
            const int y_avail = yx_transform > 0 ? ( MAPSIZE_Y - 1 - offset.y() ) : offset.y();
            dx_end = std::min( dx_end, y_avail );
        }
    } else {
        const int fixed_y = offset.y() + delta.y() * yy_transform;
        fixed_inbounds = fixed_y >= 0 && fixed_y < MAPSIZE_Y;
        if( fixed_inbounds ) {
            const int x_avail = xx_transform > 0 ? ( MAPSIZE_X - 1 - offset.x() ) : offset.x();
            dx_end = std::min( dx_end, x_avail );
        }
    }
    if( fixed_inbounds ) {
        const int dx_start = slope_min_index( this_span->start_minor, distance );
        for( delta.x() = dx_start; delta.x() <= dx_end; delta.x()++ ) {
            current.x() = offset.x() + delta.x() * xx_transform + delta.y() * xy_transform;
            current.y() = offset.y() + delta.x() * yx_transform + delta.y() * yy_transform;
            const slope trailing_edge_minor( delta.x() * 2 - 1, delta.y() * 2 + 1 );
            const slope leading_edge_minor( delta.x() * 2 + 1, delta.y() * 2 - 1 );

            if( !bounds.contains( current.xy() ) ) {
                continue;
            }
            if( this_span->start_minor > leading_edge_minor ) {
                continue;
            }
            if( this_span->skip_first_row && this_span->start_major == leading_edge_major ) {
                continue;
            }
            if( this_span->skip_first_column && this_span->start_minor == leading_edge_minor ) {
                continue;
            }
            if( this_span->end_minor < trailing_edge_minor ) {
                break;
            }

            process_zlight_tile<T, calc, is_transparent, accumulate>(
                output_caches, input_arrays, floor_caches, floor_blocked_caches,
                offset, offset_distance, numerator, use_trig_distance, current, delta,
                dy2_dz2, z_index, distance, calc_cache, spans, this_span, started_block, started_span,
                current_transparency, last_intensity, new_start_minor,
                trailing_edge_major, leading_edge_major,
                trailing_edge_minor, leading_edge_minor,
                touched_out_z_mask, touched_blocked_z_mask );
        }
    }

    if( !is_transparent( current_transparency, last_intensity ) ) {
        this_span->start_major = leading_edge_major;
    }
}

template<int xx_transform, int xy_transform, int yx_transform, int yy_transform, int z_transform, typename T,
         T( *calc )( const T &, const T &, const int & ),
         bool( *is_transparent )( const T &, const T & ),
         T( *accumulate )( const T &, const T &, const int & )>
static void cast_horizontal_zlight_segment(
    const array_of_grids_of<T> &output_caches,
    const array_of_grids_of<const T> &input_arrays,
    const array_of_grids_of<const bool> &floor_caches,
    const tripoint_bub_ms &offset, const int offset_distance,
    const T numerator, const bool use_trig_distance,
    const array_of_grids_of<T> *floor_blocked_caches,
    std::uint32_t *touched_out_z_mask, std::uint32_t *touched_blocked_z_mask )
{
    const int radius = MAX_VIEW_DISTANCE - offset_distance;

    constexpr int min_z = -OVERMAP_DEPTH;
    constexpr int max_z = OVERMAP_HEIGHT;
    const int z_avail = z_transform > 0 ? ( max_z - offset.z() ) : ( offset.z() - min_z );
    const half_open_rectangle<point_bub_ms> bounds( point_bub_ms::zero, point_bub_ms( MAPSIZE_X,
            MAPSIZE_Y ) );

    slope new_start_minor( 1, 1 );

    T last_intensity( 0.0 );
    tripoint_rel_ms delta;
    tripoint_bub_ms current;

    cata::list<span<T>> spans = { {
            slope( 0, 1 ), slope( 1, 1 ),
            slope( 0, 1 ), slope( 1, 1 ),
            T( LIGHT_TRANSPARENCY_OPEN_AIR )
        }
    };
    for( int distance = 1; distance <= radius && !spans.empty(); distance++ ) {
        delta.y() = distance;
        const int dy2 = distance * distance;
        const int dz_max = std::min( distance, z_avail );
        T current_transparency( 0.0f );

        for( auto this_span = spans.begin(); this_span != spans.end(); ) {
            bool started_block = false;
            span_calc_cache<T, calc> calc_cache( distance + offset_distance );
            const int dz_start = slope_min_index( this_span->start_major, distance );
            for( delta.z() = dz_start; delta.z() <= dz_max; delta.z()++ ) {
                const slope trailing_edge_major( delta.z() * 2 - 1, delta.y() * 2 + 1 );
                const slope leading_edge_major( delta.z() * 2 + 1, delta.y() * 2 - 1 );
                current.z() = offset.z() + delta.z() * z_transform;
                if( current.z() > max_z || current.z() < min_z ) {
                    continue;
                }
                if( this_span->start_major > leading_edge_major ) {
                    continue;
                }
                if( this_span->skip_first_row && this_span->start_major == leading_edge_major ) {
                    continue;
                }
                if( this_span->end_major < trailing_edge_major ) {
                    break;
                }

                const int z_index = current.z() + OVERMAP_DEPTH;
                const int dy2_dz2 = dy2 + delta.z() * delta.z();
                cast_horizontal_zlight_row<xx_transform, xy_transform, yx_transform, yy_transform,
                                           T, calc, is_transparent, accumulate>(
                                               bounds, output_caches, input_arrays, floor_caches, floor_blocked_caches,
                                               offset, offset_distance, numerator, use_trig_distance, distance, dy2_dz2, z_index,
                                               calc_cache, trailing_edge_major, leading_edge_major, spans, this_span, current, delta,
                                               started_block, current_transparency, last_intensity, new_start_minor,
                                               touched_out_z_mask, touched_blocked_z_mask );
            }

            advance_zlight_span<T, is_transparent, accumulate>(
                spans, this_span, started_block, current_transparency, last_intensity, distance );
        }
    }
}

template<int x_transform, int y_transform, int z_transform, typename T,
         T( *calc )( const T &, const T &, const int & ),
         bool( *is_transparent )( const T &, const T & ),
         T( *accumulate )( const T &, const T &, const int & )>
static void cast_vertical_zlight_segment(
    const array_of_grids_of<T> &output_caches,
    const array_of_grids_of<const T> &input_arrays,
    const array_of_grids_of<const bool> &floor_caches,
    const tripoint_bub_ms &offset, const int offset_distance,
    const T numerator, const bool use_trig_distance,
    const array_of_grids_of<T> *floor_blocked_caches,
    std::uint32_t *touched_out_z_mask, std::uint32_t *touched_blocked_z_mask )
{
    constexpr int min_z = -OVERMAP_DEPTH;
    constexpr int max_z = OVERMAP_HEIGHT;
    const int z_avail = z_transform > 0 ? ( max_z - offset.z() ) : ( offset.z() - min_z );
    const int radius = std::min( MAX_VIEW_DISTANCE - offset_distance, z_avail );
    if( radius <= 0 ) {
        return;
    }
    const int y_avail = y_transform > 0 ? ( MAPSIZE_Y - 1 - offset.y() ) : offset.y();
    const int x_avail = x_transform > 0 ? ( MAPSIZE_X - 1 - offset.x() ) : offset.x();

    slope new_start_minor( 1, 1 );

    T last_intensity( 0.0 );
    tripoint_rel_ms delta;
    tripoint_bub_ms current;

    // We start out with one span covering the entire horizontal and vertical space
    // we are interested in.  Then as changes in transparency are encountered, we truncate
    // that initial span and insert new spans before/after it in the list, removing any that
    // are no longer needed as we go.
    cata::list<span<T>> spans = { {
            slope( 0, 1 ), slope( 1, 1 ),
            slope( 0, 1 ), slope( 1, 1 ),
            T( LIGHT_TRANSPARENCY_OPEN_AIR )
        }
    };
    // At each "depth", a.k.a. distance from the origin, we iterate once over the list of spans,
    // possibly splitting them.
    for( int distance = 1; distance <= radius && !spans.empty(); distance++ ) {
        delta.z() = distance;
        current.z() = offset.z() + delta.z() * z_transform;
        const int z_index = current.z() + OVERMAP_DEPTH;
        const int dz2 = distance * distance;
        const int dy_max = std::min( distance, y_avail );
        const int dx_max = std::min( distance, x_avail );
        T current_transparency( 0.0f );

        for( auto this_span = spans.begin(); this_span != spans.end(); ) {
            bool started_block = false;
            span_calc_cache<T, calc> calc_cache( distance + offset_distance );
            const int dy_start = slope_min_index( this_span->start_major, distance );
            for( delta.y() = dy_start; delta.y() <= dy_max; delta.y()++ ) {
                // See comment above trailing_edge_major and leading_edge_major in above function.
                const slope trailing_edge_major( delta.y() * 2 - 1, delta.z() * 2 + 1 );
                const slope leading_edge_major( delta.y() * 2 + 1, delta.z() * 2 - 1 );
                current.y() = offset.y() + delta.y() * y_transform;
                if( current.y() < 0 || current.y() >= MAPSIZE_Y ) {
                    // Current tile is out of bounds, advance to the next tile.
                    continue;
                }
                if( this_span->start_major > leading_edge_major ) {
                    // Current span has a higher z-value,
                    // jump to next iteration to catch up.
                    continue;
                }
                if( this_span->skip_first_row && this_span->start_major == leading_edge_major ) {
                    // Prevents an infinite loop in some cases after splitting off the D span.
                    // We don't want to recheck the row that just caused the D span to be split off,
                    // since that can lead to an identical span being split off again, hence the
                    // infinite loop.
                    //
                    // This could also be accomplished by adding a small epsilon to the start_major
                    // of the D span but that causes artifacts.
                    continue;
                }
                if( this_span->end_major < trailing_edge_major ) {
                    // We've escaped the bounds of the current span we're considering,
                    // So continue to the next span.
                    break;
                }

                bool started_span = false;
                const int dy2_dz2 = dz2 + delta.y() * delta.y();
                const int dx_start = slope_min_index( this_span->start_minor, distance );
                for( delta.x() = dx_start; delta.x() <= dx_max; delta.x()++ ) {
                    current.x() = offset.x() + delta.x() * x_transform;
                    // See comment above trailing_edge_major and leading_edge_major in above function.
                    const slope trailing_edge_minor( delta.x() * 2 - 1, delta.z() * 2 + 1 );
                    const slope leading_edge_minor( delta.x() * 2 + 1, delta.z() * 2 - 1 );

                    if( current.x() < 0 || current.x() >= MAPSIZE_X ||
                        current.z() > max_z || current.z() < min_z ) {
                        // Current tile is out of bounds, advance to the next tile.
                        continue;
                    }
                    if( this_span->start_minor > leading_edge_minor ) {
                        // Current tile comes before the span we're considering, advance to the next tile.
                        continue;
                    }
                    if( this_span->end_minor < trailing_edge_minor ) {
                        // Current tile is after the span we're considering, continue to next row.
                        break;
                    }

                    process_zlight_tile<T, calc, is_transparent, accumulate>(
                        output_caches, input_arrays, floor_caches, floor_blocked_caches,
                        offset, offset_distance,
                        numerator, use_trig_distance, current, delta, dy2_dz2, z_index, distance,
                        calc_cache, spans, this_span, started_block, started_span, current_transparency,
                        last_intensity, new_start_minor, trailing_edge_major, leading_edge_major,
                        trailing_edge_minor, leading_edge_minor,
                        touched_out_z_mask, touched_blocked_z_mask );
                }

                // If we end the row with an opaque tile, set the span to start at the next row
                // since we don't need to process the current one any more.
                if( !is_transparent( current_transparency, last_intensity ) ) {
                    this_span->start_major = leading_edge_major;
                }
            }

            advance_zlight_span<T, is_transparent, accumulate>(
                spans, this_span, started_block, current_transparency, last_intensity, distance );
        }
    }
}

namespace
{
template<int Z, typename T, T( *calc )( const T &, const T &, const int & ),
         bool( *check )( const T &, const T & ),
         T( *accumulate )( const T &, const T &, const int & )>
void horizontal_segment( const array_of_grids_of<T> &out,
                         const array_of_grids_of<const T> &in,
                         const array_of_grids_of<const bool> &floors,
                         const tripoint_bub_ms &origin, int penalty, T numerator,
                         bool use_trig_distance, unsigned segment,
                         const array_of_grids_of<T> *floor_blocked_caches,
                         std::uint32_t *touched_out_z_mask = nullptr,
                         std::uint32_t *touched_blocked_z_mask = nullptr )
{
#define CAST_SEGMENT(N, XX, XY, YX, YY) \
    case N: cast_horizontal_zlight_segment<XX, XY, YX, YY, Z, T, calc, check, accumulate>( \
            out, in, floors, origin, penalty, numerator, use_trig_distance, floor_blocked_caches, \
            touched_out_z_mask, touched_blocked_z_mask ); break
    switch( segment ) {
            CAST_SEGMENT( 0, 0, 1, 1, 0 );
            CAST_SEGMENT( 1, 1, 0, 0, 1 );
            CAST_SEGMENT( 2, 0, -1, 1, 0 );
            CAST_SEGMENT( 3, -1, 0, 0, 1 );
            CAST_SEGMENT( 4, 0, 1, -1, 0 );
            CAST_SEGMENT( 5, 1, 0, 0, -1 );
            CAST_SEGMENT( 6, 0, -1, -1, 0 );
            CAST_SEGMENT( 7, -1, 0, 0, -1 );
    }
#undef CAST_SEGMENT
}
template<int Z, typename T, T( *calc )( const T &, const T &, const int & ),
         bool( *check )( const T &, const T & ),
         T( *accumulate )( const T &, const T &, const int & )>
void vertical_segments( const array_of_grids_of<T> &out,
                        const array_of_grids_of<const T> &in,
                        const array_of_grids_of<const bool> &floors,
                        const tripoint_bub_ms &origin, int penalty, T numerator,
                        bool use_trig_distance,
                        const array_of_grids_of<T> *floor_blocked_caches,
                        std::uint32_t *touched_out_z_mask = nullptr,
                        std::uint32_t *touched_blocked_z_mask = nullptr )
{
    cast_vertical_zlight_segment<1, 1, Z, T, calc, check, accumulate>( out, in, floors,
            origin, penalty, numerator, use_trig_distance, floor_blocked_caches,
            touched_out_z_mask, touched_blocked_z_mask );
    cast_vertical_zlight_segment < 1, -1, Z, T, calc, check, accumulate > ( out, in, floors,
            origin, penalty, numerator, use_trig_distance, floor_blocked_caches,
            touched_out_z_mask, touched_blocked_z_mask );
    cast_vertical_zlight_segment < -1, 1, Z, T, calc, check, accumulate > ( out, in, floors,
            origin, penalty, numerator, use_trig_distance, floor_blocked_caches,
            touched_out_z_mask, touched_blocked_z_mask );
    cast_vertical_zlight_segment < -1, -1, Z, T, calc, check, accumulate > ( out, in, floors,
            origin, penalty, numerator, use_trig_distance, floor_blocked_caches,
            touched_out_z_mask, touched_blocked_z_mask );
}
} // namespace

namespace vision_preparation
{
void cast_horizontal( const array_of_grids_of<float> &out,
                      const array_of_grids_of<const float> &in,
                      const array_of_grids_of<const bool> &floors,
                      const snapshot &p, unsigned segment,
                      const array_of_grids_of<float> *floor_blocked_caches,
                      std::uint32_t *touched_out_z_mask,
                      std::uint32_t *touched_blocked_z_mask )
{
    const bool down = p.direction == vertical_direction::DOWN ||
                      ( p.direction == vertical_direction::BOTH && segment < 8 );
    if( down ) {
        horizontal_segment < -1, float, sight_calc, sight_check, accumulate_transparency > (
            out, in, floors, p.origin, p.offset_distance, p.numerator, p.trig_distance, segment % 8,
            floor_blocked_caches, touched_out_z_mask, touched_blocked_z_mask );
    } else {
        horizontal_segment<1, float, sight_calc, sight_check, accumulate_transparency>(
            out, in, floors, p.origin, p.offset_distance, p.numerator, p.trig_distance, segment % 8,
            floor_blocked_caches, touched_out_z_mask, touched_blocked_z_mask );
    }
}
void cast_vertical( const array_of_grids_of<float> &out,
                    const array_of_grids_of<const float> &in,
                    const array_of_grids_of<const bool> &floors,
                    const tripoint_bub_ms &origin, int penalty, float numerator,
                    vertical_direction direction, bool use_trig_distance,
                    const array_of_grids_of<float> *floor_blocked_caches,
                    std::uint32_t *touched_out_z_mask,
                    std::uint32_t *touched_blocked_z_mask )
{
    if( direction != vertical_direction::UP ) {
        CATA_PROFILE_SCOPE_NAMED( "vision.vertical_down" );
        vertical_segments < -1, float, sight_calc, sight_check, accumulate_transparency > (
            out, in, floors, origin, penalty, numerator, use_trig_distance, floor_blocked_caches,
            touched_out_z_mask, touched_blocked_z_mask );
    }
    if( direction != vertical_direction::DOWN ) {
        CATA_PROFILE_SCOPE_NAMED( "vision.vertical_up" );
        vertical_segments<1, float, sight_calc, sight_check, accumulate_transparency>(
            out, in, floors, origin, penalty, numerator, use_trig_distance, floor_blocked_caches,
            touched_out_z_mask, touched_blocked_z_mask );
    }
}
} // namespace vision_preparation

template< typename T, T( *calc )( const T &, const T &, const int & ),
          bool( *check )( const T &, const T & ),
          T( *accumulate )( const T &, const T &, const int & ) >
void cast_zlight( const array_of_grids_of<T> &out,
                  const array_of_grids_of<const T> &in,
                  const array_of_grids_of<const bool> &floors,
                  const tripoint_bub_ms &origin, int penalty, T numerator, vertical_direction dir,
                  double *horizontal_cost_ms,
                  const array_of_grids_of<T> *floor_blocked_caches,
                  std::uint32_t *touched_out_z_mask,
                  std::uint32_t *touched_blocked_z_mask )
{
    CATA_PROFILE_SCOPE();
    const bool use_trig_distance = trigdist;
    if( horizontal_cost_ms ) {
        *horizontal_cost_ms = 0.0;
    }
    // Axes and diagonals overlap. Legacy/shared-output casting stays serial;
    // map vision uses owned snapshots and private outputs for bounded workers.
    if( dir != vertical_direction::UP ) {
        const std::chrono::steady_clock::time_point start = horizontal_cost_ms ?
                std::chrono::steady_clock::now() : std::chrono::steady_clock::time_point{};
        {
            CATA_PROFILE_SCOPE_NAMED( "vision.horizontal_segments" );
            for( unsigned i = 0; i < 8; ++i ) {
                horizontal_segment < -1, T, calc, check, accumulate > ( out, in, floors, origin,
                        penalty, numerator, use_trig_distance, i, floor_blocked_caches,
                        touched_out_z_mask, touched_blocked_z_mask );
            }
        }
        if( horizontal_cost_ms ) {
            *horizontal_cost_ms += std::chrono::duration<double, std::milli>(
                                       std::chrono::steady_clock::now() - start ).count();
        }
        CATA_PROFILE_SCOPE_NAMED( "vision.vertical_down" );
        vertical_segments < -1, T, calc, check, accumulate > ( out, in, floors, origin,
                penalty, numerator, use_trig_distance, floor_blocked_caches,
                touched_out_z_mask, touched_blocked_z_mask );
    }
    if( dir != vertical_direction::DOWN ) {
        const std::chrono::steady_clock::time_point start = horizontal_cost_ms ?
                std::chrono::steady_clock::now() : std::chrono::steady_clock::time_point{};
        {
            CATA_PROFILE_SCOPE_NAMED( "vision.horizontal_segments" );
            for( unsigned i = 0; i < 8; ++i ) {
                horizontal_segment<1, T, calc, check, accumulate>( out, in, floors, origin,
                        penalty, numerator, use_trig_distance, i, floor_blocked_caches,
                        touched_out_z_mask, touched_blocked_z_mask );
            }
        }
        if( horizontal_cost_ms ) {
            *horizontal_cost_ms += std::chrono::duration<double, std::milli>(
                                       std::chrono::steady_clock::now() - start ).count();
        }
        CATA_PROFILE_SCOPE_NAMED( "vision.vertical_up" );
        vertical_segments<1, T, calc, check, accumulate>( out, in, floors, origin,
                penalty, numerator, use_trig_distance, floor_blocked_caches,
                touched_out_z_mask, touched_blocked_z_mask );
    }
}

// I can't figure out how to make implicit instantiation work when the parameters of
// the template-supplied function pointers are involved, so I'm explicitly instantiating instead.
template void cast_zlight<float, sight_calc, sight_check, accumulate_transparency>(
    const array_of_grids_of<float> &output_caches,
    const array_of_grids_of<const float> &input_arrays,
    const array_of_grids_of<const bool> &floor_caches,
    const tripoint_bub_ms &origin, int offset_distance, float numerator,
    vertical_direction dir, double *horizontal_cost_ms,
    const array_of_grids_of<float> *floor_blocked_caches,
    std::uint32_t *touched_out_z_mask, std::uint32_t *touched_blocked_z_mask );

template void cast_zlight<fragment_cloud, shrapnel_calc, shrapnel_check, accumulate_fragment_cloud>(
    const array_of_grids_of<fragment_cloud> &output_caches,
    const array_of_grids_of<const fragment_cloud> &input_arrays,
    const array_of_grids_of<const bool> &floor_caches,
    const tripoint_bub_ms &origin, int offset_distance, fragment_cloud numerator,
    vertical_direction dir, double *horizontal_cost_ms,
    const array_of_grids_of<fragment_cloud> *floor_blocked_caches,
    std::uint32_t *touched_out_z_mask, std::uint32_t *touched_blocked_z_mask );
