#include "legacy_frontends/render3d/render3d_subtile_picking.h"

#if defined(TILES)

#include <algorithm>
#include <array>
#include <cmath>
#include <vector>

#include "avatar.h"
#include "domains/character/player_session_state.h"
#include "domains/map/map.h"
#include "domains/map/point.h"
#include "domains/systems/cached_options.h"
#include "domains/systems/coordinates.h"
#include "domains/vehicles/vehicle.h"
#include "domains/vehicles/vpart_position.h"
#include "game.h"
#include "legacy_frontends/legacy_world_globals.h"
#include "legacy_frontends/sdl/smooth_lighting.h"

namespace render3d::detail
{

vec3 g_basis_f{ 0.0f, 0.0f, 1.0f };
bool g_same_level_only = false;

namespace
{

// top-down orbit camera state (persisted across frames and turns)
float g_yaw = 0.78539816f;   // radians, 0 = +x (east)
float g_pitch = -0.96f;      // radians, negative = looking down
float g_cam_dist = 14.0f;    // orbit distance in meters
bool g_mouse_captured = false;
bool g_cursor_dither_enabled = true;

// cached frame state for screen_to_tile + the hover preselection box
SDL_FRect g_dest = { 0.0f, 0.0f, 0.0f, 0.0f };
vec3 g_eye{ 0.0f, 0.0f, 0.0f };
vec3 g_basis_r{ 1.0f, 0.0f, 0.0f };
vec3 g_basis_u{ 0.0f, 1.0f, 0.0f };
float g_fov_y = 40.0f * 3.14159265f / 180.0f;
float g_aspect = 1.0f;
tripoint_bub_ms g_center;
bool g_cam_valid = false;
point g_last_mouse = point::north_west;

// game-driven cursors forwarded from cata_tiles (targeting, construction...);
// cleared after each frame's gather
struct game_cursor_entry {
    tripoint_bub_ms pos;
    bool highlight = false;
    std::optional<point> subtile;
};
std::vector<game_cursor_entry> g_game_cursors;

// The eight single-step compass directions, clockwise from north (map space:
// +x east, +y south). Movement keys name directions in the screen frame, with
// FORTH = up = index 0, FORTH_RIGHT = 1, ..., FORTH_LEFT = 7.
constexpr point_rel_ms compass8[8] = {
    { 0, -1 }, { 1, -1 }, { 1, 0 }, { 1, 1 }, { 0, 1 }, { -1, 1 }, { -1, 0 }, { -1, -1 }
};

int compass_index( const point_rel_ms &d )
{
    for( int i = 0; i < 8; ++i ) {
        if( d == compass8[i] ) {
            return i;
        }
    }
    return -1;
}

// Compass octant of the camera's ground-plane forward direction, i.e. the map
// direction the top of the screen points at. f = (cos yaw, sin yaw) is the
// horizontal part of the view direction (eye -> target); bearing is measured
// clockwise from north, as the compass table is.
int camera_forward_octant()
{
    const float bearing = std::atan2( std::cos( g_yaw ), -std::sin( g_yaw ) );
    int k = static_cast<int>( std::lround( bearing / ( 3.14159265f / 4.0f ) ) ) % 8;
    return k < 0 ? k + 8 : k;
}

// rotate a single compass step by `steps` octants (clockwise on the compass)
bool camera_rotate_step( const bool available, int &dx, int &dy, const int steps )
{
    if( !available || !get_option<bool>( "RENDER3D_EXPERIMENTAL" ) ) {
        return false;
    }
    const int idx = compass_index( point_rel_ms( dx, dy ) );
    if( idx < 0 ) {
        return false;
    }
    const point_rel_ms &w = compass8[( idx + steps + 16 ) % 8];
    dx = w.x();
    dy = w.y();
    return true;
}

void push_cursor_slab( cata_tiles *tiles, const tripoint_bub_ms &center,
                       bucket_collector &collector, int &count,
                       const tripoint_bub_ms &tp, const char *sprite,
                       const std::optional<point> &subtile )
{
    if( count >= MAX_DRAW_INSTANCES || tp.z() != center.z() ) {
        return;
    }
    const tripoint_rel_ms rel = tp - center;
    sprite_info cspr;
    const bool ctex = lookup_sprite( tiles, sprite, TILE_CATEGORY::NONE, tp, cspr );
    std::vector<float> &v = collector.for_mode( MODE_BOX, ctex ? cspr.atlas : nullptr );
    const float ox = subtile
                     ? static_cast<float>( rel.x() ) + static_cast<float>( subtile->x ) / 8.0f
                     : static_cast<float>( rel.x() );
    const float oy = subtile
                     ? static_cast<float>( rel.y() ) + static_cast<float>( subtile->y ) / 8.0f
                     : static_cast<float>( rel.y() );
    const float sz = subtile ? 0.125f : 1.0f;
    push_instance( v, ox, oy, 0.002f, sz, sz, 0.05f, cspr, 1.0f, 1.0f, 1.0f );
    ++count;
}

bool has_game_cursor( const tripoint_bub_ms &tp )
{
    for( const game_cursor_entry &c : g_game_cursors ) {
        if( c.pos == tp ) {
            return true;
        }
    }
    return false;
}

} // namespace

mat4 mat4_mul( const mat4 &a, const mat4 &b )
{
    mat4 r{};
    for( int col = 0; col < 4; ++col ) {
        for( int row = 0; row < 4; ++row ) {
            float s = 0.0f;
            for( int k = 0; k < 4; ++k ) {
                s += a.c[k * 4 + row] * b.c[col * 4 + k];
            }
            r.c[col * 4 + row] = s;
        }
    }
    return r;
}

// D3D/Vulkan-style depth [0,1]; SDL GPU compositing already maps NDC +Y up
// to the texture's top-left origin, so do NOT negate the Y scale here.
mat4 mat4_perspective( const float fov_y, const float aspect, const float zn, const float zf )
{
    const float f = 1.0f / std::tan( fov_y * 0.5f );
    mat4 r{};
    r.c[0] = f / aspect;
    r.c[5] = f;
    r.c[10] = zf / ( zn - zf );
    r.c[11] = -1.0f;
    r.c[14] = zn * zf / ( zn - zf );
    return r;
}

vec3 vec3_sub( const vec3 &a, const vec3 &b )
{
    return { a.x - b.x, a.y - b.y, a.z - b.z };
}

vec3 vec3_cross( const vec3 &a, const vec3 &b )
{
    return { a.y *b.z - a.z * b.y, a.z *b.x - a.x * b.z, a.x *b.y - a.y * b.x };
}

vec3 vec3_normalize( const vec3 &v )
{
    const float len = std::sqrt( v.x * v.x + v.y * v.y + v.z * v.z );
    return len > 0.0f ? vec3{ v.x / len, v.y / len, v.z / len } :
           vec3{ 0, 0, 1 };
}

float vec3_dot( const vec3 &a, const vec3 &b )
{
    return a.x * b.x + a.y * b.y + a.z * b.z;
}

mat4 mat4_lookat( const vec3 &eye, const vec3 &target, const vec3 &up )
{
    const vec3 f = vec3_normalize( vec3_sub( target, eye ) );
    // The map frame (x east, y south, z up) is left-handed relative to
    // physical space, so the physical screen-right is up x forward, not the
    // right-handed f x up, which would render the world mirrored. The camera
    // up vector is f x r in either convention.
    const vec3 r = vec3_normalize( vec3_cross( up, f ) );
    const vec3 u = vec3_normalize( vec3_cross( f, r ) );
    mat4 m{};
    m.c[0] = r.x;
    m.c[1] = u.x;
    m.c[2] = -f.x;
    m.c[4] = r.y;
    m.c[5] = u.y;
    m.c[6] = -f.y;
    m.c[8] = r.z;
    m.c[9] = u.z;
    m.c[10] = -f.z;
    m.c[12] = -vec3_dot( r, eye );
    m.c[13] = -vec3_dot( u, eye );
    m.c[14] = vec3_dot( f, eye );
    m.c[15] = 1.0f;
    return m;
}

view_frustum make_view_frustum( const mat4 &m )
{
    view_frustum out;
    const auto row = [&m]( const int r ) {
        return std::array<float, 4> { m.c[r], m.c[4 + r], m.c[8 + r], m.c[12 + r] };
    };
    const auto add = []( const std::array<float, 4> &a, const std::array<float, 4> &b,
    const float sign ) {
        return std::array<float, 4> { a[0] + sign *b[0], a[1] + sign *b[1],
                                      a[2] + sign *b[2], a[3] + sign *b[3]
                                    };
    };
    const std::array<float, 4> x = row( 0 );
    const std::array<float, 4> y = row( 1 );
    const std::array<float, 4> z = row( 2 );
    const std::array<float, 4> w = row( 3 );
    out.planes = {{
            add( w, x, 1.0f ), add( w, x, -1.0f ),
            add( w, y, 1.0f ), add( w, y, -1.0f ),
            z, add( w, z, -1.0f )
        }
    };
    for( std::array<float, 4> &p : out.planes ) {
        const float len = std::sqrt( p[0] * p[0] + p[1] * p[1] + p[2] * p[2] );
        if( len > 1e-8f ) {
            for( float &v : p ) {
                v /= len;
            }
        }
    }
    return out;
}

float camera_yaw()
{
    return g_yaw;
}

bool camera_mouse_captured()
{
    return g_mouse_captured;
}

void clear_mouse_captured()
{
    g_mouse_captured = false;
}

void clear_game_cursors()
{
    g_game_cursors.clear();
}

void build_camera_and_cache( const SDL_FRect &dest, const int w, const int h,
                             const tripoint_bub_ms &center, vec3 &eye_out, mat4 &mvp_out )
{
    const vec3 target{ 0.5f, 0.5f, 1.0f };
    const vec3 dir{
        std::cos( g_pitch ) *std::cos( g_yaw ),
        std::cos( g_pitch ) *std::sin( g_yaw ),
        std::sin( g_pitch )
    };
    const vec3 eye{ target.x - dir.x * g_cam_dist,
                    target.y - dir.y * g_cam_dist,
                    target.z - dir.z * g_cam_dist };
    const mat4 view = mat4_lookat( eye, target, { 0.0f, 0.0f, 1.0f } );
    // The orbit camera stays at least 6 units away; near=0.5 preserves far-depth
    // precision for ground decals viewed from upper levels.
    const mat4 proj = mat4_perspective( 40.0f * 3.14159265f / 180.0f,
                                        static_cast<float>( w ) / static_cast<float>( h ),
                                        0.5f, std::max( 300.0f,
                                                static_cast<float>( FAR_SUBMAP_RADIUS + 64 ) ) );
    eye_out = eye;
    mvp_out = mat4_mul( proj, view );

    // cache the camera for screen_to_tile + the hover preselection box
    g_dest = dest;
    g_eye = eye;
    // physical screen-right in the left-handed map frame: up x forward
    const vec3 rgt = vec3_normalize( vec3_cross( { 0.0f, 0.0f, 1.0f }, dir ) );
    g_basis_r = rgt;
    g_basis_u = vec3_cross( dir, rgt );
    g_basis_f = dir;
    g_aspect = static_cast<float>( w ) / static_cast<float>( h );
    g_center = center;
    g_cam_valid = true;
}

void build_frame_uniforms( const mat4 &mvp, const vec3 &eye, const tripoint_bub_ms &center,
                           const vec3 &sun_dir, const bool sun_up, const float daylight,
                           const float cloudiness, const rl_vec2d &wind_dir,
                           const float drift_scale, const bool nv_tint,
                           vert_uniforms &uniforms, sky_uniforms &sky_ub, frag_uniforms &frag_ub )
{
    uniforms = vert_uniforms{};
    uniforms.mvp = mvp;
    // physical camera right on the ground plane: cross( up, forward ) with
    // up = +z (the map frame is left-handed, see mat4_lookat)
    uniforms.cam_right = { -std::sin( g_yaw ), std::cos( g_yaw ), 0.0f, 0.0f };
    uniforms.cam_up = { 0.0f, 0.0f, 1.0f, 0.0f };
    uniforms.sun_dir = { sun_dir.x, sun_dir.y, sun_dir.z, sun_up ? 1.0f : 0.0f };

    sky_ub = sky_uniforms{};
    sky_ub.cam_right = { g_basis_r.x, g_basis_r.y, g_basis_r.z, 0.0f };
    sky_ub.cam_up = { g_basis_u.x, g_basis_u.y, g_basis_u.z, 0.0f };
    sky_ub.cam_forward = { g_basis_f.x, g_basis_f.y, g_basis_f.z, 0.0f };
    sky_ub.sun_dir = { sun_dir.x, sun_dir.y, sun_dir.z, daylight };
    sky_ub.params = { std::tan( g_fov_y * 0.5f ), g_aspect, cloudiness,
                      nv_tint ? 1.0f : 0.0f
                    };
    sky_ub.wind = { wind_dir.x * drift_scale, wind_dir.y * drift_scale, 0.0f, 0.0f };

    // fragment-shader uniforms: the camera->player occlusion mask. walls and
    // roofs on the eye-to-player segment fade out with a soft dithered edge so
    // they never block the player; only box instances (terrain geometry) mask
    frag_ub = frag_uniforms{};
    const tripoint_bub_ms upos = get_avatar().pos_bub();
    const float player_gz = ( upos.z() - center.z() ) * LEVEL_HEIGHT;
    frag_ub.eye_pos = { eye.x, eye.y, eye.z, 0.0f };
    frag_ub.player_pos = { ( upos.x() - center.x() ) + 0.5f,
                           ( upos.y() - center.y() ) + 0.5f,
                           player_gz + 1.0f, 0.0f
                         };
    frag_ub.cam_right = { g_basis_r.x, g_basis_r.y, g_basis_r.z, 0.0f };
    frag_ub.cam_up = { g_basis_u.x, g_basis_u.y, g_basis_u.z, 0.0f };
    frag_ub.mask_params = { 3.2f, 2.2f, player_gz, 1.0f };
    // same memory look 2D's lit shader uses: a named preset, else the custom
    // MEMORY_RGB_* / MEMORY_GAMMA mixer
    const cata_shader::memory_look mem_look = cata_tiles::memory_look_from_options(
                cata_shader::memory_preset_from_option_value(
                    get_option<std::string>( "MEMORY_MAP_MODE" ) ) );
    frag_ub.memory_params = { mem_look.preset ? static_cast<float>( *mem_look.preset ) : 0.0f,
                              mem_look.preset ? 0.0f : 1.0f, 0.0f, 0.0f
                            };
    frag_ub.memory_dark = { mem_look.custom_dark[0], mem_look.custom_dark[1],
                            mem_look.custom_dark[2], mem_look.custom_gamma
                          };
    frag_ub.memory_light = { mem_look.custom_light[0], mem_look.custom_light[1],
                             mem_look.custom_light[2], 0.0f
                           };
    // 2D's reference_night_rgb constants travel to the shader so the two
    // implementations cannot drift apart (nv_tint was resolved with the sky)
    frag_ub.nv_params = { nv_tint ? 1.0f : 0.0f, smooth_lighting::night_floor,
                          smooth_lighting::overexpose_start, 0.0f
                        };
    const float cursor_x = g_dest.w > 0.0f ? ( g_last_mouse.x - g_dest.x ) / g_dest.w : -1.0f;
    const float cursor_y = g_dest.h > 0.0f ? ( g_last_mouse.y - g_dest.y ) / g_dest.h : -1.0f;
    const bool cursor_active = g_cursor_dither_enabled && g_cam_valid && !g_mouse_captured &&
                               cursor_x >= 0.0f && cursor_x <= 1.0f &&
                               cursor_y >= 0.0f && cursor_y <= 1.0f;
    frag_ub.cursor_params = { cursor_x, cursor_y, cursor_active ? 1.0f : 0.0f, 0.0f };
    frag_ub.effect_params = { 0.075f, 0.10f, 1.0f / WALL_HEIGHT, 0.0f };
}

// unproject a logical pixel through the cached camera onto the view level's
// ground plane (z = 0 in scene space)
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
    const float wx = g_eye.x + ray.x * t;
    const float wy = g_eye.y + ray.y * t;
    return std::make_pair( wx, wy );
}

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

void push_cursor_slabs( cata_tiles *tiles, const tripoint_bub_ms &center, map &here,
                        const avatar &you, const tripoint_bub_ms &upos,
                        bucket_collector &collector, int &count )
{
    // Match the native tiles vehicle indicator: the next facing, ten tiles
    // ahead, using the same game option, map-level anchor and cursor sprite.
    if( you.body_state().controlling_vehicle ) {
        const std::optional<tripoint_rel_ms> indicator_offset =
            g->get_veh_dir_indicator_location( true );
        if( indicator_offset ) {
            push_cursor_slab( tiles, center, collector, count,
                              tripoint_bub_ms( upos.xy(), center.z() ) + indicator_offset->xy(),
                              "cursor", std::nullopt );
        }
    }
    // forward movement marker: the tile the "up" key steps to, i.e. screen
    // forward. the tileset's line_target brackets (yellow in UC) mark it as a
    // destination, visibly distinct from the white mouse hover below; its
    // position next to the player shows whether the step is orthogonal or
    // diagonal. while controlling a vehicle the direction keys steer, so the
    // marker would lie.
    std::optional<tripoint_bub_ms> move_marker;
    if( !you.body_state().controlling_vehicle && upos.z() == center.z() ) {
        const point_rel_ms w = compass8[camera_forward_octant()];
        const tripoint_bub_ms tp = upos + tripoint( w.x(), w.y(), 0 );
        if( here.inbounds( tp ) && !has_game_cursor( tp ) ) {
            push_cursor_slab( tiles, center, collector, count, tp, "line_target", std::nullopt );
            move_marker = tp;
        }
    }
    // a game-driven cursor is the authoritative marker (look-around, targeting,
    // the V menu's selected tile); the raw mouse hover would duplicate it, and
    // while a menu pans the view to a distant focus the stale mouse pixel would
    // sweep across the map, so skip hover whenever one is present. the hover is
    // also skipped where the movement marker already sits: two slabs at the same
    // spot would z-fight, and the movement meaning wins there.
    if( !g_mouse_captured && g_game_cursors.empty() ) {
        if( const std::optional<std::pair<tripoint_bub_ms, point>> hov = subtile_at_pixel(
                    g_last_mouse ) ) {
            if( !move_marker || *move_marker != hov->first ) {
                std::optional<point> hov_sub;
                const optional_vpart_position vp = here.veh_at( hov->first );
                if( vp && vp->vehicle().is_subtile() ) {
                    hov_sub = hov->second;
                }
                push_cursor_slab( tiles, center, collector, count, hov->first,
                                  "highlight", hov_sub );
            }
        }
    }
    for( const game_cursor_entry &gc : g_game_cursors ) {
        const char *sprite = gc.highlight ? "highlight" : "cursor";
        if( gc.subtile ) {
            push_cursor_slab( tiles, center, collector, count, gc.pos, sprite, std::nullopt );
        }
        push_cursor_slab( tiles, center, collector, count, gc.pos, sprite, gc.subtile );
    }
}

void note_mouse_look_impl( const float dx, const float dy )
{
    // drag right orbits so the scene follows the cursor; the sign matches the
    // now-unmirrored camera basis (east is screen-right when facing north)
    g_yaw -= dx * 0.0032f;
    // looking down only, but nearly horizontal at the top end (~-4.6°..-80°)
    // so the sky pass is visible
    g_pitch = std::clamp( g_pitch - dy * 0.0032f, -1.40f, -0.08f );
}

void note_mouse_wheel_impl( const float ticks )
{
    g_cam_dist = std::clamp( g_cam_dist - ticks * 1.5f, 6.0f, 30.0f );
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

void push_cursor_impl( const bool available, const tripoint_bub_ms &p, const bool highlight,
                       const std::optional<point> &subtile )
{
    // consumed per frame by gather; the cap prevents unbounded growth while
    // the 3D view is not being drawn
    if( !available || !get_option<bool>( "RENDER3D_EXPERIMENTAL" ) ||
        g_game_cursors.size() >= 64 ) {
        return;
    }
    g_game_cursors.push_back( game_cursor_entry{ p, highlight, subtile } );
}

bool camera_screen_to_map_delta_impl( const bool available, int &dx, int &dy )
{
    // screen frame -> map: the screen up direction is the camera forward
    // (octant k), screen right sits two octants clockwise of it (up x forward;
    // facing east, screen right is south), so the movement key's octant a maps
    // to k + a.
    return camera_rotate_step( available, dx, dy, camera_forward_octant() );
}

bool camera_map_to_screen_delta_impl( const bool available, int &dx, int &dy )
{
    // inverse of the above: map octant m -> key octant m - k
    return camera_rotate_step( available, dx, dy, -camera_forward_octant() );
}

void sync_mouse_capture_impl( SDL_Renderer *renderer, const bool want )
{
    if( !renderer || want == g_mouse_captured ) {
        return;
    }
    SDL_Window *win = SDL_GetRenderWindow( renderer );
    if( !win ) {
        return;
    }
    if( SDL_SetWindowRelativeMouseMode( win, want ) ) {
        g_mouse_captured = want;
    }
}

} // namespace render3d::detail

#endif // TILES
