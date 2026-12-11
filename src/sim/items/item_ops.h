#pragma once
#ifndef CATA_SRC_SIM_ITEMS_ITEM_OPS_H
#define CATA_SRC_SIM_ITEMS_ITEM_OPS_H

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "core/arch_layer.h"
#include "protocol/handles.h"
#include "protocol/play_commands.h"
#include "protocol/world_view.h"
#include "sim/control/prompt_queue.h"

namespace ccb::sim::items
{

struct item_op_result {
    core::status status;
    std::vector<protocol::world_event> events;
    std::uint64_t prompt_id = 0;
};

class item_world_iface
{
    public:
        virtual ~item_world_iface() = default;
        virtual std::optional<protocol::world_coord> actor_pos(
            protocol::actor_handle actor ) const = 0;
        virtual bool pickup_item( protocol::actor_handle actor,
                                  const protocol::world_coord &source,
                                  const std::string &item_id,
                                  int count,
                                  std::string &out_error ) = 0;
        virtual bool drop_item( protocol::actor_handle actor,
                                const std::string &item_id,
                                int count,
                                std::string &out_error ) = 0;
        virtual bool wear_item( protocol::actor_handle actor,
                                const std::string &item_id,
                                bool wear,
                                std::string &out_error ) = 0;
        virtual bool wield_item( protocol::actor_handle actor,
                                 const std::string &item_id,
                                 std::string &out_error ) = 0;
        virtual bool use_item( protocol::actor_handle actor,
                               const std::string &item_id,
                               const protocol::world_target &target,
                               std::string &out_error ) = 0;
};

item_op_result execute_item_command( const protocol::play_command_envelope &cmd,
                                     item_world_iface &world,
                                     prompt_queue &prompts );

} // namespace ccb::sim::items

#endif // CATA_SRC_SIM_ITEMS_ITEM_OPS_H
