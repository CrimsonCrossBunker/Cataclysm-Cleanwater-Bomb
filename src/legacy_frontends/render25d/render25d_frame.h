#pragma once
#ifndef CATA_SRC_LEGACY_FRONTENDS_RENDER25D_RENDER25D_FRAME_H
#define CATA_SRC_LEGACY_FRONTENDS_RENDER25D_RENDER25D_FRAME_H

#include <array>
#include <cstdint>
#include <memory>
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
    decal,
    wall_tall,
    wall_half,
    wall_thin,
    slab_low,
    cabinet_3d,
    veh_cabin,
    veh_body,
    veh_roof,
    billboard,
    overlay
};

namespace ter_sem
{
constexpr std::uint8_t WALL = 1u << 0;
constexpr std::uint8_t WINDOW = 1u << 1;
constexpr std::uint8_t DOOR = 1u << 2;
constexpr std::uint8_t TREE = 1u << 3;
constexpr std::uint8_t WATER = 1u << 4;
constexpr std::uint8_t OPAQUE = 1u << 5;
constexpr std::uint8_t ROAD = 1u << 6;
constexpr std::uint8_t DEEP_WATER = 1u << 7;
} // namespace ter_sem

namespace furn_sem
{
constexpr std::uint8_t HAS_FURN = 1u << 0;
constexpr std::uint8_t FLAT_SURF = 1u << 1;
constexpr std::uint8_t MOUNTABLE = 1u << 2;
constexpr std::uint8_t CONTAINER = 1u << 3;
constexpr std::uint8_t OPAQUE = 1u << 4;
} // namespace furn_sem

namespace veh_sem
{
constexpr std::uint8_t HAS_VEH = 1u << 0;
constexpr std::uint8_t ROOF = 1u << 1;
constexpr std::uint8_t OPAQUE = 1u << 2;
constexpr std::uint8_t WINDOW = 1u << 3;
constexpr std::uint8_t BOARDABLE = 1u << 4;
constexpr std::uint8_t WHEEL = 1u << 5;
} // namespace veh_sem

struct cell_semantics_25d {
    std::uint8_t ter_flags = 0;
    std::uint8_t furn_flags = 0;
    std::uint8_t veh_flags = 0;
    std::uint8_t pad = 0;
};

struct camera_3d_state {
    std::array<float, 16> view_proj{};
    std::array<float, 16> sun_view_proj{};
    float cam_center_px_x = 0.0f;
    float cam_center_px_y = 0.0f;
    float grid_offset_x = 0.0f;
    float grid_offset_y = 0.0f;
    float focus_depth = 30.0f;
    float eye_x = 0.0f;
    float eye_y = 20.0f;
    float eye_z = 20.0f;
    float pitch_rad = 0.6981317f;
    float yaw_rad = 0.0f;
    float fov_y_rad = 0.4188790f;
    float aspect = 1.7777778f;
    float dist = 30.0f;
    int vp_w = 1;
    int vp_h = 1;
    int tile_w = 32;
    int tile_h = 32;
    bool hd2d_enabled = true;
    bool terrain_height_active = false;
    int pick_gw = 0;
    int pick_gh = 0;
    float pick_origin_wx = 0.0f;
    float pick_origin_wz = 0.0f;
    std::vector<float> pick_corners; // (pick_gw + 1) * (pick_gh + 1) surface heights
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
    bool is_entity = false;
    bool is_memory = false;
    bool is_low_light = false;
    bool mesh_broken = false;
    std::uint16_t mesh_id = 0;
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

struct lod_world_atlas {
    std::uint64_t serial = 0;
    int omt_origin_x = 0;
    int omt_origin_y = 0;
    int omt_w = 0;
    int omt_h = 0;
    int elev_origin_x = 0;
    int elev_origin_y = 0;
    int elev_w = 0;
    int elev_h = 0;
    int elev_step = 12;
    bool elev_active = false;
    std::vector<std::uint8_t> biome; // omt_w * omt_h: 0=field,1=ocean,2=lake,3=river,4=forest,5=swamp,6=road,7=house,8=concrete,9=commercial,10=tall_urban
    std::vector<float> elev_m;       // elev_w * elev_h (raw DEM elevation metres, 0 on ocean)
    int far_water_origin_x = 0;      // OMT origin X
    int far_water_origin_y = 0;      // OMT origin Y
    int far_water_w = 0;
    int far_water_h = 0;
    int far_water_stride = 8;        // OMTs per sample (8 OMT = 192m)
    std::vector<std::uint8_t> far_water; // 0=land, 1=ocean, 2=lake, 3=river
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
    int grid_min_x = 0;
    int grid_min_y = 0;
    float grid_origin_px_x = 0.0f;
    float grid_origin_px_y = 0.0f;
    bool terrain_height_active = false;
    bool far_terrain_active = false;
    int abs_origin_x = 0;
    int abs_origin_y = 0;
    int cam_abs_x = 0;
    int cam_abs_y = 0;
    bool near_bounds_valid = false;
    int near_min_abs_x = 0;
    int near_max_abs_x = 0;
    int near_min_abs_y = 0;
    int near_max_abs_y = 0;
    double terrain_ref_m = 0.0;
    std::vector<float> terrain_corners;      // (grid_w + 1) * (grid_h + 1) raw display Y
    std::vector<float> terrain_flat_y;       // grid_w * grid_h (NaN if natural slope)
    std::vector<std::uint8_t> terrain_mode;  // 0=natural, 1=flat/cliff, 2=road/rail
    std::vector<float> water_depth;          // grid_w * grid_h (0 dry, 0.24 shallow, 0.62 deep)
    std::shared_ptr<const lod_world_atlas> lod_atlas;
    std::vector<std::uint8_t> grid_rgba;
    std::vector<cell_semantics_25d> cell_meta;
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
        cell_meta.clear();
        terrain_corners.clear();
        terrain_flat_y.clear();
        terrain_mode.clear();
        water_depth.clear();
        lod_atlas.reset();
        terrain_height_active = false;
        far_terrain_active = false;
        abs_origin_x = 0;
        abs_origin_y = 0;
        cam_abs_x = 0;
        cam_abs_y = 0;
        near_bounds_valid = false;
        near_min_abs_x = 0;
        near_max_abs_x = 0;
        near_min_abs_y = 0;
        near_max_abs_y = 0;
        terrain_ref_m = 0.0;
        grid_w = 0;
        grid_h = 0;
        grid_min_x = 0;
        grid_min_y = 0;
        capture_valid = true;
    }
};

// Packed 3D quad instance matching data/shaders/r25d_sprite.vert locations 1..7.
struct gpu_quad_3d {
    float origin_w[4];     // xyz = 3D corner at a_corner=(0,0), w = roughness
    float right_w[4];      // xyz = +u edge vector, w = edge_tint_mode (0=sprite, 1=solid, 2=glass)
    float down_w[4];       // xyz = +v edge vector, w = bilinear y twist (h11 - h10 - h01 + h00)
    float normal_flag[4];  // xyz = unit 3D face normal, w = material_flag
    float uv_rect[4];      // u0, v0, u1, v1
    float color_mod[4];    // rgba
    float emissive[4];     // rgb + strength
};

static_assert( sizeof( gpu_quad_3d ) == 112,
               "gpu_quad_3d must stay tightly packed at 112 bytes" );

} // namespace render25d

#endif // CATA_SRC_LEGACY_FRONTENDS_RENDER25D_RENDER25D_FRAME_H
