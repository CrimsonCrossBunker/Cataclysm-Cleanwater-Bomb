#pragma once
#ifndef CATA_SRC_LEGACY_FRONTENDS_RENDER3D_RENDER3D_SUBTILE_PICKING_H
#define CATA_SRC_LEGACY_FRONTENDS_RENDER3D_RENDER3D_SUBTILE_PICKING_H

#if defined(TILES)

#include <optional>
#include <utility>

#include "domains/map/coords_fwd.h"
#include "legacy_frontends/render3d/render3d_internal.h"

class Character;
using avatar = Character;
class map;
struct rl_vec2d;

namespace render3d::detail
{

mat4 mat4_mul( const mat4 &a, const mat4 &b );
mat4 mat4_perspective( float fov_y, float aspect, float zn, float zf );
vec3 vec3_sub( const vec3 &a, const vec3 &b );
vec3 vec3_cross( const vec3 &a, const vec3 &b );
vec3 vec3_normalize( const vec3 &v );
float vec3_dot( const vec3 &a, const vec3 &b );
mat4 mat4_lookat( const vec3 &eye, const vec3 &target, const vec3 &up );
view_frustum make_view_frustum( const mat4 &m );

float camera_yaw();
bool camera_mouse_captured();
void clear_mouse_captured();
void clear_game_cursors();

void build_camera_and_cache( const SDL_FRect &dest, int w, int h,
                             const tripoint_bub_ms &center, vec3 &eye_out, mat4 &mvp_out );
void build_frame_uniforms( const mat4 &mvp, const vec3 &eye, const tripoint_bub_ms &center,
                           const vec3 &sun_dir, bool sun_up, float daylight, float cloudiness,
                           const rl_vec2d &wind_dir, float drift_scale, bool nv_tint,
                           vert_uniforms &uniforms, sky_uniforms &sky_ub, frag_uniforms &frag_ub );

std::optional<std::pair<float, float>> raycast_map_pos( const point &logical_pixel );
std::optional<tripoint_bub_ms> tile_at_pixel( const point &logical_pixel );
std::optional<std::pair<tripoint_bub_ms, point>> subtile_at_pixel( const point &logical_pixel );

void push_cursor_slabs( cata_tiles *tiles, const tripoint_bub_ms &center, map &here,
                        const avatar &you, const tripoint_bub_ms &upos,
                        bucket_collector &collector, int &count );

void note_mouse_look_impl( float dx, float dy );
void note_mouse_wheel_impl( float ticks );
void toggle_same_level_only_impl();
void toggle_cursor_dither_impl();
void note_mouse_position_impl( const point &logical_pixel );
std::optional<tripoint_bub_ms> screen_to_tile_impl( const point &logical_pixel );
std::optional<std::pair<tripoint_bub_ms, point>> screen_to_subtile_impl(
            const point &logical_pixel );
void push_cursor_impl( bool available, const tripoint_bub_ms &p, bool highlight,
                       const std::optional<point> &subtile );
bool camera_screen_to_map_delta_impl( bool available, int &dx, int &dy );
bool camera_map_to_screen_delta_impl( bool available, int &dx, int &dy );
void sync_mouse_capture_impl( SDL_Renderer *renderer, bool want );

} // namespace render3d::detail

#endif // TILES
#endif // CATA_SRC_LEGACY_FRONTENDS_RENDER3D_RENDER3D_SUBTILE_PICKING_H
