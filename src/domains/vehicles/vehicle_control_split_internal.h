#pragma once
#ifndef CATA_SRC_VEHICLE_CONTROL_SPLIT_INTERNAL_H
#define CATA_SRC_VEHICLE_CONTROL_SPLIT_INTERNAL_H

#include <optional> // IWYU pragma: export
#include <string> // IWYU pragma: export

#include "domains/systems/coordinates.h" // IWYU pragma: export
#include "core/map_fwd.h" // IWYU pragma: export
#include "item.h" // IWYU pragma: export
#include "domains/map/map.h" // IWYU pragma: export
#include "domains/npc/npc.h" // IWYU pragma: export
#include "domains/vehicles/vehicle.h" // IWYU pragma: export

class Character;
class vehicle;

namespace ccb::internal::vehicle_control_split
{

bool autopilot_action( const std::string &action );
std::optional<tripoint_abs_ms> vehicle_access_point( const Character &who, map &here,
        const vehicle &target );

} // namespace ccb::internal::vehicle_control_split

#endif // CATA_SRC_VEHICLE_CONTROL_SPLIT_INTERNAL_H
