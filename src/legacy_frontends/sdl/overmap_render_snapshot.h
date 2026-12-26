#pragma once
#ifndef CATA_SRC_LEGACY_FRONTENDS_SDL_OVERMAP_RENDER_SNAPSHOT_H
#define CATA_SRC_LEGACY_FRONTENDS_SDL_OVERMAP_RENDER_SNAPSHOT_H

#if defined(TILES)

#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "domains/creatures/creature_render_view.h"
#include "domains/map/cuboid_rectangle.h"
#include "domains/map/lightmap.h"
#include "domains/map/point.h"
#include "domains/systems/color.h"
#include "domains/systems/coordinates.h"
#include "legacy_frontends/sdl/cata_tiles_types.h"

class cata_tiles;

struct om_snapshot_tile {
    tripoint_abs_omt omp;
    std::string id;
    TILE_CATEGORY category = TILE_CATEGORY::OVERMAP_TERRAIN;
    int rotation = 0;
    int subtile = -1;
    lit_level ll = lit_level::LIT;
    int ground_z_offset = 0;
    std::string map_extra_id;
    bool highlight = false;
    bool place_highlight = false;
    bool debug_zombie_badge = false;
    int horde_size = 0;
    std::string vehicle_tile_id;
    std::string vehicle_ter_sym;
    bool has_vehicle = false;
    bool has_tracked_pet = false;
    std::string note_tile_id;
};

struct om_snapshot_preview_tile {
    tripoint_abs_omt omp;
    std::string id;
    TILE_CATEGORY category = TILE_CATEGORY::NONE;
    std::string subcategory;
    int subtile = 0;
    int rotation = 0;
};

struct om_snapshot_actor {
    tripoint_abs_omt draw_pos;
    entity_render_view view;
};

struct om_snapshot_label {
    tripoint_abs_sm abs_sm_pos;
    std::string name;
};

struct OvermapRenderSnapshot {
    tripoint_abs_omt center_pos;
    tripoint_abs_omt origin;
    point s;
    half_open_rectangle<point> any_tile_range;
    bool overmap_only_auto_travel = false;
    bool viewing_weather = false;
    bool draw_overlays = false;
    std::string banner_message;
    std::vector<om_snapshot_tile> tiles;
    std::vector<om_snapshot_preview_tile> previews;
    std::vector<om_snapshot_actor> actors;
    std::vector<tripoint_abs_omt> path_highlights;
    std::optional<std::pair<tripoint_abs_omt, std::string>> mission_arrow;
    std::vector<om_snapshot_label> labels;
    std::vector<std::pair<nc_color, std::string>> notes_window_text;
};

OvermapRenderSnapshot capture_overmap_render_snapshot(
    cata_tiles &tiles,
    const tripoint_abs_omt &center_pos,
    const point &s,
    const half_open_rectangle<point> &any_tile_range,
    const half_open_rectangle<point> &full_base_range,
    bool blink );

tripoint_abs_omt resolve_overmap_view_center( const tripoint_abs_omt &center_abs_omt );

#endif // TILES
#endif // CATA_SRC_LEGACY_FRONTENDS_SDL_OVERMAP_RENDER_SNAPSHOT_H
