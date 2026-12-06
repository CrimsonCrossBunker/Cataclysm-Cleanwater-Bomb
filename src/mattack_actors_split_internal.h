#pragma once

#include "type_id.h"
#include "character.h" // IWYU pragma: export
#include "item.h" // IWYU pragma: export
#include "map.h" // IWYU pragma: export
#include "vehicle.h" // IWYU pragma: export

class Creature;
class map;

namespace ccb::internal::mattack_actors_split
{
map &target_map( const Creature &who );
const efftype_id &effect_grabbing_id();
const efftype_id &effect_null_id();
} // namespace ccb::internal::mattack_actors_split
