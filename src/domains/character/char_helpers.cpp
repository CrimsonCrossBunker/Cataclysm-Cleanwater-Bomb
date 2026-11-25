#include "domains/character/character_internal.h"

#include "coordinates.h"
#include "current_map.h"
#include "map.h"

namespace ccb::internal::character_split
{

bool is_obstacle( tripoint_bub_ms pos )
{
    return get_map().coverage( pos ) >= 50;
}

} // namespace ccb::internal::character_split
