#include "legacy_frontends/render25d/render25d_gpu.h"
#include "legacy_frontends/render25d/render25d_world_grid.h"

#if defined(TILES)

#include <algorithm>
#include <array>
#include <cstring>
#include <string>

#include "domains/systems/debug.h"

namespace render25d::detail
{
namespace
{

void release_gpu_tex( SDL_GPUDevice *device, SDL_GPUTexture *&tex ) noexcept
{
    if( device && tex ) {
        SDL_ReleaseGPUTexture( device, tex );
    }
    tex = nullptr;
}

void release_gpu_buf( SDL_GPUDevice *device, SDL_GPUBuffer *&buf ) noexcept
{
    if( device && buf ) {
        SDL_ReleaseGPUBuffer( device, buf );
    }
    buf = nullptr;
}

void release_gpu_tb( SDL_GPUDevice *device, SDL_GPUTransferBuffer *&tb ) noexcept
{
    if( device && tb ) {
        SDL_ReleaseGPUTransferBuffer( device, tb );
    }
    tb = nullptr;
}

void release_gpu_pipe( SDL_GPUDevice *device, SDL_GPUGraphicsPipeline *&pipe ) noexcept
{
    if( device && pipe ) {
        SDL_ReleaseGPUGraphicsPipeline( device, pipe );
    }
    pipe = nullptr;
}

SDL_GPUTexture *create_rt( SDL_GPUDevice *device, SDL_GPUTextureFormat format,
                           int width, int height )
{
    SDL_GPUTextureCreateInfo ci{};
    ci.type = SDL_GPU_TEXTURETYPE_2D;
    ci.format = format;
    ci.usage = SDL_GPU_TEXTUREUSAGE_COLOR_TARGET | SDL_GPU_TEXTUREUSAGE_SAMPLER;
    ci.width = static_cast<Uint32>( std::max( width, 1 ) );
    ci.height = static_cast<Uint32>( std::max( height, 1 ) );
    ci.layer_count_or_depth = 1;
    ci.num_levels = 1;
    ci.sample_count = SDL_GPU_SAMPLECOUNT_1;
    return SDL_CreateGPUTexture( device, &ci );
}

SDL_GPUTexture *create_depth_rt( SDL_GPUDevice *device, int width, int height )
{
    SDL_GPUTextureCreateInfo ci{};
    ci.type = SDL_GPU_TEXTURETYPE_2D;
    ci.format = SDL_GPU_TEXTUREFORMAT_D32_FLOAT;
    ci.usage = SDL_GPU_TEXTUREUSAGE_DEPTH_STENCIL_TARGET | SDL_GPU_TEXTUREUSAGE_SAMPLER;
    ci.width = static_cast<Uint32>( std::max( width, 1 ) );
    ci.height = static_cast<Uint32>( std::max( height, 1 ) );
    ci.layer_count_or_depth = 1;
    ci.num_levels = 1;
    ci.sample_count = SDL_GPU_SAMPLECOUNT_1;
    return SDL_CreateGPUTexture( device, &ci );
}

} // namespace

context_25d &get_context()
{
    static context_25d ctx;
    return ctx;
}

void release_targets( context_25d &ctx )
{
    if( ctx.output_sdl ) {
        SDL_DestroyTexture( ctx.output_sdl );
        ctx.output_sdl = nullptr;
    }
    release_gpu_tex( ctx.device, ctx.albedo_hdr );
    release_gpu_tex( ctx.device, ctx.emissive_hdr );
    release_gpu_tex( ctx.device, ctx.gbuffer );
    release_gpu_tex( ctx.device, ctx.world_pos_rt );
    release_gpu_tex( ctx.device, ctx.depth_tex );
    release_gpu_tex( ctx.device, ctx.lit_hdr );
    release_gpu_tex( ctx.device, ctx.scene_hdr );
    for( int i = 0; i < BLOOM_LEVELS; ++i ) {
        release_gpu_tex( ctx.device, ctx.bloom_a[i] );
        release_gpu_tex( ctx.device, ctx.bloom_b[i] );
        ctx.bloom_w[i] = 0;
        ctx.bloom_h[i] = 0;
    }
    release_gpu_tex( ctx.device, ctx.output_rgba8 );
    ctx.target_w = 0;
    ctx.target_h = 0;
}

bool ensure_targets( context_25d &ctx, SDL_Renderer *renderer, int width, int height )
{
    if( !ctx.device || !renderer || width <= 0 || height <= 0 ) {
        return false;
    }
    if( ctx.target_w == width && ctx.target_h == height && ctx.output_sdl &&
        ctx.albedo_hdr && ctx.emissive_hdr && ctx.gbuffer && ctx.world_pos_rt &&
        ctx.depth_tex && ctx.lit_hdr && ctx.scene_hdr && ctx.bloom_a[0] &&
        ctx.bloom_b[0] && ctx.output_rgba8 ) {
        return true;
    }
    SDL_WaitForGPUIdle( ctx.device );
    release_targets( ctx );

    ctx.albedo_hdr = create_rt( ctx.device, SDL_GPU_TEXTUREFORMAT_R16G16B16A16_FLOAT,
                                width, height );
    ctx.emissive_hdr = create_rt( ctx.device, SDL_GPU_TEXTUREFORMAT_R16G16B16A16_FLOAT,
                                  width, height );
    ctx.gbuffer = create_rt( ctx.device, SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM,
                             width, height );
    ctx.world_pos_rt = create_rt( ctx.device, SDL_GPU_TEXTUREFORMAT_R16G16B16A16_FLOAT,
                                  width, height );
    ctx.depth_tex = create_depth_rt( ctx.device, width, height );
    if( !ctx.shadow_map_tex ) {
        ctx.shadow_map_tex = create_depth_rt( ctx.device, SHADOW_MAP_SIZE, SHADOW_MAP_SIZE );
    }
    ctx.lit_hdr = create_rt( ctx.device, SDL_GPU_TEXTUREFORMAT_R16G16B16A16_FLOAT,
                             width, height );
    ctx.scene_hdr = create_rt( ctx.device, SDL_GPU_TEXTUREFORMAT_R16G16B16A16_FLOAT,
                               width, height );
    ctx.output_rgba8 = create_rt( ctx.device, SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM,
                                  width, height );
    bool ok = ctx.albedo_hdr && ctx.emissive_hdr && ctx.gbuffer && ctx.world_pos_rt &&
              ctx.depth_tex && ctx.shadow_map_tex && ctx.lit_hdr && ctx.scene_hdr &&
              ctx.output_rgba8;
    for( int i = 0; i < BLOOM_LEVELS && ok; ++i ) {
        const int div = 1 << ( i + 1 );
        ctx.bloom_w[i] = std::max( 1, ( width + div - 1 ) / div );
        ctx.bloom_h[i] = std::max( 1, ( height + div - 1 ) / div );
        ctx.bloom_a[i] = create_rt( ctx.device, SDL_GPU_TEXTUREFORMAT_R16G16B16A16_FLOAT,
                                    ctx.bloom_w[i], ctx.bloom_h[i] );
        ctx.bloom_b[i] = create_rt( ctx.device, SDL_GPU_TEXTUREFORMAT_R16G16B16A16_FLOAT,
                                    ctx.bloom_w[i], ctx.bloom_h[i] );
        ok = ctx.bloom_a[i] && ctx.bloom_b[i];
    }
    if( !ok ) {
        DebugLog( D_ERROR, DC_ALL ) << "render25d: failed to create HDR/Bloom targets: "
                                    << SDL_GetError();
        release_targets( ctx );
        return false;
    }

    SDL_PropertiesID props = SDL_CreateProperties();
    SDL_SetPointerProperty( props, SDL_PROP_TEXTURE_CREATE_GPU_TEXTURE_POINTER,
                            ctx.output_rgba8 );
    SDL_SetNumberProperty( props, SDL_PROP_TEXTURE_CREATE_FORMAT_NUMBER,
                           SDL_PIXELFORMAT_ABGR8888 );
    SDL_SetNumberProperty( props, SDL_PROP_TEXTURE_CREATE_WIDTH_NUMBER, width );
    SDL_SetNumberProperty( props, SDL_PROP_TEXTURE_CREATE_HEIGHT_NUMBER, height );
    SDL_SetNumberProperty( props, SDL_PROP_TEXTURE_CREATE_ACCESS_NUMBER,
                           SDL_TEXTUREACCESS_STATIC );
    ctx.output_sdl = SDL_CreateTextureWithProperties( renderer, props );
    SDL_DestroyProperties( props );
    if( !ctx.output_sdl ) {
        DebugLog( D_ERROR, DC_ALL ) << "render25d: wrapping output GPU texture failed: "
                                    << SDL_GetError();
        release_targets( ctx );
        return false;
    }
    SDL_SetTextureScaleMode( ctx.output_sdl, SDL_SCALEMODE_NEAREST );
    SDL_SetTextureBlendMode( ctx.output_sdl, SDL_BLENDMODE_NONE );
    ctx.target_w = width;
    ctx.target_h = height;
    return true;
}

bool ensure_instance_capacity( context_25d &ctx, std::size_t count )
{
    if( !ctx.device || count == 0 ) {
        return true;
    }
    if( count <= ctx.instance_capacity && ctx.instance_vb && ctx.instance_tb ) {
        return true;
    }
    const std::size_t new_cap = std::max( count,
                                          std::max<std::size_t>( 16384, ctx.instance_capacity * 2 ) );
    const Uint32 bytes = static_cast<Uint32>( new_cap * sizeof( gpu_quad_3d ) );

    SDL_WaitForGPUIdle( ctx.device );
    release_gpu_tb( ctx.device, ctx.instance_tb );
    release_gpu_buf( ctx.device, ctx.instance_vb );
    ctx.instance_capacity = 0;

    SDL_GPUBufferCreateInfo bi{};
    bi.usage = SDL_GPU_BUFFERUSAGE_VERTEX;
    bi.size = bytes;
    ctx.instance_vb = SDL_CreateGPUBuffer( ctx.device, &bi );

    SDL_GPUTransferBufferCreateInfo tbi{};
    tbi.usage = SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD;
    tbi.size = bytes;
    ctx.instance_tb = SDL_CreateGPUTransferBuffer( ctx.device, &tbi );
    if( !ctx.instance_vb || !ctx.instance_tb ) {
        DebugLog( D_ERROR, DC_ALL ) << "render25d: failed to allocate instance buffers: "
                                    << SDL_GetError();
        release_gpu_tb( ctx.device, ctx.instance_tb );
        release_gpu_buf( ctx.device, ctx.instance_vb );
        return false;
    }
    ctx.instance_capacity = new_cap;
    return true;
}

bool ensure_particle_capacity( context_25d &ctx, std::size_t count )
{
    if( !ctx.device || count == 0 ) {
        return true;
    }
    if( count <= ctx.particle_capacity && ctx.particle_vb && ctx.particle_tb ) {
        return true;
    }
    const std::size_t new_cap = std::max( count,
                                          std::max<std::size_t>( 1024, ctx.particle_capacity * 2 ) );
    const Uint32 bytes = static_cast<Uint32>( new_cap * sizeof( gpu_particle_instance ) );

    SDL_WaitForGPUIdle( ctx.device );
    release_gpu_tb( ctx.device, ctx.particle_tb );
    release_gpu_buf( ctx.device, ctx.particle_vb );
    ctx.particle_capacity = 0;

    SDL_GPUBufferCreateInfo bi{};
    bi.usage = SDL_GPU_BUFFERUSAGE_VERTEX;
    bi.size = bytes;
    ctx.particle_vb = SDL_CreateGPUBuffer( ctx.device, &bi );

    SDL_GPUTransferBufferCreateInfo tbi{};
    tbi.usage = SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD;
    tbi.size = bytes;
    ctx.particle_tb = SDL_CreateGPUTransferBuffer( ctx.device, &tbi );
    if( !ctx.particle_vb || !ctx.particle_tb ) {
        release_gpu_tb( ctx.device, ctx.particle_tb );
        release_gpu_buf( ctx.device, ctx.particle_vb );
        return false;
    }
    ctx.particle_capacity = new_cap;
    return true;
}

bool ensure_tile_grid_texture( context_25d &ctx, int width, int height )
{
    const int gw = std::max( width, 1 );
    const int gh = std::max( height, 1 );
    if( ctx.tile_grid_tex && ctx.tile_grid_tb &&
        ctx.tile_grid_w == gw && ctx.tile_grid_h == gh ) {
        return true;
    }
    SDL_WaitForGPUIdle( ctx.device );
    release_gpu_tb( ctx.device, ctx.tile_grid_tb );
    release_gpu_tex( ctx.device, ctx.tile_grid_tex );
    ctx.tile_grid_w = 0;
    ctx.tile_grid_h = 0;

    SDL_GPUTextureCreateInfo ci{};
    ci.type = SDL_GPU_TEXTURETYPE_2D;
    ci.format = SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM;
    ci.usage = SDL_GPU_TEXTUREUSAGE_SAMPLER;
    ci.width = static_cast<Uint32>( gw );
    ci.height = static_cast<Uint32>( gh );
    ci.layer_count_or_depth = 1;
    ci.num_levels = 1;
    ci.sample_count = SDL_GPU_SAMPLECOUNT_1;
    ctx.tile_grid_tex = SDL_CreateGPUTexture( ctx.device, &ci );

    SDL_GPUTransferBufferCreateInfo tbi{};
    tbi.usage = SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD;
    tbi.size = static_cast<Uint32>( gw * gh * 4 );
    ctx.tile_grid_tb = SDL_CreateGPUTransferBuffer( ctx.device, &tbi );
    if( !ctx.tile_grid_tex || !ctx.tile_grid_tb ) {
        release_gpu_tb( ctx.device, ctx.tile_grid_tb );
        release_gpu_tex( ctx.device, ctx.tile_grid_tex );
        return false;
    }
    ctx.tile_grid_w = gw;
    ctx.tile_grid_h = gh;
    return true;
}

void teardown_context( context_25d &ctx )
{
    if( ctx.device ) {
        SDL_WaitForGPUIdle( ctx.device );
    }
    ctx.sidecars.clear( ctx.device );
    ctx.effects.clear();
    release_mesh_library( ctx );
    release_lod_terrain( ctx );
    clear_world_snapshot();
    release_targets( ctx );
    if( ctx.device ) {
        release_gpu_pipe( ctx.device, ctx.shadow_pipeline );
        release_gpu_pipe( ctx.device, ctx.sprite_mrt_pipeline );
        release_gpu_pipe( ctx.device, ctx.sprite_mrt_overlay_pipeline );
        release_gpu_pipe( ctx.device, ctx.lighting_pipeline );
        release_gpu_pipe( ctx.device, ctx.water_pipeline );
        release_gpu_pipe( ctx.device, ctx.particles_pipeline );
        release_gpu_pipe( ctx.device, ctx.bloom_extract_pipeline );
        release_gpu_pipe( ctx.device, ctx.bloom_blur_pipeline );
        release_gpu_pipe( ctx.device, ctx.tonemap_pipeline );
        if( ctx.nearest_sampler ) {
            SDL_ReleaseGPUSampler( ctx.device, ctx.nearest_sampler );
            ctx.nearest_sampler = nullptr;
        }
        if( ctx.linear_sampler ) {
            SDL_ReleaseGPUSampler( ctx.device, ctx.linear_sampler );
            ctx.linear_sampler = nullptr;
        }
        release_gpu_tb( ctx.device, ctx.instance_tb );
        release_gpu_buf( ctx.device, ctx.instance_vb );
        release_gpu_tb( ctx.device, ctx.particle_tb );
        release_gpu_buf( ctx.device, ctx.particle_vb );
        release_gpu_buf( ctx.device, ctx.quad_vb );
        release_gpu_tb( ctx.device, ctx.tile_grid_tb );
        release_gpu_tex( ctx.device, ctx.tile_grid_tex );
        release_gpu_tex( ctx.device, ctx.fallback_emissive );
        release_gpu_tex( ctx.device, ctx.fallback_normal );
        release_gpu_tex( ctx.device, ctx.shadow_map_tex );
    }
    ctx.instance_capacity = 0;
    ctx.particle_capacity = 0;
    ctx.tile_grid_w = 0;
    ctx.tile_grid_h = 0;
    ctx.device = nullptr;
    ctx.renderer = nullptr;
    ctx.init_failed = false;
    ctx.last_camera_valid = false;
    ctx.frame.clear();
}

} // namespace render25d::detail

#endif // TILES
