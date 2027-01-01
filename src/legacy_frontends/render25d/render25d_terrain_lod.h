#pragma once
#ifndef CATA_SRC_LEGACY_FRONTENDS_RENDER25D_RENDER25D_TERRAIN_LOD_H
#define CATA_SRC_LEGACY_FRONTENDS_RENDER25D_RENDER25D_TERRAIN_LOD_H

#if defined(TILES)

#include <cstddef>
#include <cstdint>
#include <list>
#include <unordered_map>
#include <vector>

#include "legacy_frontends/sdl/sdl_wrappers.h"

namespace render25d
{
struct camera_3d_state;
struct frame_25d;
struct mesh_instance_3d;
struct mesh_batch_3d;

struct lod_terrain_vertex {
    float pos[3];       // cache-relative X, elevation metres Y, cache-relative Z
    float normal[3];    // unit world normal
    float color_mat[4]; // rgb = sRGB biome color, a = material_flag (0.82 land, 0.86 water)
};

static_assert( sizeof( lod_terrain_vertex ) == 40, "lod_terrain_vertex must be 40 bytes" );

namespace detail
{

struct context_25d;

struct lod_chunk_key {
    int lod = 0;
    int cx = 0;
    int cy = 0;

    bool operator==( const lod_chunk_key &o ) const noexcept {
        return lod == o.lod && cx == o.cx && cy == o.cy;
    }
};

struct lod_chunk_key_hash {
    std::size_t operator()( const lod_chunk_key &k ) const noexcept {
        std::size_t h = static_cast<std::size_t>( k.lod ) * 73856093u;
        h ^= static_cast<std::size_t>( k.cx ) * 19349663u;
        h ^= static_cast<std::size_t>( k.cy ) * 83492791u;
        return h;
    }
};

struct lod_chunk_data {
    std::vector<lod_terrain_vertex> verts;
    std::vector<Uint32> indices;
    std::list<lod_chunk_key>::iterator lru_it;
};

struct lod_terrain_state {
    SDL_GPUGraphicsPipeline *pipeline = nullptr;
    SDL_GPUBuffer *vb = nullptr;
    SDL_GPUBuffer *ib = nullptr;
    SDL_GPUTransferBuffer *tb = nullptr;
    std::size_t vb_capacity = 0;
    std::size_t ib_capacity = 0;
    std::size_t tb_capacity = 0;
    Uint32 index_count = 0;

    std::uint64_t atlas_serial = 0;
    int cache_origin_x = 0;
    int cache_origin_y = 0;
    bool origin_valid = false;
    bool active_this_frame = false;

    std::unordered_map<lod_chunk_key, lod_chunk_data, lod_chunk_key_hash> chunks;
    std::list<lod_chunk_key> lru;
    std::vector<lod_terrain_vertex> pending_verts;
    std::vector<Uint32> pending_indices;
    bool pending_upload = false;
    std::uint64_t last_upload_hash = 0;
};

bool ensure_lod_terrain_pipeline( context_25d &ctx );
bool prepare_lod_terrain( context_25d &ctx, const camera_3d_state &cam );
bool upload_lod_terrain( context_25d &ctx, SDL_GPUCommandBuffer *cmd );
void draw_lod_terrain_mrt_pass( SDL_GPURenderPass *pass, context_25d &ctx,
                                SDL_GPUCommandBuffer *cmd, const camera_3d_state &cam );
void append_lod_forest_props( const frame_25d &frame,
                              const camera_3d_state &cam,
                              context_25d &ctx,
                              std::vector<mesh_instance_3d> &mesh_out,
                              std::vector<mesh_batch_3d> &mesh_batches );
void release_lod_terrain( context_25d &ctx );

} // namespace detail
} // namespace render25d

#endif // TILES

#endif // CATA_SRC_LEGACY_FRONTENDS_RENDER25D_RENDER25D_TERRAIN_LOD_H
