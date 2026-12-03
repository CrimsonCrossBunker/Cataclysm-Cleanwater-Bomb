#include "domains/character/character_internal.h"

#include "coordinates.h"
#include "game.h"
#include "map.h"
#include "sim/world/world_runtime.h"
#include "domains/map/map_vision_ops.h"

namespace ccb::internal::character_split
{

bool is_obstacle( tripoint_bub_ms pos )
{
    return ccb::domains::maps::coverage( g->runtime().current_map(),  pos ) >= 50;
}

} // namespace ccb::internal::character_split
