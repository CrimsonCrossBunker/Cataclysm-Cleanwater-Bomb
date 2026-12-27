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

namespace render25d::detail
{
namespace
{

constexpr float LOD_LEVEL_HEIGHT = 1.38f;
constexpr float LOD_VERT_SCALE = LOD_LEVEL_HEIGHT / 4.0f;
constexpr int CHUNK_CELLS = 8;
constexpr int CHUNK_VERTS_SIDE = CHUNK_CELLS + 1;
constexpr int OMT_SPAN = 24;
constexpr std::size_t MAX_CACHED_CHUNKS = 1024;
constexpr int MAX_CHUNKS_BUILT_PER_FRAME = 180;
constexpr double MAX_BUILD_MS_PER_FRAME = 10.0;

struct lod_ring_def {
    int step;
    int inner_dist;
    int outer_dist;
    float skirt_drop_m;
};

constexpr std::array<lod_ring_def, 3> LOD_RINGS = {{
        { 4, 0, 128, 2.0f },
        { 8, 128, 256, 4.5f },
        { 16, 256, 512, 10.0f },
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

biome_sample sample_atlas_biome( const lod_world_atlas &atlas, const int abs_x, const int abs_y,
                                 const double elev_m ) noexcept
{
    std::uint8_t b = 0;
    if( !atlas.biome.empty() && atlas.omt_w > 0 && atlas.omt_h > 0 ) {
        const int ox = std::clamp( floor_div( abs_x, OMT_SPAN ) - atlas.omt_origin_x, 0, atlas.omt_w - 1 );
        const int oy = std::clamp( floor_div( abs_y, OMT_SPAN ) - atlas.omt_origin_y, 0, atlas.omt_h - 1 );
        b = atlas.biome[static_cast<std::size_t>( oy * atlas.omt_w + ox )];
    }
    switch( b ) {
        case 1:
            return { { 0.14f, 0.27f, 0.42f }, 0.86f };
        case 2:
            return { { 0.18f, 0.31f, 0.43f }, 0.86f };
        case 3:
            return { { 0.17f, 0.34f, 0.40f }, 0.86f };
        case 4:
            return { { 0.22f, 0.30f, 0.17f }, 0.82f };
        case 5:
            return { { 0.24f, 0.26f, 0.18f }, 0.82f };
        case 6:
            return { { 0.19f, 0.19f, 0.20f }, 0.82f };
        case 7:
            return { { 0.40f, 0.37f, 0.33f }, 0.82f };
        case 8:
            return { { 0.34f, 0.34f, 0.33f }, 0.82f };
        default:
            break;
    }
    std::array<float, 3> grass{ 0.34f, 0.37f, 0.23f };
    if( elev_m > 900.0 ) {
        const float rock_t = static_cast<float>( std::clamp( ( elev_m - 900.0 ) / 900.0, 0.0, 1.0 ) );
        const std::array<float, 3> rock{ 0.39f, 0.36f, 0.33f };
        for( int i = 0; i < 3; ++i ) {
            grass[i] += ( rock[i] - grass[i] ) * rock_t;
        }
    }
    if( elev_m > 1800.0 ) {
        const float snow_t = static_cast<float>( std::clamp( ( elev_m - 1800.0 ) / 700.0, 0.0, 1.0 ) );
        const std::array<float, 3> snow{ 0.72f, 0.75f, 0.79f };
        for( int i = 0; i < 3; ++i ) {
            grass[i] += ( snow[i] - grass[i] ) * snow_t;
        }
    }
    return { grass, 0.82f };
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

    for( int vy = 0; vy < CHUNK_VERTS_SIDE; ++vy ) {
        for( int vx = 0; vx < CHUNK_VERTS_SIDE; ++vx ) {
            const int rx = base_rx + vx * step;
            const int ry = base_ry + vy * step;
            const int ax = st.cache_origin_x + rx;
            const int ay = st.cache_origin_y + ry;
            const double em = sample_atlas_elev( atlas, ax, ay );
            elev[static_cast<std::size_t>( vy * CHUNK_VERTS_SIDE + vx )] = em;
            const biome_sample bm = sample_atlas_biome( atlas, ax, ay, em );
            chunk.verts.push_back( {
                { static_cast<float>( rx ), static_cast<float>( em ), static_cast<float>( ry ) },
                { 0.0f, 1.0f, 0.0f },
                { bm.rgb[0], bm.rgb[1], bm.rgb[2], bm.mat_flag }
            } );
        }
    }

    for( int vy = 0; vy < CHUNK_VERTS_SIDE; ++vy ) {
        for( int vx = 0; vx < CHUNK_VERTS_SIDE; ++vx ) {
            const int x0 = std::max( vx - 1, 0 );
            const int x1 = std::min( vx + 1, CHUNK_VERTS_SIDE - 1 );
            const int y0 = std::max( vy - 1, 0 );
            const int y1 = std::min( vy + 1, CHUNK_VERTS_SIDE - 1 );
            const float dx_span = static_cast<float>( std::max( ( x1 - x0 ) * step, 1 ) );
            const float dz_span = static_cast<float>( std::max( ( y1 - y0 ) * step, 1 ) );
            const float sx = static_cast<float>( ( elev[vy * CHUNK_VERTS_SIDE + x1] - elev[vy * CHUNK_VERTS_SIDE + x0] ) * LOD_VERT_SCALE ) / dx_span;
            const float sz = static_cast<float>( ( elev[y1 * CHUNK_VERTS_SIDE + vx] - elev[y0 * CHUNK_VERTS_SIDE + vx] ) * LOD_VERT_SCALE ) / dz_span;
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
