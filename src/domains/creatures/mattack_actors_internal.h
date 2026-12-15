#pragma once
#ifndef CATA_SRC_MATTACK_ACTORS_INTERNAL_H
#define CATA_SRC_MATTACK_ACTORS_INTERNAL_H

#include "domains/systems/type_id.h" // IWYU pragma: export
#include "domains/character/character.h" // IWYU pragma: export
#include "item.h" // IWYU pragma: export
#include "domains/map/map.h" // IWYU pragma: export
#include "domains/vehicles/vehicle.h" // IWYU pragma: export

class Creature;
class map;

namespace ccb::internal::mattack_actors_split
{
map &target_map( const Creature &who );
const efftype_id &effect_grabbing_id();
const efftype_id &effect_null_id();
} // namespace ccb::internal::mattack_actors_split

#endif // CATA_SRC_MATTACK_ACTORS_INTERNAL_H
