#include "legacy_frontends/render25d/render25d_terrain_lod.h"

#if defined(TILES)

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstring>
#include <string_view>
#include <vector>

#include "domains/game/worldfactory.h"
#include "domains/map/map.h"
#include "domains/map/map_scale_constants.h"
#include "domains/systems/debug.h"
#include "domains/systems/overmapbuffer.h"
#include "domains/worldgen/north_america.h"
#include "domains/worldgen/north_america_elevation.h"
#include "domains/worldgen/omdata.h"
#include "legacy_frontends/game.h"
#include "legacy_frontends/legacy_world_globals.h"
#include "legacy_frontends/render25d/render25d_gpu.h"

namespace render25d::detail
{
namespace
{

constexpr float LOD_LEVEL_HEIGHT = 1.38f;
constexpr float LOD_VERT_SCALE = static_cast<float>( LOD_LEVEL_HEIGHT / north_america::floor_height_m );
constexpr int CHUNK_CELLS = 8;
constexpr int CHUNK_VERTS_SIDE = CHUNK_CELLS + 1;
constexpr std::size_t MAX_CACHED_CHUNKS = 2048;
constexpr int MAX_CHUNKS_BUILT_PER_FRAME = 4;
constexpr double MAX_BUILD_MS_PER_FRAME = 2.5;
constexpr int ORIGIN_RESET_DIST = 4096;

struct lod_ring_def {
    int step;
    int inner_dist;
    int outer_dist;
    float skirt_drop_m;
};

constexpr std::array<lod_ring_def, 3> LOD_RINGS = {{
        { 2, 0, 96, 1.5f },
        { 4, 96, 224, 3.5f },
        { 8, 224, 480, 8.0f },
    }
};

struct lod_terrain_uniforms {
    float view_proj[16];
    float grid_offset[4];
    float lod_origin[4];
};

std::uint64_t fnv_mix( std::uint64_t h, const std::uint64_t v ) noexcept
{
    h ^= v;
    h *= 1099511628211ULL;
    return h;
}

bool contains_sv( const std::string_view text, const std::string_view needle ) noexcept
{
    return text.find( needle ) != std::string_view::npos;
}

struct biome_sample {
    std::array<float, 3> rgb;
    float mat_flag;
};

struct chunk_biome_cache {
    point_abs_omt omt_min;
    int omt_w = 0;
    int omt_h = 0;
    std::vector<north_america::terrain> water;
    std::vector<oter_id> oters;

    void fill( const ccb::sim::WorldRuntime *runtime,
               const point_abs_omt &min_p, const point_abs_omt &max_p,
               const bool na_active ) {
        omt_min = min_p;
        omt_w = max_p.x() - min_p.x() + 1;
        omt_h = max_p.y() - min_p.y() + 1;
        if( na_active ) {
            water = north_america::cached_terrain_rect( runtime, min_p, omt_w, omt_h );
        } else {
            water.clear();
        }
        oters.resize( static_cast<std::size_t>( omt_w * omt_h ) );
        for( int dy = 0; dy < omt_h; ++dy ) {
            for( int dx = 0; dx < omt_w; ++dx ) {
                oters[static_cast<std::size_t>( dy * omt_w + dx )] =
                    overmap_buffer.ter_existing( tripoint_abs_omt( min_p + point( dx, dy ), 0 ) );
            }
        }
    }

    north_america::terrain water_at( const point_abs_omt &omt ) const noexcept {
        if( water.empty() ) {
            return north_america::terrain::land;
        }
        const int dx = std::clamp( omt.x() - omt_min.x(), 0, omt_w - 1 );
        const int dy = std::clamp( omt.y() - omt_min.y(), 0, omt_h - 1 );
        return water[static_cast<std::size_t>( dy * omt_w + dx )];
    }

    const oter_id &oter_at( const point_abs_omt &omt ) const noexcept {
        const int dx = std::clamp( omt.x() - omt_min.x(), 0, omt_w - 1 );
        const int dy = std::clamp( omt.y() - omt_min.y(), 0, omt_h - 1 );
        return oters[static_cast<std::size_t>( dy * omt_w + dx )];
    }
};

biome_sample classify_biome_color( const chunk_biome_cache &bc,
                                   const point_abs_omt &omt,
                                   const double elev_m,
                                   const north_america::terrain wk )
{
    if( wk == north_america::terrain::ocean ) {
        return { { 0.14f, 0.27f, 0.42f }, 0.86f };
    }
    if( wk == north_america::terrain::lake ) {
        return { { 0.18f, 0.31f, 0.43f }, 0.86f };
    }
    if( wk == north_america::terrain::river ) {
        return { { 0.17f, 0.34f, 0.40f }, 0.86f };
    }

    const std::string_view id = bc.oter_at( omt ).id().str();
    if( contains_sv( id, "ocean" ) || contains_sv( id, "sea" ) ||
        contains_sv( id, "lake" ) || contains_sv( id, "river" ) ||
        contains_sv( id, "pond" ) ) {
        return { { 0.17f, 0.31f, 0.42f }, 0.86f };
    }
    if( contains_sv( id, "forest" ) || contains_sv( id, "woods" ) ||
        contains_sv( id, "orchard" ) || contains_sv( id, "grove" ) ) {
        return { { 0.20f, 0.28f, 0.16f }, 0.82f };
    }
    if( contains_sv( id, "swamp" ) || contains_sv( id, "marsh" ) ||
        contains_sv( id, "bog" ) || contains_sv( id, "wetland" ) ) {
        return { { 0.24f, 0.26f, 0.18f }, 0.82f };
    }
    if( contains_sv( id, "road" ) || contains_sv( id, "highway" ) ||
        contains_sv( id, "bridge" ) || contains_sv( id, "street" ) ) {
        return { { 0.29f, 0.29f, 0.30f }, 0.82f };
    }
    if( contains_sv( id, "house" ) || contains_sv( id, "store" ) ||
        contains_sv( id, "shop" ) || contains_sv( id, "apt" ) ||
        contains_sv( id, "office" ) || contains_sv( id, "factory" ) ||
        contains_sv( id, "warehouse" ) || contains_sv( id, "garage" ) ||
        contains_sv( id, "hospital" ) || contains_sv( id, "school" ) ||
        contains_sv( id, "mall" ) || contains_sv( id, "plaza" ) ) {
        return { { 0.40f, 0.37f, 0.33f }, 0.82f };
    }
    if( contains_sv( id, "parking" ) || contains_sv( id, "urban" ) ||
        contains_sv( id, "concrete" ) || contains_sv( id, "plaza" ) ) {
        return { { 0.34f, 0.34f, 0.33f }, 0.82f };
    }

    // Natural field / meadow / highland / alpine blend by elevation metres.
    std::array<float, 3> grass{ 0.31f, 0.35f, 0.20f };
    if( elev_m > 900.0 ) {
        const float rock_t = static_cast<float>( std::clamp( ( elev_m - 900.0 ) / 900.0, 0.0, 1.0 ) );
        const std::array<float, 3> rock{ 0.39f, 0.36f, 0.33f };
        for( int i = 0; i < 3; ++i ) {
            grass[i] = grass[i] + ( rock[i] - grass[i] ) * rock_t;
        }
    }
    if( elev_m > 1800.0 ) {
        const float snow_t = static_cast<float>( std::clamp( ( elev_m - 1800.0 ) / 700.0, 0.0, 1.0 ) );
        const std::array<float, 3> snow{ 0.72f, 0.75f, 0.79f };
        for( int i = 0; i < 3; ++i ) {
            grass[i] = grass[i] + ( snow[i] - grass[i] ) * snow_t;
        }
    }
    return { grass, 0.82f };
}

double sample_lod_elev( const ccb::sim::WorldRuntime *runtime,
                        const point_abs_ms &p,
                        const int lod,
                        const bool elev_on,
                        const north_america::terrain wk )
{
    if( !elev_on ) {
        return 0.0;
    }
    if( lod >= 1 ) {
        if( wk == north_america::terrain::ocean ) {
            return 0.0;
        }
        return north_america::dem_elevation( p ).value_or( 0.0 );
    }
    return north_america::surface_elevation( runtime, p );
}

void push_skirt_edge( lod_chunk_data &chunk,
                      const std::uint32_t i0,
                      const std::uint32_t i1,
                      const float drop_m,
                      const std::array<float, 3> &normal )
{
    const lod_terrain_vertex v0 = chunk.verts[i0];
    const lod_terrain_vertex v1 = chunk.verts[i1];
    lod_terrain_vertex b0 = v0;
    lod_terrain_vertex b1 = v1;
    b0.pos[1] -= drop_m;
    b1.pos[1] -= drop_m;
    b0.normal[0] = b1.normal[0] = normal[0];
    b0.normal[1] = b1.normal[1] = normal[1];
    b0.normal[2] = b1.normal[2] = normal[2];
    for( int c = 0; c < 3; ++c ) {
        b0.color_mat[c] *= 0.74f;
        b1.color_mat[c] *= 0.74f;
    }
    lod_terrain_vertex t0 = v0;
    lod_terrain_vertex t1 = v1;
    t0.normal[0] = t1.normal[0] = normal[0];
    t0.normal[1] = t1.normal[1] = normal[1];
    t0.normal[2] = t1.normal[2] = normal[2];
    for( int c = 0; c < 3; ++c ) {
        t0.color_mat[c] *= 0.82f;
        t1.color_mat[c] *= 0.82f;
    }
    const Uint32 base = static_cast<Uint32>( chunk.verts.size() );
    chunk.verts.push_back( t0 );
    chunk.verts.push_back( t1 );
    chunk.verts.push_back( b1 );
    chunk.verts.push_back( b0 );
    chunk.indices.push_back( base );
    chunk.indices.push_back( base + 1 );
    chunk.indices.push_back( base + 2 );
    chunk.indices.push_back( base );
    chunk.indices.push_back( base + 2 );
    chunk.indices.push_back( base + 3 );
}

lod_chunk_data build_lod_chunk( const lod_terrain_state &st,
                                const ccb::sim::WorldRuntime *runtime,
                                const lod_chunk_key &key,
                                const bool elev_on,
                                const bool na_active )
{
    const lod_ring_def &ring = LOD_RINGS[static_cast<std::size_t>( key.lod )];
    const int step = ring.step;
    const int chunk_span = CHUNK_CELLS * step;
    const int base_rx = key.cx * chunk_span;
    const int base_ry = key.cy * chunk_span;

    std::array<double, CHUNK_VERTS_SIDE *CHUNK_VERTS_SIDE> elev{};
    lod_chunk_data chunk;
    chunk.verts.reserve( CHUNK_VERTS_SIDE * CHUNK_VERTS_SIDE + 4 * CHUNK_CELLS * 4 );
    chunk.indices.reserve( CHUNK_CELLS * CHUNK_CELLS * 6 + 4 * CHUNK_CELLS * 6 );

    const point_abs_omt omt_min = project_to<coords::omt>(
                                      point_abs_ms( st.cache_origin_x + base_rx, st.cache_origin_y + base_ry ) );
    const point_abs_omt omt_max = project_to<coords::omt>(
                                      point_abs_ms( st.cache_origin_x + base_rx + chunk_span,
                                              st.cache_origin_y + base_ry + chunk_span ) );
    chunk_biome_cache bc;
    bc.fill( runtime, omt_min, omt_max, na_active );

    for( int vy = 0; vy < CHUNK_VERTS_SIDE; ++vy ) {
        for( int vx = 0; vx < CHUNK_VERTS_SIDE; ++vx ) {
            const int rx = base_rx + vx * step;
            const int ry = base_ry + vy * step;
            const point_abs_ms abs_p( st.cache_origin_x + rx, st.cache_origin_y + ry );
            const point_abs_omt omt = project_to<coords::omt>( abs_p );
            const north_america::terrain wk = bc.water_at( omt );
            const double em = sample_lod_elev( runtime, abs_p, key.lod, elev_on, wk );
            elev[static_cast<std::size_t>( vy * CHUNK_VERTS_SIDE + vx )] = em;
            const biome_sample bm = classify_biome_color( bc, omt, em, wk );
            lod_terrain_vertex v{};
            v.pos[0] = static_cast<float>( rx );
            v.pos[1] = static_cast<float>( em );
            v.pos[2] = static_cast<float>( ry );
            v.normal[0] = 0.0f;
            v.normal[1] = 1.0f;
            v.normal[2] = 0.0f;
            v.color_mat[0] = bm.rgb[0];
            v.color_mat[1] = bm.rgb[1];
            v.color_mat[2] = bm.rgb[2];
            v.color_mat[3] = bm.mat_flag;
            chunk.verts.push_back( v );
        }
    }

    // Compute smooth surface normals using scaled vertical height for crisp slope shading.
    for( int vy = 0; vy < CHUNK_VERTS_SIDE; ++vy ) {
        for( int vx = 0; vx < CHUNK_VERTS_SIDE; ++vx ) {
            const int x0 = std::max( vx - 1, 0 );
            const int x1 = std::min( vx + 1, CHUNK_VERTS_SIDE - 1 );
            const int y0 = std::max( vy - 1, 0 );
            const int y1 = std::min( vy + 1, CHUNK_VERTS_SIDE - 1 );
            const float dx_span = static_cast<float>( std::max( ( x1 - x0 ) * step, 1 ) );
            const float dz_span = static_cast<float>( std::max( ( y1 - y0 ) * step, 1 ) );
            const double hx0 = elev[static_cast<std::size_t>( vy * CHUNK_VERTS_SIDE + x0 )];
            const double hx1 = elev[static_cast<std::size_t>( vy * CHUNK_VERTS_SIDE + x1 )];
            const double hz0 = elev[static_cast<std::size_t>( y0 * CHUNK_VERTS_SIDE + vx )];
            const double hz1 = elev[static_cast<std::size_t>( y1 * CHUNK_VERTS_SIDE + vx )];
            const float sx = static_cast<float>( ( hx1 - hx0 ) * LOD_VERT_SCALE ) / dx_span;
            const float sz = static_cast<float>( ( hz1 - hz0 ) * LOD_VERT_SCALE ) / dz_span;
            const float nx = -sx;
            const float ny = 1.0f;
            const float nz = -sz;
            const float len = std::sqrt( nx * nx + ny * ny + nz * nz );
            lod_terrain_vertex &v = chunk.verts[static_cast<std::size_t>( vy * CHUNK_VERTS_SIDE + vx )];
            v.normal[0] = nx / len;
            v.normal[1] = ny / len;
            v.normal[2] = nz / len;
        }
    }

    for( int cy = 0; cy < CHUNK_CELLS; ++cy ) {
        for( int cx = 0; cx < CHUNK_CELLS; ++cx ) {
            const Uint32 i00 = static_cast<Uint32>( cy * CHUNK_VERTS_SIDE + cx );
            const Uint32 i10 = i00 + 1;
            const Uint32 i01 = i00 + CHUNK_VERTS_SIDE;
            const Uint32 i11 = i01 + 1;
            chunk.indices.push_back( i00 );
            chunk.indices.push_back( i10 );
            chunk.indices.push_back( i11 );
            chunk.indices.push_back( i00 );
            chunk.indices.push_back( i11 );
            chunk.indices.push_back( i01 );
        }
    }

    // Outer edge skirts prevent T-junction cracks between adjacent LOD rings.
    const float drop = ring.skirt_drop_m;
    for( int i = 0; i < CHUNK_CELLS; ++i ) {
        push_skirt_edge( chunk, static_cast<Uint32>( i ), static_cast<Uint32>( i + 1 ),
                         drop, { 0.0f, 0.0f, -1.0f } );
        const Uint32 s_base = static_cast<Uint32>( CHUNK_CELLS * CHUNK_VERTS_SIDE );
        push_skirt_edge( chunk, s_base + static_cast<Uint32>( i + 1 ),
                         s_base + static_cast<Uint32>( i ), drop, { 0.0f, 0.0f, 1.0f } );
        push_skirt_edge( chunk, static_cast<Uint32>( ( i + 1 ) * CHUNK_VERTS_SIDE ),
                         static_cast<Uint32>( i * CHUNK_VERTS_SIDE ), drop, { -1.0f, 0.0f, 0.0f } );
        push_skirt_edge( chunk, static_cast<Uint32>( i * CHUNK_VERTS_SIDE + CHUNK_CELLS ),
                         static_cast<Uint32>( ( i + 1 ) * CHUNK_VERTS_SIDE + CHUNK_CELLS ),
                         drop, { 1.0f, 0.0f, 0.0f } );
    }
    return chunk;
}

bool ensure_lod_buffers( context_25d &ctx, const std::size_t vb_bytes, const std::size_t ib_bytes )
{
    lod_terrain_state &st = ctx.lod_terrain;
    const std::size_t total_tb = vb_bytes + ib_bytes;
    if( st.vb && st.ib && st.tb &&
        vb_bytes <= st.vb_capacity && ib_bytes <= st.ib_capacity && total_tb <= st.tb_capacity ) {
        return true;
    }
    SDL_WaitForGPUIdle( ctx.device );
    if( vb_bytes > st.vb_capacity || !st.vb ) {
        if( st.vb ) {
            SDL_ReleaseGPUBuffer( ctx.device, st.vb );
        }
        st.vb_capacity = std::max<std::size_t>( vb_bytes * 2, 256 * 1024 );
        SDL_GPUBufferCreateInfo bi{};
        bi.usage = SDL_GPU_BUFFERUSAGE_VERTEX;
        bi.size = static_cast<Uint32>( st.vb_capacity );
        st.vb = SDL_CreateGPUBuffer( ctx.device, &bi );
    }
    if( ib_bytes > st.ib_capacity || !st.ib ) {
        if( st.ib ) {
            SDL_ReleaseGPUBuffer( ctx.device, st.ib );
        }
        st.ib_capacity = std::max<std::size_t>( ib_bytes * 2, 128 * 1024 );
        SDL_GPUBufferCreateInfo bi{};
        bi.usage = SDL_GPU_BUFFERUSAGE_INDEX;
        bi.size = static_cast<Uint32>( st.ib_capacity );
        st.ib = SDL_CreateGPUBuffer( ctx.device, &bi );
    }
    if( total_tb > st.tb_capacity || !st.tb ) {
        if( st.tb ) {
            SDL_ReleaseGPUTransferBuffer( ctx.device, st.tb );
        }
        st.tb_capacity = std::max<std::size_t>( total_tb * 2, 384 * 1024 );
        SDL_GPUTransferBufferCreateInfo tbi{};
        tbi.usage = SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD;
        tbi.size = static_cast<Uint32>( st.tb_capacity );
        st.tb = SDL_CreateGPUTransferBuffer( ctx.device, &tbi );
    }
    return st.vb && st.ib && st.tb;
}

int floor_div( const int a, const int b ) noexcept
{
    const int q = a / b;
    const int r = a % b;
    return ( r != 0 && ( r < 0 ) != ( b < 0 ) ) ? ( q - 1 ) : q;
}

void reset_lod_cache( lod_terrain_state &st, const WORLD *world,
                      const std::string &dim, const int ox, const int oy )
{
    st.chunks.clear();
    st.lru.clear();
    st.pending_verts.clear();
    st.pending_indices.clear();
    st.pending_upload = false;
    st.world = world;
    st.dimension = dim;
    st.cache_origin_x = ox;
    st.cache_origin_y = oy;
    st.origin_valid = true;
    st.last_upload_hash = 0;
    st.index_count = 0;
}

void evict_lru_if_needed( lod_terrain_state &st, const std::size_t cap )
{
    while( st.chunks.size() >= cap && !st.lru.empty() ) {
        const lod_chunk_key oldest = st.lru.front();
        st.lru.pop_front();
        st.chunks.erase( oldest );
    }
}

void append_visible_chunk( const lod_chunk_data &chunk, const int base_rx, const int base_ry,
                           const int step, const bool has_cut,
                           const int cut_min_x, const int cut_min_y,
                           const int cut_max_x, const int cut_max_y,
                           std::vector<lod_terrain_vertex> &all_verts,
                           std::vector<Uint32> &all_indices )
{
    const Uint32 v_base = static_cast<Uint32>( all_verts.size() );
    all_verts.insert( all_verts.end(), chunk.verts.begin(), chunk.verts.end() );
    const std::size_t grid_idx_count = CHUNK_CELLS * CHUNK_CELLS * 6;
    if( !has_cut ) {
        for( const Uint32 idx : chunk.indices ) {
            all_indices.push_back( v_base + idx );
        }
        return;
    }
    for( int cy = 0; cy < CHUNK_CELLS; ++cy ) {
        const int y0 = base_ry + cy * step;
        const int y1 = y0 + step;
        for( int cx = 0; cx < CHUNK_CELLS; ++cx ) {
            const int x0 = base_rx + cx * step;
            const int x1 = x0 + step;
            const bool inside_near = x0 >= cut_min_x && x1 <= cut_max_x &&
                                     y0 >= cut_min_y && y1 <= cut_max_y;
            if( inside_near ) {
                continue;
            }
            const std::size_t off = static_cast<std::size_t>( ( cy * CHUNK_CELLS + cx ) * 6 );
            for( std::size_t k = 0; k < 6; ++k ) {
                all_indices.push_back( v_base + chunk.indices[off + k] );
            }
        }
    }
    for( std::size_t k = grid_idx_count; k < chunk.indices.size(); ++k ) {
        all_indices.push_back( v_base + chunk.indices[k] );
    }
}

struct cand_chunk {
    lod_chunk_key key;
    int dist_sq;
};

std::vector<cand_chunk> collect_visible_lod_chunks( const int cam_rx, const int cam_ry,
        const int cut_min_x, const int cut_min_y, const int cut_max_x, const int cut_max_y )
{
    std::vector<cand_chunk> visible;
    visible.reserve( 256 );
    for( int lod = 0; lod < static_cast<int>( LOD_RINGS.size() ); ++lod ) {
        const lod_ring_def &ring = LOD_RINGS[static_cast<std::size_t>( lod )];
        const int span = CHUNK_CELLS * ring.step;
        const int min_cx = floor_div( cam_rx - ring.outer_dist, span );
        const int max_cx = floor_div( cam_rx + ring.outer_dist, span );
        const int min_cy = floor_div( cam_ry - ring.outer_dist, span );
        const int max_cy = floor_div( cam_ry + ring.outer_dist, span );
        for( int cy = min_cy; cy <= max_cy; ++cy ) {
            for( int cx = min_cx; cx <= max_cx; ++cx ) {
                const int dx = ( cx * span + span / 2 ) - cam_rx;
                const int dy = ( cy * span + span / 2 ) - cam_ry;
                const int cheb = std::max( std::abs( dx ), std::abs( dy ) );
                if( cheb > ring.outer_dist + span / 2 || ( lod > 0 && cheb < ring.inner_dist ) ) {
                    continue;
                }
                const int x0 = cx * span;
                const int y0 = cy * span;
                if( lod == 0 && x0 >= cut_min_x && x0 + span <= cut_max_x &&
                    y0 >= cut_min_y && y0 + span <= cut_max_y ) {
                    continue;
                }
                visible.push_back( { { lod, cx, cy }, dx * dx + dy * dy } );
            }
        }
    }
    std::sort( visible.begin(), visible.end(), []( const cand_chunk & a, const cand_chunk & b ) {
        return a.dist_sq < b.dist_sq;
    } );
    return visible;
}

bool upload_lod_mesh_buffers( context_25d &ctx, SDL_GPUCommandBuffer *cmd,
                              const std::vector<lod_terrain_vertex> &all_verts,
                              const std::vector<Uint32> &all_indices )
{
    lod_terrain_state &st = ctx.lod_terrain;
    const std::size_t vb_bytes = all_verts.size() * sizeof( lod_terrain_vertex );
    const std::size_t ib_bytes = all_indices.size() * sizeof( Uint32 );
    if( !ensure_lod_buffers( ctx, vb_bytes, ib_bytes ) ) {
        return false;
    }
    void *mapped = SDL_MapGPUTransferBuffer( ctx.device, st.tb, true );
    if( !mapped ) {
        return false;
    }
    std::memcpy( mapped, all_verts.data(), vb_bytes );
    std::memcpy( static_cast<std::uint8_t *>( mapped ) + vb_bytes, all_indices.data(), ib_bytes );
    SDL_UnmapGPUTransferBuffer( ctx.device, st.tb );

    SDL_GPUCopyPass *copy = SDL_BeginGPUCopyPass( cmd );
    if( !copy ) {
        return false;
    }
    SDL_GPUTransferBufferLocation vsrc{ st.tb, 0 };
    SDL_GPUBufferRegion vdst{ st.vb, 0, static_cast<Uint32>( vb_bytes ) };
    SDL_UploadToGPUBuffer( copy, &vsrc, &vdst, true );
    SDL_GPUTransferBufferLocation isrc{ st.tb, static_cast<Uint32>( vb_bytes ) };
    SDL_GPUBufferRegion idst{ st.ib, 0, static_cast<Uint32>( ib_bytes ) };
    SDL_UploadToGPUBuffer( copy, &isrc, &idst, true );
    SDL_EndGPUCopyPass( copy );
    return true;
}

} // namespace

bool ensure_lod_terrain_pipeline( context_25d &ctx )
{
    lod_terrain_state &st = ctx.lod_terrain;
    if( st.pipeline ) {
        return true;
    }
    SDL_GPUShader *vs = load_shader( ctx.device, "r25d_lod_terrain.vert",
                                     SDL_GPU_SHADERSTAGE_VERTEX, 1, 0 );
    SDL_GPUShader *fs = load_shader( ctx.device, "r25d_lod_terrain.frag",
                                     SDL_GPU_SHADERSTAGE_FRAGMENT, 0, 0 );
    if( !vs || !fs ) {
        if( vs ) {
            SDL_ReleaseGPUShader( ctx.device, vs );
        }
        if( fs ) {
            SDL_ReleaseGPUShader( ctx.device, fs );
        }
        return false;
    }

    SDL_GPUVertexBufferDescription vb_desc{ 0, sizeof( lod_terrain_vertex ),
                                            SDL_GPU_VERTEXINPUTRATE_VERTEX, 0 };
    SDL_GPUVertexAttribute attrs[3]{};
    attrs[0] = { 0, 0, SDL_GPU_VERTEXELEMENTFORMAT_FLOAT3, 0 };
    attrs[1] = { 1, 0, SDL_GPU_VERTEXELEMENTFORMAT_FLOAT3, 12 };
    attrs[2] = { 2, 0, SDL_GPU_VERTEXELEMENTFORMAT_FLOAT4, 24 };

    SDL_GPUColorTargetDescription rt[4]{};
    rt[0].format = SDL_GPU_TEXTUREFORMAT_R16G16B16A16_FLOAT;
    rt[1].format = SDL_GPU_TEXTUREFORMAT_R16G16B16A16_FLOAT;
    rt[2].format = SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM;
    rt[3].format = SDL_GPU_TEXTUREFORMAT_R16G16B16A16_FLOAT;

    SDL_GPUGraphicsPipelineCreateInfo pi{};
    pi.vertex_shader = vs;
    pi.fragment_shader = fs;
    pi.primitive_type = SDL_GPU_PRIMITIVETYPE_TRIANGLELIST;
    pi.vertex_input_state = { &vb_desc, 1, attrs, 3 };
    pi.rasterizer_state.fill_mode = SDL_GPU_FILLMODE_FILL;
    pi.rasterizer_state.cull_mode = SDL_GPU_CULLMODE_NONE;
    pi.depth_stencil_state.enable_depth_test = true;
    pi.depth_stencil_state.enable_depth_write = true;
    pi.depth_stencil_state.compare_op = SDL_GPU_COMPAREOP_LESS_OR_EQUAL;
    pi.target_info.color_target_descriptions = rt;
    pi.target_info.num_color_targets = 4;
    pi.target_info.depth_stencil_format = SDL_GPU_TEXTUREFORMAT_D32_FLOAT;
    pi.target_info.has_depth_stencil_target = true;
    st.pipeline = SDL_CreateGPUGraphicsPipeline( ctx.device, &pi );

    SDL_ReleaseGPUShader( ctx.device, vs );
    SDL_ReleaseGPUShader( ctx.device, fs );
    if( !st.pipeline ) {
        DebugLog( D_ERROR, DC_ALL ) << "render25d: LOD terrain pipeline failed: "
                                    << SDL_GetError();
        return false;
    }
    return true;
}

bool prepare_lod_terrain( context_25d &ctx, const camera_3d_state &cam )
{
    lod_terrain_state &st = ctx.lod_terrain;
    st.active_this_frame = cam.hd2d_enabled && ctx.frame.far_terrain_active && st.pipeline != nullptr;
    st.pending_upload = false;
    if( !st.active_this_frame ) {
        return true;
    }

    const WORLD *world = world_generator ? world_generator->current_world : nullptr;
    const std::string dim = g ? g->get_dimension_prefix().str() : std::string();
    const map &here = get_map();
    const ccb::sim::WorldRuntime *const runtime =
        here.world() != nullptr ? here.world() : ( g ? &g->runtime() : nullptr );
    const bool elev_on = north_america::elevation_active( runtime );
    const bool na_active = north_america::active( runtime );

    if( !st.origin_valid || world != st.world || dim != st.dimension || elev_on != st.last_elev_on ||
        std::abs( ctx.frame.cam_abs_x - st.cache_origin_x ) > ORIGIN_RESET_DIST ||
        std::abs( ctx.frame.cam_abs_y - st.cache_origin_y ) > ORIGIN_RESET_DIST ) {
        reset_lod_cache( st, world, dim, ctx.frame.cam_abs_x, ctx.frame.cam_abs_y );
        st.last_elev_on = elev_on;
    }

    const int cam_rx = ctx.frame.cam_abs_x - st.cache_origin_x;
    const int cam_ry = ctx.frame.cam_abs_y - st.cache_origin_y;
    const int cut_min_x = ( ctx.frame.abs_origin_x - st.cache_origin_x ) + 1;
    const int cut_min_y = ( ctx.frame.abs_origin_y - st.cache_origin_y ) + 1;
    const int cut_max_x = cut_min_x + std::max( ctx.frame.grid_w - 2, 0 );
    const int cut_max_y = cut_min_y + std::max( ctx.frame.grid_h - 2, 0 );
    const std::vector<cand_chunk> visible = collect_visible_lod_chunks(
            cam_rx, cam_ry, cut_min_x, cut_min_y, cut_max_x, cut_max_y );

    const auto t_start = std::chrono::steady_clock::now();
    int built = 0;
    std::uint64_t vis_hash = 14695981039346656037ULL;
    vis_hash = fnv_mix( vis_hash, static_cast<std::uint64_t>( cut_min_x ) );
    vis_hash = fnv_mix( vis_hash, static_cast<std::uint64_t>( cut_min_y ) );
    vis_hash = fnv_mix( vis_hash, static_cast<std::uint64_t>( cut_max_x ) );
    vis_hash = fnv_mix( vis_hash, static_cast<std::uint64_t>( cut_max_y ) );

    std::vector<lod_chunk_key> ready;
    ready.reserve( visible.size() );
    for( const cand_chunk &c : visible ) {
        auto it = st.chunks.find( c.key );
        if( it == st.chunks.end() ) {
            const double elapsed_ms = std::chrono::duration<double, std::milli>(
                                          std::chrono::steady_clock::now() - t_start ).count();
            if( built >= MAX_CHUNKS_BUILT_PER_FRAME || elapsed_ms >= MAX_BUILD_MS_PER_FRAME ) {
                continue;
            }
            evict_lru_if_needed( st, std::max( MAX_CACHED_CHUNKS, visible.size() + 64 ) );
            lod_chunk_data data = build_lod_chunk( st, runtime, c.key, elev_on, na_active );
            st.lru.push_back( c.key );
            data.lru_it = std::prev( st.lru.end() );
            it = st.chunks.emplace( c.key, std::move( data ) ).first;
            ++built;
        } else {
            st.lru.splice( st.lru.end(), st.lru, it->second.lru_it );
        }
        ready.push_back( c.key );
        vis_hash = fnv_mix( vis_hash, static_cast<std::uint64_t>( c.key.lod ) );
        vis_hash = fnv_mix( vis_hash, static_cast<std::uint64_t>( c.key.cx ) );
        vis_hash = fnv_mix( vis_hash, static_cast<std::uint64_t>( c.key.cy ) );
    }

    if( vis_hash == st.last_upload_hash && st.index_count > 0 ) {
        return true;
    }

    st.pending_verts.clear();
    st.pending_indices.clear();
    st.pending_verts.reserve( ready.size() * CHUNK_VERTS_SIDE * CHUNK_VERTS_SIDE );
    st.pending_indices.reserve( ready.size() * CHUNK_CELLS * CHUNK_CELLS * 6 );
    for( const lod_chunk_key &k : ready ) {
        const auto it = st.chunks.find( k );
        if( it == st.chunks.end() ) {
            continue;
        }
        const lod_chunk_data &chunk = it->second;
        const int step = LOD_RINGS[static_cast<std::size_t>( k.lod )].step;
        const int span = CHUNK_CELLS * step;
        append_visible_chunk( chunk, k.cx * span, k.cy * span, step, k.lod == 0,
                              cut_min_x, cut_min_y, cut_max_x, cut_max_y,
                              st.pending_verts, st.pending_indices );
    }
    if( !st.pending_indices.empty() &&
        !ensure_lod_buffers( ctx, st.pending_verts.size() * sizeof( lod_terrain_vertex ),
                             st.pending_indices.size() * sizeof( Uint32 ) ) ) {
        return false;
    }
    st.pending_upload = !st.pending_indices.empty();
    st.index_count = static_cast<Uint32>( st.pending_indices.size() );
    st.last_upload_hash = vis_hash;
    st.last_cut_min_x = cut_min_x;
    st.last_cut_min_y = cut_min_y;
    st.last_cut_max_x = cut_max_x;
    st.last_cut_max_y = cut_max_y;
    return true;
}

bool upload_lod_terrain( context_25d &ctx, SDL_GPUCommandBuffer *cmd )
{
    lod_terrain_state &st = ctx.lod_terrain;
    if( !st.active_this_frame || !st.pending_upload || st.pending_indices.empty() ) {
        return true;
    }
    const bool ok = upload_lod_mesh_buffers( ctx, cmd, st.pending_verts, st.pending_indices );
    st.pending_upload = false;
    return ok;
}

void draw_lod_terrain_mrt_pass( SDL_GPURenderPass *pass, context_25d &ctx,
                                SDL_GPUCommandBuffer *cmd, const camera_3d_state &cam )
{
    lod_terrain_state &st = ctx.lod_terrain;
    if( !st.active_this_frame || !st.pipeline || !st.vb || !st.ib || st.index_count == 0 ) {
        return;
    }
    lod_terrain_uniforms ubo{};
    std::memcpy( ubo.view_proj, cam.view_proj.data(), sizeof( ubo.view_proj ) );
    ubo.grid_offset[0] = cam.grid_offset_x;
    ubo.grid_offset[1] = cam.grid_offset_y;
    ubo.grid_offset[2] = cam.focus_depth;
    ubo.grid_offset[3] = 0.0f;
    ubo.lod_origin[0] = static_cast<float>( st.cache_origin_x - ctx.frame.cam_abs_x );
    ubo.lod_origin[1] = static_cast<float>( -ctx.frame.terrain_ref_m );
    ubo.lod_origin[2] = static_cast<float>( st.cache_origin_y - ctx.frame.cam_abs_y );
    ubo.lod_origin[3] = LOD_VERT_SCALE;

    SDL_BindGPUGraphicsPipeline( pass, st.pipeline );
    SDL_PushGPUVertexUniformData( cmd, 0, &ubo, sizeof( ubo ) );
    SDL_GPUBufferBinding vbb{ st.vb, 0 };
    SDL_GPUBufferBinding ibb{ st.ib, 0 };
    SDL_BindGPUVertexBuffers( pass, 0, &vbb, 1 );
    SDL_BindGPUIndexBuffer( pass, &ibb, SDL_GPU_INDEXELEMENTSIZE_32BIT );
    SDL_DrawGPUIndexedPrimitives( pass, st.index_count, 1, 0, 0, 0 );
}

void release_lod_terrain( context_25d &ctx )
{
    lod_terrain_state &st = ctx.lod_terrain;
    if( ctx.device ) {
        if( st.pipeline ) {
            SDL_ReleaseGPUGraphicsPipeline( ctx.device, st.pipeline );
        }
        if( st.vb ) {
            SDL_ReleaseGPUBuffer( ctx.device, st.vb );
        }
        if( st.ib ) {
            SDL_ReleaseGPUBuffer( ctx.device, st.ib );
        }
        if( st.tb ) {
            SDL_ReleaseGPUTransferBuffer( ctx.device, st.tb );
        }
    }
    st = lod_terrain_state{};
}

} // namespace render25d::detail

#endif // TILES
