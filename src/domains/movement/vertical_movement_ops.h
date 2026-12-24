#pragma once
#ifndef CATA_SRC_DOMAINS_MOVEMENT_VERTICAL_MOVEMENT_OPS_H
#define CATA_SRC_DOMAINS_MOVEMENT_VERTICAL_MOVEMENT_OPS_H

#include <cstdint>
#include <optional>
#include <vector>

#include "domains/systems/coordinates.h"
#include "domains/systems/memory_fast.h"
#include "domains/systems/type_id.h"

class Character;
class character_action_guard;
class creature_tracker;
class map;
class monster;
namespace ccb::sim
{
class WorldMutationLog;
}

namespace ccb::domains::movement
{
// Move one traced fall segment with normal movement hooks, without starting a nested fall.
void move_falling_character( Character &who, int movez );
}

namespace ccb::domains::movement::detail
{
bool prepare_vertical_descent_or_reject( Character &who, map &here, const tripoint_bub_ms &pos,
        int movez, bool force, bool has_vehicle_stairs, bool wall_cling,
        bool &climbing, climbing_aid_id &climbing_aid, int &move_cost );
bool apply_vertical_destination( Character &who, map &here,
                                 const tripoint_abs_ms &old_abs_pos,
                                 const tripoint_abs_ms &destination, bool force,
                                 ccb::sim::WorldMutationLog *log );
void finalize_vertical_landing( Character &who, map &here, creature_tracker &creatures,
                                const tripoint_abs_ms &old_abs_pos,
                                const tripoint_abs_ms &destination, int movez,
                                bool rope_ladder, bool has_vehicle_stairs, int64_t deck_vehicle_uid,
                                const std::vector<shared_ptr_fast<monster>> &monsters_following,
                                const std::optional<tripoint_rel_ms> &push_dir,
                                const character_action_guard &lifetime, bool resolve_gravity );
} // namespace ccb::domains::movement::detail
#endif
