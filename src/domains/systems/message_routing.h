#pragma once
#ifndef CATA_SRC_MESSAGE_ROUTING_H
#define CATA_SRC_MESSAGE_ROUTING_H

#include <cstddef>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "domains/systems/enums.h"
#include "domains/character/player_identity.h"

namespace ccb::sim
{
class WorldRuntime;
} // namespace ccb::sim

namespace ccb::sim::messages
{
// An observer description remains in the local log, but must not be relayed
// back to the player who already received its first-person counterpart.
void observer( const WorldRuntime *world, const game_message_params &params, std::string message,
               const std::optional<player_id> &owner );
std::vector<std::pair<std::string, std::string>> recent_for_player(
            const WorldRuntime *world, size_t count, const player_id &recipient );
} // namespace ccb::sim::messages

#endif // CATA_SRC_MESSAGE_ROUTING_H
