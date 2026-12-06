#pragma once
#ifndef CATA_SRC_VEHICLE_CONTROL_SPLIT_INTERNAL_H
#define CATA_SRC_VEHICLE_CONTROL_SPLIT_INTERNAL_H

#include <optional>
#include <string>

#include "coordinates.h"
#include "core/map_fwd.h"
#include "item.h" // IWYU pragma: export
#include "map.h" // IWYU pragma: export
#include "npc.h" // IWYU pragma: export
#include "vehicle.h" // IWYU pragma: export

class Character;
class vehicle;

namespace ccb::internal::vehicle_control_split
{

bool autopilot_action( const std::string &action );
std::optional<tripoint_abs_ms> vehicle_access_point( const Character &who, map &here,
        const vehicle &target );

} // namespace ccb::internal::vehicle_control_split

#endif // CATA_SRC_VEHICLE_CONTROL_SPLIT_INTERNAL_H
