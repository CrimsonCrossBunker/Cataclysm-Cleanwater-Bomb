#include "legacy_frontends/render3d/render3d_terrain_height.h"

#if defined(TILES)

#include <algorithm>
#include <cmath>
#include <cstring>
#include <limits>
#include <unordered_map>

#include "domains/game/worldfactory.h"
#include "domains/map/map.h"
#include "domains/systems/options.h"
#include "domains/worldgen/north_america_elevation.h"
#include "legacy_frontends/game.h"
#include "legacy_frontends/legacy_world_globals.h"
#include "legacy_frontends/render3d/render3d_instances.h"
#include "legacy_frontends/render3d/render3d_scene_uploads.h"
#include "session/multiplayer/mp_gamestate.h"

namespace render3d::detail
{

bool distant_terrain_enabled()
{
    return get_option<bool>( "RENDER3D_FAR_TERRAIN" ) && !cata_mp::is_session_active();
}

bool visual_effect_enabled( const std::string &option )
{
    return !get_option<bool>( "RENDER3D_DEBUG" ) || get_option<bool>( option );
}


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


bool terrain_height_enabled()
{
    return g_terrain_height.enabled && g_terrain_height.valid;
}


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

constexpr int TERRAIN_HEIGHT_OMT_SPAN_X = SEEX * 2;
constexpr int TERRAIN_HEIGHT_OMT_SPAN_Y = SEEY * 2;
constexpr int TERRAIN_HEIGHT_OMT_CORNERS_X = TERRAIN_HEIGHT_OMT_SPAN_X + 1;
constexpr int TERRAIN_HEIGHT_OMT_CORNERS_Y = TERRAIN_HEIGHT_OMT_SPAN_Y + 1;

struct terrain_height_omt {
    std::array<double, TERRAIN_HEIGHT_OMT_CORNERS_X *TERRAIN_HEIGHT_OMT_CORNERS_Y> metres {};
};

static std::unordered_map<point_abs_omt, terrain_height_omt> &terrain_height_omt_cache()
{
    static std::unordered_map<point_abs_omt, terrain_height_omt> cache;
    return cache;
}

static const terrain_height_omt &terrain_height_omt_block( const ccb::sim::WorldRuntime *const world,
        const point_abs_omt &tile )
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
    const double h00 = north_america::surface_elevation( world, start );
    const double h10 = north_america::surface_elevation( world,
                       start + point( TERRAIN_HEIGHT_OMT_SPAN_X, 0 ) );
    const double h01 = north_america::surface_elevation( world,
                       start + point( 0, TERRAIN_HEIGHT_OMT_SPAN_Y ) );
    const double h11 = north_america::surface_elevation( world,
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
    const WORLD *world = world_generator ? world_generator->current_world : nullptr;
    const ccb::sim::WorldRuntime *const runtime =
        here.world() != nullptr ? here.world() : ( g ? &g->runtime() : nullptr );
    const std::string dimension = g ? g->get_dimension_prefix().str() : std::string();
    const bool requested = get_option<bool>( "RENDER3D_TERRAIN_HEIGHT" ) &&
                           north_america::elevation_active( runtime );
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
    g_terrain_height.reference_m = north_america::surface_elevation( runtime, center_abs.xy() );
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
            const terrain_height_omt &block = terrain_height_omt_block( runtime, tile );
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
                                  const bool transport, const float water_depth )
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
                       const float r, const float g, const float b, const int rota4,
                       const bool ghost, const float saturation,
                       const bool memory, const bool lod,
                       const std::array<float, 4> &emission, const bool water,
                       const graded_surface *grade, const bool transport,
                       const float water_depth )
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



} // namespace render3d::detail

#endif // TILES
