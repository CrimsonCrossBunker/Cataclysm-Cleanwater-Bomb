#pragma once
#ifndef CATA_SRC_LEGACY_FRONTENDS_RENDER3D_RENDER3D_DISTANT_TERRAIN_H
#define CATA_SRC_LEGACY_FRONTENDS_RENDER3D_RENDER3D_DISTANT_TERRAIN_H

#if defined(TILES)

#include <functional>
#include <list>
#include <string>
#include <unordered_map>
#include <unordered_set>

#include "legacy_frontends/render3d/render3d_context.h"

class map;
class submap;
struct WORLD;

namespace render3d::detail
{

struct far_source_activity {
    point_abs_ms center;
    Uint64 last_move_tick = 0;
    Uint64 last_heavy_tick = 0;
    double last_heavy_ms = 0.0;
};

struct far_terrain_store {
    uint64_t frame = 0;
    const WORLD *world = nullptr;
    std::string dimension;
    far_snapshot_cache cache;
    distant_lru_list lru;
    std::list<tripoint_abs_sm> pending;
    std::unordered_set<tripoint_abs_sm> pending_set;
    std::list<tripoint_abs_sm> pregen;
    std::unordered_set<tripoint_abs_sm> pregen_set;
    std::unordered_set<tripoint_abs_sm> missing;
    uint64_t missing_revision = 0;
    tripoint_abs_sm queue_center;
    bool queue_center_valid = false;
    std::unordered_map<point_abs_omt, uint64_t> sidecar_hashes;
    std::unordered_set<point_abs_omt> sidecar_absent;
    far_source_activity activity;
    uint64_t verified_revision = ~0ULL;
    time_point verified_turn;
};

far_terrain_store &far_store();
void reset_far_store_if_world_changed( far_terrain_store &st, const WORLD *current_world,
                                       const std::string &current_dimension,
                                       uint64_t buffer_revision );
const distant_terrain_snapshot *far_snapshot_for(
    far_terrain_store &st, const map &here, const tripoint_abs_sm &p,
    std::unordered_set<tripoint_abs_omt> &dirty_columns );
void far_queue_source( far_terrain_store &st, const tripoint_abs_sm &p );
bool in_far_band( const tripoint_abs_ms &center_abs, const tripoint_abs_sm &p );
void sync_far_dirty_columns( far_terrain_store &st,
                             const std::unordered_set<tripoint_abs_omt> &dirty_columns );
void process_far_source_queues(
    far_terrain_store &st, map &here, const tripoint_abs_ms &center_abs,
    const tripoint_abs_sm &center_sm, int cz, int far_z_min, int far_z_max,
    uint64_t buffer_revision, const view_frustum &frustum, const view_frustum *caster_frustum,
    const std::function<bool( const tripoint_abs_ms & )> &gray_los_visible,
    std::unordered_set<tripoint_abs_omt> &dirty_columns );

} // namespace render3d::detail

#endif // TILES
#endif // CATA_SRC_LEGACY_FRONTENDS_RENDER3D_RENDER3D_DISTANT_TERRAIN_H
