#pragma once
#ifndef CATA_SRC_OVERMAPBUFFER_SPLIT_INTERNAL_H
#define CATA_SRC_OVERMAPBUFFER_SPLIT_INTERNAL_H

#include "map_scale_constants.h"
#include "npc.h" // IWYU pragma: export
#include "vehicle.h" // IWYU pragma: export

namespace ccb::internal::overmapbuffer_split
{
inline constexpr int default_search_range = OMAPX * 5;

inline int omt_to_sm_copy( int a )
{
    return 2 * a;
}
} // namespace ccb::internal::overmapbuffer_split

#endif // CATA_SRC_OVERMAPBUFFER_SPLIT_INTERNAL_H
