#include "legacy_frontends/render25d/render25d_hd2d_geom.h"

#if defined(TILES)

#include <algorithm>
#include <cmath>
#include <cstdlib>

namespace render25d::hd2d_detail
{
namespace
{

bool is_player_south_cut( const int z_delta, const int view_z,
                          const hd2d_grid_info &info,
                          const int gx, const int gy, const int span_y ) noexcept
{
    return z_delta == view_z &&
           gy > info.player_gy && gy <= info.player_gy + span_y &&
           std::abs( gx - info.player_gx ) <= 1;
}

std::array<float, 4> scale_rgb( const std::array<float, 4> &col, const float s ) noexcept
{
    return { col[0] * s, col[1] * s, col[2] * s, col[3] };
}

} // namespace

void push_quad_twisted( std::vector<gpu_quad_3d> &out,
                        std::vector<quad_batch_3d> &batches,
                        const sprite_25d &s,
                        const sidecar_textures &sc,
                        const std::array<float, 3> &origin,
                        const std::array<float, 3> &right,
                        const std::array<float, 3> &down,
                        const float twist_y,
                        const std::array<float, 3> &normal,
                        const std::array<float, 4> &uv_rect,
                        const std::array<float, 4> &color_mod,
                        const float roughness,
                        const float edge_tint_mode )
{
    gpu_quad_3d q{};
    q.origin_w[0] = origin[0];
    q.origin_w[1] = origin[1];
    q.origin_w[2] = origin[2];
    q.origin_w[3] = roughness;
    q.right_w[0] = right[0];
    q.right_w[1] = right[1];
    q.right_w[2] = right[2];
    q.right_w[3] = edge_tint_mode;
    q.down_w[0] = down[0];
    q.down_w[1] = down[1];
    q.down_w[2] = down[2];
    q.down_w[3] = twist_y;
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
                const float roughness,
                const float edge_tint_mode )
{
    push_quad_twisted( out, batches, s, sc, origin, right, down, 0.0f,
                       normal, uv_rect, color_mod, roughness, edge_tint_mode );
}

namespace
{

void emit_cell_cliff_skirts( const quad_emit_ctx &c, const hd2d_grid_info &info,
                             std::vector<gpu_quad_3d> &out,
                             std::vector<quad_batch_3d> &batches )
{
    struct edge_def {
        int dx, dy;
        int c0x, c0y;
        int c1x, c1y;
        std::array<float, 3> normal;
    };
    static constexpr std::array<edge_def, 4> EDGES = {{
            { 1, 0, 1, 1, 1, 0, { 1.0f, 0.0f, 0.0f } },
            { 0, 1, 0, 1, 1, 1, { 0.0f, 0.0f, 1.0f } },
            { -1, 0, 0, 0, 0, 1, { -1.0f, 0.0f, 0.0f } },
            { 0, -1, 1, 0, 0, 0, { 0.0f, 0.0f, -1.0f } },
        }
    };
    sprite_25d cliff_s = c.s;
    cliff_s.emissive = { 0.0f, 0.0f, 0.0f, 0.0f };
    cliff_s.material_flag = 0.25f;
    const std::array<float, 4> cliff_col = scale_rgb( c.s.color_mod, 0.62f );

    for( const edge_def &e : EDGES ) {
        const int nx = c.gx + e.dx;
        const int ny = c.gy + e.dy;
        if( !info.in_bounds( nx, ny ) ) {
            continue;
        }
        const float top0 = info.bed_corner_y( c.gx, c.gy, e.c0x, e.c0y );
        const float top1 = info.bed_corner_y( c.gx, c.gy, e.c1x, e.c1y );
        const float n0 = info.bed_corner_y( nx, ny, e.c0x - e.dx, e.c0y - e.dy );
        const float n1 = info.bed_corner_y( nx, ny, e.c1x - e.dx, e.c1y - e.dy );
        const float bot0 = std::min( top0, n0 );
        const float bot1 = std::min( top1, n1 );
        const float drop0 = top0 - bot0;
        const float drop1 = top1 - bot1;
        if( drop0 <= 0.04f && drop1 <= 0.04f ) {
            continue;
        }
        const float x0 = c.wx0 + c.w * static_cast<float>( e.c0x );
        const float z0 = c.wz0 + c.h * static_cast<float>( e.c0y );
        const float x1 = c.wx0 + c.w * static_cast<float>( e.c1x );
        const float z1 = c.wz0 + c.h * static_cast<float>( e.c1y );
        const float twist_y = drop0 - drop1;
        push_quad_twisted( out, batches, cliff_s, c.sc,
        { x0, top0, z0 }, { x1 - x0, top1 - top0, z1 - z0 }, { 0.0f, -drop0, 0.0f },
        twist_y, e.normal, c.uv, cliff_col, 0.90f, 1.0f );
    }
}

void emit_vehicle_quad( const quad_emit_ctx &c, const hd2d_grid_info &info,
                        std::vector<gpu_quad_3d> &out,
                        std::vector<quad_batch_3d> &batches,
                        const sprite_25d &s, const float y_off,
                        const float tint, const float roughness )
{
    if( !info.terrain_active || c.s.z_delta != 0 ) {
        emit_flat_quad_ex( out, batches, s, c.sc, c.wx0, c.wz0, c.w, c.h,
                           c.floor_y + y_off, c.uv, tint, roughness, 0.0f );
        return;
    }
    const float yc = info.cell_center_y( c.gx, c.gy );
    auto clamp_y = [&]( const float h ) -> float {
        return yc + std::clamp( h - yc, -0.42f, 0.42f );
    };
    const float h00 = clamp_y( info.surface_corner_y( c.gx, c.gy, 0, 0 ) );
    const float h10 = clamp_y( info.surface_corner_y( c.gx, c.gy, 1, 0 ) );
    const float h01 = clamp_y( info.surface_corner_y( c.gx, c.gy, 0, 1 ) );
    const float h11 = clamp_y( info.surface_corner_y( c.gx, c.gy, 1, 1 ) );
    const std::array<float, 3> norm = info.cell_slope_normal( c.gx, c.gy );
    const std::array<float, 4> col = scale_rgb( s.color_mod, tint );

    if( std::abs( s.angle_rad ) > 1.0e-4f ) {
        const float cx = c.wx0 + c.w * 0.5f;
        const float cz = c.wz0 + c.h * 0.5f;
        const float sx = ( ( h10 + h11 ) - ( h00 + h01 ) ) / std::max( 2.0f * c.w, 0.01f );
        const float sz = ( ( h01 + h11 ) - ( h00 + h10 ) ) / std::max( 2.0f * c.h, 0.01f );
        const float ca = std::cos( s.angle_rad );
        const float sa = std::sin( s.angle_rad );
        const float rx = c.w * ca;
        const float rz = c.w * sa;
        const float dx = -c.h * sa;
        const float dz = c.h * ca;
        const float ox = cx - 0.5f * ( rx + dx );
        const float oz = cz - 0.5f * ( rz + dz );
        const float oy = yc + y_off + sx * ( ox - cx ) + sz * ( oz - cz );
        push_quad_twisted( out, batches, s, c.sc,
        { ox, oy, oz }, { rx, sx * rx + sz * rz, rz }, { dx, sx * dx + sz * dz, dz },
        0.0f, norm, c.uv, col, roughness, 0.0f );
    } else {
        const float twist = h11 - h10 - h01 + h00;
        push_quad_twisted( out, batches, s, c.sc,
        { c.wx0, h00 + y_off, c.wz0 },
        { c.w, h10 - h00, 0.0f },
        { 0.0f, h01 - h00, c.h },
        twist, norm, c.uv, col, roughness, 0.0f );
    }
}

} // namespace

void emit_terrain_ground( const quad_emit_ctx &c, hd2d_grid_info &info,
                          const float y_bias,
                          std::vector<gpu_quad_3d> &opaque_out,
                          std::vector<quad_batch_3d> &opaque_batches,
                          std::vector<gpu_quad_3d> &overlay_out,
                          std::vector<quad_batch_3d> &overlay_batches )
{
    if( !info.terrain_active || c.s.z_delta != 0 ) {
        emit_flat_quad_ex( opaque_out, opaque_batches, c.s, c.sc, c.wx0, c.wz0, c.w, c.h,
                           c.floor_y + y_bias, c.uv, 1.0f, 0.88f, 0.0f );
        return;
    }

    const float s00 = info.surface_corner_y( c.gx, c.gy, 0, 0 );
    const float s10 = info.surface_corner_y( c.gx, c.gy, 1, 0 );
    const float s01 = info.surface_corner_y( c.gx, c.gy, 0, 1 );
    const float s11 = info.surface_corner_y( c.gx, c.gy, 1, 1 );
    const float wd = info.water_depth_cell( c.gx, c.gy );

    if( wd > 0.01f ) {
        const float b00 = info.bed_corner_y( c.gx, c.gy, 0, 0 ) + y_bias;
        const float b10 = info.bed_corner_y( c.gx, c.gy, 1, 0 ) + y_bias;
        const float b01 = info.bed_corner_y( c.gx, c.gy, 0, 1 ) + y_bias;
        const float b11 = info.bed_corner_y( c.gx, c.gy, 1, 1 ) + y_bias;
        const float b_twist = b11 - b10 - b01 + b00;
        sprite_25d bed_s = c.s;
        bed_s.material_flag = 0.0f;
        const bool deep = wd > 0.4f;
        bed_s.color_mod = {
            c.s.color_mod[0] * ( deep ? 0.58f : 0.74f ),
            c.s.color_mod[1] * ( deep ? 0.64f : 0.78f ),
            c.s.color_mod[2] * ( deep ? 0.72f : 0.80f ),
            1.0f
        };
        const float bnx = ( b00 + b01 ) - ( b10 + b11 );
        const float bnz = ( b00 + b10 ) - ( b01 + b11 );
        const float blen = std::sqrt( bnx * bnx + 4.0f + bnz * bnz );
        push_quad_twisted( opaque_out, opaque_batches, bed_s, c.sc,
        { c.wx0, b00, c.wz0 }, { c.w, b10 - b00, 0.0f }, { 0.0f, b01 - b00, c.h },
        b_twist, { bnx / blen, 2.0f / blen, bnz / blen }, c.uv, bed_s.color_mod, 0.92f, 0.0f );

        const float w_off = 0.01f;
        const float w_twist = s11 - s10 - s01 + s00;
        sprite_25d wat_s = c.s;
        wat_s.color_mod = {
            c.s.color_mod[0] * 0.86f,
            c.s.color_mod[1] * 0.94f,
            std::min( c.s.color_mod[2] * 1.08f, 1.0f ),
            deep ? 0.74f : 0.56f
        };
        push_quad_twisted( overlay_out, overlay_batches, wat_s, c.sc,
        { c.wx0, s00 + w_off, c.wz0 }, { c.w, s10 - s00, 0.0f }, { 0.0f, s01 - s00, c.h },
        w_twist, { 0.0f, 1.0f, 0.0f }, c.uv, wat_s.color_mod, 0.25f, 0.0f );
    } else {
        const float twist = s11 - s10 - s01 + s00;
        const std::array<float, 3> norm = info.cell_slope_normal( c.gx, c.gy );
        push_quad_twisted( opaque_out, opaque_batches, c.s, c.sc,
        { c.wx0, s00 + y_bias, c.wz0 }, { c.w, s10 - s00, 0.0f }, { 0.0f, s01 - s00, c.h },
        twist, norm, c.uv, c.s.color_mod, 0.88f, 0.0f );
    }

    if( info.in_bounds( c.gx, c.gy ) ) {
        const std::size_t cidx = static_cast<std::size_t>( c.gy * info.gw + c.gx );
        if( info.cliff_emitted[cidx] == 0 ) {
            info.cliff_emitted[cidx] = 1;
            emit_cell_cliff_skirts( c, info, opaque_out, opaque_batches );
        }
    }
}

void emit_terrain_decal( const quad_emit_ctx &c, const hd2d_grid_info &info,
                         const float y_bias,
                         std::vector<gpu_quad_3d> &overlay_out,
                         std::vector<quad_batch_3d> &overlay_batches )
{
    if( !info.terrain_active || c.s.z_delta != 0 ) {
        emit_flat_quad_ex( overlay_out, overlay_batches, c.s, c.sc, c.wx0, c.wz0, c.w, c.h,
                           c.floor_y + y_bias, c.uv, 1.0f, 0.85f, 0.0f );
        return;
    }
    const float s00 = info.surface_corner_y( c.gx, c.gy, 0, 0 );
    const float s10 = info.surface_corner_y( c.gx, c.gy, 1, 0 );
    const float s01 = info.surface_corner_y( c.gx, c.gy, 0, 1 );
    const float s11 = info.surface_corner_y( c.gx, c.gy, 1, 1 );
    const float twist = s11 - s10 - s01 + s00;
    const std::array<float, 3> norm = info.cell_slope_normal( c.gx, c.gy );
    push_quad_twisted( overlay_out, overlay_batches, c.s, c.sc,
    { c.wx0, s00 + y_bias, c.wz0 }, { c.w, s10 - s00, 0.0f }, { 0.0f, s01 - s00, c.h },
    twist, norm, c.uv, c.s.color_mod, 0.85f, 0.0f );
}

void emit_flat_quad_ex( std::vector<gpu_quad_3d> &out,
                        std::vector<quad_batch_3d> &batches,
                        const sprite_25d &s,
                        const sidecar_textures &sc,
                        const float wx0, const float wz0,
                        const float w, const float h, const float y,
                        const std::array<float, 4> &uv,
                        const float tint,
                        const float roughness,
                        const float edge_tint_mode )
{
    const std::array<float, 4> col = scale_rgb( s.color_mod, tint );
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
        { 0.0f, 1.0f, 0.0f }, uv, col, roughness, edge_tint_mode );
    } else {
        push_quad( out, batches, s, sc,
        { wx0, y, wz0 }, { w, 0.0f, 0.0f }, { 0.0f, 0.0f, h },
        { 0.0f, 1.0f, 0.0f }, uv, col, roughness, edge_tint_mode );
    }
}

void emit_extruded_box( const quad_emit_ctx &c, const hd2d_grid_info &info, const int view_z,
                        std::vector<gpu_quad_3d> &out,
                        std::vector<quad_batch_3d> &batches )
{
    float box_h = WALL_TALL_H;
    if( is_player_south_cut( c.s.z_delta, view_z, info, c.gx, c.gy, 2 ) ) {
        box_h = WALL_CUTAWAY_H;
    }
    const float y1 = c.floor_y + box_h;

    std::array<float, 4> top_uv = c.uv;
    top_uv[3] = c.uv[1] + ( c.uv[3] - c.uv[1] ) * 0.40f;
    const std::array<float, 4> top_col{
        c.s.color_mod[0] * 0.88f, c.s.color_mod[1] * 0.88f,
        c.s.color_mod[2] * 0.92f, c.s.color_mod[3]
    };
    push_quad( out, batches, c.s, c.sc,
    { c.wx0, y1, c.wz0 }, { c.w, 0.0f, 0.0f }, { 0.0f, 0.0f, c.h },
    { 0.0f, 1.0f, 0.0f }, top_uv, top_col, 0.82f, 0.0f );

    const float side_h = ( info.terrain_active && c.s.z_delta == 0 ) ? ( box_h + 0.28f ) : box_h;
    const bool cull = ( c.s.z_delta == view_z );
    if( !cull || info.height_at( c.gx, c.gy + 1 ) < box_h - 0.05f ) {
        push_quad( out, batches, c.s, c.sc,
        { c.wx0, y1, c.wz0 + c.h }, { c.w, 0.0f, 0.0f }, { 0.0f, -side_h, 0.0f },
        { 0.0f, 0.0f, 1.0f }, c.uv, c.s.color_mod, 0.80f, 0.0f );
    }
    if( !cull || info.height_at( c.gx, c.gy - 1 ) < box_h - 0.05f ) {
        push_quad( out, batches, c.s, c.sc,
        { c.wx0 + c.w, y1, c.wz0 }, { -c.w, 0.0f, 0.0f }, { 0.0f, -side_h, 0.0f },
        { 0.0f, 0.0f, -1.0f }, c.uv, c.s.color_mod, 0.80f, 0.0f );
    }
    if( !cull || info.height_at( c.gx - 1, c.gy ) < box_h - 0.05f ) {
        push_quad( out, batches, c.s, c.sc,
        { c.wx0, y1, c.wz0 }, { 0.0f, 0.0f, c.h }, { 0.0f, -side_h, 0.0f },
        { -1.0f, 0.0f, 0.0f }, c.uv, c.s.color_mod, 0.80f, 0.0f );
    }
    if( !cull || info.height_at( c.gx + 1, c.gy ) < box_h - 0.05f ) {
        push_quad( out, batches, c.s, c.sc,
        { c.wx0 + c.w, y1, c.wz0 + c.h }, { 0.0f, 0.0f, -c.h }, { 0.0f, -side_h, 0.0f },
        { 1.0f, 0.0f, 0.0f }, c.uv, c.s.color_mod, 0.80f, 0.0f );
    }
}

void emit_thin_wall_panel( const quad_emit_ctx &c, const hd2d_grid_info &info, const int view_z,
                           std::vector<gpu_quad_3d> &out,
                           std::vector<quad_batch_3d> &batches )
{
    const bool ns_wall = info.is_wall_at( c.gx, c.gy - 1 ) || info.is_wall_at( c.gx, c.gy + 1 );
    const bool ew_wall = info.is_wall_at( c.gx - 1, c.gy ) || info.is_wall_at( c.gx + 1, c.gy );
    const bool is_ns = ns_wall && !ew_wall;
    const bool is_open_door = ( c.s.height_25d >= 0.76f && c.s.height_25d <= 0.84f );

    float panel_h = ( c.s.height_25d >= 0.70f ) ? WALL_TALL_H : 0.76f;
    if( !is_ns && panel_h > 0.80f &&
        is_player_south_cut( c.s.z_delta, view_z, info, c.gx, c.gy, 2 ) ) {
        panel_h = WALL_CUTAWAY_H;
    }

    const float thick = is_open_door ? 0.06f : 0.18f;
    const float y1 = c.floor_y + panel_h;
    sprite_25d edge_s = c.s;
    edge_s.emissive = { 0.0f, 0.0f, 0.0f, 0.0f };

    if( is_ns ) {
        const float sw = std::min( thick, c.w );
        const float sx0 = c.wx0 + ( c.w - sw ) * 0.5f;
        const float sz0 = c.wz0;
        const float sh = c.h;
        // Keep the same right vector (+Z) on both wide faces so an open door leaf stays hinged on the same side.
        push_quad( out, batches, c.s, c.sc,
        { sx0, y1, sz0 }, { 0.0f, 0.0f, sh }, { 0.0f, -panel_h, 0.0f },
        { -1.0f, 0.0f, 0.0f }, c.uv, c.s.color_mod, 0.55f, 0.0f );
        push_quad( out, batches, c.s, c.sc,
        { sx0 + sw, y1, sz0 }, { 0.0f, 0.0f, sh }, { 0.0f, -panel_h, 0.0f },
        { 1.0f, 0.0f, 0.0f }, c.uv, c.s.color_mod, 0.55f, 0.0f );
        if( !is_open_door ) {
            push_quad( out, batches, edge_s, c.sc,
            { sx0, y1, sz0 }, { sw, 0.0f, 0.0f }, { 0.0f, 0.0f, sh },
            { 0.0f, 1.0f, 0.0f }, c.uv, scale_rgb( c.s.color_mod, 0.86f ), 0.65f, 1.0f );
            push_quad( out, batches, edge_s, c.sc,
            { sx0, y1, sz0 + sh }, { sw, 0.0f, 0.0f }, { 0.0f, -panel_h, 0.0f },
            { 0.0f, 0.0f, 1.0f }, c.uv, scale_rgb( c.s.color_mod, 0.78f ), 0.60f, 1.0f );
            push_quad( out, batches, edge_s, c.sc,
            { sx0 + sw, y1, sz0 }, { -sw, 0.0f, 0.0f }, { 0.0f, -panel_h, 0.0f },
            { 0.0f, 0.0f, -1.0f }, c.uv, scale_rgb( c.s.color_mod, 0.78f ), 0.60f, 1.0f );
        }
    } else {
        const float sh = std::min( thick, c.h );
        const float sz0 = c.wz0 + ( c.h - sh ) * 0.5f;
        const float sx0 = c.wx0;
        const float sw = c.w;
        push_quad( out, batches, c.s, c.sc,
        { sx0, y1, sz0 + sh }, { sw, 0.0f, 0.0f }, { 0.0f, -panel_h, 0.0f },
        { 0.0f, 0.0f, 1.0f }, c.uv, c.s.color_mod, 0.55f, 0.0f );
        push_quad( out, batches, c.s, c.sc,
        { sx0, y1, sz0 }, { sw, 0.0f, 0.0f }, { 0.0f, -panel_h, 0.0f },
        { 0.0f, 0.0f, -1.0f }, c.uv, c.s.color_mod, 0.55f, 0.0f );
        if( !is_open_door ) {
            push_quad( out, batches, edge_s, c.sc,
            { sx0, y1, sz0 }, { sw, 0.0f, 0.0f }, { 0.0f, 0.0f, sh },
            { 0.0f, 1.0f, 0.0f }, c.uv, scale_rgb( c.s.color_mod, 0.86f ), 0.65f, 1.0f );
            push_quad( out, batches, edge_s, c.sc,
            { sx0, y1, sz0 }, { 0.0f, 0.0f, sh }, { 0.0f, -panel_h, 0.0f },
            { -1.0f, 0.0f, 0.0f }, c.uv, scale_rgb( c.s.color_mod, 0.78f ), 0.60f, 1.0f );
            push_quad( out, batches, edge_s, c.sc,
            { sx0 + sw, y1, sz0 + sh }, { 0.0f, 0.0f, -sh }, { 0.0f, -panel_h, 0.0f },
            { 1.0f, 0.0f, 0.0f }, c.uv, scale_rgb( c.s.color_mod, 0.78f ), 0.60f, 1.0f );
        }
    }
}

void emit_low_slab( const quad_emit_ctx &c, const hd2d_grid_info &info, const int view_z,
                    std::vector<gpu_quad_3d> &out,
                    std::vector<quad_batch_3d> &batches )
{
    const float y1 = c.floor_y + SLAB_LOW_H;
    emit_flat_quad_ex( out, batches, c.s, c.sc, c.wx0, c.wz0, c.w, c.h, y1,
                       c.uv, 1.0f, 0.62f, 0.0f );

    const std::array<float, 4> rim_col = scale_rgb( c.s.color_mod, 0.72f );
    const bool cull = ( c.s.z_delta == view_z );
    if( !cull || !info.is_slab( c.gx, c.gy + 1 ) ) {
        push_quad( out, batches, c.s, c.sc,
        { c.wx0, y1, c.wz0 + c.h }, { c.w, 0.0f, 0.0f }, { 0.0f, -SLAB_LOW_H, 0.0f },
        { 0.0f, 0.0f, 1.0f }, c.uv, rim_col, 0.68f, 1.0f );
    }
    if( !cull || !info.is_slab( c.gx, c.gy - 1 ) ) {
        push_quad( out, batches, c.s, c.sc,
        { c.wx0 + c.w, y1, c.wz0 }, { -c.w, 0.0f, 0.0f }, { 0.0f, -SLAB_LOW_H, 0.0f },
        { 0.0f, 0.0f, -1.0f }, c.uv, rim_col, 0.68f, 1.0f );
    }
    if( !cull || !info.is_slab( c.gx - 1, c.gy ) ) {
        push_quad( out, batches, c.s, c.sc,
        { c.wx0, y1, c.wz0 }, { 0.0f, 0.0f, c.h }, { 0.0f, -SLAB_LOW_H, 0.0f },
        { -1.0f, 0.0f, 0.0f }, c.uv, rim_col, 0.68f, 1.0f );
    }
    if( !cull || !info.is_slab( c.gx + 1, c.gy ) ) {
        push_quad( out, batches, c.s, c.sc,
        { c.wx0 + c.w, y1, c.wz0 + c.h }, { 0.0f, 0.0f, -c.h }, { 0.0f, -SLAB_LOW_H, 0.0f },
        { 1.0f, 0.0f, 0.0f }, c.uv, rim_col, 0.68f, 1.0f );
    }
}

void emit_cabinet_3d( const quad_emit_ctx &c, const hd2d_grid_info &info, const int view_z,
                      const float yaw_rad,
                      std::vector<gpu_quad_3d> &out,
                      std::vector<quad_batch_3d> &batches )
{
    float cab_h = CABINET_H;
    if( is_player_south_cut( c.s.z_delta, view_z, info, c.gx, c.gy, 1 ) ) {
        cab_h = 0.40f;
    }
    const float d = std::min( CABINET_DEPTH * c.h, c.h );
    const float sw = c.w * 0.88f;
    const float cx = c.wx0 + c.w * 0.5f;
    const float cz = c.wz0 + c.h * 0.5f;
    const float lx0 = -sw * 0.5f;
    const float lz0 = -d * 0.5f;
    const float y1 = c.floor_y + cab_h;
    const float ca = std::cos( yaw_rad );
    const float sa = std::sin( yaw_rad );

    auto rot_pt = [&]( const float x, const float y, const float z ) -> std::array<float, 3> {
        return { cx + x * ca + z * sa, y, cz - x * sa + z * ca };
    };
    auto rot_dir = [&]( const float x, const float y, const float z ) -> std::array<float, 3> {
        return { x * ca + z * sa, y, -x * sa + z * ca };
    };

    // Crisp pixel-art front face + auto-tinted solid cabinet sides and top cap.
    push_quad( out, batches, c.s, c.sc,
               rot_pt( lx0, y1, lz0 + d ), rot_dir( sw, 0.0f, 0.0f ), { 0.0f, -cab_h, 0.0f },
               rot_dir( 0.0f, 0.0f, 1.0f ), c.uv, c.s.color_mod, 0.45f, 0.0f );

    sprite_25d side_s = c.s;
    side_s.emissive = { 0.0f, 0.0f, 0.0f, 0.0f };
    push_quad( out, batches, side_s, c.sc,
               rot_pt( lx0, y1, lz0 ), rot_dir( sw, 0.0f, 0.0f ), rot_dir( 0.0f, 0.0f, d ),
               { 0.0f, 1.0f, 0.0f }, c.uv, scale_rgb( c.s.color_mod, 0.94f ), 0.48f, 1.0f );
    push_quad( out, batches, side_s, c.sc,
               rot_pt( lx0, y1, lz0 ), rot_dir( 0.0f, 0.0f, d ), { 0.0f, -cab_h, 0.0f },
               rot_dir( -1.0f, 0.0f, 0.0f ), c.uv, scale_rgb( c.s.color_mod, 0.78f ), 0.50f, 1.0f );
    push_quad( out, batches, side_s, c.sc,
               rot_pt( lx0 + sw, y1, lz0 + d ), rot_dir( 0.0f, 0.0f, -d ), { 0.0f, -cab_h, 0.0f },
               rot_dir( 1.0f, 0.0f, 0.0f ), c.uv, scale_rgb( c.s.color_mod, 0.78f ), 0.50f, 1.0f );
    push_quad( out, batches, side_s, c.sc,
               rot_pt( lx0 + sw, y1, lz0 ), rot_dir( -sw, 0.0f, 0.0f ), { 0.0f, -cab_h, 0.0f },
               rot_dir( 0.0f, 0.0f, -1.0f ), c.uv, scale_rgb( c.s.color_mod, 0.74f ), 0.52f, 1.0f );
}

void emit_vehicle_part( const quad_emit_ctx &c, hd2d_grid_info &info, const int view_z,
                        const geom_hint eff_geom,
                        std::vector<gpu_quad_3d> &opaque_out,
                        std::vector<quad_batch_3d> &opaque_batches,
                        std::vector<gpu_quad_3d> &overlay_out,
                        std::vector<quad_batch_3d> &overlay_batches )
{
    const bool in_b = info.in_bounds( c.gx, c.gy );
    const std::size_t cidx = in_b ? static_cast<std::size_t>( c.gy * info.gw + c.gx ) : 0;
    const float layer = in_b ? static_cast<float>( info.veh_layer[cidx]++ ) : 0.0f;
    const float l_off = std::min( layer * 0.005f, 0.025f );

    sprite_25d base_s = c.s;
    base_s.emissive = { 0.0f, 0.0f, 0.0f, 0.0f };

    if( eff_geom == geom_hint::veh_roof ) {
        const bool fade_roof = info.player_near_veh &&
                               std::abs( c.gx - info.player_gx ) <= 3 &&
                               std::abs( c.gy - info.player_gy ) <= 3;
        if( fade_roof ) {
            // Hide roof outright near the player so translucent sheets don't haze the cabin.
            ( void )overlay_out;
            ( void )overlay_batches;
            return;
        }
        emit_vehicle_quad( c, info, opaque_out, opaque_batches, c.s,
                           VEH_ROOF_H + l_off, 1.0f, 0.30f );
        return;
    }

    if( eff_geom == geom_hint::veh_cabin ) {
        emit_vehicle_quad( c, info, opaque_out, opaque_batches, base_s,
                           0.04f + l_off, 0.24f, 0.85f );
        emit_vehicle_quad( c, info, opaque_out, opaque_batches, c.s,
                           VEH_CABIN_H + l_off, 1.00f, 0.55f );
        return;
    }

    const bool cut_body = ( info.player_in_veh || info.player_near_veh ) &&
                          c.s.z_delta == view_z &&
                          ( ( c.gx == info.player_gx && c.gy == info.player_gy ) ||
                            ( info.player_in_veh && c.gy >= info.player_gy &&
                              c.gy <= info.player_gy + 1 &&
                              std::abs( c.gx - info.player_gx ) <= 1 ) );
    if( cut_body ) {
        emit_vehicle_quad( c, info, opaque_out, opaque_batches, base_s,
                           0.05f + l_off, 0.28f, 0.75f );
        emit_vehicle_quad( c, info, opaque_out, opaque_batches, base_s,
                           0.15f + l_off, 0.66f, 0.45f );
        emit_vehicle_quad( c, info, opaque_out, opaque_batches, c.s,
                           VEH_CUTAWAY_H + l_off, 0.96f, 0.30f );
        return;
    }

    // Tightly spaced alpha-masked sprite stacking for all angles and subtile parts
    // so transparent windshields/wheels/doors never become opaque rectangles.
    static constexpr std::array<float, 6> ys = {
        0.05f, 0.11f, 0.17f, 0.23f, 0.30f, VEH_BODY_H
    };
    static constexpr std::array<float, 6> tints = {
        0.24f, 0.40f, 0.56f, 0.72f, 0.86f, 1.00f
    };
    for( std::size_t i = 0; i < 5; ++i ) {
        emit_vehicle_quad( c, info, opaque_out, opaque_batches, base_s,
                           ys[i] + l_off, tints[i], 0.32f );
    }
    emit_vehicle_quad( c, info, opaque_out, opaque_batches, c.s,
                       ys[5] + l_off, tints[5], 0.28f );
}

} // namespace render25d::hd2d_detail

#endif // TILES
