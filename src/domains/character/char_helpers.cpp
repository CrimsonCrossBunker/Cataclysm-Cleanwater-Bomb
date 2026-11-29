#include "domains/character/character_internal.h"

#include "coordinates.h"
#include "current_map.h"
#include "map.h"
#include "domains/map/map_vision_ops.h"

namespace ccb::internal::character_split
{

bool is_obstacle( tripoint_bub_ms pos )
{
    return ccb::domains::maps::coverage( get_map(),  pos ) >= 50;
}

} // namespace ccb::internal::character_split
