#pragma once
#ifndef CATA_SRC_LEGACY_FRONTENDS_SDL_CATA_TILES_STATE_H
#define CATA_SRC_LEGACY_FRONTENDS_SDL_CATA_TILES_STATE_H

// IWYU pragma: private, include "legacy_frontends/sdl/cata_tiles.h"

#include <array>
#include <cstdint>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <unordered_set>
#include <vector>

#include "domains/map/cuboid_rectangle.h"
#include "domains/map/lightmap.h"
#include "domains/map/point.h"
#include "domains/systems/cata_small_literal_vector.h"
#include "domains/systems/color_grading_mask.h"
#include "domains/systems/coordinates.h"
#include "domains/systems/hsv_color.h"
#include "legacy_frontends/sdl/cata_tiles_tileset.h"
#include "legacy_frontends/sdl/cata_tiles_types.h"
#include "legacy_frontends/sdl/map_view_cache_state.h"
#include "legacy_frontends/sdl/sdl_wrappers.h"
#include "legacy_frontends/sdl/smooth_lighting.h"
#include "legacy_frontends/sdl/tile_preparation.h"
#include "legacy_frontends/sdl/view_snapshot.h"

class sprite_command_frame;
class tile_lookup_frame;
enum class lit_level : uint8_t;
struct sprite_screen_bounds;
struct tile_layer_view;
struct tile_render_info;
struct tile_tint;
struct tint_sprite_record;

struct cata_tiles_render_state {
    // Variant pass is process-lifetime, owned alongside the renderer.
    // Consumers reach it via get_shared_variant_pass in sdltiles.h.
    std::shared_ptr<const tileset> tileset_ptr;
    // Borrowed only while draw() owns its stack-local query frame. The
    // restoration guard also handles nested draws and exceptional exits.
    tile_lookup_frame *lookup_frame_ = nullptr;
    // Synchronous preparation boundary; owns buffers/workers, never world data.
    std::unique_ptr<tile_preparation::frame> preparation_;
    // View-local working buffers; the map only supplies a change revision.
    map_view_cache_state draw_cache_state_;
    view_snapshot draw_points_cache_;
    // Terrain-only snapshots for visible wall faces above the observer.
    // Kept separate so no upper-level furniture/item/creature layers run.
    draw_points_cache_t upper_wall_points_;
    point_rel_ms prev_top_left_;
    point_rel_ms prev_bottom_right_;
    point prev_o_;
    bool prev_underwater_ = false;
    std::multimap<point, formatted_text> overlay_strings_cache_;
    color_block_overlay_container color_blocks_cache_;
    // Platform-owned sprite descriptors are populated during mod loading.
    // Keep the bound descriptor revision alongside the renderer revisions so
    // a cached atlas cannot outlive a descriptor change.
    uint64_t platform_sprite_sheet_generation_at_load = 0;

    // Scaled default sprite width and height (in isometric mode, basic tile
    // height is tile_width / 2 while tile_height is the default sprite height).
    int tile_height = 0;
    int tile_width = 0;
    // The scaled maximum extent of loaded sprites.
    half_open_rectangle<point> max_tile_extent;
    int zlevel_height = 0;
    // The number of visible tiles in a row or column.
    int screentile_width = 0;
    int screentile_height = 0;

    int fog_alpha = 0;

    point m_entity_draw_offset;

    // Per-tile tint tracking state during the layer loop.
    sprite_screen_bounds *m_cur_bounds = nullptr;
    small_literal_vector<tint_sprite_record, 4> *m_cur_tint_sprites = nullptr;
    const tile_tint *m_cur_tint = nullptr;
    bool m_zlev_tint_bound = false;

    // Cached draw point for the current tile, set by the layer loop before each
    // draw_* call. Kept as a forward-declared pointer so cata_tiles.h need not
    // include map.h.
    const tile_render_info *m_cur_tile = nullptr;
    tile_layer_view *layer_capture_ = nullptr;
    sprite_command_frame *command_frame_ = nullptr;

    // Pending per-sprite overrides set around draw_from_id_string calls.
    std::optional<RGBColor> pending_part_tint_ = std::nullopt;
    std::optional<color_grading_mask> pending_color_grading_;
    bool pending_frozen_fallback_ = false;
    std::optional<double> pending_part_exact_angle_deg_ = std::nullopt;
    point pending_part_offset_ = point::zero;
    float pending_part_scale_x_ = 1.0f;
    float pending_part_scale_y_ = 1.0f;
    std::optional<SDL_Color> pending_gray_overlay_ = std::nullopt;

    // Per-draw creature caches rebuilt once per draw() from g->all_creatures().
    std::unordered_set<tripoint_bub_ms> m_creature_positions;
    std::unordered_set<point_bub_ms> m_creature_columns;

    // Gliding critters deferred until after the z-level row loop.
    struct deferred_glide_critter {
        tripoint_bub_ms pos;
        lit_level ll = lit_level::BLANK;
        int height_3d = 0;
        std::array<bool, 5> invisible = {};
    };
    struct deferred_glide_vpart {
        const tile_render_info *tile = nullptr;
        tripoint_bub_ms pos;
        lit_level ll = lit_level::BLANK;
        int height_3d = 0;
        std::array<bool, 5> invisible = {};
        bool roof = false;
    };
    std::vector<deferred_glide_critter> m_deferred_glide_critters;
    std::vector<deferred_glide_vpart> m_deferred_glide_vparts_no_roof;
    std::vector<deferred_glide_vpart> m_deferred_glide_vparts_roof;
    bool m_collecting_glide_critters = false;
    std::vector<deferred_subtile_tile> m_deferred_subtile_tiles;
    std::vector<deferred_subtile_critter> m_deferred_subtile_critters;
    bool m_deferring_subtile_pass = false;
    subtile_vpart_pass pending_subtile_vpart_pass_ = subtile_vpart_pass::all;

    SDL_Texture_Ptr snow_texture;
    bool tried_snow_texture = false;

    // Scratch render target for the ortho silhouette mask tint path.
    SDL_Texture_Ptr tint_mask_tex;
    int tint_mask_w = 0;
    int tint_mask_h = 0;

    // Render targets for the character-creation paper-doll preview.
    SDL_Texture_Ptr char_preview_work_tex;
    int char_preview_work_w = 0;
    int char_preview_work_h = 0;
    SDL_Texture_Ptr char_preview_tex;
    int char_preview_w = 0;
    int char_preview_h = 0;

    // Smooth lighting frame state.
    bool smooth_lighting_active = false;
    bool lit_per_tile = false;
    int lit_ground_dy = 0;
    int lit_level_height_3d = 0;
    smooth_lighting::lightmap_extent lit_extent;
    smooth_lighting::lighting_status lighting_status_ =
        smooth_lighting::lighting_status::classic_by_option;
    draw_light m_draw_light = draw_light::scene;
    bool m_anchor_decided = false;
    std::optional<smooth_lighting::light_anchor> m_shown_anchor;
    std::vector<drawn_sprite_record> *test_draw_light_log = nullptr;
    const std::string *test_draw_id = nullptr;

    // Offset values in tile coordinates (o) and pixels (op).
    point o;
    point op;

    bool nv_goggles_activated = false;
    bool has_animated_tiles_ = false;
};

#endif // CATA_SRC_LEGACY_FRONTENDS_SDL_CATA_TILES_STATE_H
