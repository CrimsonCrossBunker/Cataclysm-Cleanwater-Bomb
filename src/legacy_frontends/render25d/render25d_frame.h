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

// Packed vertex instance matching data/shaders/r25d_sprite.vert locations 1..5.
struct gpu_sprite_instance {
    float dst_rect[4];
    float uv_rect[4];
    float color_mod[4];
    float emissive[4];
    float meta[4];
};

static_assert( sizeof( gpu_sprite_instance ) == 80,
               "gpu_sprite_instance must stay tightly packed at 80 bytes" );

} // namespace render25d

#endif // CATA_SRC_LEGACY_FRONTENDS_RENDER25D_RENDER25D_FRAME_H
