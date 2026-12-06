#include "domains/map/lightmap.h"
#include "domains/systems/vision_preparation.h"
#include <system_error> // IWYU pragma: associated
#include "domains/map/shadowcasting.h" // IWYU pragma: associated

#include <algorithm>
#include <array>
#include <bitset>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <map>
#include <memory>
#include <optional>
#include <tuple>
#include <utility>
#include <vector>

#include "domains/systems/cached_options.h"
#include "domains/systems/calendar.h"
#include "domains/systems/cata_utility.h"
#include "domains/systems/colony.h"
#include "domains/creatures/creature_tracker.h"
#include "domains/map/cuboid_rectangle.h"
#include "domains/systems/debug.h"
#include "domains/map/field.h"
#include "domains/combat/fragment_cloud.h" // IWYU pragma: keep
#include "domains/items/item_stack.h"
#include "domains/map/level_cache.h"
#include "domains/map/line.h"
#include "domains/map/map_iterator.h"
#include "domains/map/map_visibility.h"
#include "domains/map/mapdata.h"
#include "domains/systems/messages.h"
#include "domains/creatures/monster.h"
#include "domains/creatures/mtype.h"
#include "domains/systems/profiling.h"
#include "domains/map/point.h"
#include "sim/world/world_runtime.h"
#include "domains/systems/string_formatter.h"
#include "domains/map/submap.h"
#include "domains/map/tileray.h"
#include "domains/systems/type_id.h"
#include "domains/systems/units.h"
#include "domains/systems/units_utility.h"
#include "domains/vehicles/veh_type.h"
#include "domains/vehicles/vpart_position.h"
#include "domains/vehicles/vpart_range.h"
#include "domains/worldgen/weather.h"
#include "domains/worldgen/weather_type.h"
#include "domains/character/char_movement_ops.h"
#include "domains/game/world_ops.h"
#include "domains/items/item_pockets_ops.h"
#include "domains/items/item_thermal_ops.h"
#include "domains/map/map_types.h"
#include "domains/map/map_vision_ops.h"
#include "domains/map/map_world_ops.h"
#include "domains/vehicles/vehicle_power_grid_solver.h"
#include "domains/game/init.h"
#include "domains/systems/options.h"
#include "domains/map/lightmap_split_internal.h"

static const half_open_rectangle<point_bub_ms> lightmap_boundaries(
    lightmap_boundary_min, lightmap_boundary_max );


const std::array<std::array<int, MAX_VIEW_DISTANCE + 1>, MAX_VIEW_DISTANCE + 1> &lightmap_trig_dist_2d_lut()
{
    static const auto lut = []() {
        constexpr int N = MAX_VIEW_DISTANCE + 1;
        std::array<std::array<int, N>, N> t{};
        for( int x = 0; x < N; ++x ) {
            for( int y = 0; y < N; ++y ) {
                t[x][y] = static_cast<int>(
                              std::sqrt( static_cast<double>( x * x + y * y ) ) );
            }
        }
        return t;
    }
    ();
    return lut;
}

int trig_dist_2d( point delta )
{
    return lightmap_trig_dist_2d_lut()[std::abs( delta.x )][std::abs( delta.y )];
}

static float fastexp( float x )
{
    union {
        float f;
        int i;
    } u, v;
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunknown-pragmas"
#pragma GCC diagnostic ignored "-Wpragmas"
#pragma GCC diagnostic ignored "-Wunknown-warning-option"
#pragma GCC diagnostic ignored "-Wimplicit-int-float-conversion"
    u.i = static_cast<long long>( 6051102 * x + 1056478197 );
    v.i = static_cast<long long>( 1056478197 - 6051102 * x );
#pragma GCC diagnostic pop
    return u.f / v.f;
}

static float light_calc( const float &numerator, const float &transparency,
                         const int &distance )
{
    // Light needs inverse square falloff in addition to attenuation.
    return numerator  / ( fastexp( transparency * distance ) * distance );
}

static bool light_check( const float &transparency, const float &intensity )
{
    return transparency > LIGHT_TRANSPARENCY_SOLID && intensity > LIGHT_AMBIENT_LOW;
}

void ccb::domains::maps::apply_light_source( map &map_self,  const tripoint_bub_ms &p, float luminance )
{
    level_cache &cache = map_self.get_cache( p.z() );
    auto &lm = cache.lm;
    auto &sm = cache.sm;
    auto &transparency_cache = cache.transparency_cache;
    auto &light_source_buffer = cache.light_source_buffer;
    auto &light_color_cache = cache.light_color_cache;

    const point_bub_ms p2( p.xy() );

    if( map_self.inbounds( p ) ) {
        const float min_light = std::max( static_cast<float>( lit_level::LOW ), luminance );
        lm[p2.x()][p2.y()] = elementwise_max( lm[p2.x()][p2.y()], min_light );
        sm[p2.x()][p2.y()] = std::max( sm[p2.x()][p2.y()], luminance );
    }
    if( luminance <= lit_level::LOW ) {
        return;
    } else if( luminance <= lit_level::BRIGHT_ONLY ) {
        luminance = 1.49f;
    }

    // Color propagation: the buffer stores accumulated (color * luminance).
    // Dividing by luminance recovers the average color, which castLight then
    // re-scales by the per-tile attenuated intensity -- same falloff as scalar.
    const auto &buf = light_source_buffer[p2.x()][p2.y()];
    const bool has_color = buf.color.is_colored();
    light_color_rgb source_color;
    if( has_color ) {
        source_color = buf.color * ( 1.0f / buf.luminance );
        // Set source tile color directly
        light_color_cache[p2.x()][p2.y()] += source_color * luminance;
        cache.has_colored_lights = true;
    }

    /* If we're a 5 luminance fire , we skip casting rays into ey && sx if we have
         neighboring fires to the north and west that were applied via light_source_buffer
       If there's a 1 luminance candle east in buffer, we still cast rays into ex since it's smaller
       If there's a 100 luminance magnesium flare south added via apply_light_source instead of
         add_light_source, it's unbuffered so we'll still cast rays into sy.

          ey
        nnnNnnn
        w     e
        w  5 +e
     sx W 5*1+E ex
        w ++++e
        w+++++e
        sssSsss
           sy
    */
    const int peer_inbounds = LIGHTMAP_CACHE_X - 1;
    bool north = p2.y() != 0 && light_source_buffer[p2.x()][p2.y() - 1].luminance < luminance;
    bool south = p2.y() != peer_inbounds &&
                 light_source_buffer[p2.x()][p2.y() + 1].luminance < luminance;
    bool east = p2.x() != peer_inbounds &&
                light_source_buffer[p2.x() + 1][p2.y()].luminance < luminance;
    bool west = p2.x() != 0 && light_source_buffer[p2.x() - 1][p2.y()].luminance < luminance;

    // Helper macro: cast scalar light through one octant, fusing the color
    // write into the same traversal when the source has color.
#define CAST_LIGHT_OCTANT( _xx, _xy, _yx, _yy ) \
    if( has_color ) { \
        castLight<_xx, _xy, _yx, _yy, float, four_quadrants, light_calc, light_check, \
        update_light_quadrants, accumulate_transparency, true>( \
                lm, transparency_cache, p2, 0, luminance, 1, 1.0f, 0.0f, \
                LIGHT_TRANSPARENCY_OPEN_AIR, source_color, &light_color_cache ); \
    } else { \
        castLight<_xx, _xy, _yx, _yy, float, four_quadrants, light_calc, light_check, \
        update_light_quadrants, accumulate_transparency>( \
                lm, transparency_cache, p2, 0, luminance ); \
    }

    if( north ) {
        CAST_LIGHT_OCTANT( 1, 0, 0, -1 )
        CAST_LIGHT_OCTANT( -1, 0, 0, -1 )
    }

    if( east ) {
        CAST_LIGHT_OCTANT( 0, -1, 1, 0 )
        CAST_LIGHT_OCTANT( 0, -1, -1, 0 )
    }

    if( south ) {
        CAST_LIGHT_OCTANT( 1, 0, 0, 1 )
        CAST_LIGHT_OCTANT( -1, 0, 0, 1 )
    }

    if( west ) {
        CAST_LIGHT_OCTANT( 0, 1, 1, 0 )
        CAST_LIGHT_OCTANT( 0, 1, -1, 0 )
    }
#undef CAST_LIGHT_OCTANT
}

void ccb::domains::maps::apply_directional_light( map &map_self,  const tripoint_bub_ms &p, int direction,
                                   float luminance, const light_color_rgb &color )
{
    const point_bub_ms p2( p.xy() );

    level_cache &cache = map_self.get_cache( p.z() );
    cata::mdarray<four_quadrants, point_bub_ms> &lm = cache.lm;
    cata::mdarray<float, point_bub_ms> &transparency_cache =
        cache.transparency_cache;
    cata::mdarray<light_color_rgb, point_bub_ms> &light_color_cache =
        cache.light_color_cache;

    const bool has_color = color.is_colored();
    if( has_color ) {
        const light_color_rgb contrib = color * luminance;
        auto &cc = light_color_cache[p2.x()][p2.y()];
        cc.r = std::max( cc.r, contrib.r );
        cc.g = std::max( cc.g, contrib.g );
        cc.b = std::max( cc.b, contrib.b );
        cache.has_colored_lights = true;
    }

#define CAST_DIR_OCTANT( _xx, _xy, _yx, _yy ) \
    if( has_color ) { \
        castLight<_xx, _xy, _yx, _yy, float, four_quadrants, light_calc, light_check, \
        update_light_quadrants, accumulate_transparency, true>( \
                lm, transparency_cache, p2, 0, luminance, 1, 1.0f, 0.0f, \
                LIGHT_TRANSPARENCY_OPEN_AIR, color, &light_color_cache ); \
    } else { \
        castLight<_xx, _xy, _yx, _yy, float, four_quadrants, light_calc, light_check, \
        update_light_quadrants, accumulate_transparency>( \
                lm, transparency_cache, p2, 0, luminance ); \
    }

    if( direction == 90 ) {
        CAST_DIR_OCTANT( 1, 0, 0, -1 )
        CAST_DIR_OCTANT( -1, 0, 0, -1 )
    } else if( direction == 0 ) {
        CAST_DIR_OCTANT( 0, -1, 1, 0 )
        CAST_DIR_OCTANT( 0, -1, -1, 0 )
    } else if( direction == 270 ) {
        CAST_DIR_OCTANT( 1, 0, 0, 1 )
        CAST_DIR_OCTANT( -1, 0, 0, 1 )
    } else if( direction == 180 ) {
        CAST_DIR_OCTANT( 0, 1, 1, 0 )
        CAST_DIR_OCTANT( 0, 1, -1, 0 )
    }
#undef CAST_DIR_OCTANT
}

void ccb::domains::maps::apply_light_arc( map &map_self,  const tripoint_bub_ms &p, const units::angle &angle, float luminance,
                           const units::angle &wideangle, const light_color_rgb &color )
{
    CATA_PROFILE_SCOPE();
    if( luminance <= LIGHT_SOURCE_LOCAL ) {
        return;
    }

    ccb::domains::maps::apply_light_source( map_self,  p, LIGHT_SOURCE_LOCAL );

    const point_bub_ms p2( p.xy() );

    level_cache &cache = map_self.get_cache( p.z() );
    cata::mdarray<four_quadrants, point_bub_ms> &lm = cache.lm;
    cata::mdarray<float, point_bub_ms> &transparency_cache =
        cache.transparency_cache;
    cata::mdarray<light_color_rgb, point_bub_ms> &light_color_cache =
        cache.light_color_cache;

    const bool has_color = color.is_colored();
    if( has_color ) {
        // Source tile gets only the local halo intensity, matching scalar path
        light_color_cache[p2.x()][p2.y()] += color * LIGHT_SOURCE_LOCAL;
        cache.has_colored_lights = true;
    }

    const units::angle wangle = wideangle / 2.0;
    // Normalize so oangle is between 0 and 360 degrees
    const units::angle oangle = fmod( fmod( angle - wangle, 360_degrees ) + 360_degrees, 360_degrees );
    const units::angle cangle = oangle + wideangle;

    // Sweep over every octant
    int i = 0;
    while( true ) {
        int start = i;
        int end = i + 1;
        units::angle start_angle;
        units::angle end_angle;
        // This octant doesn't overlap with illuminated area
        if( 45_degrees * end < oangle ) {
            ++i;
            continue;
        }
        // Finish processing
        if( 45_degrees * start > cangle ) {
            break;
        }
        // Unified way to cast light in one octant
        start_angle = std::max( 45_degrees * start, oangle );
        end_angle = std::min( 45_degrees * end, cangle );

        // Helper macro: cast scalar light through one octant, fusing the
        // color write into the same traversal when the source has color.
#define CAST_ARC_OCTANT( _xx, _xy, _yx, _yy, s1, s2 ) \
    if( has_color ) { \
        castLight<_xx, _xy, _yx, _yy, float, four_quadrants, light_calc, light_check, \
        update_light_quadrants, accumulate_transparency, true>( \
                lm, transparency_cache, p2, 0, luminance, 1, s1, s2, \
                LIGHT_TRANSPARENCY_OPEN_AIR, color, &light_color_cache ); \
    } else { \
        castLight<_xx, _xy, _yx, _yy, float, four_quadrants, light_calc, light_check, \
        update_light_quadrants, accumulate_transparency>( \
                lm, transparency_cache, p2, 0, luminance, 1, s1, s2 ); \
    }

        // i is positive
        switch( i % 8 ) {
            case 0:
                CAST_ARC_OCTANT( 0, -1, -1, 0, tan( end_angle ), tan( start_angle ) );
                break;
            case 1:
                CAST_ARC_OCTANT( -1, 0, 0, -1, cot( start_angle ), cot( end_angle ) );
                break;
            case 2:
                CAST_ARC_OCTANT( 1, 0, 0, -1, -cot( end_angle ), -cot( start_angle ) );
                break;
            case 3:
                CAST_ARC_OCTANT( 0, 1, -1, 0, -tan( start_angle ), -tan( end_angle ) );
                break;
            case 4:
                CAST_ARC_OCTANT( 0, 1, 1, 0, tan( end_angle ), tan( start_angle ) );
                break;
            case 5:
                CAST_ARC_OCTANT( 1, 0, 0, 1, cot( start_angle ), cot( end_angle ) );
                break;
            case 6:
                CAST_ARC_OCTANT( -1, 0, 0, 1, -cot( end_angle ), -cot( start_angle ) );
                break;
            case 7:
                CAST_ARC_OCTANT( 0, -1, 1, 0, -tan( start_angle ), -tan( end_angle ) );
                break;
        }
#undef CAST_ARC_OCTANT
        i++;
    }
}

void ccb::domains::maps::apply_light_ray( map &map_self, 
    cata::mdarray<bool, point_bub_ms, LIGHTMAP_CACHE_X, LIGHTMAP_CACHE_Y> &lit,
    const tripoint_bub_ms &s, const tripoint_bub_ms &e, float luminance )
{
    point a( std::abs( e.x() - s.x() ) * 2, std::abs( e.y() - s.y() ) * 2 );
    point d( ( s.x() < e.x() ) ? 1 : -1, ( s.y() < e.y() ) ? 1 : -1 );
    point_bub_ms p( s.xy() );

    quadrant quad = lightmap_quadrant_from_x_y( d.x, d.y );

    // TODO: Invert that z comparison when it's sane
    if( s.z() != e.z() || ( s.x() == e.x() && s.y() == e.y() ) ) {
        return;
    }

    auto &lm = map_self.get_cache( s.z() ).lm;
    auto &transparency_cache = map_self.get_cache( s.z() ).transparency_cache;

    float distance = 1.0f;
    float transparency = LIGHT_TRANSPARENCY_OPEN_AIR;
    const float scaling_factor = static_cast<float>( rl_dist( s, e ) ) /
                                 static_cast<float>( square_dist( s, e ) );
    // TODO: [lightmap] Pull out the common code here rather than duplication
    if( a.x > a.y ) {
        int t = a.y - ( a.x / 2 );
        do {
            if( t >= 0 ) {
                p.y() += d.y;
                t -= a.x;
            }

            p.x() += d.x;
            t += a.y;

            // TODO: clamp coordinates to map bounds before this method is called.
            if( lightmap_boundaries.contains( p ) ) {
                float current_transparency = transparency_cache[p.x()][p.y()];
                bool is_opaque = current_transparency == LIGHT_TRANSPARENCY_SOLID;
                if( !lit[p.x()][p.y()] ) {
                    // Multiple rays will pass through the same squares so we need to record that
                    lit[p.x()][p.y()] = true;
                    float lm_val = luminance / ( fastexp( transparency * distance ) * distance );
                    quadrant q = is_opaque ? quad : quadrant::default_;
                    lm[p.x()][p.y()][q] = std::max( lm[p.x()][p.y()][q], lm_val );
                }
                if( is_opaque ) {
                    break;
                }
                // Cumulative average of the transparency values encountered.
                transparency = ( ( distance - 1.0 ) * transparency + current_transparency ) / distance;
            } else {
                break;
            }

            distance += scaling_factor;
        } while( !( p.x() == e.x() && p.y() == e.y() ) );
    } else {
        int t = a.x - ( a.y / 2 );
        do {
            if( t >= 0 ) {
                p.x() += d.x;
                t -= a.y;
            }

            p.y() += d.y;
            t += a.x;

            if( lightmap_boundaries.contains( p ) ) {
                float current_transparency = transparency_cache[p.x()][p.y()];
                bool is_opaque = current_transparency == LIGHT_TRANSPARENCY_SOLID;
                if( !lit[p.x()][p.y()] ) {
                    // Multiple rays will pass through the same squares so we need to record that
                    lit[p.x()][p.y()] = true;
                    float lm_val = luminance / ( fastexp( transparency * distance ) * distance );
                    quadrant q = is_opaque ? quad : quadrant::default_;
                    lm[p.x()][p.y()][q] = std::max( lm[p.x()][p.y()][q], lm_val );
                }
                if( is_opaque ) {
                    break;
                }
                // Cumulative average of the transparency values encountered.
                transparency = ( ( distance - 1.0 ) * transparency + current_transparency ) / distance;
            } else {
                break;
            }

            distance += scaling_factor;
        } while( !( p.x() == e.x() && p.y() == e.y() ) );
    }
}
