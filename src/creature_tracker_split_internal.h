#pragma once
#ifndef CATA_SRC_CREATURE_TRACKER_SPLIT_INTERNAL_H
#define CATA_SRC_CREATURE_TRACKER_SPLIT_INTERNAL_H

#include <map>
#include <memory>
#include <optional>
#include <unordered_map>

#include "ai_reachability.h"
#include "creature_tracker.h"
#include "flood_fill.h"
#include "map.h"
#include "map_scale_constants.h"
#include "monster_target_candidates.h"
#include "safe_reference.h"
#include "npc.h" // IWYU pragma: export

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
