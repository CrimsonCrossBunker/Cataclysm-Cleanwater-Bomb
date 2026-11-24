#pragma once
#ifndef CATA_SRC_SIM_CREATURES_DIALOGUE_OPS_H
#define CATA_SRC_SIM_CREATURES_DIALOGUE_OPS_H

#include <cstdint>
#include <optional>
#include <string>

#include "core/arch_layer.h"
#include "protocol/handles.h"
#include "protocol/play_commands.h"
#include "protocol/ui_model.h"

namespace ccb::sim::creatures
{

struct dialogue_op_result {
    core::status status;
    std::optional<protocol::dialogue_view_model> view;
};

class dialogue_world_iface
{
    public:
        virtual ~dialogue_world_iface() = default;
        virtual std::optional<protocol::dialogue_view_model> advance_dialogue(
            protocol::actor_handle actor,
            std::uint64_t session_id,
            int response_index,
            std::string &out_error ) = 0;
};

dialogue_op_result execute_dialogue_command(
    const protocol::play_command_envelope &cmd,
    dialogue_world_iface &world );

} // namespace ccb::sim::creatures

#endif // CATA_SRC_SIM_CREATURES_DIALOGUE_OPS_H
