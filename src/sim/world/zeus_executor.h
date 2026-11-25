#pragma once
#ifndef CATA_SRC_SIM_WORLD_ZEUS_EXECUTOR_H
#define CATA_SRC_SIM_WORLD_ZEUS_EXECUTOR_H

#include <cstddef>
#include <string>
#include <vector>

#include "core/arch_layer.h"
#include "protocol/handles.h"
#include "protocol/zeus_commands.h"
#include "sim/inspect/inspector.h"
#include "sim/world/undo_stack.h"

namespace ccb::sim
{

struct zeus_spawn_result {
    bool ok = false;
    std::vector<protocol::entity_handle> spawned;
    std::string error;
};

struct zeus_exec_result {
    core::status status;
    std::size_t affected = 0;
    std::vector<protocol::entity_handle> spawned;
    std::string exported_lua;
};

class zeus_world_iface
{
    public:
        virtual ~zeus_world_iface() = default;
        virtual zeus_spawn_result spawn_entity( const protocol::spawn_entity_cmd &cmd ) = 0;
        virtual core::status delete_entity( const protocol::world_target &target, int radius ) = 0;
        virtual core::status teleport_entity( const protocol::world_target &target,
                                              const protocol::world_coord &destination,
                                              protocol::world_coord &out_previous_pos ) = 0;
        virtual bool read_tile( const protocol::world_coord &pos,
                                std::string &out_terrain_id,
                                std::string &out_furniture_id ) const = 0;
        virtual core::status write_tile( const protocol::world_coord &pos,
                                         const std::string &terrain_id,
                                         const std::string &furniture_id ) = 0;
        virtual core::status set_ai_order( const protocol::set_ai_order_cmd &cmd ) = 0;
        virtual core::status set_environment( const protocol::set_environment_cmd &cmd ) = 0;
};

class zeus_executor
{
    public:
        explicit zeus_executor( std::size_t max_undo_depth = 64 );

        zeus_exec_result execute( const protocol::zeus_command_envelope &cmd,
                                  zeus_world_iface &world,
                                  inspect_target_iface *inspect_backend = nullptr );

        std::size_t undo_depth() const noexcept {
            return history_.undo_depth();
        }
        std::size_t redo_depth() const noexcept {
            return history_.redo_depth();
        }
        void clear_history() {
            history_.clear();
        }

    private:
        undo_stack history_;
        inspect_engine inspector_;
};

} // namespace ccb::sim

#endif // CATA_SRC_SIM_WORLD_ZEUS_EXECUTOR_H
