#pragma once
#ifndef CATA_SRC_SESSION_COMMAND_ROUTER_H
#define CATA_SRC_SESSION_COMMAND_ROUTER_H

#include <cstdint>
#include <optional>
#include <vector>

#include "core/arch_layer.h"
#include "protocol/play_commands.h"
#include "protocol/ui_model.h"
#include "protocol/world_view.h"
#include "sim/combat/combat_ops.h"
#include "sim/control/prompt_queue.h"
#include "sim/crafting/craft_ops.h"
#include "sim/creatures/body/creature_body_port.h"
#include "sim/creatures/dialogue_ops.h"
#include "sim/items/item_ops.h"
#include "sim/map/tile_ops.h"

namespace ccb::session
{

struct dispatch_result {
    core::status status;
    std::vector<protocol::world_event> events;
    std::uint64_t prompt_id = 0;
    std::optional<protocol::crafting_view_model> crafting_view;
    std::optional<protocol::dialogue_view_model> dialogue_view;
};

struct router_deps {
    sim::items::item_world_iface &items;
    sim::combat::combat_world_iface &combat;
    sim::body::creature_body_iface &body;
    sim::map_ops::map_world_iface &map_ops;
    sim::crafting::craft_world_iface &crafting;
    sim::creatures::dialogue_world_iface &dialogue;
    sim::prompt_queue &prompts;
};

dispatch_result dispatch_play( const protocol::play_command_envelope &cmd, router_deps &deps );

} // namespace ccb::session

#endif // CATA_SRC_SESSION_COMMAND_ROUTER_H
