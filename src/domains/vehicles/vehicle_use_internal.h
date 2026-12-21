#pragma once
#ifndef CATA_SRC_VEHICLE_USE_INTERNAL_H
#define CATA_SRC_VEHICLE_USE_INTERNAL_H

#include "domains/systems/type_id.h" // IWYU pragma: export
#include "core/character_fwd.h" // IWYU pragma: export
#include "core/map_fwd.h" // IWYU pragma: export
#include "core/vehicle_fwd.h" // IWYU pragma: export
#include "domains/systems/coordinates.h" // IWYU pragma: export

class veh_menu;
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

#endif // CATA_SRC_VEHICLE_USE_INTERNAL_H
