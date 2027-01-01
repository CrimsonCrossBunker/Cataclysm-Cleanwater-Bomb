#pragma once
#ifndef CATA_SRC_LEGACY_FRONTENDS_RENDER25D_RENDER25D_HD2D_GEOM_H
#define CATA_SRC_LEGACY_FRONTENDS_RENDER25D_RENDER25D_HD2D_GEOM_H

#if defined(TILES)

#include <algorithm>
#include <array>
#include <cmath>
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
    bool terrain_active = false;
    std::vector<float> terrain_corners;
    std::vector<float> terrain_flat_y;
    std::vector<std::uint8_t> terrain_mode;
    std::vector<float> water_depth;
    std::vector<std::uint8_t> cliff_emitted;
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

    float raw_corner_y( int cx, int cy ) const noexcept {
        if( !terrain_active || terrain_corners.empty() ) {
            return 0.0f;
        }
        const int sx = std::clamp( cx, 0, gw );
        const int sy = std::clamp( cy, 0, gh );
        return terrain_corners[static_cast<std::size_t>( sy * ( gw + 1 ) + sx )];
    }

    float cell_center_y( int gx, int gy ) const noexcept {
        if( !terrain_active || terrain_corners.empty() ) {
            return 0.0f;
        }
        const int cx = std::clamp( gx, 0, gw - 1 );
        const int cy = std::clamp( gy, 0, gh - 1 );
        const std::size_t idx = static_cast<std::size_t>( cy * gw + cx );
        if( terrain_mode[idx] >= 1 && std::isfinite( terrain_flat_y[idx] ) ) {
            return terrain_flat_y[idx];
        }
        return 0.25f * ( raw_corner_y( cx, cy ) + raw_corner_y( cx + 1, cy ) +
                         raw_corner_y( cx, cy + 1 ) + raw_corner_y( cx + 1, cy + 1 ) );
    }

    float surface_corner_y( int gx, int gy, int ox, int oy ) const noexcept {
        if( !terrain_active || terrain_corners.empty() ) {
            return 0.0f;
        }
        const int cx = std::clamp( gx, 0, gw - 1 );
        const int cy = std::clamp( gy, 0, gh - 1 );
        const std::size_t idx = static_cast<std::size_t>( cy * gw + cx );
        if( terrain_mode[idx] == 1 && std::isfinite( terrain_flat_y[idx] ) ) {
            return terrain_flat_y[idx];
        }
        if( terrain_mode[idx] == 2 ) {
            const int vx = gx + ox;
            const int vy = gy + oy;
            return 0.25f * ( cell_center_y( vx - 1, vy - 1 ) + cell_center_y( vx, vy - 1 ) +
                             cell_center_y( vx - 1, vy ) + cell_center_y( vx, vy ) );
        }
        return raw_corner_y( gx + ox, gy + oy );
    }

    float water_depth_cell( int gx, int gy ) const noexcept {
        if( !terrain_active || water_depth.empty() ) {
            return 0.0f;
        }
        const int cx = std::clamp( gx, 0, gw - 1 );
        const int cy = std::clamp( gy, 0, gh - 1 );
        return water_depth[static_cast<std::size_t>( cy * gw + cx )];
    }

    float water_depth_at_corner( int gx, int gy, int ox, int oy ) const noexcept {
        if( !terrain_active || water_depth.empty() ) {
            return 0.0f;
        }
        const int vx = gx + ox;
        const int vy = gy + oy;
        return 0.25f * ( water_depth_cell( vx - 1, vy - 1 ) + water_depth_cell( vx, vy - 1 ) +
                         water_depth_cell( vx - 1, vy ) + water_depth_cell( vx, vy ) );
    }

    float bed_corner_y( int gx, int gy, int ox, int oy ) const noexcept {
        return surface_corner_y( gx, gy, ox, oy ) - water_depth_at_corner( gx, gy, ox, oy );
    }

    std::array<float, 3> cell_slope_normal( int gx, int gy ) const noexcept {
        if( !terrain_active ) {
            return { 0.0f, 1.0f, 0.0f };
        }
        const float h00 = surface_corner_y( gx, gy, 0, 0 );
        const float h10 = surface_corner_y( gx, gy, 1, 0 );
        const float h01 = surface_corner_y( gx, gy, 0, 1 );
        const float h11 = surface_corner_y( gx, gy, 1, 1 );
        const float nx = ( h00 + h01 ) - ( h10 + h11 );
        const float ny = 2.0f;
        const float nz = ( h00 + h10 ) - ( h01 + h11 );
        const float len = std::sqrt( nx * nx + ny * ny + nz * nz );
        if( len < 1.0e-5f ) {
            return { 0.0f, 1.0f, 0.0f };
        }
        return { nx / len, ny / len, nz / len };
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

void push_quad_twisted( std::vector<gpu_quad_3d> &out,
                        std::vector<quad_batch_3d> &batches,
                        const sprite_25d &s,
                        const sidecar_textures &sc,
                        const std::array<float, 3> &origin,
                        const std::array<float, 3> &right,
                        const std::array<float, 3> &down,
                        float twist_y,
                        const std::array<float, 3> &normal,
                        const std::array<float, 4> &uv_rect,
                        const std::array<float, 4> &color_mod,
                        float roughness,
                        float edge_tint_mode );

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

void emit_terrain_ground( const quad_emit_ctx &c, hd2d_grid_info &info,
                          float y_bias,
                          std::vector<gpu_quad_3d> &opaque_out,
                          std::vector<quad_batch_3d> &opaque_batches,
                          std::vector<gpu_quad_3d> &overlay_out,
                          std::vector<quad_batch_3d> &overlay_batches );

void emit_terrain_decal( const quad_emit_ctx &c, const hd2d_grid_info &info,
                         float y_bias,
                         std::vector<gpu_quad_3d> &overlay_out,
                         std::vector<quad_batch_3d> &overlay_batches );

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
