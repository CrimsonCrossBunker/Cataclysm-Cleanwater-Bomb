#pragma once
#ifndef CATA_SRC_DOMAINS_MOVEMENT_VERTICAL_MOVEMENT_INTERNAL_H
#define CATA_SRC_DOMAINS_MOVEMENT_VERTICAL_MOVEMENT_INTERNAL_H

#include "domains/map/map.h" // IWYU pragma: export
#include "domains/vehicles/vehicle.h" // IWYU pragma: export

class Character;
class Creature;
class map;
struct vertical_move_selection;

namespace ccb::internal::vertical_movement_split
{

bool is_yieldable_stair_occupant( const Creature &blocker );
bool execute_ledge_move( Character &who, map &here, const vertical_move_selection &choice );

} // namespace ccb::internal::vertical_movement_split

#endif // CATA_SRC_DOMAINS_MOVEMENT_VERTICAL_MOVEMENT_INTERNAL_H
