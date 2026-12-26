#include "legacy_frontends/render25d/render25d_hd2d_scene.h"

#if defined(TILES)

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdlib>

namespace render25d
{
namespace
{

constexpr float PI_F = 3.14159265f;
constexpr float HD2D_PITCH_RAD = 50.0f * PI_F / 180.0f;
constexpr float HD2D_FOV_Y_RAD = 32.0f * PI_F / 180.0f;
constexpr float BILLBOARD_TILT_COS = 0.9659258f; // cos(15 deg)
constexpr float BILLBOARD_TILT_SIN = 0.2588190f; // sin(15 deg)
constexpr float LEVEL_HEIGHT = 1.15f;
constexpr float WALL_TALL_H = 1.15f;
constexpr float WALL_HALF_H = 0.72f;
constexpr float WALL_CUTAWAY_H = 0.38f;
constexpr float SLAB_LOW_H = 0.24f;
constexpr float VEH_CABIN_H = 0.14f;
constexpr float VEH_BODY_H = 0.34f;

struct hd2d_grid_info {
    int gw = 0;
    int gh = 0;
    int player_gx = -999;
    int player_gy = -999;
    std::vector<float> box_h;
    std::vector<uint8_t> has_vehicle;
    std::vector<uint8_t> has_slab;
    std::vector<uint16_t> ground_layer;
    std::vector<uint16_t> billboard_layer;
    std::vector<uint16_t> veh_layer;

    bool in_bounds( int gx, int gy ) const noexcept {
        return gx >= 0 && gy >= 0 && gx < gw && gy < gh;
    }

    float height_at( int gx, int gy ) const noexcept {
        if( !in_bounds( gx, gy ) ) {
            return 0.0f;
        }
        return box_h[static_cast<std::size_t>( gy * gw + gx )];
    }

    bool is_vehicle( int gx, int gy ) const noexcept {
        if( !in_bounds( gx, gy ) ) {
            return false;
        }
        return has_vehicle[static_cast<std::size_t>( gy * gw + gx )] != 0;
    }

    bool is_slab( int gx, int gy ) const noexcept {
        if( !in_bounds( gx, gy ) ) {
            return false;
        }
        return has_slab[static_cast<std::size_t>( gy * gw + gx )] != 0;
    }
};

float box_height_for_geom( const geom_hint geom ) noexcept
{
    switch( geom ) {
        case geom_hint::wall_tall:
            return WALL_TALL_H;
        case geom_hint::wall_half:
            return WALL_HALF_H;
        default:
            return 0.0f;
    }
}

bool is_cutaway_wall( const sprite_25d &s, const int view_z,
                      const hd2d_grid_info &info, const int gx, const int gy ) noexcept
{
    return s.z_delta == view_z &&
           s.geom == geom_hint::wall_tall &&
           gy > info.player_gy && gy <= info.player_gy + 2 &&
           std::abs( gx - info.player_gx ) <= 1;
}

std::array<float, 4> compute_flipped_uv( const sprite_25d &s ) noexcept
{
    float u0 = s.uv_rect[0];
    float v0 = s.uv_rect[1];
    float u1 = s.uv_rect[2];
    float v1 = s.uv_rect[3];
    const int flip_bits = static_cast<int>( s.flip_flags + 0.5f );
    if( ( flip_bits & 1 ) != 0 ) {
        std::swap( u0, u1 );
    }
    if( ( flip_bits & 2 ) != 0 ) {
        std::swap( v0, v1 );
    }
    return { u0, v0, u1, v1 };
}

void push_quad( std::vector<gpu_quad_3d> &out,
                std::vector<quad_batch_3d> &batches,
                const sprite_25d &s,
                const sidecar_textures &sc,
                const std::array<float, 3> &origin,
                const std::array<float, 3> &right,
                const std::array<float, 3> &down,
                const std::array<float, 3> &normal,
                const std::array<float, 4> &uv_rect,
                const std::array<float, 4> &color_mod )
{
    gpu_quad_3d q{};
    q.origin_w[0] = origin[0];
    q.origin_w[1] = origin[1];
    q.origin_w[2] = origin[2];
    q.right_w[0] = right[0];
    q.right_w[1] = right[1];
    q.right_w[2] = right[2];
    q.down_w[0] = down[0];
    q.down_w[1] = down[1];
    q.down_w[2] = down[2];
    q.normal_flag[0] = normal[0];
    q.normal_flag[1] = normal[1];
    q.normal_flag[2] = normal[2];
    q.normal_flag[3] = s.material_flag;
    q.uv_rect[0] = uv_rect[0];
    q.uv_rect[1] = uv_rect[1];
    q.uv_rect[2] = uv_rect[2];
    q.uv_rect[3] = uv_rect[3];
    q.color_mod[0] = color_mod[0];
    q.color_mod[1] = color_mod[1];
    q.color_mod[2] = color_mod[2];
    q.color_mod[3] = color_mod[3];
    q.emissive[0] = s.emissive[0];
    q.emissive[1] = s.emissive[1];
    q.emissive[2] = s.emissive[2];
    q.emissive[3] = s.emissive[3];

    const Uint32 idx = static_cast<Uint32>( out.size() );
    out.push_back( q );
    if( batches.empty() || batches.back().atlas != s.atlas_gpu ||
        batches.back().emissive != sc.emissive ||
        batches.back().normal != sc.normal ) {
        batches.push_back( { s.atlas_gpu, sc.emissive, sc.normal, idx, 1 } );
    } else {
        batches.back().count += 1;
    }
}

void emit_flat_quad_tinted( std::vector<gpu_quad_3d> &out,
                            std::vector<quad_batch_3d> &batches,
                            const sprite_25d &s,
                            const sidecar_textures &sc,
                            const float wx0, const float wz0,
                            const float w, const float h,
                            const float y,
                            const std::array<float, 4> &uv,
                            const float tint )
{
    const std::array<float, 4> col{
        s.color_mod[0] * tint, s.color_mod[1] * tint,
        s.color_mod[2] * tint, s.color_mod[3]
    };
    if( std::abs( s.angle_rad ) > 1.0e-4f ) {
        const float cx = wx0 + w * 0.5f;
        const float cz = wz0 + h * 0.5f;
        const float ca = std::cos( s.angle_rad );
        const float sa = std::sin( s.angle_rad );
        const std::array<float, 3> right{ w * ca, 0.0f, w * sa };
        const std::array<float, 3> down{ -h * sa, 0.0f, h * ca };
        const std::array<float, 3> origin{
            cx - 0.5f * ( right[0] + down[0] ),
            y,
            cz - 0.5f * ( right[2] + down[2] )
        };
        push_quad( out, batches, s, sc, origin, right, down,
        { 0.0f, 1.0f, 0.0f }, uv, col );
    } else {
        push_quad( out, batches, s, sc,
        { wx0, y, wz0 }, { w, 0.0f, 0.0f }, { 0.0f, 0.0f, h },
        { 0.0f, 1.0f, 0.0f }, uv, col );
    }
}

void emit_flat_quad( std::vector<gpu_quad_3d> &out,
                     std::vector<quad_batch_3d> &batches,
                     const sprite_25d &s,
                     const sidecar_textures &sc,
                     const float wx0, const float wz0,
                     const float w, const float h,
                     const float y,
                     const std::array<float, 4> &uv )
{
    emit_flat_quad_tinted( out, batches, s, sc, wx0, wz0, w, h, y, uv, 1.0f );
}

void emit_low_slab( const sprite_25d &s, const sidecar_textures &sc,
                    const hd2d_grid_info &info, const int view_z,
                    const int gx, const int gy,
                    const float wx0, const float wz0, const float w, const float h,
                    const float floor_y, const std::array<float, 4> &uv,
                    std::vector<gpu_quad_3d> &out,
                    std::vector<quad_batch_3d> &batches )
{
    const float y1 = floor_y + SLAB_LOW_H;
    emit_flat_quad( out, batches, s, sc, wx0, wz0, w, h, y1, uv );

    std::array<float, 4> rim_uv = uv;
    rim_uv[1] = uv[1] + ( uv[3] - uv[1] ) * 0.72f;
    const std::array<float, 4> rim_col{
        s.color_mod[0] * 0.68f, s.color_mod[1] * 0.68f,
        s.color_mod[2] * 0.68f, s.color_mod[3]
    };
    const bool cull = ( s.z_delta == view_z );
    if( !cull || !info.is_slab( gx, gy + 1 ) ) {
        push_quad( out, batches, s, sc,
        { wx0, y1, wz0 + h }, { w, 0.0f, 0.0f }, { 0.0f, -SLAB_LOW_H, 0.0f },
        { 0.0f, 0.0f, 1.0f }, rim_uv, rim_col );
    }
    if( !cull || !info.is_slab( gx - 1, gy ) ) {
        push_quad( out, batches, s, sc,
        { wx0, y1, wz0 }, { 0.0f, 0.0f, h }, { 0.0f, -SLAB_LOW_H, 0.0f },
        { -1.0f, 0.0f, 0.0f }, rim_uv, rim_col );
    }
    if( !cull || !info.is_slab( gx + 1, gy ) ) {
        push_quad( out, batches, s, sc,
        { wx0 + w, y1, wz0 + h }, { 0.0f, 0.0f, -h }, { 0.0f, -SLAB_LOW_H, 0.0f },
        { 1.0f, 0.0f, 0.0f }, rim_uv, rim_col );
    }
}

void emit_vehicle_stack( const sprite_25d &s, const sidecar_textures &sc,
                         hd2d_grid_info &info,
                         const int gx, const int gy,
                         const float wx0, const float wz0, const float w, const float h,
                         const float floor_y, const std::array<float, 4> &uv,
                         std::vector<gpu_quad_3d> &out,
                         std::vector<quad_batch_3d> &batches )
{
    float layer = 0.0f;
    if( info.in_bounds( gx, gy ) ) {
        const std::size_t cidx = static_cast<std::size_t>( gy * info.gw + gx );
        layer = static_cast<float>( info.veh_layer[cidx]++ );
    }
    const float l_off = layer * 0.008f;

    sprite_25d base_s = s;
    base_s.emissive = { 0.0f, 0.0f, 0.0f, 0.0f };

    if( s.geom == geom_hint::veh_body ) {
        // 3D sprite stacking preserves rounded bumpers and diagonal rotation seamlessly.
        emit_flat_quad_tinted( out, batches, base_s, sc, wx0, wz0, w, h,
                               floor_y + 0.03f + l_off, uv, 0.20f );
        emit_flat_quad_tinted( out, batches, base_s, sc, wx0, wz0, w, h,
                               floor_y + 0.10f + l_off, uv, 0.48f );
        emit_flat_quad_tinted( out, batches, base_s, sc, wx0, wz0, w, h,
                               floor_y + 0.18f + l_off, uv, 0.64f );
        emit_flat_quad_tinted( out, batches, base_s, sc, wx0, wz0, w, h,
                               floor_y + 0.26f + l_off, uv, 0.80f );
        emit_flat_quad_tinted( out, batches, s, sc, wx0, wz0, w, h,
                               floor_y + VEH_BODY_H + l_off, uv, 1.00f );
    } else {
        emit_flat_quad_tinted( out, batches, base_s, sc, wx0, wz0, w, h,
                               floor_y + 0.03f + l_off, uv, 0.20f );
        emit_flat_quad_tinted( out, batches, s, sc, wx0, wz0, w, h,
                               floor_y + VEH_CABIN_H + l_off, uv, 1.00f );
    }
}

hd2d_grid_info build_height_grid( const frame_25d &frame, const float tw, const float th )
{
    hd2d_grid_info info;
    info.gw = std::max( frame.grid_w, 1 );
    info.gh = std::max( frame.grid_h, 1 );
    const std::size_t cells = static_cast<std::size_t>( info.gw * info.gh );
    info.box_h.assign( cells, 0.0f );
    info.has_vehicle.assign( cells, 0 );
    info.has_slab.assign( cells, 0 );
    info.ground_layer.assign( cells, 0 );
    info.billboard_layer.assign( cells, 0 );
    info.veh_layer.assign( cells, 0 );

    info.player_gx = static_cast<int>( std::floor(
                                           ( frame.player_px_x - frame.grid_origin_px_x ) / tw ) );
    info.player_gy = static_cast<int>( std::floor(
                                           ( frame.player_px_y - frame.grid_origin_px_y ) / th ) );

    if( frame.grid_w > 0 && frame.grid_h > 0 && frame.grid_rgba.size() >= cells * 4 ) {
        for( std::size_t i = 0; i < cells; ++i ) {
            if( frame.grid_rgba[i * 4 + 0] > 220 ) {
                info.box_h[i] = WALL_TALL_H;
            }
        }
    }

    for( const sprite_25d &s : frame.sprites ) {
        if( s.z_delta != frame.view_z ) {
            continue;
        }
        const int gx = static_cast<int>( std::floor(
                                             ( s.dst_rect[0] + s.dst_rect[2] * 0.5f - frame.grid_origin_px_x ) / tw ) );
        const int gy = static_cast<int>( std::floor(
                                             ( s.dst_rect[1] + s.dst_rect[3] * 0.5f - frame.grid_origin_px_y ) / th ) );
        if( !info.in_bounds( gx, gy ) ) {
            continue;
        }
        const std::size_t idx = static_cast<std::size_t>( gy * info.gw + gx );
        if( s.geom == geom_hint::veh_cabin || s.geom == geom_hint::veh_body ) {
            info.has_vehicle[idx] = 1;
            continue;
        }
        if( s.geom == geom_hint::slab_low ) {
            info.has_slab[idx] = 1;
            continue;
        }
        if( s.geom == geom_hint::wall_thin ) {
            // Keep adjacent thick walls capped cleanly against thin doors/windows.
            info.box_h[idx] = 0.0f;
            continue;
        }
        const float bh = box_height_for_geom( s.geom );
        if( bh <= 0.0f ) {
            continue;
        }
        const float effective_h = is_cutaway_wall( s, frame.view_z, info, gx, gy )
                                  ? WALL_CUTAWAY_H : bh;
        if( s.geom == geom_hint::wall_tall ) {
            info.box_h[idx] = effective_h;
        } else {
            info.box_h[idx] = std::max( info.box_h[idx], effective_h );
        }
    }
    return info;
}

void emit_thin_wall_panel( const sprite_25d &s, const sidecar_textures &sc,
                           const hd2d_grid_info &info, const int view_z,
                           const int gx, const int gy,
                           const float wx0, const float wz0, const float w, const float h,
                           const float floor_y, const std::array<float, 4> &uv,
                           std::vector<gpu_quad_3d> &out,
                           std::vector<quad_batch_3d> &batches )
{
    // Darkened threshold sill prevents black floor holes when a door/window has no bg tile.
    const std::array<float, 4> sill_col{
        s.color_mod[0] * 0.52f, s.color_mod[1] * 0.52f,
        s.color_mod[2] * 0.52f, s.color_mod[3]
    };
    push_quad( out, batches, s, sc,
    { wx0, floor_y + 0.002f, wz0 }, { w, 0.0f, 0.0f }, { 0.0f, 0.0f, h },
    { 0.0f, 1.0f, 0.0f }, uv, sill_col );

    float panel_h = ( s.height_25d >= 0.70f ) ? 1.05f : 0.62f;
    if( panel_h > 0.75f && s.z_delta == view_z &&
        gy > info.player_gy && gy <= info.player_gy + 2 &&
        std::abs( gx - info.player_gx ) <= 1 ) {
        panel_h = WALL_CUTAWAY_H;
    }

    const bool ns_wall = info.height_at( gx, gy - 1 ) > 0.6f ||
                         info.height_at( gx, gy + 1 ) > 0.6f;
    const bool ew_wall = info.height_at( gx - 1, gy ) > 0.6f ||
                         info.height_at( gx + 1, gy ) > 0.6f;
    const float thick = 0.22f;
    float sx0 = wx0;
    float sz0 = wz0;
    float sw = w;
    float sh = h;
    if( ns_wall && !ew_wall ) {
        sw = std::min( thick, w );
        sx0 = wx0 + ( w - sw ) * 0.5f;
    } else {
        sh = std::min( thick, h );
        sz0 = wz0 + ( h - sh ) * 0.5f;
    }

    const float y1 = floor_y + panel_h;
    std::array<float, 4> top_uv = uv;
    top_uv[3] = uv[1] + ( uv[3] - uv[1] ) * 0.35f;
    const std::array<float, 4> top_col{
        s.color_mod[0] * 0.85f, s.color_mod[1] * 0.85f,
        s.color_mod[2] * 0.85f, s.color_mod[3]
    };

    push_quad( out, batches, s, sc,
    { sx0, y1, sz0 }, { sw, 0.0f, 0.0f }, { 0.0f, 0.0f, sh },
    { 0.0f, 1.0f, 0.0f }, top_uv, top_col );
    push_quad( out, batches, s, sc,
    { sx0, y1, sz0 + sh }, { sw, 0.0f, 0.0f }, { 0.0f, -panel_h, 0.0f },
    { 0.0f, 0.0f, 1.0f }, uv, s.color_mod );
    push_quad( out, batches, s, sc,
    { sx0, y1, sz0 }, { 0.0f, 0.0f, sh }, { 0.0f, -panel_h, 0.0f },
    { -1.0f, 0.0f, 0.0f }, uv, s.color_mod );
    push_quad( out, batches, s, sc,
    { sx0 + sw, y1, sz0 + sh }, { 0.0f, 0.0f, -sh }, { 0.0f, -panel_h, 0.0f },
    { 1.0f, 0.0f, 0.0f }, uv, s.color_mod );
}

void emit_extruded_box( const sprite_25d &s, const sidecar_textures &sc,
                        const hd2d_grid_info &info, const int view_z,
                        const int gx, const int gy,
                        const float wx0, const float wz0, const float w, const float h,
                        const float floor_y, const std::array<float, 4> &uv,
                        std::vector<gpu_quad_3d> &out,
                        std::vector<quad_batch_3d> &batches )
{
    const float raw_h = box_height_for_geom( s.geom );
    const float box_h = is_cutaway_wall( s, view_z, info, gx, gy )
                        ? WALL_CUTAWAY_H : raw_h;
    const float y1 = floor_y + box_h;

    std::array<float, 4> top_uv = uv;
    std::array<float, 4> top_col = s.color_mod;
    if( s.geom == geom_hint::wall_tall ) {
        top_uv[3] = uv[1] + ( uv[3] - uv[1] ) * 0.40f;
        top_col[0] *= 0.90f;
        top_col[1] *= 0.90f;
        top_col[2] *= 0.94f;
    }

    push_quad( out, batches, s, sc,
    { wx0, y1, wz0 }, { w, 0.0f, 0.0f }, { 0.0f, 0.0f, h },
    { 0.0f, 1.0f, 0.0f }, top_uv, top_col );

    const bool cull = ( s.z_delta == view_z );
    if( !cull || info.height_at( gx, gy + 1 ) < box_h - 0.05f ) {
        push_quad( out, batches, s, sc,
        { wx0, y1, wz0 + h }, { w, 0.0f, 0.0f }, { 0.0f, -box_h, 0.0f },
        { 0.0f, 0.0f, 1.0f }, uv, s.color_mod );
    }
    if( !cull || info.height_at( gx - 1, gy ) < box_h - 0.05f ) {
        push_quad( out, batches, s, sc,
        { wx0, y1, wz0 }, { 0.0f, 0.0f, h }, { 0.0f, -box_h, 0.0f },
        { -1.0f, 0.0f, 0.0f }, uv, s.color_mod );
    }
    if( !cull || info.height_at( gx + 1, gy ) < box_h - 0.05f ) {
        push_quad( out, batches, s, sc,
        { wx0 + w, y1, wz0 + h }, { 0.0f, 0.0f, -h }, { 0.0f, -box_h, 0.0f },
        { 1.0f, 0.0f, 0.0f }, uv, s.color_mod );
    }
}

} // namespace

camera_3d_state build_hd2d_camera( const frame_25d &frame, const bool hd2d_enabled ) noexcept
{
    camera_3d_state cam;
    cam.hd2d_enabled = hd2d_enabled;

    const float vp_w = static_cast<float>( std::max( frame.viewport_w, 1 ) );
    const float vp_h = static_cast<float>( std::max( frame.viewport_h, 1 ) );
    const float tw = static_cast<float>( std::max( frame.tile_w, 1 ) );
    const float th = static_cast<float>( std::max( frame.tile_h, 1 ) );
    const float vis_x = vp_w / tw;
    const float vis_y = vp_h / th;

    cam.cam_center_px_x = vp_w * 0.5f;
    cam.cam_center_px_y = vp_h * 0.5f;
    cam.grid_offset_x = ( cam.cam_center_px_x - frame.grid_origin_px_x ) / tw;
    cam.grid_offset_y = ( cam.cam_center_px_y - frame.grid_origin_px_y ) / th;

    cam.view_proj.fill( 0.0f );
    if( hd2d_enabled ) {
        const float sin_p = std::sin( HD2D_PITCH_RAD );
        const float cos_p = std::cos( HD2D_PITCH_RAD );
        const float f = 1.0f / std::tan( HD2D_FOV_Y_RAD * 0.5f );
        const float aspect = vp_w / vp_h;
        const float dist = std::max( 0.98f * vis_y, 8.0f );
        const float near_z = 1.0f;
        const float far_z = std::max( dist * 4.0f, 160.0f );
        const float a = far_z / ( far_z - near_z );

        // Camera basis: R=(1,0,0), F=(0,-sin_p,-cos_p), U=(0,cos_p,-sin_p)
        // Column-major matrix mapping world (x, y, z) to Vulkan NDC (z in [0,1]).
        cam.view_proj[0] = f / aspect;
        cam.view_proj[5] = cos_p * f;
        cam.view_proj[6] = -sin_p * a;
        cam.view_proj[7] = -sin_p;
        cam.view_proj[9] = -sin_p * f;
        cam.view_proj[10] = -cos_p * a;
        cam.view_proj[11] = -cos_p;
        cam.view_proj[14] = ( dist - near_z ) * a;
        cam.view_proj[15] = dist;

        cam.focus_depth = dist;
        cam.eye_y = dist * sin_p;
        cam.eye_z = dist * cos_p;
    } else {
        // Orthographic fallback inside the same 3D MRT pipeline.
        cam.view_proj[0] = 2.0f / std::max( vis_x, 1.0f );
        cam.view_proj[6] = -0.02f;
        cam.view_proj[9] = -2.0f / std::max( vis_y, 1.0f );
        cam.view_proj[14] = 0.5f;
        cam.view_proj[15] = 1.0f;
        cam.focus_depth = 1.0f;
        cam.eye_y = 20.0f;
        cam.eye_z = 0.0f;
    }
    return cam;
}

void build_hd2d_quads( const frame_25d &frame,
                       const camera_3d_state &cam,
                       detail::context_25d &ctx,
                       std::vector<gpu_quad_3d> &opaque_out,
                       std::vector<quad_batch_3d> &opaque_batches,
                       std::vector<gpu_quad_3d> &overlay_out,
                       std::vector<quad_batch_3d> &overlay_batches )
{
    opaque_out.clear();
    opaque_batches.clear();
    overlay_out.clear();
    overlay_batches.clear();
    opaque_out.reserve( frame.sprites.size() * 2 );
    overlay_out.reserve( frame.sprites.size() / 4 + 16 );

    const float tw = static_cast<float>( std::max( frame.tile_w, 1 ) );
    const float th = static_cast<float>( std::max( frame.tile_h, 1 ) );
    hd2d_grid_info info = build_height_grid( frame, tw, th );
    std::size_t ortho_seq = 0;

    for( const sprite_25d &s : frame.sprites ) {
        const float wx0 = ( s.dst_rect[0] - cam.cam_center_px_x ) / tw;
        const float wz0 = ( s.dst_rect[1] - cam.cam_center_px_y ) / th;
        const float w = s.dst_rect[2] / tw;
        const float h = s.dst_rect[3] / th;
        const float floor_y = static_cast<float>( s.z_delta - frame.view_z ) * LEVEL_HEIGHT;
        const int gx = static_cast<int>( std::floor(
                                             ( s.dst_rect[0] + s.dst_rect[2] * 0.5f - frame.grid_origin_px_x ) / tw ) );
        const int gy = static_cast<int>( std::floor(
                                             ( s.dst_rect[1] + s.dst_rect[3] * 0.5f - frame.grid_origin_px_y ) / th ) );
        const std::array<float, 4> uv = compute_flipped_uv( s );
        const sidecar_textures sc = ctx.sidecars.lookup(
                                        ctx.device, s.sprite_index,
                                        ctx.fallback_emissive, ctx.fallback_normal );

        const bool is_overlay = ( s.geom == geom_hint::overlay ) || ( s.color_mod[3] < 0.94f );
        std::vector<gpu_quad_3d> &out = is_overlay ? overlay_out : opaque_out;
        std::vector<quad_batch_3d> &batches = is_overlay ? overlay_batches : opaque_batches;

        if( !cam.hd2d_enabled ) {
            const float y = floor_y + static_cast<float>( ortho_seq++ ) * 0.0002f;
            emit_flat_quad( out, batches, s, sc, wx0, wz0, w, h, y, uv );
            continue;
        }

        if( s.geom == geom_hint::flat || s.geom == geom_hint::overlay ) {
            float y_bias = 0.04f;
            if( s.geom == geom_hint::flat && info.in_bounds( gx, gy ) ) {
                const std::size_t cidx = static_cast<std::size_t>( gy * info.gw + gx );
                const float layer = static_cast<float>( info.ground_layer[cidx]++ );
                // Lift flat non-ground layers (e.g. rotated vehicle parts) above road surface.
                y_bias = ( s.material_flag > 0.1f )
                         ? ( 0.05f + layer * 0.004f )
                         : ( layer * 0.0015f );
            }
            emit_flat_quad( out, batches, s, sc, wx0, wz0, w, h, floor_y + y_bias, uv );
        } else if( s.geom == geom_hint::slab_low ) {
            emit_low_slab( s, sc, info, frame.view_z, gx, gy,
                           wx0, wz0, w, h, floor_y, uv, out, batches );
        } else if( s.geom == geom_hint::veh_cabin || s.geom == geom_hint::veh_body ) {
            emit_vehicle_stack( s, sc, info, gx, gy,
                                wx0, wz0, w, h, floor_y, uv, out, batches );
        } else if( s.geom == geom_hint::billboard ) {
            float z_bias = 0.0f;
            if( info.in_bounds( gx, gy ) ) {
                const std::size_t cidx = static_cast<std::size_t>( gy * info.gw + gx );
                z_bias = static_cast<float>( info.billboard_layer[cidx]++ ) * 0.008f;
            }
            float base_y = floor_y;
            float cz = wz0 + h - 0.12f + z_bias;
            if( info.is_vehicle( gx, gy ) ) {
                base_y = floor_y + VEH_CABIN_H + 0.05f;
                cz += 0.08f;
            } else if( info.is_slab( gx, gy ) ) {
                base_y = floor_y + SLAB_LOW_H + 0.01f;
            }
            const float bh_y = h * BILLBOARD_TILT_COS;
            const float bh_z = h * BILLBOARD_TILT_SIN;
            push_quad( out, batches, s, sc,
            { wx0, base_y + bh_y, cz - bh_z },
            { w, 0.0f, 0.0f },
            { 0.0f, -bh_y, bh_z },
            { 0.0f, 0.34f, 0.94f }, uv, s.color_mod );
        } else if( s.geom == geom_hint::wall_thin ) {
            emit_thin_wall_panel( s, sc, info, frame.view_z, gx, gy,
                                  wx0, wz0, w, h, floor_y, uv, out, batches );
        } else {
            emit_extruded_box( s, sc, info, frame.view_z, gx, gy,
                               wx0, wz0, w, h, floor_y, uv, out, batches );
        }
    }
}

} // namespace render25d

#endif // TILES
