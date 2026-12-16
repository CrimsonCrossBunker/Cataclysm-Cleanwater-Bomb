#pragma once
#ifndef CATA_SRC_CREATURE_TRACKER_INTERNAL_H
#define CATA_SRC_CREATURE_TRACKER_INTERNAL_H

#include <map> // IWYU pragma: export
#include <memory> // IWYU pragma: export
#include <optional> // IWYU pragma: export
#include <unordered_map> // IWYU pragma: export

#include "domains/creatures/ai_reachability.h" // IWYU pragma: export
#include "domains/creatures/creature_tracker.h" // IWYU pragma: export
#include "domains/map/flood_fill.h" // IWYU pragma: export
#include "domains/map/map.h" // IWYU pragma: export
#include "domains/map/map_scale_constants.h" // IWYU pragma: export
#include "domains/creatures/monster_target_candidates.h" // IWYU pragma: export
#include "domains/systems/safe_reference.h" // IWYU pragma: export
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
    std::vector<shared_ptr_fast<monster>> members;
    std::uint64_t friendliness_revision = 0;
};

map &creature_tracker_map( const creature_tracker &ct );

#endif // CATA_SRC_CREATURE_TRACKER_INTERNAL_H
