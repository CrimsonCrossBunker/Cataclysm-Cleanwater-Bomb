#pragma once
#ifndef CATA_SRC_SESSION_LIVE_ZEUS_ADAPTER_H
#define CATA_SRC_SESSION_LIVE_ZEUS_ADAPTER_H

#include "protocol/world_view.h"
#include "sim/control/player_control_modes.h"
#include "sim/creatures/ai_orders.h"
#include "sim/inspect/inspector.h"
#include "sim/world/zeus_executor.h"

namespace ccb::sim
{
class WorldRuntime;
} // namespace ccb::sim

namespace ccb::session
{

class live_zeus_adapter final : public sim::inspect_target_iface,
    public sim::zeus_world_iface
{
    public:
        live_zeus_adapter() noexcept = default;
        explicit live_zeus_adapter( sim::WorldRuntime *runtime ) noexcept : runtime_( runtime ) {}

        void bind_runtime( sim::WorldRuntime *runtime ) noexcept {
            runtime_ = runtime;
        }
        sim::WorldRuntime *bound_runtime() const noexcept {
            return runtime_;
        }

        bool inspect_target( const protocol::world_target &target,
                             protocol::inspect_snapshot &out_snapshot,
                             std::string &out_error ) const override;

        bool apply_patch( const protocol::world_target &target,
                          const protocol::property_patch &patch,
                          protocol::property_value &out_previous_value,
                          std::string &out_error ) override;

        sim::zeus_spawn_result spawn_entity( const protocol::spawn_entity_cmd &cmd ) override;
        core::status delete_entity( const protocol::world_target &target, int radius ) override;
        core::status teleport_entity( const protocol::world_target &target,
                                      const protocol::world_coord &destination,
                                      protocol::world_coord &out_previous_pos ) override;
        bool read_tile( const protocol::world_coord &pos,
                        std::string &out_terrain_id,
                        std::string &out_furniture_id ) const override;
        core::status write_tile( const protocol::world_coord &pos,
                                 const std::string &terrain_id,
                                 const std::string &furniture_id ) override;
        core::status set_ai_order( const protocol::set_ai_order_cmd &cmd ) override;
        core::status set_environment( const protocol::set_environment_cmd &cmd ) override;

        const sim::creatures::ai_order_registry &orders() const noexcept {
            return orders_;
        }

        protocol::world_view_snapshot capture_world_view( sim::WorldRuntime *world,
                const sim::player_control_modes &ctrl, int radius = 8 ) const;
        // STEP3-LEGACY-WRAPPER
        protocol::world_view_snapshot capture_world_view( const sim::player_control_modes &ctrl,
                int radius = 8 ) const;

    private:
        sim::creatures::ai_order_registry orders_;
        sim::WorldRuntime *runtime_ = nullptr;
};

sim::zeus_executor &shared_live_zeus_executor();
live_zeus_adapter &shared_live_zeus_adapter();

} // namespace ccb::session

#endif // CATA_SRC_SESSION_LIVE_ZEUS_ADAPTER_H
