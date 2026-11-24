#pragma once
#ifndef CATA_SRC_SIM_CRAFTING_CRAFT_OPS_H
#define CATA_SRC_SIM_CRAFTING_CRAFT_OPS_H

#include <optional>
#include <string>
#include <vector>

#include "core/arch_layer.h"
#include "protocol/handles.h"
#include "protocol/play_commands.h"
#include "protocol/ui_model.h"
#include "protocol/world_view.h"

namespace ccb::sim::crafting
{

struct craft_op_result {
    core::status status;
    std::vector<protocol::world_event> events;
    std::optional<protocol::crafting_view_model> view;
};

class craft_world_iface
{
    public:
        virtual ~craft_world_iface() = default;
        virtual std::vector<protocol::craft_recipe_view> list_recipes(
            protocol::actor_handle actor ) const = 0;
        virtual bool start_or_run_craft( protocol::actor_handle actor,
                                         const std::string &recipe_id,
                                         int batch,
                                         std::string &out_error ) = 0;
};

craft_op_result execute_craft_command( const protocol::play_command_envelope &cmd,
                                       craft_world_iface &world );

} // namespace ccb::sim::crafting

#endif // CATA_SRC_SIM_CRAFTING_CRAFT_OPS_H
