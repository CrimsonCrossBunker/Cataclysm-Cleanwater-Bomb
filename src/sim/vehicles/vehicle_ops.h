#pragma once
#ifndef CATA_SRC_SIM_VEHICLES_VEHICLE_OPS_H
#define CATA_SRC_SIM_VEHICLES_VEHICLE_OPS_H

#include <cstdint>
#include <string>
#include <vector>

#include "core/arch_layer.h"
#include "protocol/handles.h"
#include "sim/world/world_mutation_log.h"

namespace ccb::sim::vehicles
{

struct vehicle_command_spec {
    std::string vehicle_name;
    int target_velocity = 0;
    int turn_delta_deg = 0;
    bool toggle_engine = false;
};

core::status validate_vehicle_command( const vehicle_command_spec &spec );

/**
 * Record vehicle motion in the shared WorldMutationLog so downstream
 * observers and multiplayer replication see vehicle transitions consistently.
 */
void record_vehicle_moved( WorldMutationLog &log, std::uint64_t vehicle_uid,
                           protocol::world_coord from_pos, protocol::world_coord to_pos,
                           std::int64_t turn = 0 );

/** Record an in-place vehicle state update (facing, speed, split, etc.). */
void record_vehicle_changed( WorldMutationLog &log, std::uint64_t vehicle_uid,
                             protocol::world_coord pos, std::string tag = "vehicle_changed",
                             std::int64_t turn = 0 );

/** Record removal or destruction of a vehicle entity at \p pos. */
void record_vehicle_removed( WorldMutationLog &log, std::uint64_t vehicle_uid,
                             protocol::world_coord pos, std::int64_t turn = 0 );

/** Collect deduplicated vehicle UIDs present in \p log.dirty_entities(). */
std::vector<std::uint64_t> collect_dirty_vehicle_uids( const WorldMutationLog &log );

} // namespace ccb::sim::vehicles

#endif // CATA_SRC_SIM_VEHICLES_VEHICLE_OPS_H
