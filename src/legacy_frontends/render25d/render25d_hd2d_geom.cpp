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

    const bool cull = ( c.s.z_delta == view_z );
    if( !cull || info.height_at( c.gx, c.gy + 1 ) < box_h - 0.05f ) {
        push_quad( out, batches, c.s, c.sc,
        { c.wx0, y1, c.wz0 + c.h }, { c.w, 0.0f, 0.0f }, { 0.0f, -box_h, 0.0f },
        { 0.0f, 0.0f, 1.0f }, c.uv, c.s.color_mod, 0.80f, 0.0f );
    }
    if( !cull || info.height_at( c.gx, c.gy - 1 ) < box_h - 0.05f ) {
        push_quad( out, batches, c.s, c.sc,
        { c.wx0 + c.w, y1, c.wz0 }, { -c.w, 0.0f, 0.0f }, { 0.0f, -box_h, 0.0f },
        { 0.0f, 0.0f, -1.0f }, c.uv, c.s.color_mod, 0.80f, 0.0f );
    }
    if( !cull || info.height_at( c.gx - 1, c.gy ) < box_h - 0.05f ) {
        push_quad( out, batches, c.s, c.sc,
        { c.wx0, y1, c.wz0 }, { 0.0f, 0.0f, c.h }, { 0.0f, -box_h, 0.0f },
        { -1.0f, 0.0f, 0.0f }, c.uv, c.s.color_mod, 0.80f, 0.0f );
    }
    if( !cull || info.height_at( c.gx + 1, c.gy ) < box_h - 0.05f ) {
        push_quad( out, batches, c.s, c.sc,
        { c.wx0 + c.w, y1, c.wz0 + c.h }, { 0.0f, 0.0f, -c.h }, { 0.0f, -box_h, 0.0f },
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
        emit_flat_quad_ex( opaque_out, opaque_batches, c.s, c.sc,
                           c.wx0, c.wz0, c.w, c.h, c.floor_y + VEH_ROOF_H + l_off,
                           c.uv, 1.0f, 0.30f, 0.0f );
        return;
    }

    if( eff_geom == geom_hint::veh_cabin ) {
        emit_flat_quad_ex( opaque_out, opaque_batches, base_s, c.sc,
                           c.wx0, c.wz0, c.w, c.h, c.floor_y + 0.04f + l_off,
                           c.uv, 0.24f, 0.85f, 0.0f );
        emit_flat_quad_ex( opaque_out, opaque_batches, c.s, c.sc,
                           c.wx0, c.wz0, c.w, c.h, c.floor_y + VEH_CABIN_H + l_off,
                           c.uv, 1.00f, 0.55f, 0.0f );
        return;
    }

    const bool cut_body = ( info.player_in_veh || info.player_near_veh ) &&
                          c.s.z_delta == view_z &&
                          ( ( c.gx == info.player_gx && c.gy == info.player_gy ) ||
                            ( info.player_in_veh && c.gy >= info.player_gy &&
                              c.gy <= info.player_gy + 1 &&
                              std::abs( c.gx - info.player_gx ) <= 1 ) );
    if( cut_body ) {
        emit_flat_quad_ex( opaque_out, opaque_batches, base_s, c.sc,
                           c.wx0, c.wz0, c.w, c.h, c.floor_y + 0.05f + l_off,
                           c.uv, 0.28f, 0.75f, 0.0f );
        emit_flat_quad_ex( opaque_out, opaque_batches, base_s, c.sc,
                           c.wx0, c.wz0, c.w, c.h, c.floor_y + 0.15f + l_off,
                           c.uv, 0.66f, 0.45f, 0.0f );
        emit_flat_quad_ex( opaque_out, opaque_batches, c.s, c.sc,
                           c.wx0, c.wz0, c.w, c.h, c.floor_y + VEH_CUTAWAY_H + l_off,
                           c.uv, 0.96f, 0.30f, 0.0f );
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
        emit_flat_quad_ex( opaque_out, opaque_batches, base_s, c.sc,
                           c.wx0, c.wz0, c.w, c.h, c.floor_y + ys[i] + l_off,
                           c.uv, tints[i], 0.32f, 0.0f );
    }
    emit_flat_quad_ex( opaque_out, opaque_batches, c.s, c.sc,
                       c.wx0, c.wz0, c.w, c.h, c.floor_y + ys[5] + l_off,
                       c.uv, tints[5], 0.28f, 0.0f );
}

} // namespace render25d::hd2d_detail

#endif // TILES
