#pragma once
#ifndef CATA_SRC_SESSION_LIVE_WORLD_ADAPTER_H
#define CATA_SRC_SESSION_LIVE_WORLD_ADAPTER_H

#include <cstdint>
#include <optional>
#include <vector>

#include "sim/control/player_control_modes.h"
#include "sim/world/sim_world_iface.h"

namespace ccb::session
{

class live_world_adapter final : public sim::sim_world_iface
{
    public:
        std::int64_t current_turn() const override;
        bool actor_exists( protocol::actor_handle handle ) const override;
        std::optional<protocol::world_coord> actor_position(
            protocol::actor_handle handle ) const override;
        std::vector<sim::actor_summary> list_actors_near(
            protocol::world_coord origin, int radius ) const override;
};

sim::player_control_modes &active_controller();
void reset_active_controller();
void sync_active_controller_with_world( const live_world_adapter &world );

} // namespace ccb::session

#endif // CATA_SRC_SESSION_LIVE_WORLD_ADAPTER_H
