#pragma once
#ifndef CATA_SRC_LEGACY_FRONTENDS_INPUT_ACTION_DISPATCH_H
#define CATA_SRC_LEGACY_FRONTENDS_INPUT_ACTION_DISPATCH_H

#include <optional>
#include <vector>

#include "domains/game/action.h"
#include "domains/systems/coordinates.h"
#include "domains/items/item_location.h"

class Character;
class game;
class map;

namespace ccb::internal::combat_split
{

// Returns std::nullopt if not handled by the MP non-private helper.
std::optional<bool> do_regular_action_client_mp_common( game &g_inst, action_id &act,
        Character &player_character );
// Returns std::nullopt if not handled by combat/inventory helper.
std::optional<bool> do_regular_action_items_and_combat( game &g_inst, action_id &act,
        Character &player_character, item_location weapon, map &here );
// Returns std::nullopt if not handled by toggles/misc helper.
std::optional<bool> do_regular_action_toggles_and_system( game &g_inst, action_id &act,
        Character &player_character, map &here );
// Returns true if the caller (do_regular_action) should return true early due to guard invalidation.
bool run_avatar_walk_action( action_id &act, Character &player_character, map &here,
                             int desired_move_mode_cost, const item_location &weapon,
                             bool auto_travel_mode,
                             std::vector<tripoint_bub_ms> &destination_preview );

} // namespace ccb::internal::combat_split

#endif // CATA_SRC_LEGACY_FRONTENDS_INPUT_ACTION_DISPATCH_H
