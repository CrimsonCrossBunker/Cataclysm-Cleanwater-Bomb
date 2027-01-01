#pragma once
#ifndef CATA_SRC_LEGACY_FRONTENDS_RENDER25D_RENDER25D_HD2D_SCENE_H
#define CATA_SRC_LEGACY_FRONTENDS_RENDER25D_RENDER25D_HD2D_SCENE_H

#if defined(TILES)

#include <vector>

#include "domains/map/point.h"
#include "legacy_frontends/render25d/render25d_frame.h"
#include "legacy_frontends/render25d/render25d_gpu.h"

namespace render25d
{

struct quad_batch_3d {
    SDL_GPUTexture *atlas = nullptr;
    SDL_GPUTexture *emissive = nullptr;
    SDL_GPUTexture *normal = nullptr;
    Uint32 first = 0;
    Uint32 count = 0;
};

camera_3d_state build_hd2d_camera( const frame_25d &frame,
                                   bool hd2d_enabled,
                                   float pitch_deg,
                                   float yaw_deg = 0.0f ) noexcept;

bool unproject_screen_to_2d_px( const camera_3d_state &cam,
                                const point &scr_pos,
                                const point &win_size,
                                float &out_x,
                                float &out_y ) noexcept;

void build_hd2d_quads( const frame_25d &frame,
                       const camera_3d_state &cam,
                       detail::context_25d &ctx,
                       std::vector<gpu_quad_3d> &opaque_out,
                       std::vector<quad_batch_3d> &opaque_batches,
                       std::vector<gpu_quad_3d> &overlay_out,
                       std::vector<quad_batch_3d> &overlay_batches,
                       std::vector<mesh_instance_3d> &mesh_out,
                       std::vector<mesh_batch_3d> &mesh_batches );

} // namespace render25d

#endif // TILES

#endif // CATA_SRC_LEGACY_FRONTENDS_RENDER25D_RENDER25D_HD2D_SCENE_H
