#pragma once
#ifndef CATA_SRC_DOMAINS_MAP_MAP_LAZY_Z_H
#define CATA_SRC_DOMAINS_MAP_MAP_LAZY_Z_H

#include <memory>
#include <optional>
#include <vector>

#include "domains/systems/calendar.h"
#include "domains/systems/coordinates.h"
#include "domains/systems/type_id.h"

class map;
class mapbuffer;
class overmapbuffer;
class submap;

namespace ccb::sim
{
class WorldRuntime;
} // namespace ccb::sim

namespace ccb::domains::maps
{

bool can_fast_skip_featureless_level( const ccb::sim::WorldRuntime *wr, overmapbuffer &omb,
                                      const tripoint_abs_omt &p, int gridz,
                                      const oter_id &terrain_type );

bool is_omt_already_generated_for_pregen( map &here, mapbuffer &mb, const tripoint_abs_omt &omt,
        std::optional<int> lazy_focus_z );

bool restore_saved_omt_missing_levels_without_mapgen(
    map &here, mapbuffer &mb, const tripoint_abs_omt &grid_abs_omt,
    std::optional<int> lazy_focus_z );

bool can_defer_omt_z_level( int gridz, int focus_z, const oter_id &terrain_type );

bool omt_level_has_open_floor( const map &m, int zlev );

bool all_omt_submaps_uniform( const map &m, int zlev );

void mark_omt_level_deferred_proxy( map &m, int gridz, const time_point &when,
                                    const ter_id &uniform_ter );

bool save_or_replace_omt_submap(
    map &m, const tripoint_abs_omt &omt_p, const tripoint_bub_sm &grid,
    const time_point &when, bool replace_deferred );

void prepare_mapgen_canvas_submaps(
    map &m, const tripoint_abs_omt &p, const tripoint_abs_sm &p_sm_base, int mapsize,
    bool save_results, std::optional<int> lazy_focus_z, bool replace_deferred,
    const ter_id &rock_id, const ter_id &air_id, std::vector<bool> &generated );

void finalize_mapgen_generated_submaps(
    map &m, const tripoint_abs_omt &omt_p, int mapsize, const std::vector<bool> &generated,
    const time_point &when, bool replace_deferred );

bool materialize_deferred_omt_z( map &here, const tripoint_abs_omt &omt_pos );

bool materialize_deferred_at_bub( map &here, const tripoint_bub_ms &p );

void materialize_deferred_omt_all_z( map &here, const tripoint_abs_omt &omt_xy );

void materialize_deferred_around_focus( map &here, const tripoint_bub_ms &center,
                                        int radius_omt = 2, bool force_center_adjacent = false );

} // namespace ccb::domains::maps

#endif // CATA_SRC_DOMAINS_MAP_MAP_LAZY_Z_H
