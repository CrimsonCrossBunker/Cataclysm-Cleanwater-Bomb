#pragma once
#ifndef CATA_SRC_LEGACY_FRONTENDS_RENDER3D_RENDER3D_INTERNAL_H
#define CATA_SRC_LEGACY_FRONTENDS_RENDER3D_RENDER3D_INTERNAL_H

#if defined(TILES)

#include <array>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <unordered_map>
#include <vector>

#include <SDL3/SDL.h>
#include <SDL3/SDL_gpu.h>

#include "domains/map/map_scale_constants.h"
#include "domains/map/point.h"
#include "domains/systems/color_grading_mask.h"
#include "domains/systems/game_constants.h"
#include "legacy_frontends/sdl/cata_shader.h"
#include "legacy_frontends/sdl/cata_tiles.h"

namespace render3d::detail
{

constexpr int REGION_RADIUS = 24;
constexpr int REGION_SIZE = REGION_RADIUS * 2 + 1;
constexpr int VIEW_RADIUS = 60;
constexpr int VIEW_SIZE = VIEW_RADIUS * 2 + 1;

constexpr int FAR_SUBMAP_RADIUS = 256;
constexpr int INITIAL_FAR_SUBMAP_RADIUS = 128;
constexpr int FAR_MEMORY_RADIUS = 128;
constexpr int FAR_LOD_LEVEL_INSTANCES =
    ( ( FAR_SUBMAP_RADIUS * 2 + 1 ) * ( FAR_SUBMAP_RADIUS * 2 + 1 ) -
      VIEW_SIZE * VIEW_SIZE ) * 2;
constexpr int INITIAL_FAR_LOD_INSTANCES =
    ( ( INITIAL_FAR_SUBMAP_RADIUS * 2 + 1 ) * ( INITIAL_FAR_SUBMAP_RADIUS * 2 + 1 ) -
      VIEW_SIZE * VIEW_SIZE ) * 2;
constexpr int FAR_LOD_MAX_INSTANCES = FAR_LOD_LEVEL_INSTANCES * ( OVERMAP_HEIGHT + 1 );

constexpr int NEAR_DRAW_INSTANCES = VIEW_SIZE * VIEW_SIZE * 6 +
                                    REGION_SIZE * REGION_SIZE * 6 * ( OVERMAP_DEPTH + OVERMAP_HEIGHT );
constexpr int INITIAL_DRAW_INSTANCES = NEAR_DRAW_INSTANCES + INITIAL_FAR_LOD_INSTANCES;
constexpr int MAX_DRAW_INSTANCES = NEAR_DRAW_INSTANCES + FAR_LOD_MAX_INSTANCES;
constexpr int INSTANCE_STRIDE = 64;

constexpr float LEVEL_HEIGHT = 2.6f;
constexpr float FLOOR_THICK = 0.1f;
constexpr float WALL_HEIGHT = LEVEL_HEIGHT - FLOOR_THICK * 0.5f;
constexpr float TREE_HEIGHT = 3.0f;
constexpr float SHRUB_HEIGHT = 0.9f;
constexpr float FURN_QUAD_HEIGHT = 1.2f;
constexpr float PANEL_HEIGHT = 1.4f;
constexpr float PANEL_THICK = 0.1f;
constexpr float FENCE_HEIGHT = 1.5f;
constexpr float CREATURE_BASE_HEIGHT = 1.8f;
constexpr float CHARACTER_SIZE_SCALE = 0.85f;
constexpr float ITEM_HEIGHT = 0.5f;

constexpr float FIELD_DECAL_Z = 0.002f;
constexpr float FIELD_DECAL_STAGGER = 0.0005f;
constexpr float FIELD_RISER_HEIGHT = 1.4f;
constexpr float FIELD_RISER_OFFSET = 0.008f;
constexpr float FLAT_UTILITY_Z = 0.006f;

constexpr float VEH_DECAL_Z = 0.004f;
constexpr float VEH_PANEL_BASE_Z = 0.02f;
constexpr float VEH_PANEL_ZSCALE = 0.9f;
constexpr float VEH_WSH_BASE_Z = 0.55f;
constexpr float VEH_WSH_H = 0.8f;
constexpr float VEH_ROOF_Z = 1.35f;
constexpr float VEH_BODY_BASE = 0.35f;
constexpr float VEH_BODY_PER_SPILL = 0.9f;
constexpr float VEH_PROX_HIDE_DIST = 5.0f;
constexpr float VEH_WSH_GLASS_FRAC = 12.0f / 32.0f;
constexpr float VEH_MIRROR_Z = 0.80f;

constexpr int COMPASS_ATLAS_SIZE = 256;
constexpr float COMPASS_ARC_RADIUS_UV = 0.78f;
constexpr float COMPASS_QUAD_SIZE = 3.0f;
constexpr float COMPASS_WAIST_Z = 0.82f;

constexpr int SUBTILE_EDGE = 2;

constexpr int CREATURE_HOSTILE_FLAG = 1 << 11;
constexpr int CREATURE_NEUTRAL_FLAG = 1 << 12;
constexpr int CREATURE_FRIENDLY_FLAG = 1 << 13;
constexpr int INST_FLAG_TRANSLUCENT = 1 << 14;
constexpr int INST_FLAG_SOURCE_RGB = 1 << 15;

constexpr float CULL_XY_MARGIN = 5.0f;
constexpr float CULL_Z_BELOW = 4.0f;
constexpr float CULL_Z_ABOVE = 5.0f;

constexpr size_t FRAME_SLOT_COUNT = 2;

enum draw_mode : int {
    MODE_BOX = 0,
    MODE_XQUAD = 1,
    MODE_BILLBOARD = 2,
    MODE_BILLBOARD_SNAP = 3,
    MODE_LINEQUAD = 4,
    MODE_FLATQUAD = 5,
    MODE_FLATQUAD_DECAL = 6,
    MODE_LINEQUAD_DECAL = 7
};

struct mat4 {
    float c[16];
};

struct vec3 {
    float x, y, z;
};

struct view_frustum {
    std::array<std::array<float, 4>, 6> planes{};
};

inline bool aabb_in_frustum( const view_frustum &f, const vec3 &min, const vec3 &max )
{
    for( const std::array<float, 4> &p : f.planes ) {
        const vec3 v{ p[0] >= 0.0f ? max.x : min.x,
                      p[1] >= 0.0f ? max.y : min.y,
                      p[2] >= 0.0f ? max.z : min.z };
        if( p[0] * v.x + p[1] * v.y + p[2] * v.z + p[3] < 0.0f ) {
            return false;
        }
    }
    return true;
}

inline bool aabb_fully_in_frustum( const view_frustum &f, const vec3 &min, const vec3 &max )
{
    for( const std::array<float, 4> &p : f.planes ) {
        const vec3 v{ p[0] >= 0.0f ? min.x : max.x,
                      p[1] >= 0.0f ? min.y : max.y,
                      p[2] >= 0.0f ? min.z : max.z };
        if( p[0] * v.x + p[1] * v.y + p[2] * v.z + p[3] < 0.0f ) {
            return false;
        }
    }
    return true;
}

inline bool bounds_in_frustum( const view_frustum &f, const float x0, const float y0,
                               const float x1, const float y1, const float wz )
{
    return aabb_in_frustum( f, { x0 - CULL_XY_MARGIN, y0 - CULL_XY_MARGIN, wz - CULL_Z_BELOW },
    { x1 + CULL_XY_MARGIN, y1 + CULL_XY_MARGIN, wz + CULL_Z_ABOVE } );
}

inline bool bounds_fully_in_frustum( const view_frustum &f, const float x0, const float y0,
                                     const float x1, const float y1, const float wz )
{
    return aabb_fully_in_frustum( f, { x0 - CULL_XY_MARGIN, y0 - CULL_XY_MARGIN, wz - CULL_Z_BELOW },
    { x1 + CULL_XY_MARGIN, y1 + CULL_XY_MARGIN, wz + CULL_Z_ABOVE } );
}

inline bool tile_in_frustum( const view_frustum &f, const point d, const float wz )
{
    return bounds_in_frustum( f, static_cast<float>( d.x ), static_cast<float>( d.y ),
                              static_cast<float>( d.x + 1 ), static_cast<float>( d.y + 1 ), wz );
}

enum class frame_slot_state {
    empty,
    recording,
    in_flight,
    ready
};

struct frame_slot {
    SDL_GPUTexture *color_tex = nullptr;
    SDL_GPUTexture *depth_tex = nullptr;
    SDL_Texture *color_tex_sdl = nullptr;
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
    SDL_GPUDevice *device = nullptr;
    SDL_GPUGraphicsPipeline *pipeline = nullptr;
    SDL_GPUGraphicsPipeline *pipeline_decal = nullptr;
    SDL_GPUGraphicsPipeline *pipeline_translucent = nullptr;
    SDL_GPUGraphicsPipeline *sky_pipeline = nullptr;
    cata_shader::shader tilt_shift_shader;
    cata_shader::render_state tilt_shift_state;
    SDL_GPUBuffer *cube_vb = nullptr;
    SDL_GPUBuffer *xquad_vb = nullptr;
    SDL_GPUBuffer *quad_vb = nullptr;
    SDL_GPUBuffer *flatquad_vb = nullptr;
    SDL_GPUSampler *sampler = nullptr;
    SDL_GPUTexture *fallback_tex = nullptr;
    std::array<frame_slot, FRAME_SLOT_COUNT> slots;
    int latest_ready = -1;
    uint64_t latest_ready_serial = 0;
    uint64_t next_serial = 1;
    SDL_Texture *glyph_tex = nullptr;
    int glyph_cell_w = 0;
    int glyph_cell_h = 0;
    int glyph_atlas_w = 0;
    int glyph_atlas_h = 0;
    SDL_Texture *compass_tex = nullptr;
    int tex_w = 0;
    int tex_h = 0;

    void teardown();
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
    double far_source_ms = 0.0;
    double far_ms = 0.0;
    double memory_ms = 0.0;
    double gather_ms = 0.0;
    double assembly_ms = 0.0;
    double upload_ms = 0.0;
    double record_ms = 0.0;
    double wait_ms = 0.0;
    double composite_ms = 0.0;
    double total_ms = 0.0;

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
        far_source_ms += other.far_source_ms;
        far_ms += other.far_ms;
        memory_ms += other.memory_ms;
        gather_ms += other.gather_ms;
        assembly_ms += other.assembly_ms;
        upload_ms += other.upload_ms;
        record_ms += other.record_ms;
        wait_ms += other.wait_ms;
        composite_ms += other.composite_ms;
        total_ms += other.total_ms;
    }
};

struct sprite_info {
    SDL_Texture *atlas = nullptr;
    float u0 = 0.0f, v0 = 0.0f, u1 = 0.0f, v1 = 0.0f;
    float gu0 = 0.0f, gv0 = 0.0f, gu1 = 0.0f, gv1 = 0.0f;
    std::shared_ptr<const sprite_alpha_profile> alpha_profile;
    float aspect = 1.0f;
    int px_w = 0;
    int px_h = 0;
    point offset = point::zero;
    float base_drop = 0.0f;
    bool has_transparency = false;
    bool translucent = false;
    bool frozen_fallback = false;
    float opacity = 1.0f;
    bool vertex_color_is_source = false;
};

struct sprite_lookup_3d {
    sprite_info fg;
    bool fg_tex = false;
    sprite_info bg;
    bool bg_tex = false;
    bool multitile = false;
    int fg_count = 0;
    int fg_index = -1;
    int bg_count = 0;
    int bg_index = -1;
    int fg_rot4 = 0;
    point offset;
    std::string resolved_id;
};

struct instance_bucket {
    int mode = MODE_BOX;
    SDL_Texture *atlas = nullptr;
    std::vector<float> data;
};

struct bucket_key {
    int mode;
    SDL_Texture *atlas;
    bool operator==( const bucket_key &other ) const {
        return mode == other.mode && atlas == other.atlas;
    }
};

struct bucket_key_hash {
    size_t operator()( const bucket_key &key ) const {
        size_t h = std::hash<SDL_Texture *> {}( key.atlas );
        h ^= std::hash<int> {}( key.mode ) + 0x9e3779b9u + ( h << 6 ) + ( h >> 2 );
        return h;
    }
};

using bucket_index_map = std::unordered_map<bucket_key, size_t, bucket_key_hash>;

struct bucket_collector {
    std::vector<instance_bucket> &buckets;
    size_t &bucket_count;
    bucket_index_map &bucket_index;
    bucket_key last_key{ -1, nullptr };
    size_t last_index = 0;

    std::vector<float> &for_mode( int mode, SDL_Texture *atlas );
};

struct decal_instance {
    int mode = MODE_FLATQUAD_DECAL;
    SDL_Texture *atlas = nullptr;
    float f[INSTANCE_STRIDE / sizeof( float )] = {};
    float sort_key = 0.0f;
};

struct instance_sink {
    float *data;
    // Intentional implicit conversions keep the instance emission call sites small.
    // NOLINTNEXTLINE(google-explicit-constructor)
    instance_sink( float *data ) : data( data ) {}
    // NOLINTNEXTLINE(google-explicit-constructor)
    instance_sink( std::vector<float> &out ) {
        const size_t offset = out.size();
        out.resize( offset + INSTANCE_STRIDE / sizeof( float ) );
        data = out.data() + offset;
    }
};

struct draw_segment {
    int mode;
    SDL_Texture *atlas;
    int first_instance;
    int num_instances;
    bool translucent = false;
};

struct tile_tone {
    float shade = 1.0f;
    float sat = 1.0f;
};

struct vert_uniforms {
    mat4 mvp;
    std::array<float, 4> cam_right;
    std::array<float, 4> cam_up;
    std::array<float, 4> params;
    std::array<float, 4> sun_dir;
};

struct frag_uniforms {
    std::array<float, 4> eye_pos;
    std::array<float, 4> player_pos;
    std::array<float, 4> cam_right;
    std::array<float, 4> cam_up;
    std::array<float, 4> mask_params;
    std::array<float, 4> memory_params;
    std::array<float, 4> memory_dark;
    std::array<float, 4> memory_light;
    std::array<float, 4> nv_params;
    std::array<float, 4> cursor_params;
    std::array<float, 4> effect_params;
};

struct sky_uniforms {
    std::array<float, 4> cam_right;
    std::array<float, 4> cam_up;
    std::array<float, 4> cam_forward;
    std::array<float, 4> sun_dir;
    std::array<float, 4> params;
    std::array<float, 4> wind;
};

extern context g_ctx;
extern frame_slot *g_recording_slot;
extern frame_profile g_profile;
extern vec3 g_basis_f;
extern bool g_same_level_only;

void write_status( const std::string &msg );
bool profiling_enabled();
Uint64 profile_ticks( bool enabled );
double profile_ms( Uint64 begin, Uint64 end );
SDL_GPUTexture *gpu_texture_of( SDL_Texture *texture );
bool glyph_sprite( char32_t cp, sprite_info &out );
void push_instance( instance_sink out, float dx, float dy,
                    float z, float sx, float sy, float sz,
                    const sprite_info &spr, float r, float g, float b,
                    bool no_discard = false, int rota4 = 0,
                    bool side_strip = false, float pad_value = -1.0f,
                    bool ghost = false, float saturation = 1.0f,
                    bool memory = false, bool soft_alpha = false,
                    bool edge_skirt = false, int creature_relation = 0 );
void push_lod_instance( instance_sink out, float dx, float dy,
                        float z, float sx, float sy, float sz,
                        const sprite_info &spr, float r, float g, float b,
                        bool no_discard = false );
bool lookup_sprite_layers_3d( cata_tiles *tiles, const std::string &id,
                              TILE_CATEGORY cat, const tripoint_bub_ms &p,
                              int subtile, int rota, bool force_rota,
                              sprite_lookup_3d &out, const std::string &variant = "",
                              const std::optional<color_grading_mask> &requested_mask = std::nullopt,
                              bool frozen_fallback = false );
bool lookup_sprite( cata_tiles *tiles, const std::string &id, TILE_CATEGORY cat,
                    const tripoint_bub_ms &p, sprite_info &out, int rot = 0,
                    int *rot4_out = nullptr, const std::string &variant = "",
                    const std::optional<color_grading_mask> &mask = std::nullopt,
                    bool frozen_fallback = false );
bool door_or_window( const ter_t &t );
bool wall_opening( const ter_t &t );
bool upright_equipment_terrain( const ter_t &t );
bool skip_untextured_terrain_surface( const ter_t &t );

} // namespace render3d::detail

#endif // TILES
#endif // CATA_SRC_LEGACY_FRONTENDS_RENDER3D_RENDER3D_INTERNAL_H
