#pragma once
#ifndef CATA_SRC_DOMAINS_MAP_LIGHTMAP_INTERNAL_H
#define CATA_SRC_DOMAINS_MAP_LIGHTMAP_INTERNAL_H

#include <algorithm> // IWYU pragma: export
#include <array> // IWYU pragma: export
#include <cmath> // IWYU pragma: export
#include <cstdlib> // IWYU pragma: export

#include "domains/map/cuboid_rectangle.h" // IWYU pragma: export
#include "domains/map/lightmap.h" // IWYU pragma: export
#include "domains/map/map_scale_constants.h" // IWYU pragma: export
#include "domains/systems/mdarray.h" // IWYU pragma: export
#include "domains/systems/options.h" // IWYU pragma: export
#include "domains/map/point.h" // IWYU pragma: export
#include "domains/map/shadowcasting.h" // IWYU pragma: export
#include "domains/character/character.h" // IWYU pragma: export
#include "item.h" // IWYU pragma: export
#include "domains/map/map.h" // IWYU pragma: export
#include "domains/vehicles/vehicle.h" // IWYU pragma: export

inline constexpr int LIGHTMAP_CACHE_X = MAPSIZE_X;
inline constexpr int LIGHTMAP_CACHE_Y = MAPSIZE_Y;
inline constexpr point_bub_ms lightmap_boundary_min{};
inline constexpr point_bub_ms lightmap_boundary_max( LIGHTMAP_CACHE_X, LIGHTMAP_CACHE_Y );

const std::array<std::array<int, MAX_VIEW_DISTANCE + 1>, MAX_VIEW_DISTANCE + 1> &lightmap_trig_dist_2d_lut();

// For a direction vector defined by x, y, return the quadrant that's the
// source of that direction.  Assumes x != 0 && y != 0
// NOLINTNEXTLINE(cata-xy)
constexpr quadrant lightmap_quadrant_from_x_y( int x, int y )
{
    return ( x > 0 ) ?
           ( ( y > 0 ) ? quadrant::NW : quadrant::SW ) :
           ( ( y > 0 ) ? quadrant::NE : quadrant::SE );
}

template<int xx, int xy, int yx, int yy, typename T, typename Out,
         T( *calc )( const T &, const T &, const int & ),
         bool( *check )( const T &, const T & ),
         void( *update_output )( Out &, const T &, quadrant ),
         T( *accumulate )( const T &, const T &, const int & ),
         bool with_color = false>
void castLight( cata::mdarray<Out, point_bub_ms> &output_cache,
                       const cata::mdarray<T, point_bub_ms> &input_array,
                       const point_bub_ms &offset, int offsetDistance,
                       T numerator = VISIBILITY_FULL,
                       int row = 1, float start = 1.0f, float end = 0.0f,
                       T cumulative_transparency = T( LIGHT_TRANSPARENCY_OPEN_AIR ),
                       light_color_rgb source_color = {},
                       cata::mdarray<light_color_rgb, point_bub_ms> *color_cache = nullptr );

template<int xx, int xy, int yx, int yy, typename T, typename Out,
         T( *calc )( const T &, const T &, const int & ),
         bool( *check )( const T &, const T & ),
         void( *update_output )( Out &, const T &, quadrant ),
         T( *accumulate )( const T &, const T &, const int & ),
         bool with_color>
void castLight( cata::mdarray<Out, point_bub_ms> &output_cache,
                const cata::mdarray<T, point_bub_ms> &input_array,
                const point_bub_ms &offset, const int offsetDistance, const T numerator,
                const int row, float start, const float end, T cumulative_transparency,
                const light_color_rgb source_color,
                cata::mdarray<light_color_rgb, point_bub_ms> *color_cache )
{
    constexpr quadrant quad = lightmap_quadrant_from_x_y( -xx - xy, -yx - yy );
    float newStart = 0.0f;
    float radius = static_cast<float>( MAX_VIEW_DISTANCE ) - offsetDistance;
    if( start < end ) {
        return;
    }
    T last_intensity( 0.0 );
    tripoint delta;
    for( int distance = row; distance <= radius; distance++ ) {
        delta.y = -distance;
        bool started_row = false;
        T current_transparency( 0.0 );
        float away = start - ( -distance + 0.5f ) / ( -distance -
                     0.5f ); //The distance between our first leadingEdge and start

        //We initialize delta.x to -distance adjusted so that the commented start < leadingEdge condition below is never false
        delta.x = -distance + std::max( static_cast<int>( std::ceil( away * ( -distance - 0.5f ) ) ), 0 );

        for( ; delta.x <= 0; delta.x++ ) {
            point current( offset.x() + delta.x * xx + delta.y * xy, offset.y() + delta.x * yx + delta.y * yy );
            float trailingEdge = ( delta.x - 0.5f ) / ( delta.y + 0.5f );
            float leadingEdge = ( delta.x + 0.5f ) / ( delta.y - 0.5f );

            if( !( current.x >= 0 && current.y >= 0 && current.x < MAPSIZE_X &&
                   current.y < MAPSIZE_Y ) /* || start < leadingEdge */ ) {
                continue;
            } else if( end > trailingEdge ) {
                break;
            }
            if( !started_row ) {
                started_row = true;
                current_transparency = input_array[ current.x ][ current.y ];
            }

            const int dist = ( trigdist
                               ? lightmap_trig_dist_2d_lut()[std::abs( delta.x )][std::abs( delta.y )]
                               : std::max( std::abs( delta.x ), std::abs( delta.y ) ) ) + offsetDistance;
            last_intensity = calc( numerator, cumulative_transparency, dist );

            T new_transparency = input_array[ current.x ][ current.y ];

            if( check( new_transparency, last_intensity ) ) {
                update_output( output_cache[current.x][current.y], last_intensity,
                               quadrant::default_ );
            } else {
                update_output( output_cache[current.x][current.y], last_intensity, quad );
            }

            if constexpr( with_color ) {
                const light_color_rgb contrib = source_color * last_intensity;
                auto &cc = ( *color_cache )[current.x][current.y];
                cc.r = std::max( cc.r, contrib.r );
                cc.g = std::max( cc.g, contrib.g );
                cc.b = std::max( cc.b, contrib.b );
            }

            if( new_transparency == current_transparency ) {
                newStart = leadingEdge;
                continue;
            }
            // Only cast recursively if previous span was not opaque.
            if( check( current_transparency, last_intensity ) ) {
                castLight<xx, xy, yx, yy, T, Out, calc, check, update_output, accumulate, with_color>(
                    output_cache, input_array, offset, offsetDistance,
                    numerator, distance + 1, start, trailingEdge,
                    accumulate( cumulative_transparency, current_transparency, distance ),
                    source_color, color_cache );
            }
            // The new span starts at the leading edge of the previous square if it is opaque,
            // and at the trailing edge of the current square if it is transparent.
            if( !check( current_transparency, last_intensity ) ) {
                start = newStart;
            } else {
                // Note this is the same slope as the recursive call we just made.
                start = trailingEdge;
            }
            // Trailing edge ahead of leading edge means this span is fully processed.
            if( start < end ) {
                return;
            }
            current_transparency = new_transparency;
            newStart = leadingEdge;
        }
        if( !check( current_transparency, last_intensity ) ) {
            // If we reach the end of the span with terrain being opaque, we don't iterate further.
            break;
        }
        // Cumulative average of the transparency values encountered.
        cumulative_transparency = accumulate( cumulative_transparency, current_transparency, distance );
    }
}

#endif // CATA_SRC_DOMAINS_MAP_LIGHTMAP_INTERNAL_H
