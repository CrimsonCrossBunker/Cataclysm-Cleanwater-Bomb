#pragma once
#ifndef CATA_SRC_MONMOVE_INTERNAL_H
#define CATA_SRC_MONMOVE_INTERNAL_H

#include "domains/creatures/monster_motion_profile.h" // IWYU pragma: export
#include "sim/world/world_runtime.h" // IWYU pragma: export
#include "domains/creatures/creature.h" // IWYU pragma: export

class Creature;
class map;

namespace ccb::internal::monmove_split
{
map &target_map( const Creature &who );
inline monster_motion_profile::frame *active_profile( const Creature &who )
{
    return who.world() != nullptr ? who.world()->active_monster_motion_profile() : nullptr;
}
} // namespace ccb::internal::monmove_split

#endif // CATA_SRC_MONMOVE_INTERNAL_H
