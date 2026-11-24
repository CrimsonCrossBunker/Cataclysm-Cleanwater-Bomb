#pragma once
#ifndef CATA_SRC_SIM_CONTROL_CONTROLLER_STATE_H
#define CATA_SRC_SIM_CONTROL_CONTROLLER_STATE_H

#include <cstdint>

#include "core/arch_layer.h"
#include "protocol/commands.h"

namespace ccb::sim
{

class controller_state
{
    public:
        protocol::controller_mode mode() const noexcept {
            return mode_;
        }

        protocol::actor_handle attached_actor() const noexcept {
            return attached_actor_;
        }

        protocol::world_coord observer_position() const noexcept {
            return observer_pos_;
        }

        int observer_radius() const noexcept {
            return observer_radius_;
        }

        std::uint64_t last_sequence() const noexcept {
            return last_sequence_;
        }

        static constexpr bool has_zeus_privilege(
            const protocol::command_authority auth ) noexcept {
            return auth == protocol::command_authority::zeus_gm ||
                   auth == protocol::command_authority::script_director ||
                   auth == protocol::command_authority::dev_mcp;
        }

        core::status apply( const protocol::control_command_envelope &cmd );

    private:
        protocol::controller_mode mode_ = protocol::controller_mode::attached_actor;
        protocol::actor_handle attached_actor_;
        protocol::world_coord observer_pos_;
        int observer_radius_ = 24;
        std::uint64_t last_sequence_ = 0;
};

} // namespace ccb::sim

#endif // CATA_SRC_SIM_CONTROL_CONTROLLER_STATE_H
