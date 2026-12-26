#include "legacy_frontends/render25d/render25d_gpu.h"

#if defined(TILES)

#include <algorithm>
#include <array>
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

SDL_GPUTexture *create_rt( SDL_GPUDevice *device, SDL_GPUTextureFormat format,
                           int width, int height )
{
    SDL_GPUTextureCreateInfo ci{};
    ci.type = SDL_GPU_TEXTURETYPE_2D;
    ci.format = format;
    ci.usage = SDL_GPU_TEXTUREUSAGE_COLOR_TARGET | SDL_GPU_TEXTUREUSAGE_SAMPLER;
    ci.width = static_cast<Uint32>( width );
    ci.height = static_cast<Uint32>( height );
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
        ctx.albedo_hdr && ctx.emissive_hdr && ctx.gbuffer && ctx.output_rgba8 ) {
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
    ctx.output_rgba8 = create_rt( ctx.device, SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM,
                                  width, height );
    if( !ctx.albedo_hdr || !ctx.emissive_hdr || !ctx.gbuffer || !ctx.output_rgba8 ) {
        DebugLog( D_ERROR, DC_ALL ) << "render25d: failed to create MRT textures: "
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
                                          std::max<std::size_t>( 4096, ctx.instance_capacity * 2 ) );
    const Uint32 bytes = static_cast<Uint32>( new_cap * sizeof( gpu_sprite_instance ) );

    SDL_WaitForGPUIdle( ctx.device );
    if( ctx.instance_tb ) {
        SDL_ReleaseGPUTransferBuffer( ctx.device, ctx.instance_tb );
        ctx.instance_tb = nullptr;
    }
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
        if( ctx.instance_tb ) {
            SDL_ReleaseGPUTransferBuffer( ctx.device, ctx.instance_tb );
            ctx.instance_tb = nullptr;
        }
        release_gpu_buf( ctx.device, ctx.instance_vb );
        return false;
    }
    ctx.instance_capacity = new_cap;
    return true;
}

void teardown_context( context_25d &ctx )
{
    if( ctx.device ) {
        SDL_WaitForGPUIdle( ctx.device );
    }
    release_targets( ctx );
    if( ctx.device ) {
        if( ctx.sprite_mrt_pipeline ) {
            SDL_ReleaseGPUGraphicsPipeline( ctx.device, ctx.sprite_mrt_pipeline );
            ctx.sprite_mrt_pipeline = nullptr;
        }
        if( ctx.tonemap_pipeline ) {
            SDL_ReleaseGPUGraphicsPipeline( ctx.device, ctx.tonemap_pipeline );
            ctx.tonemap_pipeline = nullptr;
        }
        if( ctx.nearest_sampler ) {
            SDL_ReleaseGPUSampler( ctx.device, ctx.nearest_sampler );
            ctx.nearest_sampler = nullptr;
        }
        if( ctx.linear_sampler ) {
            SDL_ReleaseGPUSampler( ctx.device, ctx.linear_sampler );
            ctx.linear_sampler = nullptr;
        }
        if( ctx.instance_tb ) {
            SDL_ReleaseGPUTransferBuffer( ctx.device, ctx.instance_tb );
            ctx.instance_tb = nullptr;
        }
        release_gpu_buf( ctx.device, ctx.instance_vb );
        release_gpu_buf( ctx.device, ctx.quad_vb );
    }
    ctx.instance_capacity = 0;
    ctx.device = nullptr;
    ctx.renderer = nullptr;
    ctx.init_failed = false;
    ctx.frame.clear();
}

} // namespace render25d::detail

#endif // TILES
