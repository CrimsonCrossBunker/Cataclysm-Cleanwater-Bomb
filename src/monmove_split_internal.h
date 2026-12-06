#pragma once
#ifndef CATA_SRC_MONMOVE_SPLIT_INTERNAL_H
#define CATA_SRC_MONMOVE_SPLIT_INTERNAL_H

#include "map.h" // IWYU pragma: export
#include "npc.h" // IWYU pragma: export
#include "vehicle.h" // IWYU pragma: export

class Creature;
class map;

namespace ccb::internal::monmove_split
{
map &target_map( const Creature &who );
} // namespace ccb::internal::monmove_split

#endif // CATA_SRC_MONMOVE_SPLIT_INTERNAL_H
