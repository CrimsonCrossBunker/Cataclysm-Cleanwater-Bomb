#pragma once
#ifndef CATA_SRC_LEGACY_FRONTENDS_SDL_CATA_TILES_TYPES_H
#define CATA_SRC_LEGACY_FRONTENDS_SDL_CATA_TILES_TYPES_H

#include <array>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

#include "domains/systems/coordinates.h"
#include "domains/map/map_scale_constants.h"
#include "domains/map/point.h"
#include "domains/systems/color_grading_mask.h"
#include "domains/systems/hsv_color.h"
#include "domains/systems/weighted_list.h"
#include "legacy_frontends/sdl/sdl_wrappers.h"
#include "legacy_frontends/sdl/smooth_lighting.h"
#include "legacy_frontends/sdl/tile_category.h"

class map;
struct render_world_snapshot;
enum class direction : unsigned int;
enum class lit_level : uint8_t;
struct tile_render_info;

/** Structures */
struct tile_type {
    // fg and bg are both a weighted list of lists of sprite IDs
    weighted_int_list<std::vector<int>> fg, bg;
    bool multitile = false;
    bool rotates = false;
    bool subtile_scale = true;
    std::optional<int> vehicle_z_order;
    bool animated = false;
    int height_3d = 0;
    point offset = point::zero;
    point offset_retracted = point::zero;
    float pixelscale = 1.0;
    std::optional<smooth_lighting::light_anchor> light_anchor;

    int spec_version = 1;
    std::optional<int> mask_fg;
    std::optional<std::array<int, 4>> nine_slice;
    bool suppress_parasitic_bg = false;

    std::vector<std::string> available_subtiles;
};

const std::unordered_map<std::string, TILE_CATEGORY> to_TILE_CATEGORY = {
    {"none", TILE_CATEGORY::NONE},
    {"vehicle_part", TILE_CATEGORY::VEHICLE_PART},
    {"terrain", TILE_CATEGORY::TERRAIN},
    {"item", TILE_CATEGORY::ITEM},
    {"furniture", TILE_CATEGORY::FURNITURE},
    {"trap", TILE_CATEGORY::TRAP},
    {"field", TILE_CATEGORY::FIELD},
    {"lighting", TILE_CATEGORY::LIGHTING},
    {"monster", TILE_CATEGORY::MONSTER},
    {"bullet", TILE_CATEGORY::BULLET},
    {"hit_entity", TILE_CATEGORY::HIT_ENTITY},
    {"weather", TILE_CATEGORY::WEATHER},
    {"overmap_terrain", TILE_CATEGORY::OVERMAP_TERRAIN},
    {"overmap_vision_level", TILE_CATEGORY::OVERMAP_VISION_LEVEL},
    {"overmap_weather", TILE_CATEGORY::OVERMAP_WEATHER},
    {"map_extra", TILE_CATEGORY::MAP_EXTRA},
    {"overmap_note", TILE_CATEGORY::OVERMAP_NOTE}
};

class tile_lookup_res
{
        // references are stored as pointers to support copy assignment of the class
        const std::string *_id;
        const tile_type *_tile;
    public:
        tile_lookup_res( const std::string &id, const tile_type &tile ): _id( &id ), _tile( &tile ) {}
        inline const std::string &id() const {
            return *_id;
        }
        inline const tile_type &tile() const {
            return *_tile;
        }
};

// 3D-only silhouette metadata captured during the tileset's existing alpha
// scan. Indices are sprite-local pixels; -1 means that row/column is empty.
struct sprite_alpha_profile {
    std::vector<int> top;
    std::vector<int> bottom;
    std::vector<int> left;
    std::vector<int> right;
};

struct sprite_alpha_scan {
    SDL_Rect bounds = { 0, 0, 0, 0 };
    std::shared_ptr<const sprite_alpha_profile> profile;
};

class texture
{
    private:
        std::shared_ptr<SDL_Texture> sdl_texture_ptr;
        SDL_Rect srcrect = { 0, 0, 0, 0 };
        // Tightest rect containing non-transparent pixels, relative to srcrect origin.
        // Used for tint overlay bounds so transparent padding is excluded.
        SDL_Rect opaque_rect = { 0, 0, 0, 0 };
        std::shared_ptr<const sprite_alpha_profile> alpha_profile;

    public:
        texture( std::shared_ptr<SDL_Texture> ptr,
                 const SDL_Rect &rect ) : sdl_texture_ptr( std::move( ptr ) ),
            srcrect( rect ), opaque_rect( { 0, 0, rect.w, rect.h } ) { }
        texture( std::shared_ptr<SDL_Texture> ptr,
                 const SDL_Rect &rect, const SDL_Rect &opaque,
                 std::shared_ptr<const sprite_alpha_profile> profile = nullptr ) :
            sdl_texture_ptr( std::move( ptr ) ), srcrect( rect ), opaque_rect( opaque ),
            alpha_profile( std::move( profile ) ) { }
        texture() = default;

        /// Returns the width (first) and height (second) of the stored texture.
        std::pair<int, int> dimension() const {
            return std::make_pair( srcrect.w, srcrect.h );
        }
        /// Returns the opaque pixel bounding box relative to the sprite origin.
        const SDL_Rect &get_opaque_rect() const {
            return opaque_rect;
        }
        const std::shared_ptr<const sprite_alpha_profile> &get_alpha_profile_3d() const {
            return alpha_profile;
        }
        /// Returns the underlying SDL_Texture pointer (for blend mode changes).
        const std::shared_ptr<SDL_Texture> &get_texture_ptr() const {
            return sdl_texture_ptr;
        }
        /// Source rectangle inside the shared atlas texture.
        const SDL_Rect &get_source_rect() const {
            return srcrect;
        }
        /// Interface to @ref SDL_RenderCopyEx, using this as the texture, and
        /// the stored source rectangle. Other parameters are simply passed through.
        int render_copy_ex( const SDL_Renderer_Ptr &renderer, const SDL_Rect *const dstrect,
                            const double angle,
                            const SDL_Point *const center, const CataFlipMode flip ) const {
            RenderCopyEx( renderer, sdl_texture_ptr.get(), &srcrect, dstrect, angle, center, flip );
            return 0;
        }
};

// Reason an atlas upload was interrupted. A separate enum from the recovery
// coordinator's severity so the tileset loader needs no coordinator header;
// the coordinator maps these to severities. paused stops the upload so it
// retries on foreground; the *_invalidated reasons mean a reset or device
// loss was observed mid upload.
enum class atlas_upload_interrupt {
    none,
    paused,
    texture_resources_invalidated,
    renderer_invalidated,
    // Shader pass reported lost renderer boundary before upload allocated
    // anything. Must replace renderer (device_lost).
    shader_boundary_lost,
};
// Polled between atlas chunks. Returns the reason to stop, or none.
using atlas_upload_poll = std::function<atlas_upload_interrupt()>;

// Candidate atlas textures captured when an upload is interrupted, kept
// alive past the pause so their destructors never run against a suspended or
// destroyed renderer. Each batch shares one gate captured by every texture's
// deleter: setting it suppresses SDL_DestroyTexture when the originating
// renderer is torn down before the quarantine is drained.
class atlas_replay_quarantine
{
    public:
        using gate = gpu_handle_graveyard::gate;

        struct batch {
            gpu_handle_graveyard handles;
            uint64_t renderer_instance_generation = 0;
        };

        void add( batch &&b );
        bool empty() const {
            return batches_.empty();
        }
        // Abandon gate shared by the most recently added batch's handles, or
        // null when empty, so a caller can tell an abandoned batch (gate set)
        // from a drained one.
        gate last_batch_gate() const {
            return batches_.empty() ? gate{} :
                   batches_.back().handles.current_gate();
        }
        // Destroy the quarantined textures against the still-live renderer.
        void drain_live_renderer();
        // Release C++ ownership without SDL_DestroyTexture because the
        // originating renderer is being destroyed; its device reclaims the
        // GPU memory on teardown.
        void abandon_pre_lost_renderer();

    private:
        std::vector<batch> batches_;
};

// smooth lighting map shared by every tile context, so lit states keep their
// texture across zoom context switches. lit_sample.glsl samples it, one
// texel per reality bubble tile, z levels stacked from the lowest down;
// texels outside the fill area stay 0
class smooth_lightmap
{
    public:
        // create the texture on first use; failure if SDL could not
        std::optional<smooth_lighting::lit_failure> ensure_texture( const SDL_Renderer_Ptr &renderer );
        bool needs_fill_snapshot( const render_world_snapshot &snap,
                                  const smooth_lighting::lightmap_fill_settings &settings,
                                  int min_z, int max_z ) const;
        void update_extent( int min_z, int max_z );
        enum class fill_status : uint8_t {
            ok,
            snapshot_not_ready,
            upload_failed,
        };
        // fill and upload populated levels min_z to max_z; returns
        // snapshot_not_ready when a populated slice lacks matching encoded
        // lightmap data (leaving cache and failure state untouched), or
        // upload_failed when SDL rejects the upload (forgetting that level)
        fill_status fill_from_snapshot(
            const render_world_snapshot &snap,
            const smooth_lighting::lightmap_fill_settings &raw_settings,
            const smooth_lighting::lightmap_fill_settings &padded_settings,
            int min_z, int max_z, int *out_filled_layers = nullptr );
        SDL_Texture *texture() const {
            return texture_.get();
        }
        const smooth_lighting::lightmap_extent &extent() const {
            return extent_;
        }
        // refill every level next frame
        void invalidate() {
            keys_.forget_all();
        }
        // drop the texture and every key; drop lit states that hold it first
        void reset();
        smooth_lighting::failure_policy &failures() {
            return failures_;
        }
    private:
        smooth_lighting::failure_policy failures_;
        SDL_Texture_Ptr texture_;
        smooth_lighting::lightmap_keys keys_;
        // each level's texels as last uploaded; a refill that comes out the
        // same skips the upload
        std::array<std::vector<smooth_lighting::lightmap_texel>, OVERMAP_LAYERS> uploaded_;
        std::vector<smooth_lighting::lightmap_texel> scratch_;
        smooth_lighting::lightmap_extent extent_;
};

// what light a sprite takes under smooth lighting
enum class draw_light : uint8_t {
    // the scene's light at its tile, from the light map
    scene,
    // as its lit_level says whatever the light map holds: overlays, indicators,
    // vision effects, draw overrides, creatures shown by special vision
    fixed,
};

// a sprite draw_sprite_at was asked to draw, for tests
struct drawn_sprite_record {
    std::string id;
    draw_light light = draw_light::scene;
    // light anchor it took: its tile's, else the default for what it shows
    std::optional<smooth_lighting::light_anchor> anchor;
};

/**
 * Bundles per-tile rendering state so the draw path carries all lighting
 * decisions in one place. Future fields (light color tint, per-tile
 * brightness) extend this struct without adding parameters to every function.
 */
struct tile_render_params {
    lit_level ll;
    bool use_night_vision_tiles = false;
    // the sprite's map tile, for smooth lighting
    tripoint_bub_ms pos;
    draw_light light = draw_light::scene;
    // where what the sprite shows takes its smooth light from when its tile
    // doesn't say; nullopt leaves it to the sprite's shape
    std::optional<smooth_lighting::light_anchor> anchor;
    // When set, the sprite is recolored toward this color (vehicle part paint).
    std::optional<RGBColor> tint = std::nullopt;
    std::optional<color_grading_mask> color_grading = std::nullopt;
    bool frozen_fallback = false;
};

/**
* Holds weighted map of sprites for contextual tile layering
* e.g. different sprites for item "pen" on "f_desk"
*/
class layer_context_sprites
{
    public:
        std::string id;
        std::map<std::string, int> sprite;
        //draw order is sorted by layer
        int layer;
        point offset;
        int total_weight;
        //if set, appends to the sprite name for handling contexts
        std::string append_suffix;
};

// Inputs needed to re-upload one atlas after renderer recreate or
// device-texture reset. image_path_u8 is a UTF-8 byte sequence so the
// descriptor avoids a cata_path dependency.
// Test-only seam (full definition in sdl_renderer_recovery.h), befriended below.
struct renderer_recovery_test_support;

struct atlas_replay_descriptor {
    std::string image_path_u8;
    int color_key_r = -1;
    int color_key_g = -1;
    int color_key_b = -1;
    int sprite_width = 0;
    int sprite_height = 0;
    int atlas_offset = 0;
    int expected_tilecount = 0;
};

enum class text_alignment : int {
    left,
    center,
    right,
};

struct formatted_text {
    std::string text;
    int color;
    text_alignment alignment;

    formatted_text( const std::string &text, const int color, const text_alignment alignment )
        : text( text ), color( color ), alignment( alignment ) {
    }

    formatted_text( const std::string &text, int color, direction text_direction );
};

struct texture_draw_data {
    SDL_Texture *texture;
    SDL_Rect dimensions;
    // avoiding ImVec2 here
    std::pair<float, float> uv0;
    std::pair<float, float> uv1;
    // tightest non-transparent pixel bounds, relative to the dimensions origin
    SDL_Rect opaque_rect = { 0, 0, 0, 0 };
    // shared silhouette metadata for 3D ground-level edge extrusion
    std::shared_ptr<const sprite_alpha_profile> alpha_profile;
};

// One tile's fg/bg sprite resolution for the 3D renderer, as produced by
// cata_tiles::resolve_sprite_layers_3d (a faithful port of the selection
// draw_from_id_string_internal + draw_sprite_at perform for 2D).
struct sprite_layers_3d {
    std::optional<texture_draw_data> fg;
    std::optional<texture_draw_data> bg;
    bool fg_found = false;
    bool bg_found = false;
    bool frozen_fallback = false;
    bool multitile = false;   // the (pre-subtile) tile is multitile
    int fg_count = 0;         // picked fg list size: 1 = rotated, >1 = variants
    int fg_index = -1;
    int bg_count = 0;
    int bg_index = -1;
    // Picked tileset sprite indices (the list entries above point at), for
    // accessors that need the sprite itself rather than its texture.
    int fg_sprite = -1;
    int bg_sprite = -1;
    // tile_type::subtile_scale: sub-tile vehicle part scaling only applies when
    // the resolved tile opts in (2D checks this in draw_sprite_at).
    bool subtile_scale = true;
    // tile_type::vehicle_z_order: 2D's subtile_vpart_z_order lets the tileset
    // override a vehicle part's stacking order.
    std::optional<int> vehicle_z_order;
    // Weighted-list sizes decide whether a position seed is used. They are not
    // the picked list sizes above (several weighted rows can each hold one id).
    int fg_variant_count = 0;
    int bg_variant_count = 0;
    int rot4 = 0;             // clockwise quarter turns applied to a single fg sprite
    // the resolved tile's sheet sprite offset in sprite pixels (tile_type::offset);
    // 2D places a sprite at tile origin + this, the 3D paper doll uses it to
    // align overlay layers with the base body canvas
    point offset = point::zero;
    const std::string *resolved_id = nullptr; // tileset key actually used
    // 3D frame slots retain these until the GPU fence completes. The 2D draw
    // path does not use sprite_layers_3d or these ownership links.
    std::shared_ptr<SDL_Texture> fg_owner;
    std::shared_ptr<SDL_Texture> bg_owner;
};
/** type used for color blocks overlays.
 * first: The SDL blend mode used for the color.
 * second:
 *     - A point where to draw the color block (x, y)
 *     - The color of the block at 'point'.
 */
using color_block_overlay_container = std::pair<SDL_BlendMode, std::multimap<point, SDL_Color>>;

struct deferred_subtile_tile {
    const tile_render_info *tile = nullptr;
    lit_level ll = lit_level::BLANK;
    int height_3d = 0;
    std::array<bool, 5> invisible = {};
};

struct deferred_subtile_critter {
    tripoint_bub_ms pos;
    lit_level ll = lit_level::BLANK;
    int height_3d = 0;
    std::array<bool, 5> invisible = {};
    float sort_y = 0.0f;
    bool inside_subtile = false;
};

enum class subtile_vpart_pass { all, background, foreground };

#endif // CATA_SRC_LEGACY_FRONTENDS_SDL_CATA_TILES_TYPES_H
