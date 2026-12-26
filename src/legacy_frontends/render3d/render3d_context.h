#pragma once
#ifndef CATA_SRC_LEGACY_FRONTENDS_RENDER3D_RENDER3D_CONTEXT_H
#define CATA_SRC_LEGACY_FRONTENDS_RENDER3D_RENDER3D_CONTEXT_H

#if defined(TILES)

#include "legacy_frontends/render3d/render3d_internal.h"

namespace render3d::detail
{

constexpr size_t FRAME_SLOT_COUNT = 2;

enum class frame_slot_state {
    empty,
    recording,
    in_flight,
    ready
};

struct frame_slot {
    SDL_GPUTexture *color_tex = nullptr;
    SDL_GPUTexture *hdr_tex = nullptr;
    SDL_GPUTexture *water_tex = nullptr;
    SDL_GPUTexture *emissive_tex = nullptr;
    SDL_GPUTexture *bounce_raw_tex = nullptr;
    std::array<SDL_GPUTexture *, 2> bounce_blur_tex{};
    std::array<std::array<SDL_GPUTexture *, 2>, BLOOM_LEVEL_COUNT> bloom_tex{};
    SDL_GPUTexture *depth_tex = nullptr;
    SDL_GPUTexture *ao_raw_tex = nullptr;
    SDL_GPUTexture *ao_tex = nullptr;
    SDL_GPUTexture *cloud_tex = nullptr; // baked low/high cloud coverage over the cloud plane
    SDL_GPUTexture *shadow_tex = nullptr;
    // Shadow map reuse: the key covers the light setup and the caster layout
    // this slot last rendered, so an unchanged scene skips the shadow pass.
    uint64_t shadow_key = 0;
    bool shadow_valid = false;
    SDL_GPUTexture *light_tex = nullptr;
    SDL_Texture *color_tex_sdl = nullptr;
    SDL_GPUTransferBuffer *light_tb = nullptr;
    SDL_GPUTexture *terrain_height_tex = nullptr;
    SDL_GPUTransferBuffer *terrain_height_tb = nullptr;
    uint64_t terrain_height_serial = 0;
    SDL_GPUTexture *terrain_grid_material_tex = nullptr;
    SDL_GPUTransferBuffer *terrain_grid_material_tb = nullptr;
    SDL_GPUBuffer *terrain_grid_ib = nullptr;
    size_t terrain_grid_ib_size = 0;
    SDL_GPUTransferBuffer *terrain_grid_index_tb = nullptr;
    size_t terrain_grid_index_tb_size = 0;
    // Terrain grid state behind this slot's material texture and index buffer:
    // the cell-set hash the index buffer holds, the cells whose bytes changed
    // since its last upload, which cells it has uploaded for the current grid
    // origin, and a full re-upload request after that origin moved.
    uint64_t terrain_grid_set_hash = 0;
    std::vector<Uint32> terrain_grid_pending;
    std::vector<uint8_t> terrain_grid_valid;
    bool terrain_grid_resync = true;
    SDL_GPUTexture *weather_mask_tex = nullptr;
    SDL_GPUTransferBuffer *weather_mask_tb = nullptr;
    uint64_t weather_mask_revision = 0;
    std::array<uint64_t, OVERMAP_LAYERS> light_generations{};
    bool light_tint = true;
    float light_vision_threshold = -1.0f;
    int light_z_origin = 0;
    SDL_GPUBuffer *instance_vb = nullptr;
    size_t instance_vb_size = 0;
    SDL_GPUTransferBuffer *instance_tb = nullptr;
    size_t instance_tb_size = 0;
    std::unordered_map<SDL_Texture *, std::shared_ptr<SDL_Texture>> texture_owners;
    SDL_GPUFence *fence = nullptr;
    frame_slot_state state = frame_slot_state::empty;
    uint64_t serial = 0;
};

struct context {
    SDL_GPUDevice *device = nullptr; // owned by the SDL_Renderer
    SDL_GPUGraphicsPipeline *pipeline = nullptr;
    SDL_GPUGraphicsPipeline *pipeline_mrt = nullptr;
    // same pipeline with depth write OFF for MODE_FLATQUAD_DECAL (vehicle
    // decals): coplanar decals resolve by painter's order instead of z-fighting
    SDL_GPUGraphicsPipeline *pipeline_decal = nullptr;
    SDL_GPUGraphicsPipeline *pipeline_decal_mrt = nullptr;
    SDL_GPUGraphicsPipeline *shadow_pipeline = nullptr;
    SDL_GPUGraphicsPipeline *terrain_grid_pipeline = nullptr;
    SDL_GPUGraphicsPipeline *terrain_grid_pipeline_mrt = nullptr;
    SDL_GPUGraphicsPipeline *terrain_grid_prepass_pipeline = nullptr;
    SDL_GPUGraphicsPipeline *terrain_grid_shadow_pipeline = nullptr;
    SDL_GPUGraphicsPipeline *post_pipeline = nullptr;
    SDL_GPUGraphicsPipeline *post_bloom_pipeline = nullptr;
    SDL_GPUGraphicsPipeline *bloom_extract_pipeline = nullptr;
    SDL_GPUGraphicsPipeline *bloom_blur_pipeline = nullptr;
    SDL_GPUGraphicsPipeline *bounce_extract_pipeline = nullptr;
    SDL_GPUGraphicsPipeline *bounce_blur_pipeline = nullptr;
    SDL_GPUGraphicsPipeline *bounce_apply_pipeline = nullptr;
    SDL_GPUGraphicsPipeline *water_pipeline = nullptr;
    SDL_GPUGraphicsPipeline *precipitation_pipeline = nullptr;
    SDL_GPUGraphicsPipeline *prepass_pipeline = nullptr;
    SDL_GPUGraphicsPipeline *gtao_pipeline = nullptr;
    SDL_GPUGraphicsPipeline *ao_blur_pipeline = nullptr;
    SDL_GPUGraphicsPipeline *cloud_bake_pipeline = nullptr;
    // blends sprites whose alpha is visible opacity over the finished world
    SDL_GPUGraphicsPipeline *pipeline_translucent = nullptr;
    SDL_GPUGraphicsPipeline *sky_pipeline = nullptr; // far-depth background pass after the world
    SDL_GPUGraphicsPipeline *sky_mrt_pipeline = nullptr;
    cata_shader::shader tilt_shift_shader;
    cata_shader::render_state tilt_shift_state;
    SDL_GPUBuffer *cube_vb = nullptr;
    SDL_GPUBuffer *xquad_vb = nullptr;
    SDL_GPUBuffer *quad_vb = nullptr;
    SDL_GPUBuffer *flatquad_vb = nullptr;
    SDL_GPUSampler *sampler = nullptr;
    SDL_GPUSampler *shadow_sampler = nullptr;
    SDL_GPUSampler *linear_sampler = nullptr;
    SDL_GPUTexture *fallback_tex = nullptr; // 1x1 white, bound when a batch has no atlas
    std::array<frame_slot, FRAME_SLOT_COUNT> slots;
    int latest_ready = -1;
    uint64_t latest_ready_serial = 0;
    uint64_t next_serial = 1;
    // ASCII glyph atlas for sprite-less items (the curses-style fallback):
    // printable chars 32..126 in a 16-column grid, white on transparent
    SDL_Texture *glyph_tex = nullptr;
    int glyph_cell_w = 0;
    int glyph_cell_h = 0;
    int glyph_atlas_w = 0;
    int glyph_atlas_h = 0;
    // Procedural north-arc texture, rebuilt with the renderer.
    SDL_Texture *compass_tex = nullptr;
    int tex_w = 0;
    int tex_h = 0;

    void teardown();
};

struct game_cursor_entry {
    tripoint_bub_ms pos;
    bool highlight = false;
    std::optional<point> subtile;
};

// Pointer-only redraw throttle. Every pointer motion over the 3D view asks for
// a full redraw; while nothing but the pointer has changed, one frame every
// 33 ms is enough for the hover highlight, and the frames skipped in between
// keep the input queue short so a key press is not stuck behind motion events.
constexpr Uint64 POINTER_REDRAW_INTERVAL_MS = 33;
struct pointer_redraw_state {
    point_abs_ms center;
    int center_z = 0;
    int width = 0;
    int height = 0;
    float yaw = 0.0f;
    float pitch = 0.0f;
    float dist = 0.0f;
    time_point turn;
    uint64_t map_revision = 0;
    uint64_t visibility = 0;
    uint64_t height_serial = 0;
    uint64_t memory_epoch = 0;
    bool captured = false;
    bool same_level_only = false;
    point mouse;
    Uint64 tick = 0;
    bool valid = false;
};

struct frame_profile {
    uint64_t main_tiles = 0;
    uint64_t coarse_tiles = 0;
    uint64_t frustum_tiles = 0;
    uint64_t skipped_submaps = 0;
    uint64_t skipped_levels = 0;
    uint64_t creature_positions = 0;
    uint64_t skipped_submissions = 0;
    uint64_t sprite_cache_hits = 0;
    uint64_t orientation_cache_hits = 0;
    uint64_t instances = 0;
    uint64_t segments = 0;
    uint64_t upload_bytes = 0;
    uint64_t far_columns = 0;
    uint64_t far_submaps = 0;
    uint64_t far_tiles = 0;
    uint64_t far_los_calls = 0;
    uint64_t far_los_hits = 0;
    uint64_t far_instances = 0;
    uint64_t far_pending = 0;
    uint64_t far_cache_size = 0;
    // Rare far-source events, counted per frame and reported as window totals.
    uint64_t far_omt = 0;
    uint64_t far_disk = 0;
    uint64_t far_block_evict = 0;
    uint64_t far_sidecar = 0;
    uint64_t far_sidecar_write = 0;
    uint64_t far_block_gen = 0;
    uint64_t far_block_skip = 0;
    uint64_t height_rebuilds = 0;
    uint64_t height_upload_bytes = 0;
    uint64_t height_instances = 0;
    uint64_t grid_indices = 0;
    uint64_t grid_upload_bytes = 0;
    double height_build_ms = 0.0;
    double far_source_ms = 0.0;
    double far_ms = 0.0;
    double memory_ms = 0.0;
    double gather_ms = 0.0;
    double assembly_ms = 0.0;
    double upload_ms = 0.0;
    double record_ms = 0.0;
    double wait_ms = 0.0;
    double composite_ms = 0.0;
    double grid_ms = 0.0;
    double total_ms = 0.0;
    // Worst single frame of the window, for hitches an average hides.
    double far_omt_ms = 0.0;
    double far_omt_max_ms = 0.0;
    double far_max_ms = 0.0;
    double total_max_ms = 0.0;
    // Milliseconds since the view centre last moved, sampled by the far pass.
    double far_idle_ms = 0.0;

    void add( const frame_profile &other ) {
        main_tiles += other.main_tiles;
        coarse_tiles += other.coarse_tiles;
        frustum_tiles += other.frustum_tiles;
        skipped_submaps += other.skipped_submaps;
        skipped_levels += other.skipped_levels;
        creature_positions += other.creature_positions;
        skipped_submissions += other.skipped_submissions;
        sprite_cache_hits += other.sprite_cache_hits;
        orientation_cache_hits += other.orientation_cache_hits;
        instances += other.instances;
        segments += other.segments;
        upload_bytes += other.upload_bytes;
        far_columns += other.far_columns;
        far_submaps += other.far_submaps;
        far_tiles += other.far_tiles;
        far_los_calls += other.far_los_calls;
        far_los_hits += other.far_los_hits;
        far_instances += other.far_instances;
        far_pending += other.far_pending;
        far_cache_size += other.far_cache_size;
        far_omt += other.far_omt;
        far_disk += other.far_disk;
        far_block_evict += other.far_block_evict;
        far_sidecar += other.far_sidecar;
        far_sidecar_write += other.far_sidecar_write;
        far_block_gen += other.far_block_gen;
        far_block_skip += other.far_block_skip;
        height_rebuilds += other.height_rebuilds;
        height_upload_bytes += other.height_upload_bytes;
        height_instances += other.height_instances;
        grid_indices += other.grid_indices;
        grid_upload_bytes += other.grid_upload_bytes;
        height_build_ms += other.height_build_ms;
        far_source_ms += other.far_source_ms;
        far_ms += other.far_ms;
        memory_ms += other.memory_ms;
        gather_ms += other.gather_ms;
        assembly_ms += other.assembly_ms;
        upload_ms += other.upload_ms;
        record_ms += other.record_ms;
        wait_ms += other.wait_ms;
        composite_ms += other.composite_ms;
        grid_ms += other.grid_ms;
        total_ms += other.total_ms;
        far_omt_ms += other.far_omt_ms;
        far_omt_max_ms = std::max( far_omt_max_ms, other.far_omt_max_ms );
        far_max_ms = std::max( far_max_ms, other.far_max_ms );
        total_max_ms = std::max( total_max_ms, other.total_max_ms );
        far_idle_ms += other.far_idle_ms;
    }
};

struct far_block {
    struct bucket_ref {
        int mode = 0;
        SDL_Texture *atlas = nullptr;
    };
    struct instance {
        uint16_t bucket = 0;
        bool height = false; // z carries a reference-relative terrain height
        float data[INSTANCE_STRIDE / sizeof( float )] {};
    };
    struct cell { // NOLINT(cata-xy)
        // Compact on purpose: a cached block holds one of these per grid cell.
        uint8_t lx = 0;
        uint8_t ly = 0;
        bool height = false;
        SDL_Texture *atlas = nullptr;
        float material[TERRAIN_GRID_MATERIAL_FLOATS] {};
    };
    struct tile {
        uint32_t first_instance = 0;
        uint32_t first_cell = 0;
        uint8_t memory_instances = 0;
        uint8_t structure_instances = 0;
        uint8_t memory_cells = 0;
        uint8_t structure_cells = 0;
        bool memory_tile = false;
    };
    std::vector<bucket_ref> buckets;
    std::vector<instance> instances;
    std::vector<cell> cells;
    std::vector<tile> tiles; // SEEX * SEEY entries, index ly * SEEX + lx
    // Heightfield reference the stored heights were measured against.
    double reference_m = 0.0;
    bool has_memory = false;
    uint64_t memory_signature = 0;
    uint64_t memory_epoch = 0;
    uint64_t neighbor_signature = 0;
    uint64_t validated_frame = 0;
    uint64_t validated_revision = 0;
    // Last frame this block was replayed; the eviction order when the cache fills.
    uint64_t last_used = 0;
};

struct far_block_key {
    tripoint_abs_sm pos;
    uint64_t stamp = 0;
    uint64_t generation = 0;
    bool has_memory = false;
    bool operator==( const far_block_key &other ) const {
        return pos == other.pos && stamp == other.stamp && generation == other.generation &&
               has_memory == other.has_memory;
    }
};

struct far_block_key_hash {
    size_t operator()( const far_block_key &key ) const {
        size_t h = std::hash<int> {}( key.pos.x() );
        h = h * 1000003u + static_cast<size_t>( key.pos.y() );
        h = h * 1000003u + static_cast<size_t>( key.pos.z() );
        h = h * 1000003u + static_cast<size_t>( key.stamp );
        h = h * 1000003u + static_cast<size_t>( key.generation );
        h = h * 1000003u + ( key.has_memory ? 1u : 0u );
        return h;
    }
};

using far_block_cache = std::unordered_map<far_block_key, far_block, far_block_key_hash>;

constexpr size_t FAR_BLOCK_CACHE_MAX = 1024;
// A block's neighbours are re-read this often, or when the map buffer changed.
// A neighbour edit only alters the connection shape of edge tiles.
constexpr uint64_t FAR_BLOCK_REVALIDATE_FRAMES = 16;
// Blocks generated per frame, bounded by time. A submap the budget could not
// reach is left undrawn for this frame instead of being walked tile by tile,
// so filling the cache cannot hitch a frame.
constexpr int FAR_BLOCK_GENERATE_PER_FRAME = 256;
constexpr Uint64 FAR_BLOCK_TIME_BUDGET_MS = 6;


extern terrain_height_state g_terrain_height;
extern terrain_grid_gather g_terrain_grid;
extern uint64_t g_water_instances;
extern std::vector<smooth_lighting::lightmap_texel> g_light_pixels;
extern std::array<uint64_t, OVERMAP_LAYERS> g_light_generations;
extern bool g_light_tint;
extern float g_light_vision_threshold;
extern weather_mask_state g_weather_mask;
extern context g_ctx;
extern frame_slot *g_recording_slot;
extern bool g_available;
extern SDL_Renderer *g_probed_renderer;
extern float g_yaw;
extern float g_pitch;
extern float g_cam_dist;
extern bool g_mouse_captured;
extern bool g_same_level_only;
extern uint64_t g_creature_caster_hash;
extern bool g_cursor_dither_enabled;
extern SDL_FRect g_dest;
extern vec3 g_eye;
extern vec3 g_basis_r;
extern vec3 g_basis_u;
extern vec3 g_basis_f;
extern float g_fov_y;
extern float g_aspect;
extern tripoint_bub_ms g_center;
extern bool g_cam_valid;
extern point g_last_mouse;
extern std::vector<game_cursor_entry> g_game_cursors;
extern pointer_redraw_state g_pointer_redraw;
extern float g_emit_logical_z;
extern bool g_shadow_only_gather;
extern frame_profile g_profile;
extern sprite_info g_cliff_sprite;
extern std::array<float, 3> g_cliff_color;
extern uint64_t g_structure_traits_generation;
extern std::vector<subtile_skin_instance> g_subtile_skins;
extern uint64_t g_far_memory_epoch;

} // namespace render3d::detail

#endif // TILES
#endif // CATA_SRC_LEGACY_FRONTENDS_RENDER3D_RENDER3D_CONTEXT_H
