#pragma once
#ifndef CATA_SRC_PROTOCOL_PLAY_COMMANDS_H
#define CATA_SRC_PROTOCOL_PLAY_COMMANDS_H

#include <cstdint>
#include <string>
#include <variant>

#include "protocol/commands.h"
#include "protocol/handles.h"

namespace ccb::protocol
{

struct move_rel_cmd {
    int dx = 0;
    int dy = 0;
    int dz = 0;
};

struct interact_tile_cmd {
    world_coord target;
};

struct pickup_items_cmd {
    world_coord source;
    std::string item_id;
    int count = 1;
};

struct drop_item_cmd {
    std::string item_id;
    int count = 1;
};

struct wear_item_cmd {
    std::string item_id;
    bool wear = true;
};

struct wield_item_cmd {
    std::string item_id;
};

struct use_item_cmd {
    std::string item_id;
    world_target target;
};

struct melee_attack_cmd {
    world_coord target;
    std::string technique_id;
};

struct fire_weapon_cmd {
    world_coord target;
    int burst = 1;
};

struct throw_item_cmd {
    std::string item_id;
    world_coord target;
};

struct craft_recipe_cmd {
    std::string recipe_id;
    int batch = 1;
};

struct dialogue_select_cmd {
    std::uint64_t session_id = 0;
    int response_index = 0;
};

using play_command_payload = std::variant <
                             move_rel_cmd,
                             interact_tile_cmd,
                             pickup_items_cmd,
                             drop_item_cmd,
                             wear_item_cmd,
                             wield_item_cmd,
                             use_item_cmd,
                             melee_attack_cmd,
                             fire_weapon_cmd,
                             throw_item_cmd,
                             craft_recipe_cmd,
                             dialogue_select_cmd >;

struct play_command_envelope {
    std::uint64_t sequence = 0;
    actor_handle actor;
    command_authority authority = command_authority::player;
    play_command_payload payload;
};

} // namespace ccb::protocol

#endif // CATA_SRC_PROTOCOL_PLAY_COMMANDS_H
