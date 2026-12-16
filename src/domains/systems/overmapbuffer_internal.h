#pragma once
#ifndef CATA_SRC_OVERMAPBUFFER_INTERNAL_H
#define CATA_SRC_OVERMAPBUFFER_INTERNAL_H

#include "domains/map/map_scale_constants.h" // IWYU pragma: export
#include "domains/npc/npc.h" // IWYU pragma: export
#include "domains/systems/coordinates.h" // IWYU pragma: export
#include "domains/systems/type_id.h" // IWYU pragma: export
#include "domains/vehicles/vehicle.h" // IWYU pragma: export

class overmapbuffer;

namespace ccb::internal::overmapbuffer_split
{
inline constexpr int default_search_range = OMAPX * 5;

inline int omt_to_sm_copy( int a )
{
    return 2 * a;
}

bool place_mission_special( overmapbuffer &omb, const overmap_special_id &special_id,
                            const tripoint_abs_omt &center, int radius, int min_distance );
} // namespace ccb::internal::overmapbuffer_split

#endif // CATA_SRC_OVERMAPBUFFER_INTERNAL_H
