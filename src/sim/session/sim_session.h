#pragma once
#ifndef CATA_SRC_SIM_SESSION_SIM_SESSION_H
#define CATA_SRC_SIM_SESSION_SIM_SESSION_H

#include <cstddef>
#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <vector>

#include "core/arch_layer.h"
#include "protocol/commands.h"
#include "protocol/handles.h"
#include "protocol/inspect_schema.h"
#include "protocol/play_commands.h"
#include "protocol/ui_model.h"
#include "protocol/world_view.h"
#include "protocol/zeus_commands.h"
#include "sim/control/player_control_modes.h"
#include "sim/control/prompt_queue.h"
#include "sim/inspect/inspector.h"
#include "sim/world/sim_world_iface.h"
#include "sim/world/zeus_executor.h"

namespace ccb::sim
{

/**
 * Pure L1 non-interactive session kernel coordinating controller authority, prompt gating,
 * play command dispatch ports, Zeus world editing, inspection, and bounded UI/event state.
 */
class sim_session
{
    public:
        using play_dispatch_fn = std::function <
                                 bool( const protocol::play_command_envelope &,
                                       prompt_queue &,
                                       std::vector<protocol::world_event> &,
                                       std::optional<protocol::crafting_view_model> &,
                                       std::optional<protocol::dialogue_view_model> &,
                                       std::string & ) >;
        using step_turn_fn = std::function<core::status()>;
        using snapshot_world_view_fn = std::function <
                                       protocol::world_view_snapshot( const player_control_modes &, int ) >;

        explicit sim_session( std::size_t max_event_buffer = 256,
                              std::size_t max_undo_depth = 64,
                              std::size_t max_recent_messages = 64 );

        void reset();

        void bind_primary_actor( protocol::actor_handle primary );

        core::status submit_control( const protocol::control_command_envelope &cmd,
                                     const sim_world_iface &world );
        core::status restore_primary( std::uint64_t seq, protocol::command_authority auth,
                                      const sim_world_iface &world );

        core::status submit_play( const protocol::play_command_envelope &cmd,
                                  const play_dispatch_fn &dispatcher );

        zeus_exec_result submit_zeus( const protocol::zeus_command_envelope &cmd,
                                      zeus_world_iface &world,
                                      inspect_target_iface *inspect_backend = nullptr );

        core::status inspect_target( const inspect_target_iface &backend,
                                     const protocol::world_target &target,
                                     protocol::inspect_snapshot &out_snapshot ) const;

        bool resolve_prompt( const protocol::prompt_response &resp );

        void push_event( protocol::world_event ev );
        std::vector<protocol::world_event> drain_events();

        void push_message( std::string msg );
        void set_inventory_view( std::optional<protocol::inventory_view_model> view );
        void set_crafting_view( std::optional<protocol::crafting_view_model> view );
        void set_dialogue_view( std::optional<protocol::dialogue_view_model> view );

        protocol::ui_panel_state read_ui_state() const;

        core::status step_if_ready( const step_turn_fn &stepper );

        protocol::world_view_snapshot snapshot_world_view(
            const snapshot_world_view_fn &snapshotter, int radius = 8 ) const;

        player_control_modes &controller() noexcept {
            return controller_;
        }
        const player_control_modes &controller() const noexcept {
            return controller_;
        }

        zeus_executor &executor() noexcept {
            return executor_;
        }
        const zeus_executor &executor() const noexcept {
            return executor_;
        }

        inspect_engine &inspector() noexcept {
            return inspector_;
        }
        const inspect_engine &inspector() const noexcept {
            return inspector_;
        }

        prompt_queue &prompts() noexcept {
            return controller_.prompts();
        }
        const prompt_queue &prompts() const noexcept {
            return controller_.prompts();
        }

    private:
        std::size_t max_event_buffer_ = 256;
        std::size_t max_undo_depth_ = 64;
        std::size_t max_recent_messages_ = 64;
        std::uint64_t next_event_seq_ = 1;

        player_control_modes controller_;
        zeus_executor executor_;
        inspect_engine inspector_;
        std::vector<protocol::world_event> events_;
        std::optional<protocol::inventory_view_model> inventory_view_;
        std::optional<protocol::crafting_view_model> crafting_view_;
        std::optional<protocol::dialogue_view_model> dialogue_view_;
        std::vector<std::string> recent_messages_;
};

} // namespace ccb::sim

#endif // CATA_SRC_SIM_SESSION_SIM_SESSION_H
