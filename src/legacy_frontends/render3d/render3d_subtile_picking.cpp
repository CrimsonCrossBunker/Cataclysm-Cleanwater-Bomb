#include "legacy_frontends/render3d/render3d_subtile_picking.h"

#if defined(TILES)

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <limits>
#include <set>
#include <vector>

#include "domains/character/character.h"
#include "domains/systems/calendar.h"
#include "domains/systems/options.h"
#include "domains/vehicles/veh_type.h"
#include "domains/vehicles/vehicle.h"
#include "domains/vehicles/vehicle_part_sprite.h"
#include "domains/vehicles/vehicle_render_plan.h"
#include "legacy_frontends/legacy_world_globals.h"
#include "legacy_frontends/render3d/render3d_instances.h"
#include "legacy_frontends/render3d/render3d_terrain_height.h"
#include "legacy_frontends/render3d/render3d_terrain_traits.h"
#include "legacy_frontends/sdl/tile_lookup.h"

namespace render3d::detail
{

float creature_size_scale( const creature_size size )
{
    switch( size ) {
        case creature_size::tiny:
            return 0.4f;
        case creature_size::small:
            return 0.7f;
        case creature_size::medium:
            return 1.0f;
        case creature_size::large:
            return 1.4f;
        case creature_size::huge:
            return 2.0f;
        default:
            return 1.0f;
    }
}



namespace
{

std::optional<std::pair<float, float>> raycast_heightfield_cell(
                                        const vec3 &ray, const int tx, const int ty, const float enter, const float leave,
                                        const bool first_cell, const float previous_exit_d, float &last_d_out )
{
    const float cell_x = static_cast<float>( tx + TERRAIN_HEIGHT_ORIGIN );
    const float cell_y = static_cast<float>( ty + TERRAIN_HEIGHT_ORIGIN );
    std::array<float, 2> ends{ leave, leave };
    int segment_count = 1;
    const float diagonal_denominator = ray.x - ray.y;
    if( std::abs( diagonal_denominator ) > 1e-8f ) {
        const float diagonal = ( cell_x - cell_y - g_eye.x + g_eye.y ) / diagonal_denominator;
        if( diagonal > enter && diagonal < leave ) {
            ends[0] = diagonal;
            ends[1] = leave;
            segment_count = 2;
        }
    }
    const auto difference = [&]( const float distance, const bool first_triangle ) {
        const float local_x = g_eye.x + ray.x * distance - cell_x;
        const float local_y = g_eye.y + ray.y * distance - cell_y;
        const float height = sample_terrain_picking_height( tx, ty, local_x, local_y,
                             first_triangle );
        return g_eye.z + ray.z * distance - height;
    };
    const auto hit_position = [&]( const float distance ) {
        const float wx = std::clamp( g_eye.x + ray.x * distance, cell_x + 1e-4f,
                                     cell_x + 1.0f - 1e-4f );
        const float wy = std::clamp( g_eye.y + ray.y * distance, cell_y + 1e-4f,
                                     cell_y + 1.0f - 1e-4f );
        return std::make_pair( wx, wy );
    };

    float segment_start = enter;
    float last_d = 0.0f;
    for( int segment = 0; segment < segment_count; ++segment ) {
        const float segment_end = ends[segment];
        const float middle = ( segment_start + segment_end ) * 0.5f;
        const float middle_x = g_eye.x + ray.x * middle - cell_x;
        const float middle_y = g_eye.y + ray.y * middle - cell_y;
        const bool first_triangle = middle_x >= middle_y;
        const float start_d = difference( segment_start, first_triangle );
        const float end_d = difference( segment_end, first_triangle );
        if( first_cell && segment == 0 && start_d < 0.0f ) {
            last_d_out = start_d;
            return std::make_pair( std::numeric_limits<float>::quiet_NaN(), 0.0f );
        }
        if( !first_cell && segment == 0 && previous_exit_d >= 0.0f && start_d <= 0.0f ) {
            return hit_position( segment_start );
        }
        if( start_d >= 0.0f && end_d <= 0.0f ) {
            const float span = start_d - end_d;
            const float distance = span > 1e-8f ? segment_start +
                                   ( segment_end - segment_start ) * start_d / span :
                                   segment_start;
            return hit_position( distance );
        }
        segment_start = segment_end;
        last_d = end_d;
    }
    last_d_out = last_d;
    return std::nullopt;
}

std::array<float, 4> collect_vehicle_tile_emission( const vehicle &veh,
        const tripoint_rel_ms &world_rel )
{
    const bool odd_turn = calendar::once_every( 2_turns );
    for( const int pi : veh.parts_at_world_tile( world_rel ) ) {
        const vehicle_part &part = veh.part( pi );
        if( !part.enabled || !part.is_available() || !part.is_light() ) {
            continue;
        }
        const vpart_info &info = part.info();
        if( info.has_flag( VPFLAG_CIRCLE_LIGHT ) &&
            ( ( odd_turn && !info.has_flag( VPFLAG_ODDTURN ) &&
                info.has_flag( VPFLAG_EVENTURN ) ) ||
              ( !odd_turn && !info.has_flag( VPFLAG_EVENTURN ) &&
                info.has_flag( VPFLAG_ODDTURN ) ) ) ) {
            continue;
        }
        return emission_from_light( info.bonus, info.light_color );
    }
    return {};
}

struct subtile_skin_ctx {
    cata_tiles *tiles;
    const tripoint_bub_ms &p;
    int dx;
    int dy;
    float wz;
    bool ghost;
    float shade;
    float saturation;
    const std::array<float, 4> &emission;
    int &count;
    std::optional<sprite_info> &shadow_sprite;
};

struct subtile_vpart_tile_3d {
    std::string tile_id;
    std::string variant;
    int subtile = 0;
    int rot_offset = 0;
    bool suppress_parasitic_bg = false;
};

const tile_type *find_direct_vpart_tile_3d( const tileset &ts, const std::string &prefix_id,
        const std::string &variant )
{
    std::string chunk = variant;
    while( !chunk.empty() ) {
        if( const tile_type *tt = ts.find_tile_type( prefix_id + "_" + chunk ) ) {
            return tt;
        }
        const size_t underscore = chunk.rfind( '_' );
        if( underscore == std::string::npos ) {
            break;
        }
        chunk.erase( underscore );
    }
    return ts.find_tile_type( prefix_id );
}

std::optional<std::string> find_direct_vpart_subtile_3d( const tileset &ts,
        const std::string &prefix_id, const std::string &variant, const std::string &subtile_name )
{
    const auto matches = [&ts, &subtile_name]( const std::string & id ) {
        const tile_type *tt = ts.find_tile_type( id );
        return tt != nullptr &&
               std::find( tt->available_subtiles.begin(), tt->available_subtiles.end(),
                          subtile_name ) != tt->available_subtiles.end();
    };
    std::string chunk = variant;
    while( !chunk.empty() ) {
        std::string id = prefix_id + "_" + chunk;
        if( matches( id ) ) {
            return id;
        }
        const size_t underscore = chunk.rfind( '_' );
        if( underscore == std::string::npos ) {
            break;
        }
        chunk.erase( underscore );
    }
    return matches( prefix_id ) ? std::optional<std::string>( prefix_id ) : std::nullopt;
}

std::pair<int, int> map_roof_neighbor_mask_to_subtile_3d( const std::uint8_t mask )
{
    static constexpr std::array<std::pair<int, int>, 16> table = {{
            { 5, 0 }, { 4, 2 }, { 4, 3 }, { 1, 3 },
            { 4, 0 }, { 2, 0 }, { 1, 0 }, { 3, 3 },
            { 4, 1 }, { 1, 2 }, { 2, 1 }, { 3, 2 },
            { 1, 1 }, { 3, 1 }, { 3, 0 }, { 0, 0 }
        }
    };
    return table[mask & 0x0Fu];
}

std::optional<subtile_vpart_tile_3d> resolve_subtile_vpart_tile_3d(
    cata_tiles *tiles, const vehicle_part_sprite &entry )
{
    if( !tiles || !entry.id.is_valid() ) {
        return std::nullopt;
    }
    const std::shared_ptr<const tileset> &ts = tiles->get_tileset_3d();
    if( !ts ) {
        return std::nullopt;
    }
    const vpart_info &info = entry.id.obj();
    if( info.has_flag( VPFLAG_SHELL ) &&
        !find_direct_vpart_tile_3d( *ts, "vp_subtile_" + entry.id.str(), entry.variant ) &&
        !find_direct_vpart_tile_3d( *ts, "vp_" + entry.id.str(), entry.variant ) ) {
        return std::nullopt;
    }
    subtile_vpart_tile_3d res{ "vp_" + entry.id.str(), entry.variant, entry.subtile, 0, false };
    std::set<vpart_id> seen;
    for( vpart_id id = entry.id; id.is_valid(); id = vpart_id( id->looks_like ) ) {
        if( find_direct_vpart_tile_3d( *ts, "vp_subtile_" + id.str(), entry.variant ) ) {
            res.tile_id = "vp_subtile_" + id.str();
            break;
        }
        if( find_direct_vpart_tile_3d( *ts, "vp_" + id.str(), entry.variant ) ) {
            res.tile_id = "vp_" + id.str();
            break;
        }
        if( !seen.insert( id ).second ) {
            break;
        }
    }
    if( entry.subtile == open_ || entry.subtile == broken ) {
        const std::string state = entry.subtile == open_ ? "open" : "broken";
        std::optional<std::string> resolved;
        seen.clear();
        for( vpart_id id = entry.id; id.is_valid(); id = vpart_id( id->looks_like ) ) {
            resolved = find_direct_vpart_subtile_3d(
                           *ts, "vp_subtile_" + id.str(), entry.variant, state );
            if( !resolved ) {
                resolved = find_direct_vpart_subtile_3d(
                               *ts, "vp_" + id.str(), entry.variant, state );
            }
            if( resolved || !seen.insert( id ).second ) {
                break;
            }
        }
        if( resolved ) {
            res.tile_id = *resolved;
            res.variant.clear();
        } else if( entry.subtile == open_ ) {
            return std::nullopt;
        }
    } else if( entry.is_roof && entry.subtile == 0 ) {
        const tile_type *tt = find_direct_vpart_tile_3d( *ts, res.tile_id, res.variant );
        if( tt != nullptr && tt->multitile ) {
            const auto [sub_idx, rot_turns] =
                map_roof_neighbor_mask_to_subtile_3d( entry.roof_neighbor_mask );
            const auto &sub_keys = tile_lookup_frame::subtile_keys;
            if( sub_idx >= 0 && sub_idx < static_cast<int>( sub_keys.size() ) &&
                std::find( tt->available_subtiles.begin(), tt->available_subtiles.end(),
                           sub_keys[sub_idx] ) != tt->available_subtiles.end() ) {
                res.subtile = sub_idx;
                res.rot_offset = rot_turns;
            }
        }
    }
    if( const tile_type *direct_tt = find_direct_vpart_tile_3d( *ts, res.tile_id, res.variant ) ) {
        res.suppress_parasitic_bg = direct_tt->suppress_parasitic_bg;
    }
    return res;
}

int compute_subtile_z_order_3d( const vehicle_part_sprite &entry )
{
    if( entry.render_layer_z != 0 ) {
        return entry.render_layer_z;
    }
    if( entry.id.is_valid() ) {
        namespace rp = ccb::domains::vehicles::render_plan;
        const vpart_info &info = entry.id.obj();
        const rp::render_layer layer = rp::classify_part_layer( info );
        return static_cast<int>( layer ) * 10 + rp::compute_part_sub_priority( info, layer );
    }
    return entry.z_order * 10;
}

float compute_subtile_height_3d( const vehicle_part_sprite &entry )
{
    namespace rp = ccb::domains::vehicles::render_plan;
    if( !entry.id.is_valid() ) {
        return VEH_DECAL_Z;
    }
    const vpart_info &info = entry.id.obj();
    const rp::render_layer layer = rp::classify_part_layer( info );
    const int sub_prio = rp::compute_part_sub_priority( info, layer );
    return rp::physical_height_3d_for_layer( layer ) + static_cast<float>( sub_prio ) * 0.002f;
}

void push_subtile_part_layer( const subtile_skin_ctx &ctx, const vehicle_part_sprite &entry,
                              const sprite_lookup_3d &vl, const sprite_info &base,
                              const bool foreground, const int rot_offset, const float height_z,
                              const int base_z_order )
{
    if( ctx.count >= MAX_DRAW_INSTANCES ) {
        return;
    }
    sprite_info spr = base;
    if( entry.tint ) {
        const int sprite_index = foreground ? vl.fg_sprite : vl.bg_sprite;
        std::shared_ptr<SDL_Texture> owner;
        if( const auto painted_data = ctx.tiles->resolve_tinted_sprite_3d(
                                          sprite_index, *entry.tint, owner ) ) {
            sprite_info painted;
            if( fill_sprite_info( *painted_data, painted ) ) {
                retain_frame_texture( owner );
                painted.offset = spr.offset;
                spr = painted;
            }
        }
    }
    const int frames = foreground ? vl.fg_count : vl.bg_count;
    const int frame = std::max( 0, foreground ? vl.fg_index : vl.bg_index );
    float scale_x = entry.scale_x;
    float scale_y = entry.scale_y;
    if( !vl.subtile_scale ) {
        scale_x = 1.0f;
        scale_y = 1.0f;
    } else if( frames >= 2 && ( frame % 2 ) == 1 ) {
        std::swap( scale_x, scale_y );
    }
    double angle_deg = entry.exact_angle_deg + static_cast<double>( rot_offset ) * 90.0;
    if( frames > 1 ) {
        const double snapped = frames == 2 ? ( ( frame % 2 ) == 1 ? 90.0 : 0.0 )
                               : static_cast<double>( frame ) * 90.0;
        double residual = std::fmod( angle_deg - snapped + 540.0, 360.0 ) - 180.0;
        if( frames == 2 && std::abs( residual ) > 90.0 ) {
            residual = residual > 0.0 ? residual - 180.0 : residual + 180.0;
        }
        angle_deg = residual;
    }
    const float raw_w = spr.px_w / 32.0f;
    const float raw_h = spr.px_h / 32.0f;
    if( raw_w <= 0.0f || raw_h <= 0.0f ) {
        return;
    }
    const float quad_w = raw_w * scale_x;
    const float quad_h = raw_h * scale_y;
    const float anchor_x = static_cast<float>( ctx.dx ) + 0.5f + entry.offset_x;
    const float anchor_y = static_cast<float>( ctx.dy ) + 0.5f + entry.offset_y;
    const float vx = ( vl.offset.x / 32.0f + raw_w * 0.5f - 0.5f ) * scale_x;
    const float vy = ( vl.offset.y / 32.0f + raw_h * 0.5f - 0.5f ) * scale_y;
    constexpr double deg_to_rad = 0.017453292519943295;
    const double rad = angle_deg * deg_to_rad;
    const float cs = static_cast<float>( std::cos( rad ) );
    const float sn = static_cast<float>( std::sin( rad ) );
    const float cx = anchor_x + vx * cs - vy * sn;
    const float cy = anchor_y + vx * sn + vy * cs;
    const float z_pos = ctx.wz + height_z + ( foreground ? 0.002f : 0.0f );
    subtile_skin_instance skin;
    skin.decal.atlas = spr.atlas;
    push_instance( skin.decal.f, cx - quad_w * 0.5f, cy - quad_h * 0.5f,
                   z_pos, quad_w, quad_h, 1.0f, spr,
                   ctx.shade, ctx.shade, ctx.shade, false, 0, false, -1.0f, ctx.ghost,
                   ctx.saturation, false, false, false, 0, ctx.emission, false, false,
                   static_cast<float>( rad ) );
    skin.z_order = vl.vehicle_z_order.value_or( base_z_order );
    skin.sort_y = static_cast<float>( ctx.p.y() ) + entry.offset_y;
    skin.roof = entry.is_roof;
    skin.background = !foreground;
    g_subtile_skins.push_back( skin );
    ++ctx.count;
    if( foreground && !ctx.shadow_sprite ) {
        ctx.shadow_sprite = spr;
    }
}

void push_subtile_tile_decal( const subtile_skin_ctx &ctx, const vehicle_part_sprite &entry,
                              const sprite_info &spr, const float z, const float sx,
                              const float sy, const point &sheet_offset, const int rot4,
                              const int z_order )
{
    if( ctx.count >= MAX_DRAW_INSTANCES ) {
        return;
    }
    subtile_skin_instance skin;
    skin.decal.atlas = spr.atlas;
    push_instance( skin.decal.f, static_cast<float>( ctx.dx ) + sheet_offset.x / 32.0f,
                   static_cast<float>( ctx.dy ) + sheet_offset.y / 32.0f, z, sx, sy, 1.0f, spr,
                   ctx.shade, ctx.shade, ctx.shade, false, rot4, false, -1.0f, ctx.ghost,
                   ctx.saturation, false, false, false, 0, ctx.emission );
    skin.z_order = z_order;
    skin.sort_y = static_cast<float>( ctx.p.y() ) + entry.offset_y;
    skin.roof = entry.is_roof;
    skin.background = false;
    g_subtile_skins.push_back( skin );
    ++ctx.count;
}

bool camera_rotate_step( const int step_dir, int &dx, int &dy )
{
    if( !g_available || !get_option<bool>( "RENDER3D_EXPERIMENTAL" ) ) {
        return false;
    }
    if( ( dx == 0 && dy == 0 ) || dx < -1 || dx > 1 || dy < -1 || dy > 1 ) {
        return false;
    }
    static constexpr std::array<point, 8> ring = {
        point::east, point::south_east, point::south, point::south_west,
        point::west, point::north_west, point::north, point::north_east,
    };
    int idx = -1;
    for( int i = 0; i < 8; ++i ) {
        if( ring[i].x == dx && ring[i].y == dy ) {
            idx = i;
            break;
        }
    }
    if( idx < 0 ) {
        return false;
    }
    const int steps = static_cast<int>( std::lround( ( g_yaw + 1.57079633f ) / 0.78539816f ) );
    const int rotated = ( ( idx + step_dir * steps ) % 8 + 8 ) % 8;
    dx = ring[rotated].x;
    dy = ring[rotated].y;
    return true;
}

} // namespace

std::optional<std::pair<float, float>> raycast_map_pos( const point &logical_pixel )
{
    if( !g_cam_valid || g_dest.w <= 0.0f || g_dest.h <= 0.0f ) {
        return std::nullopt;
    }
    const float nx = ( ( logical_pixel.x - g_dest.x ) / g_dest.w ) * 2.0f - 1.0f;
    const float ny = 1.0f - ( ( logical_pixel.y - g_dest.y ) / g_dest.h ) * 2.0f;
    const float tan_half = std::tan( g_fov_y * 0.5f );
    const vec3 ray{
        g_basis_r.x *nx *tan_half *g_aspect + g_basis_u.x *ny *tan_half + g_basis_f.x,
        g_basis_r.y *nx *tan_half *g_aspect + g_basis_u.y *ny *tan_half + g_basis_f.y,
        g_basis_r.z *nx *tan_half *g_aspect + g_basis_u.z *ny *tan_half + g_basis_f.z
    };
    if( ray.z >= -1e-5f ) {
        return std::nullopt;
    }
    const float t = -g_eye.z / ray.z;
    if( !terrain_height_enabled() || g_center.z() != 0 ) {
        return std::make_pair( g_eye.x + ray.x * t, g_eye.y + ray.y * t );
    }
    const float far_t = std::max( 64.0f, t + 64.0f + 2.0f *
                                  std::max( std::abs( g_terrain_height.min_z ), std::abs( g_terrain_height.max_z ) ) );
    const float grid_eye_x = g_eye.x - TERRAIN_HEIGHT_ORIGIN;
    const float grid_eye_y = g_eye.y - TERRAIN_HEIGHT_ORIGIN;
    // NOLINTNEXTLINE(cata-combine-locals-into-point)
    int tx = static_cast<int>( std::floor( grid_eye_x ) );
    int ty = static_cast<int>( std::floor( grid_eye_y ) );
    if( ray.x < 0.0f && grid_eye_x == std::floor( grid_eye_x ) ) {
        --tx;
    }
    if( ray.y < 0.0f && grid_eye_y == std::floor( grid_eye_y ) ) {
        --ty;
    }
    float enter = 0.0f;
    float previous_exit_d = 0.0f;
    bool first_cell = true;
    const float infinity = std::numeric_limits<float>::infinity();
    while( enter < far_t && tx >= 0 && ty >= 0 && tx + 1 < TERRAIN_HEIGHT_SIZE &&
           ty + 1 < TERRAIN_HEIGHT_SIZE ) {
        const float cell_x = static_cast<float>( tx + TERRAIN_HEIGHT_ORIGIN );
        const float cell_y = static_cast<float>( ty + TERRAIN_HEIGHT_ORIGIN );
        const float leave_x = ray.x > 0.0f ? ( cell_x + 1.0f - g_eye.x ) / ray.x
                              : ( ray.x < 0.0f ? ( cell_x - g_eye.x ) / ray.x : infinity );
        const float leave_y = ray.y > 0.0f ? ( cell_y + 1.0f - g_eye.y ) / ray.y
                              : ( ray.y < 0.0f ? ( cell_y - g_eye.y ) / ray.y : infinity );
        const float leave = std::min( { far_t, leave_x, leave_y } );
        float last_d = 0.0f;
        if( const auto hit = raycast_heightfield_cell( ray, tx, ty, enter, leave, first_cell,
                             previous_exit_d, last_d ) ) {
            if( std::isnan( hit->first ) ) {
                return std::nullopt;
            }
            return hit;
        }
        if( leave >= far_t ) {
            break;
        }
        previous_exit_d = last_d;
        if( leave_x < leave_y ) {
            tx += ray.x > 0.0f ? 1 : -1;
        } else if( leave_y < leave_x ) {
            ty += ray.y > 0.0f ? 1 : -1;
        } else {
            tx += ray.x > 0.0f ? 1 : -1;
            ty += ray.y > 0.0f ? 1 : -1;
        }
        enter = leave;
        first_cell = false;
    }
    return std::nullopt;
}

// unproject a logical pixel through the cached camera onto the view level's
// ground plane (z = 0 in scene space)
std::optional<tripoint_bub_ms> tile_at_pixel( const point &logical_pixel )
{
    const std::optional<std::pair<float, float>> hit = raycast_map_pos( logical_pixel );
    if( !hit ) {
        return std::nullopt;
    }
    return g_center + tripoint( static_cast<int>( std::floor( hit->first ) ),
                                static_cast<int>( std::floor( hit->second ) ), 0 );
}

std::optional<std::pair<tripoint_bub_ms, point>> subtile_at_pixel( const point &logical_pixel )
{
    const std::optional<std::pair<float, float>> hit = raycast_map_pos( logical_pixel );
    if( !hit ) {
        return std::nullopt;
    }
    const float wx = hit->first;
    const float wy = hit->second;
    const float tx = std::floor( wx );
    const float ty = std::floor( wy );
    const tripoint_bub_ms tile = g_center + tripoint( static_cast<int>( tx ),
                                 static_cast<int>( ty ), 0 );
    const point subtile( std::clamp( static_cast<int>( std::floor( ( wx - tx ) * 8.0f ) ), 0, 7 ),
                         std::clamp( static_cast<int>( std::floor( ( wy - ty ) * 8.0f ) ), 0, 7 ) );
    return std::make_pair( tile, subtile );
}

// 2D's nv_color_active: night vision devices worn and the green overlay not


std::optional<sprite_info> gather_subtile_vehicle_skin(
    cata_tiles *tiles, const vehicle &veh, const optional_vpart_position &ovp,
    const tripoint_bub_ms &p, const int dx, const int dy, const float wz, const bool ghost,
    const float shade, const float saturation, int &count )
{
    const tripoint_rel_ms &world_rel = veh.part( ovp->part_index() ).precalc[0];
    const std::vector<vehicle_part_sprite> parts =
        veh.get_subtile_sprites( world_rel, !veh.is_passenger( get_player_character() ) );
    if( parts.empty() ) {
        return std::nullopt;
    }
    const std::array<float, 4> emission = collect_vehicle_tile_emission( veh, world_rel );
    std::optional<sprite_info> shadow_sprite;
    const subtile_skin_ctx ctx{
        tiles, p, dx, dy, wz, ghost, shade, saturation, emission, count, shadow_sprite
    };
    for( const vehicle_part_sprite &entry : parts ) {
        const std::optional<subtile_vpart_tile_3d> resolved =
            resolve_subtile_vpart_tile_3d( tiles, entry );
        if( !resolved ) {
            continue;
        }
        const int effective_rot = ( ( entry.rotation + resolved->rot_offset ) % 4 + 4 ) % 4;
        const int base_z_order = compute_subtile_z_order_3d( entry );
        const float layer_height_z = compute_subtile_height_3d( entry );
        sprite_lookup_3d vl;
        lookup_sprite_layers_3d( tiles, resolved->tile_id, TILE_CATEGORY::VEHICLE_PART, p,
                                 resolved->subtile, effective_rot, false, vl, resolved->variant );
        if( vl.bg_tex && !resolved->suppress_parasitic_bg ) {
            push_subtile_part_layer( ctx, entry, vl, vl.bg, false, resolved->rot_offset,
                                     layer_height_z, base_z_order );
        }
        if( vl.fg_tex ) {
            push_subtile_part_layer( ctx, entry, vl, vl.fg, true, resolved->rot_offset,
                                     layer_height_z, base_z_order );
        }
        if( !shadow_sprite && ( vl.fg_tex || ( vl.bg_tex && !resolved->suppress_parasitic_bg ) ) ) {
            shadow_sprite = vl.fg_tex ? vl.fg : vl.bg;
        }
        const int overlay_z = vl.vehicle_z_order.value_or( base_z_order );
        if( entry.has_cargo && count < MAX_DRAW_INSTANCES ) {
            sprite_info hspr;
            if( lookup_sprite( tiles, "highlight_item", TILE_CATEGORY::NONE, p, hspr ) ) {
                push_subtile_tile_decal( ctx, entry, hspr, wz + layer_height_z + 0.01f, 1.0f, 1.0f,
                                         point::zero, 0, overlay_z );
            }
        }
        if( !entry.carried_furn.empty() && count < MAX_DRAW_INSTANCES ) {
            sprite_lookup_3d fl;
            lookup_sprite_layers_3d( tiles, entry.carried_furn, TILE_CATEGORY::FURNITURE, p, 0, 0,
                                     false, fl );
            if( fl.fg_tex ) {
                push_subtile_tile_decal( ctx, entry, fl.fg, wz + layer_height_z + 0.01f,
                                         fl.fg.px_w / 32.0f, fl.fg.px_h / 32.0f, fl.offset,
                                         fl.fg_rot4, overlay_z );
            }
        }
    }
    return shadow_sprite;
}

void note_mouse_look_impl( const float dx, const float dy )
{
    constexpr float sens = 0.005f;
    g_yaw += dx * sens;
    g_pitch = std::clamp( g_pitch - dy * sens, -1.55f, -0.35f );
}

void note_mouse_wheel_impl( const float ticks )
{
    g_cam_dist = std::clamp( g_cam_dist * std::pow( 0.9f, ticks ), 6.0f, 120.0f );
}

void toggle_same_level_only_impl()
{
    g_same_level_only = !g_same_level_only;
}

void toggle_cursor_dither_impl()
{
    g_cursor_dither_enabled = !g_cursor_dither_enabled;
}

void note_mouse_position_impl( const point &logical_pixel )
{
    g_last_mouse = logical_pixel;
}

bool mouse_captured_impl()
{
    return g_mouse_captured;
}

std::optional<tripoint_bub_ms> screen_to_tile_impl( const point &logical_pixel )
{
    g_last_mouse = logical_pixel;
    return tile_at_pixel( logical_pixel );
}

std::optional<std::pair<tripoint_bub_ms, point>> screen_to_subtile_impl(
            const point &logical_pixel )
{
    g_last_mouse = logical_pixel;
    return subtile_at_pixel( logical_pixel );
}

void push_cursor_impl( const tripoint_bub_ms &p, const bool highlight,
                       const std::optional<point> subtile )
{
    if( !g_available || !get_option<bool>( "RENDER3D_EXPERIMENTAL" ) ||
        g_game_cursors.size() >= 1024 ) {
        return;
    }
    g_game_cursors.push_back( { p, highlight, subtile } );
}

bool camera_screen_to_map_delta_impl( int &dx, int &dy )
{
    return camera_rotate_step( 1, dx, dy );
}

bool camera_map_to_screen_delta_impl( int &dx, int &dy )
{
    return camera_rotate_step( -1, dx, dy );
}

void sync_mouse_capture_impl( SDL_Renderer *renderer, const bool want )
{
    if( !renderer ) {
        return;
    }
    SDL_Window *win = SDL_GetRenderWindow( renderer );
    if( !win ) {
        return;
    }
    if( g_mouse_captured != want ) {
        SDL_SetWindowRelativeMouseMode( win, want );
        g_mouse_captured = want;
    }
}

} // namespace render3d::detail

#endif // TILES
