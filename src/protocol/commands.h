#pragma once
#ifndef CATA_SRC_PROTOCOL_COMMANDS_H
#define CATA_SRC_PROTOCOL_COMMANDS_H

#include <cstdint>
#include <variant>

#include "protocol/handles.h"

namespace ccb::protocol
{

enum class controller_mode : std::uint8_t {
    attached_actor = 0,
    zeus_observer
};

enum class command_authority : std::uint8_t {
    player = 0,
    zeus_gm,
    script_director,
    dev_mcp
};

struct possess_actor_cmd {
    actor_handle target;
};

struct release_actor_cmd {
    world_coord observer_origin;
    int view_radius = 24;
};

struct move_observer_cmd {
    world_coord destination;
    int view_radius = 24;
};

using control_command_payload =
    std::variant<possess_actor_cmd, release_actor_cmd, move_observer_cmd>;

struct control_command_envelope {
    std::uint64_t sequence = 0;
    command_authority authority = command_authority::player;
    control_command_payload payload;
};

} // namespace ccb::protocol

#endif // CATA_SRC_PROTOCOL_COMMANDS_H
