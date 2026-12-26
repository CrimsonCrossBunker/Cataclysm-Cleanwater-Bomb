#pragma once
#ifndef CATA_SRC_LEGACY_FRONTENDS_RENDER25D_RENDER25D_FRAME_H
#define CATA_SRC_LEGACY_FRONTENDS_RENDER25D_RENDER25D_FRAME_H

#include <array>
#include <cstdint>
#include <vector>

struct SDL_GPUTexture;

namespace render25d
{

enum class material_kind : std::uint8_t {
    ground = 0,
    wall,
    water,
    foliage,
    entity,
    emissive_prop,
    roof,
    overlay
};

enum class geom_hint : std::uint8_t {
    flat = 0,
    wall_tall,
    wall_half,
    wall_thin,
    slab_low,
    veh_cabin,
    veh_body,
    billboard,
    overlay
};

struct camera_3d_state {
    std::array<float, 16> view_proj{};
    float cam_center_px_x = 0.0f;
    float cam_center_px_y = 0.0f;
    float grid_offset_x = 0.0f;
    float grid_offset_y = 0.0f;
    float focus_depth = 30.0f;
    float eye_y = 20.0f;
    float eye_z = 20.0f;
    bool hd2d_enabled = true;
};

struct sprite_25d {
    SDL_GPUTexture *atlas_gpu = nullptr;
    int sprite_index = -1;
    std::array<float, 4> dst_rect{ 0.0f, 0.0f, 0.0f, 0.0f };
    std::array<float, 4> uv_rect{ 0.0f, 0.0f, 1.0f, 1.0f };
    std::array<float, 4> color_mod{ 1.0f, 1.0f, 1.0f, 1.0f };
    std::array<float, 4> emissive{ 0.0f, 0.0f, 0.0f, 0.0f };
    float angle_rad = 0.0f;
    float flip_flags = 0.0f;
    float height_25d = 0.0f;
    float material_flag = 0.0f;
    geom_hint geom = geom_hint::flat;
    int z_delta = 0;
    int tile_x = 0;
    int tile_y = 0;
};

struct light_25d {
    float x = 0.0f;
    float y = 0.0f;
    float radius = 1.0f;
    float intensity = 0.0f;
    std::array<float, 3> color{ 1.0f, 1.0f, 1.0f };
    float flicker = 0.0f;
    bool cast_shadows = true;
};

struct tile_cell_25d {
    int x = 0;
    int y = 0;
    int z = 0;
    bool opaque = false;
    bool water = false;
    bool roof = false;
    float height = 0.0f;
};

struct particle_25d {
    float x = 0.0f;
    float y = 0.0f;
    float vx = 0.0f;
    float vy = 0.0f;
    float life = 0.0f;
    float size = 1.0f;
    std::array<float, 4> color{ 1.0f, 1.0f, 1.0f, 1.0f };
};

struct shockwave_25d {
    float x = 0.0f;
    float y = 0.0f;
    float radius = 0.0f;
    float strength = 0.0f;
};

struct rect_25d {
    float x = 0.0f;
    float y = 0.0f;
    float w = 0.0f;
    float h = 0.0f;
    std::array<std::uint8_t, 4> color{ 0, 0, 0, 255 };
};

struct frame_25d {
    int viewport_w = 0;
    int viewport_h = 0;
    int origin_x = 0;
    int origin_y = 0;
    int tile_w = 32;
    int tile_h = 32;
    int view_z = 0;
    float player_px_x = 0.0f;
    float player_px_y = 0.0f;
    float rain_intensity = 0.0f;
    float snow_intensity = 0.0f;
    float sun_multiplier = 1.0f;
    float time_sec = 0.0f;
    float sun_dir_x = 0.45f;
    float sun_dir_y = -0.65f;
    float sun_elevation = 0.65f;
    float daylight = 1.0f;
    std::array<float, 3> sun_color{ 0.45f, 0.43f, 0.38f };
    std::array<float, 3> ambient_color{ 0.65f, 0.68f, 0.74f };
    int grid_w = 0;
    int grid_h = 0;
    float grid_origin_px_x = 0.0f;
    float grid_origin_px_y = 0.0f;
    std::vector<std::uint8_t> grid_rgba;
    std::vector<sprite_25d> sprites;
    std::vector<rect_25d> overlay_rects;
    std::vector<light_25d> lights;
    std::vector<tile_cell_25d> cells;
    std::vector<particle_25d> particles;
    std::vector<shockwave_25d> shockwaves;
    bool capture_valid = true;

    void clear() noexcept {
        sprites.clear();
        overlay_rects.clear();
        lights.clear();
        cells.clear();
        particles.clear();
        shockwaves.clear();
        grid_rgba.clear();
        grid_w = 0;
        grid_h = 0;
        capture_valid = true;
    }
};

// Packed 3D quad instance matching data/shaders/r25d_sprite.vert locations 1..7.
struct gpu_quad_3d {
    float origin_w[4];     // xyz = 3D corner at a_corner=(0,0), w = 0
    float right_w[4];      // xyz = +u edge vector, w = 0
    float down_w[4];       // xyz = +v edge vector, w = 0
    float normal_flag[4];  // xyz = unit 3D face normal, w = material_flag
    float uv_rect[4];      // u0, v0, u1, v1
    float color_mod[4];    // rgba
    float emissive[4];     // rgb + strength
};

static_assert( sizeof( gpu_quad_3d ) == 112,
               "gpu_quad_3d must stay tightly packed at 112 bytes" );

} // namespace render25d

#endif // CATA_SRC_LEGACY_FRONTENDS_RENDER25D_RENDER25D_FRAME_H
