#include "legacy_frontends/render25d/render25d_entry.h"

#if defined(TILES)

#include <algorithm>
#include <array>
#include <cstring>
#include <vector>

#include "legacy_frontends/render25d/render25d_capture.h"
#include "legacy_frontends/render25d/render25d_gpu.h"
#include "legacy_frontends/sdl/cata_tiles.h"

namespace render25d
{
namespace
{

struct sprite_batch {
    SDL_GPUTexture *atlas = nullptr;
    Uint32 first = 0;
    Uint32 count = 0;
};

struct frame_uniforms {
    float viewport_size[2];
    float inv_viewport_size[2];
};

struct tonemap_uniforms {
    float exposure;
    float vignette_strength;
    float gamma;
    float pad;
};

void pack_instances( const std::vector<sprite_25d> &sprites,
                     std::vector<gpu_sprite_instance> &out,
                     std::vector<sprite_batch> &batches )
{
    out.clear();
    batches.clear();
    out.reserve( sprites.size() );
    for( const sprite_25d &s : sprites ) {
        gpu_sprite_instance inst{};
        std::memcpy( inst.dst_rect, s.dst_rect.data(), sizeof( inst.dst_rect ) );
        std::memcpy( inst.uv_rect, s.uv_rect.data(), sizeof( inst.uv_rect ) );
        std::memcpy( inst.color_mod, s.color_mod.data(), sizeof( inst.color_mod ) );
        std::memcpy( inst.emissive, s.emissive.data(), sizeof( inst.emissive ) );
        inst.meta[0] = s.angle_rad;
        inst.meta[1] = s.flip_flags;
        inst.meta[2] = s.height_25d;
        inst.meta[3] = s.material_flag;

        const Uint32 idx = static_cast<Uint32>( out.size() );
        out.push_back( inst );
        if( batches.empty() || batches.back().atlas != s.atlas_gpu ) {
            batches.push_back( { s.atlas_gpu, idx, 1 } );
        } else {
            batches.back().count += 1;
        }
    }
}

bool upload_instances( detail::context_25d &ctx, SDL_GPUCommandBuffer *cmd,
                       const std::vector<gpu_sprite_instance> &instances )
{
    if( instances.empty() ) {
        return true;
    }
    const Uint32 bytes = static_cast<Uint32>( instances.size() * sizeof( gpu_sprite_instance ) );
    void *mapped = SDL_MapGPUTransferBuffer( ctx.device, ctx.instance_tb, true );
    if( !mapped ) {
        return false;
    }
    std::memcpy( mapped, instances.data(), bytes );
    SDL_UnmapGPUTransferBuffer( ctx.device, ctx.instance_tb );

    SDL_GPUCopyPass *copy = SDL_BeginGPUCopyPass( cmd );
    if( !copy ) {
        return false;
    }
    SDL_GPUTransferBufferLocation src{};
    src.transfer_buffer = ctx.instance_tb;
    SDL_GPUBufferRegion dst{};
    dst.buffer = ctx.instance_vb;
    dst.size = bytes;
    SDL_UploadToGPUBuffer( copy, &src, &dst, true );
    SDL_EndGPUCopyPass( copy );
    return true;
}

bool run_mrt_sprite_pass( detail::context_25d &ctx, SDL_GPUCommandBuffer *cmd,
                          const std::vector<sprite_batch> &batches )
{
    SDL_GPUColorTargetInfo targets[3]{};
    targets[0].texture = ctx.albedo_hdr;
    targets[0].load_op = SDL_GPU_LOADOP_CLEAR;
    targets[0].store_op = SDL_GPU_STOREOP_STORE;
    targets[0].clear_color = { 0.0f, 0.0f, 0.0f, 1.0f };

    targets[1].texture = ctx.emissive_hdr;
    targets[1].load_op = SDL_GPU_LOADOP_CLEAR;
    targets[1].store_op = SDL_GPU_STOREOP_STORE;
    targets[1].clear_color = { 0.0f, 0.0f, 0.0f, 0.0f };

    targets[2].texture = ctx.gbuffer;
    targets[2].load_op = SDL_GPU_LOADOP_CLEAR;
    targets[2].store_op = SDL_GPU_STOREOP_STORE;
    targets[2].clear_color = { 0.5f, 0.5f, 0.0f, 0.0f };

    SDL_GPURenderPass *pass = SDL_BeginGPURenderPass( cmd, targets, 3, nullptr );
    if( !pass ) {
        return false;
    }
    SDL_BindGPUGraphicsPipeline( pass, ctx.sprite_mrt_pipeline );

    const frame_uniforms ubo{
        { static_cast<float>( ctx.target_w ), static_cast<float>( ctx.target_h ) },
        { 1.0f / static_cast<float>( ctx.target_w ), 1.0f / static_cast<float>( ctx.target_h ) }
    };
    SDL_PushGPUVertexUniformData( cmd, 0, &ubo, sizeof( ubo ) );

    if( !batches.empty() ) {
        SDL_GPUBufferBinding vbs[2]{};
        vbs[0].buffer = ctx.quad_vb;
        vbs[1].buffer = ctx.instance_vb;
        SDL_BindGPUVertexBuffers( pass, 0, vbs, 2 );

        for( const sprite_batch &batch : batches ) {
            SDL_GPUTextureSamplerBinding tex_bind{};
            tex_bind.texture = batch.atlas;
            tex_bind.sampler = ctx.nearest_sampler;
            SDL_BindGPUFragmentSamplers( pass, 0, &tex_bind, 1 );
            SDL_DrawGPUPrimitives( pass, 6, batch.count, 0, batch.first );
        }
    }
    SDL_EndGPURenderPass( pass );
    return true;
}

bool run_tonemap_pass( detail::context_25d &ctx, SDL_GPUCommandBuffer *cmd )
{
    SDL_GPUColorTargetInfo target{};
    target.texture = ctx.output_rgba8;
    target.load_op = SDL_GPU_LOADOP_DONT_CARE;
    target.store_op = SDL_GPU_STOREOP_STORE;

    SDL_GPURenderPass *pass = SDL_BeginGPURenderPass( cmd, &target, 1, nullptr );
    if( !pass ) {
        return false;
    }
    SDL_BindGPUGraphicsPipeline( pass, ctx.tonemap_pipeline );

    const SDL_GPUTextureSamplerBinding samplers[2] = {
        { ctx.albedo_hdr, ctx.linear_sampler },
        { ctx.emissive_hdr, ctx.linear_sampler }
    };
    SDL_BindGPUFragmentSamplers( pass, 0, samplers, 2 );

    const tonemap_uniforms ubo{ 1.0f, 0.08f, 2.2f, 0.0f };
    SDL_PushGPUFragmentUniformData( cmd, 0, &ubo, sizeof( ubo ) );
    SDL_DrawGPUPrimitives( pass, 3, 1, 0, 0 );
    SDL_EndGPURenderPass( pass );
    return true;
}

void draw_captured_rects( SDL_Renderer *renderer, const SDL_FRect &dest,
                          const std::vector<rect_25d> &rects )
{
    if( rects.empty() ) {
        return;
    }
    SDL_SetRenderDrawBlendMode( renderer, SDL_BLENDMODE_BLEND );
    for( const rect_25d &r : rects ) {
        const SDL_FRect frect{ r.x, r.y, r.w, r.h };
        SDL_SetRenderDrawColor( renderer, r.color[0], r.color[1], r.color[2], r.color[3] );
        SDL_RenderFillRect( renderer, &frect );
    }
    static_cast<void>( dest );
    SDL_SetRenderDrawBlendMode( renderer, SDL_BLENDMODE_NONE );
}

} // namespace

bool draw_terrain_window( SDL_Renderer *renderer,
                          const SDL_FRect &dest,
                          const tripoint_bub_ms &view_p,
                          cata_tiles *tilecontext,
                          std::multimap<point, formatted_text> &overlay_strings,
                          color_block_overlay_container &color_blocks )
{
    if( !renderer || !tilecontext || tilecontext->is_isometric() ||
        dest.w < 1.0f || dest.h < 1.0f ) {
        return false;
    }
    SDL_GPUDevice *device = SDL_GetGPURendererDevice( renderer );
    if( !device ) {
        return false;
    }

    const int vp_w = static_cast<int>( dest.w );
    const int vp_h = static_cast<int>( dest.h );
    detail::context_25d &ctx = detail::get_context();
    if( !detail::ensure_pipelines_and_static( ctx, renderer, device ) ||
        !detail::ensure_targets( ctx, renderer, vp_w, vp_h ) ) {
        return false;
    }

    ctx.frame.clear();
    ctx.frame.viewport_w = vp_w;
    ctx.frame.viewport_h = vp_h;
    ctx.frame.origin_x = static_cast<int>( dest.x );
    ctx.frame.origin_y = static_cast<int>( dest.y );
    ctx.frame.tile_w = tilecontext->get_tile_width();
    ctx.frame.tile_h = tilecontext->get_tile_height();

    {
        scoped_capture capture( ctx.frame );
        tilecontext->draw( point( ctx.frame.origin_x, ctx.frame.origin_y ),
                           view_p, vp_w, vp_h, overlay_strings, color_blocks );
    }
    if( !ctx.frame.capture_valid ) {
        return false;
    }

    if( !detail::ensure_instance_capacity( ctx, ctx.frame.sprites.size() ) ) {
        return false;
    }

    SDL_FlushRenderer( renderer );

    std::vector<gpu_sprite_instance> instances;
    std::vector<sprite_batch> batches;
    pack_instances( ctx.frame.sprites, instances, batches );

    SDL_GPUCommandBuffer *cmd = SDL_AcquireGPUCommandBuffer( device );
    if( !cmd ) {
        return false;
    }
    if( !upload_instances( ctx, cmd, instances ) ||
        !run_mrt_sprite_pass( ctx, cmd, batches ) ||
        !run_tonemap_pass( ctx, cmd ) ) {
        SDL_CancelGPUCommandBuffer( cmd );
        return false;
    }
    SDL_SubmitGPUCommandBuffer( cmd );

    SDL_RenderTexture( renderer, ctx.output_sdl, nullptr, &dest );
    draw_captured_rects( renderer, dest, ctx.frame.overlay_rects );
    return true;
}

void teardown()
{
    detail::teardown_context( detail::get_context() );
}

} // namespace render25d

#endif // TILES
