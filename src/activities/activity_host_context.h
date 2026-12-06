#pragma once
#ifndef CATA_SRC_ACTIVITY_HOST_CONTEXT_H
#define CATA_SRC_ACTIVITY_HOST_CONTEXT_H

#include <cstdint>
#include <vector>

#include "domains/character/character_id.h"
#include "domains/systems/coordinates.h"
#include "domains/items/item_source.h"

class character_action_guard;

namespace ccb::sim
{
class WorldMutationLog;
} // namespace ccb::sim

struct activity_host_tracking {
    bool authoritative = false;
    bool tracks_body = false;
    bool tracks_needs = false;
    bool tracks_crafting = false;
    bool refresh_observers = false;
    bool refresh_vehicles_at_tiles = false;
    character_id healing_patient;
    std::vector<tripoint_abs_ms> changed_tiles;
    std::vector<int64_t> refresh_vehicle_snapshots;
};

struct activity_host_op_context {
    const character_action_guard &lifetime;
    bool &needs_placement;
    bool &refresh_observers;
    std::vector<tripoint_abs_ms> &changed_tiles;
    std::vector<int64_t> &refresh_vehicle_snapshots;
    ccb::sim::WorldMutationLog *mutation_log = nullptr;

    void mark_repaired_item( const item_source &target ) const {
        refresh_observers = true;
        if( target.kind != "carried" ) {
            changed_tiles.push_back( target.position );
        }
        if( target.kind == "vehicle_part" || target.kind == "vehicle" ) {
            refresh_vehicle_snapshots.push_back( target.vehicle );
        }
    }
};

#endif // CATA_SRC_ACTIVITY_HOST_CONTEXT_H
