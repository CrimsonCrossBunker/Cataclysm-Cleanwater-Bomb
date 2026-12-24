#pragma once
#ifndef CATA_SRC_LEGACY_FRONTENDS_SDL_RENDER_WORLD_SNAPSHOT_TILES_H
#define CATA_SRC_LEGACY_FRONTENDS_SDL_RENDER_WORLD_SNAPSHOT_TILES_H

#if defined(TILES)

#include "legacy_frontends/sdl/view_snapshot.h"

class Character;
class creature_tracker;
class map;
struct render_snapshot_capture_request;
struct render_world_snapshot;

namespace ccb::legacy_frontends::sdl_snapshot
{

void capture_above_shadow_for_tile( map &here, Character &you, const tripoint_bub_ms &p,
                                    int observer_z, int observer_z_range,
                                    const creature_tracker &creatures,
                                    render_world_snapshot &snap );

void capture_tile_override_layers( map &here, const Character &you, const tile_render_info &tri,
                                   const tile_render_info::sprite &var,
                                   const render_snapshot_capture_request &req,
                                   bool legacy_no_fog, bool nv_active,
                                   bool has_vehicles_on_z, render_world_snapshot &snap );

void compute_view_snapshot_populated_z_mask(
    view_snapshot &cache, int draw_min_z, int max_z, int min_row, int max_row );

} // namespace ccb::legacy_frontends::sdl_snapshot

#endif // TILES
#endif // CATA_SRC_LEGACY_FRONTENDS_SDL_RENDER_WORLD_SNAPSHOT_TILES_H
