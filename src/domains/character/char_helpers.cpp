#include "domains/character/character_internal.h"

#include "coordinates.h"
#include "map.h"
#include "domains/map/map_vision_ops.h"

namespace ccb::internal::character_split
{

bool is_obstacle( const map &here, tripoint_bub_ms pos )
{
    return ccb::domains::maps::coverage( here, pos ) >= 50;
}

} // namespace ccb::internal::character_split
