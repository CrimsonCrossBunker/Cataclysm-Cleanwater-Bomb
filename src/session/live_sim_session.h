#pragma once
#ifndef CATA_SRC_SESSION_LIVE_SIM_SESSION_H
#define CATA_SRC_SESSION_LIVE_SIM_SESSION_H

#include <cstdint>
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
#include "session/command_router.h"
#include "session/live_play_adapters.h"
#include "session/live_world_adapter.h"
#include "sim/control/player_control_modes.h"
#include "sim/session/sim_session.h"
#include "sim/world/zeus_executor.h"

namespace ccb::sim
{
class CommandDispatcher;
class WorldRuntime;
} // namespace ccb::sim

namespace ccb::session
{

struct step_turns_result {
    core::status status;
    int turns_stepped = 0;
    int turn_before = 0;
    int turn_after = 0;
    bool game_over = false;
};

/**
 * L2 live-world wrapper binding ccb::sim::sim_session to live Cataclysm adapters,
 * headless turn stepping, scripted UI prompt hooks, and active_controller() mirroring.
 */
class live_sim_session
{
    public:
        live_sim_session();

        void sync();
        void reset();

        sim::sim_session &core() noexcept {
            return core_;
        }
        const sim::sim_session &core() const noexcept {
            return core_;
        }

        const live_world_adapter &world() const noexcept {
            return world_;
        }

        sim::player_control_modes &controller() noexcept {
            return core_.controller();
        }
        const sim::player_control_modes &controller() const noexcept {
            return core_.controller();
        }

        sim::zeus_executor &executor() noexcept {
            return core_.executor();
        }
        const sim::zeus_executor &executor() const noexcept {
            return core_.executor();
        }

        core::status submit_control( const protocol::control_command_envelope &cmd );
        core::status restore_primary( std::uint64_t seq, protocol::command_authority auth );

        dispatch_result submit_play( const protocol::play_command_envelope &cmd,
                                     choice_resolver_fn choice_resolver = {} );
        dispatch_result submit_play( const protocol::play_command_envelope &cmd,
                                     sim::WorldRuntime &runtime,
                                     sim::CommandDispatcher &dispatcher,
                                     choice_resolver_fn choice_resolver = {} );
        dispatch_result start_dialogue( protocol::actor_handle actor,
                                        std::int64_t preferred_npc_id );

        sim::zeus_exec_result submit_zeus( const protocol::zeus_command_envelope &cmd );
        core::status inspect_target( const protocol::world_target &target,
                                     protocol::inspect_snapshot &out_snapshot );

        protocol::world_view_snapshot capture_world_view( int radius = 8 );
        step_turns_result step_turns( int turns, bool process_activities = true );

        bool resolve_prompt( const protocol::prompt_response &resp );
        protocol::ui_panel_state read_ui_state() const;
        std::vector<protocol::world_event> drain_events();

    private:
        void mirror_active_controller() const;

        sim::sim_session core_;
        live_world_adapter world_;
};

live_sim_session &shared_live_sim_session();

} // namespace ccb::session

#endif // CATA_SRC_SESSION_LIVE_SIM_SESSION_H
