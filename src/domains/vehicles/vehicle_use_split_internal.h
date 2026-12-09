#pragma once
#ifndef CATA_SRC_VEHICLE_USE_SPLIT_INTERNAL_H
#define CATA_SRC_VEHICLE_USE_SPLIT_INTERNAL_H

#include "domains/systems/type_id.h" // IWYU pragma: export
#include "domains/character/character.h" // IWYU pragma: export
#include "item.h" // IWYU pragma: export
#include "domains/map/map.h" // IWYU pragma: export
#include "domains/vehicles/vehicle.h" // IWYU pragma: export

struct veh_menu;
class vpart_position;

namespace ccb::internal::vehicle_use_split
{
const ammotype &ammo_battery_id();
const itype_id &fuel_type_battery_id();
const itype_id &fuel_type_muscle_id();
void add_vehicle_board_seat_menu( vehicle &veh_self, veh_menu &menu, map *here,
                                  const vpart_position &vp, const tripoint_bub_ms &vppos,
                                  Character &player_character, bool player_inside );
void add_vehicle_hood_menu( vehicle &veh_self, veh_menu &menu, map *here,
                            Character &player_character );
void add_vehicle_door_locks_menu( vehicle &veh_self, veh_menu &menu, map *here,
                                  const tripoint_bub_ms &p, Character &player_character );
} // namespace ccb::internal::vehicle_use_split

#endif // CATA_SRC_VEHICLE_USE_SPLIT_INTERNAL_H
