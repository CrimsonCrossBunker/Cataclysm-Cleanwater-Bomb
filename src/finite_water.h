#pragma once

#include <vector>

#include "coords_fwd.h"

class item;
class map;

enum class water_source_kind {
    none,
    fresh_infinite,
    salt_infinite,
    fresh_finite,
    salt_finite,
    conflict,
};

namespace finite_water
{

// Trace the excavated waterway at p.  Dry channels remain open parts of the
// route and can carry water again when a source is connected.  If
// connect_target is true, pretend that p is one proposed channel tile joining
// its four neighbors.
water_source_kind check_connection( const map &here, const tripoint_abs_ms &p,
                                    bool connect_target );
// WAVE2-CROSS-SHARD: pending src/domains/crafting/construction_checks.cpp:113 (Shard B), tests/
water_source_kind check_connection( const tripoint_abs_ms &p, bool connect_target );

// Return a temporary liquid item representing the shared amount in the
// connected finite body.  The liquid remains in the map until explicitly
// withdrawn, so canceling a transfer does not consume it.  A caller that will
// immediately withdraw may retain body_tiles to avoid tracing the same body
// twice.
item finite_liquid_from( map &here, const tripoint_abs_ms &p,
                         std::vector<tripoint_abs_ms> *body_tiles = nullptr );
// WAVE2-CROSS-SHARD: pending src/activities/fill_liquid_activity.cpp:92,168, craft_consume_items.cpp:162 (Shard B), temp_crafting_inventory.cpp:414, npcmove_needs_search.cpp:259 (Shard D), tests/
item finite_liquid_from( const tripoint_abs_ms &p,
                         std::vector<tripoint_abs_ms> *body_tiles = nullptr );

// Remove up to amount from the connected body.  source_has_liquid reports
// whether p can still be used after the water level is redistributed.  A
// body_tiles snapshot returned by finite_liquid_from may be reused only for
// the immediately following withdrawal.
int withdraw_finite_liquid( map &here, const tripoint_abs_ms &p, int amount,
                            bool *source_has_liquid = nullptr,
                            const std::vector<tripoint_abs_ms> *body_tiles = nullptr );
// WAVE2-CROSS-SHARD: pending src/activities/fill_liquid_activity.cpp:316 (Shard B), npcmove_needs_search.cpp:261 (Shard D), tests/
int withdraw_finite_liquid( const tripoint_abs_ms &p, int amount,
                            bool *source_has_liquid = nullptr,
                            const std::vector<tripoint_abs_ms> *body_tiles = nullptr );

// Pour matching liquid into a connected finite body at p.  Excavated channels
// accept fresh or salt water.  Excess remains in its original container.
int pour_into_finite_water( map &here, const tripoint_abs_ms &p, item &liquid );
// WAVE2-CROSS-SHARD: pending src/activities/fill_liquid_activity.cpp:238 (Shard B), src/liquid_transfer.cpp:339 (Shard D), tests/
int pour_into_finite_water( const tripoint_abs_ms &p, item &liquid );

// True when liquid poured onto p should be stored in a finite body or
// excavated channel instead of becoming a loose ground item.
bool can_pour_into( const map &here, const tripoint_abs_ms &p );
// WAVE2-CROSS-SHARD: pending src/activities/fill_liquid_activity.cpp:237, activity_liquid_handling.cpp:85 (Shard B), src/liquid_transfer.cpp:117,338 (Shard D)
bool can_pour_into( const tripoint_abs_ms &p );

// Core lake/river/ocean tiles and finite bodies have source behavior decided
// by this module.  Item-backed sources such as toilets and puddles retain
// their ordinary map behavior.
bool manages_liquid_source( const map &here, const tripoint_abs_ms &p );

// Recompute water across the whole excavated route.  Endless sources fill all
// connected channels; finite bodies redistribute their existing amount
// without creating water.
void refresh_connected_water( map &here, const tripoint_abs_ms &p );
// STEP3-LEGACY-WRAPPER (LF-ONLY)
void refresh_connected_water( const tripoint_abs_ms &p );

// Complete a newly dug connector and refresh every open channel it reaches.
void fill_channel_at( map &here, const tripoint_abs_ms &p );
// WAVE2-CROSS-SHARD: pending src/domains/crafting/construction_complete.cpp:577 (Shard B), tests/
void fill_channel_at( const tripoint_abs_ms &p );

// Re-evaluate each water route adjoining a tile that has just been filled in
// or otherwise closed.
void refresh_adjacent_waterways( map &here, const tripoint_abs_ms &p );
// WAVE2-CROSS-SHARD: pending src/domains/crafting/construction_complete.cpp:586 (Shard B)
void refresh_adjacent_waterways( const tripoint_abs_ms &p );

} // namespace finite_water
