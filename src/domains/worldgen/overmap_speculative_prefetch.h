#pragma once
#ifndef CATA_SRC_DOMAINS_WORLDGEN_OVERMAP_SPECULATIVE_PREFETCH_H
#define CATA_SRC_DOMAINS_WORLDGEN_OVERMAP_SPECULATIVE_PREFETCH_H

#include <array>
#include <cstdint>
#include <map>
#include <memory>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

#include "domains/systems/coordinates.h"
#include "domains/systems/overmapbuffer_types_state.h"
#include "domains/systems/type_id.h"
#include "domains/worldgen/overmap_connection.h"

class overmap;
class overmapbuffer;
namespace ccb::sim
{
class WorldRuntime;
} // namespace ccb::sim

struct deferred_camp_placement {
    tripoint_abs_omt loc;
    faction_id owner;
    std::string name;
};

struct overmap_speculative_ctx {
    point_abs_om target_om;
    region_settings_id region;
    std::uint64_t worldgen_state_gen = 0;
    std::uint8_t neighbor_mask = 0;
    std::array<std::map<string_id<overmap_connection>, std::vector<tripoint_om_omt>>, 4>
            neighbor_connections_out;
    std::array<std::size_t, 8> surrounding_special_counts{};
    std::array<bool, 8> surrounding_exists{};
    std::unordered_set<tripoint_abs_omt> neighbor_safe_worldgen_tiles;
    std::unordered_set<overmap_special_id> snapshot_placed_unique_specials;
    std::unordered_set<overmap_special_id> placed_unique_specials;
    std::vector<overmap_special_id> added_unique_specials;
    std::unordered_map<overmap_special_id, unique_special_deck_state> snapshot_unique_special_decks;
    std::unordered_map<overmap_special_id, unique_special_deck_state> unique_special_decks;
    std::vector<overmap_special_id> logged_unique_specials;
    std::vector<deferred_camp_placement> deferred_camps;
    bool aborted = false;

    bool contains_unique_special( const overmap_special_id &id ) const;
    void add_unique_special( const overmap_special_id &id );
    void log_unique_special( const overmap_special_id &id );
    unique_special_deck_state &get_deck_state(
        const overmap_special_id &id, int successes, int deck_size );
    void consume_deck_placement( const overmap_special_id &id );
    bool is_neighbor_safe_worldgen_tile( const tripoint_abs_omt &p ) const;
};

void place_or_defer_special_camp(
    overmap &om, const tripoint_abs_omt &camp_loc,
    const faction_id &owner, const std::string &name );

namespace ccb::internal::overmap_speculative
{

struct SpeculativeOvermapState;

std::shared_ptr<SpeculativeOvermapState> create_speculative_state();

void queue_speculative_overmap_impl(
    overmapbuffer &omb, const std::shared_ptr<SpeculativeOvermapState> &state,
    bool &destroy_hook_registered, const point_abs_om &target_om );

bool try_take_speculative_overmap_impl(
    overmapbuffer &omb, const std::shared_ptr<SpeculativeOvermapState> &state,
    const point_abs_om &target_om, std::unique_ptr<overmap> &out_om,
    overmap_speculative_ctx &out_ctx );

void wait_for_speculative_overmap_impl(
    const std::shared_ptr<SpeculativeOvermapState> &state, const point_abs_om &target_om );

bool has_ready_speculative_overmap_impl(
    const std::shared_ptr<SpeculativeOvermapState> &state, const point_abs_om &target_om );

void drain_speculative_overmap_state( const std::shared_ptr<SpeculativeOvermapState> &state );

bool has_saved_or_pending_overmap_file(
    ccb::sim::WorldRuntime *wr, const point_abs_om &loc );

void apply_speculative_commit_state( overmapbuffer &omb, const overmap_speculative_ctx &ctx );

} // namespace ccb::internal::overmap_speculative

#endif // CATA_SRC_DOMAINS_WORLDGEN_OVERMAP_SPECULATIVE_PREFETCH_H
