#pragma once
#ifndef CATA_SRC_LEGACY_FRONTENDS_RENDER25D_RENDER25D_GPU_H
#define CATA_SRC_LEGACY_FRONTENDS_RENDER25D_RENDER25D_GPU_H

#if defined(TILES)

#include <array>
#include <cstddef>
#include <cstdint>
#include <string>

#include "legacy_frontends/render25d/render25d_effects.h"
#include "legacy_frontends/render25d/render25d_frame.h"
#include "legacy_frontends/render25d/render25d_materials.h"
#include "legacy_frontends/render25d/render25d_mesh.h"
#include "legacy_frontends/render25d/render25d_terrain_lod.h"
#include "legacy_frontends/sdl/sdl_wrappers.h"

namespace render25d::detail
{

constexpr int BLOOM_LEVELS = 5;
constexpr int SHADOW_MAP_SIZE = 2048;

struct context_25d {
    SDL_GPUDevice *device = nullptr;
    SDL_Renderer *renderer = nullptr;

    SDL_GPUGraphicsPipeline *shadow_pipeline = nullptr;
    SDL_GPUGraphicsPipeline *sprite_mrt_pipeline = nullptr;
    SDL_GPUGraphicsPipeline *sprite_mrt_overlay_pipeline = nullptr;
    SDL_GPUGraphicsPipeline *lighting_pipeline = nullptr;
    SDL_GPUGraphicsPipeline *water_pipeline = nullptr;
    SDL_GPUGraphicsPipeline *particles_pipeline = nullptr;
    SDL_GPUGraphicsPipeline *bloom_extract_pipeline = nullptr;
    SDL_GPUGraphicsPipeline *bloom_blur_pipeline = nullptr;
    SDL_GPUGraphicsPipeline *tonemap_pipeline = nullptr;

    SDL_GPUSampler *nearest_sampler = nullptr;
    SDL_GPUSampler *linear_sampler = nullptr;

    SDL_GPUBuffer *quad_vb = nullptr;
    SDL_GPUBuffer *instance_vb = nullptr;
    SDL_GPUTransferBuffer *instance_tb = nullptr;
    std::size_t instance_capacity = 0;

    SDL_GPUBuffer *particle_vb = nullptr;
    SDL_GPUTransferBuffer *particle_tb = nullptr;
    std::size_t particle_capacity = 0;

    SDL_GPUTexture *tile_grid_tex = nullptr;
    SDL_GPUTransferBuffer *tile_grid_tb = nullptr;
    int tile_grid_w = 0;
    int tile_grid_h = 0;

    SDL_GPUTexture *fallback_emissive = nullptr;
    SDL_GPUTexture *fallback_normal = nullptr;
    sidecar_cache sidecars;
    effects_simulator effects;
    mesh_library meshes;
    lod_terrain_state lod_terrain;

    SDL_GPUTexture *albedo_hdr = nullptr;
    SDL_GPUTexture *emissive_hdr = nullptr;
    SDL_GPUTexture *gbuffer = nullptr;
    SDL_GPUTexture *world_pos_rt = nullptr;
    SDL_GPUTexture *depth_tex = nullptr;
    SDL_GPUTexture *shadow_map_tex = nullptr;
    SDL_GPUTexture *lit_hdr = nullptr;
    SDL_GPUTexture *scene_hdr = nullptr;
    std::array<SDL_GPUTexture *, BLOOM_LEVELS> bloom_a{};
    std::array<SDL_GPUTexture *, BLOOM_LEVELS> bloom_b{};
    std::array<int, BLOOM_LEVELS> bloom_w{};
    std::array<int, BLOOM_LEVELS> bloom_h{};
    SDL_GPUTexture *output_rgba8 = nullptr;
    SDL_Texture *output_sdl = nullptr;
    int target_w = 0;
    int target_h = 0;

    bool init_failed = false;
    bool last_camera_valid = false;
    bool orbit_dragging = false;
    bool pitch_custom = false;
    int last_option_pitch = 40;
    float live_pitch_deg = 40.0f;
    float live_yaw_deg = 0.0f;
    Uint64 last_mid_click_ms = 0;
    camera_3d_state last_camera{};
    frame_25d frame;
};

context_25d &get_context();

SDL_GPUShader *load_shader( SDL_GPUDevice *device, const std::string &basename,
                            SDL_GPUShaderStage stage, unsigned int num_uniform_buffers,
                            unsigned int num_samplers );

bool ensure_pipelines_and_static( context_25d &ctx, SDL_Renderer *renderer,
                                  SDL_GPUDevice *device );
bool ensure_targets( context_25d &ctx, SDL_Renderer *renderer, int width, int height );
bool ensure_instance_capacity( context_25d &ctx, std::size_t count );
bool ensure_particle_capacity( context_25d &ctx, std::size_t count );
bool ensure_tile_grid_texture( context_25d &ctx, int width, int height );
void release_targets( context_25d &ctx );
void teardown_context( context_25d &ctx );

} // namespace render25d::detail

#endif // TILES

#endif // CATA_SRC_LEGACY_FRONTENDS_RENDER25D_RENDER25D_GPU_H
