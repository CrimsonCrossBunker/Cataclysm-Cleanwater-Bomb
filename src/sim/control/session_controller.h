#pragma once
#ifndef CATA_SRC_SIM_CONTROL_SESSION_CONTROLLER_H
#define CATA_SRC_SIM_CONTROL_SESSION_CONTROLLER_H

#include <cstdint>

#include "core/arch_layer.h"
#include "protocol/commands.h"
#include "protocol/handles.h"
#include "sim/control/controller_state.h"
#include "sim/control/prompt_queue.h"
#include "sim/world/sim_world_iface.h"

namespace ccb::sim
{

class session_controller
{
    public:
        void bind_primary_actor( protocol::actor_handle primary );

        protocol::actor_handle primary_actor() const noexcept {
            return primary_actor_;
        }

        core::status apply( const protocol::control_command_envelope &cmd,
                            const sim_world_iface &world );
        core::status restore_primary( std::uint64_t seq, protocol::command_authority auth,
                                      const sim_world_iface &world );

        protocol::world_coord effective_view_center( const sim_world_iface &world ) const;

        int effective_view_radius() const noexcept {
            return state_.observer_radius();
        }

        const controller_state &state() const noexcept {
            return state_;
        }

        prompt_queue &prompts() noexcept {
            return prompts_;
        }

        const prompt_queue &prompts() const noexcept {
            return prompts_;
        }

    private:
        controller_state state_;
        prompt_queue prompts_;
        protocol::actor_handle primary_actor_;
};

} // namespace ccb::sim

#endif // CATA_SRC_SIM_CONTROL_SESSION_CONTROLLER_H
