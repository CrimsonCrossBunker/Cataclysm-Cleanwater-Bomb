#pragma once
#ifndef CATA_SRC_SIM_MAP_TILE_OPS_H
#define CATA_SRC_SIM_MAP_TILE_OPS_H

#include <optional>
#include <string>
#include <vector>

#include "core/arch_layer.h"
#include "protocol/handles.h"
#include "protocol/play_commands.h"
#include "protocol/world_view.h"

namespace ccb::sim::map_ops
{

struct tile_op_result {
    core::status status;
    std::vector<protocol::world_event> events;
};

class map_world_iface
{
    public:
        virtual ~map_world_iface() = default;
        virtual std::optional<protocol::world_coord> actor_pos(
            protocol::actor_handle actor ) const = 0;
        virtual bool move_actor_rel( protocol::actor_handle actor, int dx, int dy, int dz,
                                     protocol::world_coord &out_new_pos,
                                     std::string &out_error ) = 0;
        virtual bool interact_tile( protocol::actor_handle actor,
                                    const protocol::world_coord &target,
                                    std::string &out_desc,
                                    std::string &out_error ) = 0;
};

tile_op_result execute_map_command( const protocol::play_command_envelope &cmd,
                                    map_world_iface &world );

} // namespace ccb::sim::map_ops

#endif // CATA_SRC_SIM_MAP_TILE_OPS_H
