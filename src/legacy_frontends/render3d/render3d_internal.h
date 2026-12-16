#pragma once
#ifndef CATA_SRC_LEGACY_FRONTENDS_RENDER3D_RENDER3D_INTERNAL_H
#define CATA_SRC_LEGACY_FRONTENDS_RENDER3D_RENDER3D_INTERNAL_H

#if defined(TILES)

#include <array>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <limits>
#include <list>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <utility>
#include <vector>

#include <SDL3/SDL.h>
#include <SDL3/SDL_gpu.h>

#include "domains/map/map_scale_constants.h"
#include "domains/map/mapdata.h"
#include "domains/map/point.h"
#include "domains/map/submap.h"
#include "domains/systems/calendar.h"
#include "domains/systems/color_grading_mask.h"
#include "domains/systems/coordinates.h"
#include "domains/systems/game_constants.h"
#include "domains/systems/type_id.h"
#include "domains/worldgen/north_america_elevation.h"
#include "legacy_frontends/render3d/render3d_scene_types.h"
#include "legacy_frontends/sdl/cata_shader.h"
#include "legacy_frontends/sdl/cata_tiles.h"
#include "legacy_frontends/sdl/smooth_lighting.h"
#include "legacy_frontends/sdl/tile_category.h"

struct WORLD;

namespace render3d::detail
{

constexpr int REGION_RADIUS = 24;
constexpr int REGION_SIZE = REGION_RADIUS * 2 + 1;
constexpr int VIEW_RADIUS = 60;
constexpr int VIEW_SIZE = VIEW_RADIUS * 2 + 1;

bool distant_terrain_enabled();
bool visual_effect_enabled( const std::string &option );

constexpr int FAR_SUBMAP_RADIUS = 256;
constexpr int INITIAL_FAR_SUBMAP_RADIUS = 128;
constexpr int FAR_MEMORY_RADIUS = 128;
constexpr int FAR_LOD_LEVEL_INSTANCES =
    ( ( FAR_SUBMAP_RADIUS * 2 + 1 ) * ( FAR_SUBMAP_RADIUS * 2 + 1 ) -
      VIEW_SIZE *VIEW_SIZE ) * 2;
constexpr int INITIAL_FAR_LOD_INSTANCES =
    ( ( INITIAL_FAR_SUBMAP_RADIUS * 2 + 1 ) * ( INITIAL_FAR_SUBMAP_RADIUS * 2 + 1 ) -
      VIEW_SIZE *VIEW_SIZE ) * 2;
constexpr int FAR_LOD_MAX_INSTANCES = FAR_LOD_LEVEL_INSTANCES * ( OVERMAP_HEIGHT + 1 );
// cross-level rendering: all z-levels stacked LEVEL_HEIGHT apart
// a tile can yield up to 6 instances (floor + object + furniture + creature + item + item highlight)
constexpr int NEAR_DRAW_INSTANCES = VIEW_SIZE * VIEW_SIZE * 6 +
                                    REGION_SIZE * REGION_SIZE * 6 * ( OVERMAP_DEPTH + OVERMAP_HEIGHT );
constexpr int INITIAL_DRAW_INSTANCES = NEAR_DRAW_INSTANCES + INITIAL_FAR_LOD_INSTANCES;
constexpr int MAX_DRAW_INSTANCES = NEAR_DRAW_INSTANCES + FAR_LOD_MAX_INSTANCES;
// Full submaps include entities and items. Distant rendering retains only the
// terrain ids needed by the structural LOD, with bounded LRU storage.
constexpr size_t FAR_TERRAIN_CACHE_MAX_SUBMAPS = 32768;
// Time one source queue may spend per frame on its cheap entries.
constexpr double FAR_SOURCE_TIME_BUDGET_MS = 2.0;
// Reading a saved quad and generating a real OMT take far longer than a frame,
// so they only run while the view centre stands still for this many
// milliseconds: walking, driving and panning never pay for them. Turning the
// camera, moving the pointer and acting in place do not stop them.
// A sidecar restores a column that was generated before without either.
constexpr Uint64 FAR_SOURCE_PASSIVE_MS = 500;
// After this long in one place the player is reading or away, so generation no
// longer has to leave the main thread free between OMTs.
constexpr Uint64 FAR_SOURCE_FULL_DUTY_MS = 30000;
// Idle time between two heavy items (a column read or a generation): at least
// this long, and this many times the previous item's own duration.
constexpr Uint64 FAR_SOURCE_HEAVY_GAP_MS = 250;
constexpr double FAR_SOURCE_HEAVY_DUTY = 2.0;
// Queue entries looked at per frame while the view centre is moving. Loaded
// submaps and sidecars are taken from them; anything heavier waits.
constexpr size_t FAR_SOURCE_SCAN_PER_FRAME = 64;
// Columns the standing scan of the far disc acts on per frame.
constexpr int FAR_SCAN_COLUMNS_PER_FRAME = 4;

// One height sample per map-square corner, plus a one-square margin for normals
// and boundary queries. Heights are display-unit offsets from the view center.
constexpr int TERRAIN_HEIGHT_MARGIN = 1;
constexpr int TERRAIN_HEIGHT_SIZE = FAR_SUBMAP_RADIUS * 2 + 1 + TERRAIN_HEIGHT_MARGIN * 2;
constexpr int TERRAIN_HEIGHT_ORIGIN = -FAR_SUBMAP_RADIUS - TERRAIN_HEIGHT_MARGIN;
constexpr size_t TERRAIN_HEIGHT_SAMPLE_COUNT = static_cast<size_t>( TERRAIN_HEIGHT_SIZE ) *
        TERRAIN_HEIGHT_SIZE;
constexpr size_t TERRAIN_HEIGHT_BYTES = TERRAIN_HEIGHT_SAMPLE_COUNT * sizeof( float );
constexpr int TERRAIN_GRID_MATERIAL_FLOATS = 20;
constexpr size_t TERRAIN_GRID_MATERIAL_BYTES = TERRAIN_HEIGHT_SAMPLE_COUNT *
        TERRAIN_GRID_MATERIAL_FLOATS * sizeof( float );
// Adjacent display-height differences above this become vertical soil faces.
// 0.75 display units is about 1.15 metres at the current elevation scale.
constexpr float TERRAIN_CLIFF_HEIGHT_DIFF = 0.75f;
constexpr float TERRAIN_CLIFF_EPSILON = 0.001f;
// The water surface stays on the natural terrain height. These offsets lower
// only its bed, leaving room for wave troughs and readable shallow/deep slopes.
constexpr float SHALLOW_WATER_DEPTH = 0.18f;
constexpr float DEEP_WATER_DEPTH = 0.65f;
constexpr int WATER_FLAG = 1 << 14;
constexpr int SHADOW_ONLY_FLAG = 1 << 15;
constexpr float TERRAIN_DISPLAY_FLAT = 1.0f;
constexpr float TERRAIN_DISPLAY_TRANSPORT = 2.0f;


bool terrain_transport_surface( const ter_t &terrain );
float terrain_water_depth( const ter_t &terrain );

struct terrain_height_state {
    bool enabled = false;
    bool valid = false;
    const WORLD *world = nullptr;
    std::string dimension;
    point_abs_ms center = point_abs_ms::zero;
    point_abs_ms origin = point_abs_ms::zero;
    int center_z = 0;
    double reference_m = 0.0;
    float min_z = 0.0f;
    float max_z = 0.0f;
    uint64_t serial = 0;
    std::vector<float> samples;
    // NaN: retain the continuous heightfield. Otherwise: flat display height
    // for a tile touching a neighbour across a cliff-height difference.
    std::vector<float> tile_heights;
    // Scratch: one tile-centre height per sample, reused by the cliff pass.
    std::vector<float> tile_centers;
};

bool terrain_height_enabled();

struct terrain_grid_bucket {
    SDL_Texture *atlas = nullptr;
    std::vector<Uint32> indices;
};

constexpr uint64_t TERRAIN_GRID_HASH_BASIS = 14695981039346656037ULL;
constexpr uint64_t TERRAIN_GRID_HASH_PRIME = 1099511628211ULL;

inline uint64_t terrain_grid_hash_u32( uint64_t hash, const uint32_t value )
{
    for( int byte = 0; byte < 4; ++byte ) {
        hash ^= ( value >> ( byte * 8 ) ) & 0xffu;
        hash *= TERRAIN_GRID_HASH_PRIME;
    }
    return hash;
}

// Records a cell whose material bytes the gather just wrote; defined after the
// frame slots, which it updates.
void terrain_grid_note_cell( Uint32 cell );

struct terrain_grid_gather { // NOLINT(cata-xy)
    std::vector<float> materials;
    // What the slot textures are known to hold. A cell is uploaded again only
    // when it differs from this mirror, so a camera move that keeps the view
    // centre re-uploads the tiles that entered or left the view instead of the
    // whole active rectangle.
    std::vector<float> uploaded;
    std::vector<terrain_grid_bucket> buckets;
    std::vector<Uint32> cells;
    // Atlas each gathered cell was pushed with, parallel to `cells`.
    std::vector<SDL_Texture *> cell_atlases;
    std::vector<Uint32> cliff_indices;
    std::unordered_map<SDL_Texture *, size_t> bucket_index;
    size_t bucket_count = 0;
    int min_x = TERRAIN_HEIGHT_SIZE;
    int min_y = TERRAIN_HEIGHT_SIZE;
    int max_x = -1;
    int max_y = -1;
    uint64_t tiles = 0;
    // Absolute origin the cell indices are relative to.
    point_abs_ms origin = point_abs_ms::zero;
    // Hash of the gathered cell set and its bucket order: the index buffer only
    // needs a new upload when it changes.
    uint64_t hash = TERRAIN_GRID_HASH_BASIS;

    bool empty() const {
        return tiles == 0;
    }
    void clear() {
        hash = TERRAIN_GRID_HASH_BASIS;
        materials.resize( TERRAIN_HEIGHT_SAMPLE_COUNT * TERRAIN_GRID_MATERIAL_FLOATS );
        uploaded.resize( TERRAIN_HEIGHT_SAMPLE_COUNT * TERRAIN_GRID_MATERIAL_FLOATS );
        // Only invalidate metadata written last frame. Most of this large table
        // is sparse, and stale occupancy must not create phantom cliff faces.
        for( const Uint32 cell : cells ) {
            materials[static_cast<size_t>( cell ) * TERRAIN_GRID_MATERIAL_FLOATS + 14] = 0.0f;
            terrain_grid_note_cell( cell );
        }
        cells.clear();
        cell_atlases.clear();
        cliff_indices.clear();
        bucket_index.clear();
        bucket_count = 0;
        for( terrain_grid_bucket &bucket : buckets ) {
            bucket.indices.clear();
        }
        min_x = TERRAIN_HEIGHT_SIZE;
        min_y = TERRAIN_HEIGHT_SIZE;
        max_x = -1;
        max_y = -1;
        tiles = 0;
    }
};

using distant_lru_list = std::list<tripoint_abs_sm>;
struct distant_terrain_snapshot {
    std::vector<ter_id> terrain;
    std::vector<graded_surface> grades;
    ter_id uniform_terrain;
    std::pair<uint64_t, uint64_t> geometry_stamp;
    distant_lru_list::iterator lru_order;
    uint64_t last_used = 0;
    bool open_air = false;
    // Restored from a sidecar file rather than captured from a live submap. A
    // live submap always replaces it, whatever the stamps say. An entry with no
    // terrain at all is a placeholder for a level that has nothing to show.
    bool from_sidecar = false;

    ter_id terrain_at( const point_sm_ms &p ) const {
        return terrain.empty() ? uniform_terrain : terrain[p.y() * SEEX + p.x()];
    }
    const graded_surface *grade_at( const point_sm_ms &p ) const {
        if( grades.empty() ) {
            return nullptr;
        }
        const graded_surface &grade = grades[p.y() * SEEX + p.x()];
        return grade.centimetres == std::numeric_limits<int>::min() ? nullptr : &grade;
    }
};

using far_snapshot_cache = std::unordered_map<tripoint_abs_sm, distant_terrain_snapshot>;


//
//   "CCBFAR01"  omt x (u32)  omt y (u32)  raw size (u32)  zstd payload
//
// payload, for z = -OVERMAP_DEPTH..OVERMAP_HEIGHT and the 2x2 submaps:
//   u8 kind: 0 placeholder, 1 uniform (i32 terrain id), 2 tiles
//   tiles: u16 palette size, i32 ids, 144 palette indices, u16 grade count,
//          then (u8 tile, i32 centimetres, i32 built_at) per graded tile
constexpr std::array<uint8_t, 8> FAR_SIDECAR_MAGIC = { 'C', 'C', 'B', 'F', 'A', 'R', '0', '1' };
constexpr size_t FAR_SIDECAR_HEADER = FAR_SIDECAR_MAGIC.size() + 3 * sizeof( uint32_t );
constexpr int FAR_SIDECAR_LEVELS = OVERMAP_DEPTH + OVERMAP_HEIGHT + 1;
constexpr size_t FAR_SIDECAR_SUBMAPS = static_cast<size_t>( FAR_SIDECAR_LEVELS ) * 4;
constexpr size_t FAR_SIDECAR_TILES = SEEX * SEEY;
// A payload larger than this is a corrupt file, not a column: per submap the
// worst case is a 144-entry palette, 144 indices and 144 graded tiles.
constexpr size_t FAR_SIDECAR_MAX_RAW = FAR_SIDECAR_SUBMAPS * ( 8 + FAR_SIDECAR_TILES * 14 );


constexpr float LEVEL_HEIGHT = 2.6f;
// Display units per metre of elevation, for the heightfield offsets.
constexpr double TERRAIN_HEIGHT_VERTICAL_SCALE = LEVEL_HEIGHT / north_america::floor_height_m;
constexpr int SHADOW_MAP_SIZE = 2048;
constexpr int BLOOM_LEVEL_COUNT = 5;
// Cloud coverage bake: one texel covers 736 / 512 = 1.44 world units of the
// cloud plane, fine enough for the smallest noise octave (3.5 units).
constexpr int CLOUD_BAKE_SIZE = 512;
constexpr float CLOUD_BAKE_REGION_HALF = 368.0f;
constexpr int LIGHT_TEXTURE_WIDTH = MAPSIZE_X;
constexpr int LIGHT_TEXTURE_HEIGHT = MAPSIZE_Y * OVERMAP_LAYERS;
constexpr size_t LIGHT_LAYER_BYTES = static_cast<size_t>( MAPSIZE_X ) * MAPSIZE_Y *
                                     sizeof( smooth_lighting::lightmap_texel );
constexpr int WEATHER_MASK_LAYERS = 7;
constexpr int WEATHER_MASK_HEIGHT = MAPSIZE_Y * WEATHER_MASK_LAYERS;
constexpr size_t WEATHER_MASK_BYTES = static_cast<size_t>( MAPSIZE_X ) * WEATHER_MASK_HEIGHT;

struct weather_mask_state {
    std::vector<uint8_t> pixels;
    int center_z = 0;
    uint64_t revision = 0;
    std::array<Uint64, WEATHER_MASK_LAYERS> refreshed{};
    int next_layer = 0;
};

constexpr int RAIN_PARTICLE_COUNT = 1800;
constexpr int SNOW_PARTICLE_COUNT = 700;
constexpr float FLOOR_THICK = 0.1f;
// wall tops end inside the next level's floor slab: high enough to close the
// seam, but below the slab top so they cannot replace the upper floor surface
constexpr float WALL_HEIGHT = LEVEL_HEIGHT - FLOOR_THICK * 0.5f;
constexpr float TREE_HEIGHT = 3.0f;
constexpr float SHRUB_HEIGHT = 0.9f;
constexpr float FURN_QUAD_HEIGHT = 1.2f;
constexpr float PANEL_HEIGHT = 1.4f;
constexpr float PANEL_THICK = 0.1f;
constexpr float FENCE_HEIGHT = 1.5f;
constexpr float CREATURE_BASE_HEIGHT = 1.8f;
// Human paper dolls include many equipment layers; keep the whole doll slightly
// smaller than medium monsters without changing the monster size curve.
constexpr float CHARACTER_SIZE_SCALE = 0.85f;
constexpr float ITEM_HEIGHT = 0.5f;
// fields: liquid/solid traces (blood, bile, acid, web...) draw as thin decals
// just above the floor; gas/plasma effects (smoke, fire, gas...) draw as
// camera-facing billboards. Co-tile entries stagger so they never share a plane.
constexpr float FIELD_DECAL_Z = 0.002f;
constexpr float FIELD_DECAL_STAGGER = 0.0005f;
constexpr float FIELD_RISER_HEIGHT = 1.4f;
constexpr float FIELD_RISER_OFFSET = 0.008f;
// ground-level utility runs sit above the floor and the existing low decals
constexpr float FLAT_UTILITY_Z = 0.006f;
// vehicle parts draw as flat ground decals, above the field decals (2D draws
// vparts after fields/items); they use MODE_FLATQUAD_DECAL (no depth write) so
// co-tile and overlapping decals order by painter's algorithm, never z-fight.
// The one exception to flatness: sprites carrying elevation art (a northward
// spill) also stand upright as a side panel on the vehicle's LEFT flank
// (TP-12 reduced scope — everything else stays flat on the ground).
constexpr float VEH_DECAL_Z = 0.004f;
constexpr float VEH_PANEL_BASE_Z = 0.02f;   // side panel bottom edge
constexpr float VEH_PANEL_ZSCALE = 0.9f;    // panel height per tile of sprite height
constexpr float VEH_WSH_BASE_Z = 0.55f;     // windshield panel bottom edge (roofless fallback)
constexpr float VEH_WSH_H = 0.8f;           // windshield panel height (roofless fallback)
constexpr float VEH_ROOF_Z = 1.35f;         // roof cover: level with the side panel tops
constexpr float VEH_BODY_BASE = 0.35f;      // unroofed tile body height (chassis deck)
constexpr float VEH_BODY_PER_SPILL = 0.9f;  // body rise per tile of sprite spill
// near a vehicle (any of its part tiles on the player's z closer than this)
// the WHOLE vehicle's shell (panels, voxel boxes, roof equipment) hides,
// leaving only the flat 2D decals — working on the car and seeing into cargo
// stays unobstructed, and a long car never loses just its near half
constexpr float VEH_PROX_HIDE_DIST = 5.0f;
// the windshield sprite's footprint splits into the black glass band (top
// 12 of 32 rows, measured on the UC art) and the gray cowl / hood edge
// (bottom 20) — the band stands vertical, the cowl lies flat (TP-22)
constexpr float VEH_WSH_GLASS_FRAC = 12.0f / 32.0f;
// wing mirror flat decal height (TP-26): door beltline, where the stalk
// meets the panel
constexpr float VEH_MIRROR_Z = 0.80f;

// the whole rendered z range must be inside map memory's prepared region; the
// prepare call below anchors that region at the loaded map's Z origin
static_assert( fov_3d_z_range >= OVERMAP_DEPTH &&fov_3d_z_range >= OVERMAP_HEIGHT,
               "map memory region must cover every rendered z-level" );

constexpr int COMPASS_ATLAS_SIZE = 256;
constexpr float COMPASS_ARC_RADIUS_UV = 0.78f;
constexpr float COMPASS_QUAD_SIZE = 3.0f;
constexpr float COMPASS_WAIST_Z = 0.82f;

struct mat4 {
    // column-major, matching GLSL's default layout
    float c[16];
};


struct vec3 {
    float x, y, z;
};


struct view_frustum {
    // a*x + b*y + c*z + d >= 0 is inside. SDL GPU depth is in [0,1].
    std::array<std::array<float, 4>, 6> planes{};
};


struct shader_format_artifact {
    SDL_GPUShaderFormat sdl_flag;
    const char *suffix;
};

constexpr std::array<shader_format_artifact, 3> SUPPORTED_FORMATS = {{
        { SDL_GPU_SHADERFORMAT_SPIRV, ".spv" },
        { SDL_GPU_SHADERFORMAT_DXIL, ".dxil" },
        { SDL_GPU_SHADERFORMAT_MSL, ".msl" },
    }
};

constexpr float CULL_XY_MARGIN = 5.0f;
constexpr float CULL_Z_BELOW = 4.0f;
constexpr float CULL_Z_ABOVE = 5.0f;

constexpr point_rel_ms compass8[8] = {
    { 0, -1 }, { 1, -1 }, { 1, 0 }, { 1, 1 },
    { 0, 1 }, { -1, 1 }, { -1, 0 }, { -1, -1 }
};

inline constexpr std::array<const char *, 8> multitile_keys = {{
        "center", "corner", "edge", "t_connection",
        "end_piece", "unconnected", "open", "broken"
    }
};

constexpr int SUBTILE_EDGE = 2; // enums.h MULTITILE_TYPE::edge

enum region_cell_state : uint8_t {
    REGION_OUTSIDE = 0,
    REGION_ACTIVE,
    REGION_COARSE_SKIP,
    REGION_FRUSTUM_SKIP
};

} // namespace render3d::detail

#endif // TILES
#endif // CATA_SRC_LEGACY_FRONTENDS_RENDER3D_RENDER3D_INTERNAL_H
