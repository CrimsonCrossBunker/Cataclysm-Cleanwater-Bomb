#pragma once
#ifndef CATA_SRC_SIM_CONTROL_PLAYER_CONTROL_MODES_H
#define CATA_SRC_SIM_CONTROL_PLAYER_CONTROL_MODES_H

#include <cstdint>

#include "core/arch_layer.h"
#include "protocol/commands.h"
#include "protocol/handles.h"
#include "sim/control/prompt_queue.h"
#include "sim/world/sim_world_iface.h"

namespace ccb::sim
{

/**
 * Pure L1 control mode state (actor attachment, Zeus observer camera, command sequence,
 * authority checks, and pending prompt gating).
 */
class player_control_modes
{
    public:
        void bind_primary_actor( protocol::actor_handle primary );

        protocol::actor_handle primary_actor() const noexcept {
            return primary_actor_;
        }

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

        int effective_view_radius() const noexcept {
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
        core::status apply( const protocol::control_command_envelope &cmd,
                            const sim_world_iface &world );
        core::status restore_primary( std::uint64_t seq, protocol::command_authority auth,
                                      const sim_world_iface &world );

        protocol::world_coord effective_view_center( const sim_world_iface &world ) const;

        prompt_queue &prompts() noexcept {
            return prompts_;
        }

        const prompt_queue &prompts() const noexcept {
            return prompts_;
        }

        void reset();

    private:
        core::status apply_impl( const protocol::control_command_envelope &cmd,
                                 const sim_world_iface *world );

        protocol::controller_mode mode_ = protocol::controller_mode::attached_actor;
        protocol::actor_handle primary_actor_;
        protocol::actor_handle attached_actor_;
        protocol::world_coord observer_pos_;
        int observer_radius_ = 24;
        std::uint64_t last_sequence_ = 0;
        prompt_queue prompts_;
};

} // namespace ccb::sim

#endif // CATA_SRC_SIM_CONTROL_PLAYER_CONTROL_MODES_H
