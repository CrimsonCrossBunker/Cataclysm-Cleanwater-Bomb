#pragma once
#ifndef CATA_SRC_DO_TURN_SPLIT_INTERNAL_H
#define CATA_SRC_DO_TURN_SPLIT_INTERNAL_H

#include "domains/map/map.h" // IWYU pragma: export
#include "domains/npc/npc.h" // IWYU pragma: export
#include "domains/vehicles/vehicle.h" // IWYU pragma: export

class Character;
namespace ccb::sim
{
class WorldRuntime;
} // namespace ccb::sim

namespace do_turn_detail
{
void update_character_environment( Character &u, const ccb::sim::WorldRuntime &wr );
void monmove( ccb::sim::WorldRuntime &wr, Character &u );
void overmap_npc_move( ccb::sim::WorldRuntime &wr, const Character &u );
} // namespace do_turn_detail

#endif // CATA_SRC_DO_TURN_SPLIT_INTERNAL_H
