#include "legacy_frontends/render25d/render25d_hd2d_scene.h"

#if defined(TILES)

#include <algorithm>
#include <array>
#include <climits>
#include <cmath>
#include <cstdint>
#include <cstdlib>

#include "legacy_frontends/render25d/render25d_hd2d_geom.h"
#include "legacy_frontends/render25d/render25d_terrain_lod.h"

namespace render25d
{
namespace
{

using hd2d_detail::PI_F;
using hd2d_detail::LEVEL_HEIGHT;
using hd2d_detail::WALL_TALL_H;
using hd2d_detail::WALL_CUTAWAY_H;
using hd2d_detail::SLAB_LOW_H;
using hd2d_detail::VEH_CUTAWAY_H;
using hd2d_detail::hd2d_grid_info;
using hd2d_detail::quad_emit_ctx;

constexpr float HD2D_FOV_Y_RAD = 24.0f * PI_F / 180.0f;
constexpr float BILLBOARD_TILT_COS = 0.9848078f; // cos(10 deg)
constexpr float BILLBOARD_TILT_SIN = 0.1736482f; // sin(10 deg)
constexpr float SHADOW_MAP_RES = 2048.0f;

float dot3( const std::array<float, 3> &a, const std::array<float, 3> &b ) noexcept
{
    return a[0] * b[0] + a[1] * b[1] + a[2] * b[2];
}

std::array<float, 3> cross3( const std::array<float, 3> &a,
                             const std::array<float, 3> &b ) noexcept
{
    return {
        a[1] * b[2] - a[2] * b[1],
        a[2] * b[0] - a[0] * b[2],
        a[0] * b[1] - a[1] * b[0]
    };
}

std::array<float, 3> norm3( const std::array<float, 3> &v ) noexcept
{
    const float len = std::sqrt( dot3( v, v ) );
    if( len < 1.0e-5f ) {
        return { 0.0f, 1.0f, 0.0f };
    }
    return { v[0] / len, v[1] / len, v[2] / len };
}

std::array<float, 16> build_sun_view_proj( const frame_25d &frame,
        const camera_3d_state &cam,
        const float vis_x, const float vis_y ) noexcept
{
    const std::array<float, 3> sun_l = norm3( {
        frame.sun_dir_x, std::max( frame.sun_elevation, 0.35f ), frame.sun_dir_y
    } );
    const std::array<float, 3> f_l{ -sun_l[0], -sun_l[1], -sun_l[2] };
    const std::array<float, 3> up_ref = ( std::abs( f_l[1] ) > 0.95f )
                                        ? std::array<float, 3>{ 0.0f, 0.0f, -1.0f }
                                        : std::array<float, 3>{ 0.0f, 1.0f, 0.0f };
    const std::array<float, 3> r_l = norm3( cross3( f_l, up_ref ) );
    const std::array<float, 3> u_l = cross3( r_l, f_l );

    const float half_ext = std::clamp( std::max( vis_x, vis_y ) * 0.65f, 18.0f, 60.0f );
    const float z_half = frame.terrain_height_active ? 75.0f : 45.0f;
    const float texel = ( 2.0f * half_ext ) / SHADOW_MAP_RES;

    const std::array<float, 3> grid_anchor{ cam.grid_offset_x, 0.0f, cam.grid_offset_y };
    const float rx = dot3( grid_anchor, r_l );
    const float uy = dot3( grid_anchor, u_l );
    const float x_off = std::floor( rx / texel ) * texel - rx;
    const float y_off = std::floor( uy / texel ) * texel - uy;

    std::array<float, 16> m{};
    m[0] = r_l[0] / half_ext;
    m[4] = r_l[1] / half_ext;
    m[8] = r_l[2] / half_ext;
    m[12] = -x_off / half_ext;

    m[1] = u_l[0] / half_ext;
    m[5] = u_l[1] / half_ext;
    m[9] = u_l[2] / half_ext;
    m[13] = -y_off / half_ext;

    m[2] = f_l[0] / ( 2.0f * z_half );
    m[6] = f_l[1] / ( 2.0f * z_half );
    m[10] = f_l[2] / ( 2.0f * z_half );
    m[14] = 0.5f;

    m[15] = 1.0f;
    return m;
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

geom_hint refine_geom_with_semantics( const frame_25d &frame, const hd2d_grid_info &info,
                                      const sprite_25d &s, const int gx, const int gy ) noexcept
{
    if( s.geom == geom_hint::overlay || s.geom == geom_hint::flat || s.geom == geom_hint::decal ||
        s.geom == geom_hint::veh_roof || s.geom == geom_hint::veh_cabin ||
        s.geom == geom_hint::veh_body || !info.in_bounds( gx, gy ) ||
        frame.cell_meta.size() < static_cast<std::size_t>( info.gw * info.gh ) ) {
        return s.geom;
    }
    const cell_semantics_25d &sem = frame.cell_meta[static_cast<std::size_t>( gy * info.gw + gx )];
    if( ( sem.ter_flags & ter_sem::WALL ) != 0 && s.geom != geom_hint::wall_thin &&
        s.geom != geom_hint::billboard ) {
        return geom_hint::wall_tall;
    }
    if( ( sem.ter_flags & ( ter_sem::WINDOW | ter_sem::DOOR ) ) != 0 &&
        s.geom == geom_hint::wall_tall ) {
        return geom_hint::wall_thin;
    }
    if( ( sem.furn_flags & furn_sem::FLAT_SURF ) != 0 && s.geom == geom_hint::billboard &&
        s.material_flag > 0.2f && s.material_flag < 0.85f ) {
        return geom_hint::slab_low;
    }
    return s.geom;
}

struct hd2d_grid_info_ext {
    // helper checks using frame grid_rgba seen channel
};

bool is_cell_seen( const frame_25d &frame, const std::size_t idx ) noexcept
{
    if( frame.grid_rgba.size() < ( idx + 1 ) * 4 ) {
        return true;
    }
    return frame.grid_rgba[idx * 4 + 3] > 127;
}

float mesh_slab_height( const std::uint16_t mesh_id ) noexcept
{
    switch( mesh_id ) {
        case MESH_TV:
            return 0.40f;
        case MESH_FOOT_LOCKER:
            return 0.42f;
        case MESH_BENCH:
            return 0.44f;
        case MESH_COFFEE_TABLE:
            return 0.45f;
        case MESH_HAY:
            return 0.46f;
        case MESH_SOFA:
        case MESH_PALLET:
            return 0.48f;
        case MESH_BED:
            return 0.50f;
        case MESH_AUTODOC:
            return 0.54f;
        case MESH_CARDBOARD_BOX:
            return 0.56f;
        case MESH_HOSPITAL_BED:
            return 0.62f;
        case MESH_TABLE:
            return 0.72f;
        case MESH_DESK:
        case MESH_METAL_CRATE:
            return 0.76f;
        case MESH_CRATE:
        case MESH_LAB_BENCH:
            return 0.78f;
        case MESH_POOL_TABLE:
        case MESH_SAFE:
            return 0.80f;
        case MESH_RACK:
        case MESH_AIR_CONDITIONER:
        case MESH_ANVIL:
            return 0.82f;
        case MESH_WORKBENCH:
            return 0.85f;
        case MESH_SINK:
            return 0.86f;
        case MESH_CUPBOARD:
        case MESH_COUNTER:
        case MESH_WASHER:
        case MESH_GRILL:
        case MESH_BARREL:
            return 0.88f;
        case MESH_OVEN:
            return 0.90f;
        case MESH_DISPLAYCASE:
            return 0.92f;
        case MESH_FILING_CABINET:
            return 1.24f;
        default:
            return 0.0f;
    }
}

bool is_organic_hash_mesh( const std::uint16_t mesh_id ) noexcept
{
    switch( mesh_id ) {
        case MESH_TREE:
        case MESH_TREE_PINE:
        case MESH_SHRUB:
        case MESH_BOULDER:
        case MESH_RUBBLE:
            return true;
        default:
            return false;
    }
}

bool is_symmetric_mesh( const std::uint16_t mesh_id ) noexcept
{
    switch( mesh_id ) {
        case MESH_TRASHCAN:
        case MESH_TABLE:
        case MESH_CRATE:
        case MESH_CARDBOARD_BOX:
        case MESH_INDOOR_PLANT:
        case MESH_STOOL:
        case MESH_RACK_COAT:
        case MESH_WATER_HEATER:
        case MESH_STANDING_TANK:
        case MESH_PALLET:
        case MESH_HYDRANT:
        case MESH_FLOOR_LAMP:
        case MESH_BARREL:
        case MESH_MANNEQUIN:
        case MESH_HAY:
        case MESH_ANVIL:
        case MESH_WATER_PUMP:
        case MESH_STATUE:
            return true;
        default:
            return false;
    }
}

bool is_row_aligned_mesh( const std::uint16_t mesh_id ) noexcept
{
    switch( mesh_id ) {
        case MESH_BENCH:
        case MESH_SANDBAG:
        case MESH_JERSEY_BARRIER:
        case MESH_ROAD_BARRIER:
            return true;
        default:
            return false;
    }
}

hd2d_grid_info build_height_grid( const frame_25d &frame, const float tw, const float th )
{
    hd2d_grid_info info;
    info.gw = std::max( frame.grid_w, 1 );
    info.gh = std::max( frame.grid_h, 1 );
    const std::size_t cells = static_cast<std::size_t>( info.gw * info.gh );
    info.terrain_active = frame.terrain_height_active &&
                          frame.terrain_corners.size() >= static_cast<std::size_t>( ( info.gw + 1 ) * ( info.gh + 1 ) ) &&
                          frame.terrain_flat_y.size() >= cells &&
                          frame.terrain_mode.size() >= cells &&
                          frame.water_depth.size() >= cells;
    if( info.terrain_active ) {
        info.terrain_corners = frame.terrain_corners;
        info.terrain_flat_y = frame.terrain_flat_y;
        info.terrain_mode = frame.terrain_mode;
        info.water_depth = frame.water_depth;
        info.cliff_emitted.assign( cells, 0 );
    }
    info.box_h.assign( cells, 0.0f );
    info.slab_h.assign( cells, 0.0f );
    info.has_vehicle.assign( cells, 0 );
    info.has_slab.assign( cells, 0 );
    info.has_bench.assign( cells, 0 );
    info.mesh_at.assign( cells, MESH_NONE );
    info.is_wall.assign( cells, 0 );
    info.is_seen.assign( cells, 0 );
    info.is_known.assign( cells, 0 );
    info.veh_skirt_emitted.assign( cells, 0 );
    info.ground_layer.assign( cells, 0 );
    info.billboard_layer.assign( cells, 0 );
    info.veh_layer.assign( cells, 0 );

    info.player_gx = static_cast<int>( std::floor(
                                           ( frame.player_px_x - frame.grid_origin_px_x ) / tw ) );
    info.player_gy = static_cast<int>( std::floor(
                                           ( frame.player_px_y - frame.grid_origin_px_y ) / th ) );

    for( std::size_t i = 0; i < cells; ++i ) {
        info.is_seen[i] = is_cell_seen( frame, i ) ? 1 : 0;
        info.is_known[i] = info.is_seen[i];
    }

    const bool has_meta = ( frame.cell_meta.size() >= cells );
    if( has_meta ) {
        for( std::size_t i = 0; i < cells; ++i ) {
            if( info.is_seen[i] == 0 ) {
                continue;
            }
            const cell_semantics_25d &sem = frame.cell_meta[i];
            if( ( sem.ter_flags & ter_sem::OPAQUE ) != 0 &&
                ( sem.ter_flags & ( ter_sem::TREE | ter_sem::DOOR | ter_sem::WINDOW ) ) == 0 ) {
                info.box_h[i] = WALL_TALL_H;
            }
            if( ( sem.ter_flags & ( ter_sem::WALL | ter_sem::WINDOW | ter_sem::DOOR ) ) != 0 ||
                info.box_h[i] > 0.5f ) {
                info.is_wall[i] = 1;
            }
            if( ( sem.veh_flags & veh_sem::HAS_VEH ) != 0 ) {
                info.has_vehicle[i] = 1;
            }
            if( ( sem.furn_flags & furn_sem::FLAT_SURF ) != 0 ) {
                info.has_slab[i] = 1;
                info.slab_h[i] = SLAB_LOW_H;
            }
        }
    }

    for( const sprite_25d &s : frame.sprites ) {
        if( s.z_delta != frame.view_z || s.geom == geom_hint::overlay ) {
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
        info.is_known[idx] = 1;
        if( s.mesh_id != MESH_NONE ) {
            info.mesh_at[idx] = s.mesh_id;
        }
        if( s.mesh_id == MESH_BENCH ) {
            info.has_bench[idx] = 1;
        }
        const float mh = mesh_slab_height( s.mesh_id );
        if( mh > 0.0f ) {
            info.has_slab[idx] = 1;
            info.slab_h[idx] = std::max( info.slab_h[idx], mh );
        }
        if( s.geom == geom_hint::veh_cabin || s.geom == geom_hint::veh_body ||
            s.geom == geom_hint::veh_roof ) {
            info.has_vehicle[idx] = 1;
        } else if( s.geom == geom_hint::slab_low ) {
            info.has_slab[idx] = 1;
            info.slab_h[idx] = std::max( info.slab_h[idx], SLAB_LOW_H );
        } else if( s.geom == geom_hint::wall_thin ) {
            info.box_h[idx] = 0.0f;
            info.is_wall[idx] = 1;
        } else if( s.geom == geom_hint::wall_tall ) {
            const bool cut = gy > info.player_gy && gy <= info.player_gy + 2 &&
                             std::abs( gx - info.player_gx ) <= 1;
            info.box_h[idx] = cut ? WALL_CUTAWAY_H : WALL_TALL_H;
            info.is_wall[idx] = 1;
        }
    }

    info.player_in_veh = info.is_vehicle( info.player_gx, info.player_gy );
    for( int dy = -1; dy <= 1 && !info.player_near_veh; ++dy ) {
        for( int dx = -1; dx <= 1; ++dx ) {
            if( info.is_vehicle( info.player_gx + dx, info.player_gy + dy ) ) {
                info.player_near_veh = true;
                break;
            }
        }
    }
    return info;
}

float compute_mesh_yaw( const sprite_25d &s, const hd2d_grid_info &info,
                        const int gx, const int gy ) noexcept
{
    if( std::abs( s.angle_rad ) >= 1.0e-3f ) {
        return s.angle_rad;
    }
    if( is_organic_hash_mesh( s.mesh_id ) ) {
        const std::uint32_t hx = ( static_cast<std::uint32_t>( s.tile_x ) * 73856093u ) ^
                                 ( static_cast<std::uint32_t>( s.tile_y ) * 19349663u );
        return static_cast<float>( hx % 32u ) * ( 2.0f * PI_F / 32.0f );
    }
    if( is_symmetric_mesh( s.mesh_id ) ) {
        return 0.0f;
    }
    if( is_row_aligned_mesh( s.mesh_id ) ) {
        const bool ns = ( info.mesh_id_at( gx, gy - 1 ) == s.mesh_id ) ||
                        ( info.mesh_id_at( gx, gy + 1 ) == s.mesh_id );
        const bool ew = ( info.mesh_id_at( gx - 1, gy ) == s.mesh_id ) ||
                        ( info.mesh_id_at( gx + 1, gy ) == s.mesh_id );
        return ( ns && !ew ) ? ( PI_F * 0.5f ) : 0.0f;
    }
    const bool ns_same = ( info.mesh_id_at( gx, gy - 1 ) == s.mesh_id ) ||
                         ( info.mesh_id_at( gx, gy + 1 ) == s.mesh_id );
    const bool ew_same = ( info.mesh_id_at( gx - 1, gy ) == s.mesh_id ) ||
                         ( info.mesh_id_at( gx + 1, gy ) == s.mesh_id );

    struct dir_cand {
        int dx;
        int dy;
        float yaw;
    };
    static constexpr std::array<dir_cand, 4> DIRS = {{
            { 0, 1, 0.0f },
            { 0, -1, PI_F },
            { 1, 0, PI_F * 0.5f },
            { -1, 0, -PI_F * 0.5f },
        }
    };

    float best_score = -1.0e9f;
    float best_yaw = 0.0f;
    for( const dir_cand &d : DIRS ) {
        if( ( ns_same && !ew_same && d.dx == 0 ) || ( ew_same && !ns_same && d.dy == 0 ) ) {
            continue;
        }
        float score = 0.0f;
        const int bx = gx - d.dx;
        const int by = gy - d.dy;
        if( info.is_wall_at( bx, by ) ) {
            score += 6.0f;
        } else if( !info.is_known_at( bx, by ) ) {
            score += 3.0f;
        }
        const int fx = gx + d.dx;
        const int fy = gy + d.dy;
        if( info.is_open_floor( fx, fy ) ) {
            score += 4.0f;
        }
        if( info.is_open_floor( gx + d.dx * 2, gy + d.dy * 2 ) ) {
            score += 1.5f;
        }
        if( info.is_wall_at( fx, fy ) || !info.is_known_at( fx, fy ) ) {
            score -= 8.0f;
        }
        if( info.mesh_id_at( fx, fy ) != MESH_NONE ) {
            score -= 3.0f;
        }
        if( d.dy == 1 ) {
            score += 0.4f;
        } else if( d.dx == 1 ) {
            score += 0.2f;
        }
        if( score > best_score ) {
            best_score = score;
            best_yaw = d.yaw;
        }
    }
    return best_yaw;
}

void emit_mesh_instance( const sprite_25d &s, const hd2d_grid_info &info,
                         const int gx, const int gy,
                         const float wx0, const float wz0,
                         const float w, const float h, const float floor_y,
                         std::vector<mesh_instance_3d> &mesh_out,
                         std::vector<mesh_batch_3d> &mesh_batches )
{
    const float yaw = compute_mesh_yaw( s, info, gx, gy );
    const float desat = s.is_memory ? 0.50f : ( s.is_low_light ? 0.65f : 0.0f );
    const float dim = ( s.is_low_light && !s.is_memory ) ? 0.62f : 1.0f;
    const float em_str = ( s.mesh_id == MESH_CONSOLE && !s.mesh_broken && !s.is_memory ) ? 2.4f : 0.0f;
    const mesh_instance_3d inst{
        { wx0 + w * 0.5f, floor_y, wz0 + h * 0.5f, std::min( w, h ) },
        { yaw, 0.28f, desat, em_str },
        { s.color_mod[0] * dim, s.color_mod[1] * dim, s.color_mod[2] * dim, s.color_mod[3] }
    };
    const Uint32 idx = static_cast<Uint32>( mesh_out.size() );
    mesh_out.push_back( inst );
    if( mesh_batches.empty() || mesh_batches.back().id != static_cast<mesh_asset_id>( s.mesh_id ) ) {
        mesh_batches.push_back( { static_cast<mesh_asset_id>( s.mesh_id ), idx, 1 } );
    } else {
        mesh_batches.back().count += 1;
    }
}

void emit_billboard_quad( const sprite_25d &s, const sidecar_textures &sc,
                          const std::array<float, 4> &uv, hd2d_grid_info &info,
                          const camera_3d_state &cam,
                          const int gx, const int gy,
                          const float wx0, const float wz0,
                          const float w, const float h, const float floor_y,
                          std::vector<gpu_quad_3d> &out,
                          std::vector<quad_batch_3d> &batches )
{
    float z_bias = 0.0f;
    if( info.in_bounds( gx, gy ) ) {
        const std::size_t cidx = static_cast<std::size_t>( gy * info.gw + gx );
        z_bias = std::min( static_cast<float>( info.billboard_layer[cidx]++ ) * 0.0025f, 0.06f );
    }
    float base_y = floor_y;
    float fwd_shift = -0.12f + z_bias;
    const float sh = info.is_slab( gx, gy ) ? std::max( info.slab_height_at( gx, gy ), SLAB_LOW_H ) : 0.0f;
    if( s.is_entity ) {
        fwd_shift += 0.03f;
        if( info.is_vehicle( gx, gy ) ) {
            base_y = floor_y + VEH_CUTAWAY_H + 0.05f;
            fwd_shift = -0.02f + z_bias;
        } else if( sh > 0.0f ) {
            base_y = floor_y + sh + 0.02f;
            fwd_shift = -0.04f + z_bias;
        }
    } else if( info.is_vehicle( gx, gy ) ) {
        base_y = floor_y + VEH_CUTAWAY_H + 0.04f;
        fwd_shift = -0.04f + z_bias;
    } else if( sh > 0.0f ) {
        base_y = floor_y + sh + 0.01f;
    }

    const float cy_cos = std::cos( cam.yaw_rad );
    const float cy_sin = std::sin( cam.yaw_rad );
    const float bh_y = h * BILLBOARD_TILT_COS;
    const float bh_d = h * BILLBOARD_TILT_SIN;
    const float center_x = wx0 + w * 0.5f + cy_sin * ( h * 0.5f + fwd_shift );
    const float center_z = wz0 + h * 0.5f + cy_cos * ( h * 0.5f + fwd_shift );
    const std::array<float, 3> right{ w * cy_cos, 0.0f, -w * cy_sin };
    const std::array<float, 3> down{ bh_d * cy_sin, -bh_y, bh_d * cy_cos };
    const std::array<float, 3> origin{
        center_x - 0.5f * right[0] - down[0],
        base_y + bh_y,
        center_z - 0.5f * right[2] - down[2]
    };
    hd2d_detail::push_quad( out, batches, s, sc, origin, right, down,
    { 0.95f * cy_sin, 0.30f, 0.95f * cy_cos }, uv, s.color_mod, 0.78f, 0.0f );
}

} // namespace

camera_3d_state build_hd2d_camera( const frame_25d &frame,
                                   const bool hd2d_enabled,
                                   const float pitch_deg,
                                   const float yaw_deg ) noexcept
{
    camera_3d_state cam;
    cam.hd2d_enabled = hd2d_enabled;
    cam.vp_w = std::max( frame.viewport_w, 1 );
    cam.vp_h = std::max( frame.viewport_h, 1 );
    cam.tile_w = std::max( frame.tile_w, 1 );
    cam.tile_h = std::max( frame.tile_h, 1 );

    const float vp_w = static_cast<float>( cam.vp_w );
    const float vp_h = static_cast<float>( cam.vp_h );
    const float tw = static_cast<float>( cam.tile_w );
    const float th = static_cast<float>( cam.tile_h );
    const float vis_x = vp_w / tw;
    const float vis_y = vp_h / th;

    cam.cam_center_px_x = vp_w * 0.5f;
    cam.cam_center_px_y = vp_h * 0.5f;
    cam.grid_offset_x = ( cam.cam_center_px_x - frame.grid_origin_px_x ) / tw;
    cam.grid_offset_y = ( cam.cam_center_px_y - frame.grid_origin_px_y ) / th;
    cam.aspect = vp_w / vp_h;
    cam.fov_y_rad = HD2D_FOV_Y_RAD;
    cam.pitch_rad = std::clamp( pitch_deg, 6.0f, 80.0f ) * PI_F / 180.0f;
    cam.yaw_rad = yaw_deg * PI_F / 180.0f;

    cam.view_proj.fill( 0.0f );
    if( hd2d_enabled ) {
        const float sin_p = std::sin( cam.pitch_rad );
        const float cos_p = std::cos( cam.pitch_rad );
        const float sin_y = std::sin( cam.yaw_rad );
        const float cos_y = std::cos( cam.yaw_rad );
        const float half_fov = cam.fov_y_rad * 0.5f;
        const float f = 1.0f / std::tan( half_fov );

        const float top_ang = std::max( cam.pitch_rad - half_fov, 0.20f );
        const float z_top_ratio = std::max( sin_p / std::tan( top_ang ) - cos_p, 0.15f );
        const float x_top_ratio = ( sin_p / std::sin( top_ang ) ) * std::tan( half_fov );
        const float d_max_y = 0.48f * vis_y / z_top_ratio;
        const float d_max_x = 0.46f * vis_y / std::max( x_top_ratio, 0.10f );
        const float dist = std::clamp( std::min( d_max_y, d_max_x ), 8.0f, 240.0f );

        const float near_z = frame.far_terrain_active ? 1.5f : 1.0f;
        const float far_z = frame.far_terrain_active
                            ? std::max( dist * 6.0f, 9200.0f )
                            : std::max( dist * 4.0f, 160.0f );
        const float a = far_z / ( far_z - near_z );

        const float rx = cos_y, ry = 0.0f, rz = -sin_y;
        const float fx = -cos_p * sin_y, fy = -sin_p, fz = -cos_p * cos_y;
        const float ux = -sin_p * sin_y, uy = cos_p, uz = -sin_p * cos_y;

        const float fx_a = f / cam.aspect;
        cam.view_proj[0] = rx * fx_a;
        cam.view_proj[4] = ry * fx_a;
        cam.view_proj[8] = rz * fx_a;
        cam.view_proj[12] = 0.0f;

        cam.view_proj[1] = ux * f;
        cam.view_proj[5] = uy * f;
        cam.view_proj[9] = uz * f;
        cam.view_proj[13] = 0.0f;

        cam.view_proj[2] = fx * a;
        cam.view_proj[6] = fy * a;
        cam.view_proj[10] = fz * a;
        cam.view_proj[14] = ( dist - near_z ) * a;

        cam.view_proj[3] = fx;
        cam.view_proj[7] = fy;
        cam.view_proj[11] = fz;
        cam.view_proj[15] = dist;

        cam.dist = dist;
        cam.focus_depth = dist;
        cam.eye_x = -dist * fx;
        cam.eye_y = -dist * fy;
        cam.eye_z = -dist * fz;
    } else {
        cam.view_proj[0] = 2.0f / std::max( vis_x, 1.0f );
        cam.view_proj[6] = -0.02f;
        cam.view_proj[9] = -2.0f / std::max( vis_y, 1.0f );
        cam.view_proj[14] = 0.5f;
        cam.view_proj[15] = 1.0f;
        cam.dist = 1.0f;
        cam.focus_depth = 1.0f;
        cam.eye_x = 0.0f;
        cam.eye_y = 20.0f;
        cam.eye_z = 0.0f;
    }

    cam.sun_view_proj = build_sun_view_proj( frame, cam, vis_x, vis_y );
    cam.terrain_height_active = hd2d_enabled && frame.terrain_height_active &&
                                frame.grid_w > 0 && frame.grid_h > 0 &&
                                frame.terrain_corners.size() >=
                                static_cast<std::size_t>( ( frame.grid_w + 1 ) * ( frame.grid_h + 1 ) );
    if( cam.terrain_height_active ) {
        cam.pick_gw = frame.grid_w;
        cam.pick_gh = frame.grid_h;
        cam.pick_origin_wx = ( frame.grid_origin_px_x - cam.cam_center_px_x ) / tw;
        cam.pick_origin_wz = ( frame.grid_origin_px_y - cam.cam_center_px_y ) / th;
        const int cw = frame.grid_w + 1;
        const int ch = frame.grid_h + 1;
        cam.pick_corners = frame.terrain_corners;
        if( frame.terrain_mode.size() >= static_cast<std::size_t>( frame.grid_w * frame.grid_h ) &&
            frame.terrain_flat_y.size() >= static_cast<std::size_t>( frame.grid_w * frame.grid_h ) ) {
            for( int gy = 0; gy < frame.grid_h; ++gy ) {
                for( int gx = 0; gx < frame.grid_w; ++gx ) {
                    const std::size_t cidx = static_cast<std::size_t>( gy * frame.grid_w + gx );
                    if( frame.terrain_mode[cidx] == 1 && std::isfinite( frame.terrain_flat_y[cidx] ) ) {
                        const float fy = frame.terrain_flat_y[cidx];
                        cam.pick_corners[static_cast<std::size_t>( gy * cw + gx )] = fy;
                        cam.pick_corners[static_cast<std::size_t>( gy * cw + gx + 1 )] = fy;
                        cam.pick_corners[static_cast<std::size_t>( ( gy + 1 ) * cw + gx )] = fy;
                        cam.pick_corners[static_cast<std::size_t>( ( gy + 1 ) * cw + gx + 1 )] = fy;
                    }
                }
            }
        }
        ( void )ch;
    }
    return cam;
}

namespace
{

float sample_pick_height( const camera_3d_state &cam, const float wx, const float wz ) noexcept
{
    const float gx = wx - cam.pick_origin_wx;
    const float gy = wz - cam.pick_origin_wz;
    const int x0 = std::clamp( static_cast<int>( std::floor( gx ) ), 0, cam.pick_gw - 1 );
    const int y0 = std::clamp( static_cast<int>( std::floor( gy ) ), 0, cam.pick_gh - 1 );
    const float fx = std::clamp( gx - static_cast<float>( x0 ), 0.0f, 1.0f );
    const float fy = std::clamp( gy - static_cast<float>( y0 ), 0.0f, 1.0f );
    const int cw = cam.pick_gw + 1;
    const float h00 = cam.pick_corners[static_cast<std::size_t>( y0 * cw + x0 )];
    const float h10 = cam.pick_corners[static_cast<std::size_t>( y0 * cw + x0 + 1 )];
    const float h01 = cam.pick_corners[static_cast<std::size_t>( ( y0 + 1 ) * cw + x0 )];
    const float h11 = cam.pick_corners[static_cast<std::size_t>( ( y0 + 1 ) * cw + x0 + 1 )];
    const float top = h00 + ( h10 - h00 ) * fx;
    const float bot = h01 + ( h11 - h01 ) * fx;
    return top + ( bot - top ) * fy;
}

} // namespace

bool unproject_screen_to_2d_px( const camera_3d_state &cam,
                                const point &scr_pos,
                                const point &win_size,
                                float &out_x,
                                float &out_y ) noexcept
{
    if( !cam.hd2d_enabled || win_size.x <= 0 || win_size.y <= 0 ||
        cam.tile_w <= 0 || cam.tile_h <= 0 ) {
        return false;
    }
    const float w = static_cast<float>( win_size.x );
    const float h = static_cast<float>( win_size.y );
    const float ndc_x = ( static_cast<float>( scr_pos.x ) / w ) * 2.0f - 1.0f;
    const float ndc_y = 1.0f - ( static_cast<float>( scr_pos.y ) / h ) * 2.0f;
    const float f = 1.0f / std::tan( cam.fov_y_rad * 0.5f );
    const float sin_p = std::sin( cam.pitch_rad );
    const float cos_p = std::cos( cam.pitch_rad );
    const float sin_y = std::sin( cam.yaw_rad );
    const float cos_y = std::cos( cam.yaw_rad );

    const float rx = cos_y, ry = 0.0f, rz = -sin_y;
    const float fx = -cos_p * sin_y, fy = -sin_p, fz = -cos_p * cos_y;
    const float ux = -sin_p * sin_y, uy = cos_p, uz = -sin_p * cos_y;

    const float sx = ndc_x * cam.aspect / f;
    const float sy = ndc_y / f;
    const float dx = fx + sx * rx + sy * ux;
    const float dy = fy + sx * ry + sy * uy;
    const float dz = fz + sx * rz + sy * uz;
    if( cam.terrain_height_active && !cam.pick_corners.empty() && cam.pick_gw > 0 && cam.pick_gh > 0 ) {
        const float t_start = std::max( 1.0f, cam.dist * 0.25f );
        const float t_end = cam.dist * 2.5f;
        const float step = 0.35f;
        float prev_t = t_start;
        float prev_diff = ( cam.eye_y + prev_t * dy ) -
                          sample_pick_height( cam, cam.eye_x + prev_t * dx, cam.eye_z + prev_t * dz );
        for( float t = t_start + step; t <= t_end; t += step ) {
            const float wx = cam.eye_x + t * dx;
            const float wz = cam.eye_z + t * dz;
            const float diff = ( cam.eye_y + t * dy ) - sample_pick_height( cam, wx, wz );
            if( prev_diff > 0.0f && diff <= 0.0f ) {
                float lo = prev_t;
                float hi = t;
                for( int it = 0; it < 6; ++it ) {
                    const float mid = 0.5f * ( lo + hi );
                    const float md = ( cam.eye_y + mid * dy ) -
                                     sample_pick_height( cam, cam.eye_x + mid * dx, cam.eye_z + mid * dz );
                    if( md > 0.0f ) {
                        lo = mid;
                    } else {
                        hi = mid;
                    }
                }
                const float hit_t = 0.5f * ( lo + hi );
                out_x = ( cam.eye_x + hit_t * dx ) * static_cast<float>( cam.tile_w ) + w * 0.5f;
                out_y = ( cam.eye_z + hit_t * dz ) * static_cast<float>( cam.tile_h ) + h * 0.5f;
                return true;
            }
            prev_t = t;
            prev_diff = diff;
        }
    }
    if( std::abs( dy ) < 1.0e-4f ) {
        return false;
    }
    const float t = -cam.eye_y / dy;
    if( t <= 0.1f ) {
        return false;
    }
    const float world_x = cam.eye_x + t * dx;
    const float world_z = cam.eye_z + t * dz;
    out_x = world_x * static_cast<float>( cam.tile_w ) + w * 0.5f;
    out_y = world_z * static_cast<float>( cam.tile_h ) + h * 0.5f;
    return true;
}

void build_hd2d_quads( const frame_25d &frame,
                       const camera_3d_state &cam,
                       detail::context_25d &ctx,
                       std::vector<gpu_quad_3d> &opaque_out,
                       std::vector<quad_batch_3d> &opaque_batches,
                       std::vector<gpu_quad_3d> &overlay_out,
                       std::vector<quad_batch_3d> &overlay_batches,
                       std::vector<mesh_instance_3d> &mesh_out,
                       std::vector<mesh_batch_3d> &mesh_batches )
{
    opaque_out.clear();
    opaque_batches.clear();
    overlay_out.clear();
    overlay_batches.clear();
    mesh_out.clear();
    mesh_batches.clear();
    opaque_out.reserve( frame.sprites.size() * 2 );
    overlay_out.reserve( frame.sprites.size() / 4 + 16 );

    const float tw = static_cast<float>( std::max( frame.tile_w, 1 ) );
    const float th = static_cast<float>( std::max( frame.tile_h, 1 ) );
    hd2d_grid_info info = build_height_grid( frame, tw, th );
    std::size_t ortho_seq = 0;
    int near_min_gx = INT_MAX;
    int near_max_gx = INT_MIN;
    int near_min_gy = INT_MAX;
    int near_max_gy = INT_MIN;

    for( const sprite_25d &s : frame.sprites ) {
        const float wx0 = ( s.dst_rect[0] - cam.cam_center_px_x ) / tw;
        const float wz0 = ( s.dst_rect[1] - cam.cam_center_px_y ) / th;
        const float w = s.dst_rect[2] / tw;
        const float h = s.dst_rect[3] / th;
        const int px_gx = static_cast<int>( std::floor(
                                                ( s.dst_rect[0] + s.dst_rect[2] * 0.5f - frame.grid_origin_px_x ) / tw ) );
        const int px_gy = static_cast<int>( std::floor(
                                                ( s.dst_rect[1] + s.dst_rect[3] * 0.5f - frame.grid_origin_px_y ) / th ) );
        const int log_gx = s.tile_x - frame.grid_min_x;
        const int log_gy = s.tile_y - frame.grid_min_y;
        const bool use_log = ( s.is_entity || s.geom == geom_hint::billboard ) &&
                             info.in_bounds( log_gx, log_gy );
        const int gx = use_log ? log_gx : px_gx;
        const int gy = use_log ? log_gy : px_gy;
        const float ter_y = ( cam.hd2d_enabled && info.terrain_active && s.z_delta >= 0 )
                            ? info.cell_center_y( gx, gy ) : 0.0f;
        const float floor_y = static_cast<float>( s.z_delta - frame.view_z ) * LEVEL_HEIGHT + ter_y;
        const std::array<float, 4> uv = compute_flipped_uv( s );
        const sidecar_textures sc = ctx.sidecars.lookup(
                                        ctx.device, s.sprite_index,
                                        ctx.fallback_emissive, ctx.fallback_normal );

        if( !cam.hd2d_enabled ) {
            const bool is_overlay = ( s.geom == geom_hint::overlay ) || ( s.color_mod[3] < 0.94f );
            const float y = floor_y + static_cast<float>( ortho_seq++ ) * 0.0002f;
            hd2d_detail::emit_flat_quad_ex( is_overlay ? overlay_out : opaque_out,
                                            is_overlay ? overlay_batches : opaque_batches,
                                            s, sc, wx0, wz0, w, h, y, uv, 1.0f, 0.85f, 0.0f );
            continue;
        }

        // Replace matching furniture sprites with real Blender 3D GLB meshes.
        if( s.mesh_id != MESH_NONE && detail::ensure_mesh_loaded( ctx, s.mesh_id ) ) {
            emit_mesh_instance( s, info, gx, gy, wx0, wz0, w, h, floor_y, mesh_out, mesh_batches );
            continue;
        }

        const geom_hint eff_geom = refine_geom_with_semantics( frame, info, s, gx, gy );
        const bool is_overlay = ( eff_geom == geom_hint::overlay ) || ( eff_geom == geom_hint::decal ) ||
                                ( s.color_mod[3] < 0.94f );
        if( !is_overlay && info.in_bounds( gx, gy ) ) {
            near_min_gx = std::min( near_min_gx, gx );
            near_max_gx = std::max( near_max_gx, gx );
            near_min_gy = std::min( near_min_gy, gy );
            near_max_gy = std::max( near_max_gy, gy );
        }
        std::vector<gpu_quad_3d> &out = is_overlay ? overlay_out : opaque_out;
        std::vector<quad_batch_3d> &batches = is_overlay ? overlay_batches : opaque_batches;
        const quad_emit_ctx qctx{ s, sc, uv, gx, gy, wx0, wz0, w, h, floor_y };

        switch( eff_geom ) {
            case geom_hint::flat: {
                float y_bias = 0.0f;
                if( info.in_bounds( gx, gy ) ) {
                    const std::size_t cidx = static_cast<std::size_t>( gy * info.gw + gx );
                    y_bias = static_cast<float>( info.ground_layer[cidx]++ ) * 0.0015f;
                }
                hd2d_detail::emit_terrain_ground( qctx, info, y_bias,
                                                  opaque_out, opaque_batches,
                                                  overlay_out, overlay_batches );
                break;
            }
            case geom_hint::decal: {
                float y_bias = 0.010f;
                if( info.in_bounds( gx, gy ) ) {
                    const std::size_t cidx = static_cast<std::size_t>( gy * info.gw + gx );
                    y_bias += static_cast<float>( info.ground_layer[cidx]++ ) * 0.003f;
                }
                hd2d_detail::emit_terrain_decal( qctx, info, y_bias,
                                                 overlay_out, overlay_batches );
                break;
            }
            case geom_hint::overlay:
                hd2d_detail::emit_flat_quad_ex( out, batches, s, sc, wx0, wz0, w, h,
                                                floor_y + 0.008f, uv, 1.0f, 0.88f, 0.0f );
                break;
            case geom_hint::wall_tall:
            case geom_hint::wall_half:
                hd2d_detail::emit_extruded_box( qctx, info, frame.view_z, out, batches );
                break;
            case geom_hint::wall_thin:
                hd2d_detail::emit_thin_wall_panel( qctx, info, frame.view_z, out, batches );
                break;
            case geom_hint::slab_low:
                hd2d_detail::emit_low_slab( qctx, info, frame.view_z, out, batches );
                break;
            case geom_hint::cabinet_3d:
                hd2d_detail::emit_cabinet_3d( qctx, info, frame.view_z,
                                              compute_mesh_yaw( s, info, gx, gy ),
                                              out, batches );
                break;
            case geom_hint::veh_cabin:
            case geom_hint::veh_body:
            case geom_hint::veh_roof:
                hd2d_detail::emit_vehicle_part( qctx, info, frame.view_z, eff_geom,
                                                opaque_out, opaque_batches,
                                                overlay_out, overlay_batches );
                break;
            case geom_hint::billboard:
                emit_billboard_quad( s, sc, uv, info, cam, gx, gy, wx0, wz0, w, h, floor_y,
                                     out, batches );
                break;
        }
    }
    if( near_min_gx <= near_max_gx && near_min_gy <= near_max_gy ) {
        ctx.frame.near_bounds_valid = true;
        ctx.frame.near_min_abs_x = frame.abs_origin_x + near_min_gx;
        ctx.frame.near_max_abs_x = frame.abs_origin_x + near_max_gx;
        ctx.frame.near_min_abs_y = frame.abs_origin_y + near_min_gy;
        ctx.frame.near_max_abs_y = frame.abs_origin_y + near_max_gy;
    }
    if( cam.hd2d_enabled && frame.far_terrain_active ) {
        detail::append_lod_forest_props( ctx.frame, cam, ctx, mesh_out, mesh_batches );
    }
}

} // namespace render25d

#endif // TILES
