#include "legacy_frontends/render25d/render25d_terrain_lod.h"

#if defined(TILES)

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstring>
#include <vector>

#include "domains/systems/debug.h"
#include "legacy_frontends/render25d/render25d_gpu.h"
#include "legacy_frontends/render25d/render25d_mesh.h"

namespace render25d::detail
{
namespace
{

constexpr float LOD_LEVEL_HEIGHT = 1.38f;
constexpr float LOD_VERT_SCALE = LOD_LEVEL_HEIGHT / 4.0f;
constexpr int CHUNK_CELLS = 8;
constexpr int CHUNK_VERTS_SIDE = CHUNK_CELLS + 1;
constexpr int OMT_SPAN = 24;
constexpr std::size_t MAX_CACHED_CHUNKS = 1536;
constexpr int MAX_CHUNKS_BUILT_PER_FRAME = 240;
constexpr double MAX_BUILD_MS_PER_FRAME = 12.0;

struct lod_ring_def {
    int step;
    int inner_dist;
    int outer_dist;
    float skirt_drop_m;
};

constexpr std::array<lod_ring_def, 6> LOD_RINGS = {{
        {   4,    0,  128,   2.0f },
        {   8,  128,  256,   4.5f },
        {  16,  256,  512,  10.0f },
        {  32,  512, 1280,  26.0f },
        {  64, 1280, 2816,  60.0f },
        { 128, 2816, 6144, 130.0f },
    }
};

struct lod_terrain_uniforms {
    float view_proj[16];
    float grid_offset[4];
    float lod_origin[4];
    float world_meta[4];
};

std::uint64_t fnv_mix( std::uint64_t h, const std::uint64_t v ) noexcept
{
    h ^= v;
    h *= 1099511628211ULL;
    return h;
}

int floor_div( const int a, const int b ) noexcept
{
    const int q = a / b;
    const int r = a % b;
    return ( r != 0 && ( r < 0 ) != ( b < 0 ) ) ? ( q - 1 ) : q;
}

struct biome_sample {
    std::array<float, 3> rgb;
    float mat_flag;
};

double sample_atlas_elev( const lod_world_atlas &atlas, const int abs_x, const int abs_y ) noexcept
{
    if( !atlas.elev_active || atlas.elev_m.empty() || atlas.elev_w <= 1 || atlas.elev_h <= 1 ) {
        return 0.0;
    }
    const float fx = static_cast<float>( abs_x - atlas.elev_origin_x ) / static_cast<float>( atlas.elev_step );
    const float fy = static_cast<float>( abs_y - atlas.elev_origin_y ) / static_cast<float>( atlas.elev_step );
    const float cx = std::clamp( fx, 0.0f, static_cast<float>( atlas.elev_w - 1 ) );
    const float cy = std::clamp( fy, 0.0f, static_cast<float>( atlas.elev_h - 1 ) );
    const int x0 = std::min( static_cast<int>( cx ), atlas.elev_w - 2 );
    const int y0 = std::min( static_cast<int>( cy ), atlas.elev_h - 2 );
    const float tx = cx - static_cast<float>( x0 );
    const float ty = cy - static_cast<float>( y0 );
    const auto at = [&]( const int x, const int y ) -> float {
        return atlas.elev_m[static_cast<std::size_t>( y * atlas.elev_w + x )];
    };
    const float top = at( x0, y0 ) + ( at( x0 + 1, y0 ) - at( x0, y0 ) ) * tx;
    const float bot = at( x0, y0 + 1 ) + ( at( x0 + 1, y0 + 1 ) - at( x0, y0 + 1 ) ) * tx;
    return static_cast<double>( top + ( bot - top ) * ty );
}

double hash2d( const double ix, const double iy ) noexcept
{
    double p = std::sin( ix * 127.1 + iy * 311.7 ) * 43758.5453123;
    return p - std::floor( p );
}

double vnoise2d( const double x, const double y ) noexcept
{
    const double ix = std::floor( x );
    const double iy = std::floor( y );
    double fx = x - ix;
    double fy = y - iy;
    fx = fx * fx * ( 3.0 - 2.0 * fx );
    fy = fy * fy * ( 3.0 - 2.0 * fy );
    const double a = hash2d( ix, iy );
    const double b = hash2d( ix + 1.0, iy );
    const double c = hash2d( ix, iy + 1.0 );
    const double d = hash2d( ix + 1.0, iy + 1.0 );
    return ( a + ( b - a ) * fx ) + ( ( c - a ) + ( a - b - c + d ) * fx ) * fy;
}

double ridged_alpine_fbm( const double ax, const double ay ) noexcept
{
    static constexpr std::array<double, 4> PERIODS = { 1400.0, 620.0, 260.0, 115.0 };
    static constexpr std::array<double, 4> WEIGHTS = { 0.48, 0.28, 0.15, 0.09 };
    double sum = 0.0;
    for( std::size_t i = 0; i < 4; ++i ) {
        const double inv = 1.0 / PERIODS[i];
        const double n = vnoise2d( ax * inv + static_cast<double>( i ) * 17.3,
                                   ay * inv - static_cast<double>( i ) * 11.7 );
        double r = 1.0 - std::abs( 2.0 * n - 1.0 );
        r *= r;
        sum += r * WEIGHTS[i];
    }
    return sum - 0.34;
}

double sample_dem_slope( const lod_world_atlas &atlas, const int ax, const int ay ) noexcept
{
    const double ex0 = sample_atlas_elev( atlas, ax - 96, ay );
    const double ex1 = sample_atlas_elev( atlas, ax + 96, ay );
    const double ey0 = sample_atlas_elev( atlas, ax, ay - 96 );
    const double ey1 = sample_atlas_elev( atlas, ax, ay + 96 );
    return std::hypot( ex1 - ex0, ey1 - ey0 ) / 192.0;
}

std::array<float, 3> biome_rgb_for_code( const std::uint8_t b ) noexcept
{
    switch( b ) {
        case 1:
            return { 0.11f, 0.22f, 0.36f };
        case 2:
            return { 0.14f, 0.28f, 0.40f };
        case 3:
            return { 0.15f, 0.31f, 0.39f };
        case 4:
            return { 0.18f, 0.25f, 0.14f };
        case 5:
            return { 0.21f, 0.24f, 0.16f };
        case 6:
            return { 0.13f, 0.13f, 0.14f };
        case 7:
            return { 0.25f, 0.29f, 0.17f };
        case 8:
            return { 0.30f, 0.30f, 0.31f };
        case 9:
        case 10:
            return { 0.27f, 0.27f, 0.28f };
        default:
            return { 0.27f, 0.31f, 0.17f };
    }
}

bool is_natural_biome( const std::uint8_t b ) noexcept
{
    return b == 0 || b == 4 || b == 5;
}

std::uint32_t hash_omt( const int x, const int y, const std::uint32_t salt ) noexcept
{
    std::uint32_t h = static_cast<std::uint32_t>( x ) * 374761393u +
                      static_cast<std::uint32_t>( y ) * 668265263u +
                      salt * 2147483647u;
    h = ( h ^ ( h >> 13 ) ) * 1274126177u;
    return h ^ ( h >> 16 );
}

double sample_elev_with_relief( const lod_world_atlas &atlas, const int ax, const int ay,
                                const double ring_w, const bool is_water ) noexcept
{
    const double base_em = sample_atlas_elev( atlas, ax, ay );
    if( ring_w <= 0.0 || is_water ) {
        return base_em;
    }
    const double dem_slope = sample_dem_slope( atlas, ax, ay );
    const double rugged_amp = std::clamp( dem_slope * 2.4, 0.0, 1.0 ) * 145.0 +
                              std::clamp( ( base_em - 450.0 ) / 1400.0, 0.0, 1.0 ) * 160.0 + 4.0;
    double em = base_em + ridged_alpine_fbm( static_cast<double>( ax ), static_cast<double>( ay ) ) *
                rugged_amp * ring_w;
    if( base_em >= 0.0 && em < 0.0 ) {
        em = 0.0;
    }
    return em;
}

std::uint8_t sample_far_water_at( const lod_world_atlas &atlas, const int abs_x, const int abs_y ) noexcept
{
    if( atlas.far_water.empty() || atlas.far_water_w <= 0 || atlas.far_water_h <= 0 ) {
        return 0;
    }
    const int omtx = floor_div( abs_x, OMT_SPAN );
    const int omty = floor_div( abs_y, OMT_SPAN );
    const int fx = static_cast<int>( std::lround( static_cast<double>( omtx - atlas.far_water_origin_x ) /
                                                  static_cast<double>( atlas.far_water_stride ) ) );
    const int fy = static_cast<int>( std::lround( static_cast<double>( omty - atlas.far_water_origin_y ) /
                                                  static_cast<double>( atlas.far_water_stride ) ) );
    if( fx < 0 || fy < 0 || fx >= atlas.far_water_w || fy >= atlas.far_water_h ) {
        return 0;
    }
    return atlas.far_water[static_cast<std::size_t>( fy * atlas.far_water_w + fx )];
}

biome_sample sample_atlas_biome( const lod_world_atlas &atlas, const int abs_x, const int abs_y,
                                 const double /*elev_m*/ ) noexcept
{
    if( !atlas.biome.empty() && atlas.omt_w > 2 && atlas.omt_h > 2 ) {
        const float gx = static_cast<float>( abs_x ) / static_cast<float>( OMT_SPAN ) - 0.5f -
                         static_cast<float>( atlas.omt_origin_x );
        const float gy = static_cast<float>( abs_y ) / static_cast<float>( OMT_SPAN ) - 0.5f -
                         static_cast<float>( atlas.omt_origin_y );
        if( gx >= 0.0f && gy >= 0.0f &&
            gx <= static_cast<float>( atlas.omt_w - 1 ) &&
            gy <= static_cast<float>( atlas.omt_h - 1 ) ) {
            const int nx = std::clamp( floor_div( abs_x, OMT_SPAN ) - atlas.omt_origin_x, 0, atlas.omt_w - 1 );
            const int ny = std::clamp( floor_div( abs_y, OMT_SPAN ) - atlas.omt_origin_y, 0, atlas.omt_h - 1 );
            const std::uint8_t nb = atlas.biome[static_cast<std::size_t>( ny * atlas.omt_w + nx )];
            if( nb == 1 || nb == 2 || nb == 3 ) {
                return { biome_rgb_for_code( nb ), 0.86f };
            }
            if( nb == 6 ) {
                return { { 0.13f, 0.13f, 0.14f }, 0.83f };
            }
            if( nb == 8 ) {
                return { { 0.30f, 0.30f, 0.31f }, 0.84f };
            }
            if( nb == 7 ) {
                return { { 0.25f, 0.29f, 0.17f }, 0.82f };
            }
            if( nb == 9 || nb == 10 ) {
                return { { 0.27f, 0.27f, 0.28f }, 0.84f };
            }
            const int ox0 = std::min( static_cast<int>( gx ), atlas.omt_w - 2 );
            const int oy0 = std::min( static_cast<int>( gy ), atlas.omt_h - 2 );
            const float tx = gx - static_cast<float>( ox0 );
            const float ty = gy - static_cast<float>( oy0 );
            const auto b_at = [&]( const int x, const int y ) -> std::array<float, 3> {
                const std::uint8_t c = atlas.biome[static_cast<std::size_t>( y * atlas.omt_w + x )];
                return biome_rgb_for_code( is_natural_biome( c ) ? c : nb );
            };
            const auto c00 = b_at( ox0, oy0 );
            const auto c10 = b_at( ox0 + 1, oy0 );
            const auto c01 = b_at( ox0, oy0 + 1 );
            const auto c11 = b_at( ox0 + 1, oy0 + 1 );
            std::array<float, 3> rgb{};
            for( int c = 0; c < 3; ++c ) {
                const float top = c00[c] + ( c10[c] - c00[c] ) * tx;
                const float bot = c01[c] + ( c11[c] - c01[c] ) * tx;
                rgb[c] = top + ( bot - top ) * ty;
            }
            return { rgb, ( nb == 4 ) ? 0.80f : 0.82f };
        }
    }
    const std::uint8_t fw = sample_far_water_at( atlas, abs_x, abs_y );
    if( fw == 1 || fw == 2 || fw == 3 ) {
        return { biome_rgb_for_code( fw ), 0.86f };
    }
    return { { 0.25f, 0.31f, 0.19f }, 0.80f };
}

void push_skirt_edge( lod_chunk_data &chunk, const std::uint32_t i0, const std::uint32_t i1,
                      const float drop_m, const std::array<float, 3> &normal )
{
    lod_terrain_vertex t0 = chunk.verts[i0];
    lod_terrain_vertex t1 = chunk.verts[i1];
    lod_terrain_vertex b0 = t0;
    lod_terrain_vertex b1 = t1;
    b0.pos[1] -= drop_m;
    b1.pos[1] -= drop_m;
    for( int c = 0; c < 3; ++c ) {
        t0.normal[c] = t1.normal[c] = b0.normal[c] = b1.normal[c] = normal[c];
        t0.color_mat[c] *= 0.82f;
        t1.color_mat[c] *= 0.82f;
        b0.color_mat[c] *= 0.72f;
        b1.color_mat[c] *= 0.72f;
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

lod_chunk_data build_lod_chunk( const lod_terrain_state &st, const lod_world_atlas &atlas,
                                const lod_chunk_key &key )
{
    const lod_ring_def &ring = LOD_RINGS[static_cast<std::size_t>( key.lod )];
    const int step = ring.step;
    const int base_rx = key.cx * CHUNK_CELLS * step;
    const int base_ry = key.cy * CHUNK_CELLS * step;

    std::array<double, CHUNK_VERTS_SIDE *CHUNK_VERTS_SIDE> elev{};
    lod_chunk_data chunk;
    chunk.verts.reserve( CHUNK_VERTS_SIDE * CHUNK_VERTS_SIDE + 4 * CHUNK_CELLS * 4 );
    chunk.indices.reserve( CHUNK_CELLS * CHUNK_CELLS * 6 + 4 * CHUNK_CELLS * 6 );

    static constexpr std::array<double, 6> RING_DETAIL_W = { 0.0, 0.25, 0.58, 0.88, 1.0, 1.0 };
    const double ring_w = RING_DETAIL_W[static_cast<std::size_t>( std::clamp( key.lod, 0, 5 ) )];
    for( int vy = 0; vy < CHUNK_VERTS_SIDE; ++vy ) {
        for( int vx = 0; vx < CHUNK_VERTS_SIDE; ++vx ) {
            const int rx = base_rx + vx * step;
            const int ry = base_ry + vy * step;
            const int ax = st.cache_origin_x + rx;
            const int ay = st.cache_origin_y + ry;
            const double base_em = sample_atlas_elev( atlas, ax, ay );
            const biome_sample bm = sample_atlas_biome( atlas, ax, ay, base_em );
            const double em = ( key.lod >= 1 && bm.mat_flag <= 0.84f )
                              ? sample_elev_with_relief( atlas, ax, ay, ring_w, false )
                              : base_em;
            elev[static_cast<std::size_t>( vy * CHUNK_VERTS_SIDE + vx )] = em;
            chunk.verts.push_back( {
                { static_cast<float>( rx ), static_cast<float>( em ), static_cast<float>( ry ) },
                { 0.0f, 1.0f, 0.0f },
                { bm.rgb[0], bm.rgb[1], bm.rgb[2], bm.mat_flag }
            } );
        }
    }

    const float normal_boost = ( key.lod >= 3 ) ? 1.35f : 1.0f;
    for( int vy = 0; vy < CHUNK_VERTS_SIDE; ++vy ) {
        for( int vx = 0; vx < CHUNK_VERTS_SIDE; ++vx ) {
            const int x0 = std::max( vx - 1, 0 );
            const int x1 = std::min( vx + 1, CHUNK_VERTS_SIDE - 1 );
            const int y0 = std::max( vy - 1, 0 );
            const int y1 = std::min( vy + 1, CHUNK_VERTS_SIDE - 1 );
            const float dx_span = static_cast<float>( std::max( ( x1 - x0 ) * step, 1 ) );
            const float dz_span = static_cast<float>( std::max( ( y1 - y0 ) * step, 1 ) );
            const float sx = static_cast<float>( ( elev[vy * CHUNK_VERTS_SIDE + x1] - elev[vy * CHUNK_VERTS_SIDE + x0] ) * LOD_VERT_SCALE ) * normal_boost / dx_span;
            const float sz = static_cast<float>( ( elev[y1 * CHUNK_VERTS_SIDE + vx] - elev[y0 * CHUNK_VERTS_SIDE + vx] ) * LOD_VERT_SCALE ) * normal_boost / dz_span;
            const float len = std::sqrt( sx * sx + 1.0f + sz * sz );
            lod_terrain_vertex &v = chunk.verts[static_cast<std::size_t>( vy * CHUNK_VERTS_SIDE + vx )];
            v.normal[0] = -sx / len;
            v.normal[1] = 1.0f / len;
            v.normal[2] = -sz / len;
        }
    }

    for( int cy = 0; cy < CHUNK_CELLS; ++cy ) {
        for( int cx = 0; cx < CHUNK_CELLS; ++cx ) {
            const Uint32 i00 = static_cast<Uint32>( cy * CHUNK_VERTS_SIDE + cx );
            chunk.indices.insert( chunk.indices.end(), { i00, i00 + 1, i00 + CHUNK_VERTS_SIDE + 1,
                                  i00, i00 + CHUNK_VERTS_SIDE + 1, i00 + CHUNK_VERTS_SIDE } );
        }
    }

    const float drop = ring.skirt_drop_m;
    for( int i = 0; i < CHUNK_CELLS; ++i ) {
        push_skirt_edge( chunk, static_cast<Uint32>( i ), static_cast<Uint32>( i + 1 ),
                         drop, { 0.0f, 0.0f, -1.0f } );
        const Uint32 sb = static_cast<Uint32>( CHUNK_CELLS * CHUNK_VERTS_SIDE );
        push_skirt_edge( chunk, sb + static_cast<Uint32>( i + 1 ), sb + static_cast<Uint32>( i ),
                         drop, { 0.0f, 0.0f, 1.0f } );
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
        SDL_GPUBufferCreateInfo bi{ SDL_GPU_BUFFERUSAGE_VERTEX, static_cast<Uint32>( st.vb_capacity ), 0 };
        st.vb = SDL_CreateGPUBuffer( ctx.device, &bi );
    }
    if( ib_bytes > st.ib_capacity || !st.ib ) {
        if( st.ib ) {
            SDL_ReleaseGPUBuffer( ctx.device, st.ib );
        }
        st.ib_capacity = std::max<std::size_t>( ib_bytes * 2, 128 * 1024 );
        SDL_GPUBufferCreateInfo bi{ SDL_GPU_BUFFERUSAGE_INDEX, static_cast<Uint32>( st.ib_capacity ), 0 };
        st.ib = SDL_CreateGPUBuffer( ctx.device, &bi );
    }
    if( total_tb > st.tb_capacity || !st.tb ) {
        if( st.tb ) {
            SDL_ReleaseGPUTransferBuffer( ctx.device, st.tb );
        }
        st.tb_capacity = std::max<std::size_t>( total_tb * 2, 384 * 1024 );
        SDL_GPUTransferBufferCreateInfo tbi{ SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD,
                                             static_cast<Uint32>( st.tb_capacity ), 0 };
        st.tb = SDL_CreateGPUTransferBuffer( ctx.device, &tbi );
    }
    return st.vb && st.ib && st.tb;
}

void reset_lod_cache( lod_terrain_state &st, const std::uint64_t serial,
                      const int ox, const int oy )
{
    st.chunks.clear();
    st.lru.clear();
    st.pending_verts.clear();
    st.pending_indices.clear();
    st.pending_upload = false;
    st.atlas_serial = serial;
    st.cache_origin_x = ox;
    st.cache_origin_y = oy;
    st.origin_valid = true;
    st.last_upload_hash = 0;
    st.index_count = 0;
}

struct cand_chunk {
    lod_chunk_key key;
    int dist_sq;
};

std::vector<cand_chunk> collect_visible_lod_chunks( const int cam_rx, const int cam_ry )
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
                visible.push_back( { { lod, cx, cy }, dx * dx + dy * dy } );
            }
        }
    }
    std::sort( visible.begin(), visible.end(), []( const cand_chunk & a, const cand_chunk & b ) {
        return a.dist_sq < b.dist_sq;
    } );
    return visible;
}

void append_visible_chunk( const lod_chunk_data &chunk, const frame_25d &frame,
                           const int cache_ox, const int cache_oy,
                           const int base_rx, const int base_ry,
                           const int step, const bool mask_indoor,
                           std::vector<lod_terrain_vertex> &all_verts,
                           std::vector<Uint32> &all_indices )
{
    const Uint32 v_base = static_cast<Uint32>( all_verts.size() );
    all_verts.insert( all_verts.end(), chunk.verts.begin(), chunk.verts.end() );
    const bool has_grid = mask_indoor && frame.grid_w > 0 && frame.grid_h > 0 &&
                          frame.grid_rgba.size() >= static_cast<std::size_t>( frame.grid_w * frame.grid_h ) * 4;
    if( !has_grid ) {
        for( const Uint32 idx : chunk.indices ) {
            all_indices.push_back( v_base + idx );
        }
        return;
    }
    for( int cy = 0; cy < CHUNK_CELLS; ++cy ) {
        const int gy = ( cache_oy + base_ry + cy * step + step / 2 ) - frame.abs_origin_y;
        for( int cx = 0; cx < CHUNK_CELLS; ++cx ) {
            const int gx = ( cache_ox + base_rx + cx * step + step / 2 ) - frame.abs_origin_x;
            if( gx >= 0 && gx < frame.grid_w && gy >= 0 && gy < frame.grid_h ) {
                const std::size_t gi = static_cast<std::size_t>( gy * frame.grid_w + gx ) * 4;
                if( frame.grid_rgba[gi + 1] < 128 ) {
                    continue;
                }
            }
            const std::size_t off = static_cast<std::size_t>( ( cy * CHUNK_CELLS + cx ) * 6 );
            for( std::size_t k = 0; k < 6; ++k ) {
                all_indices.push_back( v_base + chunk.indices[off + k] );
            }
        }
    }
    const std::size_t grid_idx_count = CHUNK_CELLS * CHUNK_CELLS * 6;
    for( std::size_t k = grid_idx_count; k < chunk.indices.size(); ++k ) {
        all_indices.push_back( v_base + chunk.indices[k] );
    }
}

bool upload_lod_mesh_buffers( context_25d &ctx, SDL_GPUCommandBuffer *cmd,
                              const std::vector<lod_terrain_vertex> &all_verts,
                              const std::vector<Uint32> &all_indices )
{
    lod_terrain_state &st = ctx.lod_terrain;
    const std::size_t vb_bytes = all_verts.size() * sizeof( lod_terrain_vertex );
    const std::size_t ib_bytes = all_indices.size() * sizeof( Uint32 );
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

void push_lod_quad( std::vector<lod_terrain_vertex> &verts, std::vector<Uint32> &indices,
                    const std::array<float, 3> &p0, const std::array<float, 3> &p1,
                    const std::array<float, 3> &p2, const std::array<float, 3> &p3,
                    const std::array<float, 3> &normal, const std::array<float, 3> &rgb,
                    const float mat_flag )
{
    const Uint32 base = static_cast<Uint32>( verts.size() );
    verts.push_back( { { p0[0], p0[1], p0[2] }, { normal[0], normal[1], normal[2] }, { rgb[0], rgb[1], rgb[2], mat_flag } } );
    verts.push_back( { { p1[0], p1[1], p1[2] }, { normal[0], normal[1], normal[2] }, { rgb[0], rgb[1], rgb[2], mat_flag } } );
    verts.push_back( { { p2[0], p2[1], p2[2] }, { normal[0], normal[1], normal[2] }, { rgb[0], rgb[1], rgb[2], mat_flag } } );
    verts.push_back( { { p3[0], p3[1], p3[2] }, { normal[0], normal[1], normal[2] }, { rgb[0], rgb[1], rgb[2], mat_flag } } );
    indices.insert( indices.end(), { base, base + 1, base + 2, base, base + 2, base + 3 } );
}

void push_lod_box( std::vector<lod_terrain_vertex> &verts, std::vector<Uint32> &indices,
                   const float rx0, const float rx1, const float rz0, const float rz1,
                   const float y_bot, const float y_top,
                   const std::array<float, 3> &wall_rgb, const std::array<float, 3> &roof_rgb,
                   const bool emit_roof )
{
    push_lod_quad( verts, indices, { rx0, y_bot, rz1 }, { rx1, y_bot, rz1 },
                   { rx1, y_top, rz1 }, { rx0, y_top, rz1 }, { 0.0f, 0.0f, 1.0f }, wall_rgb, 0.88f );
    push_lod_quad( verts, indices, { rx1, y_bot, rz0 }, { rx0, y_bot, rz0 },
                   { rx0, y_top, rz0 }, { rx1, y_top, rz0 }, { 0.0f, 0.0f, -1.0f }, wall_rgb, 0.88f );
    push_lod_quad( verts, indices, { rx1, y_bot, rz1 }, { rx1, y_bot, rz0 },
                   { rx1, y_top, rz0 }, { rx1, y_top, rz1 }, { 1.0f, 0.0f, 0.0f }, wall_rgb, 0.88f );
    push_lod_quad( verts, indices, { rx0, y_bot, rz0 }, { rx0, y_bot, rz1 },
                   { rx0, y_top, rz1 }, { rx0, y_top, rz0 }, { -1.0f, 0.0f, 0.0f }, wall_rgb, 0.88f );
    if( emit_roof ) {
        push_lod_quad( verts, indices, { rx0, y_top, rz0 }, { rx1, y_top, rz0 },
                       { rx1, y_top, rz1 }, { rx0, y_top, rz1 }, { 0.0f, 1.0f, 0.0f }, roof_rgb, 0.89f );
    }
}

void push_lod_gable_roof( std::vector<lod_terrain_vertex> &verts, std::vector<Uint32> &indices,
                          const float rx0, const float rx1, const float rz0, const float rz1,
                          const float y_eave, const float ridge_h,
                          const std::array<float, 3> &wall_rgb, const std::array<float, 3> &roof_rgb,
                          const bool along_x )
{
    const float y_ridge = y_eave + ridge_h;
    if( along_x ) {
        const float rzm = 0.5f * ( rz0 + rz1 );
        const float half_s = std::max( 0.5f * ( rz1 - rz0 ), 0.1f );
        const float nlen = std::hypot( ridge_h, half_s );
        const float ny = half_s / nlen;
        const float nz = ridge_h / nlen;
        push_lod_quad( verts, indices, { rx0, y_eave, rz1 }, { rx1, y_eave, rz1 },
                       { rx1, y_ridge, rzm }, { rx0, y_ridge, rzm }, { 0.0f, ny, nz }, roof_rgb, 0.89f );
        push_lod_quad( verts, indices, { rx1, y_eave, rz0 }, { rx0, y_eave, rz0 },
                       { rx0, y_ridge, rzm }, { rx1, y_ridge, rzm }, { 0.0f, ny, -nz }, roof_rgb, 0.89f );
        push_lod_quad( verts, indices, { rx0, y_eave, rz0 }, { rx0, y_eave, rz1 },
                       { rx0, y_ridge, rzm }, { rx0, y_ridge, rzm }, { -1.0f, 0.0f, 0.0f }, wall_rgb, 0.88f );
        push_lod_quad( verts, indices, { rx1, y_eave, rz1 }, { rx1, y_eave, rz0 },
                       { rx1, y_ridge, rzm }, { rx1, y_ridge, rzm }, { 1.0f, 0.0f, 0.0f }, wall_rgb, 0.88f );
    } else {
        const float rxm = 0.5f * ( rx0 + rx1 );
        const float half_s = std::max( 0.5f * ( rx1 - rx0 ), 0.1f );
        const float nlen = std::hypot( ridge_h, half_s );
        const float ny = half_s / nlen;
        const float nx = ridge_h / nlen;
        push_lod_quad( verts, indices, { rx1, y_eave, rz1 }, { rx1, y_eave, rz0 },
                       { rxm, y_ridge, rz0 }, { rxm, y_ridge, rz1 }, { nx, ny, 0.0f }, roof_rgb, 0.89f );
        push_lod_quad( verts, indices, { rx0, y_eave, rz0 }, { rx0, y_eave, rz1 },
                       { rxm, y_ridge, rz1 }, { rxm, y_ridge, rz0 }, { -nx, ny, 0.0f }, roof_rgb, 0.89f );
        push_lod_quad( verts, indices, { rx0, y_eave, rz1 }, { rx1, y_eave, rz1 },
                       { rxm, y_ridge, rz1 }, { rxm, y_ridge, rz1 }, { 0.0f, 0.0f, 1.0f }, wall_rgb, 0.88f );
        push_lod_quad( verts, indices, { rx1, y_eave, rz0 }, { rx0, y_eave, rz0 },
                       { rxm, y_ridge, rz0 }, { rxm, y_ridge, rz0 }, { 0.0f, 0.0f, -1.0f }, wall_rgb, 0.88f );
    }
}

void append_lod_buildings( lod_terrain_state &st, const lod_world_atlas &atlas,
                           const frame_25d &frame )
{
    if( atlas.biome.empty() || atlas.omt_w <= 0 || atlas.omt_h <= 0 ) {
        return;
    }
    static constexpr std::array<std::array<float, 3>, 5> HOUSE_WALLS = {{
            { 0.56f, 0.52f, 0.45f }, { 0.48f, 0.34f, 0.28f }, { 0.58f, 0.56f, 0.52f },
            { 0.44f, 0.47f, 0.50f }, { 0.52f, 0.46f, 0.37f }
        }
    };
    static constexpr std::array<std::array<float, 3>, 3> HOUSE_ROOFS = {{
            { 0.20f, 0.20f, 0.22f }, { 0.32f, 0.21f, 0.17f }, { 0.22f, 0.24f, 0.26f }
        }
    };
    static constexpr std::array<std::array<float, 3>, 3> URBAN_WALLS = {{
            { 0.46f, 0.45f, 0.44f }, { 0.40f, 0.42f, 0.45f }, { 0.48f, 0.43f, 0.38f }
        }
    };
    static constexpr std::array<float, 3> FLAT_ROOF{ 0.20f, 0.20f, 0.21f };

    for( int dy = 0; dy < atlas.omt_h; ++dy ) {
        for( int dx = 0; dx < atlas.omt_w; ++dx ) {
            const std::uint8_t b = atlas.biome[static_cast<std::size_t>( dy * atlas.omt_w + dx )];
            if( b != 7 && b != 9 && b != 10 ) {
                continue;
            }
            const int omtx = atlas.omt_origin_x + dx;
            const int omty = atlas.omt_origin_y + dy;
            const int ax0 = omtx * OMT_SPAN;
            const int ay0 = omty * OMT_SPAN;
            if( frame.near_bounds_valid &&
                ax0 + 22 >= frame.near_min_abs_x - 1 && ax0 + 2 <= frame.near_max_abs_x + 1 &&
                ay0 + 22 >= frame.near_min_abs_y - 1 && ay0 + 2 <= frame.near_max_abs_y + 1 ) {
                continue;
            }
            const int cx = ax0 + OMT_SPAN / 2;
            const int cy = ay0 + OMT_SPAN / 2;
            const double dist = std::hypot( static_cast<double>( cx - frame.cam_abs_x ),
                                            static_cast<double>( cy - frame.cam_abs_y ) );
            const double rw = ( dist < 128.0 ) ? 0.0 : ( dist < 256.0 ? 0.25 : 0.58 );
            const float base_em = static_cast<float>( sample_elev_with_relief( atlas, cx, cy, rw, false ) );
            const float y_bot = base_em - 3.0f;
            const std::uint32_t h = hash_omt( omtx, omty, 17u );
            const float rcx = static_cast<float>( cx - st.cache_origin_x );
            const float rcz = static_cast<float>( cy - st.cache_origin_y );

            if( b == 7 ) {
                const float hw = 7.0f + static_cast<float>( h & 3u ) * 0.5f;
                const float hd = 6.0f + static_cast<float>( ( h >> 2 ) & 3u ) * 0.5f;
                const float wh = 10.0f + static_cast<float>( ( h >> 4 ) % 5u );
                const float rh = 4.5f + static_cast<float>( ( h >> 7 ) % 3u );
                const auto &wcol = HOUSE_WALLS[( h >> 9 ) % HOUSE_WALLS.size()];
                const auto &rcol = HOUSE_ROOFS[( h >> 12 ) % HOUSE_ROOFS.size()];
                push_lod_box( st.pending_verts, st.pending_indices,
                              rcx - hw, rcx + hw, rcz - hd, rcz + hd, y_bot, base_em + wh, wcol, rcol, false );
                push_lod_gable_roof( st.pending_verts, st.pending_indices,
                                     rcx - hw - 0.4f, rcx + hw + 0.4f, rcz - hd - 0.4f, rcz + hd + 0.4f,
                                     base_em + wh, rh, wcol, rcol, ( ( h >> 15 ) & 1u ) != 0 );
            } else if( b == 9 ) {
                const float hw = 9.0f + static_cast<float>( h & 3u ) * 0.5f;
                const float hd = 8.0f + static_cast<float>( ( h >> 2 ) & 3u ) * 0.65f;
                const float wh = 14.0f + static_cast<float>( ( h >> 4 ) % 9u );
                const auto &wcol = URBAN_WALLS[( h >> 9 ) % URBAN_WALLS.size()];
                push_lod_box( st.pending_verts, st.pending_indices,
                              rcx - hw, rcx + hw, rcz - hd, rcz + hd, y_bot, base_em + wh, wcol, FLAT_ROOF, true );
                push_lod_box( st.pending_verts, st.pending_indices,
                              rcx - 2.0f, rcx + 2.0f, rcz - 2.0f, rcz + 2.0f,
                              base_em + wh, base_em + wh + 2.8f, { 0.34f, 0.35f, 0.37f }, FLAT_ROOF, true );
            } else {
                const float hw = 8.0f + static_cast<float>( h & 3u ) * 0.65f;
                const float hd = 8.0f + static_cast<float>( ( h >> 2 ) & 3u ) * 0.65f;
                const float wh = 28.0f + static_cast<float>( ( h >> 4 ) % 29u );
                const auto &wcol = URBAN_WALLS[( h >> 9 ) % URBAN_WALLS.size()];
                push_lod_box( st.pending_verts, st.pending_indices,
                              rcx - hw, rcx + hw, rcz - hd, rcz + hd, y_bot, base_em + wh, wcol, FLAT_ROOF, true );
                push_lod_box( st.pending_verts, st.pending_indices,
                              rcx - 4.0f, rcx + 4.0f, rcz - 4.0f, rcz + 4.0f,
                              base_em + wh, base_em + wh + 5.0f, { 0.30f, 0.32f, 0.35f }, FLAT_ROOF, true );
            }
        }
    }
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
    SDL_GPUVertexAttribute attrs[3]{
        { 0, 0, SDL_GPU_VERTEXELEMENTFORMAT_FLOAT3, 0 },
        { 1, 0, SDL_GPU_VERTEXELEMENTFORMAT_FLOAT3, 12 },
        { 2, 0, SDL_GPU_VERTEXELEMENTFORMAT_FLOAT4, 24 },
    };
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
        DebugLog( D_ERROR, DC_ALL ) << "render25d: LOD terrain pipeline failed: " << SDL_GetError();
        return false;
    }
    return true;
}

bool prepare_lod_terrain( context_25d &ctx, const camera_3d_state &cam )
{
    lod_terrain_state &st = ctx.lod_terrain;
    st.pending_upload = false;
    const auto atlas = ctx.frame.lod_atlas;
    st.active_this_frame = cam.hd2d_enabled && ctx.frame.far_terrain_active &&
                           st.pipeline != nullptr && atlas != nullptr;
    if( !st.active_this_frame ) {
        return true;
    }
    if( !st.origin_valid || st.atlas_serial != atlas->serial ) {
        reset_lod_cache( st, atlas->serial, ctx.frame.cam_abs_x, ctx.frame.cam_abs_y );
    }

    const int cam_rx = ctx.frame.cam_abs_x - st.cache_origin_x;
    const int cam_ry = ctx.frame.cam_abs_y - st.cache_origin_y;
    const std::vector<cand_chunk> visible = collect_visible_lod_chunks( cam_rx, cam_ry );
    const std::size_t cap = std::max( MAX_CACHED_CHUNKS, visible.size() + 64 );

    const auto t_start = std::chrono::steady_clock::now();
    int built = 0;
    std::uint64_t vis_hash = fnv_mix( 14695981039346656037ULL, atlas->serial );
    vis_hash = fnv_mix( vis_hash, static_cast<std::uint64_t>( ctx.frame.abs_origin_x ) );
    vis_hash = fnv_mix( vis_hash, static_cast<std::uint64_t>( ctx.frame.abs_origin_y ) );
    if( ctx.frame.near_bounds_valid ) {
        vis_hash = fnv_mix( vis_hash, static_cast<std::uint64_t>( ctx.frame.near_min_abs_x ) );
        vis_hash = fnv_mix( vis_hash, static_cast<std::uint64_t>( ctx.frame.near_max_abs_x ) );
        vis_hash = fnv_mix( vis_hash, static_cast<std::uint64_t>( ctx.frame.near_min_abs_y ) );
        vis_hash = fnv_mix( vis_hash, static_cast<std::uint64_t>( ctx.frame.near_max_abs_y ) );
    }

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
            while( st.chunks.size() >= cap && !st.lru.empty() ) {
                st.chunks.erase( st.lru.front() );
                st.lru.pop_front();
            }
            lod_chunk_data data = build_lod_chunk( st, *atlas, c.key );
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
        const int step = LOD_RINGS[static_cast<std::size_t>( k.lod )].step;
        const int span = CHUNK_CELLS * step;
        append_visible_chunk( it->second, ctx.frame, st.cache_origin_x, st.cache_origin_y,
                              k.cx * span, k.cy * span, step, k.lod == 0,
                              st.pending_verts, st.pending_indices );
    }
    append_lod_buildings( st, *atlas, ctx.frame );
    if( !st.pending_indices.empty() &&
        !ensure_lod_buffers( ctx, st.pending_verts.size() * sizeof( lod_terrain_vertex ),
                             st.pending_indices.size() * sizeof( Uint32 ) ) ) {
        return false;
    }
    st.pending_upload = !st.pending_indices.empty();
    st.index_count = static_cast<Uint32>( st.pending_indices.size() );
    st.last_upload_hash = vis_hash;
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
    ubo.lod_origin[0] = static_cast<float>( st.cache_origin_x - ctx.frame.abs_origin_x ) - cam.grid_offset_x;
    ubo.lod_origin[1] = static_cast<float>( -ctx.frame.terrain_ref_m );
    ubo.lod_origin[2] = static_cast<float>( st.cache_origin_y - ctx.frame.abs_origin_y ) - cam.grid_offset_y;
    ubo.lod_origin[3] = LOD_VERT_SCALE;
    const int wrapped_x = ( ( st.cache_origin_x % 3840 ) + 3840 ) % 3840;
    const int wrapped_y = ( ( st.cache_origin_y % 3840 ) + 3840 ) % 3840;
    ubo.world_meta[0] = static_cast<float>( wrapped_x );
    ubo.world_meta[1] = static_cast<float>( wrapped_y );
    ubo.world_meta[2] = ctx.frame.time_sec;
    ubo.world_meta[3] = 0.0f;

    SDL_BindGPUGraphicsPipeline( pass, st.pipeline );
    SDL_PushGPUVertexUniformData( cmd, 0, &ubo, sizeof( ubo ) );
    SDL_GPUBufferBinding vbb{ st.vb, 0 };
    SDL_GPUBufferBinding ibb{ st.ib, 0 };
    SDL_BindGPUVertexBuffers( pass, 0, &vbb, 1 );
    SDL_BindGPUIndexBuffer( pass, &ibb, SDL_GPU_INDEXELEMENTSIZE_32BIT );
    SDL_DrawGPUIndexedPrimitives( pass, st.index_count, 1, 0, 0, 0 );
}

void append_lod_forest_props( const frame_25d &frame,
                              const camera_3d_state &cam,
                              context_25d &ctx,
                              std::vector<mesh_instance_3d> &mesh_out,
                              std::vector<mesh_batch_3d> &mesh_batches )
{
    const auto atlas = frame.lod_atlas;
    if( !atlas || atlas->biome.empty() || atlas->omt_w <= 0 || atlas->omt_h <= 0 ) {
        return;
    }
    const bool has_oak = ensure_mesh_loaded( ctx, MESH_TREE );
    const bool has_pine = ensure_mesh_loaded( ctx, MESH_TREE_PINE );
    const bool has_shrub = ensure_mesh_loaded( ctx, MESH_SHRUB );
    if( !has_oak && !has_pine && !has_shrub ) {
        return;
    }

    const float fwd_x = -std::sin( cam.yaw_rad );
    const float fwd_z = -std::cos( cam.yaw_rad );
    std::vector<mesh_instance_3d> oak_insts;
    std::vector<mesh_instance_3d> pine_insts;
    std::vector<mesh_instance_3d> shrub_insts;
    constexpr std::size_t MAX_LOD_PROPS = 2200;
    std::size_t total_props = 0;

    for( int dy = 0; dy < atlas->omt_h && total_props < MAX_LOD_PROPS; ++dy ) {
        for( int dx = 0; dx < atlas->omt_w && total_props < MAX_LOD_PROPS; ++dx ) {
            const std::uint8_t b = atlas->biome[static_cast<std::size_t>( dy * atlas->omt_w + dx )];
            const int omtx = atlas->omt_origin_x + dx;
            const int omty = atlas->omt_origin_y + dy;
            int count = 0;
            if( b == 4 ) {
                count = 11;
            } else if( b == 5 ) {
                count = 6;
            } else if( b == 7 ) {
                count = 2;
            } else if( b == 0 && ( ( ( omtx ^ omty ) & 1 ) == 0 ) ) {
                count = 1;
            } else {
                continue;
            }
            const int ax0 = omtx * OMT_SPAN;
            const int ay0 = omty * OMT_SPAN;
            const float dx_m = static_cast<float>( ax0 + OMT_SPAN / 2 - frame.cam_abs_x );
            const float dy_m = static_cast<float>( ay0 + OMT_SPAN / 2 - frame.cam_abs_y );
            if( dx_m * dx_m + dy_m * dy_m > 360.0f * 360.0f ) {
                continue;
            }
            if( dx_m * fwd_x + dy_m * fwd_z < -65.0f ) {
                continue;
            }
            for( int k = 0; k < count && total_props < MAX_LOD_PROPS; ++k ) {
                const std::uint32_t h = hash_omt( omtx * 13 + k, omty * 17 + k * 3, 91u );
                const int lx = 1 + static_cast<int>( h % 22u );
                const int ly = 1 + static_cast<int>( ( h >> 5 ) % 22u );
                const int ax = ax0 + lx;
                const int ay = ay0 + ly;
                if( frame.near_bounds_valid &&
                    ax >= frame.near_min_abs_x - 1 && ax <= frame.near_max_abs_x + 1 &&
                    ay >= frame.near_min_abs_y - 1 && ay <= frame.near_max_abs_y + 1 ) {
                    continue;
                }
                const float rel_x = static_cast<float>( ax - frame.abs_origin_x ) - cam.grid_offset_x;
                const float rel_z = static_cast<float>( ay - frame.abs_origin_y ) - cam.grid_offset_y;
                const float h_dist = std::hypot( rel_x, rel_z );
                const double rw = ( h_dist < 128.0f ) ? 0.0 : ( h_dist < 256.0f ? 0.25 : 0.58 );
                const double em = sample_elev_with_relief( *atlas, ax, ay, rw, false );
                const float t_b = std::clamp( ( h_dist - 140.0f ) / ( 1800.0f - 140.0f ), 0.0f, 1.0f );
                const float boost = 1.0f + 0.75f * ( t_b * t_b * ( 3.0f - 2.0f * t_b ) );
                const float wy = static_cast<float>( em - frame.terrain_ref_m ) * LOD_VERT_SCALE * boost - 0.12f;
                const float yaw = static_cast<float>( ( h >> 10 ) % 628u ) * 0.01f;
                const float scale = 0.95f + static_cast<float>( ( h >> 20 ) % 61u ) * 0.01f;
                const float tint = 0.82f + static_cast<float>( ( h >> 26 ) % 26u ) * 0.01f;
                const mesh_instance_3d inst{
                    { rel_x, wy, rel_z, scale },
                    { yaw, 0.81f, 0.0f, 0.0f },
                    { tint * 0.94f, tint, tint * 0.88f, 1.0f }
                };
                const std::uint32_t kind = ( b == 0 ) ? 2u : ( ( h >> 16 ) % 10u );
                if( kind >= 8u && has_shrub ) {
                    shrub_insts.push_back( inst );
                } else if( kind >= 4u && has_pine ) {
                    pine_insts.push_back( inst );
                } else if( has_oak ) {
                    oak_insts.push_back( inst );
                } else if( has_pine ) {
                    pine_insts.push_back( inst );
                } else {
                    shrub_insts.push_back( inst );
                }
                ++total_props;
            }
        }
    }

    auto flush_batch = [&]( const mesh_asset_id id, const std::vector<mesh_instance_3d> &src ) {
        if( src.empty() ) {
            return;
        }
        const Uint32 first = static_cast<Uint32>( mesh_out.size() );
        mesh_out.insert( mesh_out.end(), src.begin(), src.end() );
        mesh_batches.push_back( { id, first, static_cast<Uint32>( src.size() ), false } );
    };
    flush_batch( MESH_TREE, oak_insts );
    flush_batch( MESH_TREE_PINE, pine_insts );
    flush_batch( MESH_SHRUB, shrub_insts );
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
