#pragma once
#ifndef CATA_SRC_VEHICLE_USE_SPLIT_INTERNAL_H
#define CATA_SRC_VEHICLE_USE_SPLIT_INTERNAL_H

#include "domains/systems/type_id.h" // IWYU pragma: export
#include "domains/character/character.h" // IWYU pragma: export
#include "item.h" // IWYU pragma: export
#include "domains/map/map.h" // IWYU pragma: export
#include "domains/vehicles/vehicle.h" // IWYU pragma: export

namespace ccb::internal::vehicle_use_split
{
const ammotype &ammo_battery_id();
const itype_id &fuel_type_battery_id();
const itype_id &fuel_type_muscle_id();
} // namespace ccb::internal::vehicle_use_split

#endif // CATA_SRC_VEHICLE_USE_SPLIT_INTERNAL_H
