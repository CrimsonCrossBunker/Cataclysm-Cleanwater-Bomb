#pragma once
#ifndef CATA_SRC_LEGACY_FRONTENDS_RENDER25D_RENDER25D_HD2D_GEOM_H
#define CATA_SRC_LEGACY_FRONTENDS_RENDER25D_RENDER25D_HD2D_GEOM_H

#if defined(TILES)

#include <array>
#include <cstdint>
#include <vector>

#include "legacy_frontends/render25d/render25d_hd2d_scene.h"

namespace render25d::hd2d_detail
{

constexpr float PI_F = 3.14159265f;
constexpr float LEVEL_HEIGHT = 1.38f;
constexpr float WALL_TALL_H = 1.38f;
constexpr float WALL_HALF_H = 0.80f;
constexpr float WALL_CUTAWAY_H = 0.42f;
constexpr float SLAB_LOW_H = 0.28f;
constexpr float CABINET_H = 0.92f;
constexpr float CABINET_DEPTH = 0.64f;
constexpr float VEH_CABIN_H = 0.20f;
constexpr float VEH_BODY_H = 0.36f;
constexpr float VEH_ROOF_H = 0.44f;
constexpr float VEH_CUTAWAY_H = 0.24f;

struct hd2d_grid_info {
    int gw = 0;
    int gh = 0;
    int player_gx = -999;
    int player_gy = -999;
    bool player_in_veh = false;
    bool player_near_veh = false;
    std::vector<float> box_h;
    std::vector<float> slab_h;
    std::vector<std::uint8_t> has_vehicle;
    std::vector<std::uint8_t> has_slab;
    std::vector<std::uint8_t> has_bench;
    std::vector<std::uint16_t> mesh_at;
    std::vector<std::uint8_t> is_wall;
    std::vector<std::uint8_t> is_seen;
    std::vector<std::uint8_t> is_known;
    std::vector<std::uint8_t> veh_skirt_emitted;
    std::vector<std::uint16_t> ground_layer;
    std::vector<std::uint16_t> billboard_layer;
    std::vector<std::uint16_t> veh_layer;

    bool in_bounds( int gx, int gy ) const noexcept {
        return gx >= 0 && gy >= 0 && gx < gw && gy < gh;
    }

    float height_at( int gx, int gy ) const noexcept {
        return in_bounds( gx, gy ) ? box_h[static_cast<std::size_t>( gy * gw + gx )] : 0.0f;
    }

    bool is_vehicle( int gx, int gy ) const noexcept {
        return in_bounds( gx, gy ) &&
               has_vehicle[static_cast<std::size_t>( gy * gw + gx )] != 0;
    }

    bool is_slab( int gx, int gy ) const noexcept {
        return in_bounds( gx, gy ) &&
               has_slab[static_cast<std::size_t>( gy * gw + gx )] != 0;
    }

    bool is_bench( int gx, int gy ) const noexcept {
        return in_bounds( gx, gy ) &&
               has_bench[static_cast<std::size_t>( gy * gw + gx )] != 0;
    }

    float slab_height_at( int gx, int gy ) const noexcept {
        return in_bounds( gx, gy ) ? slab_h[static_cast<std::size_t>( gy * gw + gx )] : 0.0f;
    }

    std::uint16_t mesh_id_at( int gx, int gy ) const noexcept {
        return in_bounds( gx, gy ) ? mesh_at[static_cast<std::size_t>( gy * gw + gx )] : 0;
    }

    bool is_wall_at( int gx, int gy ) const noexcept {
        return in_bounds( gx, gy ) &&
               is_wall[static_cast<std::size_t>( gy * gw + gx )] != 0;
    }

    bool is_seen_at( int gx, int gy ) const noexcept {
        return in_bounds( gx, gy ) &&
               is_seen[static_cast<std::size_t>( gy * gw + gx )] != 0;
    }

    bool is_known_at( int gx, int gy ) const noexcept {
        return in_bounds( gx, gy ) &&
               is_known[static_cast<std::size_t>( gy * gw + gx )] != 0;
    }

    bool is_open_floor( int gx, int gy ) const noexcept {
        return in_bounds( gx, gy ) && is_known_at( gx, gy ) && !is_wall_at( gx, gy ) &&
               mesh_id_at( gx, gy ) == 0 && !is_vehicle( gx, gy );
    }
};

struct quad_emit_ctx {
    const sprite_25d &s;
    const sidecar_textures &sc;
    const std::array<float, 4> &uv;
    int gx = 0;
    int gy = 0;
    float wx0 = 0.0f;
    float wz0 = 0.0f;
    float w = 1.0f;
    float h = 1.0f;
    float floor_y = 0.0f;
};

void push_quad( std::vector<gpu_quad_3d> &out,
                std::vector<quad_batch_3d> &batches,
                const sprite_25d &s,
                const sidecar_textures &sc,
                const std::array<float, 3> &origin,
                const std::array<float, 3> &right,
                const std::array<float, 3> &down,
                const std::array<float, 3> &normal,
                const std::array<float, 4> &uv_rect,
                const std::array<float, 4> &color_mod,
                float roughness,
                float edge_tint_mode );

void emit_flat_quad_ex( std::vector<gpu_quad_3d> &out,
                        std::vector<quad_batch_3d> &batches,
                        const sprite_25d &s,
                        const sidecar_textures &sc,
                        float wx0, float wz0, float w, float h, float y,
                        const std::array<float, 4> &uv,
                        float tint, float roughness, float edge_tint_mode );

void emit_extruded_box( const quad_emit_ctx &c, const hd2d_grid_info &info, int view_z,
                        std::vector<gpu_quad_3d> &out,
                        std::vector<quad_batch_3d> &batches );

void emit_thin_wall_panel( const quad_emit_ctx &c, const hd2d_grid_info &info, int view_z,
                           std::vector<gpu_quad_3d> &out,
                           std::vector<quad_batch_3d> &batches );

void emit_low_slab( const quad_emit_ctx &c, const hd2d_grid_info &info, int view_z,
                    std::vector<gpu_quad_3d> &out,
                    std::vector<quad_batch_3d> &batches );

void emit_cabinet_3d( const quad_emit_ctx &c, const hd2d_grid_info &info, int view_z,
                      float yaw_rad,
                      std::vector<gpu_quad_3d> &out,
                      std::vector<quad_batch_3d> &batches );

void emit_vehicle_part( const quad_emit_ctx &c, hd2d_grid_info &info, int view_z,
                        geom_hint eff_geom,
                        std::vector<gpu_quad_3d> &opaque_out,
                        std::vector<quad_batch_3d> &opaque_batches,
                        std::vector<gpu_quad_3d> &overlay_out,
                        std::vector<quad_batch_3d> &overlay_batches );

} // namespace render25d::hd2d_detail

#endif // TILES

#endif // CATA_SRC_LEGACY_FRONTENDS_RENDER25D_RENDER25D_HD2D_GEOM_H
