#pragma once
#ifndef CATA_SRC_SESSION_LIVE_WORLD_ADAPTER_H
#define CATA_SRC_SESSION_LIVE_WORLD_ADAPTER_H

#include <cstdint>
#include <optional>
#include <vector>

#include "sim/control/player_control_modes.h"
#include "sim/world/sim_world_iface.h"

namespace ccb::sim
{
class WorldRuntime;
} // namespace ccb::sim

namespace ccb::session
{

class live_world_adapter final : public sim::sim_world_iface
{
    public:
        live_world_adapter() noexcept = default;
        explicit live_world_adapter( sim::WorldRuntime *runtime ) noexcept : runtime_( runtime ) {}

        void bind_runtime( sim::WorldRuntime *runtime ) noexcept {
            runtime_ = runtime;
        }
        sim::WorldRuntime *bound_runtime() const noexcept {
            return runtime_;
        }

        std::int64_t current_turn() const override;
        bool actor_exists( protocol::actor_handle handle ) const override;
        std::optional<protocol::world_coord> actor_position(
            protocol::actor_handle handle ) const override;
        std::vector<sim::actor_summary> list_actors_near(
            protocol::world_coord origin, int radius ) const override;

    private:
        sim::WorldRuntime *runtime_ = nullptr;
};

sim::player_control_modes &active_controller();
void reset_active_controller();
void sync_active_controller_with_world( sim::WorldRuntime *world_runtime,
        const live_world_adapter &world );
// STEP3-LEGACY-WRAPPER
void sync_active_controller_with_world( const live_world_adapter &world );

} // namespace ccb::session

#endif // CATA_SRC_SESSION_LIVE_WORLD_ADAPTER_H
