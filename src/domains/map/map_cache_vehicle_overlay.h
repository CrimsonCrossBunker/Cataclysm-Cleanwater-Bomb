#pragma once
#ifndef CATA_SRC_DOMAINS_MAP_MAP_CACHE_VEHICLE_OVERLAY_H
#define CATA_SRC_DOMAINS_MAP_MAP_CACHE_VEHICLE_OVERLAY_H

#include <array>
#include <bitset>

#include "domains/map/map_scale_constants.h"

class map;

namespace ccb::internal::map_split
{

void update_vehicle_overlays_for_cache(
    map &map_self, int minz, int maxz,
    const std::array<std::bitset<MAPSIZE *MAPSIZE>, OVERMAP_LAYERS> &dirty_transp_sm,
    const std::array<bool, OVERMAP_LAYERS> &pre_veh_ov_dirty,
    const std::array<bool, OVERMAP_LAYERS> &pre_outside_dirty,
    const std::array<bool, OVERMAP_LAYERS> &floor_was_dirty );

} // namespace ccb::internal::map_split

#endif // CATA_SRC_DOMAINS_MAP_MAP_CACHE_VEHICLE_OVERLAY_H
