#include "render3d.h"

#if defined(TILES)

#include <algorithm>
#include <array>
#include <bitset>
#include <climits>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <exception>
#include <fstream>
#include <functional>
#include <initializer_list>
#include <iterator>
#include <limits>
#include <list>
#include <map>
#include <memory>
#include <sstream>
#include <string>
#include <string_view>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

#include <zstd/zstd.h>

#include <SDL3/SDL.h>
#include <SDL3/SDL_gpu.h>
#include <SDL3/SDL_properties.h>
#include <SDL3_ttf/SDL_ttf.h>
#include <imgui/imgui.h>

#include "avatar.h"
#include "calendar.h"
#include "cata_path.h"
#include "cata_shader.h"
#include "cata_tiles.h"
#include "character.h"
#include "color.h"
#include "color_grading_mask.h"
#include "coordinates.h"
#include "creature.h"
#include "creature_render_view.h"
#include "creature_tracker.h"
#include "current_map.h"
#include "debug.h"
#include "enums.h"
#include "field.h"
#include "field_type.h"
#include "filesystem.h"
#include "font_loader.h"
#include "game.h"
#include "game_constants.h"
#include "hsv_color.h"
#include "iexamine.h"
#include "item.h"
#include "itype.h"
#include "level_cache.h"
#include "lightmap.h"
#include "line.h"
#include "map.h"
#include "map_memory.h"
#include "map_scale_constants.h"
#include "mp_gamestate.h"
#include "mapbuffer.h"
#include "mapdata.h"
#include "maptile_fwd.h"
#include "mdarray.h"
#include "monster.h"
#include "mtype.h"
#include "mutation.h"
#include "north_america_elevation.h"
#include "omdata.h"
#include "options.h"
#include "overmapbuffer.h"
#include "path_info.h"
#include "point.h"
#include "sdltiles.h"
#include "smooth_lighting.h"
#include "submap.h"
#include "tile_category.h"
#include "tileray.h"
#include "type_id.h"
#include "units.h"
#include "units_utility.h"
#include "vehicle.h"
#include "vehicle_part_sprite.h"
#include "veh_type.h"
#include "vpart_position.h"
#include "weather.h"
#include "weather_type.h"
#include "worldfactory.h"

static const ter_str_id ter_t_soil( "t_soil" );
static const vpart_location_id vpart_location_on_roof( "on_roof" );

namespace render3d
{

namespace
{

// P0: a square region around the view center, single z-level.
constexpr int REGION_RADIUS = 24;
constexpr int REGION_SIZE = REGION_RADIUS * 2 + 1;
// full view distance (MAX_VIEW_DISTANCE): the near region renders all z-levels;
// the separate far pass owns generated structures beyond the 60-tile circle
constexpr int VIEW_RADIUS = 60;
constexpr int VIEW_SIZE = VIEW_RADIUS * 2 + 1;
// Generated-map LOD beyond the native live radius. Above ground it includes
// every surface/upper level. Initial buffers and map memory stay at 128 tiles.
bool distant_terrain_enabled()
{
    return get_option<bool>( "RENDER3D_FAR_TERRAIN" ) && !cata_mp::is_session_active();
}

bool visual_effect_enabled( const std::string &option )
{
    return !get_option<bool>( "RENDER3D_DEBUG" ) || get_option<bool>( option );
}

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

bool terrain_transport_surface( const ter_t &terrain )
{
    return terrain.has_flag( ter_furn_flag::TFLAG_ROAD ) ||
           terrain.has_flag( ter_furn_flag::TFLAG_RAIL );
}

float terrain_water_depth( const ter_t &terrain )
{
    const bool water = terrain.has_flag( ter_furn_flag::TFLAG_SWIMMABLE ) ||
                       terrain.has_flag( ter_furn_flag::TFLAG_DEEP_WATER ) ||
                       terrain.has_flag( ter_furn_flag::TFLAG_SHALLOW_WATER ) ||
                       terrain.has_flag( ter_furn_flag::TFLAG_NO_FLOOR_WATER );
    if( !water ) {
        return 0.0f;
    }
    return terrain.has_flag( ter_furn_flag::TFLAG_DEEP_WATER ) ? DEEP_WATER_DEPTH :
           SHALLOW_WATER_DEPTH;
}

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
terrain_height_state g_terrain_height;

bool terrain_height_enabled()
{
    return g_terrain_height.enabled && g_terrain_height.valid;
}

struct terrain_grid_bucket {
    SDL_Texture *atlas = nullptr;
    std::vector<Uint32> indices;
};

constexpr uint64_t TERRAIN_GRID_HASH_BASIS = 14695981039346656037ULL;
constexpr uint64_t TERRAIN_GRID_HASH_PRIME = 1099511628211ULL;

uint64_t terrain_grid_hash_u32( uint64_t hash, const uint32_t value )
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
terrain_grid_gather g_terrain_grid;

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

// ---- Far snapshot sidecar -------------------------------------------------
// The distant view only needs each submap's terrain ids and grades. A sidecar
// keeps those for one OMT column next to the column's map data, so a later
// visit restores the view without reading its quads or generating it again.
// One file per column: <maps>/<segment>/<x>.<y>.far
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

void far_sidecar_put_u16( std::vector<uint8_t> &out, const uint16_t value )
{
    out.push_back( static_cast<uint8_t>( value & 0xff ) );
    out.push_back( static_cast<uint8_t>( value >> 8 ) );
}

void far_sidecar_put_u32( std::vector<uint8_t> &out, const uint32_t value )
{
    for( int shift = 0; shift < 32; shift += 8 ) {
        out.push_back( static_cast<uint8_t>( ( value >> shift ) & 0xff ) );
    }
}

struct far_sidecar_reader {
    const uint8_t *at;
    const uint8_t *end;

    bool u8( uint8_t &value ) {
        if( end - at < 1 ) {
            return false;
        }
        value = *at++;
        return true;
    }
    bool u16( uint16_t &value ) {
        if( end - at < 2 ) {
            return false;
        }
        value = static_cast<uint16_t>( at[0] | ( at[1] << 8 ) );
        at += 2;
        return true;
    }
    bool u32( uint32_t &value ) {
        if( end - at < 4 ) {
            return false;
        }
        value = static_cast<uint32_t>( at[0] ) | ( static_cast<uint32_t>( at[1] ) << 8 ) |
                ( static_cast<uint32_t>( at[2] ) << 16 ) | ( static_cast<uint32_t>( at[3] ) << 24 );
        at += 4;
        return true;
    }
    bool i32( int32_t &value ) {
        uint32_t raw;
        if( !u32( raw ) ) {
            return false;
        }
        value = static_cast<int32_t>( raw );
        return true;
    }
};

uint64_t far_sidecar_hash( const std::vector<uint8_t> &payload )
{
    uint64_t hash = 1469598103934665603ULL;
    for( const uint8_t byte : payload ) {
        hash = ( hash ^ byte ) * 1099511628211ULL;
    }
    return hash;
}

// The submap at quad slot `slot` (dx = slot % 2, dy = slot / 2) of level `z`.
tripoint_abs_sm far_sidecar_submap( const tripoint_abs_omt &om_addr, const int z, const int slot )
{
    return project_to<coords::sm>( tripoint_abs_omt( om_addr.xy(), z ) ) +
           point_rel_sm( slot % 2, slot / 2 );
}

void far_sidecar_encode_submap( std::vector<uint8_t> &out,
                                const distant_terrain_snapshot &snapshot )
{
    if( snapshot.terrain.empty() ) {
        if( snapshot.uniform_terrain ) {
            out.push_back( 1 );
            far_sidecar_put_u32( out, static_cast<uint32_t>( snapshot.uniform_terrain.to_i() ) );
        } else {
            out.push_back( 0 );
        }
        return;
    }
    if( snapshot.terrain.size() != FAR_SIDECAR_TILES ) {
        out.push_back( 0 );
        return;
    }
    out.push_back( 2 );
    std::vector<ter_id> palette;
    std::array<uint8_t, FAR_SIDECAR_TILES> index {};
    for( size_t i = 0; i < FAR_SIDECAR_TILES; ++i ) {
        const ter_id terrain = snapshot.terrain[i];
        const auto found = std::find( palette.begin(), palette.end(), terrain );
        if( found == palette.end() ) {
            palette.push_back( terrain );
            index[i] = static_cast<uint8_t>( palette.size() - 1 );
        } else {
            index[i] = static_cast<uint8_t>( found - palette.begin() );
        }
    }
    far_sidecar_put_u16( out, static_cast<uint16_t>( palette.size() ) );
    for( const ter_id terrain : palette ) {
        far_sidecar_put_u32( out, static_cast<uint32_t>( terrain.to_i() ) );
    }
    out.insert( out.end(), index.begin(), index.end() );
    uint16_t grade_count = 0;
    for( const graded_surface &grade : snapshot.grades ) {
        grade_count += grade.centimetres == std::numeric_limits<int>::min() ? 0 : 1;
    }
    far_sidecar_put_u16( out, grade_count );
    for( size_t i = 0; i < snapshot.grades.size() && i < FAR_SIDECAR_TILES; ++i ) {
        const graded_surface &grade = snapshot.grades[i];
        if( grade.centimetres == std::numeric_limits<int>::min() ) {
            continue;
        }
        out.push_back( static_cast<uint8_t>( i ) );
        far_sidecar_put_u32( out, static_cast<uint32_t>( grade.centimetres ) );
        far_sidecar_put_u32( out, static_cast<uint32_t>( grade.built_at ) );
    }
}

// Terrain ids are dense indices into the terrain list; anything else in a
// sidecar is a corrupt file.
bool far_sidecar_terrain( const int32_t id, ter_id &out )
{
    if( id < 0 || static_cast<size_t>( id ) >= ter_t::count() ) {
        return false;
    }
    out = ter_id( id );
    return true;
}

bool far_sidecar_decode_submap( far_sidecar_reader &in, distant_terrain_snapshot &out )
{
    uint8_t kind;
    if( !in.u8( kind ) ) {
        return false;
    }
    out.terrain.clear();
    out.grades.clear();
    out.uniform_terrain = ter_id();
    out.open_air = false;
    if( kind == 0 ) {
        return true;
    }
    if( kind == 1 ) {
        int32_t id;
        if( !in.i32( id ) || !far_sidecar_terrain( id, out.uniform_terrain ) ) {
            return false;
        }
        out.open_air = out.uniform_terrain->has_flag( ter_furn_flag::TFLAG_NO_FLOOR );
        return true;
    }
    if( kind != 2 ) {
        return false;
    }
    uint16_t palette_size;
    if( !in.u16( palette_size ) || palette_size == 0 || palette_size > FAR_SIDECAR_TILES ) {
        return false;
    }
    std::vector<ter_id> palette( palette_size );
    for( ter_id &terrain : palette ) {
        int32_t id;
        if( !in.i32( id ) || !far_sidecar_terrain( id, terrain ) ) {
            return false;
        }
    }
    if( static_cast<size_t>( in.end - in.at ) < FAR_SIDECAR_TILES ) {
        return false;
    }
    out.terrain.resize( FAR_SIDECAR_TILES );
    for( size_t i = 0; i < FAR_SIDECAR_TILES; ++i ) {
        const uint8_t index = *in.at++;
        if( index >= palette_size ) {
            return false;
        }
        out.terrain[i] = palette[index];
    }
    uint16_t grade_count;
    if( !in.u16( grade_count ) || grade_count > FAR_SIDECAR_TILES ) {
        return false;
    }
    if( grade_count > 0 ) {
        out.grades.assign( FAR_SIDECAR_TILES, graded_surface{ std::numeric_limits<int>::min(), 0 } );
        for( uint16_t i = 0; i < grade_count; ++i ) {
            uint8_t tile;
            int32_t centimetres;
            int32_t built_at;
            if( !in.u8( tile ) || !in.i32( centimetres ) || !in.i32( built_at ) ) {
                return false;
            }
            if( tile >= FAR_SIDECAR_TILES ) {
                return false;
            }
            out.grades[tile] = graded_surface{ centimetres, built_at };
        }
    }
    return true;
}

std::filesystem::path far_sidecar_path( const tripoint_abs_omt &om_addr )
{
    try {
        // One file per column, so it lives with the column's ground level data
        // whichever level asked for it.
        const cata_path dirname = MAPBUFFER.find_dirname( tripoint_abs_omt( om_addr.xy(), 0 ) );
        return dirname.get_unrelative_path() / std::filesystem::u8path(
                   std::to_string( om_addr.x() ) + "." + std::to_string( om_addr.y() ) + ".far" );
    } catch( const std::exception & ) {
        // No bound map storage: the caller treats an empty path as "no sidecar".
        return {};
    }
}

// Reads a column's sidecar payload. False when there is none or it is unusable.
bool far_sidecar_read( const tripoint_abs_omt &om_addr, std::vector<uint8_t> &payload,
                       uint64_t &hash )
{
    const std::filesystem::path path = far_sidecar_path( om_addr );
    if( path.empty() ) {
        return false;
    }
    std::ifstream in( path, std::ios::binary );
    if( !in ) {
        return false;
    }
    const std::string file( ( std::istreambuf_iterator<char>( in ) ),
                            std::istreambuf_iterator<char>() );
    const uint8_t *bytes = reinterpret_cast<const uint8_t *>( file.data() );
    if( file.size() <= FAR_SIDECAR_HEADER ||
        !std::equal( FAR_SIDECAR_MAGIC.begin(), FAR_SIDECAR_MAGIC.end(), bytes ) ) {
        return false;
    }
    far_sidecar_reader header{ bytes + FAR_SIDECAR_MAGIC.size(), bytes + file.size() };
    uint32_t x;
    uint32_t y;
    uint32_t raw_size;
    if( !header.u32( x ) || !header.u32( y ) || !header.u32( raw_size ) ) {
        return false;
    }
    if( x != static_cast<uint32_t>( om_addr.x() ) || y != static_cast<uint32_t>( om_addr.y() ) ||
        raw_size == 0 || raw_size > FAR_SIDECAR_MAX_RAW ) {
        return false;
    }
    payload.resize( raw_size );
    const size_t decoded = ZSTD_decompress( payload.data(), payload.size(), header.at,
                                            static_cast<size_t>( header.end - header.at ) );
    if( ZSTD_isError( decoded ) || decoded != raw_size ) {
        return false;
    }
    hash = far_sidecar_hash( payload );
    return true;
}

// Writes a column's sidecar through a temporary file, so a reader never sees a
// half-written one.
bool far_sidecar_write( const tripoint_abs_omt &om_addr, const std::vector<uint8_t> &payload )
{
    const std::filesystem::path path = far_sidecar_path( om_addr );
    if( path.empty() ) {
        return false;
    }
    std::vector<uint8_t> compressed( ZSTD_compressBound( payload.size() ) );
    const size_t size = ZSTD_compress( compressed.data(), compressed.size(), payload.data(),
                                       payload.size(), 3 );
    if( ZSTD_isError( size ) ) {
        return false;
    }
    std::vector<uint8_t> file;
    file.reserve( FAR_SIDECAR_HEADER + size );
    file.insert( file.end(), FAR_SIDECAR_MAGIC.begin(), FAR_SIDECAR_MAGIC.end() );
    far_sidecar_put_u32( file, static_cast<uint32_t>( om_addr.x() ) );
    far_sidecar_put_u32( file, static_cast<uint32_t>( om_addr.y() ) );
    far_sidecar_put_u32( file, static_cast<uint32_t>( payload.size() ) );
    file.insert( file.end(), compressed.begin(),
                 compressed.begin() + static_cast<std::ptrdiff_t>( size ) );
    std::error_code ec;
    std::filesystem::create_directories( path.parent_path(), ec );
    std::filesystem::path temp = path;
    temp += std::filesystem::u8path( ".tmp" );
    {
        std::ofstream out( temp, std::ios::binary | std::ios::trunc );
        if( !out ) {
            return false;
        }
        out.write( reinterpret_cast<const char *>( file.data() ),
                   static_cast<std::streamsize>( file.size() ) );
        if( !out ) {
            return false;
        }
    }
    std::filesystem::rename( temp, path, ec );
    if( ec ) {
        std::filesystem::remove( temp, ec );
        return false;
    }
    return true;
}
// ---- end far snapshot sidecar ---------------------------------------------
// float3 pos + float3 scale + float2 uv0 + float2 uv1 + float4 color + float flags + float pad
// + float4 emission + float logical (undeformed) Z.
constexpr int INSTANCE_STRIDE = 84;
uint64_t g_water_instances = 0;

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

std::vector<smooth_lighting::lightmap_texel> g_light_pixels;
std::array<uint64_t, OVERMAP_LAYERS> g_light_generations{};
bool g_light_tint = true;
float g_light_vision_threshold = -1.0f;

struct weather_mask_state {
    std::vector<uint8_t> pixels;
    int center_z = 0;
    uint64_t revision = 0;
    std::array<Uint64, WEATHER_MASK_LAYERS> refreshed{};
    int next_layer = 0;
};
weather_mask_state g_weather_mask;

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

struct mat4 {
    // column-major, matching GLSL's default layout
    float c[16];
};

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

mat4 mat4_ortho( const float left, const float right, const float bottom, const float top,
                 const float zn, const float zf )
{
    mat4 r{};
    r.c[0] = 2.0f / ( right - left );
    r.c[5] = 2.0f / ( top - bottom );
    r.c[10] = 1.0f / ( zn - zf );
    r.c[12] = -( right + left ) / ( right - left );
    r.c[13] = -( top + bottom ) / ( top - bottom );
    r.c[14] = zn / ( zn - zf );
    r.c[15] = 1.0f;
    return r;
}

struct vec3 {
    float x, y, z;
};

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

std::array<float, 4> mat4_transform( const mat4 &m, const vec3 &v )
{
    std::array<float, 4> out{};
    for( int row = 0; row < 4; ++row ) {
        out[row] = m.c[row] * v.x + m.c[4 + row] * v.y + m.c[8 + row] * v.z + m.c[12 + row];
    }
    return out;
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

struct view_frustum {
    // a*x + b*y + c*z + d >= 0 is inside. SDL GPU depth is in [0,1].
    std::array<std::array<float, 4>, 6> planes{};
};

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

bool aabb_in_frustum( const view_frustum &f, const vec3 &min, const vec3 &max )
{
    for( const std::array<float, 4> &p : f.planes ) {
        // The positive vertex gives an AABB its best chance to be inside this
        // plane. If even that vertex is outside, the whole box is outside.
        const vec3 v{ p[0] >= 0.0f ? max.x : min.x,
                      p[1] >= 0.0f ? max.y : min.y,
                      p[2] >= 0.0f ? max.z : min.z };
        if( p[0] * v.x + p[1] * v.y + p[2] * v.z + p[3] < 0.0f ) {
            return false;
        }
    }
    return true;
}

bool aabb_fully_in_frustum( const view_frustum &f, const vec3 &min, const vec3 &max )
{
    for( const std::array<float, 4> &p : f.planes ) {
        // The negative vertex is the worst case. If it is inside, every other
        // corner is inside this plane too.
        const vec3 v{ p[0] >= 0.0f ? min.x : max.x,
                      p[1] >= 0.0f ? min.y : max.y,
                      p[2] >= 0.0f ? min.z : max.z };
        if( p[0] * v.x + p[1] * v.y + p[2] * v.z + p[3] < 0.0f ) {
            return false;
        }
    }
    return true;
}

// Generous bounds for every object a tile can emit: the largest current
// creature billboard is 9m wide, and vehicle/sheet art can spill across tiles.
// Conservative culling is preferable here to clipping an edge-case sprite.
constexpr float CULL_XY_MARGIN = 5.0f;
constexpr float CULL_Z_BELOW = 4.0f;
constexpr float CULL_Z_ABOVE = 5.0f;

bool bounds_in_frustum( const view_frustum &f, const float x0, const float y0,
                        const float x1, const float y1, const float wz )
{
    float zmin = wz - CULL_Z_BELOW;
    float zmax = wz + CULL_Z_ABOVE;
    if( terrain_height_enabled() &&
        g_terrain_height.center_z + std::lround( wz / LEVEL_HEIGHT ) >= 0 ) {
        zmin += g_terrain_height.min_z;
        zmax += g_terrain_height.max_z;
    }
    return aabb_in_frustum( f, { x0 - CULL_XY_MARGIN, y0 - CULL_XY_MARGIN, zmin },
    { x1 + CULL_XY_MARGIN, y1 + CULL_XY_MARGIN, zmax } );
}

bool bounds_fully_in_frustum( const view_frustum &f, const float x0, const float y0,
                              const float x1, const float y1, const float wz )
{
    float zmin = wz - CULL_Z_BELOW;
    float zmax = wz + CULL_Z_ABOVE;
    if( terrain_height_enabled() &&
        g_terrain_height.center_z + std::lround( wz / LEVEL_HEIGHT ) >= 0 ) {
        zmin += g_terrain_height.min_z;
        zmax += g_terrain_height.max_z;
    }
    return aabb_fully_in_frustum( f, { x0 - CULL_XY_MARGIN, y0 - CULL_XY_MARGIN, zmin },
    { x1 + CULL_XY_MARGIN, y1 + CULL_XY_MARGIN, zmax } );
}

bool bounds_in_frusta( const view_frustum &main, const view_frustum *casters,
                       const float x0, const float y0, const float x1, const float y1, const float wz )
{
    return bounds_in_frustum( main, x0, y0, x1, y1, wz ) ||
           ( casters && bounds_in_frustum( *casters, x0, y0, x1, y1, wz ) );
}

bool tile_in_frusta( const view_frustum &main, const view_frustum *casters, const point d,
                     const float wz )
{
    return bounds_in_frusta( main, casters, static_cast<float>( d.x ), static_cast<float>( d.y ),
                             static_cast<float>( d.x + 1 ), static_cast<float>( d.y + 1 ), wz );
}

// Unit cube, corner at origin, spanning [0,1]^3; 36 verts, pos(3f) + normal(3f).
const std::array<float, 36 * 6> &cube_vertices()
{
    static const std::array<float, 36 * 6> verts = [] {
        std::array<float, 36 * 6> v{};
        struct face_definition {
            vec3 origin;
            vec3 edge_1_end;
            vec3 edge_2_end;
            vec3 normal;
        };
        // face: origin corner, two edge endpoints, normal
        const std::array<face_definition, 6> faces = {{
                { {0, 0, 0}, {1, 0, 0}, {0, 1, 0}, {0, 0, -1} }, // bottom (z-)
                { {0, 0, 1}, {1, 0, 1}, {0, 1, 1}, {0, 0, 1} },  // top (z+)
                { {0, 0, 0}, {1, 0, 0}, {0, 0, 1}, {0, -1, 0} }, // south (y-)
                { {0, 1, 0}, {1, 1, 0}, {0, 1, 1}, {0, 1, 0} },  // north (y+)
                { {0, 0, 0}, {0, 1, 0}, {0, 0, 1}, { -1, 0, 0} }, // west (x-)
                { {1, 0, 0}, {1, 1, 0}, {1, 0, 1}, {1, 0, 0} },  // east (x+)
            }
        };
        int i = 0;
        for( const face_definition &f : faces )
        {
            const vec3 o = f.origin;
            const vec3 e1{ f.edge_1_end.x - o.x, f.edge_1_end.y - o.y, f.edge_1_end.z - o.z };
            const vec3 e2{ f.edge_2_end.x - o.x, f.edge_2_end.y - o.y, f.edge_2_end.z - o.z };
            const vec3 n = f.normal;
            // two triangles: (o, o+e1, o+e1+e2) and (o, o+e1+e2, o+e2)
            const vec3 quad[6] = {
                o,
                { o.x + e1.x, o.y + e1.y, o.z + e1.z },
                { o.x + e1.x + e2.x, o.y + e1.y + e2.y, o.z + e1.z + e2.z },
                o,
                { o.x + e1.x + e2.x, o.y + e1.y + e2.y, o.z + e1.z + e2.z },
                { o.x + e2.x, o.y + e2.y, o.z + e2.z },
            };
            for( const vec3 &p : quad ) {
                v[i++] = p.x;
                v[i++] = p.y;
                v[i++] = p.z;
                v[i++] = n.x;
                v[i++] = n.y;
                v[i++] = n.z;
            }
        }
        return v;
    }();
    return verts;
}

// Two quads crossing the tile diagonally (X shape), for cutout sprites (trees,
// furniture). 12 verts, pos(3f) + uv(2f in a_aux.xy, third unused).
const std::array<float, 12 * 6> &xquad_vertices()
{
    static const std::array<float, 12 * 6> verts = {
        // quad A: diagonal (0,0)-(1,1); z=1 top has v=0 (sprite top)
        0, 0, 1,  0, 0, 0,
        1, 1, 1,  1, 0, 0,
        1, 1, 0,  1, 1, 0,
        0, 0, 1,  0, 0, 0,
        1, 1, 0,  1, 1, 0,
        0, 0, 0,  0, 1, 0,
        // quad B: diagonal (0,1)-(1,0)
        0, 1, 1,  0, 0, 0,
        1, 0, 1,  1, 0, 0,
        1, 0, 0,  1, 1, 0,
        0, 1, 1,  0, 0, 0,
        1, 0, 0,  1, 1, 0,
        0, 1, 0,  0, 1, 0,
    };
    return verts;
}

// Bottom-centered unit quad for yaw billboards (creatures, items):
// x in [-0.5, 0.5], y (up along cam_up) in [0, 1]. 6 verts, pos(3f) + uv(2f).
const std::array<float, 6 * 6> &quad_vertices()
{
    static const std::array<float, 6 * 6> verts = {
        -0.5f, 1, 0,  0, 0, 0,
            0.5f, 1, 0,  1, 0, 0,
            0.5f, 0, 0,  1, 1, 0,
            -0.5f, 1, 0,  0, 0, 0,
            0.5f, 0, 0,  1, 1, 0,
            -0.5f, 0, 0,  0, 1, 0,
        };
    return verts;
}

// Flat horizontal quad covering one tile (floor overlays and cutout floor
// tiles): x/y in [0,1] at z=0, uv = xy so sprite v+ runs south like 2D.
// No thickness and no side faces — a box overlay's sides sample the sprite's
// transparent rows and leave dark seams along every tile edge.
const std::array<float, 6 * 6> &flatquad_vertices()
{
    static const std::array<float, 6 * 6> verts = {
        0, 0, 0,  0, 0, 0,
        1, 0, 0,  1, 0, 0,
        1, 1, 0,  1, 1, 0,
        0, 0, 0,  0, 0, 0,
        1, 1, 0,  1, 1, 0,
        0, 1, 0,  0, 1, 0,
    };
    return verts;
}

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

std::vector<unsigned char> read_file_bytes( const std::string &path )
{
    std::ifstream in( path, std::ios::binary );
    if( !in.is_open() ) {
        return {};
    }
    return { std::istreambuf_iterator<char>( in ), std::istreambuf_iterator<char>() };
}

SDL_GPUShader *load_shader( SDL_GPUDevice *device, const std::string &basename,
                            const SDL_GPUShaderStage stage, const unsigned int num_uniform_buffers,
                            const unsigned int num_samplers = 0 )
{
    const SDL_GPUShaderFormat available = SDL_GetGPUShaderFormats( device );
    if( available == SDL_GPU_SHADERFORMAT_INVALID ) {
        DebugLog( D_INFO, DC_ALL ) << "render3d: GPU device reports no shader formats";
        return nullptr;
    }
    for( const shader_format_artifact &candidate : SUPPORTED_FORMATS ) {
        if( ( available & candidate.sdl_flag ) == 0 ) {
            continue;
        }
        const std::string path = ( PATH_INFO::datadir() + "shaders/" + basename ) + candidate.suffix;
        const std::vector<unsigned char> bytes = read_file_bytes( path );
        if( bytes.empty() ) {
            continue;
        }
        SDL_GPUShaderCreateInfo info{};
        info.code_size = bytes.size();
        info.code = bytes.data();
        info.entrypoint = nullptr;
        info.format = candidate.sdl_flag;
        info.stage = stage;
        info.num_samplers = num_samplers;
        info.num_storage_textures = 0;
        info.num_storage_buffers = 0;
        info.num_uniform_buffers = num_uniform_buffers;
        SDL_GPUShader *raw = SDL_CreateGPUShader( device, &info );
        if( !raw ) {
            DebugLog( D_ERROR, DC_ALL ) << "render3d: SDL_CreateGPUShader failed for " << path <<
                                        ": " << SDL_GetError();
        }
        return raw;
    }
    DebugLog( D_INFO, DC_ALL ) << "render3d: no shipped artifact for " << basename <<
                               " matches device formats";
    return nullptr;
}

constexpr size_t FRAME_SLOT_COUNT = 2;

enum class frame_slot_state {
    empty,
    recording,
    in_flight,
    ready
};

struct frame_slot {
    SDL_GPUTexture *color_tex = nullptr;
    SDL_GPUTexture *hdr_tex = nullptr;
    SDL_GPUTexture *water_tex = nullptr;
    SDL_GPUTexture *emissive_tex = nullptr;
    SDL_GPUTexture *bounce_raw_tex = nullptr;
    std::array<SDL_GPUTexture *, 2> bounce_blur_tex{};
    std::array<std::array<SDL_GPUTexture *, 2>, BLOOM_LEVEL_COUNT> bloom_tex{};
    SDL_GPUTexture *depth_tex = nullptr;
    SDL_GPUTexture *ao_raw_tex = nullptr;
    SDL_GPUTexture *ao_tex = nullptr;
    SDL_GPUTexture *cloud_tex = nullptr; // baked low/high cloud coverage over the cloud plane
    SDL_GPUTexture *shadow_tex = nullptr;
    // Shadow map reuse: the key covers the light setup and the caster layout
    // this slot last rendered, so an unchanged scene skips the shadow pass.
    uint64_t shadow_key = 0;
    bool shadow_valid = false;
    SDL_GPUTexture *light_tex = nullptr;
    SDL_Texture *color_tex_sdl = nullptr;
    SDL_GPUTransferBuffer *light_tb = nullptr;
    SDL_GPUTexture *terrain_height_tex = nullptr;
    SDL_GPUTransferBuffer *terrain_height_tb = nullptr;
    uint64_t terrain_height_serial = 0;
    SDL_GPUTexture *terrain_grid_material_tex = nullptr;
    SDL_GPUTransferBuffer *terrain_grid_material_tb = nullptr;
    SDL_GPUBuffer *terrain_grid_ib = nullptr;
    size_t terrain_grid_ib_size = 0;
    SDL_GPUTransferBuffer *terrain_grid_index_tb = nullptr;
    size_t terrain_grid_index_tb_size = 0;
    // Terrain grid state behind this slot's material texture and index buffer:
    // the cell-set hash the index buffer holds, the cells whose bytes changed
    // since its last upload, which cells it has uploaded for the current grid
    // origin, and a full re-upload request after that origin moved.
    uint64_t terrain_grid_set_hash = 0;
    std::vector<Uint32> terrain_grid_pending;
    std::vector<uint8_t> terrain_grid_valid;
    bool terrain_grid_resync = true;
    SDL_GPUTexture *weather_mask_tex = nullptr;
    SDL_GPUTransferBuffer *weather_mask_tb = nullptr;
    uint64_t weather_mask_revision = 0;
    std::array<uint64_t, OVERMAP_LAYERS> light_generations{};
    bool light_tint = true;
    float light_vision_threshold = -1.0f;
    SDL_GPUBuffer *instance_vb = nullptr;
    size_t instance_vb_size = 0;
    SDL_GPUTransferBuffer *instance_tb = nullptr;
    size_t instance_tb_size = 0;
    std::unordered_map<SDL_Texture *, std::shared_ptr<SDL_Texture>> texture_owners;
    SDL_GPUFence *fence = nullptr;
    frame_slot_state state = frame_slot_state::empty;
    uint64_t serial = 0;
};

struct context {
    SDL_GPUDevice *device = nullptr; // owned by the SDL_Renderer
    SDL_GPUGraphicsPipeline *pipeline = nullptr;
    SDL_GPUGraphicsPipeline *pipeline_mrt = nullptr;
    // same pipeline with depth write OFF for MODE_FLATQUAD_DECAL (vehicle
    // decals): coplanar decals resolve by painter's order instead of z-fighting
    SDL_GPUGraphicsPipeline *pipeline_decal = nullptr;
    SDL_GPUGraphicsPipeline *pipeline_decal_mrt = nullptr;
    SDL_GPUGraphicsPipeline *shadow_pipeline = nullptr;
    SDL_GPUGraphicsPipeline *terrain_grid_pipeline = nullptr;
    SDL_GPUGraphicsPipeline *terrain_grid_pipeline_mrt = nullptr;
    SDL_GPUGraphicsPipeline *terrain_grid_prepass_pipeline = nullptr;
    SDL_GPUGraphicsPipeline *terrain_grid_shadow_pipeline = nullptr;
    SDL_GPUGraphicsPipeline *post_pipeline = nullptr;
    SDL_GPUGraphicsPipeline *post_bloom_pipeline = nullptr;
    SDL_GPUGraphicsPipeline *bloom_extract_pipeline = nullptr;
    SDL_GPUGraphicsPipeline *bloom_blur_pipeline = nullptr;
    SDL_GPUGraphicsPipeline *bounce_extract_pipeline = nullptr;
    SDL_GPUGraphicsPipeline *bounce_blur_pipeline = nullptr;
    SDL_GPUGraphicsPipeline *bounce_apply_pipeline = nullptr;
    SDL_GPUGraphicsPipeline *water_pipeline = nullptr;
    SDL_GPUGraphicsPipeline *precipitation_pipeline = nullptr;
    SDL_GPUGraphicsPipeline *prepass_pipeline = nullptr;
    SDL_GPUGraphicsPipeline *gtao_pipeline = nullptr;
    SDL_GPUGraphicsPipeline *ao_blur_pipeline = nullptr;
    SDL_GPUGraphicsPipeline *cloud_bake_pipeline = nullptr;
    // blends sprites whose alpha is visible opacity over the finished world
    SDL_GPUGraphicsPipeline *pipeline_translucent = nullptr;
    SDL_GPUGraphicsPipeline *sky_pipeline = nullptr; // far-depth background pass after the world
    SDL_GPUGraphicsPipeline *sky_mrt_pipeline = nullptr;
    cata_shader::shader tilt_shift_shader;
    cata_shader::render_state tilt_shift_state;
    SDL_GPUBuffer *cube_vb = nullptr;
    SDL_GPUBuffer *xquad_vb = nullptr;
    SDL_GPUBuffer *quad_vb = nullptr;
    SDL_GPUBuffer *flatquad_vb = nullptr;
    SDL_GPUSampler *sampler = nullptr;
    SDL_GPUSampler *shadow_sampler = nullptr;
    SDL_GPUSampler *linear_sampler = nullptr;
    SDL_GPUTexture *fallback_tex = nullptr; // 1x1 white, bound when a batch has no atlas
    std::array<frame_slot, FRAME_SLOT_COUNT> slots;
    int latest_ready = -1;
    uint64_t latest_ready_serial = 0;
    uint64_t next_serial = 1;
    // ASCII glyph atlas for sprite-less items (the curses-style fallback):
    // printable chars 32..126 in a 16-column grid, white on transparent
    SDL_Texture *glyph_tex = nullptr;
    int glyph_cell_w = 0;
    int glyph_cell_h = 0;
    int glyph_atlas_w = 0;
    int glyph_atlas_h = 0;
    // Procedural north-arc texture, rebuilt with the renderer.
    SDL_Texture *compass_tex = nullptr;
    int tex_w = 0;
    int tex_h = 0;

    void teardown();
};

context g_ctx;
frame_slot *g_recording_slot = nullptr;

// Bitwise comparison of one cell's material floats. Comparing the bytes keeps a
// NaN cell unchanged for as long as its bits still match the mirror.
bool terrain_grid_material_differs( const float *content, const float *mirror )
{
    static_assert( sizeof( float ) == sizeof( uint32_t ) );
    for( int i = 0; i < TERRAIN_GRID_MATERIAL_FLOATS; ++i ) {
        uint32_t lhs;
        uint32_t rhs;
        std::memcpy( &lhs, content + i, sizeof( lhs ) );
        std::memcpy( &rhs, mirror + i, sizeof( rhs ) );
        if( lhs != rhs ) {
            return true;
        }
    }
    return false;
}

// Records a cell whose material bytes the gather just wrote. The slot being
// recorded needs the bytes when they changed or when its texture never held
// this cell for the current grid origin; another slot needs them when they
// changed and it holds the older copy.
void terrain_grid_note_cell( const Uint32 cell )
{
    const size_t offset = static_cast<size_t>( cell ) * TERRAIN_GRID_MATERIAL_FLOATS;
    const float *content = g_terrain_grid.materials.data() + offset;
    float *mirror = g_terrain_grid.uploaded.data() + offset;
    const bool changed = terrain_grid_material_differs( content, mirror );
    if( changed ) {
        std::memcpy( mirror, content, TERRAIN_GRID_MATERIAL_FLOATS * sizeof( float ) );
    }
    for( frame_slot &slot : g_ctx.slots ) {
        const bool known = slot.terrain_grid_valid[cell] != 0;
        const bool needed = &slot == g_recording_slot ? ( changed || !known ) : ( changed && known );
        if( needed ) {
            slot.terrain_grid_pending.push_back( cell );
        }
    }
}

// Starts a gather for the given grid origin. A moved origin shifts every cell
// index, so the slots have to re-upload the whole active rectangle once.
void terrain_grid_begin_frame( const point_abs_ms &origin )
{
    for( frame_slot &slot : g_ctx.slots ) {
        if( slot.terrain_grid_valid.size() != TERRAIN_HEIGHT_SAMPLE_COUNT ) {
            slot.terrain_grid_valid.assign( TERRAIN_HEIGHT_SAMPLE_COUNT, 0 );
            slot.terrain_grid_resync = true;
        }
    }
    if( origin != g_terrain_grid.origin ) {
        g_terrain_grid.origin = origin;
        for( frame_slot &slot : g_ctx.slots ) {
            std::fill( slot.terrain_grid_valid.begin(), slot.terrain_grid_valid.end(), 0 );
            slot.terrain_grid_resync = true;
        }
    }
    g_terrain_grid.clear();
}

bool g_available = false;
SDL_Renderer *g_probed_renderer = nullptr;

// top-down orbit camera state (persisted across frames and turns)
float g_yaw = 0.78539816f;   // radians, 0 = +x (east)
float g_pitch = -0.96f;      // radians, negative = looking down
float g_cam_dist = 14.0f;    // orbit distance in meters
bool g_mouse_captured = false;
bool g_same_level_only = false;
// Hash of the creature tiles the last gather drew; part of the shadow map key
// so moving creatures still refresh their shadows.
uint64_t g_creature_caster_hash = 0;
bool g_cursor_dither_enabled = true;

// cached frame state for screen_to_tile + the hover preselection box
SDL_FRect g_dest = { 0.0f, 0.0f, 0.0f, 0.0f };
vec3 g_eye{ 0.0f, 0.0f, 0.0f };
vec3 g_basis_r{ 1.0f, 0.0f, 0.0f };
vec3 g_basis_u{ 0.0f, 1.0f, 0.0f };
vec3 g_basis_f{ 0.0f, 0.0f, 1.0f };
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

// Pointer-only redraw throttle. Every pointer motion over the 3D view asks for
// a full redraw; while nothing but the pointer has changed, one frame every
// 33 ms is enough for the hover highlight, and the frames skipped in between
// keep the input queue short so a key press is not stuck behind motion events.
constexpr Uint64 POINTER_REDRAW_INTERVAL_MS = 33;
struct pointer_redraw_state {
    point_abs_ms center;
    int center_z = 0;
    int width = 0;
    int height = 0;
    float yaw = 0.0f;
    float pitch = 0.0f;
    float dist = 0.0f;
    time_point turn;
    uint64_t map_revision = 0;
    uint64_t visibility = 0;
    uint64_t height_serial = 0;
    uint64_t memory_epoch = 0;
    bool captured = false;
    bool same_level_only = false;
    point mouse;
    Uint64 tick = 0;
    bool valid = false;
};
pointer_redraw_state g_pointer_redraw;

// Instance emission needs the undeformed level as well as the displaced world Z.
// Gather sets this around each tile; NaN means the emitted Z is already logical.
float g_emit_logical_z = std::numeric_limits<float>::quiet_NaN();
// Z-display modes hide upper levels only from color/camera depth. Their actual
// roofs, walls and objects must remain in the sun-shadow caster set.
bool g_shadow_only_gather = false;

float sample_terrain_height( const float x, const float y )
{
    if( !terrain_height_enabled() ) {
        return 0.0f;
    }
    const float gx = x - TERRAIN_HEIGHT_ORIGIN;
    const float gy = y - TERRAIN_HEIGHT_ORIGIN;
    // NOLINTNEXTLINE(cata-combine-locals-into-point)
    const int x0 = std::clamp( static_cast<int>( std::floor( gx ) ), 0, TERRAIN_HEIGHT_SIZE - 1 );
    const int y0 = std::clamp( static_cast<int>( std::floor( gy ) ), 0, TERRAIN_HEIGHT_SIZE - 1 );
    const int x1 = std::min( x0 + 1, TERRAIN_HEIGHT_SIZE - 1 );
    const int y1 = std::min( y0 + 1, TERRAIN_HEIGHT_SIZE - 1 );
    const float fx = std::clamp( gx - std::floor( gx ), 0.0f, 1.0f );
    const float fy = std::clamp( gy - std::floor( gy ), 0.0f, 1.0f );
    const auto at = [&]( const int sx, const int sy ) { // NOLINT(cata-xy)
        return g_terrain_height.samples[static_cast<size_t>( sy ) * TERRAIN_HEIGHT_SIZE + sx];
    };
    const float top = at( x0, y0 ) + ( at( x1, y0 ) - at( x0, y0 ) ) * fx;
    const float bottom = at( x0, y1 ) + ( at( x1, y1 ) - at( x0, y1 ) ) * fx;
    return top + ( bottom - top ) * fy;
}

float terrain_flat_height_at_grid( const int x, const int y ) // NOLINT(cata-xy)
{
    if( !terrain_height_enabled() || g_terrain_height.tile_heights.empty() ||
        x < 0 || y < 0 || x + 1 >= TERRAIN_HEIGHT_SIZE || y + 1 >= TERRAIN_HEIGHT_SIZE ) {
        return std::numeric_limits<float>::quiet_NaN();
    }
    return g_terrain_height.tile_heights[static_cast<size_t>( y ) * TERRAIN_HEIGHT_SIZE + x];
}

float terrain_grade_height_offset( const graded_surface &grade )
{
    constexpr double vertical_scale = LEVEL_HEIGHT / north_america::floor_height_m;
    return static_cast<float>( ( grade.centimetres / 100.0 - g_terrain_height.reference_m ) *
                               vertical_scale );
}

// CPU counterpart of the shader's display-height lookup. Ordinary tiles sample
// the same cell centre used to classify cliffs; cliff tiles and graded
// foundations are flat across their full footprint.
float terrain_display_height( const point_abs_ms &position )
{
    if( !terrain_height_enabled() ) {
        return 0.0f;
    }
    const point relative = position.raw() - g_terrain_height.origin.raw();
    const float flat = terrain_flat_height_at_grid( relative.x, relative.y );
    if( std::isfinite( flat ) ) {
        return flat;
    }
    return sample_terrain_height( static_cast<float>( relative.x + TERRAIN_HEIGHT_ORIGIN ) + 0.5f,
                                  static_cast<float>( relative.y + TERRAIN_HEIGHT_ORIGIN ) + 0.5f );
}

const float *terrain_grid_material( const int tx, const int ty ) // NOLINT(cata-xy)
{
    if( tx < 0 || ty < 0 || tx + 1 >= TERRAIN_HEIGHT_SIZE || ty + 1 >= TERRAIN_HEIGHT_SIZE ||
        g_terrain_grid.materials.size() !=
        TERRAIN_HEIGHT_SAMPLE_COUNT * TERRAIN_GRID_MATERIAL_FLOATS ) {
        return nullptr;
    }
    const size_t material = ( static_cast<size_t>( ty ) * TERRAIN_HEIGHT_SIZE + tx ) *
                            TERRAIN_GRID_MATERIAL_FLOATS;
    const float *data = g_terrain_grid.materials.data() + material;
    return data[14] > 0.5f ? data : nullptr;
}

float terrain_grid_center_height( const int tx, const int ty ) // NOLINT(cata-xy)
{
    // NOLINTNEXTLINE(cata-combine-locals-into-point)
    const int cx = std::clamp( tx, 0, TERRAIN_HEIGHT_SIZE - 2 );
    const int cy = std::clamp( ty, 0, TERRAIN_HEIGHT_SIZE - 2 );
    if( const float *data = terrain_grid_material( cx, cy ); data && data[13] > 0.5f ) {
        return data[12];
    }
    return sample_terrain_height( static_cast<float>( cx + TERRAIN_HEIGHT_ORIGIN ) + 0.5f,
                                  static_cast<float>( cy + TERRAIN_HEIGHT_ORIGIN ) + 0.5f );
}

// CPU counterpart of terrain_transport_height_at. Road elevations live at tile
// centres, so every shared edge receives the same height from either tile.
float sample_terrain_transport_height( const float x, const float y )
{
    const float gx = x - TERRAIN_HEIGHT_ORIGIN - 0.5f;
    const float gy = y - TERRAIN_HEIGHT_ORIGIN - 0.5f;
    // NOLINTNEXTLINE(cata-combine-locals-into-point)
    const int x0 = static_cast<int>( std::floor( gx ) );
    const int y0 = static_cast<int>( std::floor( gy ) );
    const float fx = gx - std::floor( gx );
    const float fy = gy - std::floor( gy );
    const float top = terrain_grid_center_height( x0, y0 ) * ( 1.0f - fx ) +
                      terrain_grid_center_height( x0 + 1, y0 ) * fx;
    const float bottom = terrain_grid_center_height( x0, y0 + 1 ) * ( 1.0f - fx ) +
                         terrain_grid_center_height( x0 + 1, y0 + 1 ) * fx;
    return top * ( 1.0f - fy ) + bottom * fy;
}

// NOLINTNEXTLINE(cata-xy)
float terrain_grid_surface_height( const int tx, const int ty,
                                   const float world_x,
                                   const float world_y )
{
    if( const float *data = terrain_grid_material( tx, ty ) ) {
        if( data[13] > TERRAIN_DISPLAY_TRANSPORT - 0.5f ) {
            return sample_terrain_transport_height( world_x, world_y );
        }
        if( data[13] > TERRAIN_DISPLAY_FLAT - 0.5f ) {
            return data[12];
        }
    }
    return sample_terrain_height( world_x, world_y );
}

float terrain_picking_flat_height( const int tx, const int ty ) // NOLINT(cata-xy)
{
    if( const float *data = terrain_grid_material( tx, ty ) ) {
        if( data[13] > TERRAIN_DISPLAY_TRANSPORT - 0.5f ) {
            return std::numeric_limits<float>::quiet_NaN();
        }
        if( data[13] > TERRAIN_DISPLAY_FLAT - 0.5f ) {
            return data[12];
        }
    }
    return terrain_flat_height_at_grid( tx, ty );
}

// CPU counterpart of the two rendered top triangles. The shared diagonal is
// (0,0)->(1,1), not the bilinear surface used to generate the corner samples.
// NOLINTNEXTLINE(cata-xy)
float sample_terrain_picking_height( const int tx, const int ty,
                                     const float local_x,
                                     const float local_y, const bool first_triangle )
{
    const float flat = terrain_picking_flat_height( tx, ty );
    if( std::isfinite( flat ) ) {
        return flat;
    }
    const auto at = [&]( const int x, const int y ) { // NOLINT(cata-xy)
        return terrain_grid_surface_height( tx, ty,
                                            static_cast<float>( tx + TERRAIN_HEIGHT_ORIGIN + x ),
                                            static_cast<float>( ty + TERRAIN_HEIGHT_ORIGIN + y ) );
    };
    const float h00 = at( 0, 0 );
    const float h10 = at( 1, 0 );
    const float h01 = at( 0, 1 );
    const float h11 = at( 1, 1 );
    const float fx = std::clamp( local_x, 0.0f, 1.0f );
    const float fy = std::clamp( local_y, 0.0f, 1.0f );
    if( first_triangle ) {
        return h00 + ( h10 - h00 ) * fx + ( h11 - h10 ) * fy;
    }
    return h00 + ( h11 - h01 ) * fx + ( h01 - h00 ) * fy;
}

float terrain_height_offset( const tripoint_abs_ms &position, const graded_surface *grade )
{
    if( !terrain_height_enabled() || position.z() < 0 ) {
        return 0.0f;
    }
    return grade ? terrain_grade_height_offset( *grade ) : terrain_display_height( position.xy() );
}

float terrain_height_offset( map &here, const tripoint_bub_ms &position )
{
    if( !terrain_height_enabled() || position.z() < 0 ) {
        return 0.0f;
    }
    const tripoint_bub_ms surface( position.xy(), 0 );
    if( const graded_surface *grade = here.get_surface_grade( surface ) ) {
        return terrain_grade_height_offset( *grade );
    }
    return terrain_display_height( here.get_abs( position ).xy() );
}

const graded_surface *terrain_grade_at( map &here, const tripoint_bub_ms &position )
{
    return terrain_height_enabled() && position.z() == 0 ? here.get_surface_grade( position ) : nullptr;
}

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

// P0 scaffolding: Release builds filter out D_INFO, so probe results go to a
// status file in the config dir for headless diagnosis.
void write_status( const std::string &msg )
{
    // append: keep the whole probe/draw trail for headless diagnosis
    const cata_path path = PATH_INFO::config_dir_path() / "render3d_status.txt";
    std::ofstream out( std::filesystem::path( path ), std::ios::app );
    out << msg << "\n";
}

bool profiling_enabled()
{
    static const bool enabled = std::getenv( "CATA_RENDER3D_PROFILE" ) != nullptr;
    return enabled;
}

Uint64 profile_ticks( const bool enabled )
{
    return enabled ? SDL_GetPerformanceCounter() : 0;
}

double profile_ms( const Uint64 begin, const Uint64 end )
{
    return static_cast<double>( end - begin ) * 1000.0 /
           static_cast<double>( SDL_GetPerformanceFrequency() );
}

struct frame_profile {
    uint64_t main_tiles = 0;
    uint64_t coarse_tiles = 0;
    uint64_t frustum_tiles = 0;
    uint64_t skipped_submaps = 0;
    uint64_t skipped_levels = 0;
    uint64_t creature_positions = 0;
    uint64_t skipped_submissions = 0;
    uint64_t sprite_cache_hits = 0;
    uint64_t orientation_cache_hits = 0;
    uint64_t instances = 0;
    uint64_t segments = 0;
    uint64_t upload_bytes = 0;
    uint64_t far_columns = 0;
    uint64_t far_submaps = 0;
    uint64_t far_tiles = 0;
    uint64_t far_los_calls = 0;
    uint64_t far_los_hits = 0;
    uint64_t far_instances = 0;
    uint64_t far_pending = 0;
    uint64_t far_cache_size = 0;
    // Rare far-source events, counted per frame and reported as window totals.
    uint64_t far_omt = 0;
    uint64_t far_disk = 0;
    uint64_t far_block_evict = 0;
    uint64_t far_sidecar = 0;
    uint64_t far_sidecar_write = 0;
    uint64_t far_block_gen = 0;
    uint64_t far_block_skip = 0;
    uint64_t height_rebuilds = 0;
    uint64_t height_upload_bytes = 0;
    uint64_t height_instances = 0;
    uint64_t grid_indices = 0;
    uint64_t grid_upload_bytes = 0;
    double height_build_ms = 0.0;
    double far_source_ms = 0.0;
    double far_ms = 0.0;
    double memory_ms = 0.0;
    double gather_ms = 0.0;
    double assembly_ms = 0.0;
    double upload_ms = 0.0;
    double record_ms = 0.0;
    double wait_ms = 0.0;
    double composite_ms = 0.0;
    double grid_ms = 0.0;
    double total_ms = 0.0;
    // Worst single frame of the window, for hitches an average hides.
    double far_omt_ms = 0.0;
    double far_omt_max_ms = 0.0;
    double far_max_ms = 0.0;
    double total_max_ms = 0.0;
    // Milliseconds since the view centre last moved, sampled by the far pass.
    double far_idle_ms = 0.0;

    void add( const frame_profile &other ) {
        main_tiles += other.main_tiles;
        coarse_tiles += other.coarse_tiles;
        frustum_tiles += other.frustum_tiles;
        skipped_submaps += other.skipped_submaps;
        skipped_levels += other.skipped_levels;
        creature_positions += other.creature_positions;
        skipped_submissions += other.skipped_submissions;
        sprite_cache_hits += other.sprite_cache_hits;
        orientation_cache_hits += other.orientation_cache_hits;
        instances += other.instances;
        segments += other.segments;
        upload_bytes += other.upload_bytes;
        far_columns += other.far_columns;
        far_submaps += other.far_submaps;
        far_tiles += other.far_tiles;
        far_los_calls += other.far_los_calls;
        far_los_hits += other.far_los_hits;
        far_instances += other.far_instances;
        far_pending += other.far_pending;
        far_cache_size += other.far_cache_size;
        far_omt += other.far_omt;
        far_disk += other.far_disk;
        far_block_evict += other.far_block_evict;
        far_sidecar += other.far_sidecar;
        far_sidecar_write += other.far_sidecar_write;
        far_block_gen += other.far_block_gen;
        far_block_skip += other.far_block_skip;
        height_rebuilds += other.height_rebuilds;
        height_upload_bytes += other.height_upload_bytes;
        height_instances += other.height_instances;
        grid_indices += other.grid_indices;
        grid_upload_bytes += other.grid_upload_bytes;
        height_build_ms += other.height_build_ms;
        far_source_ms += other.far_source_ms;
        far_ms += other.far_ms;
        memory_ms += other.memory_ms;
        gather_ms += other.gather_ms;
        assembly_ms += other.assembly_ms;
        upload_ms += other.upload_ms;
        record_ms += other.record_ms;
        wait_ms += other.wait_ms;
        composite_ms += other.composite_ms;
        grid_ms += other.grid_ms;
        total_ms += other.total_ms;
        far_omt_ms += other.far_omt_ms;
        far_omt_max_ms = std::max( far_omt_max_ms, other.far_omt_max_ms );
        far_max_ms = std::max( far_max_ms, other.far_max_ms );
        total_max_ms = std::max( total_max_ms, other.total_max_ms );
        far_idle_ms += other.far_idle_ms;
    }
};

frame_profile g_profile;

void publish_profile( const frame_profile &frame )
{
    if( !profiling_enabled() ) {
        return;
    }
    static frame_profile total;
    static int frames = 0;
    total.add( frame );
    ++frames;
    if( frames < 120 ) {
        return;
    }
    const int sample_count = frames;
    const auto avg = [sample_count]( const auto value ) {
        return static_cast<double>( value ) / sample_count;
    };
    std::ostringstream out;
    out.precision( 3 );
    out << std::fixed
        << "profile 120f: total=" << avg( total.total_ms )
        << "ms memory=" << avg( total.memory_ms )
        << " gather=" << avg( total.gather_ms )
        << " assembly=" << avg( total.assembly_ms )
        << " upload=" << avg( total.upload_ms )
        << " record=" << avg( total.record_ms )
        << " wait=" << avg( total.wait_ms )
        << " composite=" << avg( total.composite_ms )
        << " grid=" << avg( total.grid_ms )
        << " | tiles=" << avg( total.main_tiles )
        << " coarse_skip=" << avg( total.coarse_tiles )
        << " frustum_skip=" << avg( total.frustum_tiles )
        << " skipped_sm=" << avg( total.skipped_submaps )
        << " skipped_z=" << avg( total.skipped_levels )
        << " creatures=" << avg( total.creature_positions )
        << " skipped_submit=" << avg( total.skipped_submissions )
        << " sprite_hits=" << avg( total.sprite_cache_hits )
        << " orientation_hits=" << avg( total.orientation_cache_hits )
        << " instances=" << avg( total.instances )
        << " segments=" << avg( total.segments )
        << " upload_KiB=" << avg( total.upload_bytes ) / 1024.0
        << " | far=" << avg( total.far_ms )
        << "ms far_cols=" << avg( total.far_columns )
        << " far_sm=" << avg( total.far_submaps )
        << " far_tiles=" << avg( total.far_tiles )
        << " far_los=" << avg( total.far_los_calls )
        << " far_los_hits=" << avg( total.far_los_hits )
        << " far_instances=" << avg( total.far_instances )
        << " far_source=" << avg( total.far_source_ms )
        << "ms far_queue=" << avg( total.far_pending )
        << " far_cache=" << avg( total.far_cache_size )
        << " far_omt=" << total.far_omt << "/" << sample_count
        << " far_omt_ms=" << avg( total.far_omt_ms )
        << " far_omt_max=" << total.far_omt_max_ms
        << "ms far_disk=" << total.far_disk << "/" << sample_count
        << " far_block_gen=" << avg( total.far_block_gen )
        << " far_block_evict=" << total.far_block_evict << "/" << sample_count
        << " far_block_skip=" << avg( total.far_block_skip )
        << " far_sidecar=" << total.far_sidecar << "/" << sample_count
        << " far_sidecar_write=" << total.far_sidecar_write << "/" << sample_count
        << " far_idle=" << avg( total.far_idle_ms )
        << "ms far_max=" << total.far_max_ms
        << "ms total_max=" << total.total_max_ms
        << "ms"
        << " | height_build=" << avg( total.height_build_ms )
        << "ms height_rebuilds=" << avg( total.height_rebuilds )
        << " height_upload_KiB=" << avg( total.height_upload_bytes ) / 1024.0
        << " height_instances=" << avg( total.height_instances )
        << " grid_indices=" << avg( total.grid_indices )
        << " grid_upload_KiB=" << avg( total.grid_upload_bytes ) / 1024.0;
    write_status( out.str() );
    total = frame_profile{};
    frames = 0;
}

// The bilinear surface inside one overmap tile is a pure function of that
// tile, so its corner heights in metres are cached. A view move only fills the
// newly exposed tiles; the rebuild then just re-applies the reference offset.
constexpr int TERRAIN_HEIGHT_OMT_SPAN_X = SEEX * 2;
constexpr int TERRAIN_HEIGHT_OMT_SPAN_Y = SEEY * 2;
constexpr int TERRAIN_HEIGHT_OMT_CORNERS_X = TERRAIN_HEIGHT_OMT_SPAN_X + 1;
constexpr int TERRAIN_HEIGHT_OMT_CORNERS_Y = TERRAIN_HEIGHT_OMT_SPAN_Y + 1;

struct terrain_height_omt {
    std::array<double, TERRAIN_HEIGHT_OMT_CORNERS_X *TERRAIN_HEIGHT_OMT_CORNERS_Y> metres {};
};

std::unordered_map<point_abs_omt, terrain_height_omt> &terrain_height_omt_cache()
{
    static std::unordered_map<point_abs_omt, terrain_height_omt> cache;
    return cache;
}

const terrain_height_omt &terrain_height_omt_block( const point_abs_omt &tile )
{
    std::unordered_map<point_abs_omt, terrain_height_omt> &cache = terrain_height_omt_cache();
    const auto it = cache.find( tile );
    if( it != cache.end() ) {
        return it->second;
    }
    constexpr size_t max_entries = 4096;
    if( cache.size() >= max_entries ) {
        cache.clear();
    }
    const point_abs_ms start = project_to<coords::ms>( tile );
    const double h00 = north_america::surface_elevation( start );
    const double h10 = north_america::surface_elevation( start + point( TERRAIN_HEIGHT_OMT_SPAN_X,
                       0 ) );
    const double h01 = north_america::surface_elevation( start + point( 0,
                       TERRAIN_HEIGHT_OMT_SPAN_Y ) );
    const double h11 = north_america::surface_elevation(
                           start + point( TERRAIN_HEIGHT_OMT_SPAN_X, TERRAIN_HEIGHT_OMT_SPAN_Y ) );
    terrain_height_omt block;
    for( int y = 0; y <= TERRAIN_HEIGHT_OMT_SPAN_Y; ++y ) {
        const double fy = static_cast<double>( y ) / TERRAIN_HEIGHT_OMT_SPAN_Y;
        for( int x = 0; x <= TERRAIN_HEIGHT_OMT_SPAN_X; ++x ) {
            const double fx = static_cast<double>( x ) / TERRAIN_HEIGHT_OMT_SPAN_X;
            const double top = h00 + ( h10 - h00 ) * fx;
            const double bottom = h01 + ( h11 - h01 ) * fx;
            block.metres[static_cast<size_t>( y ) * TERRAIN_HEIGHT_OMT_CORNERS_X + x] =
                top + ( bottom - top ) * fy;
        }
    }
    return cache.emplace( tile, block ).first->second;
}

void prepare_terrain_height( map &here, const tripoint_bub_ms &center )
{
    const tripoint_abs_ms center_abs = here.get_abs( center );
    const WORLD *world = world_generator ? world_generator->active_world : nullptr;
    const std::string dimension = g ? g->get_dimension_prefix().str() : std::string();
    const bool requested = get_option<bool>( "RENDER3D_TERRAIN_HEIGHT" ) &&
                           north_america::elevation_active();
    g_terrain_height.center_z = center.z();
    if( requested == g_terrain_height.enabled && world == g_terrain_height.world &&
        dimension == g_terrain_height.dimension && center_abs.xy() == g_terrain_height.center &&
        ( !requested || g_terrain_height.valid ) ) {
        return;
    }

    const bool profile = profiling_enabled();
    const Uint64 begin = profile_ticks( profile );
    if( world != g_terrain_height.world || dimension != g_terrain_height.dimension || !requested ) {
        terrain_height_omt_cache().clear();
    }
    g_terrain_height.enabled = requested;
    g_terrain_height.valid = false;
    g_terrain_height.world = world;
    g_terrain_height.dimension = dimension;
    g_terrain_height.center = center_abs.xy();
    g_terrain_height.center_z = center.z();
    ++g_terrain_height.serial;
    ++g_profile.height_rebuilds;
    if( !requested ) {
        g_terrain_height.samples.clear();
        g_terrain_height.tile_heights.clear();
        g_terrain_height.min_z = 0.0f;
        g_terrain_height.max_z = 0.0f;
        g_profile.height_build_ms = profile_ms( begin, profile_ticks( true ) );
        return;
    }

    constexpr double vertical_scale = LEVEL_HEIGHT / north_america::floor_height_m;
    g_terrain_height.reference_m = north_america::surface_elevation( center_abs.xy() );
    g_terrain_height.origin = center_abs.xy() + point( TERRAIN_HEIGHT_ORIGIN, TERRAIN_HEIGHT_ORIGIN );
    g_terrain_height.samples.resize( TERRAIN_HEIGHT_SAMPLE_COUNT );
    g_terrain_height.min_z = std::numeric_limits<float>::max();
    g_terrain_height.max_z = std::numeric_limits<float>::lowest();

    const point_abs_ms last = g_terrain_height.origin + point( TERRAIN_HEIGHT_SIZE - 1,
                              TERRAIN_HEIGHT_SIZE - 1 );
    const point_abs_omt first_omt = project_to<coords::omt>( g_terrain_height.origin );
    const point_abs_omt last_omt = project_to<coords::omt>( last );
    for( int omt_y = first_omt.y(); omt_y <= last_omt.y(); ++omt_y ) {
        for( int omt_x = first_omt.x(); omt_x <= last_omt.x(); ++omt_x ) {
            const point_abs_omt tile( omt_x, omt_y );
            const point_abs_ms start = project_to<coords::ms>( tile );
            const terrain_height_omt &block = terrain_height_omt_block( tile );
            for( int y = 0; y <= TERRAIN_HEIGHT_OMT_SPAN_Y; ++y ) {
                for( int x = 0; x <= TERRAIN_HEIGHT_OMT_SPAN_X; ++x ) {
                    const point relative = start.raw() + point( x, y ) - g_terrain_height.origin.raw();
                    if( relative.x < 0 || relative.y < 0 || relative.x >= TERRAIN_HEIGHT_SIZE ||
                        relative.y >= TERRAIN_HEIGHT_SIZE ) {
                        continue;
                    }
                    const double metres =
                        block.metres[static_cast<size_t>( y ) * TERRAIN_HEIGHT_OMT_CORNERS_X + x];
                    const float height = static_cast<float>( ( metres - g_terrain_height.reference_m ) *
                                         vertical_scale );
                    g_terrain_height.samples[static_cast<size_t>( relative.y ) * TERRAIN_HEIGHT_SIZE +
                                                                  relative.x] = height;
                    g_terrain_height.min_z = std::min( g_terrain_height.min_z, height );
                    g_terrain_height.max_z = std::max( g_terrain_height.max_z, height );
                }
            }
        }
    }

    g_terrain_height.tile_heights.assign( TERRAIN_HEIGHT_SAMPLE_COUNT,
                                          std::numeric_limits<float>::quiet_NaN() );
    // One centre evaluation per tile, reused by the four neighbour comparisons.
    std::vector<float> &tile_centers = g_terrain_height.tile_centers;
    tile_centers.assign( TERRAIN_HEIGHT_SAMPLE_COUNT, 0.0f );
    for( int y = 0; y + 1 < TERRAIN_HEIGHT_SIZE; ++y ) {
        for( int x = 0; x + 1 < TERRAIN_HEIGHT_SIZE; ++x ) {
            const size_t i = static_cast<size_t>( y ) * TERRAIN_HEIGHT_SIZE + x;
            tile_centers[i] = 0.25f * ( g_terrain_height.samples[i] + g_terrain_height.samples[i + 1] +
                                        g_terrain_height.samples[i + TERRAIN_HEIGHT_SIZE] +
                                        g_terrain_height.samples[i + TERRAIN_HEIGHT_SIZE + 1] );
        }
    }
    for( int y = 0; y + 1 < TERRAIN_HEIGHT_SIZE; ++y ) {
        for( int x = 0; x + 1 < TERRAIN_HEIGHT_SIZE; ++x ) {
            const size_t i = static_cast<size_t>( y ) * TERRAIN_HEIGHT_SIZE + x;
            const float center_height = tile_centers[i];
            bool cliff = false;
            for( const point &step : four_cardinal_directions ) {
                const point n = point( x, y ) + step;
                if( n.x < 0 || n.y < 0 || n.x + 1 >= TERRAIN_HEIGHT_SIZE ||
                    n.y + 1 >= TERRAIN_HEIGHT_SIZE ) {
                    continue;
                }
                const float neighbor_height =
                    tile_centers[static_cast<size_t>( n.y ) * TERRAIN_HEIGHT_SIZE + n.x];
                cliff = cliff || std::abs( center_height - neighbor_height ) >=
                        TERRAIN_CLIFF_HEIGHT_DIFF;
            }
            if( cliff ) {
                g_terrain_height.tile_heights[i] = center_height;
            }
        }
    }
    g_terrain_height.valid = true;
    g_profile.height_build_ms = profile_ms( begin, profile_ticks( true ) );
}

bool upload_terrain_height( SDL_GPUCommandBuffer *cmd, frame_slot &slot )
{
    if( !terrain_height_enabled() ) {
        return true;
    }
    if( !slot.terrain_height_tex || !slot.terrain_height_tb ) {
        return false;
    }
    if( slot.terrain_height_serial == g_terrain_height.serial ) {
        return true;
    }
    void *mapped = SDL_MapGPUTransferBuffer( g_ctx.device, slot.terrain_height_tb, false );
    if( !mapped ) {
        return false;
    }
    std::memcpy( mapped, g_terrain_height.samples.data(), TERRAIN_HEIGHT_BYTES );
    SDL_GPUCopyPass *copy = SDL_BeginGPUCopyPass( cmd );
    if( !copy ) {
        SDL_UnmapGPUTransferBuffer( g_ctx.device, slot.terrain_height_tb );
        return false;
    }
    SDL_GPUTextureTransferInfo src{};
    src.transfer_buffer = slot.terrain_height_tb;
    src.pixels_per_row = TERRAIN_HEIGHT_SIZE;
    src.rows_per_layer = TERRAIN_HEIGHT_SIZE;
    SDL_GPUTextureRegion dst{};
    dst.texture = slot.terrain_height_tex;
    dst.w = TERRAIN_HEIGHT_SIZE;
    dst.h = TERRAIN_HEIGHT_SIZE;
    dst.d = 1;
    SDL_UploadToGPUTexture( copy, &src, &dst, false );
    SDL_EndGPUCopyPass( copy );
    SDL_UnmapGPUTransferBuffer( g_ctx.device, slot.terrain_height_tb );
    slot.terrain_height_serial = g_terrain_height.serial;
    g_profile.height_upload_bytes += TERRAIN_HEIGHT_BYTES;
    return true;
}

void bind_terrain_height_vertex( SDL_GPURenderPass *pass, frame_slot &slot )
{
    std::array<SDL_GPUTextureSamplerBinding, 2> bindings{};
    bindings[0].texture = slot.terrain_height_tex ? slot.terrain_height_tex : g_ctx.fallback_tex;
    bindings[0].sampler = g_ctx.sampler;
    bindings[1].texture = slot.terrain_grid_material_tex ? slot.terrain_grid_material_tex :
                          g_ctx.fallback_tex;
    bindings[1].sampler = g_ctx.sampler;
    SDL_BindGPUVertexSamplers( pass, 0, bindings.data(), bindings.size() );
}

bool upload_terrain_grid( SDL_GPUCommandBuffer *cmd, frame_slot &slot,
                          const std::vector<Uint32> &indices )
{
    if( g_terrain_grid.cells.empty() ) {
        return true;
    }
    const bool has_indices = !indices.empty();
    if( !slot.terrain_grid_material_tex ) {
        SDL_GPUTextureCreateInfo ci{};
        ci.type = SDL_GPU_TEXTURETYPE_2D;
        ci.format = SDL_GPU_TEXTUREFORMAT_R32G32B32A32_FLOAT;
        ci.usage = SDL_GPU_TEXTUREUSAGE_SAMPLER;
        ci.width = TERRAIN_HEIGHT_SIZE * 5;
        ci.height = TERRAIN_HEIGHT_SIZE;
        ci.layer_count_or_depth = 1;
        ci.num_levels = 1;
        ci.sample_count = SDL_GPU_SAMPLECOUNT_1;
        slot.terrain_grid_material_tex = SDL_CreateGPUTexture( g_ctx.device, &ci );
    }
    if( !slot.terrain_grid_material_tb ) {
        SDL_GPUTransferBufferCreateInfo ti{};
        ti.usage = SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD;
        ti.size = TERRAIN_GRID_MATERIAL_BYTES;
        slot.terrain_grid_material_tb = SDL_CreateGPUTransferBuffer( g_ctx.device, &ti );
    }
    const size_t index_bytes = indices.size() * sizeof( Uint32 );
    if( index_bytes > slot.terrain_grid_ib_size ) {
        if( slot.terrain_grid_ib ) {
            SDL_ReleaseGPUBuffer( g_ctx.device, slot.terrain_grid_ib );
            slot.terrain_grid_ib = nullptr;
            slot.terrain_grid_ib_size = 0;
        }
        size_t new_size = 64 * 1024;
        while( new_size < index_bytes ) {
            new_size *= 2;
        }
        SDL_GPUBufferCreateInfo bi{};
        bi.usage = SDL_GPU_BUFFERUSAGE_INDEX;
        bi.size = static_cast<Uint32>( new_size );
        slot.terrain_grid_ib = SDL_CreateGPUBuffer( g_ctx.device, &bi );
        slot.terrain_grid_ib_size = slot.terrain_grid_ib ? new_size : 0;
    }
    if( index_bytes > slot.terrain_grid_index_tb_size ) {
        if( slot.terrain_grid_index_tb ) {
            SDL_ReleaseGPUTransferBuffer( g_ctx.device, slot.terrain_grid_index_tb );
            slot.terrain_grid_index_tb = nullptr;
            slot.terrain_grid_index_tb_size = 0;
        }
        size_t new_size = 64 * 1024;
        while( new_size < index_bytes ) {
            new_size *= 2;
        }
        SDL_GPUTransferBufferCreateInfo ti{};
        ti.usage = SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD;
        ti.size = static_cast<Uint32>( new_size );
        slot.terrain_grid_index_tb = SDL_CreateGPUTransferBuffer( g_ctx.device, &ti );
        slot.terrain_grid_index_tb_size = slot.terrain_grid_index_tb ? new_size : 0;
    }
    if( !slot.terrain_grid_material_tex || !slot.terrain_grid_material_tb ||
        ( has_indices && ( !slot.terrain_grid_ib || !slot.terrain_grid_index_tb ) ) ) {
        return false;
    }
    // After the grid origin moved this slot re-uploads the whole active
    // rectangle. Otherwise it uploads only the cells whose bytes changed since
    // its last upload, and the index buffer only when the cell set changed.
    const bool resync = slot.terrain_grid_resync;
    const bool indices_changed = slot.terrain_grid_set_hash != g_terrain_grid.hash;
    const bool materials_changed = resync || !slot.terrain_grid_pending.empty();
    const bool upload_indices = has_indices && indices_changed;
    if( !materials_changed && !upload_indices ) {
        return true;
    }
    auto *material = materials_changed ? static_cast<char *>( SDL_MapGPUTransferBuffer( g_ctx.device,
                     slot.terrain_grid_material_tb, false ) ) : nullptr;
    auto *index_data = upload_indices ? static_cast<char *>( SDL_MapGPUTransferBuffer( g_ctx.device,
                       slot.terrain_grid_index_tb, false ) ) : nullptr;
    if( ( materials_changed && !material ) || ( upload_indices && !index_data ) ) {
        if( material ) {
            SDL_UnmapGPUTransferBuffer( g_ctx.device, slot.terrain_grid_material_tb );
        }
        if( index_data ) {
            SDL_UnmapGPUTransferBuffer( g_ctx.device, slot.terrain_grid_index_tb );
        }
        return false;
    }
    // Runs of changed cells inside one row, uploaded as separate regions.
    struct grid_run {
        Uint32 first;
        Uint32 count;
    };
    static std::vector<grid_run> runs;
    runs.clear();
    size_t material_bytes = 0;
    const int width = g_terrain_grid.max_x - g_terrain_grid.min_x + 1;
    const int height = g_terrain_grid.max_y - g_terrain_grid.min_y + 1;
    if( resync ) {
        for( int y = 0; y < height; ++y ) {
            const size_t floats = ( static_cast<size_t>( g_terrain_grid.min_y + y ) * TERRAIN_HEIGHT_SIZE +
                                    g_terrain_grid.min_x ) * TERRAIN_GRID_MATERIAL_FLOATS;
            const size_t bytes = static_cast<size_t>( width ) * TERRAIN_GRID_MATERIAL_FLOATS * sizeof( float );
            std::memcpy( material + floats * sizeof( float ), g_terrain_grid.materials.data() + floats, bytes );
            material_bytes += bytes;
        }
    } else if( materials_changed ) {
        std::vector<Uint32> &pending = slot.terrain_grid_pending;
        std::sort( pending.begin(), pending.end() );
        pending.erase( std::unique( pending.begin(), pending.end() ), pending.end() );
        for( size_t i = 0; i < pending.size(); ) {
            size_t j = i + 1;
            while( j < pending.size() && pending[j] == pending[j - 1] + 1 ) {
                ++j;
            }
            const size_t floats = static_cast<size_t>( pending[i] ) * TERRAIN_GRID_MATERIAL_FLOATS;
            const size_t bytes = ( j - i ) * TERRAIN_GRID_MATERIAL_FLOATS * sizeof( float );
            std::memcpy( material + floats * sizeof( float ), g_terrain_grid.materials.data() + floats, bytes );
            material_bytes += bytes;
            runs.push_back( { pending[i], static_cast<Uint32>( j - i ) } );
            i = j;
        }
    }
    if( upload_indices ) {
        std::memcpy( index_data, indices.data(), index_bytes );
    }

    SDL_GPUCopyPass *copy = SDL_BeginGPUCopyPass( cmd );
    if( !copy ) {
        if( material ) {
            SDL_UnmapGPUTransferBuffer( g_ctx.device, slot.terrain_grid_material_tb );
        }
        if( index_data ) {
            SDL_UnmapGPUTransferBuffer( g_ctx.device, slot.terrain_grid_index_tb );
        }
        return false;
    }
    if( resync ) {
        const size_t material_offset = ( static_cast<size_t>( g_terrain_grid.min_y ) * TERRAIN_HEIGHT_SIZE +
                                         g_terrain_grid.min_x ) * TERRAIN_GRID_MATERIAL_FLOATS * sizeof( float );
        SDL_GPUTextureTransferInfo material_src{};
        material_src.transfer_buffer = slot.terrain_grid_material_tb;
        material_src.offset = static_cast<Uint32>( material_offset );
        material_src.pixels_per_row = TERRAIN_HEIGHT_SIZE * 5;
        material_src.rows_per_layer = TERRAIN_HEIGHT_SIZE;
        SDL_GPUTextureRegion material_dst{};
        material_dst.texture = slot.terrain_grid_material_tex;
        material_dst.x = g_terrain_grid.min_x * 5;
        material_dst.y = g_terrain_grid.min_y;
        material_dst.w = width * 5;
        material_dst.h = height;
        material_dst.d = 1;
        SDL_UploadToGPUTexture( copy, &material_src, &material_dst, false );
    } else {
        for( const grid_run &run : runs ) {
            SDL_GPUTextureTransferInfo run_src{};
            run_src.transfer_buffer = slot.terrain_grid_material_tb;
            run_src.offset = static_cast<Uint32>( static_cast<size_t>( run.first ) *
                                                  TERRAIN_GRID_MATERIAL_FLOATS * sizeof( float ) );
            run_src.pixels_per_row = run.count * 5;
            run_src.rows_per_layer = 1;
            SDL_GPUTextureRegion run_dst{};
            run_dst.texture = slot.terrain_grid_material_tex;
            run_dst.x = run.first % static_cast<Uint32>( TERRAIN_HEIGHT_SIZE ) * 5;
            run_dst.y = run.first / static_cast<Uint32>( TERRAIN_HEIGHT_SIZE );
            run_dst.w = run.count * 5;
            run_dst.h = 1;
            run_dst.d = 1;
            SDL_UploadToGPUTexture( copy, &run_src, &run_dst, false );
        }
    }
    if( upload_indices ) {
        SDL_GPUTransferBufferLocation index_src{};
        index_src.transfer_buffer = slot.terrain_grid_index_tb;
        SDL_GPUBufferRegion index_dst{};
        index_dst.buffer = slot.terrain_grid_ib;
        index_dst.size = static_cast<Uint32>( index_bytes );
        SDL_UploadToGPUBuffer( copy, &index_src, &index_dst, false );
    }
    SDL_EndGPUCopyPass( copy );
    if( material ) {
        SDL_UnmapGPUTransferBuffer( g_ctx.device, slot.terrain_grid_material_tb );
    }
    if( index_data ) {
        SDL_UnmapGPUTransferBuffer( g_ctx.device, slot.terrain_grid_index_tb );
    }
    if( resync ) {
        for( const Uint32 cell : g_terrain_grid.cells ) {
            slot.terrain_grid_valid[cell] = 1;
        }
    } else {
        for( const Uint32 cell : slot.terrain_grid_pending ) {
            slot.terrain_grid_valid[cell] = 1;
        }
    }
    slot.terrain_grid_pending.clear();
    slot.terrain_grid_resync = false;
    slot.terrain_grid_set_hash = g_terrain_grid.hash;
    g_profile.grid_upload_bytes += material_bytes + ( upload_indices ? index_bytes : 0 );
    return true;
}

void reset_frame_tracking()
{
    for( frame_slot &slot : g_ctx.slots ) {
        slot.state = frame_slot_state::empty;
        slot.serial = 0;
    }
    g_ctx.latest_ready = -1;
    g_ctx.latest_ready_serial = 0;
    // Keep serials monotonic across target reallocations: cached sprite lookups
    // use them to retain texture owners once per recording frame.
}

void poll_frame_slots()
{
    for( int i = 0; i < static_cast<int>( g_ctx.slots.size() ); ++i ) {
        frame_slot &slot = g_ctx.slots[i];
        if( slot.state != frame_slot_state::in_flight || !slot.fence ) {
            continue;
        }
        if( !SDL_QueryGPUFence( g_ctx.device, slot.fence ) ) {
            continue;
        }
        SDL_ReleaseGPUFence( g_ctx.device, slot.fence );
        slot.fence = nullptr;
        slot.texture_owners.clear();
        slot.state = frame_slot_state::ready;
        if( slot.serial >= g_ctx.latest_ready_serial ) {
            g_ctx.latest_ready = i;
            g_ctx.latest_ready_serial = slot.serial;
        }
    }
}

int begin_frame_slot()
{
    // Prefer a never-used/already-discarded slot, then an older completed one.
    // The newest completed slot stays intact for this frame's composite.
    for( int pass = 0; pass < 2; ++pass ) {
        for( int i = 0; i < static_cast<int>( g_ctx.slots.size() ); ++i ) {
            if( i == g_ctx.latest_ready ) {
                continue;
            }
            frame_slot &slot = g_ctx.slots[i];
            const bool available = pass == 0 ? slot.state == frame_slot_state::empty
                                   : slot.state == frame_slot_state::ready;
            if( available ) {
                slot.state = frame_slot_state::recording;
                slot.serial = g_ctx.next_serial++;
                return i;
            }
        }
    }
    return -1;
}

bool wait_for_frame_slot( const int index )
{
    if( index < 0 ) {
        return false;
    }
    frame_slot &slot = g_ctx.slots[index];
    if( slot.state != frame_slot_state::in_flight || !slot.fence ) {
        return slot.state == frame_slot_state::ready;
    }
    if( !SDL_WaitForGPUFences( g_ctx.device, true, &slot.fence, 1 ) ) {
        return false;
    }
    poll_frame_slots();
    return slot.state == frame_slot_state::ready;
}

void drain_frame_slots()
{
    if( g_ctx.device && !SDL_WaitForGPUIdle( g_ctx.device ) ) {
        write_status( "GPU idle wait failed during frame-slot drain: " +
                      std::string( SDL_GetError() ) );
    }
    for( frame_slot &slot : g_ctx.slots ) {
        slot.texture_owners.clear();
        if( slot.fence ) {
            SDL_ReleaseGPUFence( g_ctx.device, slot.fence );
            slot.fence = nullptr;
        }
    }
    g_recording_slot = nullptr;
    reset_frame_tracking();
}

bool composite_latest_frame( SDL_Renderer *renderer, const SDL_FRect &dest )
{
    if( g_ctx.latest_ready < 0 ) {
        return false;
    }
    frame_slot &slot = g_ctx.slots[g_ctx.latest_ready];
    if( slot.state != frame_slot_state::ready || !slot.color_tex_sdl ) {
        return false;
    }
    if( g_ctx.tilt_shift_state.is_valid() ) {
        if( !unbind_sprite_shader() ) {
            return false;
        }
        const std::array<float, 4> effect_params = {
            visual_effect_enabled( "RENDER3D_TILT_SHIFT" ) ? 1.0f : 0.0f, 0.0f, 0.0f, 0.0f
        };
        if( !SDL_SetGPURenderStateFragmentUniforms( g_ctx.tilt_shift_state.get(), 0,
                effect_params.data(), effect_params.size() * sizeof( float ) ) ) {
            display_buffer_scope_signal_recovery_required();
            return false;
        }
        if( !SDL_SetGPURenderState( renderer, g_ctx.tilt_shift_state.get() ) ) {
            display_buffer_scope_signal_recovery_required();
            return false;
        }
        const bool rendered = SDL_RenderTexture( renderer, slot.color_tex_sdl, nullptr, &dest );
        if( !SDL_SetGPURenderState( renderer, nullptr ) ) {
            display_buffer_scope_signal_recovery_required();
            return false;
        }
        return rendered;
    }
    return SDL_RenderTexture( renderer, slot.color_tex_sdl, nullptr, &dest );
}

void context::teardown()
{
    tilt_shift_state = {};
    tilt_shift_shader = {};
    if( device ) {
        drain_frame_slots();
        for( frame_slot &slot : slots ) {
            if( slot.color_tex_sdl ) {
                // The wrapper does not own the wrapped GPU texture.
                SDL_DestroyTexture( slot.color_tex_sdl );
                slot.color_tex_sdl = nullptr;
            }
            if( slot.color_tex ) {
                SDL_ReleaseGPUTexture( device, slot.color_tex );
                slot.color_tex = nullptr;
            }
            if( slot.hdr_tex ) {
                SDL_ReleaseGPUTexture( device, slot.hdr_tex );
                slot.hdr_tex = nullptr;
            }
            if( slot.water_tex ) {
                SDL_ReleaseGPUTexture( device, slot.water_tex );
                slot.water_tex = nullptr;
            }
            if( slot.emissive_tex ) {
                SDL_ReleaseGPUTexture( device, slot.emissive_tex );
                slot.emissive_tex = nullptr;
            }
            if( slot.cloud_tex ) {
                SDL_ReleaseGPUTexture( device, slot.cloud_tex );
                slot.cloud_tex = nullptr;
            }
            if( slot.bounce_raw_tex ) {
                SDL_ReleaseGPUTexture( device, slot.bounce_raw_tex );
                slot.bounce_raw_tex = nullptr;
            }
            for( SDL_GPUTexture *&bounce : slot.bounce_blur_tex ) {
                if( bounce ) {
                    SDL_ReleaseGPUTexture( device, bounce );
                    bounce = nullptr;
                }
            }
            for( auto &level : slot.bloom_tex ) {
                for( SDL_GPUTexture *&bloom : level ) {
                    if( bloom ) {
                        SDL_ReleaseGPUTexture( device, bloom );
                        bloom = nullptr;
                    }
                }
            }
            if( slot.depth_tex ) {
                SDL_ReleaseGPUTexture( device, slot.depth_tex );
                slot.depth_tex = nullptr;
            }
            if( slot.ao_raw_tex ) {
                SDL_ReleaseGPUTexture( device, slot.ao_raw_tex );
                slot.ao_raw_tex = nullptr;
            }
            if( slot.ao_tex ) {
                SDL_ReleaseGPUTexture( device, slot.ao_tex );
                slot.ao_tex = nullptr;
            }
            if( slot.shadow_tex ) {
                SDL_ReleaseGPUTexture( device, slot.shadow_tex );
                slot.shadow_tex = nullptr;
            }
            slot.shadow_valid = false;
            if( slot.light_tex ) {
                SDL_ReleaseGPUTexture( device, slot.light_tex );
                slot.light_tex = nullptr;
            }
            if( slot.light_tb ) {
                SDL_ReleaseGPUTransferBuffer( device, slot.light_tb );
                slot.light_tb = nullptr;
            }
            if( slot.terrain_height_tex ) {
                SDL_ReleaseGPUTexture( device, slot.terrain_height_tex );
                slot.terrain_height_tex = nullptr;
            }
            if( slot.terrain_height_tb ) {
                SDL_ReleaseGPUTransferBuffer( device, slot.terrain_height_tb );
                slot.terrain_height_tb = nullptr;
            }
            slot.terrain_height_serial = 0;
            if( slot.terrain_grid_material_tex ) {
                SDL_ReleaseGPUTexture( device, slot.terrain_grid_material_tex );
                slot.terrain_grid_material_tex = nullptr;
            }
            if( slot.terrain_grid_material_tb ) {
                SDL_ReleaseGPUTransferBuffer( device, slot.terrain_grid_material_tb );
                slot.terrain_grid_material_tb = nullptr;
            }
            if( slot.terrain_grid_ib ) {
                SDL_ReleaseGPUBuffer( device, slot.terrain_grid_ib );
                slot.terrain_grid_ib = nullptr;
                slot.terrain_grid_ib_size = 0;
            }
            if( slot.terrain_grid_index_tb ) {
                SDL_ReleaseGPUTransferBuffer( device, slot.terrain_grid_index_tb );
                slot.terrain_grid_index_tb = nullptr;
                slot.terrain_grid_index_tb_size = 0;
            }
            if( slot.weather_mask_tex ) {
                SDL_ReleaseGPUTexture( device, slot.weather_mask_tex );
                slot.weather_mask_tex = nullptr;
            }
            if( slot.weather_mask_tb ) {
                SDL_ReleaseGPUTransferBuffer( device, slot.weather_mask_tb );
                slot.weather_mask_tb = nullptr;
            }
            slot.terrain_grid_set_hash = 0;
            slot.terrain_grid_pending.clear();
            slot.terrain_grid_valid.clear();
            slot.terrain_grid_resync = true;
            slot.weather_mask_revision = 0;
            slot.light_generations.fill( std::numeric_limits<uint64_t>::max() );
            if( slot.instance_tb ) {
                SDL_ReleaseGPUTransferBuffer( device, slot.instance_tb );
                slot.instance_tb = nullptr;
                slot.instance_tb_size = 0;
            }
            if( slot.instance_vb ) {
                SDL_ReleaseGPUBuffer( device, slot.instance_vb );
                slot.instance_vb = nullptr;
                slot.instance_vb_size = 0;
            }
        }
        if( glyph_tex ) {
            SDL_DestroyTexture( glyph_tex );
            glyph_tex = nullptr;
        }
        if( compass_tex ) {
            SDL_DestroyTexture( compass_tex );
            compass_tex = nullptr;
        }
        if( fallback_tex ) {
            SDL_ReleaseGPUTexture( device, fallback_tex );
            fallback_tex = nullptr;
        }
        if( sampler ) {
            SDL_ReleaseGPUSampler( device, sampler );
            sampler = nullptr;
        }
        if( shadow_sampler ) {
            SDL_ReleaseGPUSampler( device, shadow_sampler );
            shadow_sampler = nullptr;
        }
        if( linear_sampler ) {
            SDL_ReleaseGPUSampler( device, linear_sampler );
            linear_sampler = nullptr;
        }
        if( cube_vb ) {
            SDL_ReleaseGPUBuffer( device, cube_vb );
            cube_vb = nullptr;
        }
        if( xquad_vb ) {
            SDL_ReleaseGPUBuffer( device, xquad_vb );
            xquad_vb = nullptr;
        }
        if( quad_vb ) {
            SDL_ReleaseGPUBuffer( device, quad_vb );
            quad_vb = nullptr;
        }
        if( flatquad_vb ) {
            SDL_ReleaseGPUBuffer( device, flatquad_vb );
            flatquad_vb = nullptr;
        }
        if( pipeline ) {
            SDL_ReleaseGPUGraphicsPipeline( device, pipeline );
            pipeline = nullptr;
        }
        if( pipeline_mrt ) {
            SDL_ReleaseGPUGraphicsPipeline( device, pipeline_mrt );
            pipeline_mrt = nullptr;
        }
        if( pipeline_decal ) {
            SDL_ReleaseGPUGraphicsPipeline( device, pipeline_decal );
            pipeline_decal = nullptr;
        }
        if( pipeline_decal_mrt ) {
            SDL_ReleaseGPUGraphicsPipeline( device, pipeline_decal_mrt );
            pipeline_decal_mrt = nullptr;
        }
        if( shadow_pipeline ) {
            SDL_ReleaseGPUGraphicsPipeline( device, shadow_pipeline );
            shadow_pipeline = nullptr;
        }
        if( terrain_grid_pipeline ) {
            SDL_ReleaseGPUGraphicsPipeline( device, terrain_grid_pipeline );
            terrain_grid_pipeline = nullptr;
        }
        if( terrain_grid_pipeline_mrt ) {
            SDL_ReleaseGPUGraphicsPipeline( device, terrain_grid_pipeline_mrt );
            terrain_grid_pipeline_mrt = nullptr;
        }
        if( terrain_grid_prepass_pipeline ) {
            SDL_ReleaseGPUGraphicsPipeline( device, terrain_grid_prepass_pipeline );
            terrain_grid_prepass_pipeline = nullptr;
        }
        if( terrain_grid_shadow_pipeline ) {
            SDL_ReleaseGPUGraphicsPipeline( device, terrain_grid_shadow_pipeline );
            terrain_grid_shadow_pipeline = nullptr;
        }
        if( post_pipeline ) {
            SDL_ReleaseGPUGraphicsPipeline( device, post_pipeline );
            post_pipeline = nullptr;
        }
        if( post_bloom_pipeline ) {
            SDL_ReleaseGPUGraphicsPipeline( device, post_bloom_pipeline );
            post_bloom_pipeline = nullptr;
        }
        if( bloom_extract_pipeline ) {
            SDL_ReleaseGPUGraphicsPipeline( device, bloom_extract_pipeline );
            bloom_extract_pipeline = nullptr;
        }
        if( bloom_blur_pipeline ) {
            SDL_ReleaseGPUGraphicsPipeline( device, bloom_blur_pipeline );
            bloom_blur_pipeline = nullptr;
        }
        if( bounce_extract_pipeline ) {
            SDL_ReleaseGPUGraphicsPipeline( device, bounce_extract_pipeline );
            bounce_extract_pipeline = nullptr;
        }
        if( bounce_blur_pipeline ) {
            SDL_ReleaseGPUGraphicsPipeline( device, bounce_blur_pipeline );
            bounce_blur_pipeline = nullptr;
        }
        if( bounce_apply_pipeline ) {
            SDL_ReleaseGPUGraphicsPipeline( device, bounce_apply_pipeline );
            bounce_apply_pipeline = nullptr;
        }
        if( water_pipeline ) {
            SDL_ReleaseGPUGraphicsPipeline( device, water_pipeline );
            water_pipeline = nullptr;
        }
        if( precipitation_pipeline ) {
            SDL_ReleaseGPUGraphicsPipeline( device, precipitation_pipeline );
            precipitation_pipeline = nullptr;
        }
        if( prepass_pipeline ) {
            SDL_ReleaseGPUGraphicsPipeline( device, prepass_pipeline );
            prepass_pipeline = nullptr;
        }
        if( gtao_pipeline ) {
            SDL_ReleaseGPUGraphicsPipeline( device, gtao_pipeline );
            gtao_pipeline = nullptr;
        }
        if( ao_blur_pipeline ) {
            SDL_ReleaseGPUGraphicsPipeline( device, ao_blur_pipeline );
            ao_blur_pipeline = nullptr;
        }
        if( cloud_bake_pipeline ) {
            SDL_ReleaseGPUGraphicsPipeline( device, cloud_bake_pipeline );
            cloud_bake_pipeline = nullptr;
        }
        if( pipeline_translucent ) {
            SDL_ReleaseGPUGraphicsPipeline( device, pipeline_translucent );
            pipeline_translucent = nullptr;
        }
        if( sky_pipeline ) {
            SDL_ReleaseGPUGraphicsPipeline( device, sky_pipeline );
            sky_pipeline = nullptr;
        }
        if( sky_mrt_pipeline ) {
            SDL_ReleaseGPUGraphicsPipeline( device, sky_mrt_pipeline );
            sky_mrt_pipeline = nullptr;
        }
    } else {
        reset_frame_tracking();
    }
    tex_w = 0;
    tex_h = 0;
    device = nullptr;
}

bool ensure_targets( SDL_Renderer *renderer, const int w, const int h )
{
    bool ready = g_ctx.tex_w == w && g_ctx.tex_h == h;
    if( ready ) {
        for( const frame_slot &slot : g_ctx.slots ) {
            ready = ready && slot.color_tex && slot.hdr_tex && slot.depth_tex && slot.color_tex_sdl &&
                    slot.terrain_height_tex && slot.terrain_height_tb;
        }
    }
    if( ready ) {
        return true;
    }

    // Resizing is rare and must not destroy a texture the renderer still reads.
    SDL_FlushRenderer( renderer );
    drain_frame_slots();
    for( frame_slot &slot : g_ctx.slots ) {
        if( slot.color_tex_sdl ) {
            SDL_DestroyTexture( slot.color_tex_sdl );
            slot.color_tex_sdl = nullptr;
        }
        if( slot.color_tex ) {
            SDL_ReleaseGPUTexture( g_ctx.device, slot.color_tex );
            slot.color_tex = nullptr;
        }
        if( slot.hdr_tex ) {
            SDL_ReleaseGPUTexture( g_ctx.device, slot.hdr_tex );
            slot.hdr_tex = nullptr;
        }
        if( slot.water_tex ) {
            SDL_ReleaseGPUTexture( g_ctx.device, slot.water_tex );
            slot.water_tex = nullptr;
        }
        if( slot.emissive_tex ) {
            SDL_ReleaseGPUTexture( g_ctx.device, slot.emissive_tex );
            slot.emissive_tex = nullptr;
        }
        if( slot.bounce_raw_tex ) {
            SDL_ReleaseGPUTexture( g_ctx.device, slot.bounce_raw_tex );
            slot.bounce_raw_tex = nullptr;
        }
        for( SDL_GPUTexture *&bounce : slot.bounce_blur_tex ) {
            if( bounce ) {
                SDL_ReleaseGPUTexture( g_ctx.device, bounce );
                bounce = nullptr;
            }
        }
        for( auto &level : slot.bloom_tex ) {
            for( SDL_GPUTexture *&bloom : level ) {
                if( bloom ) {
                    SDL_ReleaseGPUTexture( g_ctx.device, bloom );
                    bloom = nullptr;
                }
            }
        }
        if( slot.depth_tex ) {
            SDL_ReleaseGPUTexture( g_ctx.device, slot.depth_tex );
            slot.depth_tex = nullptr;
        }
        if( slot.ao_raw_tex ) {
            SDL_ReleaseGPUTexture( g_ctx.device, slot.ao_raw_tex );
            slot.ao_raw_tex = nullptr;
        }
        if( slot.ao_tex ) {
            SDL_ReleaseGPUTexture( g_ctx.device, slot.ao_tex );
            slot.ao_tex = nullptr;
        }
        if( slot.shadow_tex ) {
            SDL_ReleaseGPUTexture( g_ctx.device, slot.shadow_tex );
            slot.shadow_tex = nullptr;
        }
        slot.shadow_valid = false;
        if( slot.light_tex ) {
            SDL_ReleaseGPUTexture( g_ctx.device, slot.light_tex );
            slot.light_tex = nullptr;
        }
        if( slot.light_tb ) {
            SDL_ReleaseGPUTransferBuffer( g_ctx.device, slot.light_tb );
            slot.light_tb = nullptr;
        }
        if( slot.terrain_height_tex ) {
            SDL_ReleaseGPUTexture( g_ctx.device, slot.terrain_height_tex );
            slot.terrain_height_tex = nullptr;
        }
        if( slot.terrain_height_tb ) {
            SDL_ReleaseGPUTransferBuffer( g_ctx.device, slot.terrain_height_tb );
            slot.terrain_height_tb = nullptr;
        }
        slot.terrain_height_serial = 0;
        if( slot.terrain_grid_material_tex ) {
            SDL_ReleaseGPUTexture( g_ctx.device, slot.terrain_grid_material_tex );
            slot.terrain_grid_material_tex = nullptr;
        }
        if( slot.terrain_grid_material_tb ) {
            SDL_ReleaseGPUTransferBuffer( g_ctx.device, slot.terrain_grid_material_tb );
            slot.terrain_grid_material_tb = nullptr;
        }
        if( slot.terrain_grid_ib ) {
            SDL_ReleaseGPUBuffer( g_ctx.device, slot.terrain_grid_ib );
            slot.terrain_grid_ib = nullptr;
            slot.terrain_grid_ib_size = 0;
        }
        if( slot.terrain_grid_index_tb ) {
            SDL_ReleaseGPUTransferBuffer( g_ctx.device, slot.terrain_grid_index_tb );
            slot.terrain_grid_index_tb = nullptr;
            slot.terrain_grid_index_tb_size = 0;
        }
        if( slot.weather_mask_tex ) {
            SDL_ReleaseGPUTexture( g_ctx.device, slot.weather_mask_tex );
            slot.weather_mask_tex = nullptr;
        }
        if( slot.cloud_tex ) {
            SDL_ReleaseGPUTexture( g_ctx.device, slot.cloud_tex );
            slot.cloud_tex = nullptr;
        }
        if( slot.weather_mask_tb ) {
            SDL_ReleaseGPUTransferBuffer( g_ctx.device, slot.weather_mask_tb );
            slot.weather_mask_tb = nullptr;
        }
        slot.terrain_grid_set_hash = 0;
        slot.terrain_grid_pending.clear();
        slot.terrain_grid_valid.clear();
        slot.terrain_grid_resync = true;
        slot.weather_mask_revision = 0;
        slot.light_generations.fill( std::numeric_limits<uint64_t>::max() );
    }

    for( frame_slot &slot : g_ctx.slots ) {
        SDL_GPUTextureCreateInfo ci{};
        ci.type = SDL_GPU_TEXTURETYPE_2D;
        ci.format = SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM;
        ci.usage = SDL_GPU_TEXTUREUSAGE_COLOR_TARGET | SDL_GPU_TEXTUREUSAGE_SAMPLER;
        ci.width = static_cast<Uint32>( w );
        ci.height = static_cast<Uint32>( h );
        ci.layer_count_or_depth = 1;
        ci.num_levels = 1;
        ci.sample_count = SDL_GPU_SAMPLECOUNT_1;
        slot.color_tex = SDL_CreateGPUTexture( g_ctx.device, &ci );
        if( !slot.color_tex ) {
            write_status( "ensure_targets failed: color target: " + std::string( SDL_GetError() ) );
            DebugLog( D_ERROR, DC_ALL ) << "render3d: color target creation failed: " << SDL_GetError();
            return false;
        }

        ci.format = SDL_GPU_TEXTUREFORMAT_R16G16B16A16_FLOAT;
        slot.hdr_tex = SDL_CreateGPUTexture( g_ctx.device, &ci );
        if( !slot.hdr_tex ) {
            write_status( "ensure_targets failed: HDR color target: " + std::string( SDL_GetError() ) );
            DebugLog( D_ERROR, DC_ALL ) << "render3d: HDR color target creation failed: " << SDL_GetError();
            return false;
        }
        slot.emissive_tex = SDL_CreateGPUTexture( g_ctx.device, &ci );
        if( !slot.emissive_tex ) {
            write_status( "emissive target unavailable; Bloom and water disabled" );
        }
        slot.water_tex = SDL_CreateGPUTexture( g_ctx.device, &ci );
        if( !slot.water_tex ) {
            write_status( "water target unavailable; water reflections disabled" );
        }

        ci.format = SDL_GPU_TEXTUREFORMAT_D32_FLOAT;
        ci.usage = SDL_GPU_TEXTUREUSAGE_DEPTH_STENCIL_TARGET | SDL_GPU_TEXTUREUSAGE_SAMPLER;
        slot.depth_tex = SDL_CreateGPUTexture( g_ctx.device, &ci );
        if( !slot.depth_tex ) {
            write_status( "ensure_targets failed: depth target: " + std::string( SDL_GetError() ) );
            DebugLog( D_ERROR, DC_ALL ) << "render3d: depth target creation failed: " << SDL_GetError();
            return false;
        }

        ci.width = SHADOW_MAP_SIZE;
        ci.height = SHADOW_MAP_SIZE;
        ci.usage = SDL_GPU_TEXTUREUSAGE_DEPTH_STENCIL_TARGET | SDL_GPU_TEXTUREUSAGE_SAMPLER;
        slot.shadow_tex = SDL_CreateGPUTexture( g_ctx.device, &ci );
        if( !slot.shadow_tex ) {
            write_status( "shadow map unavailable: " + std::string( SDL_GetError() ) );
        }

        ci.format = SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM;
        ci.usage = SDL_GPU_TEXTUREUSAGE_SAMPLER;
        ci.width = LIGHT_TEXTURE_WIDTH;
        ci.height = LIGHT_TEXTURE_HEIGHT;
        slot.light_tex = SDL_CreateGPUTexture( g_ctx.device, &ci );
        SDL_GPUTransferBufferCreateInfo light_ti{};
        light_ti.usage = SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD;
        light_ti.size = static_cast<Uint32>( LIGHT_LAYER_BYTES * OVERMAP_LAYERS );
        slot.light_tb = SDL_CreateGPUTransferBuffer( g_ctx.device, &light_ti );
        if( !slot.light_tex || !slot.light_tb ) {
            write_status( "colored-light texture unavailable; using white light hue" );
        }
        ci.format = SDL_GPU_TEXTUREFORMAT_R32_FLOAT;
        ci.usage = SDL_GPU_TEXTUREUSAGE_SAMPLER;
        ci.width = TERRAIN_HEIGHT_SIZE;
        ci.height = TERRAIN_HEIGHT_SIZE;
        slot.terrain_height_tex = SDL_CreateGPUTexture( g_ctx.device, &ci );
        SDL_GPUTransferBufferCreateInfo terrain_height_ti{};
        terrain_height_ti.usage = SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD;
        terrain_height_ti.size = TERRAIN_HEIGHT_BYTES;
        slot.terrain_height_tb = SDL_CreateGPUTransferBuffer( g_ctx.device, &terrain_height_ti );
        slot.terrain_height_serial = 0;
        if( !slot.terrain_height_tex || !slot.terrain_height_tb ) {
            write_status( "terrain-height texture unavailable; heightfield disabled" );
        }
        slot.light_generations.fill( std::numeric_limits<uint64_t>::max() );
        slot.light_tint = true;
        slot.light_vision_threshold = -1.0f;

        ci.format = SDL_GPU_TEXTUREFORMAT_R8_UNORM;
        ci.width = MAPSIZE_X;
        ci.height = WEATHER_MASK_HEIGHT;
        slot.weather_mask_tex = SDL_CreateGPUTexture( g_ctx.device, &ci );
        SDL_GPUTransferBufferCreateInfo weather_ti{};
        weather_ti.usage = SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD;
        weather_ti.size = static_cast<Uint32>( WEATHER_MASK_BYTES );
        slot.weather_mask_tb = SDL_CreateGPUTransferBuffer( g_ctx.device, &weather_ti );
        slot.weather_mask_revision = 0;
        if( !slot.weather_mask_tex || !slot.weather_mask_tb ) {
            write_status( "weather roof mask unavailable; precipitation disabled" );
        }

        ci.usage = SDL_GPU_TEXTUREUSAGE_COLOR_TARGET | SDL_GPU_TEXTUREUSAGE_SAMPLER;
        ci.width = static_cast<Uint32>( ( w + 1 ) / 2 );
        ci.height = static_cast<Uint32>( ( h + 1 ) / 2 );
        ci.format = SDL_GPU_TEXTUREFORMAT_R16G16_FLOAT;
        slot.ao_raw_tex = SDL_CreateGPUTexture( g_ctx.device, &ci );
        ci.format = SDL_GPU_TEXTUREFORMAT_R16_FLOAT;
        slot.ao_tex = SDL_CreateGPUTexture( g_ctx.device, &ci );
        if( !slot.ao_raw_tex || !slot.ao_tex ) {
            write_status( "GTAO textures unavailable; ambient occlusion disabled" );
        }
        ci.format = SDL_GPU_TEXTUREFORMAT_R8G8_UNORM;
        ci.width = CLOUD_BAKE_SIZE;
        ci.height = CLOUD_BAKE_SIZE;
        slot.cloud_tex = SDL_CreateGPUTexture( g_ctx.device, &ci );
        if( !slot.cloud_tex ) {
            write_status( "cloud bake texture unavailable; cloud shadows disabled" );
        }
        ci.format = SDL_GPU_TEXTUREFORMAT_R16G16B16A16_FLOAT;
        slot.bounce_raw_tex = SDL_CreateGPUTexture( g_ctx.device, &ci );
        bool bounce_targets_ok = slot.bounce_raw_tex != nullptr;
        for( SDL_GPUTexture *&bounce : slot.bounce_blur_tex ) {
            bounce = SDL_CreateGPUTexture( g_ctx.device, &ci );
            bounce_targets_ok = bounce_targets_ok && bounce;
        }
        if( !bounce_targets_ok ) {
            write_status( "sun-bounce textures unavailable; indoor light diffusion disabled" );
        }
        bool bloom_ok = true;
        for( int level = 0; level < BLOOM_LEVEL_COUNT; ++level ) {
            const int divisor = 1 << ( level + 1 );
            ci.width = static_cast<Uint32>( std::max( 1, ( w + divisor - 1 ) / divisor ) );
            ci.height = static_cast<Uint32>( std::max( 1, ( h + divisor - 1 ) / divisor ) );
            for( SDL_GPUTexture *&bloom : slot.bloom_tex[level] ) {
                bloom = SDL_CreateGPUTexture( g_ctx.device, &ci );
                bloom_ok = bloom_ok && bloom;
            }
        }
        if( !bloom_ok ) {
            write_status( "Bloom mip-chain textures unavailable; Bloom disabled" );
        }

        SDL_PropertiesID props = SDL_CreateProperties();
        SDL_SetPointerProperty( props, SDL_PROP_TEXTURE_CREATE_GPU_TEXTURE_POINTER, slot.color_tex );
        SDL_SetNumberProperty( props, SDL_PROP_TEXTURE_CREATE_FORMAT_NUMBER, SDL_PIXELFORMAT_ABGR8888 );
        SDL_SetNumberProperty( props, SDL_PROP_TEXTURE_CREATE_WIDTH_NUMBER, w );
        SDL_SetNumberProperty( props, SDL_PROP_TEXTURE_CREATE_HEIGHT_NUMBER, h );
        SDL_SetNumberProperty( props, SDL_PROP_TEXTURE_CREATE_ACCESS_NUMBER,
                               SDL_TEXTUREACCESS_STATIC );
        slot.color_tex_sdl = SDL_CreateTextureWithProperties( renderer, props );
        SDL_DestroyProperties( props );
        if( !slot.color_tex_sdl ) {
            write_status( "ensure_targets failed: texture wrap: " + std::string( SDL_GetError() ) );
            DebugLog( D_ERROR, DC_ALL ) << "render3d: wrapping GPU texture failed: " << SDL_GetError();
            return false;
        }
        SDL_SetTextureScaleMode( slot.color_tex_sdl, SDL_SCALEMODE_LINEAR );
        // Offscreen alpha carries the LOD mask until the composite restores
        // opacity. The normal-composite fallback must ignore that mask too.
        SDL_SetTextureBlendMode( slot.color_tex_sdl, SDL_BLENDMODE_NONE );
    }

    g_ctx.tex_w = w;
    g_ctx.tex_h = h;
    return true;
}

bool upload_scene_light( SDL_GPUCommandBuffer *cmd, frame_slot &slot, map &here )
{
    if( !slot.light_tex || !slot.light_tb ) {
        return false;
    }
    const bool tint = get_option<bool>( "COLORED_LIGHTING" );
    const float vision_threshold = here.get_visibility_variables_cache().vision_threshold;
    if( slot.light_tint != tint || slot.light_vision_threshold != vision_threshold ) {
        slot.light_generations.fill( std::numeric_limits<uint64_t>::max() );
        slot.light_tint = tint;
        slot.light_vision_threshold = vision_threshold;
    }
    constexpr size_t layer_texels = static_cast<size_t>( MAPSIZE_X ) * MAPSIZE_Y;
    const size_t texture_texels = layer_texels * OVERMAP_LAYERS;
    if( g_light_pixels.size() != texture_texels ) {
        g_light_pixels.resize( texture_texels );
        g_light_generations.fill( std::numeric_limits<uint64_t>::max() );
    }
    if( g_light_tint != tint || g_light_vision_threshold != vision_threshold ) {
        g_light_generations.fill( std::numeric_limits<uint64_t>::max() );
        g_light_tint = tint;
        g_light_vision_threshold = vision_threshold;
    }
    bool any_update = false;
    for( int z = -OVERMAP_DEPTH; z <= OVERMAP_HEIGHT; ++z ) {
        const level_cache &cache = here.get_cache_ref( z );
        any_update = any_update || slot.light_generations[z + OVERMAP_DEPTH] != cache.lightmap_generation;
    }
    if( !any_update ) {
        return true;
    }
    auto *mapped = static_cast<std::byte *>( SDL_MapGPUTransferBuffer( g_ctx.device, slot.light_tb,
                   false ) );
    if( !mapped ) {
        return false;
    }
    SDL_GPUCopyPass *copy = SDL_BeginGPUCopyPass( cmd );
    if( !copy ) {
        SDL_UnmapGPUTransferBuffer( g_ctx.device, slot.light_tb );
        return false;
    }
    const std::array<float, 3> white{ 1.0f, 1.0f, 1.0f };
    for( int z = -OVERMAP_DEPTH; z <= OVERMAP_HEIGHT; ++z ) {
        const int layer = z + OVERMAP_DEPTH;
        const level_cache &cache = here.get_cache_ref( z );
        if( slot.light_generations[layer] == cache.lightmap_generation ) {
            continue;
        }
        smooth_lighting::lightmap_texel *pixels = g_light_pixels.data() + layer * layer_texels;
        if( g_light_generations[layer] != cache.lightmap_generation ) {
            for( int y = 0; y < MAPSIZE_Y; ++y ) {
                for( int x = 0; x < MAPSIZE_X; ++x ) {
                    std::array<float, 3> hue = tint && cache.has_colored_lights
                                               ? smooth_lighting::illumination_hue( cache.light_color_cache[x][y],
                                                       cache.lm[x][y].max() )
                                               : white;
                    const float scalar_light = cache.lm[x][y].max();
                    // The light map already contains smooth source falloff.  Upload
                    // that energy instead of forcing every texel to full brightness;
                    // visibility and map memory remain independent display gates.
                    const float light = smooth_lighting::light_above_threshold(
                                            scalar_light, vision_threshold );
                    if( tint && hue == white && cache.natural_light_level_cache < LIGHT_AMBIENT_LIT ) {
                        // Uncolored artificial sources get a restrained tungsten
                        // warmth.  Natural night fill stays cool, and explicitly
                        // colored lights keep their authored hue.
                        const float natural = cache.outside_cache[x][y]
                                              ? cache.natural_light_level_cache : LIGHT_AMBIENT_LOW;
                        const float artificial = std::max( 0.0f, scalar_light - natural );
                        const float warmth = std::clamp( 1.6f * artificial / LIGHT_AMBIENT_LIT,
                                                         0.0f, 1.0f );
                        hue[1] = 1.0f - 0.20f * warmth;
                        hue[2] = 1.0f - 0.38f * warmth;
                    }
                    const bool barrier = cache.transparency_cache[x][y] <= LIGHT_TRANSPARENCY_SOLID;
                    pixels[x + y * MAPSIZE_X] = smooth_lighting::encode_light_texel( { light, true }, hue,
                                                barrier );
                }
            }
            g_light_generations[layer] = cache.lightmap_generation;
        }
        const size_t offset = static_cast<size_t>( layer ) * LIGHT_LAYER_BYTES;
        std::memcpy( mapped + offset, pixels, LIGHT_LAYER_BYTES );
        SDL_GPUTextureTransferInfo src{};
        src.transfer_buffer = slot.light_tb;
        src.offset = static_cast<Uint32>( offset );
        src.pixels_per_row = MAPSIZE_X;
        src.rows_per_layer = MAPSIZE_Y;
        SDL_GPUTextureRegion dst{};
        dst.texture = slot.light_tex;
        dst.y = layer * MAPSIZE_Y;
        dst.w = MAPSIZE_X;
        dst.h = MAPSIZE_Y;
        dst.d = 1;
        SDL_UploadToGPUTexture( copy, &src, &dst, false );
        slot.light_generations[layer] = cache.lightmap_generation;
    }
    SDL_EndGPUCopyPass( copy );
    SDL_UnmapGPUTransferBuffer( g_ctx.device, slot.light_tb );
    return true;
}

void rebuild_weather_mask_layer( map &here, const int center_z, const int layer )
{
    const int z = center_z + layer - WEATHER_MASK_LAYERS / 2;
    uint8_t *out = g_weather_mask.pixels.data() + layer * MAPSIZE_X * MAPSIZE_Y;
    for( int y = 0; y < MAPSIZE_Y; ++y ) {
        for( int x = 0; x < MAPSIZE_X; ++x ) {
            const tripoint_bub_ms p( x, y, z );
            const bool exposed = here.inbounds( p ) && !here.is_roofed( p );
            out[y * MAPSIZE_X + x] = exposed ? 255 : 0;
        }
    }
}

void refresh_weather_mask( map &here, const int center_z, const Uint64 now_ticks )
{
    const bool rebuild_all = g_weather_mask.pixels.empty() ||
                             g_weather_mask.center_z != center_z;
    if( rebuild_all ) {
        g_weather_mask.pixels.resize( WEATHER_MASK_BYTES );
        for( int layer = 0; layer < WEATHER_MASK_LAYERS; ++layer ) {
            rebuild_weather_mask_layer( here, center_z, layer );
        }
        g_weather_mask.center_z = center_z;
        g_weather_mask.refreshed.fill( now_ticks );
        g_weather_mask.next_layer = 0;
        ++g_weather_mask.revision;
        return;
    }

    const int layer = g_weather_mask.next_layer;
    g_weather_mask.next_layer = ( layer + 1 ) % WEATHER_MASK_LAYERS;
    if( now_ticks - g_weather_mask.refreshed[layer] < 250 ) {
        return;
    }
    rebuild_weather_mask_layer( here, center_z, layer );
    g_weather_mask.refreshed[layer] = now_ticks;
    ++g_weather_mask.revision;
}

bool upload_weather_mask( SDL_GPUCommandBuffer *cmd, frame_slot &slot, map &here,
                          const int center_z, const Uint64 now_ticks )
{
    if( !slot.weather_mask_tex || !slot.weather_mask_tb ) {
        return false;
    }
    refresh_weather_mask( here, center_z, now_ticks );
    if( slot.weather_mask_revision == g_weather_mask.revision ) {
        return true;
    }
    auto *mapped = static_cast<uint8_t *>( SDL_MapGPUTransferBuffer( g_ctx.device,
                                           slot.weather_mask_tb, false ) );
    if( !mapped ) {
        return false;
    }
    std::memcpy( mapped, g_weather_mask.pixels.data(), WEATHER_MASK_BYTES );

    SDL_GPUTextureTransferInfo src{};
    src.transfer_buffer = slot.weather_mask_tb;
    src.pixels_per_row = MAPSIZE_X;
    src.rows_per_layer = WEATHER_MASK_HEIGHT;
    SDL_GPUTextureRegion region{};
    region.texture = slot.weather_mask_tex;
    region.w = MAPSIZE_X;
    region.h = WEATHER_MASK_HEIGHT;
    region.d = 1;
    SDL_GPUCopyPass *copy = SDL_BeginGPUCopyPass( cmd );
    if( !copy ) {
        SDL_UnmapGPUTransferBuffer( g_ctx.device, slot.weather_mask_tb );
        return false;
    }
    SDL_UploadToGPUTexture( copy, &src, &region, false );
    SDL_EndGPUCopyPass( copy );
    SDL_UnmapGPUTransferBuffer( g_ctx.device, slot.weather_mask_tb );
    slot.weather_mask_revision = g_weather_mask.revision;
    return true;
}

// build the ASCII glyph atlas used for sprite-less items: printable 32..126 in
// a 16-column grid, white glyphs on transparent so the instance color tints them
bool build_glyph_atlas( SDL_Renderer *renderer )
{
    font_loader fl;
    try {
        fl.load();
    } catch( const std::exception &e ) {
        write_status( "glyph atlas: font config load failed: " + std::string( e.what() ) );
        return false;
    }
    if( fl.typeface.empty() ) {
        write_status( "glyph atlas: no typeface configured" );
        return false;
    }
    const float ptsize = static_cast<float>( std::max( 16, fl.fontsize * 3 ) );
    TTF_Font *font = TTF_OpenFont( fl.typeface.front().path.c_str(), ptsize );
    if( !font ) {
        write_status( "glyph atlas: TTF_OpenFont failed: " + std::string( SDL_GetError() ) );
        return false;
    }
    const int cell_h = TTF_GetFontHeight( font );
    const int cell_w = std::max( 1, cell_h * fl.fontwidth / std::max( 1, fl.fontheight ) );
    constexpr int cols = 16;
    constexpr int rows = 6;
    const int atlas_w = cols * cell_w;
    const int atlas_h = rows * cell_h;
    SDL_Surface *atlas = SDL_CreateSurface( atlas_w, atlas_h, SDL_PIXELFORMAT_RGBA32 );
    if( !atlas ) {
        write_status( "glyph atlas: surface creation failed" );
        TTF_CloseFont( font );
        return false;
    }
    SDL_FillSurfaceRect( atlas, nullptr, 0 );
    const SDL_Color white{ 255, 255, 255, 255 };
    const int ascent = TTF_GetFontAscent( font );
    for( int c = 32; c <= 126; ++c ) {
        int minx = 0;
        int maxx = 0;
        int miny = 0;
        int maxy = 0;
        int advance = 0;
        TTF_GetGlyphMetrics( font, c, &minx, &maxx, &miny, &maxy, &advance );
        SDL_Surface *g = TTF_RenderGlyph_Blended( font, c, white );
        if( !g ) {
            continue;
        }
        SDL_Rect dst{ ( c - 32 ) % cols *cell_w + ( cell_w - advance ) / 2 + minx,
                      ( c - 32 ) / cols *cell_h + ascent - maxy, g->w, g->h };
        SDL_BlitSurface( g, nullptr, atlas, &dst );
        SDL_DestroySurface( g );
    }
    TTF_CloseFont( font );
    g_ctx.glyph_tex = SDL_CreateTextureFromSurface( renderer, atlas );
    SDL_DestroySurface( atlas );
    if( !g_ctx.glyph_tex ) {
        write_status( "glyph atlas: texture creation failed: " + std::string( SDL_GetError() ) );
        return false;
    }
    g_ctx.glyph_cell_w = cell_w;
    g_ctx.glyph_cell_h = cell_h;
    g_ctx.glyph_atlas_w = atlas_w;
    g_ctx.glyph_atlas_h = atlas_h;
    write_status( "glyph atlas: built " + std::to_string( atlas_w ) + "x" +
                  std::to_string( atlas_h ) );
    return true;
}

// A northern semicircle in texture space (negative world y). The arc ends and
// radial edge fade through the existing soft-alpha dither in the fragment shader.
bool build_compass_atlas( SDL_Renderer *renderer )
{
    constexpr int size = COMPASS_ATLAS_SIZE;
    constexpr float half = size * 0.5f;
    std::vector<Uint8> pixels( static_cast<size_t>( size ) * size * 4, 0 );
    const auto smooth01 = []( float value ) {
        const float t = std::clamp( value, 0.0f, 1.0f );
        return t * t * ( 3.0f - 2.0f * t );
    };
    for( int y = 0; y < size; ++y ) {
        for( int x = 0; x < size; ++x ) {
            const float nx = ( x + 0.5f - half ) / half;
            const float ny = ( y + 0.5f - half ) / half;
            const float radius = std::hypot( nx, ny );
            const float radial = 1.0f - smooth01(
                                     ( std::abs( radius - COMPASS_ARC_RADIUS_UV ) - 0.015f ) / 0.045f );
            if( ny >= 0.0f || radial <= 0.0f ) {
                continue;
            }
            const float end_fade = smooth01( -ny / ( COMPASS_ARC_RADIUS_UV * 0.65f ) );
            const size_t i = ( static_cast<size_t>( y ) * size + x ) * 4;
            pixels[i] = 110;
            pixels[i + 1] = 215;
            pixels[i + 2] = 255;
            pixels[i + 3] = static_cast<Uint8>( radial * end_fade * 0.9f * 255.0f );
        }
    }
    g_ctx.compass_tex = SDL_CreateTexture( renderer, SDL_PIXELFORMAT_RGBA32,
                                           SDL_TEXTUREACCESS_STATIC, size, size );
    if( !g_ctx.compass_tex ) {
        write_status( "compass atlas: texture creation failed: " + std::string( SDL_GetError() ) );
        return false;
    }
    if( !SDL_UpdateTexture( g_ctx.compass_tex, nullptr, pixels.data(), size * 4 ) ) {
        write_status( "compass atlas: texture upload failed: " + std::string( SDL_GetError() ) );
        SDL_DestroyTexture( g_ctx.compass_tex );
        g_ctx.compass_tex = nullptr;
        return false;
    }
    write_status( "compass atlas: built " + std::to_string( size ) + "x" + std::to_string( size ) );
    return true;
}

bool probe( SDL_Renderer *renderer )
{
    g_ctx.teardown();
    g_available = false;
    if( std::getenv( "CATA_DISABLE_RENDER3D" ) ) {
        DebugLog( D_INFO, DC_ALL ) << "render3d: CATA_DISABLE_RENDER3D set; disabled";
        write_status( "disabled by CATA_DISABLE_RENDER3D" );
        return false;
    }
    SDL_GPUDevice *device = SDL_GetGPURendererDevice( renderer );
    if( !device ) {
        DebugLog( D_INFO, DC_ALL ) << "render3d: renderer is not GPU-backed; disabled";
        write_status( "unavailable: renderer is not GPU-backed" );
        return false;
    }
    g_ctx.device = device;

    SDL_GPUShader *vs = load_shader( device, "terrain3d.vert", SDL_GPU_SHADERSTAGE_VERTEX, 1, 2 );
    SDL_GPUShader *fs = load_shader( device, "terrain3d.frag", SDL_GPU_SHADERSTAGE_FRAGMENT, 2, 8 );
    if( !vs || !fs ) {
        if( vs ) {
            SDL_ReleaseGPUShader( device, vs );
        }
        if( fs ) {
            SDL_ReleaseGPUShader( device, fs );
        }
        write_status( "unavailable: shader load failed" );
        g_ctx.teardown();
        return false;
    }

    SDL_GPUVertexBufferDescription vb_descs[2] {};
    vb_descs[0].slot = 0;
    vb_descs[0].pitch = 6 * sizeof( float );
    vb_descs[0].input_rate = SDL_GPU_VERTEXINPUTRATE_VERTEX;
    vb_descs[1].slot = 1;
    vb_descs[1].pitch = INSTANCE_STRIDE;
    vb_descs[1].input_rate = SDL_GPU_VERTEXINPUTRATE_INSTANCE;

    SDL_GPUVertexAttribute attrs[11] {};
    attrs[0].location = 0;
    attrs[0].buffer_slot = 0;
    attrs[0].format = SDL_GPU_VERTEXELEMENTFORMAT_FLOAT3;
    attrs[0].offset = 0;
    attrs[1].location = 1;
    attrs[1].buffer_slot = 0;
    attrs[1].format = SDL_GPU_VERTEXELEMENTFORMAT_FLOAT3;
    attrs[1].offset = 3 * sizeof( float );
    attrs[2].location = 2;
    attrs[2].buffer_slot = 1;
    attrs[2].format = SDL_GPU_VERTEXELEMENTFORMAT_FLOAT3;
    attrs[2].offset = 0;
    attrs[3].location = 3;
    attrs[3].buffer_slot = 1;
    attrs[3].format = SDL_GPU_VERTEXELEMENTFORMAT_FLOAT3;
    attrs[3].offset = 3 * sizeof( float );
    attrs[4].location = 4;
    attrs[4].buffer_slot = 1;
    attrs[4].format = SDL_GPU_VERTEXELEMENTFORMAT_FLOAT2;
    attrs[4].offset = 6 * sizeof( float );
    attrs[5].location = 5;
    attrs[5].buffer_slot = 1;
    attrs[5].format = SDL_GPU_VERTEXELEMENTFORMAT_FLOAT2;
    attrs[5].offset = 8 * sizeof( float );
    attrs[6].location = 6;
    attrs[6].buffer_slot = 1;
    attrs[6].format = SDL_GPU_VERTEXELEMENTFORMAT_FLOAT4;
    attrs[6].offset = 10 * sizeof( float );
    attrs[7].location = 7;
    attrs[7].buffer_slot = 1;
    attrs[7].format = SDL_GPU_VERTEXELEMENTFORMAT_FLOAT;
    attrs[7].offset = 14 * sizeof( float );
    attrs[8].location = 8;
    attrs[8].buffer_slot = 1;
    attrs[8].format = SDL_GPU_VERTEXELEMENTFORMAT_FLOAT;
    attrs[8].offset = 15 * sizeof( float );
    attrs[9].location = 9;
    attrs[9].buffer_slot = 1;
    attrs[9].format = SDL_GPU_VERTEXELEMENTFORMAT_FLOAT4;
    attrs[9].offset = 16 * sizeof( float );
    attrs[10].location = 10;
    attrs[10].buffer_slot = 1;
    attrs[10].format = SDL_GPU_VERTEXELEMENTFORMAT_FLOAT;
    attrs[10].offset = 20 * sizeof( float );

    SDL_GPUGraphicsPipelineCreateInfo pi{};
    pi.vertex_shader = vs;
    pi.fragment_shader = fs;
    pi.vertex_input_state.vertex_buffer_descriptions = vb_descs;
    pi.vertex_input_state.num_vertex_buffers = 2;
    pi.vertex_input_state.vertex_attributes = attrs;
    pi.vertex_input_state.num_vertex_attributes = 11;
    pi.primitive_type = SDL_GPU_PRIMITIVETYPE_TRIANGLELIST;
    pi.rasterizer_state.fill_mode = SDL_GPU_FILLMODE_FILL;
    // P0: no culling so a winding/y-flip mismatch can never blank the scene
    pi.rasterizer_state.cull_mode = SDL_GPU_CULLMODE_NONE;
    pi.depth_stencil_state.enable_depth_test = true;
    pi.depth_stencil_state.enable_depth_write = true;
    pi.depth_stencil_state.compare_op = SDL_GPU_COMPAREOP_LESS_OR_EQUAL;
    pi.target_info.num_color_targets = 1;
    SDL_GPUColorTargetDescription color_desc{};
    color_desc.format = SDL_GPU_TEXTUREFORMAT_R16G16B16A16_FLOAT;
    pi.target_info.color_target_descriptions = &color_desc;
    pi.target_info.depth_stencil_format = SDL_GPU_TEXTUREFORMAT_D32_FLOAT;
    pi.target_info.has_depth_stencil_target = true;

    g_ctx.pipeline = SDL_CreateGPUGraphicsPipeline( device, &pi );
    // the decal pipeline shares shaders/vertex layout and differs only in
    // depth write: decals never write depth, so coplanar decals (a vehicle's
    // oversized part sprites spilling onto the neighbour tile) resolve by
    // draw order — painter's algorithm, exactly what 2D does
    pi.depth_stencil_state.enable_depth_write = false;
    g_ctx.pipeline_decal = SDL_CreateGPUGraphicsPipeline( device, &pi );
    // The translucent pipeline keeps the decal depth state and adds blending:
    // sprite alpha is the visible opacity there, and the composite mask in the
    // alpha channel must survive, so only RGB is written.
    SDL_GPUColorTargetDescription translucent_desc = color_desc;
    translucent_desc.blend_state.enable_color_write_mask = true;
    translucent_desc.blend_state.color_write_mask = SDL_GPU_COLORCOMPONENT_R |
            SDL_GPU_COLORCOMPONENT_G | SDL_GPU_COLORCOMPONENT_B;
    translucent_desc.blend_state.enable_blend = true;
    translucent_desc.blend_state.src_color_blendfactor = SDL_GPU_BLENDFACTOR_SRC_ALPHA;
    translucent_desc.blend_state.dst_color_blendfactor = SDL_GPU_BLENDFACTOR_ONE_MINUS_SRC_ALPHA;
    translucent_desc.blend_state.color_blend_op = SDL_GPU_BLENDOP_ADD;
    translucent_desc.blend_state.src_alpha_blendfactor = SDL_GPU_BLENDFACTOR_ONE;
    translucent_desc.blend_state.dst_alpha_blendfactor = SDL_GPU_BLENDFACTOR_ZERO;
    translucent_desc.blend_state.alpha_blend_op = SDL_GPU_BLENDOP_ADD;
    SDL_GPUGraphicsPipelineCreateInfo tpi = pi;
    tpi.target_info.color_target_descriptions = &translucent_desc;
    g_ctx.pipeline_translucent = SDL_CreateGPUGraphicsPipeline( device, &tpi );
    if( !g_ctx.pipeline_translucent ) {
        write_status( "translucent pipeline unavailable; translucent sprites hidden" );
    }
    if( !g_ctx.pipeline || !g_ctx.pipeline_decal ) {
        SDL_ReleaseGPUShader( device, vs );
        SDL_ReleaseGPUShader( device, fs );
        DebugLog( D_ERROR, DC_ALL ) << "render3d: pipeline creation failed: " << SDL_GetError();
        write_status( "unavailable: pipeline creation failed: " + std::string( SDL_GetError() ) );
        g_ctx.teardown();
        return false;
    }

    SDL_GPUGraphicsPipelineCreateInfo mrtpi = pi;
    const std::array<SDL_GPUColorTargetDescription, 2> mrt_colors = { color_desc, color_desc };
    mrtpi.target_info.num_color_targets = 2;
    mrtpi.target_info.color_target_descriptions = mrt_colors.data();
    mrtpi.depth_stencil_state.enable_depth_write = true;
    g_ctx.pipeline_mrt = SDL_CreateGPUGraphicsPipeline( device, &mrtpi );
    mrtpi.depth_stencil_state.enable_depth_write = false;
    g_ctx.pipeline_decal_mrt = SDL_CreateGPUGraphicsPipeline( device, &mrtpi );
    if( !g_ctx.pipeline_mrt || !g_ctx.pipeline_decal_mrt ) {
        write_status( "emissive MRT pipeline unavailable; Bloom and water disabled" );
    }

    SDL_GPUGraphicsPipelineCreateInfo dppi = pi;
    dppi.depth_stencil_state.enable_depth_write = true;
    dppi.depth_stencil_state.compare_op = SDL_GPU_COMPAREOP_LESS;
    dppi.target_info.num_color_targets = 0;
    dppi.target_info.color_target_descriptions = nullptr;
    g_ctx.prepass_pipeline = SDL_CreateGPUGraphicsPipeline( device, &dppi );
    if( !g_ctx.prepass_pipeline ) {
        write_status( "depth prepass unavailable; GTAO disabled" );
    }

    SDL_GPUShader *grid_vs = load_shader( device, "terrain_grid.vert", SDL_GPU_SHADERSTAGE_VERTEX, 1,
                                          2 );
    SDL_GPUShader *grid_shadow_vs = load_shader( device, "terrain_grid_shadow.vert",
                                    SDL_GPU_SHADERSTAGE_VERTEX, 1, 2 );
    SDL_GPUShader *grid_shadow_fs = load_shader( device, "terrain_grid_shadow.frag",
                                    SDL_GPU_SHADERSTAGE_FRAGMENT, 0 );
    if( grid_vs ) {
        SDL_GPUGraphicsPipelineCreateInfo grid_pi = pi;
        grid_pi.vertex_shader = grid_vs;
        grid_pi.fragment_shader = fs;
        grid_pi.vertex_input_state = SDL_GPUVertexInputState{};
        grid_pi.depth_stencil_state.enable_depth_write = true;
        grid_pi.depth_stencil_state.compare_op = SDL_GPU_COMPAREOP_LESS_OR_EQUAL;
        grid_pi.target_info.num_color_targets = 1;
        grid_pi.target_info.color_target_descriptions = &color_desc;
        g_ctx.terrain_grid_pipeline = SDL_CreateGPUGraphicsPipeline( device, &grid_pi );
        grid_pi.target_info.num_color_targets = 2;
        grid_pi.target_info.color_target_descriptions = mrt_colors.data();
        g_ctx.terrain_grid_pipeline_mrt = SDL_CreateGPUGraphicsPipeline( device, &grid_pi );
        grid_pi.depth_stencil_state.compare_op = SDL_GPU_COMPAREOP_LESS;
        grid_pi.target_info.num_color_targets = 0;
        grid_pi.target_info.color_target_descriptions = nullptr;
        g_ctx.terrain_grid_prepass_pipeline = SDL_CreateGPUGraphicsPipeline( device, &grid_pi );
        if( grid_shadow_vs && grid_shadow_fs ) {
            grid_pi.vertex_shader = grid_shadow_vs;
            grid_pi.fragment_shader = grid_shadow_fs;
            g_ctx.terrain_grid_shadow_pipeline = SDL_CreateGPUGraphicsPipeline( device, &grid_pi );
        }
        if( !g_ctx.terrain_grid_pipeline || !g_ctx.terrain_grid_pipeline_mrt ||
            !g_ctx.terrain_grid_prepass_pipeline || !g_ctx.terrain_grid_shadow_pipeline ) {
            write_status( "terrain grid pipelines unavailable; heightfield grid disabled" );
        }
    } else {
        write_status( "terrain grid shaders missing; heightfield grid disabled" );
    }
    if( grid_vs ) {
        SDL_ReleaseGPUShader( device, grid_vs );
    }
    if( grid_shadow_vs ) {
        SDL_ReleaseGPUShader( device, grid_shadow_vs );
    }
    if( grid_shadow_fs ) {
        SDL_ReleaseGPUShader( device, grid_shadow_fs );
    }
    SDL_ReleaseGPUShader( device, vs );
    SDL_ReleaseGPUShader( device, fs );

    SDL_GPUShader *shadow_vs = load_shader( device, "terrain3d_shadow.vert", SDL_GPU_SHADERSTAGE_VERTEX,
                                            1, 2 );
    SDL_GPUShader *shadow_fs = load_shader( device, "terrain3d_shadow.frag",
                                            SDL_GPU_SHADERSTAGE_FRAGMENT, 0, 1 );
    if( shadow_vs && shadow_fs ) {
        SDL_GPUGraphicsPipelineCreateInfo shpi = pi;
        shpi.vertex_shader = shadow_vs;
        shpi.fragment_shader = shadow_fs;
        shpi.depth_stencil_state.enable_depth_write = true;
        shpi.depth_stencil_state.compare_op = SDL_GPU_COMPAREOP_LESS;
        shpi.target_info.num_color_targets = 0;
        shpi.target_info.color_target_descriptions = nullptr;
        shpi.target_info.depth_stencil_format = SDL_GPU_TEXTUREFORMAT_D32_FLOAT;
        shpi.target_info.has_depth_stencil_target = true;
        g_ctx.shadow_pipeline = SDL_CreateGPUGraphicsPipeline( device, &shpi );
        if( !g_ctx.shadow_pipeline ) {
            const std::string error = SDL_GetError();
            DebugLog( D_ERROR, DC_ALL ) << "render3d: shadow pipeline creation failed: " << error;
            write_status( "shadow pipeline unavailable; sun shadows disabled: " + error );
        }
    } else {
        write_status( "shadow shaders missing; sun shadows disabled" );
    }
    if( shadow_vs ) {
        SDL_ReleaseGPUShader( device, shadow_vs );
    }
    if( shadow_fs ) {
        SDL_ReleaseGPUShader( device, shadow_fs );
    }

    // sky pass pipeline: a fullscreen triangle at far depth, drawn after the
    // world pass so only uncovered pixels evaluate the procedural sky.
    // optional — if the shaders are missing the world pass just clears to a
    // plain sky color like before
    SDL_GPUShader *sky_vs = load_shader( device, "sky.vert", SDL_GPU_SHADERSTAGE_VERTEX, 0 );
    SDL_GPUShader *sky_fs = load_shader( device, "sky.frag", SDL_GPU_SHADERSTAGE_FRAGMENT, 1 );
    if( sky_vs && sky_fs ) {
        SDL_GPUGraphicsPipelineCreateInfo spi{};
        spi.vertex_shader = sky_vs;
        spi.fragment_shader = sky_fs;
        spi.primitive_type = SDL_GPU_PRIMITIVETYPE_TRIANGLELIST;
        spi.rasterizer_state.fill_mode = SDL_GPU_FILLMODE_FILL;
        spi.rasterizer_state.cull_mode = SDL_GPU_CULLMODE_NONE;
        // sky.vert writes depth 1. After the world pass, LESS_OR_EQUAL leaves
        // only pixels whose depth is still the clear value (also 1).
        spi.depth_stencil_state.enable_depth_test = true;
        spi.depth_stencil_state.enable_depth_write = false;
        spi.depth_stencil_state.compare_op = SDL_GPU_COMPAREOP_LESS_OR_EQUAL;
        spi.target_info.num_color_targets = 1;
        SDL_GPUColorTargetDescription scolor_desc{};
        scolor_desc.format = SDL_GPU_TEXTUREFORMAT_R16G16B16A16_FLOAT;
        spi.target_info.color_target_descriptions = &scolor_desc;
        spi.target_info.depth_stencil_format = SDL_GPU_TEXTUREFORMAT_D32_FLOAT;
        spi.target_info.has_depth_stencil_target = true;
        g_ctx.sky_pipeline = SDL_CreateGPUGraphicsPipeline( device, &spi );
        if( !g_ctx.sky_pipeline ) {
            write_status( "sky pipeline creation failed: " + std::string( SDL_GetError() ) );
        }
        const std::array<SDL_GPUColorTargetDescription, 2> sky_mrt_colors = {
            scolor_desc, scolor_desc
        };
        spi.target_info.num_color_targets = 2;
        spi.target_info.color_target_descriptions = sky_mrt_colors.data();
        g_ctx.sky_mrt_pipeline = SDL_CreateGPUGraphicsPipeline( device, &spi );
        if( !g_ctx.sky_mrt_pipeline ) {
            write_status( "sky emissive MRT pipeline unavailable; Bloom and water disabled" );
        }
    } else {
        write_status( "sky shaders missing; procedural sky disabled" );
    }
    if( sky_vs ) {
        SDL_ReleaseGPUShader( device, sky_vs );
    }
    if( sky_fs ) {
        SDL_ReleaseGPUShader( device, sky_fs );
    }

    SDL_GPUShader *post_vs = load_shader( device, "post3d.vert", SDL_GPU_SHADERSTAGE_VERTEX, 0 );
    SDL_GPUShader *post_fs = load_shader( device, "tonemap3d.frag", SDL_GPU_SHADERSTAGE_FRAGMENT, 1,
                                          1 );
    SDL_GPUShader *gtao_fs = load_shader( device, "gtao3d.frag", SDL_GPU_SHADERSTAGE_FRAGMENT, 1, 1 );
    SDL_GPUShader *ao_blur_fs = load_shader( device, "gtao3d_blur.frag", SDL_GPU_SHADERSTAGE_FRAGMENT,
                                0,
                                1 );
    SDL_GPUShader *cloud_bake_fs = load_shader( device, "cloud3d_bake.frag",
                                   SDL_GPU_SHADERSTAGE_FRAGMENT, 1, 0 );
    SDL_GPUShader *bloom_extract_fs = load_shader( device, "bloom3d_extract.frag",
                                      SDL_GPU_SHADERSTAGE_FRAGMENT, 0, 2 );
    SDL_GPUShader *bloom_blur_fs = load_shader( device, "bloom3d_blur.frag",
                                   SDL_GPU_SHADERSTAGE_FRAGMENT, 1, 1 );
    SDL_GPUShader *bounce_extract_fs = load_shader( device, "bounce3d_extract.frag",
                                       SDL_GPU_SHADERSTAGE_FRAGMENT, 1, 4 );
    SDL_GPUShader *bounce_blur_fs = load_shader( device, "bounce3d_blur.frag",
                                    SDL_GPU_SHADERSTAGE_FRAGMENT, 1, 1 );
    SDL_GPUShader *bounce_apply_fs = load_shader( device, "bounce3d_apply.frag",
                                     SDL_GPU_SHADERSTAGE_FRAGMENT, 1, 4 );
    SDL_GPUShader *post_bloom_fs = load_shader( device, "tonemap3d_bloom.frag",
                                   SDL_GPU_SHADERSTAGE_FRAGMENT, 1, 6 );
    SDL_GPUShader *water_fs = load_shader( device, "water3d.frag",
                                           SDL_GPU_SHADERSTAGE_FRAGMENT, 1, 5 );
    SDL_GPUShader *precipitation_vs = load_shader( device, "precipitation3d.vert",
                                      SDL_GPU_SHADERSTAGE_VERTEX, 1 );
    SDL_GPUShader *precipitation_fs = load_shader( device, "precipitation3d.frag",
                                      SDL_GPU_SHADERSTAGE_FRAGMENT, 1, 3 );
    SDL_GPUGraphicsPipelineCreateInfo ppi{};
    ppi.vertex_shader = post_vs;
    ppi.primitive_type = SDL_GPU_PRIMITIVETYPE_TRIANGLELIST;
    ppi.rasterizer_state.fill_mode = SDL_GPU_FILLMODE_FILL;
    ppi.rasterizer_state.cull_mode = SDL_GPU_CULLMODE_NONE;
    ppi.target_info.num_color_targets = 1;
    SDL_GPUColorTargetDescription pcolor_desc{};
    ppi.target_info.color_target_descriptions = &pcolor_desc;
    if( post_vs && post_fs ) {
        ppi.fragment_shader = post_fs;
        pcolor_desc.format = SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM;
        g_ctx.post_pipeline = SDL_CreateGPUGraphicsPipeline( device, &ppi );
    }
    if( post_vs && gtao_fs ) {
        ppi.fragment_shader = gtao_fs;
        pcolor_desc.format = SDL_GPU_TEXTUREFORMAT_R16G16_FLOAT;
        g_ctx.gtao_pipeline = SDL_CreateGPUGraphicsPipeline( device, &ppi );
    }
    if( post_vs && ao_blur_fs ) {
        ppi.fragment_shader = ao_blur_fs;
        pcolor_desc.format = SDL_GPU_TEXTUREFORMAT_R16_FLOAT;
        g_ctx.ao_blur_pipeline = SDL_CreateGPUGraphicsPipeline( device, &ppi );
    }
    if( post_vs && cloud_bake_fs ) {
        ppi.fragment_shader = cloud_bake_fs;
        pcolor_desc.format = SDL_GPU_TEXTUREFORMAT_R8G8_UNORM;
        g_ctx.cloud_bake_pipeline = SDL_CreateGPUGraphicsPipeline( device, &ppi );
    }
    if( post_vs && bloom_extract_fs ) {
        ppi.fragment_shader = bloom_extract_fs;
        pcolor_desc.format = SDL_GPU_TEXTUREFORMAT_R16G16B16A16_FLOAT;
        g_ctx.bloom_extract_pipeline = SDL_CreateGPUGraphicsPipeline( device, &ppi );
    }
    if( post_vs && bloom_blur_fs ) {
        ppi.fragment_shader = bloom_blur_fs;
        pcolor_desc.format = SDL_GPU_TEXTUREFORMAT_R16G16B16A16_FLOAT;
        g_ctx.bloom_blur_pipeline = SDL_CreateGPUGraphicsPipeline( device, &ppi );
    }
    if( post_vs && bounce_extract_fs ) {
        ppi.fragment_shader = bounce_extract_fs;
        pcolor_desc.format = SDL_GPU_TEXTUREFORMAT_R16G16B16A16_FLOAT;
        g_ctx.bounce_extract_pipeline = SDL_CreateGPUGraphicsPipeline( device, &ppi );
    }
    if( post_vs && bounce_blur_fs ) {
        ppi.fragment_shader = bounce_blur_fs;
        pcolor_desc.format = SDL_GPU_TEXTUREFORMAT_R16G16B16A16_FLOAT;
        g_ctx.bounce_blur_pipeline = SDL_CreateGPUGraphicsPipeline( device, &ppi );
    }
    if( post_vs && bounce_apply_fs ) {
        SDL_GPUGraphicsPipelineCreateInfo apply_pi = ppi;
        apply_pi.fragment_shader = bounce_apply_fs;
        SDL_GPUColorTargetDescription apply_color = pcolor_desc;
        apply_color.format = SDL_GPU_TEXTUREFORMAT_R16G16B16A16_FLOAT;
        apply_color.blend_state.enable_blend = true;
        apply_color.blend_state.src_color_blendfactor = SDL_GPU_BLENDFACTOR_ONE;
        apply_color.blend_state.dst_color_blendfactor = SDL_GPU_BLENDFACTOR_ONE;
        apply_color.blend_state.color_blend_op = SDL_GPU_BLENDOP_ADD;
        apply_color.blend_state.src_alpha_blendfactor = SDL_GPU_BLENDFACTOR_ZERO;
        apply_color.blend_state.dst_alpha_blendfactor = SDL_GPU_BLENDFACTOR_ONE;
        apply_color.blend_state.alpha_blend_op = SDL_GPU_BLENDOP_ADD;
        apply_pi.target_info.color_target_descriptions = &apply_color;
        g_ctx.bounce_apply_pipeline = SDL_CreateGPUGraphicsPipeline( device, &apply_pi );
    }
    if( post_vs && post_bloom_fs ) {
        ppi.fragment_shader = post_bloom_fs;
        pcolor_desc.format = SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM;
        g_ctx.post_bloom_pipeline = SDL_CreateGPUGraphicsPipeline( device, &ppi );
    }
    if( post_vs && water_fs ) {
        ppi.fragment_shader = water_fs;
        pcolor_desc.format = SDL_GPU_TEXTUREFORMAT_R16G16B16A16_FLOAT;
        g_ctx.water_pipeline = SDL_CreateGPUGraphicsPipeline( device, &ppi );
    }
    if( precipitation_vs && precipitation_fs ) {
        SDL_GPUGraphicsPipelineCreateInfo precipitation_pi{};
        precipitation_pi.vertex_shader = precipitation_vs;
        precipitation_pi.fragment_shader = precipitation_fs;
        precipitation_pi.primitive_type = SDL_GPU_PRIMITIVETYPE_TRIANGLELIST;
        precipitation_pi.rasterizer_state.fill_mode = SDL_GPU_FILLMODE_FILL;
        precipitation_pi.rasterizer_state.cull_mode = SDL_GPU_CULLMODE_NONE;
        precipitation_pi.depth_stencil_state.enable_depth_test = true;
        precipitation_pi.depth_stencil_state.enable_depth_write = false;
        precipitation_pi.depth_stencil_state.compare_op = SDL_GPU_COMPAREOP_LESS_OR_EQUAL;
        SDL_GPUColorTargetDescription precipitation_color{};
        precipitation_color.format = SDL_GPU_TEXTUREFORMAT_R16G16B16A16_FLOAT;
        precipitation_color.blend_state.enable_blend = true;
        precipitation_color.blend_state.src_color_blendfactor = SDL_GPU_BLENDFACTOR_SRC_ALPHA;
        precipitation_color.blend_state.dst_color_blendfactor = SDL_GPU_BLENDFACTOR_ONE_MINUS_SRC_ALPHA;
        precipitation_color.blend_state.color_blend_op = SDL_GPU_BLENDOP_ADD;
        precipitation_color.blend_state.src_alpha_blendfactor = SDL_GPU_BLENDFACTOR_ZERO;
        precipitation_color.blend_state.dst_alpha_blendfactor = SDL_GPU_BLENDFACTOR_ONE;
        precipitation_color.blend_state.alpha_blend_op = SDL_GPU_BLENDOP_ADD;
        precipitation_color.blend_state.enable_color_write_mask = true;
        precipitation_color.blend_state.color_write_mask = SDL_GPU_COLORCOMPONENT_R |
                SDL_GPU_COLORCOMPONENT_G | SDL_GPU_COLORCOMPONENT_B;
        precipitation_pi.target_info.num_color_targets = 1;
        precipitation_pi.target_info.color_target_descriptions = &precipitation_color;
        precipitation_pi.target_info.has_depth_stencil_target = true;
        precipitation_pi.target_info.depth_stencil_format = SDL_GPU_TEXTUREFORMAT_D32_FLOAT;
        g_ctx.precipitation_pipeline = SDL_CreateGPUGraphicsPipeline( device, &precipitation_pi );
    }
    if( post_vs ) {
        SDL_ReleaseGPUShader( device, post_vs );
    }
    if( post_fs ) {
        SDL_ReleaseGPUShader( device, post_fs );
    }
    if( gtao_fs ) {
        SDL_ReleaseGPUShader( device, gtao_fs );
    }
    if( ao_blur_fs ) {
        SDL_ReleaseGPUShader( device, ao_blur_fs );
    }
    if( cloud_bake_fs ) {
        SDL_ReleaseGPUShader( device, cloud_bake_fs );
    }
    if( bloom_extract_fs ) {
        SDL_ReleaseGPUShader( device, bloom_extract_fs );
    }
    if( bloom_blur_fs ) {
        SDL_ReleaseGPUShader( device, bloom_blur_fs );
    }
    if( bounce_extract_fs ) {
        SDL_ReleaseGPUShader( device, bounce_extract_fs );
    }
    if( bounce_blur_fs ) {
        SDL_ReleaseGPUShader( device, bounce_blur_fs );
    }
    if( bounce_apply_fs ) {
        SDL_ReleaseGPUShader( device, bounce_apply_fs );
    }
    if( post_bloom_fs ) {
        SDL_ReleaseGPUShader( device, post_bloom_fs );
    }
    if( water_fs ) {
        SDL_ReleaseGPUShader( device, water_fs );
    }
    if( precipitation_vs ) {
        SDL_ReleaseGPUShader( device, precipitation_vs );
    }
    if( precipitation_fs ) {
        SDL_ReleaseGPUShader( device, precipitation_fs );
    }
    if( !g_ctx.post_pipeline ) {
        write_status( "unavailable: HDR post pipeline creation failed" );
        g_ctx.teardown();
        return false;
    }
    if( !g_ctx.gtao_pipeline || !g_ctx.ao_blur_pipeline ) {
        write_status( "GTAO pipeline unavailable; ambient occlusion disabled" );
    }
    if( !g_ctx.cloud_bake_pipeline ) {
        write_status( "cloud bake pipeline unavailable; cloud shadows disabled" );
    }
    if( !g_ctx.bloom_extract_pipeline || !g_ctx.bloom_blur_pipeline ||
        !g_ctx.post_bloom_pipeline ) {
        write_status( "Bloom post pipeline unavailable; Bloom disabled" );
    }
    if( !g_ctx.bounce_extract_pipeline || !g_ctx.bounce_blur_pipeline ||
        !g_ctx.bounce_apply_pipeline ) {
        write_status( "sun-bounce pipeline unavailable; indoor light diffusion disabled" );
    }
    if( !g_ctx.water_pipeline ) {
        write_status( "water pipeline unavailable; water reflections disabled" );
    }
    if( !g_ctx.precipitation_pipeline ) {
        write_status( "precipitation pipeline unavailable; precipitation disabled" );
    }

    // Optional final-composite tilt-shift. Missing artifacts fall back to the
    // ordinary textured composite instead of disabling the 3D renderer.
    g_ctx.tilt_shift_shader = cata_shader::shader::load_fragment( device, "tiltshift.frag", 1, 1 );
    if( g_ctx.tilt_shift_shader.is_valid() ) {
        g_ctx.tilt_shift_state = cata_shader::render_state::create( renderer,
                                 g_ctx.tilt_shift_shader );
    }
    if( !g_ctx.tilt_shift_state.is_valid() ) {
        write_status( "tilt-shift composite unavailable; using the normal composite" );
    }

    SDL_GPUBufferCreateInfo bi{};
    bi.usage = SDL_GPU_BUFFERUSAGE_VERTEX;
    bi.size = cube_vertices().size() * sizeof( float );
    g_ctx.cube_vb = SDL_CreateGPUBuffer( device, &bi );
    bi.size = xquad_vertices().size() * sizeof( float );
    g_ctx.xquad_vb = SDL_CreateGPUBuffer( device, &bi );
    bi.size = quad_vertices().size() * sizeof( float );
    g_ctx.quad_vb = SDL_CreateGPUBuffer( device, &bi );
    bi.size = flatquad_vertices().size() * sizeof( float );
    g_ctx.flatquad_vb = SDL_CreateGPUBuffer( device, &bi );
    // Slack past the initial cap: the cap is checked per tile, and one tile
    // (a fence corner with furniture + items) can push several past it. Each
    // slot owns its instance VB so a pending frame never shares it with a new one.
    // Dense multi-level far terrain grows this buffer on demand instead of
    // multiplying every renderer's initial allocation by OVERMAP_HEIGHT + 1.
    bi.size = ( INITIAL_DRAW_INSTANCES + 64 ) * INSTANCE_STRIDE;
    for( frame_slot &slot : g_ctx.slots ) {
        slot.instance_vb = SDL_CreateGPUBuffer( device, &bi );
        slot.instance_vb_size = slot.instance_vb ? bi.size : 0;
    }
    bool buffers_ok = g_ctx.cube_vb && g_ctx.xquad_vb && g_ctx.quad_vb && g_ctx.flatquad_vb;
    for( const frame_slot &slot : g_ctx.slots ) {
        buffers_ok = buffers_ok && slot.instance_vb;
    }
    if( !buffers_ok ) {
        DebugLog( D_ERROR, DC_ALL ) << "render3d: buffer creation failed: " << SDL_GetError();
        write_status( "unavailable: buffer creation failed" );
        g_ctx.teardown();
        return false;
    }

    // nearest-neighbor sampling for pixel-art sprites
    SDL_GPUSamplerCreateInfo si{};
    si.min_filter = SDL_GPU_FILTER_NEAREST;
    si.mag_filter = SDL_GPU_FILTER_NEAREST;
    si.mipmap_mode = SDL_GPU_SAMPLERMIPMAPMODE_NEAREST;
    si.address_mode_u = SDL_GPU_SAMPLERADDRESSMODE_CLAMP_TO_EDGE;
    si.address_mode_v = SDL_GPU_SAMPLERADDRESSMODE_CLAMP_TO_EDGE;
    si.address_mode_w = SDL_GPU_SAMPLERADDRESSMODE_CLAMP_TO_EDGE;
    g_ctx.sampler = SDL_CreateGPUSampler( device, &si );
    g_ctx.shadow_sampler = SDL_CreateGPUSampler( device, &si );
    if( !g_ctx.shadow_sampler ) {
        write_status( "shadow sampler unavailable; sun shadows disabled" );
    }
    si.min_filter = SDL_GPU_FILTER_LINEAR;
    si.mag_filter = SDL_GPU_FILTER_LINEAR;
    si.mipmap_mode = SDL_GPU_SAMPLERMIPMAPMODE_LINEAR;
    g_ctx.linear_sampler = SDL_CreateGPUSampler( device, &si );
    if( !g_ctx.linear_sampler ) {
        write_status( "linear sampler unavailable; ambient occlusion disabled" );
    }
    if( !g_ctx.sampler ) {
        DebugLog( D_ERROR, DC_ALL ) << "render3d: sampler creation failed: " << SDL_GetError();
        write_status( "unavailable: sampler creation failed" );
        g_ctx.teardown();
        return false;
    }

    // 1x1 white texture bound for untextured batches (the fragment shader never
    // samples it there, but the binding slot must hold a valid texture)
    {
        SDL_GPUTextureCreateInfo tci{};
        tci.type = SDL_GPU_TEXTURETYPE_2D;
        tci.format = SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM;
        tci.usage = SDL_GPU_TEXTUREUSAGE_SAMPLER;
        tci.width = 1;
        tci.height = 1;
        tci.layer_count_or_depth = 1;
        tci.num_levels = 1;
        tci.sample_count = SDL_GPU_SAMPLECOUNT_1;
        g_ctx.fallback_tex = SDL_CreateGPUTexture( device, &tci );
        if( !g_ctx.fallback_tex ) {
            DebugLog( D_ERROR, DC_ALL ) << "render3d: fallback texture creation failed: " <<
                                        SDL_GetError();
            write_status( "unavailable: fallback texture creation failed" );
            g_ctx.teardown();
            return false;
        }
    }

    // one-time upload of the static geometry + fallback texel
    const uint32_t white_pixel = 0xFFFFFFFFu;
    const size_t cube_bytes = cube_vertices().size() * sizeof( float );
    const size_t xquad_bytes = xquad_vertices().size() * sizeof( float );
    const size_t quad_bytes = quad_vertices().size() * sizeof( float );
    const size_t flatquad_bytes = flatquad_vertices().size() * sizeof( float );
    SDL_GPUTransferBufferCreateInfo ti{};
    ti.usage = SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD;
    ti.size = cube_bytes + xquad_bytes + quad_bytes + flatquad_bytes + sizeof( white_pixel );
    SDL_GPUTransferBuffer *tb = SDL_CreateGPUTransferBuffer( device, &ti );
    if( !tb ) {
        DebugLog( D_ERROR, DC_ALL ) << "render3d: transfer buffer creation failed: " << SDL_GetError();
        write_status( "unavailable: transfer buffer creation failed" );
        g_ctx.teardown();
        return false;
    }
    {
        char *mapped = static_cast<char *>( SDL_MapGPUTransferBuffer( device, tb, false ) );
        std::memcpy( mapped, cube_vertices().data(), cube_bytes );
        std::memcpy( mapped + cube_bytes, xquad_vertices().data(), xquad_bytes );
        std::memcpy( mapped + cube_bytes + xquad_bytes, quad_vertices().data(), quad_bytes );
        std::memcpy( mapped + cube_bytes + xquad_bytes + quad_bytes, flatquad_vertices().data(),
                     flatquad_bytes );
        std::memcpy( mapped + cube_bytes + xquad_bytes + quad_bytes + flatquad_bytes,
                     &white_pixel, sizeof( white_pixel ) );
        SDL_UnmapGPUTransferBuffer( device, tb );
    }

    {
        SDL_GPUCommandBuffer *cmd = SDL_AcquireGPUCommandBuffer( device );
        SDL_GPUCopyPass *copy = SDL_BeginGPUCopyPass( cmd );
        SDL_GPUTransferBufferLocation src{};
        src.transfer_buffer = tb;
        SDL_GPUBufferRegion dst{};
        const std::array<std::pair<SDL_GPUBuffer *, size_t>, 4> vb_uploads = {{
                { g_ctx.cube_vb, cube_bytes },
                { g_ctx.xquad_vb, xquad_bytes },
                { g_ctx.quad_vb, quad_bytes },
                { g_ctx.flatquad_vb, flatquad_bytes },
            }
        };
        size_t src_offset = 0;
        for( const auto &[buf, bytes] : vb_uploads ) {
            src.offset = src_offset;
            dst.buffer = buf;
            dst.offset = 0;
            dst.size = bytes;
            SDL_UploadToGPUBuffer( copy, &src, &dst, false );
            src_offset += bytes;
        }
        SDL_GPUTextureTransferInfo tex_src{};
        tex_src.transfer_buffer = tb;
        tex_src.offset = src_offset;
        SDL_GPUTextureRegion tex_dst{};
        tex_dst.texture = g_ctx.fallback_tex;
        tex_dst.w = 1;
        tex_dst.h = 1;
        tex_dst.d = 1;
        SDL_UploadToGPUTexture( copy, &tex_src, &tex_dst, false );
        SDL_EndGPUCopyPass( copy );
        if( !SDL_SubmitGPUCommandBuffer( cmd ) ) {
            DebugLog( D_ERROR, DC_ALL ) << "render3d: static upload submit failed: " << SDL_GetError();
            write_status( "unavailable: static upload submit failed" );
            SDL_ReleaseGPUTransferBuffer( device, tb );
            g_ctx.teardown();
            return false;
        }
    }
    SDL_ReleaseGPUTransferBuffer( device, tb );

    build_glyph_atlas( renderer );
    build_compass_atlas( renderer );

    g_available = true;
    DebugLog( D_INFO, DC_ALL ) << "render3d: probe OK";
    write_status( "probe OK: device + pipeline + buffers created" );
    return true;
}

// hash terrain id -> pleasant-ish pastel hue
void terrain_color( const int id, float &r, float &g, float &b )
{
    const uint32_t h = static_cast<uint32_t>( id ) * 2654435761u;
    const float hue = static_cast<float>( h % 360u ) / 60.0f;
    const float x = 1.0f - std::fabs( std::fmod( hue, 2.0f ) - 1.0f );
    float rr = 0.0f;
    float gg = 0.0f;
    float bb = 0.0f;
    const int sector = static_cast<int>( hue );
    switch( sector ) {
        case 0:
            rr = 1.0f;
            gg = x;
            break;
        case 1:
            rr = x;
            gg = 1.0f;
            break;
        case 2:
            gg = 1.0f;
            bb = x;
            break;
        case 3:
            gg = x;
            bb = 1.0f;
            break;
        case 4:
            rr = x;
            bb = 1.0f;
            break;
        default:
            rr = 1.0f;
            bb = x;
            break;
    }
    // desaturate toward gray so the scene does not look like candy
    const float gray = ( rr + gg + bb ) / 3.0f;
    r = gray + ( rr - gray ) * 0.55f;
    g = gray + ( gg - gray ) * 0.55f;
    b = gray + ( bb - gray ) * 0.55f;
}

void grade_fallback_color( const std::optional<color_grading_mask> &mask,
                           float &r, float &g, float &b )
{
    if( !mask || !mask->active() ) {
        return;
    }
    const RGBColor graded = mask->apply( RGBColor{
        static_cast<uint8_t>( std::lround( r * 255.0f ) ),
        static_cast<uint8_t>( std::lround( g * 255.0f ) ),
        static_cast<uint8_t>( std::lround( b * 255.0f ) ), 255
    } );
    r = graded.r / 255.0f;
    g = graded.g / 255.0f;
    b = graded.b / 255.0f;
}

// SDL_Texture -> its backing GPU texture (same pattern as cata_shader.cpp's
// gpu_texture_of; valid because our renderer is always the GPU-backed one)
SDL_GPUTexture *gpu_texture_of( SDL_Texture *texture )
{
    return static_cast<SDL_GPUTexture *>( SDL_GetPointerProperty( SDL_GetTextureProperties( texture ),
                                          SDL_PROP_TEXTURE_GPU_TEXTURE_POINTER, nullptr ) );
}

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

sprite_info g_cliff_sprite;
std::array<float, 3> g_cliff_color = { 1.0f, 1.0f, 1.0f };

bool fill_sprite_info( const texture_draw_data &d, sprite_info &out )
{
    if( !d.texture || !gpu_texture_of( d.texture ) ) {
        return false;
    }
    out.atlas = d.texture;
    out.u0 = d.uv0.first;
    out.v0 = d.uv0.second;
    out.u1 = d.uv1.first;
    out.v1 = d.uv1.second;
    out.aspect = d.dimensions.h > 0
                 ? static_cast<float>( d.dimensions.w ) / static_cast<float>( d.dimensions.h )
                 : 1.0f;
    out.px_w = d.dimensions.w;
    out.px_h = d.dimensions.h;
    out.alpha_profile = d.alpha_profile;
    if( d.opaque_rect.w > 0 && d.dimensions.w > 0 && d.dimensions.h > 0 ) {
        const float dw = static_cast<float>( d.dimensions.w );
        const float dh = static_cast<float>( d.dimensions.h );
        out.gu0 = out.u0 + ( out.u1 - out.u0 ) *
                  ( static_cast<float>( d.opaque_rect.x ) / dw );
        out.gu1 = out.u0 + ( out.u1 - out.u0 ) *
                  ( static_cast<float>( d.opaque_rect.x + d.opaque_rect.w ) / dw );
        out.gv0 = out.v0 + ( out.v1 - out.v0 ) *
                  ( static_cast<float>( d.opaque_rect.y ) / dh );
        out.gv1 = out.v0 + ( out.v1 - out.v0 ) *
                  ( static_cast<float>( d.opaque_rect.y + d.opaque_rect.h ) / dh );
        out.base_drop = std::clamp( 1.0f - static_cast<float>( d.opaque_rect.y + d.opaque_rect.h ) /
                                    dh, 0.0f, 1.0f );
        // the opaque bbox of an L-shaped corner piece can still span the whole
        // sprite, so compare areas: anything meaningfully hollow counts
        out.has_transparency =
            static_cast<long long>( d.opaque_rect.w ) * d.opaque_rect.h * 20 <
            static_cast<long long>( d.dimensions.w ) * d.dimensions.h * 19;
    } else {
        out.gu0 = out.u0;
        out.gv0 = out.v0;
        out.gu1 = out.u1;
        out.gv1 = out.v1;
        out.base_drop = 0.0f;
    }
    return true;
}

// multitile subtile sprite keys, same order as MULTITILE_TYPE (enums.h)
const std::array<const char *, 8> multitile_keys = {{
        "center", "corner", "edge", "t_connection",
        "end_piece", "unconnected", "open", "broken"
    }
};

constexpr int SUBTILE_EDGE = 2; // enums.h MULTITILE_TYPE::edge

// doors and windows, matching the classification both gather paths use: plain
// doors carry DOOR; closed doors/windows expose an "open" transform; the
// barricadable families cover locked and broken doors; locked doors that can
// only be opened with a keycard or tool (t_door_metal_locked and friends)
// carry neither DOOR nor a transform, just LOCKED. a bare "close" transform is
// NOT enough: WALL-flagged shutter terrains have one too and must stay walls.
// enum flags: this runs per tile per frame (bitflags are much cheaper than the
// string overload); the one flag without an enum keeps a static string.
bool door_or_window( const ter_t &t )
{
    if( t.has_flag( ter_furn_flag::TFLAG_DOOR ) ||
        t.has_flag( ter_furn_flag::TFLAG_WINDOW ) || !t.open.is_null() ||
        t.has_flag( ter_furn_flag::TFLAG_BARRICADABLE_DOOR ) ||
        t.has_flag( ter_furn_flag::TFLAG_BARRICADABLE_DOOR_DAMAGED ) ||
        t.has_flag( ter_furn_flag::TFLAG_BARRICADABLE_DOOR_REINFORCED ) ||
        ( t.has_flag( ter_furn_flag::TFLAG_LOCKED ) &&
          !t.has_flag( ter_furn_flag::TFLAG_THIN_OBSTACLE ) ) ) {
        return true;
    }
    static const std::string broken_reinforced( "BARRICADABLE_DOOR_REINFORCED_DAMAGED" );
    return t.has_flag( broken_reinforced );
}

// does this terrain join the WALL connect line (the terrain's "connects_to")?
bool joins_wall_line( const ter_t &t )
{
    static const int wall_group = get_connect_group( "WALL" ).index;
    return t.connect_to_groups.test( wall_group );
}

// a passable doorway sitting in a wall line: an open door or gate (only a
// "close" transform; open/close never inherit through copy-from), or an empty
// door/window frame — a flat, roof-bearing, wall-connected tile. open windows
// keep WINDOW and stay panels.
bool wall_opening( const ter_t &t )
{
    if( t.has_flag( ter_furn_flag::TFLAG_WINDOW ) ||
        t.has_flag( ter_furn_flag::TFLAG_DOOR ) || t.movecost <= 0 ||
        t.has_flag( ter_furn_flag::TFLAG_WALL ) ||
        t.has_flag( ter_furn_flag::TFLAG_THIN_OBSTACLE ) ||
        !joins_wall_line( t ) ) {
        return false;
    }
    return !t.close.is_null() ||
           ( t.has_flag( ter_furn_flag::TFLAG_FLAT ) &&
             t.has_flag( ter_furn_flag::TFLAG_SUPPORTS_ROOF ) );
}

// a genuinely empty window/door frame: the opening is structural, with no
// terrain sprite standing in it. open doors and closeable windows keep their
// panels and their own fg/bg composition
bool empty_frame_terrain( const ter_t &t )
{
    return t.movecost > 0 && t.open.is_null() && t.close.is_null() &&
           ( t.has_flag( ter_furn_flag::TFLAG_WINDOW ) || wall_opening( t ) );
}

// a solid wall whose sprite can clamp a door/window panel (sill + lintel) or
// back a doorway's lintel: WALL-flagged, impassable, never a panel or a fence
bool wall_terrain( const ter_t &t )
{
    return t.movecost == 0 && t.has_flag( ter_furn_flag::TFLAG_WALL ) &&
           !door_or_window( t ) &&
           !t.has_flag( ter_furn_flag::TFLAG_THIN_OBSTACLE );
}

// The same-level cutaway is for building wall assemblies, not natural earth,
// floors or freestanding fences. Doors/windows include their sill and lintel.
bool building_wall_assembly( const ter_t &t )
{
    return !t.has_flag( ter_furn_flag::TFLAG_NATURAL_UNDERGROUND ) &&
           !t.has_flag( ter_furn_flag::TFLAG_THIN_OBSTACLE ) &&
           ( wall_terrain( t ) || door_or_window( t ) || wall_opening( t ) );
}

// ground-level utility runs are horizontal surfaces, not standing barriers.
// Match the terrain's own id, never looks_like: downspouts borrow the metal-post
// sprite, and real posts must remain vertical.
bool flat_utility_terrain( const ter_t &t, const int z )
{
    static constexpr std::array<std::string_view, 7> ground_ids = {{
            "t_sewage_pipe", "t_nl_sewage_pipe", "t_nl_sewage_pipe_border",
            "t_LIXA_tube", "t_LIXA_unfolded_tube", "t_LIXA_unfolded_tube_broken",
            "t_gutter"
        }
    };
    const std::string_view id( t.id.str() );
    if( std::find( ground_ids.begin(), ground_ids.end(), id ) != ground_ids.end() ) {
        return true;
    }
    if( z <= 0 ) {
        return false;
    }
    static constexpr std::array<std::string_view, 4> roof_ids = {{
            "t_gutter_drop", "t_gutter_downspout",
            "t_vitrified_gutter_drop", "t_vitrified_downspout"
        }
    };
    return std::find( roof_ids.begin(), roof_ids.end(), id ) != roof_ids.end();
}

// freestanding recreational equipment has a vertical face, not a floor decal
bool upright_equipment_terrain( const ter_t &t )
{
    static constexpr std::array<std::string_view, 2> ids = {{ "t_monkey_bars", "t_slide" }};
    return std::find( ids.begin(), ids.end(), std::string_view( t.id.str() ) ) != ids.end();
}

// Spriteless treetops and canvas roofs are open surfaces, not hash-colored
// floors. Callers still draw them when a tileset supplies a real fg/bg sprite.
bool skip_untextured_terrain_surface( const ter_t &t )
{
    static constexpr std::array<std::string_view, 5> ids = {{
            "t_canvas_roof", "t_treetop", "t_treetop_evergreen",
            "t_treetop_dead", "t_treetop_giant_fern"
        }
    };
    return std::find( ids.begin(), ids.end(), std::string_view( t.id.str() ) ) != ids.end();
}

// Every terrain-only classification the gather loops need, resolved once per
// terrain definition. The per-tile loops otherwise repeat string-keyed flag
// lookups and id comparisons for every tile of every level.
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

terrain_class make_terrain_class( const ter_t &t )
{
    terrain_class tc;
    tc.id = t.id;
    tc.tree = t.has_flag( "TREE" );
    tc.shrub = t.has_flag( "SHRUB" );
    tc.thin_obstacle = t.has_flag( "THIN_OBSTACLE" );
    tc.str_window = t.has_flag( "WINDOW" );
    tc.str_door = t.has_flag( "DOOR" );
    tc.str_locked = t.has_flag( "LOCKED" );
    tc.tiny = t.has_flag( "TINY" );
    tc.door_or_window = door_or_window( t );
    tc.wall_opening = wall_opening( t );
    tc.empty_frame = empty_frame_terrain( t );
    tc.building_wall_assembly = building_wall_assembly( t );
    // ground ids match at any z, the roof ids only above ground
    tc.flat_utility_ground = flat_utility_terrain( t, 0 );
    tc.flat_utility_roof = flat_utility_terrain( t, 1 ) && !tc.flat_utility_ground;
    tc.upright_equipment = upright_equipment_terrain( t );
    tc.skip_untextured = skip_untextured_terrain_surface( t );
    tc.transparent = t.transparent;
    tc.enum_window = t.has_flag( ter_furn_flag::TFLAG_WINDOW );
    tc.enum_door = t.has_flag( ter_furn_flag::TFLAG_DOOR );
    tc.enum_translucent = t.has_flag( ter_furn_flag::TFLAG_TRANSLUCENT );
    tc.water_depth = terrain_water_depth( t );
    return tc;
}

using terrain_class_cache = std::unordered_map<const ter_t *, terrain_class>;

terrain_class_cache &terrain_class_cache_store()
{
    static terrain_class_cache cache;
    return cache;
}

// The definition address identifies the terrain while the definitions are
// loaded; the stored id catches a reload that reuses an address for another
// terrain. clear_sprite_lookup_cache() drops the whole cache on a tileset or
// renderer change.
const terrain_class &terrain_class_of( const ter_t &t )
{
    terrain_class_cache &cache = terrain_class_cache_store();
    const auto it = cache.find( &t );
    if( it != cache.end() && it->second.id == t.id ) {
        return it->second;
    }
    constexpr size_t max_entries = 8192;
    if( cache.size() >= max_entries ) {
        cache.clear();
    }
    const terrain_class tc = make_terrain_class( t );
    return cache.insert_or_assign( &t, tc ).first->second;
}

// Furniture that is genuinely a ground covering or horizontal walking surface.
// Do not infer this from FLAT_SURF or looks_like: tables and beds have height,
// and cardboard roofs use the same FLAT flag as cardboard floors.
bool flat_furniture( const furn_t &f )
{
    static constexpr std::array<std::string_view, 13> ids = {{
            "f_tatami",
            "f_groundsheet", "f_large_groundsheet", "f_center_groundsheet", "f_fema_groundsheet",
            "f_skin_groundsheet", "f_large_skin_groundsheet", "f_skin_center_groundsheet",
            "f_fiber_mat", "f_leather_tarp", "f_plastic_groundsheet",
            "f_cardboard_floor", "f_scrap_bridge"
        }
    };
    return std::find( ids.begin(), ids.end(), std::string_view( f.id.str() ) ) != ids.end();
}

// 2D composites a tile's bg under its fg. for a few locked/alarmed objects the
// tileset splits the sprite into bg = the body and fg = a small indicator icon
// (UC: key 1778, alarm 8855), so 3D must draw both layers or only the icon
// shows. safes and electronic safes carry no LOCKED flag, only an examine
// action. deliberately NOT "any sprite with a bg": some furniture uses the
// ground texture as bg, which must not be stood up as a billboard
bool wants_layered_face( const map_data_common_t &d )
{
    return d.has_flag( ter_furn_flag::TFLAG_LOCKED ) ||
           d.has_flag( ter_furn_flag::TFLAG_ALARMED ) ||
           d.has_flag( ter_furn_flag::TFLAG_PICKABLE ) ||
           d.has_examine( iexamine::safe ) ||
           d.has_examine( iexamine::gunsafe_el );
}

// one end of the door/window run a panel or doorway sits in. consecutive doors
// and windows — open ones and empty frames included — are one unit, so the
// scan walks over the whole run and returns the first true wall at that end. a
// run that ends in open ground, a fence, the map edge or unknown memory
// (get_ter returns nullptr) has no wall to inherit: nullptr.
template<typename TerAt>
const ter_t *panel_run_end( const tripoint_bub_ms &p, const point &step,
                            const TerAt &get_ter, tripoint_bub_ms &wall_pos )
{
    tripoint_bub_ms q = p;
    for( ;; ) {
        q += step;
        if( !get_map().inbounds( q ) ) {
            return nullptr;
        }
        const ter_t *nt = get_ter( q );
        if( nt == nullptr ) {
            return nullptr;
        }
        if( door_or_window( *nt ) || wall_opening( *nt ) ) {
            continue;
        }
        if( !wall_terrain( *nt ) ) {
            return nullptr;
        }
        wall_pos = q;
        return nt;
    }
}

// the wall sprite's vertical slice between heights z0..z1, as if a full wall
// were cut at those heights — not the whole sprite squashed into a small box
sprite_info wall_slice( const sprite_info &s, const float z0, const float z1 )
{
    sprite_info r = s;
    r.v0 = s.v1 - ( z1 / WALL_HEIGHT ) * ( s.v1 - s.v0 );
    r.v1 = s.v1 - ( z0 / WALL_HEIGHT ) * ( s.v1 - s.v0 );
    return r;
}

// connection mask (S=1, E=2, W=4, N=8) encoded by a memorized multitile
// subtile/rotation pair. The table mirrors cata_tiles::get_rotation_and_subtile:
// a map-memory tile only carries these two numbers, not its neighbors, so a
// remembered fence's bend has to be reconstructed from them.
uint8_t memory_conn_mask( const int subtile, const int rotation )
{
    const int rot = ( ( rotation % 4 ) + 4 ) % 4;
    switch( subtile ) {
        case 0: // center
            return 15;
        case 1: { // corner: 0 = S+E, 1 = S+W, 2 = W+N, 3 = E+N
            static const uint8_t corners[4] = { 1 | 2, 1 | 4, 4 | 8, 2 | 8 };
            return corners[rot];
        }
        case 2: // edge: even = N+S, odd = E+W
            return ( rot % 2 ) ? ( 2 | 4 ) : ( 1 | 8 );
        case 3: { // t_connection: the rotation names the missing arm
            static const uint8_t tees[4] = { 15 & ~8, 15 & ~2, 15 & ~1, 15 & ~4 };
            return tees[rot];
        }
        case 4: { // end_piece: 0 = toward S, 1 = W, 2 = N, 3 = E
            static const uint8_t ends[4] = { 1, 4, 8, 2 };
            return ends[rot];
        }
        default: // unconnected / open / broken
            return 0;
    }
}

// Sprite resolution repeats heavily for floors, walls, roads and remembered
// terrain. Single-variant results are position-independent and can survive
// across frames; multi-variant results still resolve per tile below.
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

sprite_lookup_cache &sprite_cache()
{
    static sprite_lookup_cache cache;
    return cache;
}

std::shared_ptr<const tileset> &sprite_cache_tileset()
{
    static std::shared_ptr<const tileset> cached;
    return cached;
}

// Per (terrain, shape) sprite and classification data for the far structural
// LOD. Kept across frames: it only depends on the tileset and the season.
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

structure_traits_cache &structure_traits_cache_store()
{
    static structure_traits_cache cache;
    return cache;
}

uint64_t g_structure_traits_generation = 0;

void clear_sprite_lookup_cache()
{
    sprite_cache().clear();
    sprite_cache_tileset().reset();
    terrain_class_cache_store().clear();
    structure_traits_cache_store().clear();
}

void retain_frame_texture( const std::shared_ptr<SDL_Texture> &texture )
{
    if( !g_recording_slot || !texture ) {
        return;
    }
    SDL_Texture *const raw = texture.get();
    auto &owners = g_recording_slot->texture_owners;
    if( owners.find( raw ) == owners.end() ) {
        owners.emplace( raw, texture );
    }
}

bool lookup_sprite_layers_3d( cata_tiles *tiles, const std::string &id,
                              const TILE_CATEGORY cat, const tripoint_bub_ms &p,
                              const int subtile, const int rota, const bool force_rota,
                              sprite_lookup_3d &out, const std::string &variant = "",
                              const std::optional<color_grading_mask> &requested_mask = std::nullopt,
                              bool frozen_fallback = false,
                              std::shared_ptr<SDL_Texture> *fg_owner = nullptr,
                              std::shared_ptr<SDL_Texture> *bg_owner = nullptr )
{
    out = sprite_lookup_3d{};
    if( !tiles ) {
        return false;
    }
    std::optional<color_grading_mask> mask = requested_mask;
    if( cat == TILE_CATEGORY::TERRAIN ) {
        const ter_str_id type( id );
        mask = type.is_valid() ? type->color_grading : std::nullopt;
    } else if( cat == TILE_CATEGORY::FURNITURE ) {
        const furn_str_id type( id );
        mask = type.is_valid() ? type->color_grading : std::nullopt;
    }

    const std::shared_ptr<const tileset> &current_tileset = tiles->get_tileset_3d();
    if( sprite_cache_tileset() != current_tileset ) {
        clear_sprite_lookup_cache();
        sprite_cache_tileset() = current_tileset;
    }
    sprite_lookup_key key{ id, variant, static_cast<int>( cat ), subtile, rota,
                           force_rota ? 1 : 0,
                           static_cast<int>( season_of_year( calendar::turn ) ) +
                           season_type::NUM_SEASONS *static_cast<int>( foliage_season_of_year( calendar::turn ) ) };
    sprite_lookup_cache &cache = sprite_cache();
    const bool graded = ( mask && mask->active() ) || frozen_fallback || variant == "frozen";
    if( const auto it = cache.find( key ); !graded && it != cache.end() ) {
        cached_sprite_lookup_3d &cached = *it->second;
        out = cached.value;
        if( fg_owner ) {
            *fg_owner = cached.fg_owner;
        }
        if( bg_owner ) {
            *bg_owner = cached.bg_owner;
        }
        if( g_recording_slot && cached.retained_serial != g_recording_slot->serial ) {
            retain_frame_texture( cached.fg_owner );
            retain_frame_texture( cached.bg_owner );
            cached.retained_serial = g_recording_slot->serial;
        }
        ++g_profile.sprite_cache_hits;
        return out.fg_tex;
    }

    sprite_layers_3d layers;
    tiles->resolve_sprite_layers_3d( id, cat, p, subtile, rota, force_rota, layers,
                                     variant, mask, frozen_fallback );
    retain_frame_texture( layers.fg_owner );
    retain_frame_texture( layers.bg_owner );
    if( fg_owner ) {
        *fg_owner = layers.fg_owner;
    }
    if( bg_owner ) {
        *bg_owner = layers.bg_owner;
    }
    out.multitile = layers.multitile;
    out.fg_count = layers.fg_count;
    out.fg_index = layers.fg_index;
    out.bg_count = layers.bg_count;
    out.bg_index = layers.bg_index;
    out.fg_rot4 = layers.rot4;
    out.fg_sprite = layers.fg_sprite;
    out.bg_sprite = layers.bg_sprite;
    out.subtile_scale = layers.subtile_scale;
    out.vehicle_z_order = layers.vehicle_z_order;
    out.offset = layers.offset;
    if( layers.resolved_id ) {
        out.resolved_id = *layers.resolved_id;
    }
    if( layers.fg ) {
        out.fg_tex = fill_sprite_info( *layers.fg, out.fg );
    }
    if( layers.bg ) {
        out.bg_tex = fill_sprite_info( *layers.bg, out.bg );
    }
    out.fg.translucent = out.bg.translucent = mask && mask->opacity < 1.0f;
    out.fg.frozen_fallback = out.bg.frozen_fallback = layers.frozen_fallback;
    if( !graded && ( layers.fg_found || layers.bg_found ) && layers.fg_variant_count <= 1 &&
        layers.bg_variant_count <= 1 ) {
        constexpr size_t max_entries = 65536;
        if( cache.size() >= max_entries ) {
            cache.clear();
        }
        auto cached = std::make_shared<cached_sprite_lookup_3d>();
        cached->id = id;
        cached->variant = variant;
        cached->value = out;
        cached->fg_owner = layers.fg_owner;
        cached->bg_owner = layers.bg_owner;
        cached->retained_serial = g_recording_slot ? g_recording_slot->serial : 0;
        const sprite_lookup_key stored_key{ cached->id, cached->variant, key.category,
                                            key.subtile, key.rota, key.force, key.season };
        cache.emplace( stored_key, std::move( cached ) );
    }
    return out.fg_tex;
}

// fg-only convenience: furniture, items, creatures, cursors, wall flanks
bool lookup_sprite( cata_tiles *tiles, const std::string &id, const TILE_CATEGORY cat,
                    const tripoint_bub_ms &p, sprite_info &out, const int rot = 0,
                    int *rot4_out = nullptr, const std::string &variant = "",
                    const std::optional<color_grading_mask> &mask = std::nullopt,
                    bool frozen_fallback = false )
{
    sprite_lookup_3d l;
    lookup_sprite_layers_3d( tiles, id, cat, p, -1, rot, true, l, variant, mask, frozen_fallback );
    out = l.fg;
    out.offset = l.offset;
    if( rot4_out ) {
        *rot4_out = l.fg_rot4;
    }
    return l.fg_tex;
}

// instances grouped by (geometry mode, atlas texture) -> one draw call each
// Shared-grid ground keeps positions in the height texture and materials here.
std::vector<Uint32> &terrain_grid_bucket_for( SDL_Texture *atlas )
{
    const auto found = g_terrain_grid.bucket_index.find( atlas );
    if( found != g_terrain_grid.bucket_index.end() ) {
        return g_terrain_grid.buckets[found->second].indices;
    }
    const size_t index = g_terrain_grid.bucket_count++;
    g_terrain_grid.bucket_index.emplace( atlas, index );
    if( index == g_terrain_grid.buckets.size() ) {
        g_terrain_grid.buckets.push_back( terrain_grid_bucket{ atlas, {} } );
    } else {
        g_terrain_grid.buckets[index].atlas = atlas;
    }
    return g_terrain_grid.buckets[index].indices;
}

// Registers a finished grid cell: its index quad, the cell-set hash and the
// upload bookkeeping. `first` is true when the cell has not been gathered yet
// this frame; the cell list and its parallel atlas list only take it once.
void commit_grid_cell( const Uint32 cell, SDL_Texture *atlas, const bool first )
{
    constexpr Uint32 grid_size = static_cast<Uint32>( TERRAIN_HEIGHT_SIZE );
    float *out = g_terrain_grid.materials.data() +
                 static_cast<size_t>( cell ) * TERRAIN_GRID_MATERIAL_FLOATS;
    if( first ) {
        g_terrain_grid.cells.push_back( cell );
        g_terrain_grid.cell_atlases.push_back( atlas );
        out[14] = 1.0f;
    }
    // The cell set and its bucket order decide the index buffer; the material
    // bytes are compared against the upload mirror instead of hashed.
    g_terrain_grid.hash = terrain_grid_hash_u32( g_terrain_grid.hash, cell );
    g_terrain_grid.hash = terrain_grid_hash_u32( g_terrain_grid.hash,
                          static_cast<uint32_t>( reinterpret_cast<uintptr_t>( atlas ) ) );
    terrain_grid_note_cell( cell );

    const Uint32 v00 = cell * 4;
    const Uint32 v10 = v00 + 1;
    const Uint32 v11 = v00 + 2;
    const Uint32 v01 = v00 + 3;
    std::vector<Uint32> &indices = terrain_grid_bucket_for( atlas );
    const size_t first_index = indices.size();
    indices.resize( first_index + 6 );
    indices[first_index] = v00;
    indices[first_index + 1] = v10;
    indices[first_index + 2] = v11;
    indices[first_index + 3] = v00;
    indices[first_index + 4] = v11;
    indices[first_index + 5] = v01;
    const point cell_xy( static_cast<int>( cell % grid_size ),
                         static_cast<int>( cell / grid_size ) );
    g_terrain_grid.min_x = std::min( g_terrain_grid.min_x, cell_xy.x );
    g_terrain_grid.min_y = std::min( g_terrain_grid.min_y, cell_xy.y );
    g_terrain_grid.max_x = std::max( g_terrain_grid.max_x, cell_xy.x );
    g_terrain_grid.max_y = std::max( g_terrain_grid.max_y, cell_xy.y );
    ++g_terrain_grid.tiles;
}

// NOLINTNEXTLINE(cata-xy)
void register_grid_ground_height( const int dx, const int dy, const graded_surface *grade,
                                  const bool transport = false, const float water_depth = 0.0f )
{
    // NOLINTNEXTLINE(cata-combine-locals-into-point)
    const int x = dx - TERRAIN_HEIGHT_ORIGIN;
    const int y = dy - TERRAIN_HEIGHT_ORIGIN;
    if( x < 0 || y < 0 || x + 1 >= TERRAIN_HEIGHT_SIZE || y + 1 >= TERRAIN_HEIGHT_SIZE ) {
        return;
    }
    const Uint32 cell = static_cast<Uint32>( y * TERRAIN_HEIGHT_SIZE + x );
    float *out = g_terrain_grid.materials.data() +
                 static_cast<size_t>( cell ) * TERRAIN_GRID_MATERIAL_FLOATS;
    const int material_flags = static_cast<int>( std::lround( out[8] ) );
    out[8] = static_cast<float>( g_shadow_only_gather ? material_flags | SHADOW_ONLY_FLAG :
                                 material_flags & ~SHADOW_ONLY_FLAG );
    const float flat = grade ? terrain_grade_height_offset( *grade ) :
                       terrain_flat_height_at_grid( x, y );
    out[12] = std::isfinite( flat ) ? flat : 0.0f;
    out[13] = !std::isfinite( flat ) ? 0.0f :
              transport && grade != nullptr ? TERRAIN_DISPLAY_TRANSPORT : TERRAIN_DISPLAY_FLAT;
    // The cell is registered by commit_grid_cell(), which knows its atlas.
    out[14] = 1.0f;
    // The shaders treat the occupancy flag as the cell's validity, so no
    // per-gather serial is stored here.
    out[15] = 0.0f;
    out[16] = std::max( water_depth, 0.0f );
    g_terrain_grid.min_x = std::min( g_terrain_grid.min_x, x );
    g_terrain_grid.min_y = std::min( g_terrain_grid.min_y, y );
    g_terrain_grid.max_x = std::max( g_terrain_grid.max_x, x );
    g_terrain_grid.max_y = std::max( g_terrain_grid.max_y, y );
}

void push_grid_ground( const int dx, const int dy, const sprite_info &spr, // NOLINT(cata-xy)
                       const float r, const float g, const float b, const int rota4 = 0,
                       const bool ghost = false, const float saturation = 1.0f,
                       const bool memory = false, const bool lod = false,
                       const std::array<float, 4> &emission = {}, const bool water = false,
                       const graded_surface *grade = nullptr, const bool transport = false,
                       const float water_depth = 0.0f )
{
    // NOLINTNEXTLINE(cata-combine-locals-into-point)
    const int x = dx - TERRAIN_HEIGHT_ORIGIN;
    const int y = dy - TERRAIN_HEIGHT_ORIGIN;
    if( x < 0 || y < 0 || x + 1 >= TERRAIN_HEIGHT_SIZE || y + 1 >= TERRAIN_HEIGHT_SIZE ) {
        return;
    }
    if( water ) {
        ++g_water_instances;
    }
    const Uint32 cell = static_cast<Uint32>( y * TERRAIN_HEIGHT_SIZE + x );
    const size_t material = static_cast<size_t>( cell ) * TERRAIN_GRID_MATERIAL_FLOATS;
    float *out = g_terrain_grid.materials.data() + material;
    // Occupancy is cleared for last frame's cells, so it doubles as "not
    // gathered yet this frame".
    const bool first_push = out[14] < 0.5f;
    out[0] = spr.u0;
    out[1] = spr.v0;
    out[2] = spr.u1;
    out[3] = spr.v1;
    out[4] = r;
    out[5] = g;
    out[6] = b;
    out[7] = saturation;
    out[8] = ( spr.atlas ? 1.0f : 0.0f ) + 2.0f + static_cast<float>( ( rota4 & 3 ) << 2 ) +
             ( ghost ? 32.0f : 0.0f ) + ( memory ? 64.0f : 0.0f ) + ( lod ? 512.0f : 0.0f ) +
             ( water ? WATER_FLAG : 0 );
    out[9] = emission[0];
    out[10] = emission[1];
    out[11] = emission[2];
    register_grid_ground_height( dx, dy, grade, transport, water_depth );
    commit_grid_cell( cell, spr.atlas, first_push );
    ++g_profile.height_instances;
}

float terrain_grid_water_depth( const int x, const int y ) // NOLINT(cata-xy)
{
    if( !terrain_height_enabled() ) {
        return 0.0f;
    }
    // NOLINTNEXTLINE(cata-combine-locals-into-point)
    const int cx = std::clamp( x, 0, TERRAIN_HEIGHT_SIZE - 2 );
    const int cy = std::clamp( y, 0, TERRAIN_HEIGHT_SIZE - 2 );
    const size_t material = ( static_cast<size_t>( cy ) * TERRAIN_HEIGHT_SIZE + cx ) *
                            TERRAIN_GRID_MATERIAL_FLOATS;
    const float *data = g_terrain_grid.materials.data() + material;
    return data[14] > 0.5f ? std::max( data[16], 0.0f ) : 0.0f;
}

// CPU counterpart of terrain_water_depth_at. Tile-centre depths interpolate
// across shared edges, so shallow/deep transitions stay continuous on both sides.
float sample_terrain_water_depth( const float x, const float y )
{
    const float gx = x - TERRAIN_HEIGHT_ORIGIN - 0.5f;
    const float gy = y - TERRAIN_HEIGHT_ORIGIN - 0.5f;
    // NOLINTNEXTLINE(cata-combine-locals-into-point)
    const int x0 = static_cast<int>( std::floor( gx ) );
    const int y0 = static_cast<int>( std::floor( gy ) );
    const float fx = gx - std::floor( gx );
    const float fy = gy - std::floor( gy );
    const float top = terrain_grid_water_depth( x0, y0 ) * ( 1.0f - fx ) +
                      terrain_grid_water_depth( x0 + 1, y0 ) * fx;
    const float bottom = terrain_grid_water_depth( x0, y0 + 1 ) * ( 1.0f - fx ) +
                         terrain_grid_water_depth( x0 + 1, y0 + 1 ) * fx;
    return top * ( 1.0f - fy ) + bottom * fy;
}

// NOLINTNEXTLINE(cata-xy)
float terrain_grid_corner_height( const int x, const int y, const int corner_x, const int corner_y )
{
    const float world_x = static_cast<float>( x + TERRAIN_HEIGHT_ORIGIN + corner_x );
    const float world_y = static_cast<float>( y + TERRAIN_HEIGHT_ORIGIN + corner_y );
    const float height = terrain_grid_surface_height( x, y, world_x, world_y );
    return height - sample_terrain_water_depth( world_x, world_y );
}

void build_terrain_cliffs()
{
    static constexpr std::array<point, 4> directions = { point::east, point::south, point::west,
                                                         point::north
                                                       };
    static constexpr std::array<std::array<point, 2>, 4> corners = {{
            { point::east, point::south_east }, // east
            { point::south_east, point::south }, // south
            { point::south, point::zero }, // west
            { point::zero, point::east }  // north
        }
    };
    const Uint32 side_base = static_cast<Uint32>( TERRAIN_HEIGHT_SAMPLE_COUNT * 4 );
    for( const Uint32 cell : g_terrain_grid.cells ) {
        // NOLINTNEXTLINE(cata-combine-locals-into-point)
        const int x = static_cast<int>( cell % TERRAIN_HEIGHT_SIZE );
        const int y = static_cast<int>( cell / TERRAIN_HEIGHT_SIZE );
        for( int dir = 0; dir < 4; ++dir ) {
            const point &step = directions[dir];
            const int nx = x + step.x;
            const int ny = y + step.y;
            float top[2];
            float bottom[2];
            float top_sum = 0.0f;
            float bottom_sum = 0.0f;
            for( int end = 0; end < 2; ++end ) {
                const point &corner = corners[dir][end];
                top[end] = terrain_grid_corner_height( x, y, corner.x, corner.y );
                const float neighbour = terrain_grid_corner_height( nx, ny, corner.x - step.x,
                                        corner.y - step.y );
                bottom[end] = std::min( top[end], neighbour );
                top_sum += top[end];
                bottom_sum += neighbour;
            }
            // The neighbour emits the opposing face when it is higher. Clamping
            // each endpoint handles a smooth neighbour crossing a flat top.
            if( top_sum <= bottom_sum + TERRAIN_CLIFF_EPSILON ||
                ( top[0] - bottom[0] <= TERRAIN_CLIFF_EPSILON &&
                  top[1] - bottom[1] <= TERRAIN_CLIFF_EPSILON ) ) {
                continue;
            }
            const Uint32 side = side_base + ( cell * 4 + static_cast<Uint32>( dir ) ) * 4;
            g_terrain_grid.hash = terrain_grid_hash_u32( g_terrain_grid.hash, side );
            g_terrain_grid.cliff_indices.insert( g_terrain_grid.cliff_indices.end(),
            { side, side + 1, side + 2, side, side + 2, side + 3 } );
        }
    }
}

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

std::vector<subtile_skin_instance> g_subtile_skins;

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

std::array<float, 4> emission_from_light( const float emitted,
        const light_color_rgb &light_color = {} )
{
    if( emitted <= 0.0f ) {
        return {};
    }
    const float gain = 3.0f * ( 1.0f - std::exp( -0.12f * emitted ) );
    const bool has_color = light_color.r > 0.0f || light_color.g > 0.0f || light_color.b > 0.0f;
    const light_color_rgb color = has_color
                                  ? light_color : light_color_rgb{ 1.0f, 0.82f, 0.6f };
    return { gain *std::clamp( color.r, 0.0f, 1.0f ),
             gain *std::clamp( color.g, 0.0f, 1.0f ),
             gain *std::clamp( color.b, 0.0f, 1.0f ), 1.0f };
}

void push_instance( instance_sink out, const float dx, const float dy,
                    const float z, const float sx, const float sy, const float sz,
                    const sprite_info &spr, const float r, const float g, const float b,
                    const bool no_discard = false, const int rota4 = 0,
                    const bool side_strip = false, const float pad_value = -1.0f,
                    const bool ghost = false, const float saturation = 1.0f,
                    const bool memory = false, const bool soft_alpha = false,
                    const bool edge_skirt = false, const int creature_relation = 0,
                    const std::array<float, 4> &emission = {}, const bool water = false,
                    const bool shadow_only = false, const float flat_angle_rad = 0.0f )
{
    if( water ) {
        ++g_water_instances;
    }
    out.data[0] = dx;
    out.data[1] = dy;
    out.data[2] = z;
    out.data[3] = sx;
    out.data[4] = sy;
    out.data[5] = sz;
    out.data[6] = spr.u0;
    out.data[7] = spr.v0;
    out.data[8] = spr.u1;
    out.data[9] = spr.v1;
    out.data[10] = r;
    out.data[11] = g;
    out.data[12] = b;
    // color alpha carries the tile light's saturation (1 = full color,
    // 0 = grayscale), matching 2D's lit shader low-light drain
    out.data[13] = saturation;
    // bit0: textured, bit1: no alpha cutout (ground layer),
    // bit2-3: top-face uv quarter turns, bit4: side faces sample the
    // horizontal strip at pad (the sprite's opaque bottom edge),
    // bit5: ghost — dithered 50% transparency (levels above an indoor column),
    // bit6: memory — map-memory look, unlit (2D leaves remembered tiles
    // unlit and recolors them through the MEMORY_MAP_MODE preset),
    // bit7: soft alpha — dithered translucency proportional to the sampled
    // alpha, for field sprites whose semi-transparent pixels 2D would blend
    // bit8: silhouette side — transpose linequad UV so the run follows sprite v
    // while sampling a fixed sprite-u edge column (independent of world rotation)
    // bit9: distant structural LOD — terrain3d stores a composite-only mask in
    // the offscreen alpha channel so tilt-shift never blurs detailed terrain
    // bit10: same-level wall — solid lower third, dithered fade, transparent top
    // bit11-13: hostile / neutral / friendly creature outline for the composite
    // bit14: water top surface, exported through the emissive target's alpha
    // bit15: shadow-only geometry, hidden from color and camera-depth passes
    // bit16: light-transmitting structure, visible everywhere except shadow depth
    // bit17: light-transmitting door/window opening, used as a sun-portal source
    // bit18: terrain-height deformation, bit19: cursor overlay excluded from occlusion holes
    // bit20: sprite alpha is visible opacity, drawn in the transparent pass
    // bit21: vertex RGB is part of the source color (glyph fallback)
    // pad: translucent billboard opacity, side-strip v, or the run direction for
    // MODE_LINEQUAD (0 = E-W). Flat decals instead pass flat_angle_rad (radians
    // about the quad centre) through the same slot; every other quad leaves it
    // 0 = axis aligned.
    out.data[14] = ( spr.atlas ? 1.0f : 0.0f ) + ( no_discard ? 2.0f : 0.0f ) +
                   static_cast<float>( ( rota4 & 3 ) << 2 ) + ( side_strip ? 16.0f : 0.0f ) +
                   ( ghost ? 32.0f : 0.0f ) + ( memory ? 64.0f : 0.0f ) +
                   ( soft_alpha ? 128.0f : 0.0f ) + ( edge_skirt ? 256.0f : 0.0f ) +
                   static_cast<float>( creature_relation ) + ( water ? WATER_FLAG : 0 ) +
                   ( shadow_only || g_shadow_only_gather ? SHADOW_ONLY_FLAG : 0 ) +
                   ( spr.translucent ? static_cast<float>( INST_FLAG_TRANSLUCENT ) : 0.0f ) +
                   ( spr.vertex_color_is_source ? static_cast<float>( INST_FLAG_SOURCE_RGB ) : 0.0f );
    out.data[15] = flat_angle_rad != 0.0f ? flat_angle_rad
                   : pad_value >= 0.0f ? pad_value
                   : spr.translucent ? spr.opacity
                   : ( side_strip ? spr.v1 - 0.02f * ( spr.v1 - spr.v0 ) : 0.0f );
    out.data[16] = emission[0];
    out.data[17] = emission[1];
    out.data[18] = emission[2];
    out.data[19] = emission[3];
    out.data[20] = std::isnan( g_emit_logical_z ) ? z : g_emit_logical_z;
}

void mark_cursor( std::vector<float> &out )
{
    constexpr size_t stride = INSTANCE_STRIDE / sizeof( float );
    if( out.size() >= stride ) {
        out[out.size() - stride + 14] += static_cast<float>( CURSOR_FLAG );
    }
}

void mark_terrain_height( std::vector<float> &out )
{
    constexpr size_t stride = INSTANCE_STRIDE / sizeof( float );
    if( out.size() >= stride ) {
        out[out.size() - stride + 14] += static_cast<float>( TERRAIN_HEIGHT_FLAG );
        ++g_profile.height_instances;
    }
}

void mark_water_surface( std::vector<float> &out )
{
    constexpr size_t stride = INSTANCE_STRIDE / sizeof( float );
    if( out.size() >= stride ) {
        out[out.size() - stride + 14] += static_cast<float>( WATER_FLAG );
        ++g_water_instances;
    }
}

void mark_same_level_wall( std::vector<float> &out, const bool current_level,
                           const terrain_class &tc )
{
    constexpr size_t stride = INSTANCE_STRIDE / sizeof( float );
    if( !g_same_level_only || !current_level || !tc.building_wall_assembly ||
        out.size() < stride ) {
        return;
    }
    // Keep full-height geometry. The fragment shader fades the wall assembly
    // from a solid lower third to a fully transparent upper half.
    out[out.size() - stride + 14] += 1024.0f;
}

void mark_sun_transparent( std::vector<float> &out, const bool transmits_sun,
                           const bool sun_portal = false )
{
    constexpr size_t stride = INSTANCE_STRIDE / sizeof( float );
    if( !transmits_sun || out.size() < stride ) {
        return;
    }
    out[out.size() - stride + 14] += static_cast<float>( SUN_TRANSPARENT_FLAG );
    if( sun_portal ) {
        out[out.size() - stride + 14] += static_cast<float>( SUN_PORTAL_FLAG );
    }
}

void push_lod_instance( instance_sink out, const float dx, const float dy,
                        const float z, const float sx, const float sy, const float sz,
                        const sprite_info &spr, const float r, const float g, const float b,
                        const bool no_discard = false, const int rota4 = 0 )
{
    push_instance( out, dx, dy, z, sx, sy, sz, spr, r, g, b, no_discard, rota4 );
    out.data[14] += 512.0f;
}

// A ground-level utility keeps its full horizontal sprite and extends the
// actual alpha silhouette down to the floor. Runs with the same boundary are
// merged so pixel-art detail does not turn into one instance per pixel.
int push_utility_shell( std::vector<float> &top_out, std::vector<float> &side_out,
                        const float dx, const float dy, const float wz,
                        const sprite_info &spr, const float r, const float g, const float b,
                        const int rota4, const bool ghost, const float saturation,
                        const bool memory, const std::array<float, 4> &emission = {} )
{
    push_instance( top_out, dx, dy, wz + FLAT_UTILITY_Z, 1.0f, 1.0f, 1.0f, spr,
                   r, g, b, false, rota4, false, -1.0f, ghost, saturation, memory,
                   false, false, 0, emission );
    int emitted = 1;
    const float side_base = wz - 0.001f;
    const float side_height = FLAT_UTILITY_Z + 0.001f;
    const int rot = rota4 & 3;

    const auto inverse_point = [rot]( const float u, const float v, float & x, float & y ) {
        if( rot == 1 ) {
            x = 1.0f - v;
            y = u;
        } else if( rot == 2 ) {
            x = 1.0f - u;
            y = 1.0f - v;
        } else if( rot == 3 ) {
            x = v;
            y = 1.0f - u;
        } else {
            x = u;
            y = v;
        }
    };
    const auto inverse_direction = [rot]( const float u, const float v, float & x, float & y ) {
        if( rot == 1 ) {
            x = -v;
            y = u;
        } else if( rot == 2 ) {
            x = -u;
            y = -v;
        } else if( rot == 3 ) {
            x = v;
            y = -u;
        } else {
            x = u;
            y = v;
        }
    };

    const auto emit_edge = [&]( const float lo, const float hi, const float fixed,
                                const float uv_lo, const float uv_hi, const float uv_fixed,
    const bool along_x ) {
        if( hi <= lo ) {
            return;
        }
        sprite_info edge = spr;
        const auto atlas_u = [&]( const float u ) {
            return spr.u0 + u * ( spr.u1 - spr.u0 );
        };
        const auto atlas_v = [&]( const float v ) {
            return spr.v0 + v * ( spr.v1 - spr.v0 );
        };
        if( along_x ) {
            edge.u0 = atlas_u( uv_lo );
            edge.u1 = atlas_u( uv_hi );
            edge.v0 = edge.v1 = atlas_v( uv_fixed );
        } else {
            edge.u0 = edge.u1 = atlas_u( uv_fixed );
            edge.v0 = atlas_v( uv_lo );
            edge.v1 = atlas_v( uv_hi );
        }

        const float cx = along_x ? ( lo + hi ) * 0.5f : fixed;
        const float cy = along_x ? fixed : ( lo + hi ) * 0.5f;
        float wx;
        float wy;
        float dirx;
        float diry;
        inverse_point( cx, cy, wx, wy );
        inverse_direction( along_x ? 1.0f : 0.0f, along_x ? 0.0f : 1.0f, dirx, diry );
        const float run_pad = std::abs( diry ) > 0.5f ? 1.0f : 0.0f;
        const bool reversed = run_pad == 0 ? dirx < 0.0f : diry < 0.0f;
        if( reversed ) {
            if( along_x ) {
                std::swap( edge.u0, edge.u1 );
            } else {
                std::swap( edge.v0, edge.v1 );
            }
        }
        push_instance( side_out, dx + wx, dy + wy, side_base, hi - lo, side_height, 1.0f,
                       edge, r, g, b, false, 0, false, run_pad, ghost, saturation, memory,
                       false, !along_x );
        ++emitted;
    };

    const int w = std::max( spr.px_w, 1 );
    const int h = std::max( spr.px_h, 1 );
    sprite_alpha_profile fallback;
    const sprite_alpha_profile *profile = spr.alpha_profile.get();
    if( profile == nullptr || static_cast<int>( profile->top.size() ) < w ||
        static_cast<int>( profile->bottom.size() ) < w ||
        static_cast<int>( profile->left.size() ) < h ||
        static_cast<int>( profile->right.size() ) < h ) {
        fallback.top.assign( w, 0 );
        fallback.bottom.assign( w, h - 1 );
        fallback.left.assign( h, 0 );
        fallback.right.assign( h, w - 1 );
        profile = &fallback;
    }

    for( int x = 0; x < w; ) {
        const int edge = profile->top[x];
        if( edge < 0 ) {
            ++x;
            continue;
        }
        const int begin = x;
        int end = begin + 1;
        while( end < w && profile->top[end] == edge ) {
            ++end;
        }
        emit_edge( begin / static_cast<float>( w ), end / static_cast<float>( w ),
                   edge / static_cast<float>( h ), ( begin + 0.5f ) / w, ( end - 0.5f ) / w,
                   ( edge + 0.5f ) / h, true );
        x = end;
    }
    for( int x = 0; x < w; ) {
        const int edge = profile->bottom[x];
        if( edge < 0 ) {
            ++x;
            continue;
        }
        const int begin = x;
        int end = begin + 1;
        while( end < w && profile->bottom[end] == edge ) {
            ++end;
        }
        emit_edge( begin / static_cast<float>( w ), end / static_cast<float>( w ),
                   ( edge + 1.0f ) / h, ( begin + 0.5f ) / w, ( end - 0.5f ) / w,
                   ( edge + 0.5f ) / h, true );
        x = end;
    }
    for( int y = 0; y < h; ) {
        const int edge = profile->left[y];
        if( edge < 0 ) {
            ++y;
            continue;
        }
        const int begin = y;
        int end = begin + 1;
        while( end < h && profile->left[end] == edge ) {
            ++end;
        }
        emit_edge( begin / static_cast<float>( h ), end / static_cast<float>( h ),
                   edge / static_cast<float>( w ), ( begin + 0.5f ) / h, ( end - 0.5f ) / h,
                   ( edge + 0.5f ) / w, false );
        y = end;
    }
    for( int y = 0; y < h; ) {
        const int edge = profile->right[y];
        if( edge < 0 ) {
            ++y;
            continue;
        }
        const int begin = y;
        int end = begin + 1;
        while( end < h && profile->right[end] == edge ) {
            ++end;
        }
        emit_edge( begin / static_cast<float>( h ), end / static_cast<float>( h ),
                   ( edge + 1.0f ) / w, ( begin + 0.5f ) / h, ( end - 0.5f ) / h,
                   ( edge + 0.5f ) / w, false );
        y = end;
    }
    return emitted;
}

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

// unproject a logical pixel through the cached camera onto the view level's
// rendered ground surface (z = 0 in scene space before height displacement)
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
    if( terrain_height_enabled() && g_center.z() == 0 ) {
        const float far_t = std::max( 64.0f, t + 64.0f + 2.0f *
                                      std::max( std::abs( g_terrain_height.min_z ), std::abs( g_terrain_height.max_z ) ) );
        const float grid_eye_x = g_eye.x - TERRAIN_HEIGHT_ORIGIN;
        const float grid_eye_y = g_eye.y - TERRAIN_HEIGHT_ORIGIN;
        // NOLINTNEXTLINE(cata-combine-locals-into-point)
        int tx = static_cast<int>( std::floor( grid_eye_x ) );
        int ty = static_cast<int>( std::floor( grid_eye_y ) );
        // At an exact grid boundary, a negative ray starts in the cell behind it.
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
            float leave_x = infinity;
            float leave_y = infinity;
            if( ray.x > 0.0f ) {
                leave_x = ( cell_x + 1.0f - g_eye.x ) / ray.x;
            } else if( ray.x < 0.0f ) {
                leave_x = ( cell_x - g_eye.x ) / ray.x;
            }
            if( ray.y > 0.0f ) {
                leave_y = ( cell_y + 1.0f - g_eye.y ) / ray.y;
            } else if( ray.y < 0.0f ) {
                leave_y = ( cell_y - g_eye.y ) / ray.y;
            }
            const float leave = std::min( { far_t, leave_x, leave_y } );

            // Each cell has two planar triangles. Split the ray at their shared
            // diagonal so every segment has one affine height function.
            std::array<float, 2> ends{ leave, leave };
            int segment_count = 1;
            const float diagonal_denominator = ray.x - ray.y;
            if( std::abs( diagonal_denominator ) > 1e-8f ) {
                const float diagonal = ( cell_x - cell_y - g_eye.x + g_eye.y ) /
                                       diagonal_denominator;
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
            // Report the continuous hit position so the subtile picking built on
            // top of this stays height-aware too. Clamp into the entered cell:
            // a hit exactly on its boundary would floor into the neighbour.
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
                    return std::nullopt;
                }
                // A flat cliff cell can rise above the ray at a cell boundary.
                // Its vertical face is the first hit, owned by the cell entered.
                if( !first_cell && segment == 0 && previous_exit_d >= 0.0f && start_d <= 0.0f ) {
                    return hit_position( segment_start );
                }
                // Height is affine on this segment, so this bracket contains its
                // only crossing and the hit certainly belongs to the current tile.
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
    return std::make_pair( g_eye.x + ray.x * t, g_eye.y + ray.y * t );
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
// switched off. the vision-range bonus (get_vision_threshold) already feeds
// the 3D visibility cache, so only the color transform is missing here.
bool nv_tint_active()
{
    return get_avatar().get_vision_modes()[NV_GOGGLES] &&
           get_option<bool>( "NV_GREEN_TOGGLE" );
}

enum region_cell_state : uint8_t {
    REGION_OUTSIDE = 0,
    REGION_ACTIVE,
    REGION_COARSE_SKIP,
    REGION_FRUSTUM_SKIP
};

struct region_cull_mask {
    std::array<uint8_t, MAPSIZE *MAPSIZE> state{};
    bool any_submaps = false;
    bool any_active = false;
    int skipped_submaps = 0;
};

region_cull_mask build_region_cull_mask( map &here, const avatar &you,
        const tripoint_bub_ms &center, const int zlev, const int lowest_vis_z,
        const visibility_variables &vis_vars, const view_frustum &frustum,
        const view_frustum *caster_frustum )
{
    region_cull_mask result;
    const int cz = center.z();
    const int dz = zlev - cz;
    const float wz = dz * LEVEL_HEIGHT;
    const int radius = dz >= 0 ? VIEW_RADIUS : REGION_RADIUS;
    const int min_x = std::max( 0, center.x() - radius );
    const int max_x = std::min( MAPSIZE_X - 1, center.x() + radius );
    const int min_y = std::max( 0, center.y() - radius );
    const int max_y = std::min( MAPSIZE_Y - 1, center.y() + radius );
    if( min_x > max_x || min_y > max_y ) {
        return result;
    }
    const level_cache &cache = here.get_cache_ref( zlev );
    const bool stale_lower = dz < 0 && zlev < lowest_vis_z;
    const auto clear_light = []( const lit_level ll ) {
        return ll == lit_level::LOW || ll == lit_level::LIT || ll == lit_level::BRIGHT;
    };

    for( int smy = min_y / SEEY; smy <= max_y / SEEY; ++smy ) {
        for( int smx = min_x / SEEX; smx <= max_x / SEEX; ++smx ) {
            result.any_submaps = true;
            const int x0 = std::max( min_x, smx * SEEX );
            const int x1 = std::min( max_x, smx * SEEX + SEEX - 1 );
            const int y0 = std::max( min_y, smy * SEEY );
            const int y1 = std::min( max_y, smy * SEEY + SEEY - 1 );
            uint8_t &state = result.state[smx + smy * MAPSIZE];
            if( !bounds_in_frusta( frustum, caster_frustum, static_cast<float>( x0 - center.x() ),
                                   static_cast<float>( y0 - center.y() ),
                                   static_cast<float>( x1 + 1 - center.x() ),
                                   static_cast<float>( y1 + 1 - center.y() ), wz ) ) {
                state = REGION_FRUSTUM_SKIP;
                ++result.skipped_submaps;
                continue;
            }
            // The view level draws fog for invisible tiles without memory, so
            // only camera culling is valid there. Other levels emit nothing for
            // an invisible tile without memory and can use the coarse rules.
            if( dz == 0 ) {
                state = REGION_ACTIVE;
                result.any_active = true;
                continue;
            }

            // Upper structures must remain shadow candidates even when the
            // player cannot see or remember them.  Their instances are marked
            // shadow-only later, so this does not reveal live map information.
            const bool needs_shadow_casters = dz > 0 && caster_frustum != nullptr;
            bool potentially_visible = needs_shadow_casters;
            if( !stale_lower && !potentially_visible ) {
                if( dz > 0 && ( vis_vars.u_clairvoyance > 0 || vis_vars.clairvoyance_field ) ) {
                    potentially_visible = true;
                } else {
                    for( int y = y0; y <= y1 && !potentially_visible; ++y ) {
                        for( int x = x0; x <= x1; ++x ) {
                            if( dz > 0 ) {
                                potentially_visible = cache.seen_cache[x][y] > 0.0f ||
                                                      cache.camera_cache[x][y] > 0.0f ||
                                                      cache.floor_blocked_seen_cache[x][y] > 0.0f;
                            } else {
                                potentially_visible = clear_light( cache.visibility_cache[x][y] );
                            }
                            if( potentially_visible ) {
                                break;
                            }
                        }
                    }
                }
            }

            bool uniform_open_air = false;
            if( potentially_visible ) {
                const tripoint_bub_ms first( x0, y0, zlev );
                const submap *sm = here.maptile_at( first ).wrapped_submap();
                if( sm && sm->is_uniform() ) {
                    const ter_id t = sm->get_ter( point_sm_ms::zero );
                    uniform_open_air = t && t->has_flag( ter_furn_flag::TFLAG_NO_FLOOR );
                }
            }

            bool vehicle_in_open_air = false;
            if( uniform_open_air && cache.get_veh_in_active_range() ) {
                for( int y = y0; y <= y1 && !vehicle_in_open_air; ++y ) {
                    for( int x = x0; x <= x1; ++x ) {
                        if( cache.get_veh_exists_at( tripoint_bub_ms( x, y, zlev ) ) ) {
                            vehicle_in_open_air = true;
                            break;
                        }
                    }
                }
            }

            if( !potentially_visible || ( uniform_open_air && !vehicle_in_open_air ) ) {
                const tripoint_bub_ms first( x0, y0, zlev );
                const tripoint_bub_ms last( x1, y1, zlev );
                if( !you.has_map_memory_in_region( here.get_abs( first ), here.get_abs( last ) ) ) {
                    state = REGION_COARSE_SKIP;
                    ++result.skipped_submaps;
                    continue;
                }
            }
            state = REGION_ACTIVE;
            result.any_active = true;
        }
    }
    return result;
}

// Terrain orientation is mostly camera-independent, but known connections also
// consult visibility, transparency and map memory. Validate all of those inputs
// and clear the cache whenever the 3D memory sweep writes new remembered tiles.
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

orientation_cache_map &orientation_cache()
{
    static orientation_cache_map cache;
    return cache;
}

void clear_orientation_cache()
{
    orientation_cache().clear();
}

template<typename Compute>
const orientation_cache_entry &cached_orientation( map &here, const avatar &you,
        const tripoint_bub_ms &p, const int query, Compute &&compute )
{
    const orientation_cache_key key{ here.get_abs( p ), query };
    const uint64_t draw_cache_revision = here.draw_cache_revision();
    const level_cache &level = here.get_cache_ref( p.z() );
    const bool memory_visible = you.should_show_map_memory();
    orientation_cache_map &cache = orientation_cache();
    auto it = cache.find( key );
    // Map revisions cover geometry and decoration changes; the per-level
    // generation separately catches visibility rebuilds between invalidations.
    if( it != cache.end() &&
        draw_cache_revision != std::numeric_limits<uint64_t>::max() &&
        it->second.draw_cache_revision == draw_cache_revision &&
        it->second.visibility_generation == level.visibility_generation &&
        it->second.memory_visible == memory_visible ) {
        ++g_profile.orientation_cache_hits;
        return it->second;
    }
    if( it == cache.end() ) {
        constexpr size_t max_entries = 65536;
        if( cache.size() >= max_entries ) {
            cache.clear();
        }
        it = cache.emplace( key, orientation_cache_entry{} ).first;
    }
    it->second = orientation_cache_entry{};
    it->second.draw_cache_revision = draw_cache_revision;
    it->second.visibility_generation = level.visibility_generation;
    it->second.memory_visible = memory_visible;
    compute( it->second );
    return it->second;
}

void terrain_rota_subtile_cached( cata_tiles *tiles, map &here, const avatar &you,
                                  const tripoint_bub_ms &p, int &rota, int &subtile )
{
    const orientation_cache_entry &entry = cached_orientation( here, you, p, 0,
    [&]( orientation_cache_entry & out ) {
        tiles->get_terrain_rota_subtile( p, out.rota, out.subtile );
    } );
    rota = entry.rota;
    subtile = entry.subtile;
}

uint8_t terrain_connections_cached( map &here, const avatar &you,
                                    const tripoint_bub_ms &p,
                                    const std::bitset<NUM_TERCONN> &connect_groups,
                                    const bool include_wall_surfaces )
{
    return cached_orientation( here, you, p, include_wall_surfaces ? 2 : 1,
    [&]( orientation_cache_entry & out ) {
        out.connections = here.get_known_connections( p, connect_groups, {}, include_wall_surfaces );
    } ).connections;
}

// Sub-tile (0.125 m) vehicles: 2D draws a whole SET of parts per tile through
// vehicle::get_subtile_sprites, each with its own sub-tile offset, scale and
// continuous facing. The one-display-part-per-tile vehicle shell below cannot
// express that, so these vehicles draw their 2D sprite set as flat ground
// decals at every distance. This mirrors cata_tiles::draw_subtile_vpart_entry
// and the geometry draw_sprite_at prepares for it; the 2D path is untouched.
// Returns a sprite for the compact shadow proxy, when anything was drawn.
// NOLINTNEXTLINE(cata-xy)
std::optional<sprite_info> gather_subtile_vehicle_skin( cata_tiles *tiles, const vehicle &veh,
        const optional_vpart_position &ovp, const tripoint_bub_ms &p,
        const int dx, const int dy, const float wz, const bool ghost,
        const float shade, const float saturation, int &count )
{
    // the identical inputs 2D's live-vehicle branch uses
    const tripoint_rel_ms &world_rel = veh.part( ovp->part_index() ).precalc[0];
    const std::vector<vehicle_part_sprite> parts =
        veh.get_subtile_sprites( world_rel, !veh.is_passenger( get_player_character() ) );
    if( parts.empty() ) {
        return std::nullopt;
    }
    // vehicle lights: the same scan the classic shell performs
    std::array<float, 4> emission{};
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
        emission = emission_from_light( info.bonus, info.light_color );
        break;
    }
    std::optional<sprite_info> shadow_sprite;
    const auto emit_skin = [&]( const subtile_skin_instance & skin ) {
        g_subtile_skins.push_back( skin );
        ++count;
    };
    const auto push_layer = [&]( const vehicle_part_sprite & entry, const sprite_lookup_3d & vl,
    const sprite_info & base, const bool foreground ) {
        if( count >= MAX_DRAW_INSTANCES ) {
            return;
        }
        sprite_info spr = base;
        if( entry.tint ) {
            // 2D recolors painted parts through tileset::get_tinted_tile; keep
            // the untinted sprite when that recolor is unavailable
            const int sprite_index = foreground ? vl.fg_sprite : vl.bg_sprite;
            std::shared_ptr<SDL_Texture> owner;
            if( const auto painted_data = tiles->resolve_tinted_sprite_3d( sprite_index, *entry.tint,
                                          owner ) ) {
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
        // draw_sprite_at: the axes swap on odd frames of a multi-frame tile,
        // and tiles opting out of subtile_scale never scale
        float scale_x = entry.scale_x;
        float scale_y = entry.scale_y;
        if( !vl.subtile_scale ) {
            scale_x = 1.0f;
            scale_y = 1.0f;
        } else if( frames >= 2 && ( frame % 2 ) == 1 ) {
            std::swap( scale_x, scale_y );
        }
        // draw_sprite_at: the full angle for a single sprite, the residual
        // around the picked orientation frame otherwise
        double angle_deg = entry.exact_angle_deg;
        if( frames > 1 ) {
            const double snapped = frames == 2 ? ( ( frame % 2 ) == 1 ? 90.0 : 0.0 )
                                   : static_cast<double>( frame ) * 90.0;
            double residual = std::fmod( angle_deg - snapped + 540.0, 360.0 ) - 180.0;
            if( frames == 2 && std::abs( residual ) > 90.0 ) {
                residual = residual > 0.0 ? residual - 180.0 : residual + 180.0;
            }
            angle_deg = residual;
        }
        // 32 tileset pixels = one tile, as everywhere else in this renderer
        const float raw_w = spr.px_w / 32.0f;
        const float raw_h = spr.px_h / 32.0f;
        if( raw_w <= 0.0f || raw_h <= 0.0f ) {
            return;
        }
        const float quad_w = raw_w * scale_x;
        const float quad_h = raw_h * scale_y;
        // anchor_to_tile_center (sprite_geometry.h): the scaled sprite centre
        // orbits the tile centre + the sub-tile offset, and the quad itself
        // carries the spin (terrain3d.vert mode 5, a_inst_pad)
        const float anchor_x = static_cast<float>( dx ) + 0.5f + entry.offset_x;
        const float anchor_y = static_cast<float>( dy ) + 0.5f + entry.offset_y;
        const float vx = ( vl.offset.x / 32.0f + raw_w * 0.5f - 0.5f ) * scale_x;
        const float vy = ( vl.offset.y / 32.0f + raw_h * 0.5f - 0.5f ) * scale_y;
        constexpr double deg_to_rad = 0.017453292519943295;
        const double rad = angle_deg * deg_to_rad;
        const float cs = static_cast<float>( std::cos( rad ) );
        const float sn = static_cast<float>( std::sin( rad ) );
        const float cx = anchor_x + vx * cs - vy * sn;
        const float cy = anchor_y + vx * sn + vy * cs;
        subtile_skin_instance skin;
        skin.decal.atlas = spr.atlas;
        // rota4 stays 0: the continuous angle already carries the facing, just
        // like 2D's exact_angle_deg path, which sets no quarter-turn code
        push_instance( skin.decal.f, cx - quad_w * 0.5f, cy - quad_h * 0.5f,
                       wz + VEH_DECAL_Z, quad_w, quad_h, 1.0f, spr,
                       shade, shade, shade, false, 0, false, -1.0f, ghost, saturation,
                       false, false, false, 0, emission, false, false,
                       static_cast<float>( rad ) );
        skin.z_order = vl.vehicle_z_order.value_or( entry.z_order );
        skin.sort_y = static_cast<float>( p.y() ) + entry.offset_y;
        skin.roof = entry.is_roof;
        skin.background = !foreground;
        emit_skin( skin );
        if( foreground && !shadow_sprite ) {
            shadow_sprite = spr;
        }
    };
    // a decal at the bare tile origin: 2D draws the cargo marker and tied-down
    // furniture without the part's offset/scale/rotation
    const auto push_tile_decal = [&]( const vehicle_part_sprite & entry, const sprite_info & spr,
                                      const float z, const float sx, const float sy,
    const point & sheet_offset, const int rot4 ) {
        if( count >= MAX_DRAW_INSTANCES ) {
            return;
        }
        subtile_skin_instance skin;
        skin.decal.atlas = spr.atlas;
        push_instance( skin.decal.f, static_cast<float>( dx ) + sheet_offset.x / 32.0f,
                       static_cast<float>( dy ) + sheet_offset.y / 32.0f, z, sx, sy, 1.0f, spr,
                       shade, shade, shade, false, rot4, false, -1.0f, ghost, saturation,
                       false, false, false, 0, emission );
        skin.z_order = entry.z_order;
        skin.sort_y = static_cast<float>( p.y() ) + entry.offset_y;
        skin.roof = entry.is_roof;
        skin.background = false;
        emit_skin( skin );
    };
    for( const vehicle_part_sprite &entry : parts ) {
        sprite_lookup_3d vl;
        lookup_sprite_layers_3d( tiles, "vp_" + entry.id.str(), TILE_CATEGORY::VEHICLE_PART, p,
                                 entry.subtile, entry.rotation, false, vl, entry.variant );
        if( vl.bg_tex ) {
            push_layer( entry, vl, vl.bg, false );
        }
        if( vl.fg_tex ) {
            push_layer( entry, vl, vl.fg, true );
        }
        if( !shadow_sprite && ( vl.fg_tex || vl.bg_tex ) ) {
            shadow_sprite = vl.fg_tex ? vl.fg : vl.bg;
        }
        if( entry.has_cargo && count < MAX_DRAW_INSTANCES ) {
            sprite_info hspr;
            if( lookup_sprite( tiles, "highlight_item", TILE_CATEGORY::NONE, p, hspr ) ) {
                push_tile_decal( entry, hspr, wz + VEH_DECAL_Z, 1.0f, 1.0f, point::zero, 0 );
            }
        }
        if( !entry.carried_furn.empty() && count < MAX_DRAW_INSTANCES ) {
            sprite_lookup_3d fl;
            lookup_sprite_layers_3d( tiles, entry.carried_furn, TILE_CATEGORY::FURNITURE, p, 0, 0,
                                     false, fl );
            if( fl.fg_tex ) {
                push_tile_decal( entry, fl.fg, wz + VEH_DECAL_Z, fl.fg.px_w / 32.0f,
                                 fl.fg.px_h / 32.0f, fl.offset, fl.fg_rot4 );
            }
        }
    }
    return shadow_sprite;
}

// One far submap's structural LOD, generated once and replayed for any camera
// position. Positions are stored relative to the submap and heights relative to
// the level base, so the view centre only enters when a block is replayed.
struct far_block {
    struct bucket_ref {
        int mode = 0;
        SDL_Texture *atlas = nullptr;
    };
    struct instance {
        uint16_t bucket = 0;
        bool height = false; // z carries a reference-relative terrain height
        float data[INSTANCE_STRIDE / sizeof( float )] {};
    };
    struct cell { // NOLINT(cata-xy)
        // Compact on purpose: a cached block holds one of these per grid cell.
        uint8_t lx = 0;
        uint8_t ly = 0;
        bool height = false;
        SDL_Texture *atlas = nullptr;
        float material[TERRAIN_GRID_MATERIAL_FLOATS] {};
    };
    struct tile {
        uint32_t first_instance = 0;
        uint32_t first_cell = 0;
        uint8_t memory_instances = 0;
        uint8_t structure_instances = 0;
        uint8_t memory_cells = 0;
        uint8_t structure_cells = 0;
        bool memory_tile = false;
    };
    std::vector<bucket_ref> buckets;
    std::vector<instance> instances;
    std::vector<cell> cells;
    std::vector<tile> tiles; // SEEX * SEEY entries, index ly * SEEX + lx
    // Heightfield reference the stored heights were measured against.
    double reference_m = 0.0;
    bool has_memory = false;
    uint64_t memory_signature = 0;
    uint64_t memory_epoch = 0;
    uint64_t neighbor_signature = 0;
    uint64_t validated_frame = 0;
    uint64_t validated_revision = 0;
    // Last frame this block was replayed; the eviction order when the cache fills.
    uint64_t last_used = 0;
};

struct far_block_key {
    tripoint_abs_sm pos;
    uint64_t stamp = 0;
    uint64_t generation = 0;
    bool has_memory = false;
    bool operator==( const far_block_key &other ) const {
        return pos == other.pos && stamp == other.stamp && generation == other.generation &&
               has_memory == other.has_memory;
    }
};

struct far_block_key_hash {
    size_t operator()( const far_block_key &key ) const {
        size_t h = std::hash<int> {}( key.pos.x() );
        h = h * 1000003u + static_cast<size_t>( key.pos.y() );
        h = h * 1000003u + static_cast<size_t>( key.pos.z() );
        h = h * 1000003u + static_cast<size_t>( key.stamp );
        h = h * 1000003u + static_cast<size_t>( key.generation );
        h = h * 1000003u + ( key.has_memory ? 1u : 0u );
        return h;
    }
};

using far_block_cache = std::unordered_map<far_block_key, far_block, far_block_key_hash>;

constexpr size_t FAR_BLOCK_CACHE_MAX = 1024;
// A block's neighbours are re-read this often, or when the map buffer changed.
// A neighbour edit only alters the connection shape of edge tiles.
constexpr uint64_t FAR_BLOCK_REVALIDATE_FRAMES = 16;
// Blocks generated per frame, bounded by time. A submap the budget could not
// reach is left undrawn for this frame instead of being walked tile by tile,
// so filling the cache cannot hitch a frame.
constexpr int FAR_BLOCK_GENERATE_PER_FRAME = 256;
constexpr Uint64 FAR_BLOCK_TIME_BUDGET_MS = 6;
// Bumped whenever the avatar's map memory changes, which the far memory tiles
// are drawn from.
uint64_t g_far_memory_epoch = 0;

uint64_t far_snapshot_stamp( const distant_terrain_snapshot *snapshot )
{
    if( !snapshot ) {
        return 0;
    }
    return ( snapshot->geometry_stamp.first ^ 0x9e3779b97f4a7c15ULL ) * TERRAIN_GRID_HASH_PRIME +
           snapshot->geometry_stamp.second;
}

// Hash of the 144 memorized tiles a far submap draws its memory variant from.
uint64_t far_memory_signature( const avatar &you, const tripoint_abs_ms &sm_abs )
{
    uint64_t signature = TERRAIN_GRID_HASH_BASIS;
    const auto mix = [&signature]( const uint64_t value ) {
        signature = ( signature ^ value ) * TERRAIN_GRID_HASH_PRIME;
    };
    for( int ly = 0; ly < SEEY; ++ly ) {
        for( int lx = 0; lx < SEEX; ++lx ) {
            const memorized_tile &mem = you.get_memorized_tile( sm_abs + point_rel_ms( lx, ly ) );
            mix( std::hash<std::string> {}( mem.get_ter_id() ) );
            mix( std::hash<std::string> {}( mem.get_dec_id() ) );
            mix( static_cast<uint64_t>( mem.get_ter_subtile() ) );
            mix( static_cast<uint64_t>( mem.get_ter_rotation() ) );
            mix( static_cast<uint64_t>( mem.get_dec_subtile() ) );
            mix( static_cast<uint64_t>( mem.get_dec_rotation() ) );
        }
    }
    return signature;
}

uint16_t far_block_bucket( far_block &block, const int mode, SDL_Texture *atlas )
{
    for( size_t i = 0; i < block.buckets.size(); ++i ) {
        if( block.buckets[i].mode == mode && block.buckets[i].atlas == atlas ) {
            return static_cast<uint16_t>( i );
        }
    }
    block.buckets.push_back( { mode, atlas } );
    return static_cast<uint16_t>( block.buckets.size() - 1 );
}

// The scene is gathered in one pass to preserve tile and layer ordering.
// NOLINTNEXTLINE(readability-function-size)
int gather_instances( cata_tiles *tiles, const tripoint_bub_ms &center,
                      std::vector<instance_bucket> &buckets, size_t &bucket_count,
                      std::vector<decal_instance> &decals,
                      std::vector<decal_instance> &panels,
                      const view_frustum &frustum, const view_frustum *caster_frustum )
{
    map &here = get_map();
    g_shadow_only_gather = false;
    g_water_instances = 0;
    terrain_grid_begin_frame( here.get_abs( center ).xy() );
    // The far LOD's per-shape data only depends on the tileset and the season.
    {
        uint64_t traits_generation = reinterpret_cast<uintptr_t>( sprite_cache_tileset().get() );
        traits_generation = ( traits_generation ^
                              static_cast<uint64_t>( season_of_year( calendar::turn ) ) ) *
                            TERRAIN_GRID_HASH_PRIME;
        traits_generation = ( traits_generation ^
                              static_cast<uint64_t>( foliage_season_of_year( calendar::turn ) ) ) *
                            TERRAIN_GRID_HASH_PRIME;
        if( traits_generation != g_structure_traits_generation ) {
            structure_traits_cache_store().clear();
            g_structure_traits_generation = traits_generation;
        }
    }
    sprite_lookup_3d cliff_layers;
    lookup_sprite_layers_3d( tiles, "t_soil", TILE_CATEGORY::TERRAIN, center,
                             SUBTILE_EDGE, 1, true, cliff_layers );
    if( !cliff_layers.fg_tex ) {
        lookup_sprite_layers_3d( tiles, "t_dirt", TILE_CATEGORY::TERRAIN, center,
                                 SUBTILE_EDGE, 1, true, cliff_layers );
    }
    g_cliff_sprite = cliff_layers.fg;
    if( cliff_layers.fg_tex ) {
        g_cliff_color = { 1.0f, 1.0f, 1.0f };
    } else {
        g_cliff_sprite.atlas = nullptr;
        terrain_color( ter_t_soil.is_valid() ? ter_id( ter_t_soil ).to_i() : 0,
                       g_cliff_color[0], g_cliff_color[1], g_cliff_color[2] );
    }
    g_emit_logical_z = std::numeric_limits<float>::quiet_NaN();
    bucket_count = 0;
    decals.clear();
    panels.clear();
    g_subtile_skins.clear();
    static bucket_index_map bucket_index;
    bucket_index.clear();
    bucket_key last_bucket_key{ -1, nullptr };
    size_t last_bucket_index = 0;
    auto bucket_for = [&]( const int mode, SDL_Texture * atlas ) -> decltype( auto ) {
        const bucket_key key{ mode, atlas };
        if( last_bucket_index < bucket_count && last_bucket_key == key ) {
            // Parentheses preserve the reference return with decltype(auto).
            return ( buckets[last_bucket_index].data ); // NOLINT(cata-redundant-parentheses)
        }
        const auto it = bucket_index.find( key );
        if( it != bucket_index.end() ) {
            last_bucket_key = key;
            last_bucket_index = it->second;
            // Parentheses preserve the reference return with decltype(auto).
            return ( buckets[it->second].data ); // NOLINT(cata-redundant-parentheses)
        }
        const size_t index = bucket_count++;
        bucket_index[key] = index;
        if( index < buckets.size() ) {
            instance_bucket &bucket = buckets[index];
            bucket.mode = mode;
            bucket.atlas = atlas;
            bucket.data.clear();
        } else {
            buckets.push_back( instance_bucket{ mode, atlas, {} } );
        }
        last_bucket_key = key;
        last_bucket_index = index;
        // Parentheses preserve the reference return with decltype(auto).
        return ( buckets[index].data ); // NOLINT(cata-redundant-parentheses)
    };
    // total instances pushed (all kinds), capped at the buffer capacity
    int count = 0;
    // per-vehicle whole-shell hide verdict (TP-20): approaching ANY tile of a
    // vehicle hides the whole vehicle's shell; many tiles of the same vehicle
    // re-ask the same question every frame, so cache it per gather
    static std::unordered_map<const vehicle *, bool> veh_shell_hidden;
    veh_shell_hidden.clear();
    // camera forward on the ground plane, to stack the item highlight behind the item
    const float fwd_x = std::cos( g_yaw );
    const float fwd_y = std::sin( g_yaw );

    const int cz = center.z();
    avatar &you = get_avatar();
    const tripoint_bub_ms upos = you.pos_bub();
    const tripoint_bub_ms observer_pos = here.observer_position( you );
    const level_cache &center_cache = here.get_cache_ref( cz );
    // update_visibility_cache refreshes downward from center.z through the
    // observer's Z range. Lower caches are stale, matching map memory's range.
    const int lowest_vis_z = std::max( std::min( cz, observer_pos.z() -
                                       here.observer_z_range( you ) ), here.min_z() );
    // per-tile visibility, exactly when 2D draws the real tile: LOW/LIT/BRIGHT
    // are the lit levels map::get_visibility maps to CLEAR. everything else
    // draws memory or a vision-effect tile in 2D, so 3D must not show it
    const auto tile_visible = []( const level_cache & c, const tripoint_bub_ms & q ) {
        const lit_level ll = c.visibility_cache[q.x()][q.y()];
        return ll == lit_level::LOW || ll == lit_level::LIT || ll == lit_level::BRIGHT;
    };
    // Night vision keeps the classic per-tile light value expected by its
    // reference palette.  Ordinary 3D instances stay untone-mapped here: the
    // fragment shader samples continuous map light per pixel instead, avoiding
    // a second tile-quantized brightness multiply.
    struct tile_tone {
        float shade = 1.0f;   // brightness multiplier
        // 1 = full color, 0 = grayscale; in a night vision frame this slot
        // instead carries the tile light (0..1) the NV look dims by
        float sat = 1.0f;
    };
    const bool nv_tint = nv_tint_active();
    const auto tone_from_light = [nv_tint]( const float light ) {
        const float shade = smooth_lighting::shadow_shade +
                            ( 1.0f - smooth_lighting::shadow_shade ) * light;
        // Ordinary 3D lighting reads the continuous per-pixel light texture.
        // Keep the classic per-tile tone only for night vision, whose reference
        // palette explicitly consumes the tile light through instance alpha.
        return tile_tone{ nv_tint ? shade : 1.0f,
                          nv_tint ? std::clamp( light, 0.0f, 1.0f ) : 1.0f };
    };
    const visibility_variables &vis_vars = here.get_visibility_variables_cache();
    // upper levels are not refreshed by update_visibility_cache (it stops at
    // center.z), so their lit level is computed on the spot with
    // map::apparent_light_at, the same function the 2D visibility cache is
    // built from. a tile no avatar/camera cast reached and no clairvoyance can
    // light is certainly invisible; this also keeps upper levels, which the
    // cast hides behind their own floor/roof (shadowcasting floor_block),
    // nearly free.
    const auto upper_lit_at = [&]( const level_cache & c, const tripoint_bub_ms & q ) {
        if( c.seen_cache[q.x()][q.y()] <= 0.0f && c.camera_cache[q.x()][q.y()] <= 0.0f &&
            vis_vars.u_clairvoyance <= 0 && !vis_vars.clairvoyance_field ) {
            return lit_level::BLANK;
        }
        return here.apparent_light_at( q, vis_vars );
    };
    // tile light tone from its lit level, the same model 2D's smooth lighting
    // uses (smooth_lighting::classify_light_cell + data/shaders/lit.frag)
    const auto tone_for = [&]( const level_cache & c, const tripoint_bub_ms & q,
    const lit_level ll, const bool wall_surface = false ) {
        const float apparent = smooth_lighting::needs_apparent_light( ll )
                               ? map::apparent_light_helper( c, q, wall_surface ).apparent_light : 0.0f;
        return tone_from_light( smooth_lighting::classify_light_cell(
                                    ll, apparent, vis_vars.vision_threshold ).light );
    };
    const auto structure_traits_for = [&]( const ter_t & t, const tripoint_bub_ms & p,
    const std::array<ter_id, 4> &neighborhood ) -> const structure_traits & {
        const terrain_class &tc = terrain_class_of( t );
        const ter_id id( t.id );
        const bool no_floor = t.has_flag( ter_furn_flag::TFLAG_NO_FLOOR );
        const bool draw_floor = !no_floor && !tc.skip_untextured;
        const bool is_tree = tc.tree;
        const bool is_shrub = tc.shrub;
        const bool is_panel = tc.door_or_window || tc.wall_opening;
        const bool is_fence = !is_panel && tc.thin_obstacle;
        const bool is_upright = tc.upright_equipment;
        const bool is_wall = !is_tree && !is_shrub && !is_panel && !is_fence &&
        !is_upright && t.movecost == 0;
        const bool plain_floor = draw_floor && !is_tree && !is_shrub && !is_panel && !is_fence &&
        !is_upright && !is_wall;
        int subtile = is_wall ? SUBTILE_EDGE : -1;
        int rota = is_wall ? 1 : 0;
        if( plain_floor )
        {
            char connections = 0;
            char rotation_targets = CHAR_MAX;
            if( t.rotate_to_groups.any() ) {
                rotation_targets = 0;
            }
            for( int i = 0; i < 4; ++i ) {
                const ter_id neighbor = neighborhood[i];
                if( !neighbor ) {
                    continue;
                }
                if( t.connect_to_groups.any() ) {
                    if( neighbor->in_connect_groups( t.connect_to_groups ) ) {
                        connections += 1 << i;
                    }
                } else if( neighbor == id ) {
                    connections += 1 << i;
                }
                if( t.rotate_to_groups.any() &&
                    neighbor->in_connect_groups( t.rotate_to_groups ) ) {
                    rotation_targets += 1 << i;
                }
            }
            map::get_rotation_and_subtile( connections, rotation_targets, rota, subtile );
        }
        // One cached variant per terrain shape. The low bytes cover the no-subtile
        // sentinel, all MULTITILE_TYPE values and map's extended unconnected rotations.
        const uint64_t cache_key = ( static_cast<uint64_t>( static_cast<uint32_t>( id.to_i() ) ) << 16 ) |
                                   ( static_cast<uint64_t>( subtile + 1 ) << 8 ) |
                                   static_cast<uint64_t>( rota & 0xFF );
        structure_traits_cache &cache = structure_traits_cache_store();
        if( const auto cached = cache.find( cache_key ); cached != cache.end() )
        {
            structure_traits &traits = cached->second;
            if( g_recording_slot && traits.retained_serial != g_recording_slot->serial ) {
                retain_frame_texture( traits.fg_owner );
                retain_frame_texture( traits.bg_owner );
                traits.retained_serial = g_recording_slot->serial;
            }
            return traits;
        }
        structure_traits traits;
        traits.no_floor = no_floor;
        traits.draw_floor = draw_floor;
        traits.is_tree = is_tree;
        traits.is_shrub = is_shrub;
        traits.water_depth = tc.water_depth;
        traits.is_water = traits.water_depth > 0.0f;
        traits.is_wall = is_wall;
        traits.sun_transparent = tc.sun_transparent( is_panel, traits.is_wall );
        traits.sun_portal = traits.sun_transparent && is_panel;
        sprite_lookup_3d layers;
        lookup_sprite_layers_3d( tiles, id.id().str(), TILE_CATEGORY::TERRAIN, p,
                                 subtile, rota, traits.is_wall, layers, "", std::nullopt, false,
                                 &traits.fg_owner, &traits.bg_owner );
        traits.ground_sprite = layers.bg_tex ? layers.bg : layers.fg;
        traits.ground_background = layers.bg_tex;
        traits.ground_rot4 = layers.bg_tex ? 0 : layers.fg_rot4;
        traits.ground_sprite.u0 = traits.ground_sprite.gu0;
        traits.ground_sprite.v0 = traits.ground_sprite.gv0;
        traits.ground_sprite.u1 = traits.ground_sprite.gu1;
        traits.ground_sprite.v1 = traits.ground_sprite.gv1;
        traits.object_sprite = layers.fg;
        const auto color_for = [&t]( const sprite_info & spr )
        {
            const float base = spr.atlas ? 1.0f : 0.45f;
            std::array<float, 3> color{ base * 0.78f, base * 0.88f, base };
            if( !spr.atlas ) {
                grade_fallback_color( t.color_grading, color[0], color[1], color[2] );
            }
            return color;
        };
        traits.ground_color = color_for( traits.ground_sprite );
        traits.object_color = color_for( traits.object_sprite );
        traits.floor_overlay = plain_floor && layers.bg_tex && layers.fg_tex;
        return cache.emplace( cache_key, std::move( traits ) ).first->second;
    };
    // Structural LOD uses the near renderer's bg/fg layering and connection
    // shapes, but keeps one sprite variant per terrain shape.
    const auto gather_structure_tile = [&]( const ter_t & t, const tripoint_bub_ms & p,
                                            const point d, float wz, const graded_surface * grade,
    const std::array<ter_id, 4> &neighborhood ) -> bool {
        g_emit_logical_z = wz;
        wz += terrain_height_offset( here.get_abs( p ), grade );
        const bool deform_floor = terrain_height_enabled() && p.z() == 0;
        const terrain_class &tc = terrain_class_of( t );
        const structure_traits &traits = structure_traits_for( t, p, neighborhood );
        if( traits.no_floor && !traits.is_tree && !traits.is_shrub )
        {
            return false;
        }
        bool drew = false;
        if( traits.draw_floor && count < MAX_DRAW_INSTANCES )
        {
            const auto &color = traits.ground_color;
            const bool separate_water_surface = deform_floor && traits.is_water && traits.floor_overlay;
            if( deform_floor && traits.is_water ) {
                sprite_info bed_sprite = traits.ground_background ? traits.ground_sprite :
                g_cliff_sprite;
                bed_sprite.u0 = bed_sprite.gu0;
                bed_sprite.v0 = bed_sprite.gv0;
                bed_sprite.u1 = bed_sprite.gu1;
                bed_sprite.v1 = bed_sprite.gv1;
                const auto &bed_color = traits.ground_background ? color : g_cliff_color;
                push_grid_ground( d.x, d.y, bed_sprite, bed_color[0], bed_color[1], bed_color[2],
                0, false, 1.0f, false, true, {}, false, grade, false, traits.water_depth );
            }
            if( separate_water_surface ) {
                // The foreground below is the sole surface. The old background
                // plane would occlude every wave trough just 0.005 units down.
            } else if( deform_floor && !traits.is_water ) {
                push_grid_ground( d.x, d.y, traits.ground_sprite, color[0], color[1], color[2],
                                  traits.ground_rot4, false, 1.0f, false, true, {}, false, grade,
                                  grade != nullptr && terrain_transport_surface( t ) );
            } else if( deform_floor ) {
                std::vector<float> &v = bucket_for( MODE_FLATQUAD, traits.ground_sprite.atlas );
                push_lod_instance( v, static_cast<float>( d.x ), static_cast<float>( d.y ),
                                   wz - 0.001f, 1.0f, 1.0f, 1.0f, traits.ground_sprite,
                                   color[0], color[1], color[2], true, traits.ground_rot4 );
                if( traits.is_water ) {
                    mark_water_surface( v );
                }
                mark_terrain_height( v );
            } else {
                std::vector<float> &v = bucket_for( MODE_BOX, traits.ground_sprite.atlas );
                push_lod_instance( v, static_cast<float>( d.x ), static_cast<float>( d.y ),
                                   wz - FLOOR_THICK - 0.001f, 1.0f, 1.0f, FLOOR_THICK,
                                   traits.ground_sprite, color[0], color[1], color[2], true,
                                   traits.ground_rot4 );
            }
            if( !separate_water_surface ) {
                ++count;
            }
            drew = true;
        }
        if( traits.floor_overlay && count < MAX_DRAW_INSTANCES )
        {
            const auto &color = traits.object_color;
            std::vector<float> &v = bucket_for( MODE_FLATQUAD, traits.object_sprite.atlas );
            push_lod_instance( v, static_cast<float>( d.x ), static_cast<float>( d.y ),
                               wz + 0.004f, 1.0f, 1.0f, 1.0f, traits.object_sprite,
                               color[0], color[1], color[2] );
            if( deform_floor ) {
                if( traits.is_water ) {
                    mark_water_surface( v );
                }
                mark_terrain_height( v );
            }
            ++count;
            drew = true;
        }
        if( traits.is_wall && count < MAX_DRAW_INSTANCES )
        {
            const auto &color = traits.object_color;
            std::vector<float> &v = bucket_for( MODE_BOX, traits.object_sprite.atlas );
            push_lod_instance( v, static_cast<float>( d.x ), static_cast<float>( d.y ), wz,
                               1.0f, 1.0f, WALL_HEIGHT, traits.object_sprite,
                               color[0], color[1], color[2], true );
            mark_sun_transparent( v, traits.sun_transparent, traits.sun_portal );
            mark_same_level_wall( v, g_emit_logical_z == 0.0f, tc );
            ++count;
            drew = true;
        }
        if( ( traits.is_tree || traits.is_shrub ) && count < MAX_DRAW_INSTANCES )
        {
            const float height = traits.is_shrub ? SHRUB_HEIGHT : TREE_HEIGHT;
            const auto &color = traits.object_color;
            std::vector<float> &v = bucket_for( MODE_XQUAD, traits.object_sprite.atlas );
            push_lod_instance( v, static_cast<float>( d.x ), static_cast<float>( d.y ),
                               wz - height * traits.object_sprite.base_drop, 1.0f, 1.0f, height,
                               traits.object_sprite, color[0], color[1], color[2],
                               traits.object_sprite.atlas == nullptr );
            ++count;
            drew = true;
        }
        return drew;
    };
    const uint64_t seen_generation = here.seen_generation();
    static const WORLD *los_world = nullptr;
    static std::string los_dimension;
    static std::optional<tripoint_abs_ms> los_origin;
    static uint64_t los_generation = 0;
    static std::unordered_map<tripoint_abs_ms, bool> los_cache;
    const WORLD *current_world = world_generator ? world_generator->active_world : nullptr;
    const std::string current_dimension = g ? g->get_dimension_prefix().str() : std::string();
    const tripoint_abs_ms current_origin = here.get_abs( observer_pos );
    if( los_world != current_world || los_dimension != current_dimension ||
        los_origin != current_origin || los_generation != seen_generation ) {
        los_world = current_world;
        los_dimension = current_dimension;
        los_origin = current_origin;
        los_generation = seen_generation;
        los_cache.clear();
    }
    const bool has_sight_range = you.sight_range( here.ambient_light_at( observer_pos ) ) >=
                                 MAX_VIEW_DISTANCE;
    const auto gray_los_visible = [&]( const tripoint_abs_ms & target ) {
        if( !has_sight_range ) {
            return false;
        }
        const auto cached = los_cache.find( target );
        if( cached != los_cache.end() ) {
            ++g_profile.far_los_hits;
            return cached->second;
        }
        ++g_profile.far_los_calls;
        const auto cache_result = [&]( const bool visible ) {
            los_cache.emplace( target, visible );
            return visible;
        };
        const tripoint_bub_ms target_bub = here.get_bub( target );
        const point d( target_bub.x() - observer_pos.x(), target_bub.y() - observer_pos.y() );
        const int steps = std::max( std::abs( d.x ), std::abs( d.y ) );
        if( steps == 0 ) {
            return cache_result( true );
        }
        const level_cache &sight_cache = here.get_cache_ref( observer_pos.z() );
        for( int i = 1; i <= steps; ++i ) {
            const point xy( observer_pos.x() + static_cast<int>( std::lround(
                                static_cast<double>( d.x ) * i / steps ) ),
                            observer_pos.y() + static_cast<int>( std::lround(
                                        static_cast<double>( d.y ) * i / steps ) ) );
            const point relative = xy - point( observer_pos.x(), observer_pos.y() );
            if( relative.x * relative.x + relative.y * relative.y > VIEW_RADIUS * VIEW_RADIUS ) {
                break;
            }
            const tripoint_bub_ms p( xy.x, xy.y, observer_pos.z() );
            if( !here.inbounds( p ) ||
                ( sight_cache.seen_cache[xy.x][xy.y] <= 0.0f &&
                  sight_cache.camera_cache[xy.x][xy.y] <= 0.0f ) ) {
                return cache_result( false );
            }
        }
        return cache_result( true );
    };
    // sprite-less tiles (fields) fall back to the tileset's ASCII symbol, drawn
    // from the shared TTF glyph atlas and tinted with the entity color (the
    // same curses-style fallback 2D uses)
    const auto glyph_sprite = [&]( const char32_t cp, sprite_info & out ) -> bool {
        if( !g_ctx.glyph_tex )
        {
            return false;
        }
        const uint32_t c = static_cast<uint32_t>( cp );
        const int gc = ( c > 32 && c <= 126 ) ? static_cast<int>( c ) - 32 : '?' - 32;
        out = sprite_info{};
        out.atlas = g_ctx.glyph_tex;
        out.u0 = ( gc % 16 ) * g_ctx.glyph_cell_w / static_cast<float>( g_ctx.glyph_atlas_w );
        const int glyph_row = gc / 16;
        out.v0 = glyph_row * g_ctx.glyph_cell_h / static_cast<float>( g_ctx.glyph_atlas_h );
        out.u1 = out.u0 + g_ctx.glyph_cell_w / static_cast<float>( g_ctx.glyph_atlas_w );
        out.v1 = out.v0 + g_ctx.glyph_cell_h / static_cast<float>( g_ctx.glyph_atlas_h );
        out.aspect = g_ctx.glyph_cell_h > 0
                     ? static_cast<float>( g_ctx.glyph_cell_w ) / g_ctx.glyph_cell_h : 1.0f;
        return true;
    };
    // render every z-level: per-level rules (seen-only below, roof mode above,
    // open air skipped) keep the cost proportional to what actually exists
    const int zmin = here.min_z();
    const int zmax = here.max_z();

    // dollhouse cutout: a column whose view-level tile is seen, indoors and
    // walkable gets a translucent roof, so interiors show from inside. limited
    // to a radius around the player — distant interiors keep their opaque roof
    constexpr int DOLLHOUSE_RADIUS = 12;
    std::array<bool, REGION_SIZE *REGION_SIZE> dollhouse{};
    {
        const point pd( upos.x() - center.x(), upos.y() - center.y() );
        for( int dy = -REGION_RADIUS; dy <= REGION_RADIUS; ++dy ) {
            for( int dx = -REGION_RADIUS; dx <= REGION_RADIUS; ++dx ) {
                const tripoint_bub_ms p = center + tripoint( dx, dy, 0 );
                if( !here.inbounds( p ) || !tile_in_frusta( frustum, caster_frustum, point( dx, dy ), 0.0f ) ) {
                    continue;
                }
                const point r = point( dx, dy ) - pd;
                if( r.x * r.x + r.y * r.y <= DOLLHOUSE_RADIUS * DOLLHOUSE_RADIUS &&
                    tile_visible( center_cache, p ) &&
                    !center_cache.outside_cache[p.x()][p.y()] &&
                    here.move_cost( p ) > 0 ) {
                    dollhouse[( dy + REGION_RADIUS ) * REGION_SIZE + ( dx + REGION_RADIUS )] = true;
                }
            }
        }
    }

    // ---- memory layer (2D's memory map) ------------------------------------
    // View-level tiles the avatar cannot see right now draw what it remembers
    // of them instead of the fog slab, exactly where 2D draws its memory
    // overlay. Only memorized data is read here: the live map may have changed
    // since the tile was last seen, and drawing that would leak it.
    // lookup_sprite_layers_3d supplies the cross-frame single-variant cache;
    // multi-variant remembered tiles still resolve with their position seed.
    const auto memory_lookup = [&]( const std::string & id, const TILE_CATEGORY cat,
                                    const tripoint_bub_ms & p, const int subtile,
    const int rota, const bool force ) -> sprite_lookup_3d {
        sprite_lookup_3d l;
        lookup_sprite_layers_3d( tiles, id, cat, p, subtile, rota, force, l );
        return l;
    };
    const auto push_fog_slab = [&]( const point d, const float wz ) {
        std::vector<float> &v = bucket_for( MODE_BOX, nullptr );
        push_instance( v, static_cast<float>( d.x ), static_cast<float>( d.y ),
                       wz - FLOOR_THICK - 0.001f, 1.0f, 1.0f, FLOOR_THICK, sprite_info{},
                       0.02f, 0.02f, 0.028f, true, 0, false, -1.0f, false,
                       nv_tint ? 0.0f : 1.0f );
        ++count;
    };
    // draws one tile from the avatar's map memory; returns true when it drew
    // (or deliberately left open) the tile, false to fall back to the fog slab.
    // with_furniture is false above the view level: remembered floors and walls
    // read as structure there, while remembered furniture would only clutter
    // the cross-level view.
    const auto gather_memory_tile = [&]( const tripoint_bub_ms & p, const point d,
    float wz, const bool with_furniture, const graded_surface *grade = nullptr ) -> bool {
        g_emit_logical_z = wz;
        wz += grade ? terrain_height_offset( here.get_abs( p ), grade ) :
        terrain_height_offset( here, p );
        const graded_surface *active_grade = grade ? grade : terrain_grade_at( here, p );
        const bool deform_floor = terrain_height_enabled() && p.z() == 0;
        const int &dx = d.x;
        const int &dy = d.y;
        const memorized_tile &mt = get_avatar().get_memorized_tile( here.get_abs( p ) );
        const std::string &mem_ter = mt.get_ter_id();
        const std::string &dec_id = mt.get_dec_id();
        if( mem_ter.empty() && dec_id.empty() )
        {
            return false;
        }
        // the one decoration slot holds furniture ("f_"), a trap ("tr_") or a
        // vehicle part ("vp_"); 3D renders furniture only, as it does live
        const bool has_furn = !dec_id.empty() && dec_id.rfind( "f_", 0 ) == 0;
        furn_str_id fid;
        if( has_furn )
        {
            fid = furn_str_id( dec_id );
        }
        const bool furn_ok = has_furn && fid.is_valid();
        const auto push_memory_furniture = [&]()
        {
            if( !furn_ok || !with_furniture || count >= MAX_DRAW_INSTANCES ) {
                return;
            }
            // 2D's memory draw feeds the stored subtile/rotation back in
            const sprite_lookup_3d fl = memory_lookup( dec_id, TILE_CATEGORY::FURNITURE, p,
                                        mt.get_dec_subtile(), mt.get_dec_rotation(), false );
            // locked/alarmed furniture whose tileset splits bg=body /
            // fg=indicator (key or alarm icon) draws both layers, as 2D does
            const bool layered = fl.bg_tex && wants_layered_face( furn_id( fid ).obj() );
            const sprite_info &fspr = layered ? fl.bg : fl.fg;
            const bool ftex = layered ? fl.bg_tex : fl.fg_tex;
            float fr = 1.0f;
            float fg = 1.0f;
            float fb = 1.0f;
            if( !ftex ) {
                terrain_color( furn_id( fid ).to_i() * 31 + 7, fr, fg, fb );
                grade_fallback_color( fid->color_grading, fr, fg, fb );
            }
            const float fw = FURN_QUAD_HEIGHT * std::clamp( fspr.aspect, 0.5f, 2.0f );
            const bool flat = flat_furniture( fid.obj() );
            if( flat ) {
                std::vector<float> &v = bucket_for( MODE_FLATQUAD_DECAL,
                                                    ftex ? fspr.atlas : nullptr );
                push_instance( v, static_cast<float>( dx ), static_cast<float>( dy ),
                               wz + 0.004f, 1.0f, 1.0f, 1.0f, fspr, fr, fg, fb,
                               false, fl.fg_rot4, false, -1.0f, false, 1.0f, true );
            } else {
                std::vector<float> &v = bucket_for( MODE_BILLBOARD_SNAP,
                                                    ftex ? fspr.atlas : nullptr );
                push_instance( v, dx + 0.5f, dy + 0.5f,
                               wz - FURN_QUAD_HEIGHT * fspr.base_drop,
                               fw, FURN_QUAD_HEIGHT, 1.0f, fspr, fr, fg, fb,
                               false, 0, false, -1.0f, false, 1.0f, true );
            }
            ++count;
            if( !flat && layered && fl.fg_tex && count < MAX_DRAW_INSTANCES ) {
                // the indicator rides the body's exact quad, a hair toward the
                // camera so the strict depth test never drops it
                std::vector<float> &vo = bucket_for( MODE_BILLBOARD_SNAP, fl.fg.atlas );
                push_instance( vo, dx + 0.5f - fwd_x * 0.02f, dy + 0.5f - fwd_y * 0.02f,
                               wz - FURN_QUAD_HEIGHT * fspr.base_drop,
                               fw, FURN_QUAD_HEIGHT, 1.0f, fl.fg,
                               1.0f, 1.0f, 1.0f,
                               false, 0, false, -1.0f, false, 1.0f, true );
                ++count;
            }
        };

        const ter_str_id tid( mem_ter );
        if( mem_ter.empty() || !tid.is_valid() )
        {
            // stale memory id (content removed): nothing faithful to draw
            if( furn_ok && with_furniture ) {
                push_fog_slab( point( dx, dy ), wz );
                push_memory_furniture();
                return true;
            }
            return !furn_ok;
        }
        const ter_t &t = *tid;
        const terrain_class &tc = terrain_class_of( t );
        const int ter_int = ter_id( tid ).to_i();
        if( t.has_flag( ter_furn_flag::TFLAG_NO_FLOOR ) )
        {
            // remembered open air stays open, as the live path draws it; a
            // remembered decoration still gets its dark backdrop
            if( !dec_id.empty() && with_furniture ) {
                push_fog_slab( point( dx, dy ), wz );
                push_memory_furniture();
            }
            return true;
        }

        const bool is_tree = tc.tree;
        const bool is_shrub = tc.shrub;
        // doorways (open doors, empty frames) render exactly like closed
        // panels: the fg sprite stands on a thin slab over the bg (or t_floor
        // fallback) ground, and the inherited lintel caps the wall line
        const bool is_opening = tc.wall_opening;
        const bool is_panel = tc.door_or_window || is_opening;
        const bool is_empty_frame = is_panel && tc.empty_frame;
        const bool is_fence = !is_panel && tc.thin_obstacle;
        const bool is_flat_utility = is_fence && tc.flat_utility( p.z() );
        const bool is_upright_equipment = tc.upright_equipment;
        const bool is_wall = !is_tree && !is_shrub && !is_panel && !is_fence &&
                             !is_upright_equipment && t.movecost == 0;
        const bool sun_transparent = tc.sun_transparent( is_panel, is_wall );
        const bool plain_floor = !is_tree && !is_shrub && !is_panel && !is_fence &&
                                 !is_wall && !is_upright_equipment;
        // an edge segment's stored rotation is 0 for a N-S wall line and 1 for
        // an E-W one (cata_tiles::get_rotation_and_subtile)
        const bool ew_line = ( ( mt.get_ter_rotation() % 2 ) + 2 ) % 2 == 1;

        int lookup_subtile = -1;
        int lookup_rota = 0;
        bool force_rota = false;
        if( plain_floor || is_tree || is_shrub || is_flat_utility || is_upright_equipment )
        {
            // 2D's memory draw uses the stored subtile and rotation as-is
            lookup_subtile = mt.get_ter_subtile();
            lookup_rota = mt.get_ter_rotation();
        } else
        {
            lookup_subtile = SUBTILE_EDGE;
            lookup_rota = ( is_wall || is_fence ) ? 1 : ( ew_line ? 1 : 0 );
            force_rota = true;
        }
        const sprite_lookup_3d tl = memory_lookup( mem_ter, TILE_CATEGORY::TERRAIN, p,
                                    lookup_subtile, lookup_rota, force_rota );
        // a subtile without its own bg falls back to the base tile's bg
        sprite_info bspr = tl.bg;
        bool btex = tl.bg_tex;
        if( !btex && lookup_subtile != -1 )
        {
            const sprite_lookup_3d base_l = memory_lookup( mem_ter, TILE_CATEGORY::TERRAIN, p,
                                            -1, lookup_rota, false );
            if( base_l.bg_tex ) {
                bspr = base_l.bg;
                btex = true;
            }
        }
        // locked/alarmed doors and windows whose tileset splits the face into
        // layers: bg is the board/glass and fg only an indicator (key / alarm
        // icon); both layers stand on the panel and the floor falls back to
        // t_floor
        const bool is_window_panel = tc.str_window && !tc.str_door;
        const bool layered_face = is_panel && !is_empty_frame && btex && !is_opening &&
                                  wants_layered_face( t );
        // diagnostic: remembered door-family classification trace, once per id
        if( is_panel || tc.str_locked )
        {
            static std::unordered_set<std::string> logged_mem_doors;
            if( logged_mem_doors.size() < 300 && logged_mem_doors.insert( mem_ter ).second ) {
                write_status( std::string( "memdoor: " ) + mem_ter +
                              " panel=" + std::to_string( is_panel ? 1 : 0 ) +
                              " opening=" + std::to_string( wall_opening( t ) ? 1 : 0 ) +
                              " layered=" + std::to_string( layered_face ? 1 : 0 ) +
                              " wall=" + std::to_string( is_wall ? 1 : 0 ) +
                              " strlock=" + std::to_string( tc.str_locked ? 1 : 0 ) +
                              " ftex=" + std::to_string( tl.fg_tex ? 1 : 0 ) +
                              " bg=" + std::to_string( btex ? 1 : 0 ) +
                              " ew=" + std::to_string( ew_line ? 1 : 0 ) );
            }
        }
        // doors and windows stand on a floor the tileset doesn't supply
        static const std::string t_floor_id = "t_floor";
        sprite_info dfspr;
        bool dtex = false;
        if( is_panel && ( !btex || layered_face ) )
        {
            const sprite_lookup_3d dl = memory_lookup( t_floor_id, TILE_CATEGORY::TERRAIN, p,
                                        -1, 0, false );
            if( dl.fg_tex ) {
                dfspr = dl.fg;
                dtex = true;
            }
        }
        const sprite_info &ground_spr = ( btex && !layered_face ) ? bspr
                                        : ( dtex ? dfspr : tl.fg );
        const bool ground_tex = ( btex && !layered_face ) || dtex ||
                                ( tl.fg_tex && plain_floor );
        const int ground_rot4 = ( !btex && !dtex ) ? tl.fg_rot4 : 0;
        float gr = 1.0f;
        float gg = 1.0f;
        float gb = 1.0f;
        if( !ground_tex )
        {
            terrain_color( ter_int, gr, gg, gb );
            grade_fallback_color( t.color_grading, gr, gg, gb );
        }
        if( plain_floor && !btex && !dtex && ground_spr.has_transparency )
        {
            std::vector<float> &v = bucket_for( MODE_FLATQUAD,
                                                ground_tex ? ground_spr.atlas : nullptr );
            push_instance( v, static_cast<float>( dx ), static_cast<float>( dy ),
                           wz - 0.001f, 1.0f, 1.0f, 1.0f, ground_spr, gr, gg, gb,
                           false, ground_rot4, false, -1.0f, false, 1.0f, true );
            if( deform_floor ) {
                mark_terrain_height( v );
            }
            ++count;
        } else if( !is_empty_frame && ( !is_flat_utility || ground_tex ) &&
                   ( ground_tex || !tc.skip_untextured ) )
        {
            // Horizontal objects without a bg must not acquire an unrelated
            // hash-colored floor box beneath their textured top and silhouette.
            sprite_info gspr = ground_spr;
            gspr.u0 = ground_spr.gu0;
            gspr.v0 = ground_spr.gv0;
            gspr.u1 = ground_spr.gu1;
            gspr.v1 = ground_spr.gv1;
            if( !ground_tex ) {
                gspr.atlas = nullptr;
            }
            if( deform_floor ) {
                push_grid_ground( dx, dy, gspr, gr, gg, gb, ground_rot4, false, 1.0f, true,
                                  false, {}, false, active_grade,
                                  active_grade != nullptr && terrain_transport_surface( t ) );
            } else {
                std::vector<float> &v = bucket_for( MODE_BOX, ground_tex ? gspr.atlas : nullptr );
                push_instance( v, static_cast<float>( dx ), static_cast<float>( dy ),
                               wz - FLOOR_THICK - 0.001f, 1.0f, 1.0f, FLOOR_THICK, gspr,
                               gr, gg, gb, true, ground_rot4, false, -1.0f, false, 1.0f, true );
            }
            ++count;
        }

        const sprite_info &fspr = tl.fg;
        const bool ftex = tl.fg_tex;
        float or_ = 1.0f;
        float og = 1.0f;
        float ob = 1.0f;
        if( !ftex )
        {
            terrain_color( ter_int, or_, og, ob );
            grade_fallback_color( t.color_grading, or_, og, ob );
        }
        // the wall sprite clamping a panel or backing a doorway's lintel:
        // consecutive doors/windows/openings are one run, scanned along the
        // wall line to the first wall at either end
        const auto mem_clamp_wall = [&]( sprite_info & out )
        {
            const auto mem_ter_at = [&]( const tripoint_bub_ms & q ) -> const ter_t * {
                const std::string &nid =
                get_avatar().get_memorized_tile( here.get_abs( q ) ).get_ter_id();
                if( nid.empty() )
                {
                    return nullptr;
                }
                const ter_str_id ntid( nid );
                return ntid.is_valid() ? & *ntid : nullptr;
            };
            const point line_step = ew_line ? point::east : point::north;
            for( const int dir : {
                     1, -1
                 } ) {
                tripoint_bub_ms wall_pos;
                const ter_t *wt = panel_run_end( p, line_step * dir, mem_ter_at, wall_pos );
                if( wt == nullptr ) {
                    continue;
                }
                const sprite_lookup_3d nl = memory_lookup( wt->id.str(),
                                            TILE_CATEGORY::TERRAIN, wall_pos, SUBTILE_EDGE, 1, true );
                if( nl.fg_tex ) {
                    out = nl.fg;
                    return true;
                }
            }
            return false;
        };
        if( is_tree )
        {
            std::vector<float> &v = bucket_for( MODE_XQUAD, ftex ? fspr.atlas : nullptr );
            push_instance( v, static_cast<float>( dx ), static_cast<float>( dy ),
                           wz - TREE_HEIGHT * fspr.base_drop,
                           1.0f, 1.0f, TREE_HEIGHT, fspr, or_, og, ob,
                           false, 0, false, -1.0f, false, 1.0f, true );
            ++count;
        } else if( is_shrub )
        {
            std::vector<float> &v = bucket_for( MODE_XQUAD, ftex ? fspr.atlas : nullptr );
            push_instance( v, static_cast<float>( dx ), static_cast<float>( dy ),
                           wz - SHRUB_HEIGHT * fspr.base_drop,
                           0.9f, 0.9f, SHRUB_HEIGHT, fspr, or_, og, ob,
                           false, 0, false, -1.0f, false, 1.0f, true );
            ++count;
        } else if( is_panel )
        {
            const float px = ew_line ? static_cast<float>( dx )
                             : dx + 0.5f - PANEL_THICK * 0.5f;
            const float py = ew_line ? dy + 0.5f - PANEL_THICK * 0.5f
                             : static_cast<float>( dy );
            const float psx = ew_line ? 1.0f : PANEL_THICK;
            const float psy = ew_line ? PANEL_THICK : 1.0f;
            // a layered locked door stands both layers up: bg is the board,
            // fg (the key/lock indicator) rides on top of it
            const sprite_info &facespr = layered_face ? bspr : fspr;
            const bool factex = layered_face || ftex;
            const float pr = layered_face ? 1.0f : or_;
            const float pg = layered_face ? 1.0f : og;
            const float pb = layered_face ? 1.0f : ob;
            std::vector<float> &v = bucket_for( MODE_BOX, factex ? facespr.atlas : nullptr );
            // the clamping voxels take a remembered wall's sprite; without one
            // the sill/lintel are left out entirely (no gray placeholder)
            sprite_info wspr;
            const bool wok = mem_clamp_wall( wspr );
            if( is_window_panel ) {
                constexpr float SILL_H = 0.85f;
                if( !is_empty_frame ) {
                    push_instance( v, px, py, wz + SILL_H, psx, psy, SILL_H, facespr,
                                   pr, pg, pb, false, 0, false, -1.0f, false, 1.0f, true );
                    mark_sun_transparent( v, sun_transparent, is_panel );
                    mark_same_level_wall( v, g_emit_logical_z == 0.0f, tc );
                    ++count;
                }
                if( layered_face && ftex && count < MAX_DRAW_INSTANCES ) {
                    // the indicator layer rides a hair proud of the glass so
                    // it never z-fights the face it composites over; grow
                    // symmetrically about the centre and shift back half the
                    // growth so it reads from either side
                    std::vector<float> &vo = bucket_for( MODE_BOX, fspr.atlas );
                    const float grow = 0.01f; // 5 mm on each face
                    const float osx = ew_line ? psx : psx + grow;
                    const float osy = ew_line ? psy + grow : psy;
                    const float opx = ew_line ? px : px - grow * 0.5f;
                    const float opy = ew_line ? py - grow * 0.5f : py;
                    push_instance( vo, opx, opy, wz + SILL_H, osx, osy, SILL_H, fspr,
                                   1.0f, 1.0f, 1.0f,
                                   false, 0, false, -1.0f, false, 1.0f, true );
                    mark_same_level_wall( vo, g_emit_logical_z == 0.0f, tc );
                    ++count;
                }
                if( wok && count + 2 <= MAX_DRAW_INSTANCES ) {
                    // memory instances bypass the light tone, so the inherited
                    // wall sprite is sampled at full color
                    std::vector<float> &vb = bucket_for( MODE_BOX, wspr.atlas );
                    const sprite_info sill = wall_slice( wspr, 0.0f, SILL_H );
                    const sprite_info lintel = wall_slice( wspr, SILL_H * 2.0f, WALL_HEIGHT );
                    push_instance( vb, static_cast<float>( dx ), static_cast<float>( dy ),
                                   wz, 1.0f, 1.0f, SILL_H, sill,
                                   1.0f, 1.0f, 1.0f,
                                   false, 0, false, -1.0f, false, 1.0f, true );
                    mark_same_level_wall( vb, g_emit_logical_z == 0.0f, tc );
                    push_instance( vb, static_cast<float>( dx ), static_cast<float>( dy ),
                                   wz + SILL_H * 2.0f, 1.0f, 1.0f, WALL_HEIGHT - SILL_H * 2.0f,
                                   lintel, 1.0f, 1.0f, 1.0f,
                                   false, 0, false, -1.0f, false, 1.0f, true );
                    mark_same_level_wall( vb, g_emit_logical_z == 0.0f, tc );
                    count += 2;
                }
            } else {
                if( !is_empty_frame ) {
                    push_instance( v, px, py, wz, psx, psy, PANEL_HEIGHT, facespr,
                                   pr, pg, pb, false, 0, false, -1.0f, false, 1.0f, true );
                    mark_sun_transparent( v, sun_transparent, is_panel );
                    mark_same_level_wall( v, g_emit_logical_z == 0.0f, tc );
                    ++count;
                }
                if( layered_face && ftex && count < MAX_DRAW_INSTANCES ) {
                    // the indicator layer rides a hair proud of the board so it
                    // never z-fights the face it composites over. the box grows
                    // symmetrically about its centre: push_instance anchors at
                    // the min corner, so shift back by half the growth to stay
                    // proud on BOTH faces (the key must read from either side)
                    std::vector<float> &vo = bucket_for( MODE_BOX, fspr.atlas );
                    const float grow = 0.01f; // 5 mm on each face
                    const float osx = ew_line ? psx : psx + grow;
                    const float osy = ew_line ? psy + grow : psy;
                    const float opx = ew_line ? px : px - grow * 0.5f;
                    const float opy = ew_line ? py - grow * 0.5f : py;
                    push_instance( vo, opx, opy, wz, osx, osy, PANEL_HEIGHT, fspr,
                                   1.0f, 1.0f, 1.0f, false, 0, false, -1.0f, false, 1.0f, true );
                    mark_same_level_wall( vo, g_emit_logical_z == 0.0f, tc );
                    ++count;
                }
                if( wok && count + 1 <= MAX_DRAW_INSTANCES ) {
                    std::vector<float> &vb = bucket_for( MODE_BOX, wspr.atlas );
                    const sprite_info lintel = wall_slice( wspr, PANEL_HEIGHT, WALL_HEIGHT );
                    push_instance( vb, static_cast<float>( dx ), static_cast<float>( dy ),
                                   wz + PANEL_HEIGHT, 1.0f, 1.0f, WALL_HEIGHT - PANEL_HEIGHT,
                                   lintel, 1.0f, 1.0f, 1.0f,
                                   false, 0, false, -1.0f, false, 1.0f, true );
                    mark_same_level_wall( vb, g_emit_logical_z == 0.0f, tc );
                    ++count;
                }
            }
        } else if( is_upright_equipment )
        {
            std::vector<float> &v = bucket_for( MODE_BILLBOARD_SNAP, ftex ? fspr.atlas : nullptr );
            push_instance( v, dx + 0.5f, dy + 0.5f, wz - FENCE_HEIGHT * fspr.base_drop,
                           1.0f, FENCE_HEIGHT, 1.0f, fspr, or_, og, ob,
                           false, 0, false, -1.0f, false, 1.0f, true );
            ++count;
        } else if( is_flat_utility )
        {
            std::vector<float> &top = bucket_for( MODE_FLATQUAD, ftex ? fspr.atlas : nullptr );
            std::vector<float> &sides = bucket_for( MODE_LINEQUAD, ftex ? fspr.atlas : nullptr );
            count += push_utility_shell( top, sides, dx, dy, wz, fspr, or_, og, ob, tl.fg_rot4,
                                         false, 1.0f, true );
        } else if( is_fence )
        {
            const float fh = tc.tiny ? 0.35f : FENCE_HEIGHT;
            std::vector<float> &v = bucket_for( MODE_LINEQUAD, ftex ? fspr.atlas : nullptr );
            // the stored subtile/rotation encode the fence run; a memory tile
            // has no neighbors to consult
            const uint8_t conn = memory_conn_mask( mt.get_ter_subtile(),
                                                   mt.get_ter_rotation() );
            const bool cn = ( conn & 8 ) != 0;
            const bool cs = ( conn & 1 ) != 0;
            const bool ce = ( conn & 2 ) != 0;
            const bool cw = ( conn & 4 ) != 0;
            const bool straight = ( cn && cs && !ce && !cw ) ||
                                  ( ce && cw && !cn && !cs );
            if( straight || ( !cn && !cs && !ce && !cw ) ) {
                const bool run_ns = ( cn && cs ) ? true : ( ce && cw ) ? false : !ew_line;
                push_instance( v, dx + 0.5f, dy + 0.5f, wz, 1.0f, fh, 1.0f,
                               fspr, or_, og, ob, false, 0, false, run_ns ? 1.0f : 0.0f,
                               false, 1.0f, true );
                mark_same_level_wall( v, g_emit_logical_z == 0.0f, tc );
                ++count;
            } else {
                sprite_info hspr = fspr;
                hspr.u1 = fspr.u0 + ( fspr.u1 - fspr.u0 ) * 0.5f;
                const float fcx = dx + 0.5f;
                const float fcy = dy + 0.5f;
                if( cn ) {
                    push_instance( v, fcx, fcy - 0.25f, wz, 0.5f, fh, 1.0f, hspr,
                                   or_, og, ob, false, 0, false, 1.0f, false, 1.0f, true );
                    mark_same_level_wall( v, g_emit_logical_z == 0.0f, tc );
                    ++count;
                }
                if( cs ) {
                    push_instance( v, fcx, fcy + 0.25f, wz, 0.5f, fh, 1.0f, hspr,
                                   or_, og, ob, false, 0, false, 1.0f, false, 1.0f, true );
                    mark_same_level_wall( v, g_emit_logical_z == 0.0f, tc );
                    ++count;
                }
                if( ce ) {
                    push_instance( v, fcx + 0.25f, fcy, wz, 0.5f, fh, 1.0f, hspr,
                                   or_, og, ob, false, 0, false, 0.0f, false, 1.0f, true );
                    mark_same_level_wall( v, g_emit_logical_z == 0.0f, tc );
                    ++count;
                }
                if( cw ) {
                    push_instance( v, fcx - 0.25f, fcy, wz, 0.5f, fh, 1.0f, hspr,
                                   or_, og, ob, false, 0, false, 0.0f, false, 1.0f, true );
                    mark_same_level_wall( v, g_emit_logical_z == 0.0f, tc );
                    ++count;
                }
            }
        } else if( is_wall )
        {
            std::vector<float> &v = bucket_for( MODE_BOX, ftex ? fspr.atlas : nullptr );
            push_instance( v, static_cast<float>( dx ), static_cast<float>( dy ), wz,
                           1.0f, 1.0f, WALL_HEIGHT, fspr, or_, og, ob,
                           false, 0, false, -1.0f, false, 1.0f, true );
            mark_sun_transparent( v, sun_transparent, is_panel );
            mark_same_level_wall( v, g_emit_logical_z == 0.0f, tc );
            ++count;
        }

        // plain floor with a bg and an fg composites them like live/2D
        if( plain_floor && ftex && btex && count < MAX_DRAW_INSTANCES )
        {
            std::vector<float> &v = bucket_for( MODE_FLATQUAD, fspr.atlas );
            push_instance( v, static_cast<float>( dx ), static_cast<float>( dy ),
                           wz + 0.004f, 1.0f, 1.0f, 1.0f, fspr, or_, og, ob,
                           false, 0, false, -1.0f, false, 1.0f, true );
            if( deform_floor ) {
                mark_terrain_height( v );
            }
            ++count;
        }

        push_memory_furniture();
        return true;
    };

    for( int zlev = zmin; zlev <= zmax; ++zlev ) {
        g_shadow_only_gather = g_same_level_only && zlev > cz;
        const int dz = zlev - cz;
        float wz = dz * LEVEL_HEIGHT;
        const level_cache &cache = here.get_cache_ref( zlev );
        const region_cull_mask cull_mask = build_region_cull_mask( here, you, center, zlev,
                                           lowest_vis_z, vis_vars, frustum, caster_frustum );
        g_profile.skipped_submaps += cull_mask.skipped_submaps;
        if( cull_mask.any_submaps && !cull_mask.any_active ) {
            ++g_profile.skipped_levels;
            continue;
        }

        for( int dy = -VIEW_RADIUS; dy <= VIEW_RADIUS; ++dy ) {
            for( int dx = -VIEW_RADIUS; dx <= VIEW_RADIUS; ++dx ) {
                wz = dz * LEVEL_HEIGHT;
                if( count >= MAX_DRAW_INSTANCES ) {
                    return count;
                }
                // The detailed view level ends at a 60-tile circle. Outside
                // it, the far pass owns memory and generated structural LOD.
                if( dz == 0 && dx * dx + dy * dy > VIEW_RADIUS * VIEW_RADIUS ) {
                    continue;
                }
                // Other levels keep their original detailed region. Above the
                // view level, the 60-tile ring includes every structure that can
                // cast into the sun shadow map, not just player-visible walls.
                const bool outside_region = dz != 0 &&
                                            ( std::abs( dx ) > REGION_RADIUS || std::abs( dy ) > REGION_RADIUS );
                if( ( dz < 0 && outside_region ) ||
                    ( dz > 0 && outside_region && dx * dx + dy * dy > VIEW_RADIUS * VIEW_RADIUS ) ) {
                    continue;
                }
                const tripoint_bub_ms p = center + tripoint( dx, dy, dz );
                if( !here.inbounds( p ) ) {
                    continue;
                }
                const bool wall_extension = dz > 0 && outside_region;
                const bool wall_candidate = dz > 0 &&
                                            cache.floor_blocked_seen_cache[p.x()][p.y()] > 0.0f;
                if( wall_extension && !wall_candidate && caster_frustum == nullptr ) {
                    continue;
                }
                const uint8_t cull_state = cull_mask.state[p.x() / SEEX + p.y() / SEEY * MAPSIZE];
                if( cull_state == REGION_FRUSTUM_SKIP ) {
                    ++g_profile.frustum_tiles;
                    continue;
                }
                if( cull_state == REGION_COARSE_SKIP ) {
                    ++g_profile.coarse_tiles;
                    continue;
                }
                if( !tile_in_frusta( frustum, caster_frustum, point( dx, dy ), wz ) ) {
                    ++g_profile.frustum_tiles;
                    continue;
                }
                ++g_profile.main_tiles;
                g_emit_logical_z = wz;
                // per-tile lit level, the same one 2D draws from: fresh
                // visibility_cache for the view level and below within the
                // refreshed range; upper levels have no fresh cache
                // (update_visibility_cache stops at center.z), so it is
                // computed with map::apparent_light_at. levels below the
                // refreshed range have stale caches: they count as invisible
                // but still draw their map memory.
                const bool stale_lower = dz < 0 && zlev < lowest_vis_z;
                lit_level ll = lit_level::BLANK;
                if( !stale_lower ) {
                    ll = dz > 0 ? upper_lit_at( cache, p )
                         : cache.visibility_cache[p.x()][p.y()];
                }
                const bool visible = ll == lit_level::LOW || ll == lit_level::LIT ||
                                     ll == lit_level::BRIGHT;
                // direct line of sight to an upper tile only decides whether
                // its detail is drawn (roof mode) when a camera or clairvoyance
                // made it visible
                const bool seen = cache.seen_cache[p.x()][p.y()] > 0.0f;
                // An unseen upper tile still has a physical roof and walls.
                // Gather those from the live map for the sun pass only; neither
                // its colour nor camera depth may expose what the player cannot see.
                const bool unseen_shadow_caster = dz > 0 && caster_frustum != nullptr && !visible;
                const bool shadow_only_tile = dz > 0 &&
                                              ( g_same_level_only || unseen_shadow_caster );
                g_shadow_only_gather = shadow_only_tile;
                // do not reveal what the player cannot see (visual = mechanics):
                // an invisible tile draws the avatar's memory of it, on every
                // level, so previously explored floors stay readable across
                // z-levels. the view level keeps a featureless near-black
                // ground slab (fog of war) where nothing was ever seen; other
                // levels draw memory only, nothing where there is none.
                if( !visible && !wall_candidate && !unseen_shadow_caster ) {
                    if( dz == 0 ) {
                        if( !gather_memory_tile( p, point( dx, dy ), wz, true ) &&
                            std::max( std::abs( dx ), std::abs( dy ) ) <= REGION_RADIUS ) {
                            push_fog_slab( point( dx, dy ), wz + terrain_height_offset( here, p ) );
                        }
                    } else if( !( dz > 0 && !wall_extension &&
                                  dollhouse[( dy + REGION_RADIUS ) * REGION_SIZE + ( dx + REGION_RADIUS )] ) ) {
                        // the dollhouse cutout stays clear: remembered walls on
                        // the floors above an interior must not block it.
                        // upper floors keep their remembered structure only:
                        // remembered furniture there is deliberately not drawn
                        gather_memory_tile( p, point( dx, dy ), wz, dz < 0 );
                    }
                    continue;
                }
                // levels above an indoor column the player can see into are drawn
                // translucent (ghost) instead of being cut out entirely, so the
                // roof stays perceptible from inside
                bool ghost = !shadow_only_tile && dz > 0 && !wall_extension &&
                             dollhouse[( dy + REGION_RADIUS ) * REGION_SIZE + ( dx + REGION_RADIUS )];
                // roof mode: an upper tile made visible by a camera or
                // clairvoyance but not by direct line of sight draws only its
                // floor + walls (the building outline), no furniture/items
                const bool roof_unseen = dz > 0 && ( !seen || wall_extension );
                const maptile mt = here.maptile_at( p );
                const ter_id t = mt.get_ter();
                const furn_id f = mt.get_furn();
                if( t == t_null ) {
                    continue;
                }
                const terrain_class &tc = terrain_class_of( *t );
                wz += terrain_height_offset( here, p );
                const graded_surface *active_grade = terrain_grade_at( here, p );
                const bool deform_floor = terrain_height_enabled() && p.z() == 0;
                const std::array<float, 4> terrain_emission = emission_from_light(
                            t->light_emitted, t->light_color );
                const float water_depth = tc.water_depth;
                const bool is_water = water_depth > 0.0f;
                // A floor-blocked cell exposes only its wall face. The shared
                // classifier and wall-specific light query must both pass;
                // nothing else in this cell becomes visible through this path.
                bool wall_only = !shadow_only_tile && wall_candidate &&
                                 ( !visible || wall_extension ) && here.has_wall_surface( p );
                if( wall_only ) {
                    ll = here.apparent_light_on_wall_at( p, vis_vars );
                    wall_only = ll == lit_level::LOW || ll == lit_level::LIT ||
                                ll == lit_level::BRIGHT;
                    if( wall_only ) {
                        ghost = false;
                    }
                }
                if( wall_extension && !wall_only && !shadow_only_tile ) {
                    continue;
                }
                if( !visible && !wall_only && !unseen_shadow_caster ) {
                    if( !( dz > 0 && !wall_extension &&
                           dollhouse[( dy + REGION_RADIUS ) * REGION_SIZE + ( dx + REGION_RADIUS )] ) ) {
                        gather_memory_tile( p, point( dx, dy ), wz, dz < 0 );
                    }
                    continue;
                }
                // Open air / holes have no terrain surface (water is
                // NO_FLOOR_WATER, not NO_FLOOR, and still draws). Furniture can
                // bridge a gap, and a flying vehicle still needs its object pass.
                const optional_vpart_position ovp = here.veh_at( p );
                const bool open_air = t->has_flag( ter_furn_flag::TFLAG_NO_FLOOR ) &&
                                      f == furn_str_id::NULL_ID();
                if( open_air && !ovp ) {
                    continue;
                }
                // Visibility still comes from the game's classification.  Only
                // night vision carries its classic tile tone into the instance;
                // ordinary lighting is sampled continuously in the fragment.
                const tile_tone tone = tone_for( cache, p, ll, wall_only );

                const snow_cover snow = get_weather_const().get_surface_snow_cover( here, p );
                if( !wall_only && snow != snow_cover::none && tiles->get_snow_texture() ) {
                    const SDL_Rect rect = cata_tiles::snow_sprite( snow, here.get_abs( p ).xy() );
                    sprite_info sprite;
                    sprite.atlas = tiles->get_snow_texture().get();
                    sprite.u0 = static_cast<float>( rect.x ) / cata_tiles::snow_sheet_width;
                    sprite.u1 = static_cast<float>( rect.x + rect.w ) / cata_tiles::snow_sheet_width;
                    sprite.v0 = static_cast<float>( rect.y ) / cata_tiles::snow_sheet_height;
                    sprite.v1 = static_cast<float>( rect.y + rect.h ) / cata_tiles::snow_sheet_height;
                    std::vector<float> &layer = bucket_for( MODE_FLATQUAD_DECAL, sprite.atlas );
                    push_instance( layer, dx, dy, wz + 0.006f, 1.0f, 1.0f, 1.0f, sprite,
                                   tone.shade, tone.shade, tone.shade, false, 0, false,
                                   -1.0f, ghost, tone.sat, false, true );
                    ++count;
                }

                const bool is_tree = tc.tree;
                const bool is_shrub = tc.shrub;
                // door/window classification: closed doors/windows (DOOR/WINDOW
                // flags or an "open" transform, plus the locked/broken families)
                // and passable doorways (open doors, empty frames) all draw as
                // standing slabs on the bg/t_floor ground
                const bool is_opening = tc.wall_opening;
                const bool is_panel = tc.door_or_window || is_opening;
                const bool is_empty_frame = is_panel && tc.empty_frame;
                const bool is_fence = !is_panel && tc.thin_obstacle;
                const bool is_flat_utility = is_fence && tc.flat_utility( p.z() );
                const bool is_upright_equipment = tc.upright_equipment;
                const bool is_wall = !is_tree && !is_shrub && !is_panel && !is_fence &&
                                     !is_upright_equipment && t->movecost == 0;
                const bool sun_transparent = tc.sun_transparent( is_panel, is_wall );
                // wall-line connections orient door/window panels and fence slabs
                // (bit order S=1, E=2, W=4, N=8)
                const uint8_t wall_conn = ( is_panel || ( is_fence && !is_flat_utility ) )
                                          ? terrain_connections_cached( here, you, p, t->connect_to_groups, dz > 0 ) : 0;
                const bool ew_line = ( wall_conn & 0x06 ) != 0; // true: the line runs E-W

                // terrain sprite: one faithful call mirrors 2D's selection for
                // this tile — looks_like/season resolution, multitile subtile
                // re-resolution on the RESOLVED id, the rotates gate, the
                // variant seed and the rotation/variant rule. Every plain
                // floor gets the true connection subtile (connect groups, else
                // same-id neighborhood, exactly as 2D's draw_terrain per tile);
                // walls, ordinary fences and panels keep the straight "edge" middle
                // segment since they are drawn as vertical faces; flat utility runs
                // instead use their true top-down connection shape
                const bool plain_floor = !open_air && !is_tree && !is_shrub && !is_panel && !is_fence &&
                                         !is_wall && !is_upright_equipment;
                const bool shaped = plain_floor || is_flat_utility || is_upright_equipment;
                int rota = 0;
                int subtile = 0;
                if( tiles && shaped ) {
                    terrain_rota_subtile_cached( tiles, here, you, p, rota, subtile );
                } else if( is_wall || ( is_fence && !is_flat_utility ) || is_panel ) {
                    subtile = SUBTILE_EDGE;
                }
                const bool force_rota = is_wall || ( is_fence && !is_flat_utility ) || is_panel;
                const int lookup_subtile = shaped ? subtile : ( force_rota ? SUBTILE_EDGE : -1 );
                const int lookup_rota = shaped ? rota
                                        : ( is_fence || is_wall ) ? 1
                                        : ( is_panel ? ( ew_line ? 1 : 0 ) : 0 );
                sprite_lookup_3d tspr;
                lookup_sprite_layers_3d( tiles, t->id.str(), TILE_CATEGORY::TERRAIN, p,
                                         lookup_subtile, lookup_rota, force_rota, tspr );
                const sprite_info fspr = tspr.fg;
                const bool ftex = tspr.fg_tex;
                const int frot4 = tspr.fg_rot4;
                // ground layer: the tileset's bg sprite when defined (trees, fences
                // sit on grass in 2D); the fg sprite only for plain floors, so
                // doors/windows/fences never leave a top-down sticker on the ground.
                // a subtile without its own bg falls back to the base tile's bg
                sprite_info bspr = tspr.bg;
                bool btex = tspr.bg_tex;
                if( !btex && lookup_subtile != -1 ) {
                    sprite_lookup_3d base_l;
                    lookup_sprite_layers_3d( tiles, t->id.str(), TILE_CATEGORY::TERRAIN, p,
                                             -1, lookup_rota, false, base_l );
                    if( base_l.bg_tex ) {
                        bspr = base_l.bg;
                        btex = true;
                    }
                }
                // locked/alarmed doors and windows whose tileset splits the
                // face into layers: bg is the board/glass and fg only an
                // indicator (key / alarm icon); both layers stand on the
                // panel, floor falls back to t_floor
                const bool is_window_panel = tc.str_window && !tc.str_door;
                const bool layered_face = is_panel && !is_empty_frame && btex && !is_opening &&
                                          wants_layered_face( *t );
                // diagnostic: door-family classification trace, once per
                // terrain id (strlock = raw flag string, doorenum = bitflag),
                // so a missing slab can be traced from render3d_status.txt
                if( tc.door_or_window || tc.wall_opening || tc.str_locked ) {
                    static std::unordered_set<std::string> logged_doors;
                    if( logged_doors.size() < 300 && logged_doors.insert( t->id.str() ).second ) {
                        write_status( std::string( "door: " ) + t->id.str() +
                                      " panel=" + std::to_string( is_panel ? 1 : 0 ) +
                                      " opening=" + std::to_string( tc.wall_opening ? 1 : 0 ) +
                                      " layered=" + std::to_string( layered_face ? 1 : 0 ) +
                                      " wall=" + std::to_string( is_wall ? 1 : 0 ) +
                                      " strlock=" + std::to_string( tc.str_locked ? 1 : 0 ) +
                                      " doorenum=" + std::to_string(
                                          t->has_flag( ter_furn_flag::TFLAG_DOOR ) ? 1 : 0 ) +
                                      " ftex=" + std::to_string( ftex ? 1 : 0 ) +
                                      " fg=" + std::to_string( tspr.fg_count ) +
                                      " bg=" + std::to_string( btex ? 1 : 0 ) +
                                      " ew=" + std::to_string( ew_line ? 1 : 0 ) +
                                      " sub=" + std::to_string( lookup_subtile ) +
                                      " rota=" + std::to_string( lookup_rota ) );
                    }
                }
                // diagnostic: record the resolver's pick for each distinct
                // (terrain, subtile, rota) so a wrong corner can be traced from
                // render3d_status.txt instead of guessed at
                if( shaped && tspr.multitile && subtile >= 0 &&
                    subtile < static_cast<int>( multitile_keys.size() ) ) {
                    static std::unordered_set<uint64_t> logged_shapes;
                    static int shape_log_count = 0;
                    const uint64_t shape_key =
                        ( static_cast<uint64_t>( static_cast<uint32_t>( t.to_i() ) ) << 16 ) |
                        ( static_cast<uint64_t>( subtile ) << 8 ) |
                        static_cast<uint64_t>( rota & 0xFF );
                    if( shape_log_count < 400 && logged_shapes.insert( shape_key ).second ) {
                        ++shape_log_count;
                        write_status( std::string( "shape: " ) + t->id.str() +
                                      " sub=" + multitile_keys[subtile] +
                                      " rota=" + std::to_string( rota ) +
                                      " -> " + tspr.resolved_id +
                                      " list=" + std::to_string( tspr.fg_count ) +
                                      " pick=" + std::to_string( tspr.fg_index ) +
                                      " rot4=" + std::to_string( tspr.fg_rot4 ) +
                                      " bg=" + ( tspr.bg_tex ? "yes" : "no" ) );
                    }
                }
                // doors and windows stand on a floor the tileset doesn't supply:
                // fall back to the generic wood floor so the doorway isn't a hole
                sprite_info dfspr;
                const bool dtex = is_panel && ( !btex || layered_face ) &&
                                  lookup_sprite( tiles, "t_floor", TILE_CATEGORY::TERRAIN, p, dfspr );
                const sprite_info &ground_spr = ( btex && !layered_face ) ? bspr
                                                : ( dtex ? dfspr : fspr );
                const bool ground_tex = ( btex && !layered_face ) || dtex ||
                                        ( ftex && plain_floor );

                // untextured fallback: hash color; textured: white, the atlas supplies the color
                float gr = tone.shade;
                float gg = tone.shade;
                float gb = tone.shade;
                if( !ground_tex ) {
                    terrain_color( t.to_i(), gr, gg, gb );
                    grade_fallback_color( t->color_grading, gr, gg, gb );
                    gr *= tone.shade;
                    gg *= tone.shade;
                    gb *= tone.shade;
                }
                float or_ = tone.shade;
                float og = tone.shade;
                float ob = tone.shade;
                if( !ftex ) {
                    terrain_color( t.to_i(), or_, og, ob );
                    grade_fallback_color( t->color_grading, or_, og, ob );
                    or_ *= tone.shade;
                    og *= tone.shade;
                    ob *= tone.shade;
                }

                // every tile gets a floor slab (slightly below the level base so
                // coplanar box bottoms never z-fight it); no alpha cutout on the
                // ground layer, and sample the sprite's opaque bounds so oversized
                // sprites with transparent padding still fill the tile.
                // exception: shaped sprites with real holes (connection corners and
                // edges, e.g. roof corner trim) sample the FULL sprite with alpha
                // cutout, so the transparent regions show what is below instead of
                // rendering black.
                // upper levels: no sprite means nothing real to stand on (tree
                // canopies are spriteless terrain) — skip instead of painting a
                // hash-colored floor in the sky. Horizontal utilities likewise
                // get no hash-colored base when their tile has no real bg.
                if( !wall_only && !open_air && !is_empty_frame &&
                    ( ( !is_flat_utility && ( dz <= 0 || shadow_only_tile ) ) || ground_tex ) &&
                    ( ground_tex || !tc.skip_untextured ) ) {
                    // the base-id / wood-floor fallbacks have no connection
                    // rotation: only a shaped fg sprite carries one
                    const int ground_rot4 = ( !btex && !dtex ) ? frot4 : 0;
                    const bool separate_water_surface = deform_floor && is_water && plain_floor &&
                                                        ftex && btex && !roof_unseen && !ghost;
                    if( deform_floor && is_water ) {
                        sprite_info bed_sprite = btex ? ground_spr : g_cliff_sprite;
                        bed_sprite.u0 = bed_sprite.gu0;
                        bed_sprite.v0 = bed_sprite.gv0;
                        bed_sprite.u1 = bed_sprite.gu1;
                        bed_sprite.v1 = bed_sprite.gv1;
                        const float br = btex ? gr : g_cliff_color[0];
                        const float bg = btex ? gg : g_cliff_color[1];
                        const float bb = btex ? gb : g_cliff_color[2];
                        push_grid_ground( dx, dy, bed_sprite, br, bg, bb, 0, ghost, tone.sat,
                                          false, false, {}, false, active_grade, false, water_depth );
                    }
                    if( separate_water_surface ) {
                        // The foreground below is the sole surface. Keeping the
                        // old opaque background here cuts every wave trough into stripes.
                    } else if( plain_floor && !btex && !dtex && ground_spr.has_transparency ) {
                        // transparent floor sprite with no bg (roof corner trim):
                        // a flat cutout quad — a box's side faces would sample the
                        // sprite's transparent rows and leave dark seams
                        std::vector<float> &v = bucket_for( MODE_FLATQUAD,
                                                            ground_tex ? ground_spr.atlas : nullptr );
                        push_instance( v, static_cast<float>( dx ), static_cast<float>( dy ),
                                       wz - 0.001f, 1.0f, 1.0f, 1.0f, ground_spr,
                                       gr, gg, gb, false, ground_rot4, false, -1.0f, ghost,
                                       tone.sat, false, false, false, 0, terrain_emission,
                                       is_water );
                        if( deform_floor ) {
                            mark_terrain_height( v );
                        }
                        ++count;
                    } else {
                        sprite_info gspr = ground_spr;
                        gspr.u0 = ground_spr.gu0;
                        gspr.v0 = ground_spr.gv0;
                        gspr.u1 = ground_spr.gu1;
                        gspr.v1 = ground_spr.gv1;
                        if( !ground_tex ) {
                            gspr.atlas = nullptr;
                        }
                        if( deform_floor && !is_water ) {
                            push_grid_ground( dx, dy, gspr, gr, gg, gb, ground_rot4, ghost, tone.sat,
                                              false, false, terrain_emission, false, active_grade,
                                              active_grade != nullptr && terrain_transport_surface( *t ) );
                        } else if( deform_floor ) {
                            std::vector<float> &v = bucket_for( MODE_FLATQUAD,
                                                                ground_tex ? gspr.atlas : nullptr );
                            push_instance( v, static_cast<float>( dx ), static_cast<float>( dy ),
                                           wz - 0.001f, 1.0f, 1.0f, 1.0f, gspr,
                                           gr, gg, gb, true, ground_rot4, false, -1.0f, ghost,
                                           tone.sat, false, false, false, 0, terrain_emission,
                                           is_water );
                            mark_terrain_height( v );
                        } else {
                            std::vector<float> &v = bucket_for( MODE_BOX, ground_tex ? gspr.atlas : nullptr );
                            push_instance( v, static_cast<float>( dx ), static_cast<float>( dy ),
                                           wz - FLOOR_THICK - 0.001f, 1.0f, 1.0f, FLOOR_THICK, gspr,
                                           gr, gg, gb, true, ground_rot4, false, -1.0f, ghost,
                                           tone.sat, false, false, false, 0, terrain_emission,
                                           is_water && !btex && !dtex );
                        }
                        ++count;
                    }
                }

                // levels above an indoor column near the player show ONLY their
                // (translucent) floor slab: drawing the walls/furniture up there
                // too would read as seeing the upper story from inside. Horizontal
                // utilities are part of that roof surface and must not be cut out.
                if( ghost && !wall_only ) {
                    if( is_flat_utility ) {
                        std::vector<float> &top = bucket_for( MODE_FLATQUAD, ftex ? fspr.atlas : nullptr );
                        std::vector<float> &sides = bucket_for( MODE_LINEQUAD, ftex ? fspr.atlas : nullptr );
                        count += push_utility_shell( top, sides, dx, dy, wz, fspr, or_, og, ob, frot4,
                                                     ghost, tone.sat, false, terrain_emission );
                    }
                    continue;
                }

                // every plain floor with both a bg and an fg composites them like
                // 2D (grass under road edges, shores under water, turf under grass
                // tufts): the box above carries the bg; add the fg back as a flat
                // cutout quad so the transparent parts show the bg through. flat —
                // a box's side faces would sample transparent sprite rows and
                // leave dark seams along every tile edge
                if( plain_floor && ftex && btex && !roof_unseen &&
                    count < MAX_DRAW_INSTANCES ) {
                    std::vector<float> &v = bucket_for( MODE_FLATQUAD, fspr.atlas );
                    push_instance( v, static_cast<float>( dx ), static_cast<float>( dy ),
                                   wz + 0.004f, 1.0f, 1.0f, 1.0f, fspr, or_, og, ob,
                                   false, 0, false, -1.0f, ghost, tone.sat,
                                   false, false, false, 0, terrain_emission, is_water );
                    if( deform_floor ) {
                        mark_terrain_height( v );
                    }
                    ++count;
                }

                // the wall sprite clamping a door/window panel or backing a
                // doorway's lintel: consecutive doors/windows/openings are one
                // run, scanned along the wall line to the first wall at either end
                const auto live_clamp_wall = [&]( sprite_info & out ) {
                    const auto live_ter_at = [&]( const tripoint_bub_ms & q ) -> const ter_t * {
                        const ter_id nt = here.ter( q );
                        return nt ? & *nt : nullptr;
                    };
                    const point line_step = ew_line ? point::east : point::north;
                    for( const int dir : {
                             1, -1
                         } ) {
                        tripoint_bub_ms wall_pos;
                        const ter_t *wt = panel_run_end( p, line_step * dir, live_ter_at, wall_pos );
                        if( wt == nullptr ) {
                            continue;
                        }
                        sprite_lookup_3d nl;
                        lookup_sprite_layers_3d( tiles, wt->id.str(), TILE_CATEGORY::TERRAIN,
                                                 wall_pos, SUBTILE_EDGE, 1, true, nl );
                        if( nl.fg_tex ) {
                            out = nl.fg;
                            return true;
                        }
                    }
                    return false;
                };

                // object layer on top of the ground; roof mode draws only the
                // building outline (walls/panels/fences), no trees or shrubs
                if( is_tree && !roof_unseen ) {
                    // cutout crossed quads; the sprite's transparent margins read as foliage.
                    // drop by the sprite's transparent bottom band so the trunk touches ground
                    std::vector<float> &v = bucket_for( MODE_XQUAD, ftex ? fspr.atlas : nullptr );
                    push_instance( v, static_cast<float>( dx ), static_cast<float>( dy ),
                                   wz - TREE_HEIGHT * fspr.base_drop,
                                   1.0f, 1.0f, TREE_HEIGHT, fspr, or_, og, ob,
                                   false, 0, false, -1.0f, ghost, tone.sat,
                                   false, false, false, 0, terrain_emission );
                    ++count;
                } else if( is_shrub && !roof_unseen ) {
                    // same crossed quads, but shrub-sized
                    std::vector<float> &v = bucket_for( MODE_XQUAD, ftex ? fspr.atlas : nullptr );
                    push_instance( v, static_cast<float>( dx ), static_cast<float>( dy ),
                                   wz - SHRUB_HEIGHT * fspr.base_drop,
                                   0.9f, 0.9f, SHRUB_HEIGHT, fspr, or_, og, ob,
                                   false, 0, false, -1.0f, ghost, tone.sat,
                                   false, false, false, 0, terrain_emission );
                    ++count;
                } else if( is_panel ) {
                    // doors and windows are planar: a thin cutout panel standing in
                    // the wall line, oriented along the wall (walls E/W of it mean
                    // the wall line runs E-W, so the panel spans x and is thin in y)
                    const float px = ew_line ? static_cast<float>( dx )
                                     : dx + 0.5f - PANEL_THICK * 0.5f;
                    const float py = ew_line ? dy + 0.5f - PANEL_THICK * 0.5f
                                     : static_cast<float>( dy );
                    const float psx = ew_line ? 1.0f : PANEL_THICK;
                    const float psy = ew_line ? PANEL_THICK : 1.0f;
                    // a layered locked door stands both layers up: bg is the
                    // board, fg (the key/lock indicator) rides on top of it
                    const sprite_info &facespr = layered_face ? bspr : fspr;
                    const float pr = layered_face ? tone.shade : or_;
                    const float pg = layered_face ? tone.shade : og;
                    const float pb = layered_face ? tone.shade : ob;
                    std::vector<float> &v = bucket_for( MODE_BOX,
                                                        layered_face || ftex ? facespr.atlas : nullptr );
                    // the solid voxels clamping the panel (window sill + lintel,
                    // door lintel) take a wall's middle-segment sprite; without
                    // one they are left out entirely (no gray placeholder)
                    sprite_info wspr;
                    const bool wok = live_clamp_wall( wspr );
                    if( is_window_panel ) {
                        // window = glass band at middle height, clamped by a sill
                        // voxel below and a lintel voxel above
                        constexpr float SILL_H = 0.85f;
                        if( !is_empty_frame ) {
                            push_instance( v, px, py, wz + SILL_H, psx, psy, SILL_H, facespr,
                                           pr, pg, pb, false, 0, false, -1.0f, ghost, tone.sat,
                                           false, false, false, 0, terrain_emission );
                            mark_sun_transparent( v, sun_transparent, is_panel );
                            mark_same_level_wall( v, dz == 0, tc );
                            ++count;
                        }
                        if( layered_face && ftex && count < MAX_DRAW_INSTANCES ) {
                            // the indicator layer rides a hair proud of the
                            // glass so it never z-fights the face it
                            // composites over; grow symmetrically about the
                            // centre and shift back half the growth so it
                            // reads from either side
                            std::vector<float> &vo = bucket_for( MODE_BOX, fspr.atlas );
                            const float grow = 0.01f; // 5 mm on each face
                            const float osx = ew_line ? psx : psx + grow;
                            const float osy = ew_line ? psy + grow : psy;
                            const float opx = ew_line ? px : px - grow * 0.5f;
                            const float opy = ew_line ? py - grow * 0.5f : py;
                            push_instance( vo, opx, opy, wz + SILL_H, osx, osy, SILL_H, fspr,
                                           tone.shade, tone.shade, tone.shade,
                                           false, 0, false, -1.0f, ghost, tone.sat );
                            mark_same_level_wall( vo, dz == 0, tc );
                            ++count;
                        }
                        if( wok && count + 2 <= MAX_DRAW_INSTANCES ) {
                            std::vector<float> &vb = bucket_for( MODE_BOX, wspr.atlas );
                            const sprite_info sill = wall_slice( wspr, 0.0f, SILL_H );
                            const sprite_info lintel = wall_slice( wspr, SILL_H * 2.0f, WALL_HEIGHT );
                            push_instance( vb, static_cast<float>( dx ), static_cast<float>( dy ),
                                           wz, 1.0f, 1.0f, SILL_H, sill,
                                           tone.shade, tone.shade, tone.shade,
                                           false, 0, false, -1.0f, ghost, tone.sat );
                            mark_same_level_wall( vb, dz == 0, tc );
                            push_instance( vb, static_cast<float>( dx ), static_cast<float>( dy ),
                                           wz + SILL_H * 2.0f, 1.0f, 1.0f, WALL_HEIGHT - SILL_H * 2.0f,
                                           lintel, tone.shade, tone.shade, tone.shade,
                                           false, 0, false, -1.0f, ghost, tone.sat );
                            mark_same_level_wall( vb, dz == 0, tc );
                            count += 2;
                        }
                    } else {
                        // door = grounded panel + a lintel voxel up to the wall top
                        if( !is_empty_frame ) {
                            push_instance( v, px, py, wz, psx, psy, PANEL_HEIGHT, facespr,
                                           pr, pg, pb, false, 0, false, -1.0f, ghost, tone.sat,
                                           false, false, false, 0, terrain_emission );
                            mark_sun_transparent( v, sun_transparent, is_panel );
                            mark_same_level_wall( v, dz == 0, tc );
                            ++count;
                        }
                        if( layered_face && ftex && count < MAX_DRAW_INSTANCES ) {
                            // the indicator layer rides a hair proud of the board
                            // so it never z-fights the face it composites over.
                            // push_instance anchors at the min corner, so grow
                            // symmetrically about the centre and shift back half
                            // the growth: the key must read from either face
                            std::vector<float> &vo = bucket_for( MODE_BOX, fspr.atlas );
                            const float grow = 0.01f; // 5 mm on each face
                            const float osx = ew_line ? psx : psx + grow;
                            const float osy = ew_line ? psy + grow : psy;
                            const float opx = ew_line ? px : px - grow * 0.5f;
                            const float opy = ew_line ? py - grow * 0.5f : py;
                            push_instance( vo, opx, opy, wz, osx, osy, PANEL_HEIGHT, fspr,
                                           tone.shade, tone.shade, tone.shade,
                                           false, 0, false, -1.0f, ghost, tone.sat );
                            mark_same_level_wall( vo, dz == 0, tc );
                            ++count;
                        }
                        if( wok && count + 1 <= MAX_DRAW_INSTANCES ) {
                            std::vector<float> &vb = bucket_for( MODE_BOX, wspr.atlas );
                            const sprite_info lintel = wall_slice( wspr, PANEL_HEIGHT, WALL_HEIGHT );
                            push_instance( vb, static_cast<float>( dx ), static_cast<float>( dy ),
                                           wz + PANEL_HEIGHT, 1.0f, 1.0f, WALL_HEIGHT - PANEL_HEIGHT,
                                           lintel, tone.shade, tone.shade, tone.shade,
                                           false, 0, false, -1.0f, ghost, tone.sat );
                            mark_same_level_wall( vb, dz == 0, tc );
                            ++count;
                        }
                    }
                } else if( is_upright_equipment && !roof_unseen ) {
                    std::vector<float> &v = bucket_for( MODE_BILLBOARD_SNAP, ftex ? fspr.atlas : nullptr );
                    push_instance( v, dx + 0.5f, dy + 0.5f, wz - FENCE_HEIGHT * fspr.base_drop,
                                   1.0f, FENCE_HEIGHT, 1.0f, fspr, or_, og, ob,
                                   false, 0, false, -1.0f, ghost, tone.sat,
                                   false, false, false, 0, terrain_emission );
                    ++count;
                } else if( is_flat_utility ) {
                    std::vector<float> &top = bucket_for( MODE_FLATQUAD, ftex ? fspr.atlas : nullptr );
                    std::vector<float> &sides = bucket_for( MODE_LINEQUAD, ftex ? fspr.atlas : nullptr );
                    count += push_utility_shell( top, sides, dx, dy, wz, fspr, or_, og, ob, frot4,
                                                 ghost, tone.sat, false, terrain_emission );
                } else if( is_fence ) {
                    // fences are flat vertical quads standing on the fence line — a
                    // box would smear the sprite's transparent margins over its end
                    // and top faces. pad encodes the run direction for the shader.
                    // Remaining TINY thin obstacles (dock rails) are low strips,
                    // not full-height fences
                    const float fh = tc.tiny ? 0.35f : FENCE_HEIGHT;
                    std::vector<float> &v = bucket_for( MODE_LINEQUAD, ftex ? fspr.atlas : nullptr );
                    // connection mask (S=1, E=2, W=4, N=8): straight runs stay one
                    // quad; corners, T-junctions, crossings and dead ends bend —
                    // one half-length quad from the tile center toward each
                    // connected edge
                    const bool cn = ( wall_conn & 8 ) != 0;
                    const bool cs = ( wall_conn & 1 ) != 0;
                    const bool ce = ( wall_conn & 2 ) != 0;
                    const bool cw = ( wall_conn & 4 ) != 0;
                    const bool straight = ( cn && cs && !ce && !cw ) ||
                                          ( ce && cw && !cn && !cs );
                    if( straight || ( !cn && !cs && !ce && !cw ) ) {
                        push_instance( v, dx + 0.5f, dy + 0.5f, wz, 1.0f, fh, 1.0f,
                                       fspr, or_, og, ob, false, 0, false, ew_line ? 0.0f : 1.0f,
                                       ghost, tone.sat, false, false, false, 0, terrain_emission );
                        mark_same_level_wall( v, dz == 0, tc );
                        ++count;
                    } else {
                        // half quads sample half the sprite width so the texel
                        // density matches the full-length segments
                        sprite_info hspr = fspr;
                        hspr.u1 = fspr.u0 + ( fspr.u1 - fspr.u0 ) * 0.5f;
                        const float fcx = dx + 0.5f;
                        const float fcy = dy + 0.5f;
                        if( cn ) {
                            push_instance( v, fcx, fcy - 0.25f, wz, 0.5f, fh, 1.0f, hspr,
                                           or_, og, ob, false, 0, false, 1.0f, ghost, tone.sat,
                                           false, false, false, 0, terrain_emission );
                            mark_same_level_wall( v, dz == 0, tc );
                            ++count;
                        }
                        if( cs ) {
                            push_instance( v, fcx, fcy + 0.25f, wz, 0.5f, fh, 1.0f, hspr,
                                           or_, og, ob, false, 0, false, 1.0f, ghost, tone.sat,
                                           false, false, false, 0, terrain_emission );
                            mark_same_level_wall( v, dz == 0, tc );
                            ++count;
                        }
                        if( ce ) {
                            push_instance( v, fcx + 0.25f, fcy, wz, 0.5f, fh, 1.0f, hspr,
                                           or_, og, ob, false, 0, false, 0.0f, ghost, tone.sat,
                                           false, false, false, 0, terrain_emission );
                            mark_same_level_wall( v, dz == 0, tc );
                            ++count;
                        }
                        if( cw ) {
                            push_instance( v, fcx - 0.25f, fcy, wz, 0.5f, fh, 1.0f, hspr,
                                           or_, og, ob, false, 0, false, 0.0f, ghost, tone.sat,
                                           false, false, false, 0, terrain_emission );
                            mark_same_level_wall( v, dz == 0, tc );
                            ++count;
                        }
                    }
                } else if( is_wall ) {
                    // solid walls: full-height box with the base sprite, no rotation
                    std::vector<float> &v = bucket_for( MODE_BOX, ftex ? fspr.atlas : nullptr );
                    push_instance( v, static_cast<float>( dx ), static_cast<float>( dy ), wz,
                                   1.0f, 1.0f, WALL_HEIGHT, fspr, or_, og, ob,
                                   false, 0, false, -1.0f, ghost, tone.sat,
                                   false, false, false, 0, terrain_emission );
                    mark_sun_transparent( v, sun_transparent, is_panel );
                    mark_same_level_wall( v, dz == 0, tc );
                    ++count;
                }

                if( wall_only ) {
                    continue;
                }
                if( unseen_shadow_caster ) {
                    // The complete structural silhouette is enough. Fields,
                    // furniture and items cannot add useful building occlusion.
                    continue;
                }

                // fields (blood, bile, smoke, fire, web...): 2D draws every
                // displayable field entry of the tile in field-map order, below
                // items. Liquid/solid traces become thin decals on the floor;
                // gas/plasma effects (smoke, fire, gas) become camera-facing
                // billboards, matching what their sprites depict.
                {
                    const field &fld_here = mt.get_field();
                    if( fld_here.field_count() > 0 ) {
                        // the neighbour must carry the same field type AND be
                        // visible by the same rule as the tile itself (2D drops
                        // connection edges toward unseen neighbours)
                        const auto neighbor_same_field = [&]( const field_type_id & fid,
                        const tripoint_bub_ms & q ) -> int {
                            if( !here.inbounds( q ) )
                            {
                                return -1;
                            }
                            const tripoint qd( q.x() - center.x(), q.y() - center.y(), q.z() - cz );
                            if( std::abs( qd.x ) > VIEW_RADIUS || std::abs( qd.y ) > VIEW_RADIUS )
                            {
                                return -1;
                            }
                            if( qd.z != 0 && ( std::abs( qd.x ) > REGION_RADIUS ||
                                               std::abs( qd.y ) > REGION_RADIUS ) )
                            {
                                return -1;
                            }
                            const level_cache &qc = here.get_cache_ref( q.z() );
                            lit_level qll = lit_level::BLANK;
                            if( !( qd.z < 0 && q.z() < lowest_vis_z ) )
                            {
                                qll = qd.z > 0 ? upper_lit_at( qc, q )
                                : qc.visibility_cache[q.x()][q.y()];
                            }
                            if( qll != lit_level::LOW && qll != lit_level::LIT &&
                                qll != lit_level::BRIGHT )
                            {
                                return -1;
                            }
                            return here.field_at( q ).find_field( fid ) ?
                            static_cast<int>( fid ) : -1;
                        };
                        // render phase, following looks_like through valid
                        // field ids (fd_fog -> fd_smoke, ...); PNULL stays a
                        // ground decal
                        const auto field_render_phase = []( field_type_id id ) {
                            for( int hop = 0; hop < 4 && id.is_valid(); ++hop ) {
                                const field_type &st = id.obj();
                                if( st.phase != phase_id::PNULL ) {
                                    return st.phase;
                                }
                                const field_type_str_id ll( st.looks_like );
                                if( !ll.is_valid() ) {
                                    break;
                                }
                                id = ll.id();
                            }
                            return phase_id::PNULL;
                        };
                        int ordinal = 0;
                        for( const std::pair<const field_type_id, field_entry> &fd_pr :
                             fld_here ) {
                            const field_type_id &fid = fd_pr.first;
                            const field_type &ft = fid.obj();
                            if( !ft.display_field ) {
                                ++ordinal;
                                continue;
                            }
                            if( count >= MAX_DRAW_INSTANCES ) {
                                break;
                            }
                            const int intensity = fd_pr.second.get_field_intensity();
                            const field_intensity_level &light_level =
                                fd_pr.second.get_intensity_level();
                            const std::array<float, 4> field_emission = emission_from_light(
                                        light_level.light_emitted, light_level.light_color );
                            const std::array<int, 4> nb = {{
                                    neighbor_same_field( fid, p + point::south ),
                                    neighbor_same_field( fid, p + point::east ),
                                    neighbor_same_field( fid, p + point::west ),
                                    neighbor_same_field( fid, p + point::north )
                                }
                            };
                            int fsubtile = 0;
                            int frota = 0;
                            if( tiles ) {
                                tiles->get_field_rota_subtile_3d( static_cast<int>( fid ), nb,
                                                                  fsubtile, frota );
                            }
                            // intensity sprite first, then the base sprite, the
                            // same order draw_from_id_string_internal uses
                            const std::string fid_str = ft.id.str();
                            sprite_lookup_3d l;
                            bool found = false;
                            if( tiles && intensity > 0 ) {
                                found = lookup_sprite_layers_3d(
                                            tiles, fid_str + "_int" + std::to_string( intensity ),
                                            TILE_CATEGORY::FIELD, p, fsubtile, frota, false, l );
                            }
                            if( tiles && !found ) {
                                found = lookup_sprite_layers_3d( tiles, fid_str,
                                                                 TILE_CATEGORY::FIELD, p,
                                                                 fsubtile, frota, false, l );
                            }
                            const sprite_info *spr = nullptr;
                            if( found && l.fg_tex ) {
                                spr = &l.fg;
                            } else if( found && l.bg_tex ) {
                                spr = &l.bg;
                            }
                            sprite_info gspr;
                            bool gtex = false;
                            float fr = tone.shade;
                            float fgn = tone.shade;
                            float fb = tone.shade;
                            if( spr == nullptr ) {
                                // ASCII fallback: the level-0 symbol and colour,
                                // exactly the FIELD fallback draw_from_id_string
                                // uses when no sprite resolves
                                const field_intensity_level &il = ft.get_intensity_level();
                                if( glyph_sprite( static_cast<char32_t>( il.symbol ), gspr ) ) {
                                    const ImVec4 col = il.color;
                                    fr = col.x * tone.shade;
                                    fgn = col.y * tone.shade;
                                    fb = col.z * tone.shade;
                                    gtex = true;
                                }
                            }
                            const sprite_info &s = spr != nullptr ? *spr : gspr;
                            if( spr == nullptr && !gtex ) {
                                ++ordinal;
                                continue;
                            }
                            const phase_id ph = field_render_phase( fid );
                            const bool riser = ph == phase_id::GAS ||
                                               ph == phase_id::PLASMA;
                            if( riser ) {
                                // camera-facing billboard; co-tile risers step
                                // toward the camera so they never share a plane
                                const float w = FIELD_RISER_HEIGHT *
                                                std::clamp( s.aspect, 0.5f, 2.0f );
                                const float off = FIELD_RISER_OFFSET *
                                                  ( ordinal % 4 );
                                std::vector<float> &v = bucket_for( MODE_BILLBOARD, s.atlas );
                                push_instance( v, static_cast<float>( dx ) + 0.5f - fwd_x * off,
                                               static_cast<float>( dy ) + 0.5f - fwd_y * off,
                                               wz + 0.01f, w, FIELD_RISER_HEIGHT, 1.0f, s,
                                               fr, fgn, fb, false, 0, false, -1.0f, ghost,
                                               tone.sat, false, spr != nullptr, false, 0,
                                               field_emission );
                                ++count;
                            } else {
                                // thin ground decal; later fields (map order)
                                // sit a hair higher, reproducing 2D's overdraw
                                const float ox = spr != nullptr ? s.offset.x / 32.0f : 0.0f;
                                const float oy = spr != nullptr ? s.offset.y / 32.0f : 0.0f;
                                const float sx = spr != nullptr ? s.px_w / 32.0f : 1.0f;
                                const float sy = spr != nullptr ? s.px_h / 32.0f : 1.0f;
                                std::vector<float> &v = bucket_for( MODE_FLATQUAD, s.atlas );
                                push_instance( v, static_cast<float>( dx ) + ox,
                                               static_cast<float>( dy ) + oy,
                                               wz + FIELD_DECAL_Z +
                                               FIELD_DECAL_STAGGER * ( ordinal % 8 ),
                                               sx, sy, 1.0f, s, fr, fgn, fb,
                                               false, 0, false, -1.0f, ghost, tone.sat,
                                               false, spr != nullptr, false, 0, field_emission );
                                ++count;
                            }
                            ++ordinal;
                        }
                    }
                }

                if( !roof_unseen && f != furn_str_id::NULL_ID() && count < MAX_DRAW_INSTANCES ) {
                    const std::array<float, 4> furniture_emission = emission_from_light(
                                f->light_emitted, f->light_color );
                    sprite_lookup_3d fl;
                    lookup_sprite_layers_3d( tiles, f->id.str(), TILE_CATEGORY::FURNITURE, p,
                                             -1, 0, true, fl );
                    // locked/alarmed furniture whose tileset splits bg=body /
                    // fg=indicator (key or alarm icon) draws both layers, as
                    // 2D does; ordinary furniture keeps its fg-only billboard
                    const bool layered = fl.bg_tex && wants_layered_face( f.obj() );
                    const sprite_info &fspr = layered ? fl.bg : fl.fg;
                    const bool ftex = layered ? fl.bg_tex : fl.fg_tex;
                    float fr = tone.shade;
                    float fg = tone.shade;
                    float fb = tone.shade;
                    if( !ftex ) {
                        terrain_color( f.to_i() * 31 + 7, fr, fg, fb );
                        grade_fallback_color( f->color_grading, fr, fg, fb );
                        fr *= tone.shade;
                        fg *= tone.shade;
                        fb *= tone.shade;
                    }
                    // furniture is a billboard snapped to 90-degree steps: always
                    // roughly facing the camera without continuously rotating
                    const float fw = FURN_QUAD_HEIGHT * std::clamp( fspr.aspect, 0.5f, 2.0f );
                    const bool flat = flat_furniture( f.obj() );
                    if( flat ) {
                        std::vector<float> &v = bucket_for( MODE_FLATQUAD_DECAL,
                                                            ftex ? fspr.atlas : nullptr );
                        push_instance( v, static_cast<float>( dx ), static_cast<float>( dy ),
                                       wz + 0.004f, 1.0f, 1.0f, 1.0f, fspr, fr, fg, fb,
                                       false, fl.fg_rot4, false, -1.0f, ghost, tone.sat,
                                       false, false, false, 0, furniture_emission );
                    } else {
                        std::vector<float> &v = bucket_for( MODE_BILLBOARD_SNAP,
                                                            ftex ? fspr.atlas : nullptr );
                        push_instance( v, dx + 0.5f, dy + 0.5f,
                                       wz - FURN_QUAD_HEIGHT * fspr.base_drop,
                                       fw, FURN_QUAD_HEIGHT, 1.0f, fspr, fr, fg, fb,
                                       false, 0, false, -1.0f, ghost, tone.sat,
                                       false, false, false, 0, furniture_emission );
                    }
                    ++count;
                    if( !flat && layered && fl.fg_tex && count < MAX_DRAW_INSTANCES ) {
                        // the indicator rides the body's exact quad, a hair
                        // toward the camera so the strict depth test never
                        // drops it
                        std::vector<float> &vo = bucket_for( MODE_BILLBOARD_SNAP, fl.fg.atlas );
                        push_instance( vo, dx + 0.5f - fwd_x * 0.02f,
                                       dy + 0.5f - fwd_y * 0.02f,
                                       wz - FURN_QUAD_HEIGHT * fspr.base_drop,
                                       fw, FURN_QUAD_HEIGHT, 1.0f, fl.fg,
                                       tone.shade, tone.shade, tone.shade,
                                       false, 0, false, -1.0f, ghost, tone.sat );
                        ++count;
                    }
                }

                if( !roof_unseen && count < MAX_DRAW_INSTANCES ) {
                    if( mt.get_item_count() > 0 ) {
                        const item &itm = mt.get_uppermost_item();
                        sprite_info ispr;
                        const std::string variant = itm.has_itype_variant() ? itm.itype_variant().id : "";
                        const std::optional<color_grading_mask> mask = itm.get_color_grading_mask();
                        bool itex = lookup_sprite( tiles, itm.typeId().str(), TILE_CATEGORY::ITEM,
                                                   p, ispr, 0, nullptr, variant, mask );
                        float ir = tone.shade;
                        float ig = tone.shade;
                        float ib = tone.shade;
                        if( !itex ) {
                            ispr.opacity = mask ? mask->opacity : 1.0f;
                            ispr.translucent = ispr.opacity < 1.0f;
                            ispr.vertex_color_is_source = true;
                            ImVec4 ic( 1.0f, 1.0f, 1.0f, 1.0f );
                            if( g_ctx.glyph_tex ) {
                                const std::string &sym = itm.symbol();
                                const uint32_t cp = sym.empty() ? '?'
                                                    : static_cast<unsigned char>( sym[0] );
                                const int gc = ( cp > 32 && cp <= 126 ) ? static_cast<int>( cp ) - 32
                                               : '?' - 32;
                                ispr.atlas = g_ctx.glyph_tex;
                                ispr.u0 = ( gc % 16 ) * g_ctx.glyph_cell_w /
                                          static_cast<float>( g_ctx.glyph_atlas_w );
                                const int glyph_row = gc / 16;
                                ispr.v0 = glyph_row * g_ctx.glyph_cell_h /
                                          static_cast<float>( g_ctx.glyph_atlas_h );
                                ispr.u1 = ispr.u0 + g_ctx.glyph_cell_w /
                                          static_cast<float>( g_ctx.glyph_atlas_w );
                                ispr.v1 = ispr.v0 + g_ctx.glyph_cell_h /
                                          static_cast<float>( g_ctx.glyph_atlas_h );
                                ispr.aspect = g_ctx.glyph_cell_h > 0
                                              ? static_cast<float>( g_ctx.glyph_cell_w ) / g_ctx.glyph_cell_h
                                              : 1.0f;
                                ispr.base_drop = 0.0f;
                                itex = true;
                                ic = itm.color();
                            }
                            if( mask ) {
                                const RGBColor source{ static_cast<uint8_t>( std::lround( ic.x * 255.0f ) ),
                                                       static_cast<uint8_t>( std::lround( ic.y * 255.0f ) ),
                                                       static_cast<uint8_t>( std::lround( ic.z * 255.0f ) ), 255 };
                                const RGBColor graded = mask->apply( source );
                                ic.x = graded.r / 255.0f;
                                ic.y = graded.g / 255.0f;
                                ic.z = graded.b / 255.0f;
                            }
                            const float shade = nv_tint ? 1.0f : tone.shade;
                            ir = ic.x * shade;
                            ig = ic.y * shade;
                            ib = ic.z * shade;
                        }
                        const float iw = ITEM_HEIGHT * std::clamp( ispr.aspect, 0.5f, 2.0f );
                        // separate co-tile quads along the camera axis so items,
                        // their highlight and furniture billboards never z-fight:
                        // item 0.06 toward the camera, highlight 0.03, furniture 0
                        const float cx = dx + 0.5f - fwd_x * 0.06f;
                        const float cy = dy + 0.5f - fwd_y * 0.06f;
                        const float iz = wz + 0.02f - ITEM_HEIGHT * ispr.base_drop;
                        // tileset highlight sprite behind the item, slightly enlarged
                        sprite_info hspr;
                        if( itex &&
                            lookup_sprite( tiles, "highlight_item", TILE_CATEGORY::NONE, p, hspr ) ) {
                            std::vector<float> &v = bucket_for( MODE_BILLBOARD, hspr.atlas );
                            push_instance( v, cx + fwd_x * 0.03f, cy + fwd_y * 0.03f, iz,
                                           iw * 1.35f, ITEM_HEIGHT * 1.35f, 1.0f, hspr,
                                           tone.shade, tone.shade, tone.shade,
                                           false, 0, false, -1.0f, ghost, tone.sat );
                            ++count;
                        }
                        std::vector<float> &v = bucket_for( MODE_BILLBOARD, itex ? ispr.atlas : nullptr );
                        float item_luminance = 0.0f;
                        units::angle item_light_width = 0_degrees;
                        units::angle item_light_direction = 0_degrees;
                        const std::array<float, 4> item_emission =
                            itm.getlight( item_luminance, item_light_width, item_light_direction )
                            ? emission_from_light( item_luminance ) : std::array<float, 4> {};
                        push_instance( v, cx, cy, iz, iw, ITEM_HEIGHT, 1.0f, ispr,
                                       ir, ig, ib, false, 0, false, -1.0f, ghost, tone.sat,
                                       false, false, false, 0, item_emission );
                        ++count;
                    }
                }

                // vehicles (TP-11 + TP-12 reduced): the display part is exactly
                // 2D's pick (get_display_of_tile: z_order stacking, hidden/fake
                // parts and the passenger roof rule all live inside it) and the
                // sprite resolves with 2D's rules (variant chop, open_/broken
                // subtile, rotation frames / single-sprite quarter turns). The
                // whole sprite — footprint and spill from its pixel size and
                // sheet offset, exactly like 2D draws it — lies flat on the
                // ground as a decal. The single 3D addition: sprites carrying
                // elevation art (a northward spill: UC's 32x48 doors/seats spill
                // half a tile, 32x64 a full one, 64x64 corners one tile north +
                // half west) also stand upright as a side panel on the vehicle's
                // LEFT exterior flank — the sprite IS the side elevation (wheel
                // arches, windows baked in). Everything goes into the decal
                // stream (no depth write, painter order = 2D's row order), so
                // coplanar overlaps resolve exactly like 2D and never z-fight.
                if( !roof_unseen && count < MAX_DRAW_INSTANCES ) {
                    if( ovp ) {
                        const vehicle &veh = ovp->vehicle();
                        if( veh.is_subtile() ) {
                            // Sub-tile vehicles carry many parts per tile with
                            // their own offsets, scales and continuous facings;
                            // the one-part-per-tile shell below cannot express
                            // them, so they draw their 2D sprite set instead.
                            const std::optional<sprite_info> skin = gather_subtile_vehicle_skin(
                                    tiles, veh, ovp, p, dx, dy, wz, ghost, tone.shade, tone.sat, count );
                            if( skin && count < MAX_DRAW_INSTANCES ) {
                                // Compact shadow proxy, the same stand-in the
                                // classic shell's near-field skin uses: keeps a
                                // directional vehicle shadow without adding
                                // visible geometry or camera-depth occluders.
                                std::vector<float> &v = bucket_for( MODE_BOX, skin->atlas );
                                push_instance( v, static_cast<float>( dx ), static_cast<float>( dy ),
                                               wz + VEH_BODY_BASE, 1.0f, 1.0f,
                                               VEH_ROOF_Z - VEH_BODY_BASE, *skin,
                                               1.0f, 1.0f, 1.0f, true, 0, false, -1.0f,
                                               false, 1.0f, false, false, false, 0,
                                               {}, false, true );
                                ++count;
                            }
                        }
                        const point_rel_ms mount = ovp->mount_pos();
                        // the identical call 2D makes: part stacking, hidden
                        // parts, fake parts and the passenger roof rule all
                        // live inside it. A sub-tile vehicle gets a null
                        // display instead, skipping the whole classic shell.
                        const vpart_display vd = veh.is_subtile() ? vpart_display()
                                                 : veh.get_display_of_tile( mount );
                        if( !vd.id.is_null() ) {
                            std::array<float, 4> vehicle_emission{};
                            const bool odd_turn = calendar::once_every( 2_turns );
                            for( const int pi : veh.parts_at_relative( mount, true, false ) ) {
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
                                vehicle_emission = emission_from_light( info.bonus, info.light_color );
                                break;
                            }
                            const int vsub = vd.is_open ? open_ : vd.is_broken ? broken : 0;
                            const int vrota = angle_to_dir4( veh.face.dir() - 270_degrees );
                            sprite_lookup_3d vl;
                            lookup_sprite_layers_3d( tiles, "vp_" + vd.id.str(),
                                                     TILE_CATEGORY::VEHICLE_PART, p, vsub, vrota,
                                                     false, vl, vd.variant.id );
                            // the decal's footprint/offset come from the sprite's
                            // pixel size and sheet offset (32 px = one tile), so
                            // oversized part sprites spill over their tile exactly
                            // like 2D draws them
                            const float ox = vl.offset.x / 32.0f;
                            const float oy = vl.offset.y / 32.0f;
                            // the sprite carries side-elevation art iff it
                            // spills north of its tile
                            const bool has_elevation = vl.offset.y < 0;
                            // body height signal (TP-18): the northward spill
                            // in tiles — 32x32 frame/bed 0, 32x48 door/hood 0.5,
                            // 32x64 tall body 1.0
                            const float spill = std::max( 0.0f,
                                                          -static_cast<float>( vl.offset.y ) ) / 32.0f;
                            // near the player the WHOLE vehicle's shell
                            // (panels, voxel body, roof gear) hides and only
                            // the flat 2D skin stays, so working on the car /
                            // seeing into cargo is unobstructed (TP-20: the
                            // verdict is per-vehicle — closest part tile to the
                            // player — not per-tile, so a long car never loses
                            // just its front half)
                            bool near_hide;
                            const auto hidden_it = veh_shell_hidden.find( &veh );
                            if( hidden_it != veh_shell_hidden.end() ) {
                                near_hide = hidden_it->second;
                            } else {
                                near_hide = false;
                                for( int pi = 0;
                                     pi < veh.part_count() && !near_hide; ++pi ) {
                                    if( veh.part( pi ).removed ) {
                                        continue;
                                    }
                                    const tripoint_bub_ms pp = veh.bub_part_pos( here, pi );
                                    if( pp.z() == upos.z() &&
                                        std::hypot( static_cast<float>( pp.x() - upos.x() ),
                                                    static_cast<float>( pp.y() - upos.y() ) )
                                        < VEH_PROX_HIDE_DIST ) {
                                        near_hide = true;
                                    }
                                }
                                veh_shell_hidden[&veh] = near_hide;
                            }
                            // row roof scan (TP-17 row coverage rule, hoisted so
                            // the panels can use it too): any ROOF part anywhere
                            // in the mount row covers every vehicle tile in the
                            // row; removed parts don't count
                            const auto row_has_roof = [&]( const point_rel_ms & m ) -> bool {
                                for( int row_dy = -10; row_dy <= 10; ++row_dy )
                                {
                                    for( const int rpi :
                                         veh.parts_at_relative( m + point_rel_ms( 0, row_dy ),
                                                                true, false ) ) {
                                        const vehicle_part &rp = veh.part( rpi );
                                        if( !rp.removed && rp.info().has_flag( VPFLAG_ROOF ) ) {
                                            return true;
                                        }
                                    }
                                }
                                return false;
                            };
                            const bool roof_covered = row_has_roof( mount );
                            // row width scan (TP-25): columns in this mount
                            // row holding any real part. The side-line
                            // tightening below only applies to rows at least
                            // 3 tiles wide — a 1-wide bike has no "inward"
                            // to tighten into, and a 2-wide row's two cells
                            // are both flank cells (tightening both would
                            // hollow the whole row)
                            const auto row_width = [&]( const point_rel_ms & m ) -> int {
                                int w = 0;
                                for( int row_dy = -10; row_dy <= 10; ++row_dy )
                                {
                                    if( !veh.parts_at_relative( m + point_rel_ms( 0, row_dy ),
                                                                true, false ).empty() ) {
                                        ++w;
                                    }
                                }
                                return w;
                            };
                            const bool wide_enough = row_width( mount ) >= 3;
                            // wing mirrors (TP-26): VISION+PROTRUSION is
                            // wing_mirror alone in the whole parts data.
                            // Protrusions mounted OUTSIDE the hull — no voxel
                            // box, the sprite lies flat facing up against the
                            // side panel instead
                            const bool is_mirror = vd.id.is_valid() &&
                                                   vd.id->has_flag( "VISION" ) &&
                                                   vd.id->has_flag( "PROTRUSION" );
                            // this tile's body box top (TP-18 height tiers)
                            const float box_top = roof_covered ? VEH_ROOF_Z
                                                  : VEH_BODY_BASE +
                                                  VEH_BODY_PER_SPILL * spill;
                            // mount-space delta -> map delta for the car's
                            // facing. vrota is 2D's frame index,
                            // angle_to_dir4(face.dir()-270°) — the dir4 labels
                            // name the ANGLE, not the facing; unrolled the frame
                            // index maps to facing N,E,S,W as 0,1,2,3 (a car
                            // facing east has vrota 1)
                            const auto rot_mount = []( const point & dm, const int k ) -> point {
                                switch( k & 3 )
                                {
                                    case 0:
                                        return point( dm.y, -dm.x );   // facing N
                                    case 1:
                                        return dm;                     // facing E
                                    case 2:
                                        return point( -dm.y, dm.x );   // facing S
                                    default:
                                        return point( -dm.x, -dm.y ); // facing W
                                }
                            };
                            const point front_dir = rot_mount( point::east, vrota );
                            const point rear_dir = rot_mount( point::west, vrota );
                            // a flank is exterior when no real part sits on that
                            // side (fake parts project out of turned wheels and
                            // must not punch holes in the hull)
                            const auto exterior = [&]( const point & dm ) -> bool {
                                return veh.parts_at_relative( mount + point_rel_ms( dm.x, dm.y ),
                                                              true, false ).empty();
                            };
                            const auto push_decal = [&]( SDL_Texture * datlas, const float ddx,
                                                         const float ddy, const float dz,
                                                         const float sx, const float sy,
                                                         const sprite_info & dspr, const float dr, const float dg,
                            const float db, const int drot4, const std::array<float, 4> &demission = {} ) {
                                decal_instance di;
                                di.atlas = datlas;
                                push_instance( di.f, ddx, ddy, dz, sx, sy, 1.0f, dspr, dr, dg, db,
                                               false, drot4, false, -1.0f, ghost, tone.sat,
                                               false, false, false, 0, demission );
                                decals.push_back( di );
                                ++count;
                            };
                            const auto push_skin = [&]( const sprite_info & vspr, const int rot4 ) {
                                push_decal( vspr.atlas, static_cast<float>( dx ) + ox,
                                            static_cast<float>( dy ) + oy, wz + VEH_DECAL_Z,
                                            vspr.px_w / 32.0f, vspr.px_h / 32.0f, vspr,
                                            tone.shade, tone.shade, tone.shade, rot4,
                                            vehicle_emission );
                            };
                            // upright panel on a tile's edge plane whose outward
                            // normal is the world delta d. swap_u mirrors the
                            // sprite left-right; anchor_front anchors the span
                            // at the car's front (side panels run along the
                            // front-rear axis and corner sprites spill toward
                            // the front), otherwise the span is centered on the
                            // tile (front face panels run along the left-right
                            // axis). proud scales the 5mm offset along d that
                            // keeps the panel off the voxel body box face
                            // sharing this plane (the box writes depth, the
                            // panel (decal) does not, so a coplanar panel would
                            // lose the strict-LESS tie and vanish); -1 stands
                            // the panel off the OPPOSITE side — used by glass
                            // laid back onto the cabin box face. Panels go into
                            // the panels sub-stream (camera-sorted at
                            // assembly): the nearer panel always overdraws the
                            // farther one, whose mirrored backface then reads
                            // as the interior view.
                            // these vehicle sprites are 32x48 with a fully
                            // TRANSPARENT north spill zone (the (0,-16) sheet
                            // offset rows): the art exactly fills the 32x32
                            // footprint. Squashing the whole sprite into a
                            // footprint-sized quad wastes 1/3 of it on
                            // discarded pixels (the hood read as a short
                            // strip, the glass as a sliver) — crop the spill
                            // rows off the v range so the art fills the quad
                            const auto crop_spill = []( const sprite_info & s,
                            const point & soff ) {
                                sprite_info c = s;
                                if( s.px_h > 0 && soff.y < 0 ) {
                                    c.v0 += ( s.v1 - s.v0 ) *
                                            ( static_cast<float>( -soff.y ) /
                                              static_cast<float>( s.px_h ) );
                                }
                                return c;
                            };
                            // windshield footprint split (TP-22): the upright
                            // panel takes only the glass band (top of the
                            // footprint) — the gray cowl below it is flat
                            // gray153, invisible against the box top, so the
                            // cover surface comes from the hood decal instead
                            // (TP-23)
                            const auto glass_band = [&crop_spill]( const sprite_info & s,
                            const point & soff ) {
                                sprite_info c = crop_spill( s, soff );
                                c.v1 = c.v0 + ( c.v1 - c.v0 ) * VEH_WSH_GLASS_FRAC;
                                return c;
                            };
                            const auto push_panel = [&]( const sprite_info & pspr, const point & d,
                                                         const bool swap_u, const float base_z,
                                                         const float ph, const bool anchor_front,
                            const float proud = 1.0f ) {
                                if( count >= MAX_DRAW_INSTANCES ) {
                                    return;
                                }
                                const float plen = pspr.px_w / 32.0f;
                                sprite_info uspr = pspr;
                                if( swap_u ) {
                                    std::swap( uspr.u0, uspr.u1 );
                                }
                                float pcx;
                                float pcy;
                                bool run_ns;
                                if( d.x != 0 ) {
                                    // plane x = edge, runs N-S
                                    run_ns = true;
                                    pcx = static_cast<float>( dx ) + ( d.x > 0 ? 1.0f : 0.0f );
                                    if( anchor_front ) {
                                        const float sgn = front_dir.y > 0 ? 1.0f : -1.0f;
                                        const float fedge = static_cast<float>( dy ) +
                                                            ( sgn > 0.0f ? 1.0f : 0.0f );
                                        pcy = fedge - sgn * ox - sgn * plen * 0.5f;
                                    } else {
                                        pcy = static_cast<float>( dy ) +
                                              ( swap_u ? 1.0f - ox - plen * 0.5f
                                                : ox + plen * 0.5f );
                                    }
                                } else {
                                    // plane y = edge, runs E-W
                                    run_ns = false;
                                    pcy = static_cast<float>( dy ) + ( d.y > 0 ? 1.0f : 0.0f );
                                    if( anchor_front ) {
                                        const float sgn = front_dir.x > 0 ? 1.0f : -1.0f;
                                        const float fedge = static_cast<float>( dx ) +
                                                            ( sgn > 0.0f ? 1.0f : 0.0f );
                                        pcx = fedge - sgn * ox - sgn * plen * 0.5f;
                                    } else {
                                        pcx = static_cast<float>( dx ) +
                                              ( swap_u ? 1.0f - ox - plen * 0.5f
                                                : ox + plen * 0.5f );
                                    }
                                }
                                // stand proud of the voxel body box face
                                // sharing this plane (see above)
                                pcx += d.x * 0.005f * proud;
                                pcy += d.y * 0.005f * proud;
                                decal_instance di;
                                di.mode = MODE_LINEQUAD_DECAL;
                                di.atlas = uspr.atlas;
                                push_instance( di.f, pcx, pcy, base_z, plen, ph, 1.0f, uspr,
                                               tone.shade, tone.shade, tone.shade,
                                               false, 0, false, run_ns ? 1.0f : 0.0f,
                                               ghost, tone.sat, false, false, false, 0,
                                               vehicle_emission );
                                di.sort_key = pcx * fwd_x + pcy * fwd_y;
                                panels.push_back( di );
                                ++count;
                            };

                            // skin: the flat 2D composite on the ground — bg
                            // first (the broken subtile carries the oriented
                            // base sprites there), fg second, 2D's order.
                            // TP-27: the skin is the car's NEAR-field
                            // appearance only — it draws exactly when the
                            // shell is hidden (near_hide, TP-20); past
                            // VEH_PROX_HIDE_DIST the 3D shell alone carries
                            // the car and the 2D floor sprites hide. vdrew
                            // (the gate every block below shares) only means
                            // "this tile has drawable art" and is decoupled
                            // from actually pushing the skin — otherwise the
                            // whole car would vanish at distance
                            bool vdrew = false; // 2D's ret: highlight/carried furniture gate
                            if( vl.bg_tex ) {
                                if( near_hide && count < MAX_DRAW_INSTANCES ) {
                                    push_skin( vl.bg, 0 );
                                }
                                vdrew = true;
                            }
                            if( vl.fg_tex ) {
                                if( near_hide && count < MAX_DRAW_INSTANCES ) {
                                    push_skin( vl.fg, vl.fg_rot4 );
                                }
                                vdrew = true;
                            }
                            // The near-field skin replaces the shell on screen,
                            // not in the light.  A compact voxel proxy preserves
                            // the vehicle's directional shadow without adding
                            // hidden shell pixels or camera-depth occluders.
                            if( near_hide && count < MAX_DRAW_INSTANCES ) {
                                const sprite_info &shadow_spr = vl.fg_tex ? vl.fg : vl.bg;
                                std::vector<float> &v = bucket_for( MODE_BOX,
                                                                    shadow_spr.atlas );
                                push_instance( v, static_cast<float>( dx ), static_cast<float>( dy ),
                                               wz + VEH_BODY_BASE, 1.0f, 1.0f,
                                               VEH_ROOF_Z - VEH_BODY_BASE, shadow_spr,
                                               1.0f, 1.0f, 1.0f, true, 0, false, -1.0f,
                                               false, 1.0f, false, false, false, 0,
                                               vehicle_emission, false, true );
                                ++count;
                            }
                            if( !vl.fg_tex && !vl.bg_tex ) {
                                // no sprite: the ASCII fallback
                                // draw_from_id_string_internal uses — the variant's
                                // direction-aware symbol in the part's color
                                const vpart_id &vpid = vd.id;
                                if( vpid.is_valid() &&
                                    vpid->variants.count( vd.variant.id ) ) {
                                    const vpart_variant &vv = vpid->variants.at( vd.variant.id );
                                    const char32_t vsym = vd.is_open ? U'\''
                                                          : vv.get_symbol_curses(
                                                              90_degrees * vrota, vd.is_broken );
                                    sprite_info vspr;
                                    if( glyph_sprite( vsym, vspr ) ) {
                                        if( near_hide && count < MAX_DRAW_INSTANCES ) {
                                            const ImVec4 vc = vpid->color;
                                            push_decal( vspr.atlas, static_cast<float>( dx ),
                                                        static_cast<float>( dy ), wz + VEH_DECAL_Z,
                                                        1.0f, 1.0f, vspr,
                                                        vc.x * tone.shade, vc.y * tone.shade,
                                                        vc.z * tone.shade, 0, vehicle_emission );
                                        }
                                        vdrew = true;
                                    }
                                }
                            }
                            // side panels on both exterior flanks (mount left
                            // (0,-1) and right (0,+1)), each resolved with its
                            // fixed frame (left: vrota 3, right: vrota 1 — the
                            // facings whose flank art is the full side
                            // elevation); the broken subtile's two layers
                            // become two panels in 2D order
                            bool got_side_panel = false;
                            if( vdrew && has_elevation && !near_hide ) {
                                for( const point dm : {
                                         point::north, point::south
                                     } ) {
                                    if( !exterior( dm ) ) {
                                        continue;
                                    }
                                    const bool is_left = dm.y < 0;
                                    const point d = rot_mount( dm, vrota );
                                    // TP-25: on rows at least 3 tiles wide the
                                    // side line tightens one tile inward — the
                                    // panel stands on the flank tile's INNER
                                    // edge against the cabin box's outer face
                                    // (passing -d moves the plane; proud -1
                                    // keeps the 5mm standoff pointing OUT of
                                    // that face) — closing the blank strip of
                                    // flank-tile box tops between the voxel
                                    // body and the panels. Narrow rows keep
                                    // the outer edge (nothing to tighten into)
                                    const point pd = wide_enough ? point( -d.x, -d.y ) : d;
                                    const float pproud = wide_enough ? -1.0f : 1.0f;
                                    const float sgn = d.x != 0
                                                      ? ( front_dir.y > 0 ? 1.0f : -1.0f )
                                                      : ( front_dir.x > 0 ? 1.0f : -1.0f );
                                    const bool swap_u = is_left == ( sgn > 0.0f );
                                    sprite_lookup_3d pl;
                                    lookup_sprite_layers_3d( tiles, "vp_" + vd.id.str(),
                                                             TILE_CATEGORY::VEHICLE_PART, p, vsub,
                                                             is_left ? 3 : 1, false, pl,
                                                             vd.variant.id );
                                    if( pl.bg_tex ) {
                                        push_panel( pl.bg, pd, swap_u, wz + VEH_PANEL_BASE_Z,
                                                    pl.bg.px_h / 32.0f * VEH_PANEL_ZSCALE, true,
                                                    pproud );
                                    }
                                    if( pl.fg_tex ) {
                                        push_panel( pl.fg, pd, swap_u, wz + VEH_PANEL_BASE_Z,
                                                    pl.fg.px_h / 32.0f * VEH_PANEL_ZSCALE, true,
                                                    pproud );
                                    }
                                    got_side_panel = true;
                                }
                            }
                            // TP-25: a tightened flank tile (panel moved to
                            // its inner edge) gets NO voxel box — the box
                            // would bury the moved panel; the strip reads as
                            // the under-car gap instead (ground skin near,
                            // terrain past the proximity radius). Corner tiles
                            // tighten the same way; their hood/rear art is
                            // not drawn at all (TP-28 — stacking it on the
                            // middle column doubled that column's own art)
                            const bool flank_tightened = got_side_panel && wide_enough;
                            // the front face (TP-13, relaid flat in TP-19): the
                            // hood cover no longer stands at the front edge —
                            // it lies ON TOP of the hood row's body box,
                            // exactly covering the 1x1 top face; the box's gray
                            // front face is the fascia. The sprite still
                            // resolves with the fixed vrota=2 frame (the car
                            // faces the 2D camera there, so the art is the
                            // front view with the grille band at the image's
                            // bottom); flat-decal rot4 turns that bottom edge
                            // toward the real front (rot4 k puts the image
                            // bottom to S,W,N,E for k=0,1,2,3 — facings
                            // N,E,S,W = vrota 0,1,2,3 need k = (vrota+2)&3;
                            // fg additionally carries the lookup's own
                            // quarter-turn, like the skin does)
                            const point left_dir = rot_mount( point::north, vrota );
                            const point front_axis = front_dir.x != 0 ? point::south
                                                     : point::east;
                            const bool front_swap = front_axis != left_dir;
                            // TP-28: a tightened corner tile draws NO hood
                            // art — its decal shifted onto the middle column
                            // (TP-25) doubled that column's own cover even
                            // when cropped to the light strip, so the corner
                            // cover art is simply omitted (user decision);
                            // the cover's width is the middle columns' own
                            if( vdrew && has_elevation && !near_hide && !flank_tightened &&
                                exterior( point::east ) ) {
                                // hood cover: front-exterior tile, laid flat on
                                // the body box top
                                sprite_lookup_3d ql;
                                lookup_sprite_layers_3d( tiles, "vp_" + vd.id.str(),
                                                         TILE_CATEGORY::VEHICLE_PART, p, vsub,
                                                         2, false, ql, vd.variant.id );
                                const int hood_rot4 = ( vrota + 2 ) & 3;
                                // TP-23: windshield#cover sprites are glass +
                                // front cover in one tile — in 2D the cover
                                // visually spans the hood row AND the
                                // windshield row behind it. The windshield
                                // sprite's cowl half is flat gray153 (=
                                // the box top color, invisible laid flat), so
                                // when an unroofed windshield row sits right
                                // behind, stretch this decal over BOTH rows'
                                // box tops (same 0.80 height: UC windshield
                                // sprites are 32x48 spill tiles like the
                                // hood's): the grille stays at the front edge
                                // and the diagonal streaks cross onto the
                                // windshield row — one continuous two-row
                                // cover, like 2D. Roofed windshield rows
                                // (fire truck: windshield+roof on one tile,
                                // box top 1.35) and non-windshield neighbors
                                // keep the 1x1 footprint.
                                const point_rel_ms behind_mount = mount +
                                                                  point_rel_ms( -1, 0 );
                                const vpart_display vd_behind =
                                    veh.get_display_of_tile( behind_mount );
                                const bool hood_two_rows =
                                    vd_behind.id.is_valid() &&
                                    vd_behind.id->has_flag( VPFLAG_WINDOW ) &&
                                    !vd_behind.id->has_flag( VPFLAG_OPENABLE ) &&
                                    !vd_behind.id->has_flag( "DOOR" ) &&
                                    !row_has_roof( behind_mount );
                                float hdx = dx;
                                float hdy = dy;
                                float hsx = 1.0f;
                                float hsy = 1.0f;
                                if( hood_two_rows ) {
                                    hdx += rear_dir.x < 0 ? -1.0f : 0.0f;
                                    hdy += rear_dir.y < 0 ? -1.0f : 0.0f;
                                    hsx += std::abs( rear_dir.x );
                                    hsy += std::abs( rear_dir.y );
                                }
                                if( ql.bg_tex ) {
                                    push_decal( ql.bg.atlas, hdx, hdy,
                                                wz + box_top + 0.005f,
                                                hsx, hsy, crop_spill( ql.bg, ql.offset ),
                                                tone.shade, tone.shade, tone.shade,
                                                hood_rot4 );
                                }
                                if( ql.fg_tex ) {
                                    push_decal( ql.fg.atlas, hdx, hdy,
                                                wz + box_top + 0.005f,
                                                hsx, hsy, crop_spill( ql.fg, ql.offset ),
                                                tone.shade, tone.shade, tone.shade,
                                                ( ql.fg_rot4 + hood_rot4 ) & 3 );
                                }
                            }
                            // windshield panel: glass parts that got no side panel
                            // (the A-pillar corner pieces live on the flanks and
                            // are covered by the side panels). TP-19: when the
                            // cabin row behind/ahead is roofed, the glass lies
                            // back onto the cabin body box's EXPOSED vertical
                            // face — the stretch between this tile's box top and
                            // the roof line — flush against it (proud -1 keeps
                            // it off the box face it covers); the old position
                            // (own tile's edge toward the nearer end, 0.55-1.35)
                            // dangled a tile away from the cabin and its lower
                            // band sank into the neighbor box. Roofless cars
                            // (no cabin wall to stick to) keep the old
                            // placement. Front/rear split: the glass nearer the
                            // rear (sedans' rear windshield) uses the
                            // rear-facing frame and sticks to the cabin box's
                            // rear face
                            const point right_dir = rot_mount( point::south, vrota );
                            const point rear_axis = rear_dir.x != 0 ? point::south
                                                    : point::east;
                            const bool rear_swap = rear_axis != right_dir;
                            const bool is_windshield = vd.id.is_valid() &&
                                                       vd.id->has_flag( VPFLAG_WINDOW ) &&
                                                       !vd.id->has_flag( VPFLAG_OPENABLE ) &&
                                                       !vd.id->has_flag( "DOOR" );
                            if( vdrew && is_windshield && !got_side_panel &&
                                !near_hide ) {
                                int dist_front = 0;
                                for( point_rel_ms m = mount + point_rel_ms( 1, 0 );
                                     dist_front < 40 &&
                                     !veh.parts_at_relative( m, true, false ).empty();
                                     m += point_rel_ms( 1, 0 ) ) {
                                    ++dist_front;
                                }
                                int dist_rear = 0;
                                for( point_rel_ms m = mount + point_rel_ms( -1, 0 );
                                     dist_rear < 40 &&
                                     !veh.parts_at_relative( m, true, false ).empty();
                                     m += point_rel_ms( -1, 0 ) ) {
                                    ++dist_rear;
                                }
                                const bool rear_glass = dist_rear < dist_front;
                                sprite_lookup_3d ql;
                                lookup_sprite_layers_3d( tiles, "vp_" + vd.id.str(),
                                                         TILE_CATEGORY::VEHICLE_PART, p, vsub,
                                                         rear_glass ? 0 : 2, false, ql,
                                                         vd.variant.id );
                                // the cabin sits on the far side from the
                                // nearer end: behind the front glass, ahead of
                                // the rear glass
                                const bool cabin_roofed = row_has_roof( mount +
                                                                        ( rear_glass ? point_rel_ms( 1, 0 )
                                                                                : point_rel_ms( -1, 0 ) ) );
                                const bool flush_cabin = cabin_roofed && !roof_covered;
                                const point glass_dir = flush_cabin
                                                        ? ( rear_glass ? front_dir : rear_dir )
                                                        : ( rear_glass ? rear_dir : front_dir );
                                const bool glass_swap = rear_glass ? rear_swap : front_swap;
                                const float glass_z = flush_cabin ? wz + box_top
                                                      : wz + VEH_WSH_BASE_Z;
                                const float glass_h = flush_cabin
                                                      ? VEH_ROOF_Z - box_top
                                                      : VEH_WSH_H;
                                const float glass_proud = flush_cabin ? -1.0f : 1.0f;
                                // TP-21/22 sprite split: crop the empty spill
                                // rows everywhere; flush panels take only the
                                // black glass band (stretched over the exposed
                                // cabin face — TP-19's exact-fit intent);
                                // roofless panels keep the whole footprint.
                                // The gray cowl half is NOT laid flat here:
                                // it is gray153-on-gray153 against the box
                                // top (invisible) — the cover surface comes
                                // from the hood decal stretched over both
                                // rows (TP-23)
                                if( ql.bg_tex ) {
                                    push_panel( flush_cabin
                                                ? glass_band( ql.bg, ql.offset )
                                                : crop_spill( ql.bg, ql.offset ),
                                                glass_dir, glass_swap,
                                                glass_z, glass_h, false, glass_proud );
                                }
                                if( ql.fg_tex ) {
                                    push_panel( flush_cabin
                                                ? glass_band( ql.fg, ql.offset )
                                                : crop_spill( ql.fg, ql.offset ),
                                                glass_dir, glass_swap,
                                                glass_z, glass_h, false, glass_proud );
                                }
                            }
                            // rear fascia (TP-14): the mirror of the front face —
                            // rear-exterior tiles with elevation art stand their
                            // rear-facing frame (vrota=0, drawn for the car
                            // facing away from the 2D camera) on the rear edge
                            // plane, at full side-panel height (tailgates and
                            // rear boards reach the roof line). Rear corner tiles
                            // also carry a side panel — the two form the corner.
                            // TP-28: a TIGHTENED rear corner tile draws no
                            // fascia at all — shifted onto the middle column
                            // (TP-25) it doubled that column's own panel even
                            // when cropped to the light strip, so the corner
                            // art is simply omitted (user decision); the rear
                            // face's width is the middle columns' own
                            if( vdrew && has_elevation && !near_hide && !flank_tightened &&
                                exterior( point::west ) ) {
                                sprite_lookup_3d rl;
                                lookup_sprite_layers_3d( tiles, "vp_" + vd.id.str(),
                                                         TILE_CATEGORY::VEHICLE_PART, p, vsub,
                                                         0, false, rl, vd.variant.id );
                                if( rl.bg_tex ) {
                                    push_panel( rl.bg, rear_dir, rear_swap,
                                                wz + VEH_PANEL_BASE_Z + 0.30f,
                                                rl.bg.px_h / 32.0f * VEH_PANEL_ZSCALE,
                                                false );
                                }
                                if( rl.fg_tex ) {
                                    push_panel( rl.fg, rear_dir, rear_swap,
                                                wz + VEH_PANEL_BASE_Z + 0.30f,
                                                rl.fg.px_h / 32.0f * VEH_PANEL_ZSCALE,
                                                false );
                                }
                            }
                            // box-top art (TP-24): a body tile that is none of
                            // the four paneled roles (side panel / rear fascia /
                            // hood cover / windshield) and has no roof shows
                            // its 2D sprite on the voxel box top — pickup beds,
                            // roadster seats, bike frames... The sprite is the
                            // skin's own lookup (real facing frame, open/broken
                            // variants match 2D), cropped to the footprint and
                            // laid 1x1 on the box top, same rule as the hood
                            // decal. Role tests reuse the paneled blocks'
                            // conditions (a front/rear-exterior tile WITHOUT
                            // elevation art stands no panel — a bike head tube,
                            // a pickup bed's tail row — and falls through to
                            // here, which is exactly the intent).
                            const bool hood_tile = has_elevation &&
                                                   exterior( point::east );
                            const bool rear_tile = has_elevation &&
                                                   exterior( point::west );
                            if( vdrew && !near_hide && !roof_covered &&
                                !got_side_panel && !is_windshield &&
                                !hood_tile && !rear_tile && !is_mirror ) {
                                if( vl.bg_tex ) {
                                    push_decal( vl.bg.atlas, static_cast<float>( dx ),
                                                static_cast<float>( dy ),
                                                wz + box_top + 0.005f,
                                                1.0f, 1.0f, crop_spill( vl.bg, vl.offset ),
                                                tone.shade, tone.shade, tone.shade, 0,
                                                vehicle_emission );
                                }
                                if( vl.fg_tex ) {
                                    push_decal( vl.fg.atlas, static_cast<float>( dx ),
                                                static_cast<float>( dy ),
                                                wz + box_top + 0.005f,
                                                1.0f, 1.0f, crop_spill( vl.fg, vl.offset ),
                                                tone.shade, tone.shade, tone.shade,
                                                vl.fg_rot4, vehicle_emission );
                                }
                            }
                            // wing mirror (TP-26): a protrusion mounted
                            // OUTSIDE the hull. No voxel box (excluded
                            // below); the sprite lies flat FACING UP at
                            // beltline height on the body tile just inboard
                            // (the tile whose side panel the mirror is glued
                            // to): its inner edge touches the panel, the art
                            // reaches outboard like the real mirror on its
                            // stalk. Falls back to the mirror's own tile if
                            // no inboard body tile exists
                            if( is_mirror && vdrew && !near_hide ) {
                                point minv;
                                for( const point dm : {
                                         point::north, point::south,
                                         point::west, point::east
                                     } ) {
                                    if( !veh.parts_at_relative( mount + point_rel_ms( dm.x, dm.y ),
                                                                true, false ).empty() ) {
                                        minv = rot_mount( dm, vrota );
                                        break;
                                    }
                                }
                                const float mdx = static_cast<float>( dx + minv.x );
                                const float mdy = static_cast<float>( dy + minv.y );
                                if( vl.bg_tex && count < MAX_DRAW_INSTANCES ) {
                                    push_decal( vl.bg.atlas, mdx, mdy,
                                                wz + VEH_MIRROR_Z + 0.005f,
                                                1.0f, 1.0f, vl.bg,
                                                tone.shade, tone.shade, tone.shade, 0 );
                                }
                                if( vl.fg_tex && count < MAX_DRAW_INSTANCES ) {
                                    push_decal( vl.fg.atlas, mdx, mdy,
                                                wz + VEH_MIRROR_Z + 0.005f,
                                                1.0f, 1.0f, vl.fg,
                                                tone.shade, tone.shade, tone.shade,
                                                vl.fg_rot4 );
                                }
                            }
                            // voxel body (TP-17 + TP-18): every vehicle tile
                            // with a display part gets a solid box, so the
                            // whole car has a body — not just the roofed cabin.
                            // Height by part kind (roof_covered / box_top
                            // computed above): roofed rows reach the roof line;
                            // unroofed tiles rise with the sprite's northward
                            // spill (the part's height): 32x32 frame/bed a low
                            // chassis deck, 32x48 door/hood mid-height, 32x64
                            // tall body high. The box top faces form the
                            // roof/deck, the side faces are the body at the
                            // outline. Adjacent boxes' shared faces are exactly
                            // coplanar with identical corners, so the
                            // strict-LESS loser is stable — no shimmer; the
                            // panel stream stands 5mm proud of these faces. No
                            // roof art exists (vp_roof is a placeholder solid;
                            // part colors are ASCII colors), so the box is
                            // untextured flat gray x tile light — 0.6 = the
                            // gray153 the body part sprites themselves use
                            // (TP-21). BOX is in the
                            // camera->player soft mask list: the body carves
                            // open around a passenger like a building roof.
                            // Near the player the box hides with the rest of
                            // the shell (near_hide above). Two tiles never
                            // get a box: a tightened flank tile (TP-25 — the
                            // panel moved to its inner edge, a box here would
                            // bury it; the gap reads as the under-car space)
                            // and a wing mirror tile (TP-26 — a protrusion on
                            // a stalk, its flat art is drawn above instead).
                            if( !near_hide && !flank_tightened && !is_mirror &&
                                count < MAX_DRAW_INSTANCES ) {
                                sprite_info rspr; // untextured -> white fallback x color
                                std::vector<float> &v = bucket_for( MODE_BOX, nullptr );
                                push_instance( v, static_cast<float>( dx ),
                                               static_cast<float>( dy ), wz + VEH_PANEL_BASE_Z + 0.30f,
                                               1.0f, 1.0f, box_top - VEH_PANEL_BASE_Z - 0.30f, rspr,
                                               0.6f * tone.shade, 0.6f * tone.shade,
                                               0.6f * tone.shade,
                                               false, 0, false, -1.0f, ghost, tone.sat,
                                               false, false, false, 0, vehicle_emission );
                                ++count;
                            }
                            // roof-mounted equipment (TP-16): police lights,
                            // solar panels, floodlights, turrets... live at
                            // location on_roof and are the tile's display part
                            // (z_order 9; hidden from passengers inside, exactly
                            // like 2D). Draw their sprite ON the roof cover with
                            // the SAME footprint+sheet offset as the ground skin
                            // (TP-21: TP-17's centered 1x1 squash shrank the art
                            // into a floating fragment per tile — the police
                            // light bar's red/blue halves mount on adjacent
                            // tiles and must touch like 2D, slight spill offset
                            // included). Near the player the ground skin also
                            // stays (TP-27), so a torn-open roof still shows
                            // something on the floor there.
                            // TP-29: the sheet spill points world NORTH — for an
                            // E/W-facing car that's LATERAL, and the E/W frames
                            // draw the equipment standing up INTO the spill rows
                            // (the light bar's art reaches half a tile out).
                            // With the flank boxes gone (TP-25) that half tile
                            // hangs in the air off the tightened roof edge.
                            // Drop the spill for E/W-facing cars: the quad top
                            // starts at the tile's north edge and the art lands
                            // centered on the tile. N/S frames keep their art
                            // inside the tile already, so they keep the 2D
                            // footprint unchanged
                            if( roof_covered && vdrew && !near_hide &&
                                vd.id->location == vpart_location_on_roof ) {
                                const float eq_oy = ( vrota & 1 ) ? 0.0f : oy;
                                if( vl.bg_tex && count < MAX_DRAW_INSTANCES ) {
                                    push_decal( vl.bg.atlas, static_cast<float>( dx ) + ox,
                                                static_cast<float>( dy ) + eq_oy,
                                                wz + VEH_ROOF_Z + 0.005f,
                                                vl.bg.px_w / 32.0f, vl.bg.px_h / 32.0f,
                                                vl.bg,
                                                tone.shade, tone.shade, tone.shade, 0,
                                                vehicle_emission );
                                }
                                if( vl.fg_tex && count < MAX_DRAW_INSTANCES ) {
                                    push_decal( vl.fg.atlas, static_cast<float>( dx ) + ox,
                                                static_cast<float>( dy ) + eq_oy,
                                                wz + VEH_ROOF_Z + 0.005f,
                                                vl.fg.px_w / 32.0f, vl.fg.px_h / 32.0f,
                                                vl.fg,
                                                tone.shade, tone.shade, tone.shade,
                                                vl.fg_rot4, vehicle_emission );
                                }
                            }
                            if( vdrew && vd.has_cargo && count < MAX_DRAW_INSTANCES ) {
                                // cargo contents marker, the same highlight_item
                                // tile 2D draws over cargo-carrying part tiles
                                sprite_info hspr;
                                if( lookup_sprite( tiles, "highlight_item", TILE_CATEGORY::NONE,
                                                   p, hspr ) ) {
                                    push_decal( hspr.atlas, static_cast<float>( dx ),
                                                static_cast<float>( dy ), wz + VEH_DECAL_Z,
                                                1.0f, 1.0f, hspr,
                                                tone.shade, tone.shade, tone.shade, 0 );
                                }
                            }
                            if( vdrew && !vd.carried_furn.empty() && count < MAX_DRAW_INSTANCES ) {
                                // furniture tied down on the part (bike racks...):
                                // 2D draws it after the vpart with subtile 0 / rota 0
                                sprite_lookup_3d fl;
                                lookup_sprite_layers_3d( tiles, vd.carried_furn,
                                                         TILE_CATEGORY::FURNITURE, p, 0, 0,
                                                         false, fl );
                                if( fl.fg_tex ) {
                                    const float fox = fl.offset.x / 32.0f;
                                    const float foy = fl.offset.y / 32.0f;
                                    const float fsx = fl.fg.px_w / 32.0f;
                                    const float fsy = fl.fg.px_h / 32.0f;
                                    push_decal( fl.fg.atlas, static_cast<float>( dx ) + fox,
                                                static_cast<float>( dy ) + foy, wz + VEH_DECAL_Z,
                                                fsx, fsy, fl.fg,
                                                tone.shade, tone.shade, tone.shade,
                                                fl.fg_rot4 );
                                }
                            }
                        }
                    }
                }
            }
        }
    }

    // paper doll: the base body billboard plus every overlay layer 2D's
    // draw_entity_with_overlays draws, with exactly its ids and order
    // (Character::get_overlay_ids / monster::get_overlay_ids resolved through
    // find_overlay_looks_like). Overlay canvases are placed with the same
    // tile-origin + sheet-offset rule 2D uses, scaled to the body's pixel size,
    // and nudged toward the camera per layer so the strict-LESS depth test
    // stacks them correctly even across tilesheet draw calls.
    auto push_entity = [&]( const Creature & critter, const tripoint_bub_ms & p,
                            const float dx, const float dy, const float wz,
    const tile_tone & tone ) {
        g_emit_logical_z = wz;
        std::string sprite_id;
        TILE_CATEGORY cat = TILE_CATEGORY::NONE;
        float size_scale = 1.0f;
        bool male = true;
        std::string variant;
        std::vector<std::optional<color_grading_mask>> overlay_masks;
        const std::optional<color_grading_mask> mask = critter.get_color_grading_mask();
        std::vector<std::pair<std::string, std::string>> overlays;
        if( const monster *m = critter.as_monster() ) {
            sprite_id = m->type->id.str();
            cat = TILE_CATEGORY::MONSTER;
            size_scale = creature_size_scale( m->get_size() );
            // Skitterbot's 108500 ml volume is only 500 ml over the medium
            // threshold. Keep this small-dog robot from becoming a 2.52m giant.
            if( m->type->id.str() == "mon_skitterbot" ) {
                size_scale = creature_size_scale( creature_size::small );
            }
            overlays = m->get_overlay_ids( &overlay_masks );
            if( m->is_weather_frozen() ) {
                variant = "frozen";
            }
        } else if( const Character *ch = critter.as_character() ) {
            size_scale = CHARACTER_SIZE_SCALE;
            male = ch->get_gender();
            const std::vector<trait_id> look_muts = ch->get_functioning_mutations( true, false,
            []( const mutation_branch & mut ) {
                return mut.override_look.has_value();
            } );
            if( look_muts.empty() ) {
                sprite_id = ch->is_npc() ? ( male ? "npc_male" : "npc_female" )
                            : ( male ? "player_male" : "player_female" );
                overlays = ch->get_overlay_ids( &overlay_masks );
            } else {
                // 2D draws the mutation's override tile instead of a body and
                // keeps only effect/move-mode overlays
                const mutation_branch::OverrideLook &look =
                    look_muts.front().obj().override_look.value();
                sprite_id = look.id;
                const auto cat_it = to_TILE_CATEGORY.find( look.tile_category );
                cat = cat_it != to_TILE_CATEGORY.end() ? cat_it->second : TILE_CATEGORY::NONE;
                overlays = ch->get_overlay_ids_when_override_look();
            }
        } else {
            return;
        }
        sprite_info cspr;
        const bool ctex = lookup_sprite( tiles, sprite_id, cat, p, cspr, 0, nullptr, variant, mask );
        const float ch = CREATURE_BASE_HEIGHT * size_scale;
        const float cw = ch * std::clamp( cspr.aspect, 0.4f, 2.5f );
        // canvas bottom of the body sprite, as the single-billboard path placed it
        const float zbase = wz + terrain_height_offset( here, p ) - ch * cspr.base_drop;
        int creature_relation = CREATURE_NEUTRAL_FLAG;
        switch( critter.attitude_to( you ) ) {
            case Creature::Attitude::HOSTILE:
                creature_relation = CREATURE_HOSTILE_FLAG;
                break;
            case Creature::Attitude::FRIENDLY:
                creature_relation = CREATURE_FRIENDLY_FLAG;
                break;
            default:
                break;
        }
        {
            std::vector<float> &v = bucket_for( MODE_BILLBOARD, ctex ? cspr.atlas : nullptr );
            push_instance( v, dx + 0.5f, dy + 0.5f, zbase, cw, ch, 1.0f, cspr,
                           tone.shade, tone.shade, tone.shade,
                           false, 0, false, -1.0f, false, tone.sat,
                           false, false, false, creature_relation );
            ++count;
        }
        if( !ctex || cspr.px_h <= 0 || cspr.px_w <= 0 ) {
            return;
        }
        // meters per sprite pixel: the body canvas sets the scale every layer
        // shares, so an overlay canvas lands exactly where 2D draws it
        const float px_scale = ch / static_cast<float>( cspr.px_h );
        const float base_center_px = cspr.offset.x + cspr.px_w * 0.5f;
        const float rgt_x = std::sin( g_yaw );
        const float rgt_y = -std::cos( g_yaw );
        int layer = 0;
        int resolved = 0;
        std::string resolved_ids;
        for( size_t i = 0; i < overlays.size(); ++i ) {
            const std::pair<std::string, std::string> &overlay = overlays[i];
            if( count >= MAX_DRAW_INSTANCES ) {
                return;
            }
            std::string draw_id;
            if( !tiles->find_overlay_looks_like_3d( male, overlay.first, overlay.second, draw_id ) ) {
                continue;
            }
            sprite_info ospr;
            const bool icon = is_creature_overlay_icon( overlay.first );
            const std::optional<color_grading_mask> overlay_mask = icon ? std::nullopt :
                    i < overlay_masks.size() && overlay_masks[i] ? overlay_masks[i] : mask;
            if( !lookup_sprite( tiles, draw_id, TILE_CATEGORY::NONE, p, ospr,
                                0, nullptr, "", overlay_mask, !icon && cspr.frozen_fallback ) ||
                ospr.px_h <= 0 || ospr.px_w <= 0 ) {
                continue;
            }
            ++layer;
            ++resolved;
            if( resolved <= 8 ) {
                resolved_ids += resolved_ids.empty() ? "" : ",";
                resolved_ids += draw_id;
            }
            const float oh = ospr.px_h * px_scale;
            const float ow = oh * std::clamp( ospr.aspect, 0.4f, 2.5f );
            // 2D places each layer at tile origin + its sheet sprite offset, so
            // the canvas-bottom/center difference to the body canvas is the
            // layer's displacement (a hat must not drop its opaque bottom to
            // the ground, so per-sprite base_drop is NOT usable here)
            const float zbot = zbase - static_cast<float>(
                                   ( ospr.offset.y + ospr.px_h ) - ( cspr.offset.y + cspr.px_h ) ) *
                               px_scale;
            const float dpx = ( ospr.offset.x + ospr.px_w * 0.5f ) - base_center_px;
            // strict-LESS depth: each later layer sits a bit closer to the camera
            const float off = 0.004f * std::min( layer, 24 );
            const float ax = dx + 0.5f + rgt_x * dpx * px_scale - fwd_x * off;
            const float ay = dy + 0.5f + rgt_y * dpx * px_scale - fwd_y * off;
            std::vector<float> &v = bucket_for( MODE_BILLBOARD, ospr.atlas );
            push_instance( v, ax, ay, zbot, ow, oh, 1.0f, ospr,
                           tone.shade, tone.shade, tone.shade,
                           false, 0, false, -1.0f, false, tone.sat,
                           false, false, false, creature_relation );
            ++count;
        }
        // TEMP paper-doll bring-up diagnostic: one line per base sprite
        static std::unordered_set<std::string> doll_logged;
        if( doll_logged.size() < 120 && doll_logged.insert( sprite_id ).second ) {
            write_status( "doll: " + sprite_id + " overlays=" +
                          std::to_string( overlays.size() ) + " resolved=" +
                          std::to_string( resolved ) + " ids=" + resolved_ids );
        }
    };
    g_shadow_only_gather = false;

    // Creatures live in the tracker, not the map. Visit their actual occupied
    // positions instead of scanning every tile (and every active NPC per empty
    // tile). Sort back into the old z/y/x order, and still ask creature_at for
    // the displayed occupant so riding and hallucination rules stay unchanged.
    if( count >= MAX_DRAW_INSTANCES ) {
        return count;
    }
    creature_tracker &tracker = get_creature_tracker();
    static std::unordered_set<tripoint_bub_ms> occupied;
    occupied.clear();
    for( const Creature &candidate : g->all_creatures() ) {
        const tripoint_bub_ms p = candidate.pos_bub();
        const int dz = p.z() - cz;
        const point d( p.x() - center.x(), p.y() - center.y() );
        if( p.z() < zmin || p.z() > zmax || std::abs( d.x ) > VIEW_RADIUS ||
            std::abs( d.y ) > VIEW_RADIUS || !here.inbounds( p ) ) {
            continue;
        }
        if( dz != 0 && ( std::abs( d.x ) > REGION_RADIUS || std::abs( d.y ) > REGION_RADIUS ) ) {
            continue;
        }
        if( dz < 0 && p.z() < lowest_vis_z ) {
            continue;
        }
        if( dz > 0 && dollhouse[( d.y + REGION_RADIUS ) * REGION_SIZE + ( d.x + REGION_RADIUS )] ) {
            continue;
        }
        if( !tile_in_frusta( frustum, caster_frustum, d, dz * LEVEL_HEIGHT ) ) {
            continue;
        }
        occupied.insert( p );
    }
    static std::vector<tripoint_bub_ms> creature_positions;
    creature_positions.assign( occupied.begin(), occupied.end() );
    std::sort( creature_positions.begin(), creature_positions.end(),
    []( const tripoint_bub_ms & a, const tripoint_bub_ms & b ) {
        if( a.z() != b.z() ) {
            return a.z() < b.z();
        }
        if( a.y() != b.y() ) {
            return a.y() < b.y();
        }
        return a.x() < b.x();
    } );
    g_profile.creature_positions += creature_positions.size();
    uint64_t creature_hash = TERRAIN_GRID_HASH_BASIS;
    for( const tripoint_bub_ms &p : creature_positions ) {
        creature_hash = ( creature_hash ^ static_cast<uint64_t>( p.x() ) ) * TERRAIN_GRID_HASH_PRIME;
        creature_hash = ( creature_hash ^ static_cast<uint64_t>( p.y() ) ) * TERRAIN_GRID_HASH_PRIME;
        creature_hash = ( creature_hash ^ static_cast<uint64_t>( p.z() ) ) * TERRAIN_GRID_HASH_PRIME;
    }
    g_creature_caster_hash = creature_hash;
    for( const tripoint_bub_ms &p : creature_positions ) {
        g_shadow_only_gather = g_same_level_only && p.z() > cz;
        if( count >= MAX_DRAW_INSTANCES ) {
            return count;
        }
        const int dz = p.z() - cz;
        const float wz = dz * LEVEL_HEIGHT;
        const level_cache &cache = here.get_cache_ref( p.z() );
        const Creature *critter = tracker.creature_at( p );
        if( !critter ) {
            continue;
        }
        // the same test 2D's draw_critter_at uses: light, line of
        // sight, distance, invisibility and ALWAYS_VISIBLE are all
        // handled there; the avatar itself is always visible
        if( !you.sees( here, *critter ) ) {
            continue;
        }
        // the creature takes its tile's light tone, exactly like 2D's
        // critter sprites do through the lit shader. a creature 2D draws
        // on an otherwise invisible tile (ALWAYS_VISIBLE, special
        // vision) uses fixed lighting there, so keep it full color.
        const lit_level cll = dz > 0 ? upper_lit_at( cache, p )
                              : cache.visibility_cache[p.x()][p.y()];
        const bool cll_clear = cll == lit_level::LOW || cll == lit_level::LIT ||
                               cll == lit_level::BRIGHT;
        const tile_tone tone = cll_clear ? tone_for( cache, p, cll )
                               : tile_tone{ 1.0f, nv_tint ? 0.0f : 1.0f };
        push_entity( *critter, p, static_cast<float>( p.x() - center.x() ),
                     static_cast<float>( p.y() - center.y() ), wz, tone );
    }
    g_shadow_only_gather = false;

    if( distant_terrain_enabled() ) {
        const bool far_profile = profiling_enabled();
        const Uint64 far_begin = profile_ticks( far_profile );
        const int far_count_start = count;
        // Distant structure reads copy terrain ids into bounded snapshots. Full
        // submaps are borrowed only while refreshing a snapshot, never retained.
        // On or above the surface, include every upper building level. Underground
        // keeps the original single-level far pass. These are absolute Z levels:
        // distant ground must not move with the loaded map's vertical origin.
        const int far_z_min = upos.z() >= 0 ? 0 : std::min( cz, 0 );
        const int far_z_max = upos.z() >= 0 ? OVERMAP_HEIGHT : far_z_min;
        const tripoint_abs_ms center_abs = here.get_abs( center );
        const tripoint_abs_sm center_sm = project_to<coords::sm>( center_abs );
        static uint64_t far_frame = 0;
        ++far_frame;
        static const WORLD *far_cache_world = nullptr;
        static std::string far_cache_dimension;
        static far_snapshot_cache far_cache;
        static distant_lru_list far_lru;
        static std::list<tripoint_abs_sm> far_pending;
        static std::unordered_set<tripoint_abs_sm> far_pending_set;
        // Columns the standing scan could not restore cheaply. Drained only while
        // the view centre stands still.
        static std::list<tripoint_abs_sm> far_pregen;
        static std::unordered_set<tripoint_abs_sm> far_pregen_set;
        static std::unordered_set<tripoint_abs_sm> far_missing;
        static uint64_t far_missing_revision = 0;
        static tripoint_abs_sm far_queue_center;
        static bool far_queue_center_valid = false;
        // Content hash of each column's sidecar as last written or read: an
        // unchanged column is not written again, and the passive scan skips it.
        static std::unordered_map<point_abs_omt, uint64_t> far_sidecar_hashes;
        // Columns already found to have no sidecar, so an active view does not
        // try the file again on every frame. A write clears the entry.
        static std::unordered_set<point_abs_omt> far_sidecar_absent;
        // Columns whose snapshots were re-captured from the live map this frame.
        std::unordered_set<tripoint_abs_omt> far_dirty_columns;
        if( far_cache_world != current_world || far_cache_dimension != current_dimension ) {
            far_cache_world = current_world;
            far_cache_dimension = current_dimension;
            far_cache.clear();
            far_lru.clear();
            far_pending.clear();
            far_pending_set.clear();
            far_pregen.clear();
            far_pregen_set.clear();
            far_missing.clear();
            far_missing_revision = 0;
            far_queue_center_valid = false;
            far_sidecar_hashes.clear();
            far_sidecar_absent.clear();
        }
        const uint64_t buffer_revision = MAPBUFFER.content_revision();
        if( far_missing_revision != buffer_revision ) {
            far_missing_revision = buffer_revision;
            far_missing.clear();
        }
        auto touch_snapshot = [&]( auto entry ) {
            entry->second.last_used = far_frame;
            far_lru.splice( far_lru.end(), far_lru, entry->second.lru_order );
        };
        // Inserts or replaces a snapshot, keeping an existing entry's LRU position.
        auto store_snapshot = [&]( const tripoint_abs_sm & p,
        distant_terrain_snapshot && snapshot ) -> distant_terrain_snapshot * {
            auto existing = far_cache.find( p );
            if( existing == far_cache.end() && far_cache.size() >= FAR_TERRAIN_CACHE_MAX_SUBMAPS )
            {
                const auto oldest = far_lru.begin();
                if( oldest == far_lru.end() ) {
                    return nullptr;
                }
                const auto cached = far_cache.find( *oldest );
                if( cached == far_cache.end() || cached->second.last_used == far_frame ) {
                    return nullptr;
                }
                far_cache.erase( cached );
                far_lru.erase( oldest );
            }
            if( existing == far_cache.end() )
            {
                existing = far_cache.try_emplace( p ).first;
                far_lru.push_back( p );
                existing->second.lru_order = std::prev( far_lru.end() );
            }
            const distant_lru_list::iterator order = existing->second.lru_order;
            existing->second = std::move( snapshot );
            existing->second.lru_order = order;
            far_missing.erase( p );
            touch_snapshot( existing );
            return &existing->second;
        };
        auto capture_snapshot = [&]( const tripoint_abs_sm & p,
        const submap & sm ) -> const distant_terrain_snapshot * {
            const auto existing = far_cache.find( p );
            const std::pair<uint64_t, uint64_t> stamp = sm.geometry_stamp();
            if( existing != far_cache.end() && !existing->second.from_sidecar &&
                existing->second.geometry_stamp == stamp )
            {
                touch_snapshot( existing );
                return &existing->second;
            }
            distant_terrain_snapshot snapshot;
            snapshot.geometry_stamp = stamp;
            if( sm.is_uniform() )
            {
                snapshot.uniform_terrain = sm.get_ter( point_sm_ms::zero );
                snapshot.open_air = snapshot.uniform_terrain &&
                snapshot.uniform_terrain->has_flag( ter_furn_flag::TFLAG_NO_FLOOR );
            } else
            {
                snapshot.terrain.resize( SEEX * SEEY );
                snapshot.grades.resize( SEEX * SEEY );
                bool any_grade = false;
                for( int y = 0; y < SEEY; ++y ) {
                    for( int x = 0; x < SEEX; ++x ) {
                        const point_sm_ms local( x, y );
                        snapshot.terrain[y * SEEX + x] = sm.get_ter( local );
                        const graded_surface *grade = sm.get_grade( local );
                        snapshot.grades[y * SEEX + x] = grade ? *grade :
                        graded_surface{ std::numeric_limits<int>::min(), 0 };
                        any_grade = any_grade || grade;
                    }
                }
                if( !any_grade ) {
                    snapshot.grades.clear();
                }
            }
            distant_terrain_snapshot *stored = store_snapshot( p, std::move( snapshot ) );
            if( stored && here.has_loaded_submap( p ) )
            {
                // The live map holds this column: its sidecar follows the map.
                far_dirty_columns.insert( project_to<coords::omt>( p ) );
            }
            return stored;
        };
        auto snapshot_for = [&]( const tripoint_abs_sm & p ) -> const distant_terrain_snapshot * {
            const auto cached = far_cache.find( p );
            if( cached != far_cache.end() && !here.has_loaded_submap( p ) )
            {
                touch_snapshot( cached );
                return &cached->second;
            }
            const submap *resident = MAPBUFFER.get_submap_if_loaded( p );
            if( resident && ( cached == far_cache.end() || cached->second.from_sidecar ||
                              cached->second.geometry_stamp != resident->geometry_stamp() ) )
            {
                return capture_snapshot( p, *resident );
            }
            if( cached != far_cache.end() )
            {
                touch_snapshot( cached );
                return &cached->second;
            }
            return nullptr;
        };
        auto queue_source = [&]( const tripoint_abs_sm & p ) {
            if( far_cache.count( p ) == 0 && far_missing.count( p ) == 0 &&
                far_pending_set.insert( p ).second ) {
                far_pending.push_back( p );
            }
        };
        // A submap belongs to the far band when some tile is beyond the near
        // circle and its nearest tile is within the far radius. The far loop
        // applies the same test before it draws or queues a submap.
        const auto in_far_band = [&]( const tripoint_abs_sm & p ) {
            const tripoint_abs_ms abs = project_to<coords::ms>( p );
            const point d( abs.x() - center_abs.x(), abs.y() - center_abs.y() );
            int max_corner_range2 = 0;
            for( const int x : {
                     d.x, d.x + SEEX - 1
                 } ) {
                for( const int y : {
                         d.y, d.y + SEEY - 1
                     } ) {
                    max_corner_range2 = std::max( max_corner_range2, x * x + y * y );
                }
            }
            if( max_corner_range2 <= VIEW_RADIUS * VIEW_RADIUS ) {
                return false;
            }
            const point nearest( std::clamp( 0, d.x, d.x + SEEX - 1 ),
                                 std::clamp( 0, d.y, d.y + SEEY - 1 ) );
            return nearest.x * nearest.x + nearest.y * nearest.y <=
                   FAR_SUBMAP_RADIUS * FAR_SUBMAP_RADIUS;
        };
        // True when every submap of the column has a snapshot.
        const auto far_column_complete = [&]( const tripoint_abs_omt & om_addr ) {
            if( far_cache.size() < FAR_SIDECAR_SUBMAPS ) {
                return false;
            }
            for( int z = -OVERMAP_DEPTH; z <= OVERMAP_HEIGHT; ++z ) {
                for( int slot = 0; slot < 4; ++slot ) {
                    if( far_cache.count( far_sidecar_submap( om_addr, z, slot ) ) == 0 ) {
                        return false;
                    }
                }
            }
            return true;
        };
        // Writes the column's sidecar unless the stored one already matches.
        const auto sync_far_sidecar = [&]( const tripoint_abs_omt & om_addr ) {
            if( !far_column_complete( om_addr ) ) {
                return;
            }
            std::vector<uint8_t> payload;
            payload.reserve( 4096 );
            for( int z = -OVERMAP_DEPTH; z <= OVERMAP_HEIGHT; ++z ) {
                for( int slot = 0; slot < 4; ++slot ) {
                    far_sidecar_encode_submap( payload,
                                               far_cache.at( far_sidecar_submap( om_addr, z, slot ) ) );
                }
            }
            const uint64_t hash = far_sidecar_hash( payload );
            const auto known = far_sidecar_hashes.find( om_addr.xy() );
            if( known != far_sidecar_hashes.end() && known->second == hash ) {
                return;
            }
            if( far_sidecar_write( om_addr, payload ) ) {
                far_sidecar_hashes[om_addr.xy()] = hash;
                far_sidecar_absent.erase( om_addr.xy() );
                ++g_profile.far_sidecar_write;
            }
        };
        // Restores a whole column from its sidecar. False when there is none.
        const auto load_far_sidecar = [&]( const tripoint_abs_omt & om_addr ) {
            std::vector<uint8_t> payload;
            uint64_t hash = 0;
            if( !far_sidecar_read( om_addr, payload, hash ) ) {
                return false;
            }
            far_sidecar_reader reader{ payload.data(), payload.data() + payload.size() };
            std::array<distant_terrain_snapshot, FAR_SIDECAR_SUBMAPS> decoded;
            for( distant_terrain_snapshot &snapshot : decoded ) {
                if( !far_sidecar_decode_submap( reader, snapshot ) ) {
                    return false;
                }
                snapshot.from_sidecar = true;
                snapshot.geometry_stamp = { 0, hash };
            }
            if( reader.at != reader.end ) {
                return false;
            }
            // All or nothing: a rejected file leaves the cache as it was.
            for( int z = -OVERMAP_DEPTH; z <= OVERMAP_HEIGHT; ++z ) {
                for( int slot = 0; slot < 4; ++slot ) {
                    const tripoint_abs_sm pos = far_sidecar_submap( om_addr, z, slot );
                    const auto cached = far_cache.find( pos );
                    if( cached != far_cache.end() && !cached->second.from_sidecar ) {
                        continue;
                    }
                    store_snapshot( pos,
                                    std::move( decoded[static_cast<size_t>( z + OVERMAP_DEPTH ) * 4 + slot] ) );
                }
            }
            far_sidecar_hashes[om_addr.xy()] = hash;
            ++g_profile.far_sidecar;
            return true;
        };
        // Takes one submap from the map buffer, snapshots it and releases it
        // again unless it was already loaded. False when it has no saved source.
        const auto read_far_submap = [&]( const tripoint_abs_sm & pos ) {
            const bool was_loaded = MAPBUFFER.get_submap_if_loaded( pos ) != nullptr;
            const submap *sm = MAPBUFFER.lookup_saved_submap( pos );
            if( !sm ) {
                return false;
            }
            ++g_profile.far_disk;
            capture_snapshot( pos, *sm );
            if( !was_loaded ) {
                MAPBUFFER.evict_unmodified_submap( pos, here );
            }
            return true;
        };
        // Completes a column that exists on disk: its other quads are read, and a
        // surface level that was never saved because it is uniform is regenerated.
        const auto read_far_column = [&]( const tripoint_abs_omt & om_addr ) {
            for( int z = -OVERMAP_DEPTH; z <= OVERMAP_HEIGHT; ++z ) {
                for( int slot = 0; slot < 4; ++slot ) {
                    const tripoint_abs_sm pos = far_sidecar_submap( om_addr, z, slot );
                    if( far_cache.count( pos ) != 0 ) {
                        continue;
                    }
                    if( read_far_submap( pos ) ) {
                        continue;
                    }
                    const oter_id &om_ter = overmap_buffer.ter_existing( tripoint_abs_omt( om_addr.xy(), z ) );
                    if( z >= 0 && om_ter->has_uniform_terrain() ) {
                        MAPBUFFER.generate_uniform_omt( pos, om_ter );
                        if( const submap *uniform = MAPBUFFER.get_submap_if_loaded( pos ) ) {
                            capture_snapshot( pos, *uniform );
                            MAPBUFFER.evict_unmodified_submap( pos, here );
                            continue;
                        }
                    }
                    // Nothing on disk and nothing to regenerate: remember that.
                    distant_terrain_snapshot placeholder;
                    placeholder.from_sidecar = true;
                    placeholder.geometry_stamp = { 0, 0 };
                    store_snapshot( pos, std::move( placeholder ) );
                }
            }
            sync_far_sidecar( om_addr );
        };
        const bool memory_visible = you.should_show_map_memory();
        // Replay cache for submap LOD. Blocks do not depend on the view centre,
        // so they survive walking; they are dropped when the level, the tileset,
        // the same-level mode or the map-memory display changes.
        static far_block_cache block_cache;
        static int block_center_z = 0;
        static uint64_t block_generation = 0;
        uint64_t generation = 0;
        const auto mix_generation = [&generation]( const uint64_t value ) {
            generation = ( generation ^ value ) * TERRAIN_GRID_HASH_PRIME;
        };
        mix_generation( terrain_height_enabled() ? 1 : 0 );
        mix_generation( g_same_level_only ? 1 : 0 );
        mix_generation( memory_visible ? 1 : 0 );
        mix_generation( reinterpret_cast<uintptr_t>( sprite_cache_tileset().get() ) );
        if( block_center_z != cz || block_generation != generation ) {
            block_cache.clear();
            block_center_z = cz;
            block_generation = generation;
        }
        int generated_blocks = 0;
        const Uint64 block_budget_begin = SDL_GetTicks();
        // A full cache drops its least recently used quarter instead of
        // everything, so the submaps still in view are not regenerated.
        const auto evict_far_blocks = [&]() {
            std::vector<far_block_cache::iterator> entries;
            entries.reserve( block_cache.size() );
            for( auto it = block_cache.begin(); it != block_cache.end(); ++it ) {
                entries.push_back( it );
            }
            const size_t drop = std::min( entries.size(),
                                          std::max<size_t>( 1, entries.size() / 4 ) );
            std::nth_element( entries.begin(), entries.begin() + drop, entries.end(),
            []( const far_block_cache::iterator & a, const far_block_cache::iterator & b ) {
                return a->second.last_used < b->second.last_used;
            } );
            for( size_t i = 0; i < drop; ++i ) {
                block_cache.erase( entries[i] );
            }
            g_profile.far_block_evict += drop;
        };
        constexpr size_t instance_floats = INSTANCE_STRIDE / sizeof( float );
        // Bucket and grid growth of one tile variant, turned into block records.
        struct far_capture {
            std::vector<size_t> bucket_sizes;
            size_t cells = 0;
        };
        const auto capture_begin = [&]( far_capture & capture ) {
            capture.bucket_sizes.resize( buckets.size() );
            for( size_t i = 0; i < buckets.size(); ++i ) {
                capture.bucket_sizes[i] = buckets[i].data.size();
            }
            capture.cells = g_terrain_grid.cells.size();
        };
        const auto capture_end = [&]( far_capture & capture, far_block & block, const point & smd,
        const float level_z, const bool height ) {
            for( size_t i = 0; i < buckets.size(); ++i ) {
                const size_t before = i < capture.bucket_sizes.size() ? capture.bucket_sizes[i] : 0;
                const std::vector<float> &data = buckets[i].data;
                for( size_t at = before; at + instance_floats <= data.size(); at += instance_floats ) {
                    far_block::instance inst;
                    inst.bucket = far_block_bucket( block, buckets[i].mode, buckets[i].atlas );
                    std::memcpy( inst.data, data.data() + at, sizeof( inst.data ) );
                    inst.data[0] -= static_cast<float>( smd.x );
                    inst.data[1] -= static_cast<float>( smd.y );
                    inst.data[2] -= level_z;
                    inst.height = height;
                    block.instances.push_back( inst );
                }
            }
            constexpr Uint32 grid_size = static_cast<Uint32>( TERRAIN_HEIGHT_SIZE );
            for( size_t i = capture.cells; i < g_terrain_grid.cells.size(); ++i ) {
                const Uint32 cell = g_terrain_grid.cells[i];
                far_block::cell c;
                c.lx = static_cast<uint8_t>( static_cast<int>( cell % grid_size ) + TERRAIN_HEIGHT_ORIGIN - smd.x );
                c.ly = static_cast<uint8_t>( static_cast<int>( cell / grid_size ) + TERRAIN_HEIGHT_ORIGIN - smd.y );
                c.atlas = g_terrain_grid.cell_atlases[i];
                std::memcpy( c.material,
                             g_terrain_grid.materials.data() +
                             static_cast<size_t>( cell ) * TERRAIN_GRID_MATERIAL_FLOATS,
                             sizeof( c.material ) );
                c.height = height;
                block.cells.push_back( c );
            }
        };
        const auto replay_far_block = [&]( const far_block & block, const point & smd,
        const float level_z, const bool gray_visible ) {
            const float ref_delta = static_cast<float>(
                                        ( block.reference_m - g_terrain_height.reference_m ) * TERRAIN_HEIGHT_VERTICAL_SCALE );
            for( size_t index = 0; index < block.tiles.size(); ++index ) {
                const far_block::tile &t = block.tiles[index];
                const point d = smd + point( static_cast<int>( index ) % SEEX,
                                             static_cast<int>( index ) / SEEX );
                const int range2 = d.x * d.x + d.y * d.y;
                if( range2 <= VIEW_RADIUS * VIEW_RADIUS || range2 > FAR_SUBMAP_RADIUS * FAR_SUBMAP_RADIUS ) {
                    continue;
                }
                // A block stores both variants. The current view decides which
                // one a tile shows: remembered tiles inside the memory radius,
                // otherwise live structure where there is a line of sight.
                const bool use_memory = block.has_memory && t.memory_tile &&
                                        range2 <= FAR_MEMORY_RADIUS * FAR_MEMORY_RADIUS;
                const bool use_structure = gray_visible && !use_memory;
                const uint32_t inst_begin = t.first_instance + ( use_memory ? 0 : t.memory_instances );
                const uint32_t inst_end = inst_begin + ( use_memory ? t.memory_instances :
                                          ( use_structure ? t.structure_instances : 0 ) );
                for( uint32_t i = inst_begin; i < inst_end; ++i ) {
                    const far_block::instance &in = block.instances[i];
                    const far_block::bucket_ref &b = block.buckets[in.bucket];
                    std::vector<float> &v = bucket_for( b.mode, b.atlas );
                    const size_t first = v.size();
                    v.resize( first + instance_floats );
                    float *out = v.data() + first;
                    std::memcpy( out, in.data, sizeof( in.data ) );
                    out[0] += static_cast<float>( smd.x );
                    out[1] += static_cast<float>( smd.y );
                    out[2] += level_z + ( in.height ? ref_delta : 0.0f );
                    out[20] = level_z;
                    ++count;
                    if( static_cast<int>( out[14] ) & WATER_FLAG ) {
                        ++g_water_instances;
                    }
                }
                const uint32_t cell_begin = t.first_cell + ( use_memory ? 0 : t.memory_cells );
                const uint32_t cell_end = cell_begin + ( use_memory ? t.memory_cells :
                                          ( use_structure ? t.structure_cells : 0 ) );
                for( uint32_t i = cell_begin; i < cell_end; ++i ) {
                    const far_block::cell &c = block.cells[i];
                    const point grid_pos = smd + point( c.lx, c.ly ) -
                                           point( TERRAIN_HEIGHT_ORIGIN, TERRAIN_HEIGHT_ORIGIN );
                    if( grid_pos.x < 0 || grid_pos.y < 0 ||
                        grid_pos.x + 1 >= TERRAIN_HEIGHT_SIZE ||
                        grid_pos.y + 1 >= TERRAIN_HEIGHT_SIZE ) {
                        continue;
                    }
                    const Uint32 cell = static_cast<Uint32>( grid_pos.y * TERRAIN_HEIGHT_SIZE +
                                        grid_pos.x );
                    float *out = g_terrain_grid.materials.data() +
                                 static_cast<size_t>( cell ) * TERRAIN_GRID_MATERIAL_FLOATS;
                    std::memcpy( out, c.material, sizeof( c.material ) );
                    if( c.height && out[13] > 0.5f ) {
                        out[12] += ref_delta;
                    }
                    commit_grid_cell( cell, c.atlas, true );
                    ++g_profile.height_instances;
                }
                ++g_profile.far_tiles;
            }
        };

        constexpr int far_radius_sm = ( FAR_SUBMAP_RADIUS + SEEX - 1 ) / SEEX;
        for( int smy = -far_radius_sm; smy <= far_radius_sm; ++smy ) {
            for( int smx = -far_radius_sm; smx <= far_radius_sm; ++smx ) {
                if( count >= MAX_DRAW_INSTANCES ) {
                    return count;
                }
                const tripoint_abs_sm column_pos = center_sm + point_rel_sm( smx, smy );
                const tripoint_abs_ms column_abs = project_to<coords::ms>( column_pos );
                const point smd( column_abs.x() - center_abs.x(), column_abs.y() - center_abs.y() );
                int max_corner_range2 = 0;
                for( const int x : {
                         smd.x, smd.x + SEEX - 1
                     } ) {
                    for( const int y : {
                             smd.y, smd.y + SEEY - 1
                         } ) {
                        max_corner_range2 = std::max( max_corner_range2, x * x + y * y );
                    }
                }
                if( max_corner_range2 <= VIEW_RADIUS * VIEW_RADIUS ) {
                    continue;
                }
                const point nearest( std::clamp( 0, smd.x, smd.x + SEEX - 1 ),
                                     std::clamp( 0, smd.y, smd.y + SEEY - 1 ) );
                if( nearest.x * nearest.x + nearest.y * nearest.y >
                    FAR_SUBMAP_RADIUS * FAR_SUBMAP_RADIUS ) {
                    continue;
                }
                ++g_profile.far_columns;
                // One conservative test for the whole column first: most columns
                // sit entirely outside the view, and the per-level loop below only
                // refines the ones that can be seen. The box spans every level's
                // culling bounds, so it never rejects a column a level would keep.
                float column_z0 = ( far_z_min - cz ) * LEVEL_HEIGHT - CULL_Z_BELOW;
                float column_z1 = ( far_z_max - cz ) * LEVEL_HEIGHT + CULL_Z_ABOVE;
                if( terrain_height_enabled() ) {
                    column_z0 += std::min( 0.0f, g_terrain_height.min_z );
                    column_z1 += std::max( 0.0f, g_terrain_height.max_z );
                }
                const vec3 column_min{ static_cast<float>( smd.x ) - CULL_XY_MARGIN,
                                       static_cast<float>( smd.y ) - CULL_XY_MARGIN, column_z0 };
                const vec3 column_max{ static_cast<float>( smd.x + SEEX ) + CULL_XY_MARGIN,
                                       static_cast<float>( smd.y + SEEY ) + CULL_XY_MARGIN, column_z1 };
                if( !aabb_in_frustum( frustum, column_min, column_max ) &&
                    !( caster_frustum && aabb_in_frustum( *caster_frustum, column_min, column_max ) ) ) {
                    continue;
                }
                // Frustum work precedes LOS. A fully contained submap needs no
                // per-tile plane tests later; an intersecting one stays conservative.
                std::array<uint8_t, OVERMAP_LAYERS> z_frustum{};
                bool any_in_frustum = false;
                for( int zlev = far_z_min; zlev <= far_z_max; ++zlev ) {
                    const float wz = ( zlev - cz ) * LEVEL_HEIGHT;
                    if( !bounds_in_frusta( frustum, caster_frustum, static_cast<float>( smd.x ),
                                           static_cast<float>( smd.y ),
                                           static_cast<float>( smd.x + SEEX ),
                                           static_cast<float>( smd.y + SEEY ), wz ) ) {
                        continue;
                    }
                    const bool fully_in_frustum = bounds_fully_in_frustum(
                                                      frustum, static_cast<float>( smd.x ),
                                                      static_cast<float>( smd.y ),
                                                      static_cast<float>( smd.x + SEEX ),
                                                      static_cast<float>( smd.y + SEEY ), wz ) ||
                                                  ( caster_frustum && bounds_fully_in_frustum(
                                                        *caster_frustum, static_cast<float>( smd.x ),
                                                        static_cast<float>( smd.y ),
                                                        static_cast<float>( smd.x + SEEX ),
                                                        static_cast<float>( smd.y + SEEY ), wz ) );
                    z_frustum[zlev - far_z_min] = fully_in_frustum ? 2 : 1;
                    any_in_frustum = true;
                }
                if( !any_in_frustum ) {
                    continue;
                }
                const bool memory_possible =
                    nearest.x * nearest.x + nearest.y * nearest.y <= FAR_MEMORY_RADIUS * FAR_MEMORY_RADIUS;
                // The existing observer-level LOS gate is shared by the column;
                // memory remains independent of it on every level.
                const bool gray_visible = gray_los_visible(
                                              column_abs + point_rel_ms( SEEX / 2, SEEY / 2 ) );
                if( !gray_visible && !memory_possible ) {
                    continue;
                }
                const distant_terrain_snapshot *ground_snapshot = far_z_min <= 0 ?
                        snapshot_for( tripoint_abs_sm( column_pos.x(), column_pos.y(), 0 ) ) : nullptr;
                for( int zlev = far_z_min; zlev <= far_z_max; ++zlev ) {
                    g_shadow_only_gather = g_same_level_only && zlev > cz;
                    if( count >= MAX_DRAW_INSTANCES ) {
                        return count;
                    }
                    const uint8_t frustum_state = z_frustum[zlev - far_z_min];
                    if( frustum_state == 0 ) {
                        continue;
                    }
                    ++g_profile.far_submaps;
                    const float wz = ( zlev - cz ) * LEVEL_HEIGHT;
                    const tripoint_abs_sm sm_pos( column_pos.x(), column_pos.y(), zlev );
                    const tripoint_abs_ms sm_abs = project_to<coords::ms>( sm_pos );
                    const distant_terrain_snapshot *snapshot = snapshot_for( sm_pos );
                    if( !snapshot && gray_visible ) {
                        queue_source( sm_pos );
                    }
                    const bool uniform_open_air = snapshot && snapshot->open_air;
                    const bool has_memory_region = memory_visible &&
                                                   you.has_map_memory_in_region(
                                                       sm_abs, sm_abs + point_rel_ms( SEEX - 1, SEEY - 1 ) );
                    if( ( !snapshot || uniform_open_air ) && !has_memory_region ) {
                        continue;
                    }
                    // Interior neighbors are direct snapshot reads. Only a submap edge
                    // needs the adjacent snapshot, looked up at most once per direction.
                    std::array<const distant_terrain_snapshot *, 4> neighbor_snapshots{};
                    std::array<bool, 4> neighbor_searched{};
                    const auto read_neighbors = [&]() {
                        for( int direction = 0; direction < 4; ++direction ) {
                            const tripoint_abs_sm neighbor_pos =
                                sm_pos + point_rel_sm( offsets[direction].x, offsets[direction].y );
                            neighbor_snapshots[direction] = snapshot_for( neighbor_pos );
                            neighbor_searched[direction] = true;
                            if( !neighbor_snapshots[direction] ) {
                                queue_source( neighbor_pos );
                            }
                        }
                    };
                    const auto neighbor_signature = [&]() {
                        uint64_t signature = far_snapshot_stamp( ground_snapshot );
                        for( const distant_terrain_snapshot *neighbor : neighbor_snapshots ) {
                            signature = ( signature ^ far_snapshot_stamp( neighbor ) ) * TERRAIN_GRID_HASH_PRIME;
                        }
                        return signature;
                    };
                    // NOLINTNEXTLINE(cata-xy)
                    const auto neighbor_terrain = [&]( const int direction, const int lx,
                    const int ly ) -> ter_id {
                        const point offset = offsets[direction];
                        // NOLINTNEXTLINE(cata-combine-locals-into-point)
                        const int nx = lx + offset.x;
                        const int ny = ly + offset.y;
                        if( nx >= 0 && nx < SEEX && ny >= 0 && ny < SEEY )
                        {
                            return snapshot->terrain_at( point_sm_ms( nx, ny ) );
                        }
                        if( !neighbor_searched[direction] )
                        {
                            neighbor_searched[direction] = true;
                            const tripoint_abs_sm neighbor_pos = sm_pos + point_rel_sm( offset.x, offset.y );
                            neighbor_snapshots[direction] = snapshot_for( neighbor_pos );
                            if( !neighbor_snapshots[direction] ) {
                                queue_source( neighbor_pos );
                            }
                        }
                        const distant_terrain_snapshot *neighbor = neighbor_snapshots[direction];
                        if( !neighbor )
                        {
                            return t_null;
                        }
                        const point_sm_ms local( ( nx + SEEX ) % SEEX, ( ny + SEEY ) % SEEX );
                        return neighbor->terrain_at( local );
                    };
                    // Replay the submap's cached LOD while it is still valid, generate
                    // it when the per-frame budget allows, otherwise leave it for the
                    // next frame.
                    const far_block *block = nullptr;
                    const far_block_key key{ sm_pos, far_snapshot_stamp( snapshot ), generation,
                                             has_memory_region };
                    if( const auto cached = block_cache.find( key ); cached != block_cache.end() ) {
                        far_block &entry = cached->second;
                        bool valid = true;
                        if( entry.has_memory && entry.memory_epoch != g_far_memory_epoch ) {
                            if( far_memory_signature( you, sm_abs ) == entry.memory_signature ) {
                                entry.memory_epoch = g_far_memory_epoch;
                            } else {
                                valid = false;
                            }
                        }
                        if( valid && ( far_frame - entry.validated_frame >= FAR_BLOCK_REVALIDATE_FRAMES ||
                                       entry.validated_revision != buffer_revision ) ) {
                            read_neighbors();
                            if( neighbor_signature() == entry.neighbor_signature ) {
                                entry.validated_frame = far_frame;
                                entry.validated_revision = buffer_revision;
                            } else {
                                valid = false;
                            }
                        }
                        if( valid ) {
                            block = &entry;
                            entry.last_used = far_frame;
                        } else {
                            block_cache.erase( cached );
                        }
                    }
                    if( !block && generated_blocks < FAR_BLOCK_GENERATE_PER_FRAME &&
                        ( generated_blocks == 0 ||
                          SDL_GetTicks() - block_budget_begin < FAR_BLOCK_TIME_BUDGET_MS ) ) {
                        far_block fresh;
                        fresh.tiles.resize( SEEX * SEEY );
                        fresh.reference_m = g_terrain_height.reference_m;
                        fresh.has_memory = has_memory_region;
                        fresh.memory_epoch = g_far_memory_epoch;
                        fresh.validated_frame = far_frame;
                        fresh.validated_revision = buffer_revision;
                        read_neighbors();
                        fresh.neighbor_signature = neighbor_signature();
                        if( has_memory_region ) {
                            fresh.memory_signature = far_memory_signature( you, sm_abs );
                        }
                        // The generation appends every tile to this frame's buckets
                        // and grid. Undo that afterwards; the replay emits only the
                        // tiles the current view keeps.
                        far_capture capture;
                        capture_begin( capture );
                        const std::vector<size_t> start_sizes = capture.bucket_sizes;
                        const size_t start_cells = capture.cells;
                        std::vector<size_t> grid_bucket_sizes;
                        grid_bucket_sizes.reserve( g_terrain_grid.buckets.size() );
                        for( const terrain_grid_bucket &bucket : g_terrain_grid.buckets ) {
                            grid_bucket_sizes.push_back( bucket.indices.size() );
                        }
                        const int count_before = count;
                        const int water_before = g_water_instances;
                        const uint64_t height_before = g_profile.height_instances;
                        const uint64_t tiles_before = g_profile.far_tiles;
                        const uint64_t grid_tiles = g_terrain_grid.tiles;
                        const uint64_t grid_hash = g_terrain_grid.hash;
                        const point grid_min( g_terrain_grid.min_x, g_terrain_grid.min_y );
                        const point grid_max( g_terrain_grid.max_x, g_terrain_grid.max_y );
                        const bool height = terrain_height_enabled() && zlev >= 0;
                        for( int ly = 0; ly < SEEY; ++ly ) {
                            for( int lx = 0; lx < SEEX; ++lx ) {
                                const point d = smd + point( lx, ly );
                                const tripoint_abs_ms abs_p = sm_abs + point_rel_ms( lx, ly );
                                const graded_surface *grade = snapshot ? snapshot->grade_at( point_sm_ms( lx, ly ) ) :
                                                              nullptr;
                                if( !grade && zlev > 0 && ground_snapshot ) {
                                    grade = ground_snapshot->grade_at( point_sm_ms( lx, ly ) );
                                }
                                far_block::tile &t = fresh.tiles[ly * SEEX + lx];
                                t.first_instance = static_cast<uint32_t>( fresh.instances.size() );
                                t.first_cell = static_cast<uint32_t>( fresh.cells.size() );
                                if( has_memory_region ) {
                                    const memorized_tile &mem = you.get_memorized_tile( abs_p );
                                    if( !mem.get_ter_id().empty() || !mem.get_dec_id().empty() ) {
                                        t.memory_tile = true;
                                        capture_begin( capture );
                                        gather_memory_tile( here.get_bub( abs_p ), d, wz, zlev <= cz, grade );
                                        capture_end( capture, fresh, smd, wz, height );
                                    }
                                }
                                t.memory_instances = static_cast<uint8_t>( fresh.instances.size() - t.first_instance );
                                t.memory_cells = static_cast<uint8_t>( fresh.cells.size() - t.first_cell );
                                // The structure variant is stored whether or not the
                                // submap is in sight right now, so a line of sight
                                // gained later replays the same block.
                                if( snapshot && !uniform_open_air ) {
                                    const ter_id t_id = snapshot->terrain_at( point_sm_ms( lx, ly ) );
                                    if( t_id ) {
                                        std::array<ter_id, 4> neighborhood;
                                        for( int direction = 0; direction < 4; ++direction ) {
                                            neighborhood[direction] = neighbor_terrain( direction, lx, ly );
                                        }
                                        capture_begin( capture );
                                        gather_structure_tile( t_id.obj(), here.get_bub( abs_p ), d, wz, grade,
                                                               neighborhood );
                                        capture_end( capture, fresh, smd, wz, height );
                                    }
                                }
                                t.structure_instances = static_cast<uint8_t>(
                                                            fresh.instances.size() - t.first_instance - t.memory_instances );
                                t.structure_cells = static_cast<uint8_t>(
                                                        fresh.cells.size() - t.first_cell - t.memory_cells );
                            }
                        }
                        for( size_t i = 0; i < buckets.size(); ++i ) {
                            buckets[i].data.resize( i < start_sizes.size() ? start_sizes[i] : 0 );
                        }
                        for( size_t i = 0; i < g_terrain_grid.buckets.size(); ++i ) {
                            g_terrain_grid.buckets[i].indices.resize(
                                i < grid_bucket_sizes.size() ? grid_bucket_sizes[i] : 0 );
                        }
                        g_terrain_grid.cells.resize( start_cells );
                        g_terrain_grid.cell_atlases.resize( start_cells );
                        g_terrain_grid.tiles = grid_tiles;
                        g_terrain_grid.hash = grid_hash;
                        g_terrain_grid.min_x = grid_min.x;
                        g_terrain_grid.min_y = grid_min.y;
                        g_terrain_grid.max_x = grid_max.x;
                        g_terrain_grid.max_y = grid_max.y;
                        count = count_before;
                        g_water_instances = water_before;
                        g_profile.height_instances = height_before;
                        g_profile.far_tiles = tiles_before;
                        if( block_cache.size() >= FAR_BLOCK_CACHE_MAX ) {
                            evict_far_blocks();
                        }
                        fresh.last_used = far_frame;
                        const auto inserted = block_cache.emplace( key, std::move( fresh ) );
                        block = &inserted.first->second;
                        ++generated_blocks;
                        ++g_profile.far_block_gen;
                    }
                    if( block ) {
                        replay_far_block( *block, smd, wz, gray_visible );
                        continue;
                    }
                    // The generation budget is spent. Leave this submap undrawn for
                    // this frame instead of walking its tiles one by one.
                    ++g_profile.far_block_skip;
                }
            }
        }
        // Completed snapshots survive movement, so a bounded queue keeps making
        // progress without repeating the first unfinished frontier every frame.
        if( !far_queue_center_valid || far_queue_center != center_sm ) {
            far_queue_center = center_sm;
            far_queue_center_valid = true;
            for( auto it = far_pending.begin(); it != far_pending.end(); ) {
                if( far_cache.count( *it ) != 0 || far_missing.count( *it ) != 0 ||
                    it->z() < far_z_min || it->z() > far_z_max || !in_far_band( *it ) ) {
                    far_pending_set.erase( *it );
                    it = far_pending.erase( it );
                } else {
                    ++it;
                }
            }
            const auto queue_distance = [&]( const tripoint_abs_sm & p ) {
                const tripoint_abs_ms abs = project_to<coords::ms>( p );
                const point d( abs.x() - center_abs.x(), abs.y() - center_abs.y() );
                return d.x * d.x + d.y * d.y;
            };
            far_pending.sort( [&]( const tripoint_abs_sm & a, const tripoint_abs_sm & b ) {
                const int a_distance = queue_distance( a );
                const int b_distance = queue_distance( b );
                if( a_distance != b_distance ) {
                    return a_distance < b_distance;
                }
                if( ( a.z() == 0 ) != ( b.z() == 0 ) ) {
                    return a.z() == 0;
                }
                if( a.z() != b.z() ) {
                    return a.z() < b.z();
                }
                if( a.x() != b.x() ) {
                    return a.x() < b.x();
                }
                return a.y() < b.y();
            } );
        }
        // Reading a saved quad and generating a real OMT block the main thread for
        // far longer than a frame, so they only run while the view centre stands
        // still. Turning the camera, moving the pointer and acting in place all
        // leave the centre where it is and do not stop them.
        struct far_source_activity {
            point_abs_ms center;
            Uint64 last_move_tick = 0;
            Uint64 last_heavy_tick = 0;
            double last_heavy_ms = 0.0;
        };
        static far_source_activity activity;
        const Uint64 source_now = SDL_GetTicks();
        if( activity.center != center_abs.xy() ) {
            activity.center = center_abs.xy();
            activity.last_move_tick = source_now;
        }
        const Uint64 idle_ms = source_now - activity.last_move_tick;
        const bool passive = idle_ms >= FAR_SOURCE_PASSIVE_MS;
        const Uint64 heavy_gap = std::max<Uint64>( FAR_SOURCE_HEAVY_GAP_MS,
                                 static_cast<Uint64>( activity.last_heavy_ms * FAR_SOURCE_HEAVY_DUTY ) );
        const bool heavy_allowed = passive &&
                                   ( idle_ms >= FAR_SOURCE_FULL_DUTY_MS ||
                                     source_now - activity.last_heavy_tick >= heavy_gap );
        g_profile.far_idle_ms = static_cast<double>( idle_ms );

        const Uint64 source_begin = profile_ticks( true );
        // At most one heavy item per frame, across both queues.
        bool frame_heavy_done = false;
        // Works through one queue. `require_visible` drops entries the view no
        // longer needs; `allow_heavy` permits quad reads, and both those and real
        // generation are additionally limited by the duty gap.
        const auto drain_far_sources = [&]( std::list<tripoint_abs_sm> &pending,
                                            std::unordered_set<tripoint_abs_sm> &pending_set,
                                            const bool require_visible, const bool allow_heavy,
        const size_t scan_limit ) {
            size_t scanned = 0;
            const Uint64 drain_begin = profile_ticks( true );
            for( auto next = pending.begin();
                 next != pending.end() && scanned < scan_limit && !frame_heavy_done &&
                 profile_ms( drain_begin, profile_ticks( true ) ) < FAR_SOURCE_TIME_BUDGET_MS; ) {
                const tripoint_abs_sm sm_pos = *next;
                next = pending.erase( next );
                pending_set.erase( sm_pos );
                ++scanned;
                if( far_cache.count( sm_pos ) != 0 || far_missing.count( sm_pos ) != 0 ) {
                    continue;
                }
                const tripoint_abs_ms sm_abs = project_to<coords::ms>( sm_pos );
                const point smd( sm_abs.x() - center_abs.x(), sm_abs.y() - center_abs.y() );
                const float wz = ( sm_pos.z() - cz ) * LEVEL_HEIGHT;
                if( sm_pos.z() < far_z_min || sm_pos.z() > far_z_max || !in_far_band( sm_pos ) ||
                    ( require_visible &&
                      ( !bounds_in_frusta( frustum, caster_frustum, static_cast<float>( smd.x ),
                                           static_cast<float>( smd.y ),
                                           static_cast<float>( smd.x + SEEX ),
                                           static_cast<float>( smd.y + SEEY ), wz ) ||
                        !gray_los_visible( sm_abs + point_rel_ms( SEEX / 2, SEEY / 2 ) ) ) ) ) {
                    continue;
                }

                const submap *resident = MAPBUFFER.get_submap_if_loaded( sm_pos );
                if( resident ) {
                    capture_snapshot( sm_pos, *resident );
                    continue;
                }
                const tripoint_abs_omt om_addr = project_to<coords::omt>( sm_pos );
                if( !allow_heavy && far_sidecar_absent.count( om_addr.xy() ) != 0 ) {
                    // Known to have no sidecar: leave it until the view stands still.
                    pending.insert( next, sm_pos );
                    pending_set.insert( sm_pos );
                    continue;
                }
                if( load_far_sidecar( om_addr ) ) {
                    if( far_cache.count( sm_pos ) == 0 ) {
                        far_missing.insert( sm_pos );
                    }
                    continue;
                }
                if( !allow_heavy ) {
                    // The view centre is moving. Put the request back in its queue
                    // position; a standing view takes it without paying here.
                    far_sidecar_absent.insert( om_addr.xy() );
                    pending.insert( next, sm_pos );
                    pending_set.insert( sm_pos );
                    continue;
                }

                if( !heavy_allowed ) {
                    // Leave it for a standing view that is not already busy.
                    pending.insert( next, sm_pos );
                    pending_set.insert( sm_pos );
                    continue;
                }
                const Uint64 heavy_begin = profile_ticks( true );
                bool generated = false;
                bool took_heavy = false;
                const bool column_ready = read_far_submap( sm_pos ) ||
                                          ( sm_pos.z() == 0 &&
                                            overmap_buffer.ter_existing( om_addr )->has_uniform_terrain() );
                if( column_ready ) {
                    // Take the rest of the column now, so its sidecar is complete.
                    read_far_column( om_addr );
                    took_heavy = true;
                } else if( sm_pos.z() != 0 || here.inbounds( om_addr ) ) {
                    // Above the ground level, or within the loaded map's reach but
                    // not loaded: nothing to take.
                    far_missing.insert( sm_pos );
                } else {
                    // Generate the real OMT, snapshot every level, then persist and
                    // release the full entity-bearing submaps as one column.
                    smallmap tmp_map;
                    {
                        swap_map swap( *tmp_map.cast_to_map() );
                        tmp_map.main_cleanup_override( false );
                        tmp_map.generate( om_addr, calendar::turn, true );
                    }
                    const tripoint_abs_sm quad_base = project_to<coords::sm>( om_addr );
                    for( int z = -OVERMAP_DEPTH; z <= OVERMAP_HEIGHT; ++z ) {
                        for( int dx = 0; dx <= 1; ++dx ) {
                            for( int dy = 0; dy <= 1; ++dy ) {
                                const tripoint_abs_sm pos = quad_base + tripoint_rel_sm( dx, dy, z );
                                if( const submap *loaded = MAPBUFFER.get_submap_if_loaded( pos ) ) {
                                    capture_snapshot( pos, *loaded );
                                }
                            }
                        }
                    }
                    MAPBUFFER.save_and_evict_omt_column( om_addr, here );
                    sync_far_sidecar( om_addr );
                    generated = true;
                    took_heavy = true;
                }
                if( took_heavy ) {
                    const double heavy_ms = profile_ms( heavy_begin, profile_ticks( true ) );
                    activity.last_heavy_tick = SDL_GetTicks();
                    activity.last_heavy_ms = heavy_ms;
                    // One heavy item per frame: the duty gap is measured from here.
                    frame_heavy_done = true;
                }
                if( generated ) {
                    const double omt_ms = profile_ms( heavy_begin, profile_ticks( true ) );
                    ++g_profile.far_omt;
                    g_profile.far_omt_ms += omt_ms;
                    g_profile.far_omt_max_ms = std::max( g_profile.far_omt_max_ms, omt_ms );
                }
            }
        };
        drain_far_sources( far_pending, far_pending_set, /*require_visible=*/true,
                           /*allow_heavy=*/passive,
                           passive ? SIZE_MAX : FAR_SOURCE_SCAN_PER_FRAME );
        if( passive ) {
            // The far disc, nearest column first. Columns the live map holds are
            // kept in step with it; the others are restored from their sidecar or,
            // failing that, queued for the heavy path above.
            static const std::vector<point_rel_sm> far_disc_order = []() {
                constexpr int radius = ( FAR_SUBMAP_RADIUS + SEEX - 1 ) / SEEX;
                std::vector<point_rel_sm> order;
                for( int y = -radius; y <= radius; ++y ) {
                    for( int x = -radius; x <= radius; ++x ) {
                        // A submap whose centre is within the far radius can have
                        // its nearest corner inside it, whatever the view centre's
                        // offset inside its own submap.
                        if( x * x + y * y <= radius * radius ) {
                            order.emplace_back( x, y );
                        }
                    }
                }
                std::sort( order.begin(), order.end(),
                []( const point_rel_sm & a, const point_rel_sm & b ) {
                    return a.x() * a.x() + a.y() * a.y() < b.x() * b.x() + b.y() * b.y();
                } );
                return order;
            }
            ();
            static uint64_t far_verified_revision = ~0ULL;
            static time_point far_verified_turn;
            const bool verify_bubble = buffer_revision != far_verified_revision ||
                                       calendar::turn != far_verified_turn;
            far_pregen.clear();
            far_pregen_set.clear();
            int acted = 0;
            for( const point_rel_sm &offset : far_disc_order ) {
                if( acted >= FAR_SCAN_COLUMNS_PER_FRAME ) {
                    break;
                }
                const tripoint_abs_omt om_addr = project_to<coords::omt>( center_sm + offset );
                if( here.inbounds( om_addr ) ) {
                    if( !verify_bubble ) {
                        continue;
                    }
                    // Capturing from the live map marks the column dirty; its
                    // sidecar is brought up to date with the other dirty columns.
                    for( int z = -OVERMAP_DEPTH; z <= OVERMAP_HEIGHT; ++z ) {
                        for( int slot = 0; slot < 4; ++slot ) {
                            const tripoint_abs_sm pos = far_sidecar_submap( om_addr, z, slot );
                            if( !here.has_loaded_submap( pos ) ) {
                                continue;
                            }
                            if( const submap *live = MAPBUFFER.get_submap_if_loaded( pos ) ) {
                                capture_snapshot( pos, *live );
                            }
                        }
                    }
                    continue;
                }
                if( far_sidecar_hashes.count( om_addr.xy() ) != 0 ) {
                    continue;
                }
                if( load_far_sidecar( om_addr ) ) {
                    ++acted;
                    continue;
                }
                if( far_column_complete( om_addr ) ) {
                    sync_far_sidecar( om_addr );
                    ++acted;
                    continue;
                }
                // Queue the ground submap farthest from the view, the one the
                // source loop's range test keeps.
                tripoint_abs_sm ground = far_sidecar_submap( om_addr, 0, 0 );
                int ground_range2 = -1;
                for( int slot = 0; slot < 4; ++slot ) {
                    const tripoint_abs_sm candidate = far_sidecar_submap( om_addr, 0, slot );
                    const tripoint_abs_ms candidate_abs = project_to<coords::ms>( candidate );
                    const point d( candidate_abs.x() - center_abs.x(),
                                   candidate_abs.y() - center_abs.y() );
                    const int candidate_range2 = d.x * d.x + d.y * d.y;
                    if( candidate_range2 > ground_range2 ) {
                        ground_range2 = candidate_range2;
                        ground = candidate;
                    }
                }
                if( !in_far_band( ground ) ) {
                    // Still inside the near circle, or beyond the far radius: the
                    // live map or the far pass itself takes it when it matters.
                    continue;
                }
                if( far_pregen_set.insert( ground ).second ) {
                    far_pregen.push_back( ground );
                }
                ++acted;
            }
            far_verified_revision = buffer_revision;
            far_verified_turn = calendar::turn;
            drain_far_sources( far_pregen, far_pregen_set, /*require_visible=*/false,
                               /*allow_heavy=*/true, SIZE_MAX );
        }
        // Columns the live map changed this frame follow it on disk.
        for( const tripoint_abs_omt &om_addr : far_dirty_columns ) {
            sync_far_sidecar( om_addr );
        }
        far_missing_revision = MAPBUFFER.content_revision();
        g_profile.far_source_ms = profile_ms( source_begin, profile_ticks( true ) );
        g_profile.far_pending = far_pending.size() + far_pregen.size();
        g_profile.far_cache_size = far_cache.size();
        g_profile.far_instances = count - far_count_start;
        if( far_profile ) {
            g_profile.far_ms = profile_ms( far_begin, profile_ticks( true ) );
            g_profile.far_max_ms = g_profile.far_ms;
        }
    }

    // World-space north compass: a waist-height northern arc and a camera-facing
    // N at negative map y. Orbiting the camera never changes their orientation.
    g_shadow_only_gather = false;
    g_emit_logical_z = std::numeric_limits<float>::quiet_NaN();
    if( upos.z() == center.z() && g_ctx.compass_tex && count + 2 <= MAX_DRAW_INSTANCES ) {
        const float pcx = static_cast<float>( upos.x() - center.x() ) + 0.5f;
        const float pcy = static_cast<float>( upos.y() - center.y() ) + 0.5f;
        const float compass_z = ( upos.z() - cz ) * LEVEL_HEIGHT +
                                terrain_height_offset( here, upos ) + COMPASS_WAIST_Z;
        sprite_info arc;
        arc.atlas = g_ctx.compass_tex;
        arc.u1 = 1.0f;
        arc.v1 = 1.0f;
        std::vector<float> &av = bucket_for( MODE_FLATQUAD_DECAL, arc.atlas );
        push_instance( av, pcx - COMPASS_QUAD_SIZE * 0.5f, pcy - COMPASS_QUAD_SIZE * 0.5f,
                       compass_z, COMPASS_QUAD_SIZE, COMPASS_QUAD_SIZE, 1.0f, arc,
                       1.0f, 1.0f, 1.0f, false, 0, false, -1.0f, false, 1.0f, false, true );
        ++count;
        sprite_info north;
        if( glyph_sprite( U'N', north ) ) {
            const float height = 0.45f;
            const float width = height * std::clamp( north.aspect, 0.5f, 2.0f );
            const float radius = COMPASS_QUAD_SIZE * 0.5f * COMPASS_ARC_RADIUS_UV;
            std::vector<float> &nv = bucket_for( MODE_BILLBOARD, north.atlas );
            push_instance( nv, pcx, pcy - radius, compass_z, width, height, 1.0f, north,
                           1.0f, 1.0f, 1.0f, false, 0, false, -1.0f, false, 1.0f, false, true );
            ++count;
        }
    }

    // hover preselection box + game-driven cursors (targeting, construction...):
    // a thin slab carrying the tileset's highlight/cursor sprite
    auto push_cursor_slab = [&]( const tripoint_bub_ms & tp, const char *sprite,
    const std::optional<point> &subtile ) {
        if( count >= MAX_DRAW_INSTANCES || tp.z() != center.z() ) {
            return;
        }
        const tripoint_rel_ms rel = tp - center;
        g_emit_logical_z = ( tp.z() - cz ) * LEVEL_HEIGHT;
        const float cursor_z = g_emit_logical_z + terrain_height_offset( here, tp ) + 0.002f;
        sprite_info cspr;
        const bool ctex = lookup_sprite( tiles, sprite, TILE_CATEGORY::NONE, tp, cspr );
        std::vector<float> &v = bucket_for( MODE_BOX, ctex ? cspr.atlas : nullptr );
        const float ox = subtile ? static_cast<float>( rel.x() ) + subtile->x * 0.125f :
                         static_cast<float>( rel.x() );
        const float oy = subtile ? static_cast<float>( rel.y() ) + subtile->y * 0.125f :
                         static_cast<float>( rel.y() );
        const float sz = subtile ? 0.125f : 1.0f;
        push_instance( v, ox, oy, cursor_z, sz, sz, 0.05f, cspr, 1.0f, 1.0f, 1.0f );
        mark_cursor( v );
        if( terrain_height_enabled() && tp.z() == 0 ) {
            mark_terrain_height( v );
        }
        ++count;
    };
    // Match the native tiles vehicle indicator: the next facing, ten tiles
    // ahead, using the same game option, map-level anchor and cursor sprite.
    if( you.controlling_vehicle ) {
        const std::optional<tripoint_rel_ms> indicator_offset =
            g->get_veh_dir_indicator_location( true );
        if( indicator_offset ) {
            push_cursor_slab( tripoint_bub_ms( upos.xy(), center.z() ) + indicator_offset->xy(),
                              "cursor", std::nullopt );
        }
    }
    // forward movement marker: the tile the "up" key steps to, i.e. screen
    // forward. the tileset's line_target brackets (yellow in UC) mark it as a
    // destination, visibly distinct from the white mouse hover below; its
    // position next to the player shows whether the step is orthogonal or
    // diagonal. while controlling a vehicle the direction keys steer, so the
    // marker would lie.
    const auto has_game_cursor = [&]( const tripoint_bub_ms & tp ) {
        for( const auto &c : g_game_cursors ) {
            if( c.pos == tp ) {
                return true;
            }
        }
        return false;
    };
    std::optional<tripoint_bub_ms> move_marker;
    if( !get_avatar().controlling_vehicle && upos.z() == center.z() ) {
        const point_rel_ms w = compass8[camera_forward_octant()];
        const tripoint_bub_ms tp = upos + tripoint( w.x(), w.y(), 0 );
        if( here.inbounds( tp ) && !has_game_cursor( tp ) ) {
            push_cursor_slab( tp, "line_target", std::nullopt );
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
                push_cursor_slab( hov->first, "highlight", hov_sub );
            }
        }
    }
    for( const game_cursor_entry &gc : g_game_cursors ) {
        const char *sprite = gc.highlight ? "highlight" : "cursor";
        if( gc.subtile ) {
            push_cursor_slab( gc.pos, sprite, std::nullopt );
        }
        push_cursor_slab( gc.pos, sprite, gc.subtile );
    }
    return count;
}

} // namespace

void note_mouse_look( const float dx, const float dy )
{
    // drag right orbits so the scene follows the cursor; the sign matches the
    // now-unmirrored camera basis (east is screen-right when facing north)
    g_yaw -= dx * 0.0032f;
    // looking down only, but nearly horizontal at the top end (~-4.6°..-80°)
    // so the sky pass is visible
    g_pitch = std::clamp( g_pitch - dy * 0.0032f, -1.40f, -0.08f );
}

void note_mouse_wheel( const float ticks )
{
    g_cam_dist = std::clamp( g_cam_dist - ticks * 1.5f, 6.0f, 30.0f );
}

void toggle_same_level_only()
{
    g_same_level_only = !g_same_level_only;
}

void toggle_cursor_dither()
{
    g_cursor_dither_enabled = !g_cursor_dither_enabled;
}

void note_mouse_position( const point &logical_pixel )
{
    g_last_mouse = logical_pixel;
}

bool mouse_captured()
{
    return g_mouse_captured;
}

std::optional<tripoint_bub_ms> screen_to_tile( const point &logical_pixel )
{
    g_last_mouse = logical_pixel;
    return tile_at_pixel( logical_pixel );
}

std::optional<std::pair<tripoint_bub_ms, point>> screen_to_subtile( const point &logical_pixel )
{
    g_last_mouse = logical_pixel;
    return subtile_at_pixel( logical_pixel );
}

void push_cursor( const tripoint_bub_ms &p, const bool highlight,
                  const std::optional<point> subtile )
{
    // consumed per frame by gather; the cap prevents unbounded growth while
    // the 3D view is not being drawn
    if( !g_available || !get_option<bool>( "RENDER3D_EXPERIMENTAL" ) ||
        g_game_cursors.size() >= 64 ) {
        return;
    }
    g_game_cursors.push_back( game_cursor_entry{ p, highlight, subtile } );
}

namespace
{
// rotate a single compass step by `steps` octants (clockwise on the compass)
bool camera_rotate_step( int &dx, int &dy, const int steps )
{
    if( !g_available || !get_option<bool>( "RENDER3D_EXPERIMENTAL" ) ) {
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
} // namespace

bool camera_screen_to_map_delta( int &dx, int &dy )
{
    // screen frame -> map: the screen up direction is the camera forward
    // (octant k), screen right sits two octants clockwise of it (up x forward;
    // facing east, screen right is south), so the movement key's octant a maps
    // to k + a.
    return camera_rotate_step( dx, dy, camera_forward_octant() );
}

bool camera_map_to_screen_delta( int &dx, int &dy )
{
    // inverse of the above: map octant m -> key octant m - k
    return camera_rotate_step( dx, dy, -camera_forward_octant() );
}

void sync_mouse_capture( SDL_Renderer *renderer, const bool want )
{
    if( !renderer ) {
        return;
    }
    if( want == g_mouse_captured ) {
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

void on_renderer_created( SDL_Renderer *renderer )
{
    g_ctx.teardown();
    clear_sprite_lookup_cache();
    clear_orientation_cache();
    g_probed_renderer = renderer;
    if( renderer ) {
        probe( renderer );
    }
}

void on_renderer_destroyed()
{
    g_ctx.teardown();
    clear_sprite_lookup_cache();
    clear_orientation_cache();
    g_probed_renderer = nullptr;
    g_available = false;
    g_mouse_captured = false;
}

bool available()
{
    return g_available;
}

bool ensure_available( SDL_Renderer *renderer )
{
    if( renderer && renderer != g_probed_renderer ) {
        on_renderer_created( renderer );
    }
    return g_available;
}

// The fragment samplers that stay the same for every draw of one pass. Slot 0
// is the per-segment atlas and is left for the caller to bind.
static std::array<SDL_GPUTextureSamplerBinding, 8> frame_shared_samplers(
    const frame_slot &slot, const bool shadows_ready, const bool scene_light_ready,
    const bool weather_mask_ready, const bool ao_ready, const bool cloud_bake_ready )
{
    std::array<SDL_GPUTextureSamplerBinding, 8> samplers{};
    samplers[1].texture = shadows_ready ? slot.shadow_tex : g_ctx.fallback_tex;
    samplers[1].sampler = shadows_ready ? g_ctx.shadow_sampler : g_ctx.sampler;
    samplers[2].texture = scene_light_ready ? slot.light_tex : g_ctx.fallback_tex;
    samplers[2].sampler = g_ctx.sampler;
    samplers[3].texture = ao_ready ? slot.ao_tex : g_ctx.fallback_tex;
    samplers[3].sampler = ao_ready ? g_ctx.linear_sampler : g_ctx.sampler;
    samplers[4].texture = weather_mask_ready ? slot.weather_mask_tex : g_ctx.fallback_tex;
    samplers[4].sampler = g_ctx.sampler;
    samplers[5].texture = slot.terrain_grid_material_tex ? slot.terrain_grid_material_tex :
                          g_ctx.fallback_tex;
    samplers[5].sampler = g_ctx.sampler;
    samplers[6].texture = g_cliff_sprite.atlas ? gpu_texture_of( g_cliff_sprite.atlas ) :
                          g_ctx.fallback_tex;
    samplers[6].sampler = g_ctx.sampler;
    samplers[7].texture = cloud_bake_ready ? slot.cloud_tex : g_ctx.fallback_tex;
    samplers[7].sampler = g_ctx.linear_sampler;
    return samplers;
}

// NOLINTNEXTLINE(readability-function-size)
void draw_terrain_window( SDL_Renderer *renderer, const SDL_FRect &dest,
                          const tripoint_bub_ms &center, cata_tiles *tiles )
{
    static int call_count = 0;
    if( call_count < 3 ) {
        ++call_count;
        write_status( "draw_terrain_window called #" + std::to_string( call_count ) +
                      " available=" + ( g_available ? std::string( "yes" ) : std::string( "no" ) ) +
                      " renderer_match=" + ( renderer == g_probed_renderer ? std::string( "yes" ) :
                                             std::string( "no" ) ) );
    }
    if( !renderer ) {
        return;
    }
    if( renderer != g_probed_renderer ) {
        on_renderer_created( renderer );
    }
    if( !g_available ) {
        return;
    }
    const int w = std::max( 64, static_cast<int>( dest.w ) );
    const int h = std::max( 64, static_cast<int>( dest.h ) );
    if( !ensure_targets( renderer, w, h ) ) {
        g_available = false;
        return;
    }
    const bool profile = profiling_enabled();
    g_profile = frame_profile{};
    const Uint64 total_begin = profile_ticks( profile );
    const Uint64 memory_begin = profile_ticks( profile );

    // CCB writes map memory in map::update_map_memory during simulation. The
    // 3D renderer only prepares the all-z read window and invalidates its own
    // orientation cache when the current view inputs change.
    map &here = get_map();
    if( tiles ) {
        avatar &you = get_avatar();
        const tripoint_bub_ms upos = you.pos_bub();
        // Center each read window on the loaded Z origin to cover every rendered level.
        if( distant_terrain_enabled() ) {
            const tripoint_abs_ms center_abs = here.get_abs( center );
            const tripoint_abs_ms player_abs = here.get_abs( upos );
            const point min_xy( std::min( center_abs.x(), player_abs.x() ) - FAR_MEMORY_RADIUS,
                                std::min( center_abs.y(), player_abs.y() ) - FAR_MEMORY_RADIUS );
            const point max_xy( std::max( center_abs.x(), player_abs.x() ) + FAR_MEMORY_RADIUS,
                                std::max( center_abs.y(), player_abs.y() ) + FAR_MEMORY_RADIUS );
            you.prepare_map_memory_region( tripoint_abs_ms( min_xy.x, min_xy.y, here.z_origin() ),
                                           tripoint_abs_ms( max_xy.x, max_xy.y, here.z_origin() ) );
        } else {
            you.prepare_map_memory_region(
                here.get_abs( tripoint_bub_ms( 0, 0, here.z_origin() ) ),
                here.get_abs( tripoint_bub_ms( MAPSIZE_X - 1, MAPSIZE_Y - 1, here.z_origin() ) ) );
        }
        const level_cache &mem_level = here.get_cache_ref( upos.z() );
        static tripoint_bub_ms last_sweep_pos = tripoint_bub_ms( -1, -1, -1 );
        static time_point last_sweep_turn = calendar::turn_zero;
        static uint64_t last_draw_cache_revision = 0;
        static uint64_t last_visibility_generation = 0;
        const uint64_t draw_cache_revision = here.draw_cache_revision();
        if( mem_level.map_memory_sweep_pending || upos != last_sweep_pos ||
            calendar::turn != last_sweep_turn ||
            draw_cache_revision == std::numeric_limits<uint64_t>::max() ||
            draw_cache_revision != last_draw_cache_revision ||
            mem_level.visibility_generation != last_visibility_generation ) {
            clear_orientation_cache();
            ++g_far_memory_epoch;
            last_sweep_pos = upos;
            last_sweep_turn = calendar::turn;
            last_draw_cache_revision = draw_cache_revision;
            last_visibility_generation = mem_level.visibility_generation;
        }
    }

    {
        const tripoint_abs_ms pointer_center = here.get_abs( center );
        const level_cache &pointer_level = here.get_cache_ref( center.z() );
        pointer_redraw_state &state = g_pointer_redraw;
        const bool same_scene = state.valid && state.center == pointer_center.xy() &&
                                state.center_z == center.z() && state.width == w && state.height == h &&
                                state.yaw == g_yaw && state.pitch == g_pitch &&
                                state.dist == g_cam_dist && state.turn == calendar::turn &&
                                state.map_revision == here.draw_cache_revision() &&
                                state.visibility == pointer_level.visibility_generation &&
                                state.height_serial == g_terrain_height.serial &&
                                state.memory_epoch == g_far_memory_epoch &&
                                state.captured == g_mouse_captured &&
                                state.same_level_only == g_same_level_only;
        const Uint64 pointer_now = SDL_GetTicks();
        if( same_scene && state.mouse != g_last_mouse && g_ctx.latest_ready >= 0 &&
            pointer_now - state.tick < POINTER_REDRAW_INTERVAL_MS ) {
            // Only the pointer moved, and the last real frame is recent: show
            // that frame again. It is not profiled, so the averages keep
            // describing real frames.
            g_game_cursors.clear();
            poll_frame_slots();
            composite_latest_frame( renderer, dest );
            return;
        }
        state.valid = true;
        state.center = pointer_center.xy();
        state.center_z = center.z();
        state.width = w;
        state.height = h;
        state.yaw = g_yaw;
        state.pitch = g_pitch;
        state.dist = g_cam_dist;
        state.turn = calendar::turn;
        state.map_revision = here.draw_cache_revision();
        state.visibility = pointer_level.visibility_generation;
        state.height_serial = g_terrain_height.serial;
        state.memory_epoch = g_far_memory_epoch;
        state.captured = g_mouse_captured;
        state.same_level_only = g_same_level_only;
        state.mouse = g_last_mouse;
    }

    if( profile ) {
        g_profile.memory_ms = profile_ms( memory_begin, profile_ticks( true ) );
    }
    prepare_terrain_height( here, center );

    // The camera is needed by the gather as well as the draw. Building it here
    // lets invisible/offscreen tiles avoid map and sprite work entirely.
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
    constexpr float camera_near = 0.5f;
    const float height_relief = terrain_height_enabled() ?
                                std::max( std::abs( g_terrain_height.min_z ), std::abs( g_terrain_height.max_z ) ) : 0.0f;
    const float camera_far = std::max( 300.0f,
                                       static_cast<float>( FAR_SUBMAP_RADIUS + 64 ) + 2.0f * height_relief );
    const mat4 proj = mat4_perspective( 40.0f * 3.14159265f / 180.0f,
                                        static_cast<float>( w ) / static_cast<float>( h ),
                                        camera_near, camera_far );
    const mat4 mvp = mat4_mul( proj, view );
    const view_frustum frustum = make_view_frustum( mvp );

    // daylight + sun position from the game calendar. azimuth is measured FROM
    // the south, positive toward the west (calendar.cpp); scene coords are
    // x = east, y = south, z = up
    const level_cache &cache = here.get_cache_ref( center.z() );
    const float daylight = std::clamp( cache.natural_light_level_cache / LIGHT_AMBIENT_LIT,
                                       0.0f, 1.0f );
    const auto sun_aa = sun_azimuth_altitude( calendar::turn );
    const float sun_az = static_cast<float>( units::to_degrees( sun_aa.first ) ) *
                         3.14159265f / 180.0f;
    const float sun_alt = static_cast<float>( units::to_degrees( sun_aa.second ) ) *
                          3.14159265f / 180.0f;
    const bool sun_up = sun_alt > 0.0f && daylight > 0.05f;
    // One art-directed key rig feeds terrain, sky and water.  Preserve the
    // calendar's azimuth and day/night phase, but avoid flat noon top-light and
    // below-horizon normals at night.  This changes display only.
    const float visual_sun_alt = sun_up ? std::clamp( sun_alt, 0.38f, 0.82f ) : 0.48f;
    const float visual_sun_az = sun_up ? sun_az : sun_az + 3.14159265f;
    const vec3 sun_dir{ -std::sin( visual_sun_az ) *std::cos( visual_sun_alt ),
                        std::cos( visual_sun_az ) *std::cos( visual_sun_alt ),
                        std::sin( visual_sun_alt ) };
    const float shadow_extent = std::clamp( g_cam_dist * 2.2f, 32.0f, 72.0f );
    const float light_distance = 80.0f + 2.0f * height_relief;
    const float shadow_depth = 180.0f + 4.0f * height_relief;
    const vec3 light_eye{ target.x + sun_dir.x * light_distance,
                          target.y + sun_dir.y * light_distance,
                          target.z + sun_dir.z * light_distance };
    const vec3 light_up = std::abs( sun_dir.z ) > 0.95f ? vec3{ 0.0f, 1.0f, 0.0f } :
                          vec3{ 0.0f, 0.0f, 1.0f };
    const mat4 light_view = mat4_lookat( light_eye, target, light_up );
    const std::array<float, 4> light_center = mat4_transform( light_view, target );
    const float shadow_texel = 2.0f * shadow_extent / SHADOW_MAP_SIZE;
    const float light_cx = std::round( light_center[0] / shadow_texel ) * shadow_texel;
    const float light_cy = std::round( light_center[1] / shadow_texel ) * shadow_texel;
    const mat4 light_proj = mat4_ortho( light_cx - shadow_extent, light_cx + shadow_extent,
                                        light_cy - shadow_extent, light_cy + shadow_extent, 0.5f, shadow_depth );
    const mat4 light_vp = mat4_mul( light_proj, light_view );
    const view_frustum shadow_frustum = make_view_frustum( light_vp );
    const view_frustum *caster_frustum = visual_effect_enabled( "RENDER3D_SHADOWS" ) && sun_up &&
                                         g_ctx.shadow_pipeline && g_ctx.shadow_sampler
                                         ? &shadow_frustum : nullptr;

    // cache the camera for screen_to_tile + the hover preselection box
    {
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

    // top-down: anchor the scene to the view center (ter_view_p follows the
    // player; look-around mode pans it for free)
    g_recording_slot = nullptr;
    poll_frame_slots();
    const int slot_index = begin_frame_slot();
    if( slot_index < 0 ) {
        // Both slots are still needed. Do not gather or queue unbounded work;
        // show the newest completed image and try again next frame.
        ++g_profile.skipped_submissions;
        g_game_cursors.clear();
        if( g_ctx.latest_ready < 0 || !g_mouse_captured ) {
            // On a final/non-captured presentation, wait for the NEWEST
            // in-flight submission, not merely the first slot in the array.
            int wait_index = -1;
            for( int i = 0; i < static_cast<int>( g_ctx.slots.size() ); ++i ) {
                if( g_ctx.slots[i].state == frame_slot_state::in_flight &&
                    ( wait_index < 0 || g_ctx.slots[i].serial > g_ctx.slots[wait_index].serial ) ) {
                    wait_index = i;
                }
            }
            if( wait_index >= 0 ) {
                const Uint64 wait_begin = profile_ticks( profile );
                wait_for_frame_slot( wait_index );
                if( profile ) {
                    g_profile.wait_ms += profile_ms( wait_begin, profile_ticks( true ) );
                }
            }
        }
        const Uint64 composite_begin = profile_ticks( profile );
        composite_latest_frame( renderer, dest );
        if( profile ) {
            const Uint64 frame_end = profile_ticks( true );
            g_profile.composite_ms = profile_ms( composite_begin, frame_end );
            g_profile.total_ms = profile_ms( total_begin, frame_end );
            g_profile.total_max_ms = g_profile.total_ms;
        }
        publish_profile( g_profile );
        return;
    }
    frame_slot &slot = g_ctx.slots[slot_index];
    slot.texture_owners.clear();
    if( tiles && tiles->get_tileset_3d() ) {
        tiles->get_tileset_3d()->trim_tinted_tiles();
    }
    g_recording_slot = &slot;
    g_pointer_redraw.tick = SDL_GetTicks();

    // Main-thread frame workspace: clear logical contents but retain capacity.
    static std::vector<instance_bucket> buckets;
    static std::vector<decal_instance> decals;
    static std::vector<decal_instance> panels;
    size_t bucket_count = 0;
    const Uint64 gather_begin = profile_ticks( profile );
    const int count = gather_instances( tiles, center, buckets, bucket_count, decals, panels,
                                        frustum, caster_frustum );
    if( profile ) {
        g_profile.gather_ms = profile_ms( gather_begin, profile_ticks( true ) );
    }
    g_game_cursors.clear();
    static bool gather_logged = false;
    if( !gather_logged ) {
        gather_logged = true;
        write_status( "first gather: instances=" + std::to_string( count ) +
                      " buckets=" + std::to_string( bucket_count ) );
    }
    g_profile.instances = count;

    // flatten the buckets into one contiguous instance upload; record segments
    const Uint64 assembly_begin = profile_ticks( profile );
    struct draw_segment {
        int mode;
        SDL_Texture *atlas;
        int first_instance;
        int num_instances;
        bool translucent = false;
    };
    static std::vector<draw_segment> segments;
    static std::vector<decal_instance> translucent;
    static std::vector<float> inst;
    segments.clear();
    translucent.clear();
    inst.clear();
    inst.reserve( count * INSTANCE_STRIDE / sizeof( float ) );
    for( size_t bucket_index = 0; bucket_index < bucket_count; ++bucket_index ) {
        const instance_bucket &b = buckets[bucket_index];
        if( b.data.empty() ) {
            continue;
        }
        const int first = static_cast<int>( inst.size() / ( INSTANCE_STRIDE / sizeof( float ) ) );
        constexpr size_t stride = INSTANCE_STRIDE / sizeof( float );
        for( size_t offset = 0; offset < b.data.size(); offset += stride ) {
            const float *const entry = b.data.data() + offset;
            if( ( static_cast<int>( entry[14] ) & INST_FLAG_TRANSLUCENT ) != 0 ) {
                decal_instance sprite;
                sprite.mode = b.mode;
                sprite.atlas = b.atlas;
                std::copy_n( entry, stride, sprite.f );
                sprite.sort_key = ( entry[0] - eye.x ) * g_basis_f.x +
                                  ( entry[1] - eye.y ) * g_basis_f.y;
                translucent.push_back( sprite );
            } else {
                inst.insert( inst.end(), entry, entry + stride );
            }
        }
        const int size = static_cast<int>( inst.size() / stride ) - first;
        if( size > 0 ) {
            segments.push_back( draw_segment{ b.mode, b.atlas, first, size } );
        }
    }
    // decals draw after every bucket segment, as one segment per run of
    // consecutive same-(mode, atlas) instances — the stream's push order is the
    // gather's row order, so cross-atlas overlaps resolve in exactly 2D's
    // painter order (rows north->south, west->east)
    // Sub-tile vehicle skins join the stream in 2D's deferred-pass order
    // (cata_tiles::draw): non-roof parts, then roof parts; z_order groups drawn
    // as a background pass then a foreground pass, sort_y inside a group. They
    // append after the row-ordered decals so co-tile parts overdraw the ground,
    // exactly like 2D's post-row flush. 2D interleaves critters between the
    // non-roof and roof layers; creatures are separate batches here, so that
    // one interleaving is not reproduced.
    std::stable_sort( g_subtile_skins.begin(), g_subtile_skins.end(),
    []( const subtile_skin_instance & a, const subtile_skin_instance & b ) {
        if( a.roof != b.roof ) {
            return !a.roof;
        }
        if( a.z_order != b.z_order ) {
            return a.z_order < b.z_order;
        }
        if( a.background != b.background ) {
            return a.background;
        }
        return a.sort_y < b.sort_y;
    } );
    decals.reserve( decals.size() + g_subtile_skins.size() );
    for( const subtile_skin_instance &skin : g_subtile_skins ) {
        decals.push_back( skin.decal );
    }
    constexpr size_t stride_floats = INSTANCE_STRIDE / sizeof( float );
    for( size_t i = 0; i < decals.size(); ) {
        size_t j = i + 1;
        while( j < decals.size() && decals[j].atlas == decals[i].atlas &&
               decals[j].mode == decals[i].mode ) {
            ++j;
        }
        segments.push_back( draw_segment{ decals[i].mode, decals[i].atlas,
                                          static_cast<int>( inst.size() / stride_floats ),
                                          static_cast<int>( j - i ) } );
        for( size_t k = i; k < j; ++k ) {
            inst.insert( inst.end(), decals[k].f, decals[k].f + stride_floats );
        }
        i = j;
    }
    // vehicle side panels come after the skins, sorted far->near along the
    // camera's ground forward (the stream's painter order is camera-relative
    // here, not row order): the nearer flank's panel always overdraws the
    // farther one's, whose mirrored backface then reads as the interior view
    std::stable_sort( panels.begin(), panels.end(),
    []( const decal_instance & a, const decal_instance & b ) {
        return a.sort_key > b.sort_key;
    } );
    for( size_t i = 0; i < panels.size(); ) {
        size_t j = i + 1;
        while( j < panels.size() && panels[j].atlas == panels[i].atlas &&
               panels[j].mode == panels[i].mode ) {
            ++j;
        }
        segments.push_back( draw_segment{ panels[i].mode, panels[i].atlas,
                                          static_cast<int>( inst.size() / stride_floats ),
                                          static_cast<int>( j - i ) } );
        for( size_t k = i; k < j; ++k ) {
            inst.insert( inst.end(), panels[k].f, panels[k].f + stride_floats );
        }
        i = j;
    }

    struct terrain_grid_segment {
        SDL_Texture *atlas;
        Uint32 first_index;
        Uint32 num_indices;
    };
    static std::vector<terrain_grid_segment> grid_segments;
    static std::vector<Uint32> grid_indices;
    grid_segments.clear();
    grid_indices.clear();
    build_terrain_cliffs();
    for( size_t i = 0; i < g_terrain_grid.bucket_count; ++i ) {
        const terrain_grid_bucket &bucket = g_terrain_grid.buckets[i];
        if( bucket.indices.empty() ) {
            continue;
        }
        grid_segments.push_back( { bucket.atlas, static_cast<Uint32>( grid_indices.size() ),
                                   static_cast<Uint32>( bucket.indices.size() ) } );
        grid_indices.insert( grid_indices.end(), bucket.indices.begin(), bucket.indices.end() );
    }
    if( !g_terrain_grid.cliff_indices.empty() ) {
        grid_segments.push_back( { g_cliff_sprite.atlas, static_cast<Uint32>( grid_indices.size() ),
                                   static_cast<Uint32>( g_terrain_grid.cliff_indices.size() ) } );
        grid_indices.insert( grid_indices.end(), g_terrain_grid.cliff_indices.begin(),
                             g_terrain_grid.cliff_indices.end() );
    }
    g_profile.grid_indices = grid_indices.size();

    // translucent sprites draw last, sorted far->near along the camera's ground
    // forward so nearer sprites blend over farther ones
    std::stable_sort( translucent.begin(), translucent.end(),
    []( const decal_instance & a, const decal_instance & b ) {
        return a.sort_key > b.sort_key;
    } );
    for( size_t i = 0; i < translucent.size(); ) {
        size_t j = i + 1;
        while( j < translucent.size() && translucent[j].atlas == translucent[i].atlas &&
               translucent[j].mode == translucent[i].mode ) {
            ++j;
        }
        segments.push_back( draw_segment{ translucent[i].mode, translucent[i].atlas,
                                          static_cast<int>( inst.size() / stride_floats ),
                                          static_cast<int>( j - i ), true } );
        for( size_t k = i; k < j; ++k ) {
            inst.insert( inst.end(), translucent[k].f, translucent[k].f + stride_floats );
        }
        i = j;
    }

    if( profile ) {
        g_profile.assembly_ms = profile_ms( assembly_begin, profile_ticks( true ) );
    }
    g_profile.segments = segments.size();
    g_profile.upload_bytes = inst.size() * sizeof( float );

    const weather_manager &weather = get_weather_const();
    const float solar_occlusion = std::clamp( 1.0f - weather.weather_id->sun_multiplier,
                                  0.0f, 1.0f );
    const float ambient_occlusion = std::clamp( 1.0f - weather.weather_id->light_multiplier,
                                    0.0f, 1.0f );
    const float precipitation = std::clamp(
                                    static_cast<float>( static_cast<int>( weather.weather_id->precip ) ) / 3.0f,
                                    0.0f, 1.0f );
    float precipitation_cover = 0.0f;
    switch( weather.weather_id->precip ) {
        case precip_class::very_light:
            precipitation_cover = 0.45f;
            break;
        case precip_class::light:
            precipitation_cover = 0.68f;
            break;
        case precip_class::heavy:
            precipitation_cover = 0.88f;
            break;
        default:
            break;
    }
    const float target_cover = std::clamp(
                                   std::max( { solar_occlusion, ambient_occlusion * 0.85f, precipitation_cover } ),
                                   0.0f, 1.0f );
    const float target_storm = std::clamp( ( target_cover - 0.5f ) * 0.9f +
                                           precipitation * 0.45f, 0.0f, 1.0f );
    const bool precipitation_animation = center.z() >= 0 && get_option<bool>( "ANIMATIONS" ) &&
                                         get_option<bool>( "ANIMATION_RAIN" );
    const float animated_precipitation = precipitation_animation ? precipitation : 0.0f;
    const float target_rain = weather.weather_id->rains ? animated_precipitation : 0.0f;
    const float target_snow = weather.weather_id->rains ? 0.0f : animated_precipitation;
    const float sight_penalty = weather.weather_id->sight_penalty;
    const float visibility_loss = sight_penalty > 1.0f
                                  ? std::clamp( 1.0f - 1.0f / sight_penalty, 0.0f, 1.0f )
                                  : 0.0f;
    const float target_fog = center.z() < 0 ? 0.0f
                             : std::clamp( 0.20f + 0.12f * target_cover + 0.10f * precipitation +
                                           0.62f * visibility_loss, 0.0f, 0.88f );
    struct weather_visual_state {
        float cover = 0.0f;
        float storm = 0.0f;
        float rain = 0.0f;
        float snow = 0.0f;
        float fog = 0.0f;
        Uint64 last_ticks = 0;
        bool initialized = false;
    };
    static weather_visual_state weather_state;
    const Uint64 now_ticks = SDL_GetTicks();
    const float now_seconds = static_cast<float>( now_ticks / 1000.0 );
    if( !weather_state.initialized ) {
        weather_state.cover = target_cover;
        weather_state.storm = target_storm;
        weather_state.rain = target_rain;
        weather_state.snow = target_snow;
        weather_state.fog = target_fog;
        weather_state.initialized = true;
    } else {
        const float dt = std::clamp( static_cast<float>( now_ticks - weather_state.last_ticks ) / 1000.0f,
                                     0.0f, 0.25f );
        const float blend = 1.0f - std::exp( -dt * 2.4f );
        weather_state.cover += ( target_cover - weather_state.cover ) * blend;
        weather_state.storm += ( target_storm - weather_state.storm ) * blend;
        weather_state.rain += ( target_rain - weather_state.rain ) * blend;
        weather_state.snow += ( target_snow - weather_state.snow ) * blend;
        weather_state.fog += ( target_fog - weather_state.fog ) * blend;
    }
    weather_state.last_ticks = now_ticks;
    const float cloudiness = visual_effect_enabled( "RENDER3D_CLOUDS" ) ? weather_state.cover : 0.0f;
    const float storminess = visual_effect_enabled( "RENDER3D_CLOUDS" ) ? weather_state.storm : 0.0f;
    const float fog_strength = visual_effect_enabled( "RENDER3D_FOG" ) ? weather_state.fog : 0.0f;
    // cloud drift in noise space, following the wind
    const rl_vec2d wind_dir = convert_wind_to_coord( weather.winddirection );
    const float drift_scale = weather.windspeed * 0.01f * now_seconds;
    constexpr float cloud_height = 160.0f;
    constexpr float cloud_scale = 0.035f;
    const float fog_severity = std::clamp( ( fog_strength - 0.20f ) / 0.68f, 0.0f, 1.0f );
    const float fog_start = 70.0f + ( 18.0f - 70.0f ) * fog_severity;
    const float fog_end = std::max( fog_start + 10.0f,
                                    ( camera_far * 0.9f ) * ( 1.0f - fog_severity ) + 55.0f * fog_severity );

    // vertex-shader uniforms: mvp + billboard basis + geometry mode + sun
    struct vert_uniforms {
        mat4 mvp;
        std::array<float, 4> cam_right;
        std::array<float, 4> cam_up;
        std::array<float, 4> params; // x = draw_mode
        std::array<float, 4> sun_dir; // xyz = toward sun, w = sun is up
        std::array<float, 4> water_vertex; // xy = map origin, z = seconds, w = height amplitude
        std::array<float, 4> water_flow; // xy = world wind direction, z = normalized speed
        std::array<float, 4> height_mapping; // xy = scene origin, z = reserved, w = enabled
    };
    static_assert( sizeof( vert_uniforms ) == 11 * 16, "terrain3d vertex UBO must match std140" );
    vert_uniforms uniforms{};
    uniforms.mvp = mvp;
    // physical camera right on the ground plane: cross( up, forward ) with
    // up = +z (the map frame is left-handed, see mat4_lookat)
    uniforms.cam_right = { -std::sin( g_yaw ), std::cos( g_yaw ), 0.0f, 0.0f };
    uniforms.cam_up = { 0.0f, 0.0f, 1.0f, 0.0f };
    uniforms.sun_dir = { sun_dir.x, sun_dir.y, sun_dir.z, sun_up ? 1.0f : 0.0f };
    uniforms.water_vertex = { static_cast<float>( center.x() ), static_cast<float>( center.y() ),
                              now_seconds, 0.0f
                            };
    uniforms.water_flow = { wind_dir.x, wind_dir.y,
                            std::clamp( weather.windspeed / 20.0f, 0.0f, 1.0f ), 0.0f
                          };
    uniforms.height_mapping = { static_cast<float>( TERRAIN_HEIGHT_ORIGIN ),
                                static_cast<float>( TERRAIN_HEIGHT_ORIGIN ), -center.z() *LEVEL_HEIGHT,
                                terrain_height_enabled() ? 1.0f : 0.0f
                              };
    vert_uniforms shadow_uniforms = uniforms;
    shadow_uniforms.mvp = light_vp;

    // sky pass uniforms: the camera basis reconstructs a world-space view ray
    // per pixel; the fragment shader paints gradient + sun + clouds
    struct sky_uniforms {
        std::array<float, 4> cam_right;
        std::array<float, 4> cam_up;
        std::array<float, 4> cam_forward;
        std::array<float, 4> sun_dir; // xyz = toward sun, w = daylight
        std::array<float, 4> params;  // x = tan(fov/2), y = aspect, z = cloudiness,
        // w = 1 in a night vision frame
        std::array<float, 4> wind;    // xy = cloud drift offset, z = storminess, w = fog strength
        std::array<float, 4> eye_pos;
        std::array<float, 4> cloud_mapping; // xy = map origin, z = height, w = XY scale
    };
    static_assert( sizeof( sky_uniforms ) == 8 * 16, "sky fragment UBO must match std140" );
    const bool nv_tint = nv_tint_active();
    sky_uniforms sky_ub{};
    sky_ub.cam_right = { g_basis_r.x, g_basis_r.y, g_basis_r.z, 0.0f };
    sky_ub.cam_up = { g_basis_u.x, g_basis_u.y, g_basis_u.z, 0.0f };
    sky_ub.cam_forward = { g_basis_f.x, g_basis_f.y, g_basis_f.z, 0.0f };
    sky_ub.sun_dir = { sun_dir.x, sun_dir.y, sun_dir.z, daylight };
    sky_ub.params = { std::tan( g_fov_y * 0.5f ), g_aspect, cloudiness,
                      nv_tint ? 1.0f : 0.0f
                    };
    sky_ub.wind = { wind_dir.x * drift_scale, wind_dir.y * drift_scale, storminess, fog_strength };
    sky_ub.eye_pos = { eye.x, eye.y, eye.z, 0.0f };
    sky_ub.cloud_mapping = { static_cast<float>( center.x() ), static_cast<float>( center.y() ),
                             cloud_height, cloud_scale
                           };

    struct water_uniforms {
        mat4 view_proj;
        std::array<float, 4> eye_pos;
        std::array<float, 4> cam_right;
        std::array<float, 4> cam_up;
        std::array<float, 4> cam_forward;
        std::array<float, 4> sun_dir;
        std::array<float, 4> ray_params;
        std::array<float, 4> wind;
        std::array<float, 4> cloud_mapping;
        std::array<float, 4> water_params;
        std::array<float, 4> weather_params;
        std::array<float, 4> flow;
        std::array<float, 4> sunlight_color;
        std::array<float, 4> height_mapping;
    };
    static_assert( sizeof( water_uniforms ) == 17 * 16, "water fragment UBO must match std140" );
    water_uniforms water_ub{};
    water_ub.view_proj = mvp;
    water_ub.eye_pos = sky_ub.eye_pos;
    water_ub.cam_right = sky_ub.cam_right;
    water_ub.cam_up = sky_ub.cam_up;
    water_ub.cam_forward = sky_ub.cam_forward;
    water_ub.sun_dir = sky_ub.sun_dir;
    water_ub.sun_dir[3] = center.z() < 0 ? -1.0f : daylight;
    water_ub.ray_params = { std::tan( g_fov_y * 0.5f ), g_aspect, camera_near, camera_far };
    water_ub.wind = { sky_ub.wind[0], sky_ub.wind[1], cloudiness, storminess };
    water_ub.cloud_mapping = sky_ub.cloud_mapping;
    water_ub.water_params = {
        now_seconds,
        std::clamp( 0.16f + weather.windspeed * 0.006f, 0.16f, 0.32f ),
        36.0f, 0.12f
    };
    water_ub.weather_params = { fog_strength, weather_state.rain, 0.0f, 0.0f };
    water_ub.flow = uniforms.water_flow;
    water_ub.height_mapping = uniforms.height_mapping;

    // fragment-shader uniforms: the camera->player occlusion mask. walls and
    // roofs on the eye-to-player segment fade out with a soft dithered edge so
    // they never block the player; only box instances (terrain geometry) mask
    struct frag_uniforms {
        std::array<float, 4> eye_pos;
        std::array<float, 4> player_pos;
        std::array<float, 4> cam_right;
        std::array<float, 4> cam_up;
        std::array<float, 4> mask_params; // r_x, r_y, ground_z, enabled
        // memory-map look (2D's MEMORY_MAP_MODE): x = named preset 0..3,
        // y = 1 for the custom mixer; dark rgb + gamma, light rgb
        std::array<float, 4> memory_params;
        std::array<float, 4> memory_dark;
        std::array<float, 4> memory_light;
        // night vision look: x = 1 in an NV frame (v_color.a then carries the
        // tile light), y = night floor brightness, z = overexpose start
        std::array<float, 4> nv_params;
        std::array<float, 4> cursor_params;
        std::array<float, 4> effect_params;
        mat4 light_vp;
        std::array<float, 4> shadow_params;
        std::array<float, 4> shadow_pcss;
        std::array<float, 4> light_params;
        std::array<float, 4> light_origin;
        std::array<float, 4> atmosphere_sun;
        std::array<float, 4> atmosphere_wind;
        std::array<float, 4> atmosphere_params;
        std::array<float, 4> atmosphere_origin;
        std::array<float, 4> ao_params;
        std::array<float, 4> sunlight_color;
        std::array<float, 4> ambient_color;
        std::array<float, 4> ground_color;
        std::array<float, 4> lighting_params;
        std::array<float, 4> mask_mapping;
        std::array<float, 4> bounce_params;
        std::array<float, 4> grid_mapping;
        std::array<float, 4> cliff_uv;
        std::array<float, 4> cliff_tint;
        std::array<float, 4> cliff_params;
        std::array<float, 4> cloud_mapping; // xy = baked cloud region centre, zw = 1 / region size
    };
    static_assert( sizeof( frag_uniforms ) == 35 * 16, "terrain3d fragment UBO must match std140" );
    frag_uniforms frag_ub{};
    const tripoint_bub_ms upos = get_avatar().pos_bub();
    const float player_logical_z = ( upos.z() - center.z() ) * LEVEL_HEIGHT;
    const float player_gz = player_logical_z + terrain_height_offset( here, upos );
    frag_ub.eye_pos = { eye.x, eye.y, eye.z, 0.0f };
    frag_ub.player_pos = { ( upos.x() - center.x() ) + 0.5f,
                           ( upos.y() - center.y() ) + 0.5f,
                           player_gz + 1.0f, player_logical_z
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
    frag_ub.light_vp = light_vp;
    frag_ub.shadow_params = { 0.0f, 1.0f / SHADOW_MAP_SIZE, 0.00035f, 0.0f };
    frag_ub.shadow_pcss = { 2.0f * shadow_extent, shadow_depth - 0.5f, 0.0093f, 8.0f };
    frag_ub.light_params = { 0.0f, static_cast<float>( MAPSIZE_Y ),
                             static_cast<float>( center.z() + OVERMAP_DEPTH ), LEVEL_HEIGHT
                           };
    frag_ub.light_origin = { static_cast<float>( center.x() ), static_cast<float>( center.y() ), 0.0f, 0.0f };
    frag_ub.atmosphere_sun = { sun_dir.x, sun_dir.y, sun_dir.z, center.z() < 0 ? 0.0f : daylight };
    frag_ub.atmosphere_wind = { wind_dir.x * drift_scale, wind_dir.y * drift_scale,
                                cloudiness, fog_strength
                              };
    frag_ub.atmosphere_params = { cloud_height, cloud_scale, fog_start, fog_end };
    frag_ub.atmosphere_origin = { static_cast<float>( center.x() ), static_cast<float>( center.y() ),
                                  storminess, 0.0f
                                };
    frag_ub.ao_params = { 0.0f, 0.58f, 60.0f, 140.0f };
    const bool above_ground = center.z() >= 0;
    const bool day_key = sun_up && above_ground;
    const float low_sun = day_key ? std::clamp( 1.0f - sun_alt / 0.65f, 0.0f, 1.0f ) : 0.0f;
    const float night_amount = day_key ? std::clamp( 1.0f - daylight * 2.0f, 0.0f, 1.0f ) : 1.0f;
    const float cloud_key_loss = 1.0f - 0.48f * cloudiness;
    frag_ub.sunlight_color = day_key
                             ? std::array<float, 4> { 1.0f, 0.92f - 0.27f * low_sun,
                                     0.78f - 0.40f * low_sun,
                                     ( 1.10f + 1.15f * daylight ) *cloud_key_loss
                                                    }
                             :
                             std::array<float, 4> { 0.42f, 0.54f, 0.86f, 0.22f };
    frag_ub.ambient_color = day_key
                            ? std::array<float, 4> { 0.48f, 0.62f, 0.88f,
                                    0.68f + 0.10f * cloudiness
                                                   }
                            :
                            std::array<float, 4> { 0.20f, 0.28f, 0.46f, 0.78f };
    frag_ub.ground_color = day_key
                           ? std::array<float, 4> { 0.28f, 0.24f, 0.18f, 0.0f }
                           :
                           std::array<float, 4> { 0.065f, 0.075f, 0.12f, 0.0f };
    frag_ub.lighting_params = { night_amount, 0.85f, 45.0f, 95.0f };
    frag_ub.mask_mapping = { static_cast<float>( center.x() ), static_cast<float>( center.y() ),
                             LEVEL_HEIGHT, static_cast<float>( WEATHER_MASK_LAYERS )
                           };
    frag_ub.bounce_params = { 0.0f, 2.75f, 2.2f, 0.0f };
    frag_ub.grid_mapping = { static_cast<float>( TERRAIN_HEIGHT_ORIGIN ),
                             static_cast<float>( TERRAIN_HEIGHT_ORIGIN ),
                             static_cast<float>( TERRAIN_HEIGHT_SIZE ),
                             g_terrain_grid.empty() ? 0.0f : 1.0f
                           };
    frag_ub.cliff_uv = { g_cliff_sprite.u0, g_cliff_sprite.v0, g_cliff_sprite.u1, g_cliff_sprite.v1 };
    frag_ub.cliff_tint = { g_cliff_color[0], g_cliff_color[1], g_cliff_color[2], 1.0f };
    frag_ub.cliff_params = { g_cliff_sprite.atlas ? 1.0f : 0.0f, 0.0f, 0.0f, 0.0f };
    // Cloud coverage bake: the region is centred where the sun ray through the
    // view target meets the low cloud layer, so ground fragments at z = 0 land
    // in the middle of the texture. cloud_mapping stays zero (sampling off)
    // until the bake pass below confirms it can run.
    struct cloud_bake_uniforms {
        std::array<float, 4> region;
        std::array<float, 4> mapping;
        std::array<float, 4> wind;
    };
    static_assert( sizeof( cloud_bake_uniforms ) == 3 * 16, "cloud bake UBO must match std140" );
    const float cloud_region_inv = 1.0f / ( 2.0f * CLOUD_BAKE_REGION_HALF );
    const float cloud_ground_t = cloud_height / std::max( sun_dir.z, 0.05f );
    cloud_bake_uniforms cloud_bake_ub{};
    cloud_bake_ub.region = {
        0.5f + sun_dir.x * cloud_ground_t, 0.5f + sun_dir.y * cloud_ground_t,
        cloud_region_inv, cloud_region_inv
    };
    cloud_bake_ub.mapping = {
        static_cast<float>( center.x() ), static_cast<float>( center.y() ), cloud_scale, storminess
    };
    cloud_bake_ub.wind = { wind_dir.x * drift_scale, wind_dir.y * drift_scale, cloudiness, 0.0f };
    frag_ub.cloud_mapping = { 0.0f, 0.0f, 0.0f, 0.0f };
    water_ub.sunlight_color = frag_ub.sunlight_color;

    struct post_uniforms {
        std::array<float, 4> look;
        std::array<float, 4> shadow_color;
        std::array<float, 4> highlight_color;
        std::array<float, 4> presentation;
    };
    static_assert( sizeof( post_uniforms ) == 4 * 16, "post fragment UBO must match std140" );
    post_uniforms post_ub{};
    post_ub.look = { day_key ? 0.95f + 0.05f * cloudiness : 1.12f,
                     1.07f, 1.035f, nv_tint ? 1.0f : 0.0f
                   };
    post_ub.shadow_color = { 0.92f, 0.97f, 1.08f, 0.42f };
    post_ub.highlight_color = { 1.04f, 1.00f, 0.94f, 0.32f };
    post_ub.presentation = { 0.07f, 0.65f, 0.0f, 0.0f };
    if( !visual_effect_enabled( "RENDER3D_COLOR_GRADING" ) ) {
        post_ub.look[0] = 1.0f;
        post_ub.look[1] = 1.0f;
        post_ub.look[2] = 1.0f;
        post_ub.shadow_color[3] = 0.0f;
        post_ub.highlight_color[3] = 0.0f;
    }
    if( !visual_effect_enabled( "RENDER3D_VIGNETTE" ) ) {
        post_ub.presentation[0] = 0.0f;
    }

    struct gtao_uniforms {
        std::array<float, 4> cam_right;
        std::array<float, 4> cam_up;
        std::array<float, 4> cam_forward;
        std::array<float, 4> proj_params;
        std::array<float, 4> screen_params;
        std::array<float, 4> ao_params;
    };
    static_assert( sizeof( gtao_uniforms ) == 6 * 16, "GTAO fragment UBO must match std140" );
    gtao_uniforms gtao_ub{};
    gtao_ub.cam_right = sky_ub.cam_right;
    gtao_ub.cam_up = sky_ub.cam_up;
    gtao_ub.cam_forward = sky_ub.cam_forward;
    gtao_ub.proj_params = { std::tan( g_fov_y * 0.5f ), g_aspect, camera_near, camera_far };
    gtao_ub.screen_params = { static_cast<float>( w ), static_cast<float>( h ), 0.0f, 0.0f };
    gtao_ub.ao_params = { 1.65f, 2.5f, 1.12f, 0.0f };

    struct bounce_extract_uniforms {
        std::array<float, 4> eye_pos;
        std::array<float, 4> cam_right;
        std::array<float, 4> cam_up;
        std::array<float, 4> cam_forward;
        mat4 light_vp;
        std::array<float, 4> ray_params;
        std::array<float, 4> sun_dir;
        std::array<float, 4> shadow_params;
        std::array<float, 4> bounce_params;
    };
    static_assert( sizeof( bounce_extract_uniforms ) == 12 * 16,
                   "sun-bounce extract UBO must match std140" );
    bounce_extract_uniforms bounce_extract_ub{};
    bounce_extract_ub.eye_pos = sky_ub.eye_pos;
    bounce_extract_ub.cam_right = sky_ub.cam_right;
    bounce_extract_ub.cam_up = sky_ub.cam_up;
    bounce_extract_ub.cam_forward = sky_ub.cam_forward;
    bounce_extract_ub.light_vp = light_vp;
    bounce_extract_ub.ray_params = water_ub.ray_params;
    bounce_extract_ub.sun_dir = sky_ub.sun_dir;
    bounce_extract_ub.shadow_params = frag_ub.shadow_params;
    bounce_extract_ub.bounce_params = { 0.0f, 45.0f, 95.0f, 0.0f };

    struct bounce_apply_uniforms {
        std::array<float, 4> ray_params;
        std::array<float, 4> bounce_params;
    };
    static_assert( sizeof( bounce_apply_uniforms ) == 2 * 16,
                   "sun-bounce apply UBO must match std140" );
    bounce_apply_uniforms bounce_apply_ub{};
    bounce_apply_ub.ray_params = water_ub.ray_params;
    bounce_apply_ub.bounce_params = { 0.55f, 45.0f, 95.0f, 0.0f };

    struct precipitation_uniforms {
        mat4 view_proj;
        std::array<float, 4> eye_pos;
        std::array<float, 4> volume_center;
        std::array<float, 4> volume_params;
        std::array<float, 4> wind;
        std::array<float, 4> precipitation;
        std::array<float, 4> mask_mapping;
        std::array<float, 4> cam_right;
        std::array<float, 4> cam_up;
        std::array<float, 4> height_mapping;
    };
    static_assert( sizeof( precipitation_uniforms ) == 13 * 16,
                   "precipitation UBO must match std140" );
    precipitation_uniforms precipitation_ub{};
    precipitation_ub.view_proj = mvp;
    precipitation_ub.eye_pos = { eye.x, eye.y, eye.z, 0.0f };
    precipitation_ub.volume_center = { 0.5f, 0.5f, player_gz, 18.0f };
    precipitation_ub.volume_params = { -2.0f, 4.4f, g_aspect, 0.0f };
    precipitation_ub.wind = { wind_dir.x, wind_dir.y,
                              std::clamp( weather.windspeed / 20.0f, 0.0f, 1.0f ), now_seconds
                            };
    precipitation_ub.precipitation = { weather_state.rain, weather_state.snow, 0.0f, daylight };
    precipitation_ub.mask_mapping = { static_cast<float>( center.x() ), static_cast<float>( center.y() ),
                                      LEVEL_HEIGHT, static_cast<float>( WEATHER_MASK_LAYERS )
                                    };
    precipitation_ub.cam_right = sky_ub.cam_right;
    precipitation_ub.cam_up = sky_ub.cam_up;
    precipitation_ub.height_mapping = uniforms.height_mapping;

    // fallback clear color when the sky pass is unavailable
    const SDL_FColor sky{ 0.02f + 0.35f * daylight, 0.02f + 0.45f * daylight,
                          0.05f + 0.65f * daylight, 1.0f };

    // Drain pending 2D batches before touching the device ourselves. This also
    // submits any earlier composite before a completed slot is reused.
    SDL_FlushRenderer( renderer );

    SDL_GPUDevice *device = g_ctx.device;
    const Uint64 record_begin = profile_ticks( profile );
    SDL_GPUCommandBuffer *cmd = SDL_AcquireGPUCommandBuffer( device );
    if( !cmd ) {
        static bool acquire_logged = false;
        if( !acquire_logged ) {
            acquire_logged = true;
            write_status( "acquire command buffer failed: " + std::string( SDL_GetError() ) );
        }
        DebugLog( D_ERROR, DC_ALL ) << "render3d: acquire command buffer failed: " << SDL_GetError();
        slot.state = frame_slot_state::empty;
        slot.texture_owners.clear();
        g_recording_slot = nullptr;
        composite_latest_frame( renderer, dest );
        if( profile ) {
            g_profile.total_ms = profile_ms( total_begin, profile_ticks( true ) );
            g_profile.total_max_ms = g_profile.total_ms;
        }
        publish_profile( g_profile );
        return;
    }

    const bool terrain_height_ready = upload_terrain_height( cmd, slot );
    if( !terrain_height_ready ) {
        uniforms.height_mapping[3] = 0.0f;
        shadow_uniforms.height_mapping[3] = 0.0f;
        static bool height_upload_logged = false;
        if( !height_upload_logged ) {
            height_upload_logged = true;
            write_status( "terrain-height upload failed; using tile-center heights" );
        }
    }
    const Uint64 grid_begin = profile_ticks( profile );
    const bool terrain_grid_ready = upload_terrain_grid( cmd, slot, grid_indices );
    if( profile ) {
        g_profile.grid_ms = profile_ms( grid_begin, profile_ticks( true ) );
    }
    if( !terrain_grid_ready ) {
        grid_segments.clear();
        static bool grid_upload_logged = false;
        if( !grid_upload_logged ) {
            grid_upload_logged = true;
            write_status( "terrain grid upload failed; grid ground skipped" );
        }
    }
    const bool sky_ready = visual_effect_enabled( "RENDER3D_SKY" ) && g_ctx.sky_pipeline;
    const bool scene_light_ready = visual_effect_enabled( "RENDER3D_LOCAL_LIGHTING" ) &&
                                   upload_scene_light( cmd, slot, here );
    frag_ub.light_params[0] = scene_light_ready ? 1.0f : 0.0f;
    const float precipitation_strength = weather_state.rain + weather_state.snow;
    const bool precipitation_requested = visual_effect_enabled( "RENDER3D_PRECIPITATION" ) &&
                                         !nv_tint && center.z() >= 0 &&
                                         precipitation_strength > 0.001f &&
                                         slot.depth_tex && g_ctx.precipitation_pipeline;
    const bool shadows_ready = caster_frustum && slot.shadow_tex && g_ctx.shadow_pipeline &&
                               g_ctx.shadow_sampler;
    frag_ub.shadow_params[0] = shadows_ready ? 1.0f : 0.0f;
    // The depth prepass runs whenever its pipeline exists: it costs one cheap
    // depth-only pass and saves the world pass from shading overdraw. GTAO
    // still needs its own targets and pipelines.
    const bool prepass_ready = slot.depth_tex && g_ctx.prepass_pipeline;
    const bool ao_ready = visual_effect_enabled( "RENDER3D_GTAO" ) && prepass_ready &&
                          slot.ao_raw_tex && slot.ao_tex && g_ctx.gtao_pipeline &&
                          g_ctx.ao_blur_pipeline && g_ctx.linear_sampler;
    frag_ub.ao_params[0] = ao_ready ? 1.0f : 0.0f;
    const bool mrt_ready = slot.emissive_tex && g_ctx.pipeline_mrt &&
                           g_ctx.pipeline_decal_mrt &&
                           ( !sky_ready || g_ctx.sky_mrt_pipeline );
    const bool bounce_resources_ready = visual_effect_enabled( "RENDER3D_BOUNCE" ) && day_key &&
                                        !nv_tint && mrt_ready && shadows_ready &&
                                        slot.depth_tex && slot.bounce_raw_tex && slot.bounce_blur_tex[0] &&
                                        slot.bounce_blur_tex[1] && g_ctx.bounce_extract_pipeline &&
                                        g_ctx.bounce_blur_pipeline && g_ctx.bounce_apply_pipeline &&
                                        g_ctx.linear_sampler;
    const bool weather_mask_requested = precipitation_requested || bounce_resources_ready;
    const bool weather_mask_ready = weather_mask_requested &&
                                    upload_weather_mask( cmd, slot, here, center.z(), now_ticks );
    const bool precipitation_ready = precipitation_requested && weather_mask_ready;
    const bool bounce_ready = bounce_resources_ready && weather_mask_ready;
    frag_ub.bounce_params[0] = bounce_ready ? 1.0f : 0.0f;
    bool bloom_targets_ready = true;
    for( const auto &level : slot.bloom_tex ) {
        bloom_targets_ready = bloom_targets_ready && level[0] && level[1];
    }
    const bool bloom_ready = visual_effect_enabled( "RENDER3D_BLOOM" ) && !nv_tint_active() &&
                             mrt_ready && bloom_targets_ready &&
                             g_ctx.bloom_extract_pipeline && g_ctx.bloom_blur_pipeline &&
                             g_ctx.post_bloom_pipeline && g_ctx.linear_sampler;
    const bool water_present = g_water_instances > 0;
    const bool water_resources_ready = visual_effect_enabled( "RENDER3D_WATER" ) &&
                                       !nv_tint_active() && mrt_ready && slot.water_tex &&
                                       slot.depth_tex && g_ctx.water_pipeline &&
                                       g_ctx.sampler && g_ctx.linear_sampler;
    const bool water_ready = water_present && water_resources_ready;
    const bool mrt_active = bloom_ready || water_ready || bounce_ready;
    // Same gate as cloud_sun_visibility() in terrain3d.frag: clouds on, above
    // ground and the daylight term above its floor.
    const bool cloud_bake_ready = cloudiness > 0.001f && above_ground && daylight > 0.05f &&
                                  slot.cloud_tex && g_ctx.cloud_bake_pipeline && g_ctx.linear_sampler;
    if( cloud_bake_ready ) {
        frag_ub.cloud_mapping = cloud_bake_ub.region;
    }
    uniforms.water_vertex[3] = water_present && visual_effect_enabled( "RENDER3D_WATER" )
                               ? std::clamp( 0.035f + weather.windspeed * 0.0015f, 0.035f, 0.065f )
                               : 0.0f;
    shadow_uniforms.water_vertex = uniforms.water_vertex;

    // upload instance data. A fully culled scene still renders the sky/clear,
    // but must not create a zero-sized transfer buffer or upload.
    const Uint64 upload_begin = profile_ticks( profile );
    SDL_GPUTransferBuffer *tb = nullptr;
    bool upload_ok = true;
    if( !inst.empty() ) {
        const size_t bytes = inst.size() * sizeof( float );
        if( bytes > slot.instance_vb_size ) {
            // begin_frame_slot only reuses a slot whose previous submission
            // completed, so growing its vertex buffer cannot race that draw.
            if( slot.instance_vb ) {
                SDL_ReleaseGPUBuffer( device, slot.instance_vb );
                slot.instance_vb = nullptr;
                slot.instance_vb_size = 0;
            }
            size_t new_size = 64 * 1024;
            while( new_size < bytes ) {
                new_size *= 2;
            }
            SDL_GPUBufferCreateInfo bi{};
            bi.usage = SDL_GPU_BUFFERUSAGE_VERTEX;
            bi.size = static_cast<Uint32>( new_size );
            slot.instance_vb = SDL_CreateGPUBuffer( device, &bi );
            slot.instance_vb_size = slot.instance_vb ? new_size : 0;
        }
        if( !slot.instance_vb ) {
            upload_ok = false;
        }
        if( bytes > slot.instance_tb_size ) {
            // begin_frame_slot only reuses a slot whose previous submission
            // completed, so growing its upload buffer cannot race that upload.
            if( slot.instance_tb ) {
                SDL_ReleaseGPUTransferBuffer( device, slot.instance_tb );
                slot.instance_tb = nullptr;
                slot.instance_tb_size = 0;
            }
            size_t new_size = 64 * 1024;
            while( new_size < bytes ) {
                new_size *= 2;
            }
            SDL_GPUTransferBufferCreateInfo ti{};
            ti.usage = SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD;
            ti.size = static_cast<Uint32>( new_size );
            slot.instance_tb = SDL_CreateGPUTransferBuffer( device, &ti );
            if( slot.instance_tb ) {
                slot.instance_tb_size = new_size;
            }
        }
        tb = slot.instance_tb;
        if( tb ) {
            void *mapped = SDL_MapGPUTransferBuffer( device, tb, false );
            if( mapped ) {
                std::memcpy( mapped, inst.data(), inst.size() * sizeof( float ) );
                if( upload_ok ) {
                    SDL_GPUCopyPass *copy = SDL_BeginGPUCopyPass( cmd );
                    SDL_GPUTransferBufferLocation src{};
                    src.transfer_buffer = tb;
                    src.offset = 0;
                    SDL_GPUBufferRegion dst{};
                    dst.buffer = slot.instance_vb;
                    dst.offset = 0;
                    dst.size = inst.size() * sizeof( float );
                    SDL_UploadToGPUBuffer( copy, &src, &dst, false );
                    SDL_EndGPUCopyPass( copy );
                }
                SDL_UnmapGPUTransferBuffer( device, tb );
            } else {
                upload_ok = false;
            }
        } else {
            upload_ok = false;
        }
    }
    if( profile ) {
        g_profile.upload_ms = profile_ms( upload_begin, profile_ticks( true ) );
    }
    if( !upload_ok ) {
        // Never draw stale instance data from this slot's previous submission.
        segments.clear();
        static bool upload_failure_logged = false;
        if( !upload_failure_logged ) {
            upload_failure_logged = true;
            write_status( "instance upload failed; world geometry skipped for this frame" );
        }
    }

    if( cloud_bake_ready ) {
        SDL_GPUColorTargetInfo cloud_target{};
        cloud_target.texture = slot.cloud_tex;
        cloud_target.load_op = SDL_GPU_LOADOP_CLEAR;
        cloud_target.store_op = SDL_GPU_STOREOP_STORE;
        cloud_target.clear_color = { 0.0f, 0.0f, 0.0f, 1.0f };
        SDL_GPURenderPass *cloud_pass = SDL_BeginGPURenderPass( cmd, &cloud_target, 1, nullptr );
        SDL_BindGPUGraphicsPipeline( cloud_pass, g_ctx.cloud_bake_pipeline );
        SDL_PushGPUFragmentUniformData( cmd, 0, &cloud_bake_ub, sizeof( cloud_bake_ub ) );
        SDL_DrawGPUPrimitives( cloud_pass, 3, 1, 0, 0 );
        SDL_EndGPURenderPass( cloud_pass );
    }

    // The shadow map only depends on the light setup and the casters. Key both
    // so a slot can keep the map it rendered last time: while the camera turns
    // inside the sun's shadow extent the caster layout does not change.
    uint64_t shadow_key = 0;
    if( shadows_ready ) {
        shadow_key = TERRAIN_GRID_HASH_BASIS;
        const auto mix = [&shadow_key]( const uint64_t value ) {
            shadow_key = ( shadow_key ^ value ) * TERRAIN_GRID_HASH_PRIME;
        };
        const auto mix_float = [&mix]( const float value ) {
            uint32_t bits = 0;
            std::memcpy( &bits, &value, sizeof( bits ) );
            mix( bits );
        };
        const point_abs_ms center_abs = here.get_abs( center ).xy();
        mix( static_cast<uint64_t>( center_abs.x() ) );
        mix( static_cast<uint64_t>( center_abs.y() ) );
        mix( g_terrain_height.serial );
        mix( static_cast<uint64_t>( to_turn<int>( calendar::turn ) ) );
        mix( here.draw_cache_revision() );
        mix( g_creature_caster_hash );
        mix( g_same_level_only ? 1 : 0 );
        for( const float value : light_vp.c ) {
            mix_float( value );
        }
        mix_float( shadow_uniforms.water_vertex[3] );
        const bool grid_casters = terrain_grid_ready && !grid_segments.empty() &&
                                  g_ctx.terrain_grid_shadow_pipeline;
        mix( grid_casters ? 1 : 0 );
        if( grid_casters ) {
            for( const terrain_grid_segment &seg : grid_segments ) {
                mix( seg.first_index );
                mix( seg.num_indices );
                mix( reinterpret_cast<uintptr_t>( seg.atlas ) );
            }
        }
        for( const draw_segment &seg : segments ) {
            if( seg.mode == MODE_FLATQUAD_DECAL ) {
                continue;
            }
            mix( static_cast<uint64_t>( seg.mode ) );
            mix( static_cast<uint64_t>( seg.first_instance ) );
            mix( static_cast<uint64_t>( seg.num_instances ) );
            mix( reinterpret_cast<uintptr_t>( seg.atlas ) );
        }
    } else {
        slot.shadow_valid = false;
    }
    const bool shadow_cached = shadows_ready && slot.shadow_valid && slot.shadow_key == shadow_key;

    if( shadows_ready && !shadow_cached ) {
        SDL_GPUDepthStencilTargetInfo shadow_depth{};
        shadow_depth.texture = slot.shadow_tex;
        shadow_depth.load_op = SDL_GPU_LOADOP_CLEAR;
        shadow_depth.store_op = SDL_GPU_STOREOP_STORE;
        shadow_depth.clear_depth = 1.0f;
        SDL_GPURenderPass *shadow_pass = SDL_BeginGPURenderPass( cmd, nullptr, 0, &shadow_depth );
        if( terrain_grid_ready && !grid_segments.empty() && g_ctx.terrain_grid_shadow_pipeline ) {
            SDL_BindGPUGraphicsPipeline( shadow_pass, g_ctx.terrain_grid_shadow_pipeline );
            bind_terrain_height_vertex( shadow_pass, slot );
            SDL_GPUBufferBinding index_bind{};
            index_bind.buffer = slot.terrain_grid_ib;
            SDL_BindGPUIndexBuffer( shadow_pass, &index_bind, SDL_GPU_INDEXELEMENTSIZE_32BIT );
            shadow_uniforms.params = { 0.0f, LEVEL_HEIGHT, 0.0f, 0.0f };
            SDL_PushGPUVertexUniformData( cmd, 0, &shadow_uniforms, sizeof( shadow_uniforms ) );
            for( const terrain_grid_segment &seg : grid_segments ) {
                SDL_DrawGPUIndexedPrimitives( shadow_pass, seg.num_indices, 1, seg.first_index, 0, 0 );
            }
        }
        SDL_BindGPUGraphicsPipeline( shadow_pass, g_ctx.shadow_pipeline );
        bind_terrain_height_vertex( shadow_pass, slot );
        SDL_GPUBufferBinding shadow_inst_bind{};
        shadow_inst_bind.buffer = slot.instance_vb;
        for( const draw_segment &seg : segments ) {
            // Zero-height ground decals have no useful silhouette.  Vertical
            // vehicle panels remain casters and use their base linequad mode.
            if( seg.mode == MODE_FLATQUAD_DECAL ) {
                continue;
            }
            SDL_GPUBufferBinding geom_bind{};
            int verts_per_instance = 36;
            if( seg.mode == MODE_XQUAD ) {
                geom_bind.buffer = g_ctx.xquad_vb;
                verts_per_instance = 12;
            } else if( seg.mode == MODE_FLATQUAD ) {
                geom_bind.buffer = g_ctx.flatquad_vb;
                verts_per_instance = 6;
            } else if( seg.mode == MODE_BILLBOARD || seg.mode == MODE_BILLBOARD_SNAP ||
                       seg.mode == MODE_LINEQUAD || seg.mode == MODE_LINEQUAD_DECAL ) {
                geom_bind.buffer = g_ctx.quad_vb;
                verts_per_instance = 6;
            } else {
                geom_bind.buffer = g_ctx.cube_vb;
            }
            const SDL_GPUBufferBinding vbs[2] = { geom_bind, shadow_inst_bind };
            SDL_BindGPUVertexBuffers( shadow_pass, 0, vbs, 2 );
            SDL_GPUTexture *atlas_gpu = seg.atlas ? gpu_texture_of( seg.atlas ) : g_ctx.fallback_tex;
            SDL_GPUTextureSamplerBinding sampler_bind{};
            sampler_bind.texture = atlas_gpu ? atlas_gpu : g_ctx.fallback_tex;
            sampler_bind.sampler = g_ctx.sampler;
            SDL_BindGPUFragmentSamplers( shadow_pass, 0, &sampler_bind, 1 );
            const int shadow_mode = seg.mode == MODE_FLATQUAD_DECAL ? MODE_FLATQUAD :
                                    seg.mode == MODE_LINEQUAD_DECAL ? MODE_LINEQUAD : seg.mode;
            shadow_uniforms.params = { static_cast<float>( shadow_mode ), 0.0f, 0.0f, 0.0f };
            SDL_PushGPUVertexUniformData( cmd, 0, &shadow_uniforms, sizeof( shadow_uniforms ) );
            SDL_DrawGPUPrimitives( shadow_pass, verts_per_instance, seg.num_instances, 0, seg.first_instance );
        }
        SDL_EndGPURenderPass( shadow_pass );
        slot.shadow_key = shadow_key;
        slot.shadow_valid = true;
    }

    if( prepass_ready ) {
        SDL_GPUDepthStencilTargetInfo prepass_depth{};
        prepass_depth.texture = slot.depth_tex;
        prepass_depth.load_op = SDL_GPU_LOADOP_CLEAR;
        prepass_depth.store_op = SDL_GPU_STOREOP_STORE;
        prepass_depth.clear_depth = 1.0f;
        SDL_GPURenderPass *prepass = SDL_BeginGPURenderPass( cmd, nullptr, 0, &prepass_depth );
        SDL_GPUBufferBinding inst_bind{};
        inst_bind.buffer = slot.instance_vb;
        frag_ub.effect_params[3] = 1.0f;
        // Samplers 1..7 and the frame UBO are the same for every segment of
        // this pass; only the atlas (slot 0) and the mask switch change per draw.
        const std::array<SDL_GPUTextureSamplerBinding, 8> shared_samplers =
            frame_shared_samplers( slot, shadows_ready, scene_light_ready, weather_mask_ready,
                                   false, cloud_bake_ready );
        SDL_BindGPUFragmentSamplers( prepass, 1, &shared_samplers[1], 7 );
        SDL_PushGPUFragmentUniformData( cmd, 0, &frag_ub, sizeof( frag_ub ) );
        std::array<float, 4> segment_params{ 1.0f, 0.0f, 0.0f, 0.0f };
        if( terrain_grid_ready && !grid_segments.empty() && g_ctx.terrain_grid_prepass_pipeline ) {
            SDL_BindGPUGraphicsPipeline( prepass, g_ctx.terrain_grid_prepass_pipeline );
            bind_terrain_height_vertex( prepass, slot );
            SDL_GPUBufferBinding index_bind{};
            index_bind.buffer = slot.terrain_grid_ib;
            SDL_BindGPUIndexBuffer( prepass, &index_bind, SDL_GPU_INDEXELEMENTSIZE_32BIT );
            for( const terrain_grid_segment &seg : grid_segments ) {
                SDL_GPUTexture *atlas_gpu = seg.atlas ? gpu_texture_of( seg.atlas ) : g_ctx.fallback_tex;
                SDL_GPUTextureSamplerBinding atlas_bind{};
                atlas_bind.texture = atlas_gpu ? atlas_gpu : g_ctx.fallback_tex;
                atlas_bind.sampler = g_ctx.sampler;
                SDL_BindGPUFragmentSamplers( prepass, 0, &atlas_bind, 1 );
                uniforms.params = { 0.0f, LEVEL_HEIGHT, 0.0f, 0.0f };
                SDL_PushGPUVertexUniformData( cmd, 0, &uniforms, sizeof( uniforms ) );
                SDL_PushGPUFragmentUniformData( cmd, 1, segment_params.data(), sizeof( segment_params ) );
                SDL_DrawGPUIndexedPrimitives( prepass, seg.num_indices, 1, seg.first_index, 0, 0 );
            }
        }
        SDL_BindGPUGraphicsPipeline( prepass, g_ctx.prepass_pipeline );
        bind_terrain_height_vertex( prepass, slot );
        for( const draw_segment &seg : segments ) {
            // Translucent sprites must not write depth here: the world pass
            // would then skip everything behind them and they would have
            // nothing to blend with.
            if( seg.mode == MODE_FLATQUAD_DECAL || seg.mode == MODE_LINEQUAD_DECAL ||
                seg.translucent ) {
                continue;
            }
            SDL_GPUBufferBinding geom_bind{};
            int verts_per_instance = 36;
            if( seg.mode == MODE_XQUAD ) {
                geom_bind.buffer = g_ctx.xquad_vb;
                verts_per_instance = 12;
            } else if( seg.mode == MODE_FLATQUAD ) {
                geom_bind.buffer = g_ctx.flatquad_vb;
                verts_per_instance = 6;
            } else if( seg.mode == MODE_BILLBOARD || seg.mode == MODE_BILLBOARD_SNAP ||
                       seg.mode == MODE_LINEQUAD ) {
                geom_bind.buffer = g_ctx.quad_vb;
                verts_per_instance = 6;
            } else {
                geom_bind.buffer = g_ctx.cube_vb;
            }
            const SDL_GPUBufferBinding vbs[2] = { geom_bind, inst_bind };
            SDL_BindGPUVertexBuffers( prepass, 0, vbs, 2 );
            SDL_GPUTexture *atlas_gpu = seg.atlas ? gpu_texture_of( seg.atlas ) : g_ctx.fallback_tex;
            SDL_GPUTextureSamplerBinding atlas_bind{};
            atlas_bind.texture = atlas_gpu ? atlas_gpu : g_ctx.fallback_tex;
            atlas_bind.sampler = g_ctx.sampler;
            SDL_BindGPUFragmentSamplers( prepass, 0, &atlas_bind, 1 );
            uniforms.params = { static_cast<float>( seg.mode ), 0.0f, 0.0f, 0.0f };
            SDL_PushGPUVertexUniformData( cmd, 0, &uniforms, sizeof( uniforms ) );
            segment_params[0] = ( seg.mode == MODE_BOX || seg.mode == MODE_LINEQUAD ||
                                  seg.mode == MODE_FLATQUAD ) ? 1.0f : 0.0f;
            SDL_PushGPUFragmentUniformData( cmd, 1, segment_params.data(), sizeof( segment_params ) );
            SDL_DrawGPUPrimitives( prepass, verts_per_instance, seg.num_instances, 0, seg.first_instance );
        }
        SDL_EndGPURenderPass( prepass );
        frag_ub.effect_params[3] = 0.0f;

        if( ao_ready ) {
            SDL_GPUColorTargetInfo ao_raw_target{};
            ao_raw_target.texture = slot.ao_raw_tex;
            ao_raw_target.load_op = SDL_GPU_LOADOP_CLEAR;
            ao_raw_target.store_op = SDL_GPU_STOREOP_STORE;
            ao_raw_target.clear_color = { 1.0f, camera_far, 0.0f, 1.0f };
            SDL_GPURenderPass *gtao_pass = SDL_BeginGPURenderPass( cmd, &ao_raw_target, 1, nullptr );
            SDL_BindGPUGraphicsPipeline( gtao_pass, g_ctx.gtao_pipeline );
            SDL_GPUTextureSamplerBinding depth_sampler{};
            depth_sampler.texture = slot.depth_tex;
            depth_sampler.sampler = g_ctx.sampler;
            SDL_BindGPUFragmentSamplers( gtao_pass, 0, &depth_sampler, 1 );
            SDL_PushGPUFragmentUniformData( cmd, 0, &gtao_ub, sizeof( gtao_ub ) );
            SDL_DrawGPUPrimitives( gtao_pass, 3, 1, 0, 0 );
            SDL_EndGPURenderPass( gtao_pass );

            SDL_GPUColorTargetInfo ao_target{};
            ao_target.texture = slot.ao_tex;
            ao_target.load_op = SDL_GPU_LOADOP_CLEAR;
            ao_target.store_op = SDL_GPU_STOREOP_STORE;
            ao_target.clear_color = { 1.0f, 0.0f, 0.0f, 1.0f };
            SDL_GPURenderPass *ao_blur_pass = SDL_BeginGPURenderPass( cmd, &ao_target, 1, nullptr );
            SDL_BindGPUGraphicsPipeline( ao_blur_pass, g_ctx.ao_blur_pipeline );
            SDL_GPUTextureSamplerBinding ao_raw_sampler{};
            ao_raw_sampler.texture = slot.ao_raw_tex;
            ao_raw_sampler.sampler = g_ctx.sampler;
            SDL_BindGPUFragmentSamplers( ao_blur_pass, 0, &ao_raw_sampler, 1 );
            SDL_DrawGPUPrimitives( ao_blur_pass, 3, 1, 0, 0 );
            SDL_EndGPURenderPass( ao_blur_pass );
        }
    }

    // pass 1: the world clears color, loads the AO prepass depth when present,
    // and writes all scene geometry.
    SDL_GPUColorTargetInfo color_target{};
    color_target.texture = slot.hdr_tex;
    color_target.load_op = SDL_GPU_LOADOP_CLEAR;
    color_target.store_op = SDL_GPU_STOREOP_STORE;
    color_target.clear_color = sky;
    SDL_GPUColorTargetInfo emissive_target{};
    emissive_target.texture = slot.emissive_tex;
    emissive_target.load_op = SDL_GPU_LOADOP_CLEAR;
    emissive_target.store_op = SDL_GPU_STOREOP_STORE;
    emissive_target.clear_color = { 0.0f, 0.0f, 0.0f, 0.0f };
    const SDL_GPUColorTargetInfo world_targets[2] = { color_target, emissive_target };
    SDL_GPUDepthStencilTargetInfo depth_target{};
    depth_target.texture = slot.depth_tex;
    depth_target.load_op = prepass_ready ? SDL_GPU_LOADOP_LOAD : SDL_GPU_LOADOP_CLEAR;
    depth_target.store_op = sky_ready || water_ready || precipitation_ready || bounce_ready ||
                            !translucent.empty() ?
                            SDL_GPU_STOREOP_STORE : SDL_GPU_STOREOP_DONT_CARE;
    depth_target.clear_depth = 1.0f;

    SDL_GPURenderPass *pass = SDL_BeginGPURenderPass( cmd, world_targets,
                              mrt_active ? 2 : 1, &depth_target );
    // Samplers 1..7 and the frame UBO are the same for every segment of this
    // pass; only the atlas (slot 0) and the mask switch change per draw.
    const std::array<SDL_GPUTextureSamplerBinding, 8> shared_samplers =
        frame_shared_samplers( slot, shadows_ready, scene_light_ready, weather_mask_ready,
                               ao_ready, cloud_bake_ready );
    SDL_BindGPUFragmentSamplers( pass, 1, &shared_samplers[1], 7 );
    SDL_PushGPUFragmentUniformData( cmd, 0, &frag_ub, sizeof( frag_ub ) );
    std::array<float, 4> segment_params{ 1.0f, 0.0f, 0.0f, 0.0f };
    if( terrain_grid_ready && !grid_segments.empty() &&
        ( mrt_active ? g_ctx.terrain_grid_pipeline_mrt : g_ctx.terrain_grid_pipeline ) ) {
        SDL_BindGPUGraphicsPipeline( pass, mrt_active ? g_ctx.terrain_grid_pipeline_mrt :
                                     g_ctx.terrain_grid_pipeline );
        bind_terrain_height_vertex( pass, slot );
        SDL_GPUBufferBinding index_bind{};
        index_bind.buffer = slot.terrain_grid_ib;
        SDL_BindGPUIndexBuffer( pass, &index_bind, SDL_GPU_INDEXELEMENTSIZE_32BIT );
        for( const terrain_grid_segment &seg : grid_segments ) {
            SDL_GPUTexture *atlas_gpu = seg.atlas ? gpu_texture_of( seg.atlas ) : g_ctx.fallback_tex;
            SDL_GPUTextureSamplerBinding atlas_bind{};
            atlas_bind.texture = atlas_gpu ? atlas_gpu : g_ctx.fallback_tex;
            atlas_bind.sampler = g_ctx.sampler;
            SDL_BindGPUFragmentSamplers( pass, 0, &atlas_bind, 1 );
            uniforms.params = { 0.0f, LEVEL_HEIGHT, 0.0f, 0.0f };
            SDL_PushGPUVertexUniformData( cmd, 0, &uniforms, sizeof( uniforms ) );
            SDL_PushGPUFragmentUniformData( cmd, 1, segment_params.data(), sizeof( segment_params ) );
            SDL_DrawGPUIndexedPrimitives( pass, seg.num_indices, 1, seg.first_index, 0, 0 );
        }
    }
    SDL_BindGPUGraphicsPipeline( pass, mrt_active ? g_ctx.pipeline_mrt : g_ctx.pipeline );
    bind_terrain_height_vertex( pass, slot );
    SDL_GPUBufferBinding inst_bind{};
    inst_bind.buffer = slot.instance_vb;
    inst_bind.offset = 0;
    SDL_GPUGraphicsPipeline *bound_pipeline = mrt_active ? g_ctx.pipeline_mrt : g_ctx.pipeline;
    for( const draw_segment &seg : segments ) {
        if( seg.translucent ) {
            continue;
        }
        // decals draw with the depth-write-off pipeline: painter's order
        // (instance order = 2D's row order) resolves decal-vs-decal overlaps,
        // so coplanar vehicle part sprites can never z-fight
        const bool decal_seg = seg.mode == MODE_FLATQUAD_DECAL ||
                               seg.mode == MODE_LINEQUAD_DECAL;
        SDL_GPUGraphicsPipeline *want = decal_seg
                                        ? ( mrt_active ? g_ctx.pipeline_decal_mrt : g_ctx.pipeline_decal )
                                        : ( mrt_active ? g_ctx.pipeline_mrt : g_ctx.pipeline );
        if( want != bound_pipeline ) {
            SDL_BindGPUGraphicsPipeline( pass, want );
            bound_pipeline = want;
        }
        SDL_GPUBufferBinding geom_bind{};
        int verts_per_instance = 36;
        if( seg.mode == MODE_XQUAD ) {
            geom_bind.buffer = g_ctx.xquad_vb;
            verts_per_instance = 12;
        } else if( seg.mode == MODE_FLATQUAD || seg.mode == MODE_FLATQUAD_DECAL ) {
            geom_bind.buffer = g_ctx.flatquad_vb;
            verts_per_instance = 6;
        } else if( seg.mode == MODE_BILLBOARD || seg.mode == MODE_BILLBOARD_SNAP ||
                   seg.mode == MODE_LINEQUAD || seg.mode == MODE_LINEQUAD_DECAL ) {
            geom_bind.buffer = g_ctx.quad_vb;
            verts_per_instance = 6;
        } else {
            geom_bind.buffer = g_ctx.cube_vb;
        }
        const SDL_GPUBufferBinding vbs[2] = { geom_bind, inst_bind };
        SDL_BindGPUVertexBuffers( pass, 0, vbs, 2 );
        SDL_GPUTexture *atlas_gpu = seg.atlas ? gpu_texture_of( seg.atlas ) : g_ctx.fallback_tex;
        SDL_GPUTextureSamplerBinding atlas_bind{};
        atlas_bind.texture = atlas_gpu ? atlas_gpu : g_ctx.fallback_tex;
        atlas_bind.sampler = g_ctx.sampler;
        SDL_BindGPUFragmentSamplers( pass, 0, &atlas_bind, 1 );
        // decal modes share their geometry path with the plain modes
        // (6 -> flatquad 5, 7 -> fence linequad 4); the shader never sees them
        const int shader_mode = seg.mode == MODE_FLATQUAD_DECAL ? MODE_FLATQUAD :
                                seg.mode == MODE_LINEQUAD_DECAL ? MODE_LINEQUAD : seg.mode;
        uniforms.params = { static_cast<float>( shader_mode ), 0.0f, 0.0f, 0.0f };
        SDL_PushGPUVertexUniformData( cmd, 0, &uniforms, sizeof( uniforms ) );
        // the camera->player occlusion mask covers terrain geometry (boxes),
        // fence quads (incl. low thin obstacles like downspouts), vehicle side
        // panels (the mask cuts a soft hole so the rider stays visible) and the
        // flat floor quads (roof corner cutouts above the player)
        segment_params[0] = ( seg.mode == MODE_BOX || seg.mode == MODE_LINEQUAD ||
                              seg.mode == MODE_FLATQUAD ||
                              seg.mode == MODE_LINEQUAD_DECAL )
                            ? 1.0f : 0.0f;
        SDL_PushGPUFragmentUniformData( cmd, 1, segment_params.data(), sizeof( segment_params ) );
        SDL_DrawGPUPrimitives( pass, verts_per_instance, seg.num_instances, 0, seg.first_instance );
    }
    SDL_EndGPURenderPass( pass );

    // pass 2: sky only where the world left depth at 1. The color and depth
    // contents are loaded, and the far-depth sky shader never writes depth.
    if( sky_ready ) {
        SDL_GPUColorTargetInfo sky_target{};
        sky_target.texture = slot.hdr_tex;
        sky_target.load_op = SDL_GPU_LOADOP_LOAD;
        sky_target.store_op = SDL_GPU_STOREOP_STORE;
        SDL_GPUColorTargetInfo sky_emissive_target{};
        sky_emissive_target.texture = slot.emissive_tex;
        sky_emissive_target.load_op = SDL_GPU_LOADOP_LOAD;
        sky_emissive_target.store_op = SDL_GPU_STOREOP_STORE;
        const SDL_GPUColorTargetInfo sky_targets[2] = { sky_target, sky_emissive_target };
        SDL_GPUDepthStencilTargetInfo sky_depth{};
        sky_depth.texture = slot.depth_tex;
        sky_depth.load_op = SDL_GPU_LOADOP_LOAD;
        sky_depth.store_op = water_ready || precipitation_ready || bounce_ready ||
                             !translucent.empty() ?
                             SDL_GPU_STOREOP_STORE : SDL_GPU_STOREOP_DONT_CARE;
        SDL_GPURenderPass *sky_pass = SDL_BeginGPURenderPass( cmd, sky_targets,
                                      mrt_active ? 2 : 1, &sky_depth );
        SDL_BindGPUGraphicsPipeline( sky_pass,
                                     mrt_active ? g_ctx.sky_mrt_pipeline : g_ctx.sky_pipeline );
        SDL_PushGPUFragmentUniformData( cmd, 0, &sky_ub, sizeof( sky_ub ) );
        SDL_DrawGPUPrimitives( sky_pass, 3, 1, 0, 0 );
        SDL_EndGPURenderPass( sky_pass );
    }

    // Translucent sprites blend over the finished world and sky. They test the
    // opaque depth without writing it, so what is behind them stays visible.
    if( !translucent.empty() && upload_ok && g_ctx.pipeline_translucent ) {
        SDL_GPUColorTargetInfo translucent_target{};
        translucent_target.texture = slot.hdr_tex;
        translucent_target.load_op = SDL_GPU_LOADOP_LOAD;
        translucent_target.store_op = SDL_GPU_STOREOP_STORE;
        SDL_GPUDepthStencilTargetInfo translucent_depth{};
        translucent_depth.texture = slot.depth_tex;
        translucent_depth.load_op = SDL_GPU_LOADOP_LOAD;
        translucent_depth.store_op = SDL_GPU_STOREOP_DONT_CARE;
        SDL_GPURenderPass *translucent_pass = SDL_BeginGPURenderPass( cmd, &translucent_target, 1,
                                              &translucent_depth );
        SDL_BindGPUGraphicsPipeline( translucent_pass, g_ctx.pipeline_translucent );
        bind_terrain_height_vertex( translucent_pass, slot );
        const SDL_GPUBufferBinding vbs[2] = { { g_ctx.quad_vb, 0 }, inst_bind };
        SDL_BindGPUVertexBuffers( translucent_pass, 0, vbs, 2 );
        // Every translucent instance is a billboard, so the pad slot holds its
        // opacity rather than a strip coordinate or quad angle.
        uniforms.params = { static_cast<float>( MODE_BILLBOARD ), 0.0f, 0.0f, 0.0f };
        SDL_PushGPUVertexUniformData( cmd, 0, &uniforms, sizeof( uniforms ) );
        SDL_PushGPUFragmentUniformData( cmd, 0, &frag_ub, sizeof( frag_ub ) );
        SDL_BindGPUFragmentSamplers( translucent_pass, 1, &shared_samplers[1], 7 );
        const std::array<float, 4> translucent_segment_params{ 0.0f, 0.0f, 0.0f, 0.0f };
        for( const draw_segment &seg : segments ) {
            if( !seg.translucent ) {
                continue;
            }
            SDL_GPUTextureSamplerBinding binding{};
            SDL_GPUTexture *const atlas_gpu = seg.atlas ? gpu_texture_of( seg.atlas ) : nullptr;
            binding.texture = atlas_gpu ? atlas_gpu : g_ctx.fallback_tex;
            binding.sampler = g_ctx.sampler;
            SDL_BindGPUFragmentSamplers( translucent_pass, 0, &binding, 1 );
            SDL_PushGPUFragmentUniformData( cmd, 1, translucent_segment_params.data(),
                                            sizeof( translucent_segment_params ) );
            SDL_DrawGPUPrimitives( translucent_pass, 6, seg.num_instances, 0, seg.first_instance );
        }
        SDL_EndGPURenderPass( translucent_pass );
    }

    if( bounce_ready ) {
        SDL_GPUColorTargetInfo extract_target{};
        extract_target.texture = slot.bounce_raw_tex;
        extract_target.load_op = SDL_GPU_LOADOP_CLEAR;
        extract_target.store_op = SDL_GPU_STOREOP_STORE;
        extract_target.clear_color = { 0.0f, 0.0f, 0.0f, camera_far };
        SDL_GPURenderPass *extract_pass = SDL_BeginGPURenderPass( cmd, &extract_target, 1, nullptr );
        SDL_BindGPUGraphicsPipeline( extract_pass, g_ctx.bounce_extract_pipeline );
        SDL_GPUTextureSamplerBinding extract_samplers[4] {};
        extract_samplers[0].texture = slot.hdr_tex;
        extract_samplers[0].sampler = g_ctx.linear_sampler;
        extract_samplers[1].texture = slot.depth_tex;
        extract_samplers[1].sampler = g_ctx.sampler;
        extract_samplers[2].texture = slot.shadow_tex;
        extract_samplers[2].sampler = g_ctx.shadow_sampler;
        extract_samplers[3].texture = slot.emissive_tex;
        extract_samplers[3].sampler = g_ctx.sampler;
        SDL_BindGPUFragmentSamplers( extract_pass, 0, extract_samplers, 4 );
        SDL_PushGPUFragmentUniformData( cmd, 0, &bounce_extract_ub, sizeof( bounce_extract_ub ) );
        SDL_DrawGPUPrimitives( extract_pass, 3, 1, 0, 0 );
        SDL_EndGPURenderPass( extract_pass );

        const float source_w = std::ceil( static_cast<float>( w ) / 2.0f );
        const float source_h = std::ceil( static_cast<float>( h ) / 2.0f );
        for( int axis = 0; axis < 2; ++axis ) {
            SDL_GPUColorTargetInfo blur_target{};
            blur_target.texture = axis == 0 ? slot.bounce_blur_tex[1] : slot.bounce_blur_tex[0];
            blur_target.load_op = SDL_GPU_LOADOP_CLEAR;
            blur_target.store_op = SDL_GPU_STOREOP_STORE;
            blur_target.clear_color = { 0.0f, 0.0f, 0.0f, camera_far };
            SDL_GPURenderPass *blur_pass = SDL_BeginGPURenderPass( cmd, &blur_target, 1, nullptr );
            SDL_BindGPUGraphicsPipeline( blur_pass, g_ctx.bounce_blur_pipeline );
            SDL_GPUTextureSamplerBinding blur_sampler{};
            blur_sampler.texture = axis == 0 ? slot.bounce_raw_tex : slot.bounce_blur_tex[1];
            blur_sampler.sampler = g_ctx.linear_sampler;
            SDL_BindGPUFragmentSamplers( blur_pass, 0, &blur_sampler, 1 );
            const std::array<float, 4> direction = {
                axis == 0 ? 1.0f / source_w : 0.0f,
                axis == 1 ? 1.0f / source_h : 0.0f, 0.025f, 3.2f
            };
            const std::array<float, 4> projection = {
                static_cast<float>( h ), std::tan( g_fov_y * 0.5f ), 96.0f, 0.0f
            };
            // Two consecutive vec4 values form the std140 blur UBO.
            std::array<float, 8> blur_ub{};
            std::copy( direction.begin(), direction.end(), blur_ub.begin() );
            std::copy( projection.begin(), projection.end(), blur_ub.begin() + 4 );
            SDL_PushGPUFragmentUniformData( cmd, 0, blur_ub.data(), sizeof( blur_ub ) );
            SDL_DrawGPUPrimitives( blur_pass, 3, 1, 0, 0 );
            SDL_EndGPURenderPass( blur_pass );
        }

        SDL_GPUColorTargetInfo apply_target{};
        apply_target.texture = slot.hdr_tex;
        apply_target.load_op = SDL_GPU_LOADOP_LOAD;
        apply_target.store_op = SDL_GPU_STOREOP_STORE;
        SDL_GPURenderPass *apply_pass = SDL_BeginGPURenderPass( cmd, &apply_target, 1, nullptr );
        SDL_BindGPUGraphicsPipeline( apply_pass, g_ctx.bounce_apply_pipeline );
        // The emissive target's alpha carries the world pass's receiver weight.
        SDL_GPUTextureSamplerBinding apply_samplers[4] {};
        apply_samplers[0].texture = slot.bounce_raw_tex;
        apply_samplers[0].sampler = g_ctx.linear_sampler;
        apply_samplers[1].texture = slot.bounce_blur_tex[0];
        apply_samplers[1].sampler = g_ctx.linear_sampler;
        apply_samplers[2].texture = slot.depth_tex;
        apply_samplers[2].sampler = g_ctx.sampler;
        apply_samplers[3].texture = slot.emissive_tex;
        apply_samplers[3].sampler = g_ctx.sampler;
        SDL_BindGPUFragmentSamplers( apply_pass, 0, apply_samplers, 4 );
        SDL_PushGPUFragmentUniformData( cmd, 0, &bounce_apply_ub, sizeof( bounce_apply_ub ) );
        SDL_DrawGPUPrimitives( apply_pass, 3, 1, 0, 0 );
        SDL_EndGPURenderPass( apply_pass );
    }

    if( precipitation_ready ) {
        SDL_GPUColorTargetInfo precipitation_target{};
        precipitation_target.texture = slot.hdr_tex;
        precipitation_target.load_op = SDL_GPU_LOADOP_LOAD;
        precipitation_target.store_op = SDL_GPU_STOREOP_STORE;
        SDL_GPUDepthStencilTargetInfo precipitation_depth{};
        precipitation_depth.texture = slot.depth_tex;
        precipitation_depth.load_op = SDL_GPU_LOADOP_LOAD;
        precipitation_depth.store_op = water_ready ? SDL_GPU_STOREOP_STORE : SDL_GPU_STOREOP_DONT_CARE;
        SDL_GPURenderPass *precipitation_pass = SDL_BeginGPURenderPass( cmd, &precipitation_target, 1,
                                                &precipitation_depth );
        SDL_BindGPUGraphicsPipeline( precipitation_pass, g_ctx.precipitation_pipeline );
        SDL_GPUTextureSamplerBinding mask_samplers[3] {};
        mask_samplers[0].texture = slot.weather_mask_tex;
        mask_samplers[0].sampler = g_ctx.sampler;
        mask_samplers[1].texture = slot.terrain_height_tex ? slot.terrain_height_tex : g_ctx.fallback_tex;
        mask_samplers[1].sampler = g_ctx.sampler;
        mask_samplers[2].texture = slot.terrain_grid_material_tex ? slot.terrain_grid_material_tex :
                                   g_ctx.fallback_tex;
        mask_samplers[2].sampler = g_ctx.sampler;
        SDL_BindGPUFragmentSamplers( precipitation_pass, 0, mask_samplers, 3 );
        for( int mode = 0; mode < 2; ++mode ) {
            const float strength = mode == 0 ? weather_state.rain : weather_state.snow;
            if( strength <= 0.001f ) {
                continue;
            }
            precipitation_ub.precipitation[2] = static_cast<float>( mode );
            const int maximum = mode == 0 ? RAIN_PARTICLE_COUNT : SNOW_PARTICLE_COUNT;
            const int particles = std::max( 1, static_cast<int>( std::ceil(
                                                maximum * std::clamp( strength, 0.0f, 1.0f ) ) ) );
            SDL_PushGPUVertexUniformData( cmd, 0, &precipitation_ub, sizeof( precipitation_ub ) );
            SDL_PushGPUFragmentUniformData( cmd, 0, &precipitation_ub, sizeof( precipitation_ub ) );
            SDL_DrawGPUPrimitives( precipitation_pass, 6, particles, 0, 0 );
        }
        SDL_EndGPURenderPass( precipitation_pass );
    }

    if( water_ready ) {
        SDL_GPUColorTargetInfo water_target{};
        water_target.texture = slot.water_tex;
        water_target.load_op = SDL_GPU_LOADOP_CLEAR;
        water_target.store_op = SDL_GPU_STOREOP_STORE;
        water_target.clear_color = { 0.0f, 0.0f, 0.0f, 1.0f };
        SDL_GPURenderPass *water_pass = SDL_BeginGPURenderPass( cmd, &water_target, 1, nullptr );
        SDL_BindGPUGraphicsPipeline( water_pass, g_ctx.water_pipeline );
        SDL_GPUTextureSamplerBinding water_samplers[5] {};
        water_samplers[0].texture = slot.hdr_tex;
        water_samplers[0].sampler = g_ctx.linear_sampler;
        water_samplers[1].texture = slot.depth_tex;
        water_samplers[1].sampler = g_ctx.sampler;
        water_samplers[2].texture = slot.emissive_tex;
        water_samplers[2].sampler = g_ctx.sampler;
        water_samplers[3].texture = slot.terrain_height_tex ? slot.terrain_height_tex :
                                    g_ctx.fallback_tex;
        water_samplers[3].sampler = g_ctx.sampler;
        water_samplers[4].texture = slot.terrain_grid_material_tex ? slot.terrain_grid_material_tex :
                                    g_ctx.fallback_tex;
        water_samplers[4].sampler = g_ctx.sampler;
        SDL_BindGPUFragmentSamplers( water_pass, 0, water_samplers, 5 );
        SDL_PushGPUFragmentUniformData( cmd, 0, &water_ub, sizeof( water_ub ) );
        SDL_DrawGPUPrimitives( water_pass, 3, 1, 0, 0 );
        SDL_EndGPURenderPass( water_pass );
    }

    if( bloom_ready ) {
        SDL_GPUColorTargetInfo extract_target{};
        extract_target.texture = slot.bloom_tex[0][0];
        extract_target.load_op = SDL_GPU_LOADOP_CLEAR;
        extract_target.store_op = SDL_GPU_STOREOP_STORE;
        extract_target.clear_color = { 0.0f, 0.0f, 0.0f, 1.0f };
        SDL_GPURenderPass *extract_pass = SDL_BeginGPURenderPass( cmd, &extract_target, 1, nullptr );
        SDL_BindGPUGraphicsPipeline( extract_pass, g_ctx.bloom_extract_pipeline );
        std::array<SDL_GPUTextureSamplerBinding, 2> extract_samplers{};
        extract_samplers[0].texture = water_ready ? slot.water_tex : slot.hdr_tex;
        extract_samplers[0].sampler = g_ctx.linear_sampler;
        extract_samplers[1].texture = slot.emissive_tex;
        extract_samplers[1].sampler = g_ctx.linear_sampler;
        SDL_BindGPUFragmentSamplers( extract_pass, 0, extract_samplers.data(),
                                     extract_samplers.size() );
        SDL_DrawGPUPrimitives( extract_pass, 3, 1, 0, 0 );
        SDL_EndGPURenderPass( extract_pass );

        // Each level ends in slot [0].  The next level downsamples it with a
        // separable Gaussian through slot [1], producing a compact bright core
        // and a broad, faint halo without adding an upsample pipeline.
        for( int level = 0; level < BLOOM_LEVEL_COUNT; ++level ) {
            const int source_divisor = 1 << ( level + 1 );
            const float source_w = static_cast<float>( std::max( 1, ( w + source_divisor - 1 ) /
                                   source_divisor ) );
            const float source_h = static_cast<float>( std::max( 1, ( h + source_divisor - 1 ) /
                                   source_divisor ) );
            for( int axis = 0; axis < 2; ++axis ) {
                const int target_index = axis == 0 ? 1 : 0;
                SDL_GPUColorTargetInfo blur_target{};
                blur_target.texture = slot.bloom_tex[level][target_index];
                blur_target.load_op = SDL_GPU_LOADOP_CLEAR;
                blur_target.store_op = SDL_GPU_STOREOP_STORE;
                blur_target.clear_color = { 0.0f, 0.0f, 0.0f, 1.0f };
                SDL_GPURenderPass *blur_pass = SDL_BeginGPURenderPass( cmd, &blur_target, 1, nullptr );
                SDL_BindGPUGraphicsPipeline( blur_pass, g_ctx.bloom_blur_pipeline );
                SDL_GPUTextureSamplerBinding blur_sampler{};
                blur_sampler.texture = axis == 0
                                       ? ( level == 0 ? slot.bloom_tex[0][0] : slot.bloom_tex[level - 1][0] )
                                       : slot.bloom_tex[level][1];
                blur_sampler.sampler = g_ctx.linear_sampler;
                SDL_BindGPUFragmentSamplers( blur_pass, 0, &blur_sampler, 1 );
                const std::array<float, 4> blur_params = {
                    axis == 0 ? 1.0f / source_w : 0.0f,
                    axis == 1 ? 1.0f / source_h : 0.0f,
                    1.0f, 0.0f
                };
                SDL_PushGPUFragmentUniformData( cmd, 0, blur_params.data(), sizeof( blur_params ) );
                SDL_DrawGPUPrimitives( blur_pass, 3, 1, 0, 0 );
                SDL_EndGPURenderPass( blur_pass );
            }
        }
    }

    SDL_GPUColorTargetInfo post_target{};
    post_target.texture = slot.color_tex;
    post_target.load_op = SDL_GPU_LOADOP_CLEAR;
    post_target.store_op = SDL_GPU_STOREOP_STORE;
    post_target.clear_color = { 0.0f, 0.0f, 0.0f, 1.0f };
    SDL_GPURenderPass *post_pass = SDL_BeginGPURenderPass( cmd, &post_target, 1, nullptr );
    SDL_BindGPUGraphicsPipeline( post_pass,
                                 bloom_ready ? g_ctx.post_bloom_pipeline : g_ctx.post_pipeline );
    std::array < SDL_GPUTextureSamplerBinding, 1 + BLOOM_LEVEL_COUNT > post_samplers{};
    post_samplers[0].texture = water_ready ? slot.water_tex : slot.hdr_tex;
    post_samplers[0].sampler = g_ctx.sampler;
    for( int level = 0; level < BLOOM_LEVEL_COUNT; ++level ) {
        post_samplers[level + 1].texture = slot.bloom_tex[level][0];
        post_samplers[level + 1].sampler = g_ctx.linear_sampler;
    }
    SDL_BindGPUFragmentSamplers( post_pass, 0, post_samplers.data(),
                                 bloom_ready ? 1 + BLOOM_LEVEL_COUNT : 1 );
    SDL_PushGPUFragmentUniformData( cmd, 0, &post_ub, sizeof( post_ub ) );
    SDL_DrawGPUPrimitives( post_pass, 3, 1, 0, 0 );
    SDL_EndGPURenderPass( post_pass );

    if( profile ) {
        g_profile.record_ms = profile_ms( record_begin, profile_ticks( true ) );
    }
    SDL_GPUFence *fence = SDL_SubmitGPUCommandBufferAndAcquireFence( cmd );
    if( !fence ) {
        static bool submit_logged = false;
        if( !submit_logged ) {
            submit_logged = true;
            write_status( "submit failed: " + std::string( SDL_GetError() ) );
        }
        DebugLog( D_ERROR, DC_ALL ) << "render3d: submit failed: " << SDL_GetError();
        slot.state = frame_slot_state::empty;
        slot.texture_owners.clear();
        g_recording_slot = nullptr;
        composite_latest_frame( renderer, dest );
        if( profile ) {
            g_profile.total_ms = profile_ms( total_begin, profile_ticks( true ) );
            g_profile.total_max_ms = g_profile.total_ms;
        }
        publish_profile( g_profile );
        return;
    }
    slot.fence = fence;
    slot.state = frame_slot_state::in_flight;
    g_recording_slot = nullptr;

    // Camera motion stays asynchronous. A non-captured frame (notably leaving
    // mouse look) is a final presentation: wait for its own submission so
    // the view cannot stop one completed frame behind the requested angle.
    poll_frame_slots();
    if( g_ctx.latest_ready < 0 || !g_mouse_captured ) {
        const Uint64 wait_begin = profile_ticks( profile );
        wait_for_frame_slot( slot_index );
        if( profile ) {
            g_profile.wait_ms += profile_ms( wait_begin, profile_ticks( true ) );
        }
    }

    const Uint64 composite_begin = profile_ticks( profile );
    const bool composited = composite_latest_frame( renderer, dest );
    if( profile ) {
        const Uint64 frame_end = profile_ticks( true );
        g_profile.composite_ms = profile_ms( composite_begin, frame_end );
        g_profile.total_ms = profile_ms( total_begin, frame_end );
    }
    publish_profile( g_profile );

    static bool first_draw_logged = false;
    if( !first_draw_logged && composited ) {
        first_draw_logged = true;
        write_status( "drawing: first frame composited, instances=" + std::to_string( count ) );
    }
}

} // namespace render3d

#endif // TILES
