#pragma once
#ifndef CATA_SRC_SIM_COMBAT_COMBAT_OPS_H
#define CATA_SRC_SIM_COMBAT_COMBAT_OPS_H

#include <optional>
#include <string>
#include <vector>

#include "core/arch_layer.h"
#include "protocol/handles.h"
#include "protocol/play_commands.h"
#include "protocol/world_view.h"
#include "sim/creatures/body/creature_body_port.h"

namespace ccb::sim::combat
{

struct combat_op_result {
    core::status status;
    std::vector<protocol::world_event> events;
};

struct attack_resolution_info {
    bool hit = false;
    int raw_damage = 0;
    protocol::entity_handle defender;
    protocol::world_coord defender_pos;
    std::string preferred_part;
    std::string failure_reason;
};

class combat_world_iface
{
    public:
        virtual ~combat_world_iface() = default;
        virtual std::optional<protocol::world_coord> actor_pos(
            protocol::actor_handle actor ) const = 0;
        virtual attack_resolution_info resolve_melee(
            protocol::actor_handle actor,
            const protocol::world_coord &target,
            const std::string &technique_id ) = 0;
        virtual attack_resolution_info resolve_fire(
            protocol::actor_handle actor,
            const protocol::world_coord &target,
            int burst ) = 0;
        virtual attack_resolution_info resolve_throw(
            protocol::actor_handle actor,
            const std::string &item_id,
            const protocol::world_coord &target ) = 0;
};

combat_op_result execute_combat_command(
    const protocol::play_command_envelope &cmd,
    combat_world_iface &combat_world,
    body::creature_body_iface &body_port );

} // namespace ccb::sim::combat

#endif // CATA_SRC_SIM_COMBAT_COMBAT_OPS_H
