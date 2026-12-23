#include "domains/game/world_ops.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <vector>

#include "domains/character/character.h"
#include "domains/character/char_movement_ops.h"
#include "domains/game/game_internal.h"
#include "domains/game/sim_world.h"
#include "domains/map/line.h"
#include "domains/map/map_iterator.h"
#include "domains/map/point.h"
#include "domains/systems/coordinates.h"
#include "domains/systems/overmapbuffer.h"
#include "domains/worldgen/north_america.h"
#include "domains/worldgen/north_america_elevation.h"
#include "domains/worldgen/north_america_transport.h"
#include "domains/worldgen/omdata.h"
#include "domains/worldgen/overmap.h"
#include "sim/world/world_runtime.h"

namespace ccb::domains::game
{

namespace
{

overmap *lookup_cached_overmap(
    overmapbuffer &omb, const tripoint_abs_omt &pt, const point_abs_om &om_pos,
    std::array<std::pair<point_abs_om, overmap *>, 4> &om_cache,
    std::size_t &om_cache_next )
{
    for( const auto &entry : om_cache ) {
        if( entry.second != nullptr && entry.first == om_pos ) {
            return entry.second;
        }
    }
    overmap *const om = omb.get_om_global( pt ).om;
    om_cache[om_cache_next & 3U] = { om_pos, om };
    ++om_cache_next;
    return om;
}

inline int overmap_see_cost_cached(
    overmapbuffer &omb, const tripoint_abs_omt &ompos, const int dist,
    const bool has_atlas_override,
    std::vector<std::int16_t> &cost_grid,
    std::array<std::pair<point_abs_om, overmap *>, 4> &om_cache,
    std::size_t &om_cache_next,
    const tripoint_abs_omt &pt )
{
    const int side = dist * 2 + 1;
    const int gx = pt.x() - ompos.x() + dist;
    const int gy = pt.y() - ompos.y() + dist;
    const bool in_grid = pt.z() == ompos.z() && gx >= 0 && gx < side && gy >= 0 && gy < side;
    if( in_grid ) {
        const std::int16_t cached = cost_grid[static_cast<std::size_t>( gy ) * side + gx];
        if( cached >= 0 ) {
            return cached;
        }
    }
    int cost = 0;
    if( has_atlas_override ) {
        cost = static_cast<int>( omb.ter( pt )->get_see_cost() );
    } else {
        const auto [om_pos, local_xy] = project_remain<coords::om>( pt.xy() );
        overmap *const om = lookup_cached_overmap( omb, pt, om_pos, om_cache, om_cache_next );
        cost = static_cast<int>( om->ter( tripoint_om_omt( local_xy, pt.z() ) )->get_see_cost() );
    }
    if( in_grid ) {
        cost_grid[static_cast<std::size_t>( gy ) * side + gx] =
            static_cast<std::int16_t>( std::min( cost, 32767 ) );
    }
    return cost;
}

template<typename VisitFn>
inline void bresenham_omt_line_to( const tripoint_abs_omt &loc1, const tripoint_abs_omt &loc2,
                                   VisitFn &&visit )
{
    if( loc1 == loc2 ) {
        return;
    }
    // Matches line_to(loc1, loc2, 0, 0) / bresenham(..., 0, 0) point-for-point.
    const int dx = loc2.x() - loc1.x();
    const int dy = loc2.y() - loc1.y();
    const int sx = ( dx > 0 ) - ( dx < 0 );
    const int sy = ( dy > 0 ) - ( dy < 0 );
    const int ax = std::abs( dx ) * 2;
    const int ay = std::abs( dy ) * 2;
    int cx = loc1.x();
    int cy = loc1.y();
    const int cz = loc1.z();
    if( ax == ay ) {
        while( cx != loc2.x() ) {
            cx += sx;
            cy += sy;
            if( !visit( tripoint_abs_omt( cx, cy, cz ) ) ) {
                return;
            }
        }
    } else if( ax > ay ) {
        int t = 0;
        while( cx != loc2.x() ) {
            if( t > 0 ) {
                cy += sy;
                t -= ax;
            }
            cx += sx;
            t += ay;
            if( !visit( tripoint_abs_omt( cx, cy, cz ) ) ) {
                return;
            }
        }
    } else {
        int t = 0;
        while( cy != loc2.y() ) {
            if( t > 0 ) {
                cx += sx;
                t -= ay;
            }
            cy += sy;
            t += ax;
            if( !visit( tripoint_abs_omt( cx, cy, cz ) ) ) {
                return;
            }
        }
    }
}

} // namespace

void update_overmap_seen( ccb::sim::WorldRuntime &wr, const bool force )
{
    const ccb::sim::SimWorld &sw = ccb::internal::game_split::sim_world_ref( wr );
    const tripoint_abs_omt ompos = sw.u.pos_abs_omt();
    const int dist = ccb::domains::character::overmap_modified_sight_range( sw.u, light_level( wr,
                     sw.u.posz() ) );
    auto &ts = wr.transient_state();
    const bool use_trigdist = trigdist;
    if( !force && ts.overmap_seen_cache_valid &&
        ts.overmap_seen_cache_x == ompos.x() &&
        ts.overmap_seen_cache_y == ompos.y() &&
        ts.overmap_seen_cache_z == ompos.z() &&
        ts.overmap_seen_cache_dist == dist &&
        ts.overmap_seen_cache_trigdist == use_trigdist ) {
        north_america::maybe_prefetch_adjacent_overmap( wr, ompos.xy() );
        return;
    }
    const int dist_squared = dist * dist;
    overmapbuffer &omb = *wr.overmaps();
    const bool elev_active = north_america::elevation_active( omb.world() );
    const bool outlying_z = elev_active && ( ompos.z() < -OVERMAP_DEPTH || ompos.z() > OVERMAP_HEIGHT );
    const bool has_atlas_override = outlying_z || ( elev_active && ompos.z() >= 2 && ompos.z() <= 66 );
    // We can always see where we're standing
    omb.set_seen( ompos, om_vision_level::full );
    const int side = std::max( 0, dist ) * 2 + 1;
    std::vector<std::int16_t> cost_grid(
        static_cast<std::size_t>( side ) * static_cast<std::size_t>( side ), -1 );
    std::array<std::pair<point_abs_om, overmap *>, 4> om_cache{};
    std::size_t om_cache_next = 0;
    const int half_dist = static_cast<int>( std::floor( dist / 2 ) );
    const auto set_seen = [&omb, &om_cache, &om_cache_next, outlying_z](
                              const tripoint_abs_omt & p, om_vision_level level ) {
        if( p.z() >= 0 && !outlying_z ) {
            const auto [om_pos, local_xy] = project_remain<coords::om>( p.xy() );
            overmap *const om = lookup_cached_overmap( omb, p, om_pos, om_cache, om_cache_next );
            for( int z = p.z(); z >= 0; --z ) {
                om->set_seen( tripoint_om_omt( local_xy, z ), level );
            }
            return;
        }
        tripoint_abs_omt seen( p );
        do {
            omb.set_seen( seen, level );
            --seen.z();
        } while( seen.z() >= 0 );
    };
    for( const tripoint_abs_omt &p : points_in_radius( ompos, dist ) ) {
        const point_rel_omt delta = p.xy() - ompos.xy();
        const int h_squared = delta.x() * delta.x() + delta.y() * delta.y();
        if( use_trigdist && h_squared > dist_squared ) {
            continue;
        }
        if( delta == point_rel_omt() ) {
            continue;
        }
        point_rel_omt abs_delta = delta.abs();
        int max_delta = std::max( abs_delta.x(), abs_delta.y() );
        const float multiplier = use_trigdist ? std::sqrt( h_squared ) / max_delta : 1;
        float sight_points = dist;
        bresenham_omt_line_to( ompos, p, [&]( const tripoint_abs_omt & step ) {
            if( sight_points < 0 ) {
                return false;
            }
            sight_points -= overmap_see_cost_cached(
                                omb, ompos, dist, has_atlas_override, cost_grid, om_cache, om_cache_next, step ) * multiplier;
            return sight_points >= 0;
        } );
        if( sight_points < 0 ) {
            continue;
        }
        int tiles_from = rl_dist( p, ompos );
        if( tiles_from < half_dist ) {
            set_seen( p, om_vision_level::full );
        } else if( tiles_from < dist ) {
            set_seen( p, om_vision_level::details );
        } else if( tiles_from < dist * 2 ) {
            set_seen( p, om_vision_level::outlines );
        } else {
            set_seen( p, om_vision_level::vague );
        }
    }
    ts.overmap_seen_cache_valid = true;
    ts.overmap_seen_cache_x = ompos.x();
    ts.overmap_seen_cache_y = ompos.y();
    ts.overmap_seen_cache_z = ompos.z();
    ts.overmap_seen_cache_dist = dist;
    ts.overmap_seen_cache_trigdist = use_trigdist;
    north_america::maybe_prefetch_adjacent_overmap( wr, ompos.xy() );
}

void shift_destination_preview( ccb::sim::WorldRuntime &wr, const point_rel_ms &delta )
{
    for( tripoint_bub_ms &p : ccb::internal::game_split::sim_world_ref( wr ).destination_preview ) {
        p += delta.raw();
    }
}

} // namespace ccb::domains::game
