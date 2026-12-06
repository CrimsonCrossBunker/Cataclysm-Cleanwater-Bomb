#include "domains/systems/coordinates.h"
#include "domains/dialogue/talker_zone.h"
#include "domains/map/clzones.h"

tripoint_abs_ms talker_zone_const::pos_abs() const
{
    return me_zone_const->get_start_point();
}

