#pragma once
#ifndef CATA_SRC_VEHICLE_CONTROL_INTERNAL_H
#define CATA_SRC_VEHICLE_CONTROL_INTERNAL_H

#include <optional> // IWYU pragma: export
#include <string> // IWYU pragma: export

#include "domains/systems/coordinates.h" // IWYU pragma: export
#include "core/map_fwd.h" // IWYU pragma: export
#include "core/character_fwd.h" // IWYU pragma: export
#include "core/item_fwd.h" // IWYU pragma: export
#include "core/vehicle_fwd.h" // IWYU pragma: export
#include "domains/vehicles/vehicle_control.h" // IWYU pragma: export

class Character;
class vehicle;

namespace ccb::internal::vehicle_control_split
{

bool autopilot_action( const std::string &action );
bool transmission_mode_action( const std::string &action );
std::optional<tripoint_abs_ms> vehicle_access_point( const Character &who, map &here,
        const vehicle &target );
bool valid_vehicle_management( Character &who, map &here, vehicle &target,
                               const tripoint_abs_ms &position,
                               const vehicle_management_selection &choice, int part );
std::optional<vehicle_control_selection> query_vehicle_transmission_mode( Character &who,
        map &here, vehicle &target, const tripoint_abs_ms &position,
        const item_location *remote_source );

} // namespace ccb::internal::vehicle_control_split

#endif // CATA_SRC_VEHICLE_CONTROL_INTERNAL_H
