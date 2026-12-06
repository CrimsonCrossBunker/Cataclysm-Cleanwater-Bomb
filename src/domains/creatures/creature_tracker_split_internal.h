#pragma once
#ifndef CATA_SRC_CREATURE_TRACKER_SPLIT_INTERNAL_H
#define CATA_SRC_CREATURE_TRACKER_SPLIT_INTERNAL_H

#include <map>
#include <memory>
#include <optional>
#include <unordered_map>

#include "domains/creatures/ai_reachability.h"
#include "domains/creatures/creature_tracker.h"
#include "domains/map/flood_fill.h"
#include "domains/map/map.h"
#include "domains/map/map_scale_constants.h"
#include "domains/creatures/monster_target_candidates.h"
#include "domains/systems/safe_reference.h"
#include "domains/npc/npc.h" // IWYU pragma: export

struct creature_tracker::reachability_zones {
    safe_reference<map> window;
    passability_grid passable;
    // An actor may belong to different zones in two overlapping windows.
    std::unordered_map<const Creature *, int> assignments;
    std::map<int, reachable_factions> members;
    int next_zone = 1;
};

struct creature_tracker::reachability_state {
    // Scratch has no world references. Destroy preparation (and drain workers)
    // before releasing the owner's reusable traversal buffers.
    ff::flood_fill_10_workspace flood;
    std::optional<ai_reachability::frame> preparation;
    std::unordered_map<map *, std::unique_ptr<reachability_zones>> regions;
};

struct creature_tracker::target_candidate_state {
    monster_target_candidates table{ MAX_VIEW_DISTANCE };
    std::unordered_map<const monster *, std::size_t> slots;
};

map &creature_tracker_map( const creature_tracker &ct );

#endif // CATA_SRC_CREATURE_TRACKER_SPLIT_INTERNAL_H
