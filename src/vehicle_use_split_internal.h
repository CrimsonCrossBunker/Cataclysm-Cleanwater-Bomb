#pragma once
#ifndef CATA_SRC_VEHICLE_USE_SPLIT_INTERNAL_H
#define CATA_SRC_VEHICLE_USE_SPLIT_INTERNAL_H

#include "type_id.h"
#include "character.h" // IWYU pragma: export
#include "item.h" // IWYU pragma: export
#include "map.h" // IWYU pragma: export
#include "vehicle.h" // IWYU pragma: export

namespace ccb::internal::vehicle_use_split
{
const ammotype &ammo_battery_id();
const itype_id &fuel_type_battery_id();
const itype_id &fuel_type_muscle_id();
} // namespace ccb::internal::vehicle_use_split

#endif // CATA_SRC_VEHICLE_USE_SPLIT_INTERNAL_H
