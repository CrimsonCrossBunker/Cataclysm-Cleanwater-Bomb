#include "legacy_frontends/render3d/render3d_targets.h"

#if defined(TILES)

#include <algorithm>
#include <limits>
#include <string>

#include <SDL3/SDL_properties.h>

#include "domains/systems/debug.h"
#include "legacy_frontends/render3d/render3d_scene_uploads.h"

namespace render3d::detail
{

namespace
{

void release_tex( SDL_GPUDevice *device, SDL_GPUTexture *&tex )
{
    if( tex ) {
        SDL_ReleaseGPUTexture( device, tex );
        tex = nullptr;
    }
}

void release_tb( SDL_GPUDevice *device, SDL_GPUTransferBuffer *&tb )
{
    if( tb ) {
        SDL_ReleaseGPUTransferBuffer( device, tb );
        tb = nullptr;
    }
}

void release_buf( SDL_GPUDevice *device, SDL_GPUBuffer *&buf )
{
    if( buf ) {
        SDL_ReleaseGPUBuffer( device, buf );
        buf = nullptr;
    }
}

void release_pipeline( SDL_GPUDevice *device, SDL_GPUGraphicsPipeline *&pipe )
{
    if( pipe ) {
        SDL_ReleaseGPUGraphicsPipeline( device, pipe );
        pipe = nullptr;
    }
}

void release_slot_targets( SDL_GPUDevice *device, frame_slot &slot, const bool release_instances )
{
    if( slot.color_tex_sdl ) {
        // The wrapper does not own the wrapped GPU texture.
        SDL_DestroyTexture( slot.color_tex_sdl );
        slot.color_tex_sdl = nullptr;
    }
    release_tex( device, slot.color_tex );
    release_tex( device, slot.hdr_tex );
    release_tex( device, slot.water_tex );
    release_tex( device, slot.emissive_tex );
    release_tex( device, slot.cloud_tex );
    release_tex( device, slot.bounce_raw_tex );
    for( SDL_GPUTexture *&bounce : slot.bounce_blur_tex ) {
        release_tex( device, bounce );
    }
    for( auto &level : slot.bloom_tex ) {
        for( SDL_GPUTexture *&bloom : level ) {
            release_tex( device, bloom );
        }
    }
    release_tex( device, slot.depth_tex );
    release_tex( device, slot.ao_raw_tex );
    release_tex( device, slot.ao_tex );
    release_tex( device, slot.shadow_tex );
    slot.shadow_valid = false;
    release_tex( device, slot.light_tex );
    release_tb( device, slot.light_tb );
    release_tex( device, slot.terrain_height_tex );
    release_tb( device, slot.terrain_height_tb );
    slot.terrain_height_serial = 0;
    release_tex( device, slot.terrain_grid_material_tex );
    release_tb( device, slot.terrain_grid_material_tb );
    release_buf( device, slot.terrain_grid_ib );
    slot.terrain_grid_ib_size = 0;
    release_tb( device, slot.terrain_grid_index_tb );
    slot.terrain_grid_index_tb_size = 0;
    release_tex( device, slot.weather_mask_tex );
    release_tb( device, slot.weather_mask_tb );
    slot.terrain_grid_set_hash = 0;
    slot.terrain_grid_pending.clear();
    slot.terrain_grid_valid.clear();
    slot.terrain_grid_resync = true;
    slot.weather_mask_revision = 0;
    slot.light_generations.fill( std::numeric_limits<uint64_t>::max() );
    if( release_instances ) {
        release_tb( device, slot.instance_tb );
        slot.instance_tb_size = 0;
        release_buf( device, slot.instance_vb );
        slot.instance_vb_size = 0;
    }
}

void release_context_pipelines( context &ctx )
{
    SDL_GPUDevice *device = ctx.device;
    release_pipeline( device, ctx.pipeline );
    release_pipeline( device, ctx.pipeline_mrt );
    release_pipeline( device, ctx.pipeline_decal );
    release_pipeline( device, ctx.pipeline_decal_mrt );
    release_pipeline( device, ctx.shadow_pipeline );
    release_pipeline( device, ctx.terrain_grid_pipeline );
    release_pipeline( device, ctx.terrain_grid_pipeline_mrt );
    release_pipeline( device, ctx.terrain_grid_prepass_pipeline );
    release_pipeline( device, ctx.terrain_grid_shadow_pipeline );
    release_pipeline( device, ctx.post_pipeline );
    release_pipeline( device, ctx.post_bloom_pipeline );
    release_pipeline( device, ctx.bloom_extract_pipeline );
    release_pipeline( device, ctx.bloom_blur_pipeline );
    release_pipeline( device, ctx.bounce_extract_pipeline );
    release_pipeline( device, ctx.bounce_blur_pipeline );
    release_pipeline( device, ctx.bounce_apply_pipeline );
    release_pipeline( device, ctx.water_pipeline );
    release_pipeline( device, ctx.precipitation_pipeline );
    release_pipeline( device, ctx.prepass_pipeline );
    release_pipeline( device, ctx.gtao_pipeline );
    release_pipeline( device, ctx.ao_blur_pipeline );
    release_pipeline( device, ctx.cloud_bake_pipeline );
    release_pipeline( device, ctx.pipeline_translucent );
    release_pipeline( device, ctx.sky_pipeline );
    release_pipeline( device, ctx.sky_mrt_pipeline );
}

bool create_slot_core_targets( frame_slot &slot, const int w, const int h )
{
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
    slot.shadow_tex = SDL_CreateGPUTexture( g_ctx.device, &ci );
    if( !slot.shadow_tex ) {
        write_status( "shadow map unavailable: " + std::string( SDL_GetError() ) );
    }
    return true;
}

void create_slot_scene_data_targets( frame_slot &slot )
{
    SDL_GPUTextureCreateInfo ci{};
    ci.type = SDL_GPU_TEXTURETYPE_2D;
    ci.layer_count_or_depth = 1;
    ci.num_levels = 1;
    ci.sample_count = SDL_GPU_SAMPLECOUNT_1;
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
    slot.light_z_origin = 0;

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
}

bool create_slot_post_and_wrapper( SDL_Renderer *renderer, frame_slot &slot,
                                   const int w, const int h )
{
    SDL_GPUTextureCreateInfo ci{};
    ci.type = SDL_GPU_TEXTURETYPE_2D;
    ci.layer_count_or_depth = 1;
    ci.num_levels = 1;
    ci.sample_count = SDL_GPU_SAMPLECOUNT_1;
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
    ci.width = static_cast<Uint32>( ( w + 1 ) / 2 );
    ci.height = static_cast<Uint32>( ( h + 1 ) / 2 );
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
    SDL_SetTextureBlendMode( slot.color_tex_sdl, SDL_BLENDMODE_NONE );
    return true;
}

} // namespace

void context::teardown()
{
    tilt_shift_state = {};
    tilt_shift_shader = {};
    if( device ) {
        drain_frame_slots();
        for( frame_slot &slot : slots ) {
            release_slot_targets( device, slot, true );
        }
        if( glyph_tex ) {
            SDL_DestroyTexture( glyph_tex );
            glyph_tex = nullptr;
        }
        if( compass_tex ) {
            SDL_DestroyTexture( compass_tex );
            compass_tex = nullptr;
        }
        release_tex( device, fallback_tex );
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
        release_buf( device, cube_vb );
        release_buf( device, xquad_vb );
        release_buf( device, quad_vb );
        release_buf( device, flatquad_vb );
        release_context_pipelines( *this );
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

    SDL_FlushRenderer( renderer );
    drain_frame_slots();
    for( frame_slot &slot : g_ctx.slots ) {
        release_slot_targets( g_ctx.device, slot, false );
    }
    for( frame_slot &slot : g_ctx.slots ) {
        if( !create_slot_core_targets( slot, w, h ) ) {
            return false;
        }
        create_slot_scene_data_targets( slot );
        if( !create_slot_post_and_wrapper( renderer, slot, w, h ) ) {
            return false;
        }
    }
    g_ctx.tex_w = w;
    g_ctx.tex_h = h;
    return true;
}

} // namespace render3d::detail

#endif // TILES
