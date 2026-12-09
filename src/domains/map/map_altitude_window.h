#pragma once
#ifndef CATA_SRC_DOMAINS_MAP_MAP_ALTITUDE_WINDOW_H
#define CATA_SRC_DOMAINS_MAP_MAP_ALTITUDE_WINDOW_H

#include <algorithm>
#include <optional>

#include "domains/map/map_scale_constants.h"
#include "domains/systems/coordinates.h"

namespace ccb::sim
{
class WorldRuntime;
} // namespace ccb::sim

namespace ccb::domains::maps::altitude_window
{

inline constexpr int window_prefetch_levels = 3;

constexpr int min_z_for_origin( int origin ) noexcept
{
    return origin - OVERMAP_DEPTH;
}

constexpr int max_z_for_origin( int origin ) noexcept
{
    return origin + OVERMAP_HEIGHT;
}

constexpr int layer_for_z( int origin, int z ) noexcept
{
    return z - min_z_for_origin( origin );
}

constexpr bool inbounds_z( int origin, int z ) noexcept
{
    return z >= min_z_for_origin( origin ) && z <= max_z_for_origin( origin );
}

int resolve_next_origin( const ccb::sim::WorldRuntime *world, const tripoint_abs_sm &w,
                         std::optional<int> z_origin_override );

int compute_scrolled_origin( const tripoint_abs_sm &previous, int dest_z, int current_origin );

} // namespace ccb::domains::maps::altitude_window

#endif // CATA_SRC_DOMAINS_MAP_MAP_ALTITUDE_WINDOW_H
