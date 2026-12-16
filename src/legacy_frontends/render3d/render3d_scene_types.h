#pragma once
#ifndef CATA_SRC_LEGACY_FRONTENDS_RENDER3D_RENDER3D_SCENE_TYPES_H
#define CATA_SRC_LEGACY_FRONTENDS_RENDER3D_RENDER3D_SCENE_TYPES_H

#if defined(TILES)

#include <array>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

#include <SDL3/SDL.h>

#include "domains/map/map_scale_constants.h"
#include "domains/map/point.h"
#include "domains/systems/coordinates.h"
#include "domains/systems/type_id.h"
#include "legacy_frontends/sdl/cata_tiles.h"

class Character;
using avatar = Character;
class map;
struct ter_t;
struct visibility_variables;

namespace render3d::detail
{

struct view_frustum;

// geometry kind of an instance batch (matches `params.x` in terrain3d.vert)
enum draw_mode : int {
    MODE_BOX = 0,      // unit cube (floors, walls)
    MODE_XQUAD = 1,    // two static crossed quads (trees)
    MODE_BILLBOARD = 2, // yaw-only camera-facing quad (creatures, items)
    MODE_BILLBOARD_SNAP = 3, // billboard snapped to the nearest cardinal axis (furniture)
    MODE_LINEQUAD = 4,  // flat vertical quad on a fixed axis (fences); pad = run direction
    MODE_FLATQUAD = 5,   // flat horizontal quad (floor overlays, cutout floor tiles)
    // flat horizontal decal drawn with depth WRITE off (vehicle parts): coplanar
    // decals never z-fight — painter's order (gather order = 2D's row order)
    // decides overlaps, exactly like 2D's back-to-front blits. The depth TEST
    // stays on so walls etc. still occlude decals. Shader-side this is mode 5.
    MODE_FLATQUAD_DECAL = 6,
    // axis-aligned vertical quad (fence geometry) drawn with depth WRITE off
    // (vehicle side panels): corner sprites span two tiles, so neighbouring
    // panels share a plane and must resolve by painter's order. Shader-side
    // this is mode 4.
    MODE_LINEQUAD_DECAL = 7
};

// Bits 14 and 15 are the water surface and shadow-only geometry. The
// translucent-sprite flags take the next free bits so the shaders can tell
// them apart.
constexpr int INST_FLAG_TRANSLUCENT = 1 << 20;
constexpr int INST_FLAG_SOURCE_RGB = 1 << 21;

struct sprite_info {
    SDL_Texture *atlas = nullptr;
    float u0 = 0.0f, v0 = 0.0f, u1 = 0.0f, v1 = 0.0f;
    // opaque-cropped uv, used by the ground layer and utility shells:
    // big-section sprites (giant.png trees etc.) are larger than one tile with
    // transparent padding which 2D hides via anchoring; a no-discard floor would
    // show the padding as black margins, and a utility shell must not extrude it
    float gu0 = 0.0f, gv0 = 0.0f, gu1 = 0.0f, gv1 = 0.0f;
    std::shared_ptr<const sprite_alpha_profile> alpha_profile;
    float aspect = 1.0f; // sprite pixel width / height
    // sprite canvas size in tileset pixels; the paper doll uses it (with
    // `offset`) to place overlay layers on the same canvas scale as the body
    int px_w = 0;
    int px_h = 0;
    // tilesheet sprite offset (tile_type::offset), in tileset pixels: 2D draws
    // every sprite at tile origin + offset, which is what aligns a hat with the
    // head instead of dropping its opaque bottom to the ground
    point offset = point::zero;
    // fraction of the sprite's height below which everything is transparent;
    // vertical sprites (trees, furniture, creatures) are dropped by this amount
    // so their opaque base touches the ground instead of floating
    float base_drop = 0.0f;
    // true when the opaque bounds cover much less than the whole sprite —
    // connection sub-sprites (road/roof corners and edges) have genuinely
    // transparent regions that must alpha-cutout instead of rendering black
    bool has_transparency = false;
    bool translucent = false;
    bool frozen_fallback = false;
    float opacity = 1.0f;
    bool vertex_color_is_source = false;
};

struct terrain_class {
    ter_str_id id;
    bool tree = false;
    bool shrub = false;
    bool thin_obstacle = false;
    bool str_window = false;
    bool str_door = false;
    bool str_locked = false;
    bool tiny = false;
    bool door_or_window = false;
    bool wall_opening = false;
    bool empty_frame = false;
    bool building_wall_assembly = false;
    bool flat_utility_ground = false;
    bool flat_utility_roof = false;
    bool upright_equipment = false;
    bool skip_untextured = false;
    bool transparent = false;
    bool enum_window = false;
    bool enum_door = false;
    bool enum_translucent = false;
    float water_depth = 0.0f;

    bool flat_utility( const int z ) const {
        return flat_utility_ground || ( z > 0 && flat_utility_roof );
    }
    bool sun_transparent( const bool is_panel, const bool is_wall ) const {
        if( !transparent ) {
            return false;
        }
        return is_wall || ( is_panel &&
                            ( enum_window || enum_door || enum_translucent || wall_opening ) );
    }
};

terrain_class make_terrain_class( const ter_t &t );

struct sprite_lookup_key {
    std::string_view id;
    std::string_view variant;
    int category = 0;
    int subtile = 0;
    int rota = 0;
    int force = 0;
    int season = 0;
    bool operator==( const sprite_lookup_key &o ) const {
        return category == o.category && subtile == o.subtile && rota == o.rota &&
               force == o.force && season == o.season && id == o.id && variant == o.variant;
    }
};

struct sprite_lookup_hash {
    size_t operator()( const sprite_lookup_key &k ) const {
        size_t h = std::hash<std::string_view> {}( k.id );
        h ^= std::hash<std::string_view> {}( k.variant ) + 0x9e3779b9u + ( h << 6 ) + ( h >> 2 );
        h = h * 1000003u + static_cast<size_t>( k.category );
        h = h * 1000003u + static_cast<size_t>( k.subtile );
        h = h * 1000003u + static_cast<size_t>( k.rota );
        h = h * 1000003u + static_cast<size_t>( k.force );
        h = h * 1000003u + static_cast<size_t>( k.season );
        return h;
    }
};

// 3D-side view of cata_tiles::resolve_sprite_layers_3d: the fg/bg layers plus
// the selected variant info, converted to renderable sprite_info
struct sprite_lookup_3d {
    sprite_info fg;
    bool fg_tex = false;
    sprite_info bg;
    bool bg_tex = false;
    bool multitile = false;
    int fg_count = 0;
    int fg_index = -1;
    int bg_count = 0;
    int bg_index = -1;
    int fg_rot4 = 0;
    // picked tileset sprite indices + the tile's sub-tile scale opt-in, needed
    // by the sub-tile vehicle skin (paint recolor and per-part scaling)
    int fg_sprite = -1;
    int bg_sprite = -1;
    bool subtile_scale = true;
    std::optional<int> vehicle_z_order;
    point offset; // sheet sprite offset of the resolved tile (sprite pixels)
    std::string resolved_id;
};

struct cached_sprite_lookup_3d {
    // The unordered_map's string_view keys point here. A shared_ptr keeps this
    // entry (and therefore those strings) at a stable address across rehashes.
    std::string id;
    std::string variant;
    sprite_lookup_3d value;
    std::shared_ptr<SDL_Texture> fg_owner;
    std::shared_ptr<SDL_Texture> bg_owner;
    uint64_t retained_serial = 0;
};

using sprite_lookup_cache = std::unordered_map<sprite_lookup_key,
      std::shared_ptr<cached_sprite_lookup_3d>, sprite_lookup_hash>;

struct structure_traits {
    sprite_info ground_sprite;
    sprite_info object_sprite;
    std::array<float, 3> ground_color{};
    std::array<float, 3> object_color{};
    int ground_rot4 = 0;
    bool no_floor = false;
    bool draw_floor = false;
    bool floor_overlay = false;
    bool ground_background = false;
    bool is_tree = false;
    bool is_shrub = false;
    bool is_wall = false;
    bool is_water = false;
    float water_depth = 0.0f;
    bool sun_transparent = false;
    bool sun_portal = false;
    // Texture owners, retained for the recording frame like the sprite cache's.
    std::shared_ptr<SDL_Texture> fg_owner;
    std::shared_ptr<SDL_Texture> bg_owner;
    uint64_t retained_serial = 0;
};

using structure_traits_cache = std::unordered_map<uint64_t, structure_traits>;

// float3 pos + float3 scale + float2 uv0 + float2 uv1 + float4 color + float flags + float pad
// + float4 emission + float logical (undeformed) Z.
constexpr int INSTANCE_STRIDE = 84;

// instances grouped by (geometry mode, atlas texture) -> one draw call each
struct instance_bucket {
    int mode = MODE_BOX;
    SDL_Texture *atlas = nullptr; // null -> untextured (hash color)
    std::vector<float> data;      // INSTANCE_STRIDE/4 floats per instance
};

struct bucket_key {
    int mode;
    SDL_Texture *atlas;
    bool operator==( const bucket_key &other ) const {
        return mode == other.mode && atlas == other.atlas;
    }
};

struct bucket_key_hash {
    size_t operator()( const bucket_key &key ) const {
        size_t h = std::hash<SDL_Texture *> {}( key.atlas );
        h ^= std::hash<int> {}( key.mode ) + 0x9e3779b9u + ( h << 6 ) + ( h >> 2 );
        return h;
    }
};

using bucket_index_map = std::unordered_map<bucket_key, size_t, bucket_key_hash>;

// one decal instance in a single painter-ordered stream (push order = the
// gather's row order = 2D's north->south, west->east row order). Unlike the
// buckets, the stream keeps cross-atlas ordering, so overlapping vehicle
// sprites from different tilesheets resolve exactly like 2D's back-to-front
// blits; draw_terrain_window splits it into one segment per run of
// consecutive same-(mode, atlas) instances
struct decal_instance {
    int mode = MODE_FLATQUAD_DECAL;
    SDL_Texture *atlas = nullptr;
    float f[INSTANCE_STRIDE / sizeof( float )] = {};
    // vehicle side panels only: painter key for the camera-relative far->near
    // sort of the panel sub-stream (dot of the center-relative position with
    // the camera's ground forward); unused (0) for the skin decal stream
    float sort_key = 0.0f;
};

// One sub-tile vehicle skin decal plus the ordering keys of 2D's deferred
// sub-tile pass (cata_tiles::draw): non-roof parts first, then roof parts;
// z_order groups, each drawn as a background pass followed by a foreground
// pass, sort_y deciding inside a group.
struct subtile_skin_instance {
    decal_instance decal;
    int z_order = 0;
    float sort_y = 0.0f;
    bool roof = false;
    bool background = false;
};

struct instance_sink {
    float *data;
    // Intentional implicit conversions keep the instance emission call sites small.
    // NOLINTNEXTLINE(google-explicit-constructor)
    instance_sink( float *data ) : data( data ) {}
    // NOLINTNEXTLINE(google-explicit-constructor)
    instance_sink( std::vector<float> &out ) {
        const size_t offset = out.size();
        out.resize( offset + INSTANCE_STRIDE / sizeof( float ) );
        data = out.data() + offset;
    }
};

constexpr int CREATURE_HOSTILE_FLAG = 1 << 11;
constexpr int CREATURE_NEUTRAL_FLAG = 1 << 12;
constexpr int CREATURE_FRIENDLY_FLAG = 1 << 13;
constexpr int SUN_TRANSPARENT_FLAG = 1 << 16;
constexpr int SUN_PORTAL_FLAG = 1 << 17;
constexpr int TERRAIN_HEIGHT_FLAG = 1 << 18;
constexpr int CURSOR_FLAG = 1 << 19;

struct region_cull_mask {
    std::array<uint8_t, MAPSIZE *MAPSIZE> state{};
    bool any_submaps = false;
    bool any_active = false;
    int skipped_submaps = 0;
};

region_cull_mask build_region_cull_mask( map &here, const avatar &you,
        const tripoint_bub_ms &center, int zlev, int lowest_vis_z,
        const visibility_variables &vis_vars, const view_frustum &frustum,
        const view_frustum *caster_frustum );

struct orientation_cache_key {
    tripoint_abs_ms pos;
    int query = 0;
    bool operator==( const orientation_cache_key &other ) const {
        return pos == other.pos && query == other.query;
    }
};

struct orientation_cache_hash {
    size_t operator()( const orientation_cache_key &key ) const {
        size_t h = std::hash<int> {}( key.pos.x() );
        h = h * 1000003u + static_cast<size_t>( key.pos.y() );
        h = h * 1000003u + static_cast<size_t>( key.pos.z() );
        h = h * 1000003u + static_cast<size_t>( key.query );
        return h;
    }
};

struct orientation_cache_entry {
    uint64_t draw_cache_revision = 0;
    uint64_t visibility_generation = 0;
    bool memory_visible = false;
    int rota = 0;
    int subtile = 0;
    uint8_t connections = 0;
};

using orientation_cache_map =
    std::unordered_map<orientation_cache_key, orientation_cache_entry, orientation_cache_hash>;

orientation_cache_map &orientation_cache();

} // namespace render3d::detail

#endif // TILES
#endif // CATA_SRC_LEGACY_FRONTENDS_RENDER3D_RENDER3D_SCENE_TYPES_H
