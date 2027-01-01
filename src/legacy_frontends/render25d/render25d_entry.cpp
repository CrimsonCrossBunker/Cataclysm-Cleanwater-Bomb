#include "legacy_frontends/render25d/render25d_entry.h"

#if defined(TILES)

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstring>
#include <vector>

#include "domains/character/character.h"
#include "domains/map/map.h"
#include "domains/systems/options.h"
#include "legacy_frontends/legacy_world_globals.h"
#include "legacy_frontends/render25d/render25d_capture.h"
#include "legacy_frontends/render25d/render25d_gpu.h"
#include "legacy_frontends/render25d/render25d_hd2d_scene.h"
#include "legacy_frontends/render25d/render25d_world_grid.h"
#include "legacy_frontends/sdl/cata_tiles.h"

namespace render25d
{
namespace
{

constexpr std::size_t MAX_LIGHTS = 32;

struct frame_uniforms {
    float view_proj[16];
    float grid_offset[4];
};

struct particle_frame_uniforms {
    float viewport_size[2];
    float inv_viewport_size[2];
};

struct shadow_uniforms {
    float sun_view_proj[16];
};

struct lighting_uniforms {
    float sun_view_proj[16];
    float viewport_and_tile[4];
    float grid_bounds[4];
    float sun_params[4];
    float sun_color[4];
    float ambient_color[4];
    float light_meta[4];
    float cam_eye_params[4];
    float cam_right[4]; // xyz = camera right, w = tan(fov_y/2) * aspect
    float cam_up[4];    // xyz = camera up,    w = tan(fov_y/2)
    float cam_fwd[4];   // xyz = camera fwd,   w = static_cast<float>( f.terrain_ref_m )
    float lights_pos_rad[MAX_LIGHTS][4];
    float lights_col_flicker[MAX_LIGHTS][4];
};

struct water_uniforms {
    float viewport_and_tile[4];
    float grid_bounds[4];
    float env_params[4];
    float sun_dir_and_color[4];
};

struct bloom_extract_uniforms {
    float threshold;
    float knee;
    float emissive_boost;
    float pad;
};

struct bloom_blur_uniforms {
    float texel_step[2];
    float pad0;
    float pad1;
};

struct tonemap_uniforms {
    float tone_params[4]; // exposure, bloom_strength, vignette_strength, gamma
    float dof_params[4];  // dof_strength, focus_depth, inv_vp_w, inv_vp_h
};

float elapsed_seconds() noexcept
{
    using clock = std::chrono::steady_clock;
    static const clock::time_point start = clock::now();
    return std::chrono::duration<float>( clock::now() - start ).count();
}

bool upload_frame_resources( detail::context_25d &ctx, SDL_GPUCommandBuffer *cmd,
                             const std::vector<gpu_quad_3d> &instances,
                             const std::vector<gpu_particle_instance> &particles )
{
    const bool has_inst = !instances.empty();
    const bool has_part = !particles.empty();
    const bool has_grid = !ctx.frame.grid_rgba.empty() && ctx.frame.grid_w > 0 &&
                          ctx.frame.grid_h > 0;
    if( !has_inst && !has_part && !has_grid ) {
        return true;
    }

    if( has_inst ) {
        const Uint32 bytes = static_cast<Uint32>( instances.size() * sizeof( gpu_quad_3d ) );
        void *mapped = SDL_MapGPUTransferBuffer( ctx.device, ctx.instance_tb, true );
        if( !mapped ) {
            return false;
        }
        std::memcpy( mapped, instances.data(), bytes );
        SDL_UnmapGPUTransferBuffer( ctx.device, ctx.instance_tb );
    }
    if( has_part ) {
        const Uint32 bytes = static_cast<Uint32>( particles.size() * sizeof( gpu_particle_instance ) );
        void *mapped = SDL_MapGPUTransferBuffer( ctx.device, ctx.particle_tb, true );
        if( !mapped ) {
            return false;
        }
        std::memcpy( mapped, particles.data(), bytes );
        SDL_UnmapGPUTransferBuffer( ctx.device, ctx.particle_tb );
    }
    if( has_grid ) {
        const Uint32 bytes = static_cast<Uint32>( ctx.frame.grid_rgba.size() );
        void *mapped = SDL_MapGPUTransferBuffer( ctx.device, ctx.tile_grid_tb, true );
        if( !mapped ) {
            return false;
        }
        std::memcpy( mapped, ctx.frame.grid_rgba.data(), bytes );
        SDL_UnmapGPUTransferBuffer( ctx.device, ctx.tile_grid_tb );
    }

    SDL_GPUCopyPass *copy = SDL_BeginGPUCopyPass( cmd );
    if( !copy ) {
        return false;
    }
    if( has_inst ) {
        SDL_GPUTransferBufferLocation src{};
        src.transfer_buffer = ctx.instance_tb;
        SDL_GPUBufferRegion dst{};
        dst.buffer = ctx.instance_vb;
        dst.size = static_cast<Uint32>( instances.size() * sizeof( gpu_quad_3d ) );
        SDL_UploadToGPUBuffer( copy, &src, &dst, true );
    }
    if( has_part ) {
        SDL_GPUTransferBufferLocation src{};
        src.transfer_buffer = ctx.particle_tb;
        SDL_GPUBufferRegion dst{};
        dst.buffer = ctx.particle_vb;
        dst.size = static_cast<Uint32>( particles.size() * sizeof( gpu_particle_instance ) );
        SDL_UploadToGPUBuffer( copy, &src, &dst, true );
    }
    if( has_grid ) {
        SDL_GPUTextureTransferInfo src{};
        src.transfer_buffer = ctx.tile_grid_tb;
        src.pixels_per_row = static_cast<Uint32>( ctx.frame.grid_w );
        src.rows_per_layer = static_cast<Uint32>( ctx.frame.grid_h );
        SDL_GPUTextureRegion dst{};
        dst.texture = ctx.tile_grid_tex;
        dst.w = static_cast<Uint32>( ctx.frame.grid_w );
        dst.h = static_cast<Uint32>( ctx.frame.grid_h );
        dst.d = 1;
        SDL_UploadToGPUTexture( copy, &src, &dst, true );
    }
    SDL_EndGPUCopyPass( copy );
    return true;
}

void draw_quad_batches( SDL_GPURenderPass *pass, detail::context_25d &ctx,
                        const std::vector<quad_batch_3d> &batches )
{
    for( const quad_batch_3d &batch : batches ) {
        const SDL_GPUTextureSamplerBinding tex_binds[3] = {
            { batch.atlas, ctx.nearest_sampler },
            { batch.emissive, ctx.nearest_sampler },
            { batch.normal, ctx.nearest_sampler }
        };
        SDL_BindGPUFragmentSamplers( pass, 0, tex_binds, 3 );
        SDL_DrawGPUPrimitives( pass, 6, batch.count, 0, batch.first );
    }
}

bool run_shadow_map_pass( detail::context_25d &ctx, SDL_GPUCommandBuffer *cmd,
                          const camera_3d_state &cam,
                          const std::vector<quad_batch_3d> &opaque_batches,
                          const std::vector<mesh_batch_3d> &mesh_batches,
                          const bool shadows_on )
{
    SDL_GPUDepthStencilTargetInfo depth_target{};
    depth_target.texture = ctx.shadow_map_tex;
    depth_target.load_op = SDL_GPU_LOADOP_CLEAR;
    depth_target.store_op = SDL_GPU_STOREOP_STORE;
    depth_target.clear_depth = 1.0f;

    SDL_GPURenderPass *pass = SDL_BeginGPURenderPass( cmd, nullptr, 0, &depth_target );
    if( !pass ) {
        return false;
    }
    if( shadows_on && ( !opaque_batches.empty() || !mesh_batches.empty() ) ) {
        shadow_uniforms ubo{};
        std::memcpy( ubo.sun_view_proj, cam.sun_view_proj.data(), sizeof( ubo.sun_view_proj ) );
        SDL_PushGPUVertexUniformData( cmd, 0, &ubo, sizeof( ubo ) );

        if( !opaque_batches.empty() ) {
            SDL_BindGPUGraphicsPipeline( pass, ctx.shadow_pipeline );
            SDL_GPUBufferBinding vbs[2]{};
            vbs[0].buffer = ctx.quad_vb;
            vbs[1].buffer = ctx.instance_vb;
            SDL_BindGPUVertexBuffers( pass, 0, vbs, 2 );

            for( const quad_batch_3d &batch : opaque_batches ) {
                const SDL_GPUTextureSamplerBinding bind{ batch.atlas, ctx.nearest_sampler };
                SDL_BindGPUFragmentSamplers( pass, 0, &bind, 1 );
                SDL_DrawGPUPrimitives( pass, 6, batch.count, 0, batch.first );
            }
        }
        detail::draw_mesh_shadow_pass( pass, ctx, mesh_batches );
    }
    SDL_EndGPURenderPass( pass );
    return true;
}

bool run_mrt_sprite_pass( detail::context_25d &ctx, SDL_GPUCommandBuffer *cmd,
                          const camera_3d_state &cam,
                          const std::vector<quad_batch_3d> &opaque_batches,
                          const std::vector<quad_batch_3d> &overlay_batches,
                          const std::vector<mesh_batch_3d> &mesh_batches )
{
    SDL_GPUColorTargetInfo targets[4]{};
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
    targets[2].clear_color = { 0.5f, 1.0f, 0.5f, 0.0f };

    targets[3].texture = ctx.world_pos_rt;
    targets[3].load_op = SDL_GPU_LOADOP_CLEAR;
    targets[3].store_op = SDL_GPU_STOREOP_STORE;
    targets[3].clear_color = { -999.0f, -999.0f, 0.0f, 0.0f };

    SDL_GPUDepthStencilTargetInfo depth_target{};
    depth_target.texture = ctx.depth_tex;
    depth_target.load_op = SDL_GPU_LOADOP_CLEAR;
    depth_target.store_op = SDL_GPU_STOREOP_STORE;
    depth_target.clear_depth = 1.0f;

    SDL_GPURenderPass *pass = SDL_BeginGPURenderPass( cmd, targets, 4, &depth_target );
    if( !pass ) {
        return false;
    }

    frame_uniforms ubo{};
    std::memcpy( ubo.view_proj, cam.view_proj.data(), sizeof( ubo.view_proj ) );
    ubo.grid_offset[0] = cam.grid_offset_x;
    ubo.grid_offset[1] = cam.grid_offset_y;
    ubo.grid_offset[2] = cam.focus_depth;
    ubo.grid_offset[3] = 0.0f;
    SDL_PushGPUVertexUniformData( cmd, 0, &ubo, sizeof( ubo ) );

    if( !opaque_batches.empty() || !overlay_batches.empty() ) {
        SDL_GPUBufferBinding vbs[2]{};
        vbs[0].buffer = ctx.quad_vb;
        vbs[1].buffer = ctx.instance_vb;
        SDL_BindGPUVertexBuffers( pass, 0, vbs, 2 );

        if( !opaque_batches.empty() ) {
            SDL_BindGPUGraphicsPipeline( pass, ctx.sprite_mrt_pipeline );
            draw_quad_batches( pass, ctx, opaque_batches );
        }
        detail::draw_mesh_mrt_pass( pass, ctx, mesh_batches );
        detail::draw_lod_terrain_mrt_pass( pass, ctx, cmd, cam );
        if( !overlay_batches.empty() ) {
            SDL_PushGPUVertexUniformData( cmd, 0, &ubo, sizeof( ubo ) );
            SDL_BindGPUVertexBuffers( pass, 0, vbs, 2 );
            SDL_BindGPUGraphicsPipeline( pass, ctx.sprite_mrt_overlay_pipeline );
            draw_quad_batches( pass, ctx, overlay_batches );
        }
    } else if( !mesh_batches.empty() ) {
        detail::draw_mesh_mrt_pass( pass, ctx, mesh_batches );
        detail::draw_lod_terrain_mrt_pass( pass, ctx, cmd, cam );
    } else {
        detail::draw_lod_terrain_mrt_pass( pass, ctx, cmd, cam );
    }
    SDL_EndGPURenderPass( pass );
    return true;
}

bool run_lighting_pass( detail::context_25d &ctx, SDL_GPUCommandBuffer *cmd,
                        const camera_3d_state &cam,
                        const bool shadows_on, const bool ssao_on, const bool debug_on )
{
    SDL_GPUColorTargetInfo target{};
    target.texture = ctx.lit_hdr;
    target.load_op = SDL_GPU_LOADOP_DONT_CARE;
    target.store_op = SDL_GPU_STOREOP_STORE;

    SDL_GPURenderPass *pass = SDL_BeginGPURenderPass( cmd, &target, 1, nullptr );
    if( !pass ) {
        return false;
    }
    SDL_BindGPUGraphicsPipeline( pass, ctx.lighting_pipeline );

    const SDL_GPUTextureSamplerBinding samplers[7] = {
        { ctx.albedo_hdr, ctx.nearest_sampler },
        { ctx.emissive_hdr, ctx.nearest_sampler },
        { ctx.gbuffer, ctx.nearest_sampler },
        { ctx.tile_grid_tex, ctx.nearest_sampler },
        { ctx.world_pos_rt, ctx.nearest_sampler },
        { ctx.shadow_map_tex, ctx.nearest_sampler },
        { ctx.depth_tex, ctx.nearest_sampler }
    };
    SDL_BindGPUFragmentSamplers( pass, 0, samplers, 7 );

    const frame_25d &f = ctx.frame;
    const float tw = static_cast<float>( std::max( f.tile_w, 1 ) );
    const float th = static_cast<float>( std::max( f.tile_h, 1 ) );
    lighting_uniforms ubo{};
    std::memcpy( ubo.sun_view_proj, cam.sun_view_proj.data(), sizeof( ubo.sun_view_proj ) );
    ubo.viewport_and_tile[0] = static_cast<float>( ctx.target_w );
    ubo.viewport_and_tile[1] = static_cast<float>( ctx.target_h );
    ubo.viewport_and_tile[2] = tw;
    ubo.viewport_and_tile[3] = th;
    ubo.grid_bounds[0] = cam.grid_offset_x;
    ubo.grid_bounds[1] = cam.grid_offset_y;
    ubo.grid_bounds[2] = static_cast<float>( std::max( f.grid_w, 1 ) );
    ubo.grid_bounds[3] = static_cast<float>( std::max( f.grid_h, 1 ) );
    ubo.sun_params[0] = f.sun_dir_x;
    ubo.sun_params[1] = f.sun_dir_y;
    ubo.sun_params[2] = f.sun_elevation;
    ubo.sun_params[3] = f.daylight;
    ubo.sun_color[0] = f.sun_color[0];
    ubo.sun_color[1] = f.sun_color[1];
    ubo.sun_color[2] = f.sun_color[2];
    ubo.sun_color[3] = shadows_on ? 1.0f : 0.0f;
    ubo.ambient_color[0] = f.ambient_color[0];
    ubo.ambient_color[1] = f.ambient_color[1];
    ubo.ambient_color[2] = f.ambient_color[2];
    ubo.ambient_color[3] = f.time_sec;

    const std::size_t n_lights = std::min( f.lights.size(), MAX_LIGHTS );
    ubo.light_meta[0] = static_cast<float>( n_lights );
    ubo.light_meta[1] = debug_on ? 1.0f : 0.0f;
    ubo.light_meta[2] = cam.focus_depth;
    ubo.light_meta[3] = ( cam.hd2d_enabled && f.far_terrain_active ) ? 1.0f : -10.0f;
    ubo.cam_eye_params[0] = cam.eye_x;
    ubo.cam_eye_params[1] = cam.eye_y;
    ubo.cam_eye_params[2] = cam.eye_z;
    ubo.cam_eye_params[3] = ( cam.hd2d_enabled && ssao_on ) ? 1.0f : 0.0f;
    {
        const float sin_p = std::sin( cam.pitch_rad );
        const float cos_p = std::cos( cam.pitch_rad );
        const float sin_y = std::sin( cam.yaw_rad );
        const float cos_y = std::cos( cam.yaw_rad );
        const float half_tan = std::tan( cam.fov_y_rad * 0.5f );
        ubo.cam_right[0] = cos_y;
        ubo.cam_right[1] = 0.0f;
        ubo.cam_right[2] = -sin_y;
        ubo.cam_right[3] = half_tan * cam.aspect;
        ubo.cam_up[0] = -sin_p * sin_y;
        ubo.cam_up[1] = cos_p;
        ubo.cam_up[2] = -sin_p * cos_y;
        ubo.cam_up[3] = half_tan;
        ubo.cam_fwd[0] = -cos_p * sin_y;
        ubo.cam_fwd[1] = -sin_p;
        ubo.cam_fwd[2] = -cos_p * cos_y;
        ubo.cam_fwd[3] = static_cast<float>( f.terrain_ref_m );
    }
    for( std::size_t i = 0; i < n_lights; ++i ) {
        const light_25d &l = f.lights[i];
        ubo.lights_pos_rad[i][0] = ( l.x - f.grid_origin_px_x ) / tw;
        ubo.lights_pos_rad[i][1] = ( l.y - f.grid_origin_px_y ) / th;
        ubo.lights_pos_rad[i][2] = l.radius / tw;
        ubo.lights_pos_rad[i][3] = l.intensity;
        ubo.lights_col_flicker[i][0] = l.color[0];
        ubo.lights_col_flicker[i][1] = l.color[1];
        ubo.lights_col_flicker[i][2] = l.color[2];
        ubo.lights_col_flicker[i][3] = l.flicker;
    }

    SDL_PushGPUFragmentUniformData( cmd, 0, &ubo, sizeof( ubo ) );
    SDL_DrawGPUPrimitives( pass, 3, 1, 0, 0 );
    SDL_EndGPURenderPass( pass );
    return true;
}

bool run_water_pass( detail::context_25d &ctx, SDL_GPUCommandBuffer *cmd,
                     const bool water_on )
{
    SDL_GPUColorTargetInfo target{};
    target.texture = ctx.scene_hdr;
    target.load_op = SDL_GPU_LOADOP_DONT_CARE;
    target.store_op = SDL_GPU_STOREOP_STORE;

    SDL_GPURenderPass *pass = SDL_BeginGPURenderPass( cmd, &target, 1, nullptr );
    if( !pass ) {
        return false;
    }
    SDL_BindGPUGraphicsPipeline( pass, ctx.water_pipeline );
    const SDL_GPUTextureSamplerBinding samplers[4] = {
        { ctx.lit_hdr, ctx.linear_sampler },
        { ctx.gbuffer, ctx.nearest_sampler },
        { ctx.tile_grid_tex, ctx.nearest_sampler },
        { ctx.world_pos_rt, ctx.nearest_sampler }
    };
    SDL_BindGPUFragmentSamplers( pass, 0, samplers, 4 );

    const frame_25d &f = ctx.frame;
    const water_uniforms ubo{
        {
            static_cast<float>( ctx.target_w ), static_cast<float>( ctx.target_h ),
            static_cast<float>( std::max( f.tile_w, 1 ) ),
            static_cast<float>( std::max( f.tile_h, 1 ) )
        },
        {
            f.grid_origin_px_x, f.grid_origin_px_y,
            static_cast<float>( std::max( f.grid_w, 1 ) ),
            static_cast<float>( std::max( f.grid_h, 1 ) )
        },
        { f.time_sec, f.rain_intensity, f.daylight, water_on ? 1.0f : 0.0f },
        { f.sun_dir_x, f.sun_dir_y, f.sun_color[0], f.sun_color[1] }
    };
    SDL_PushGPUFragmentUniformData( cmd, 0, &ubo, sizeof( ubo ) );
    SDL_DrawGPUPrimitives( pass, 3, 1, 0, 0 );
    SDL_EndGPURenderPass( pass );
    return true;
}

bool run_particles_pass( detail::context_25d &ctx, SDL_GPUCommandBuffer *cmd,
                         const std::size_t count )
{
    if( count == 0 ) {
        return true;
    }
    SDL_GPUColorTargetInfo target{};
    target.texture = ctx.scene_hdr;
    target.load_op = SDL_GPU_LOADOP_LOAD;
    target.store_op = SDL_GPU_STOREOP_STORE;

    SDL_GPURenderPass *pass = SDL_BeginGPURenderPass( cmd, &target, 1, nullptr );
    if( !pass ) {
        return false;
    }
    SDL_BindGPUGraphicsPipeline( pass, ctx.particles_pipeline );
    const particle_frame_uniforms ubo{
        { static_cast<float>( ctx.target_w ), static_cast<float>( ctx.target_h ) },
        { 1.0f / static_cast<float>( ctx.target_w ), 1.0f / static_cast<float>( ctx.target_h ) }
    };
    SDL_PushGPUVertexUniformData( cmd, 0, &ubo, sizeof( ubo ) );

    SDL_GPUBufferBinding vbs[2]{};
    vbs[0].buffer = ctx.quad_vb;
    vbs[1].buffer = ctx.particle_vb;
    SDL_BindGPUVertexBuffers( pass, 0, vbs, 2 );
    SDL_DrawGPUPrimitives( pass, 6, static_cast<Uint32>( count ), 0, 0 );
    SDL_EndGPURenderPass( pass );
    return true;
}

bool run_bloom_passes( detail::context_25d &ctx, SDL_GPUCommandBuffer *cmd,
                       const bool bloom_on )
{
    if( !bloom_on ) {
        SDL_GPUColorTargetInfo target{};
        target.texture = ctx.bloom_a[0];
        target.load_op = SDL_GPU_LOADOP_CLEAR;
        target.store_op = SDL_GPU_STOREOP_STORE;
        SDL_GPURenderPass *pass = SDL_BeginGPURenderPass( cmd, &target, 1, nullptr );
        if( pass ) {
            SDL_EndGPURenderPass( pass );
        }
        return pass != nullptr;
    }

    // Extract bright HDR pixels + emissive sources into bloom_a[0].
    {
        SDL_GPUColorTargetInfo target{};
        target.texture = ctx.bloom_a[0];
        target.load_op = SDL_GPU_LOADOP_DONT_CARE;
        target.store_op = SDL_GPU_STOREOP_STORE;
        SDL_GPURenderPass *pass = SDL_BeginGPURenderPass( cmd, &target, 1, nullptr );
        if( !pass ) {
            return false;
        }
        SDL_BindGPUGraphicsPipeline( pass, ctx.bloom_extract_pipeline );
        const SDL_GPUTextureSamplerBinding samplers[2] = {
            { ctx.scene_hdr, ctx.linear_sampler },
            { ctx.emissive_hdr, ctx.linear_sampler }
        };
        SDL_BindGPUFragmentSamplers( pass, 0, samplers, 2 );
        const bloom_extract_uniforms ubo{ 1.35f, 0.20f, 0.80f, 0.0f };
        SDL_PushGPUFragmentUniformData( cmd, 0, &ubo, sizeof( ubo ) );
        SDL_DrawGPUPrimitives( pass, 3, 1, 0, 0 );
        SDL_EndGPURenderPass( pass );
    }

    // 5-level separable Gaussian pyramid.
    for( int level = 0; level < detail::BLOOM_LEVELS; ++level ) {
        SDL_GPUTexture *src_h = level == 0 ? ctx.bloom_a[0] : ctx.bloom_a[level - 1];
        const float inv_w = 1.0f / static_cast<float>( std::max( ctx.bloom_w[level], 1 ) );
        const float inv_h = 1.0f / static_cast<float>( std::max( ctx.bloom_h[level], 1 ) );

        SDL_GPUColorTargetInfo th{};
        th.texture = ctx.bloom_b[level];
        th.load_op = SDL_GPU_LOADOP_DONT_CARE;
        th.store_op = SDL_GPU_STOREOP_STORE;
        SDL_GPURenderPass *ph = SDL_BeginGPURenderPass( cmd, &th, 1, nullptr );
        if( !ph ) {
            return false;
        }
        SDL_BindGPUGraphicsPipeline( ph, ctx.bloom_blur_pipeline );
        SDL_GPUTextureSamplerBinding sh{ src_h, ctx.linear_sampler };
        SDL_BindGPUFragmentSamplers( ph, 0, &sh, 1 );
        const bloom_blur_uniforms ubh{ { inv_w, 0.0f }, 0.0f, 0.0f };
        SDL_PushGPUFragmentUniformData( cmd, 0, &ubh, sizeof( ubh ) );
        SDL_DrawGPUPrimitives( ph, 3, 1, 0, 0 );
        SDL_EndGPURenderPass( ph );

        SDL_GPUColorTargetInfo tv{};
        tv.texture = ctx.bloom_a[level];
        tv.load_op = SDL_GPU_LOADOP_DONT_CARE;
        tv.store_op = SDL_GPU_STOREOP_STORE;
        SDL_GPURenderPass *pv = SDL_BeginGPURenderPass( cmd, &tv, 1, nullptr );
        if( !pv ) {
            return false;
        }
        SDL_BindGPUGraphicsPipeline( pv, ctx.bloom_blur_pipeline );
        SDL_GPUTextureSamplerBinding sv{ ctx.bloom_b[level], ctx.linear_sampler };
        SDL_BindGPUFragmentSamplers( pv, 0, &sv, 1 );
        const bloom_blur_uniforms ubv{ { 0.0f, inv_h }, 0.0f, 0.0f };
        SDL_PushGPUFragmentUniformData( cmd, 0, &ubv, sizeof( ubv ) );
        SDL_DrawGPUPrimitives( pv, 3, 1, 0, 0 );
        SDL_EndGPURenderPass( pv );
    }
    return true;
}

bool run_tonemap_pass( detail::context_25d &ctx, SDL_GPUCommandBuffer *cmd,
                       const camera_3d_state &cam,
                       const bool bloom_on, const bool dof_on )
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

    const SDL_GPUTextureSamplerBinding samplers[7] = {
        { ctx.scene_hdr, ctx.linear_sampler },
        { ctx.bloom_a[0], ctx.linear_sampler },
        { ctx.bloom_a[1], ctx.linear_sampler },
        { ctx.bloom_a[2], ctx.linear_sampler },
        { ctx.bloom_a[3], ctx.linear_sampler },
        { ctx.bloom_a[4], ctx.linear_sampler },
        { ctx.world_pos_rt, ctx.nearest_sampler }
    };
    SDL_BindGPUFragmentSamplers( pass, 0, samplers, 7 );

    const tonemap_uniforms ubo{
        { 1.0f, bloom_on ? 0.28f : 0.0f, 0.06f, 2.2f },
        {
            ( cam.hd2d_enabled && dof_on ) ? 1.0f : 0.0f,
            cam.focus_depth,
            1.0f / static_cast<float>( std::max( ctx.target_w, 1 ) ),
            1.0f / static_cast<float>( std::max( ctx.target_h, 1 ) )
        }
    };
    SDL_PushGPUFragmentUniformData( cmd, 0, &ubo, sizeof( ubo ) );
    SDL_DrawGPUPrimitives( pass, 3, 1, 0, 0 );
    SDL_EndGPURenderPass( pass );
    return true;
}

void draw_captured_rects( SDL_Renderer *renderer, const std::vector<rect_25d> &rects )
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
    SDL_SetRenderDrawBlendMode( renderer, SDL_BLENDMODE_NONE );
}

bool render_captured_frame( SDL_Renderer *renderer,
                            const SDL_FRect &dest,
                            const tripoint_bub_ms &view_p,
                            detail::context_25d &ctx )
{
    populate_world_lighting_and_grid( ctx.frame, view_p );
    apply_z_parallax_and_roof_fade( ctx.frame );

    const bool hd2d_on = get_option<bool>( "RENDER25D_HD2D" );
    const int opt_pitch = get_option<int>( "RENDER25D_PITCH" );
    if( opt_pitch != ctx.last_option_pitch ) {
        ctx.last_option_pitch = opt_pitch;
        ctx.pitch_custom = false;
    }
    if( !ctx.pitch_custom ) {
        ctx.live_pitch_deg = static_cast<float>( opt_pitch );
    }
    const bool ssao_on = get_option<bool>( "RENDER25D_SSAO" );
    const bool dof_on = get_option<bool>( "RENDER25D_DOF" );
    const bool shadows_on = get_option<bool>( "RENDER25D_SHADOWS" );
    const bool bloom_on = get_option<bool>( "RENDER25D_BLOOM" );
    const bool water_on = get_option<bool>( "RENDER25D_WATER" );
    const bool particles_on = get_option<bool>( "RENDER25D_PARTICLES" );
    const bool debug_on = get_option<bool>( "RENDER25D_DEBUG" );

    std::vector<gpu_particle_instance> particle_instances;
    ctx.effects.update( ctx.frame, particles_on, particle_instances );

    const camera_3d_state cam = build_hd2d_camera( ctx.frame, hd2d_on,
                                ctx.live_pitch_deg, ctx.live_yaw_deg );
    ctx.last_camera = cam;
    ctx.last_camera_valid = true;
    std::vector<gpu_quad_3d> opaque_quads;
    std::vector<quad_batch_3d> opaque_batches;
    std::vector<gpu_quad_3d> overlay_quads;
    std::vector<quad_batch_3d> overlay_batches;
    std::vector<mesh_instance_3d> mesh_instances;
    std::vector<mesh_batch_3d> mesh_batches;
    build_hd2d_quads( ctx.frame, cam, ctx, opaque_quads, opaque_batches,
                      overlay_quads, overlay_batches, mesh_instances, mesh_batches );

    const Uint32 overlay_base = static_cast<Uint32>( opaque_quads.size() );
    opaque_quads.insert( opaque_quads.end(), overlay_quads.begin(), overlay_quads.end() );
    for( quad_batch_3d &b : overlay_batches ) {
        b.first += overlay_base;
    }

    if( !detail::ensure_instance_capacity( ctx, opaque_quads.size() ) ||
        !detail::prepare_mesh_instances( ctx, mesh_instances.size() ) ||
        !detail::ensure_particle_capacity( ctx, particle_instances.size() ) ||
        !detail::ensure_tile_grid_texture( ctx, ctx.frame.grid_w, ctx.frame.grid_h ) ||
        !detail::prepare_lod_terrain( ctx, cam ) ) {
        return false;
    }

    SDL_FlushRenderer( renderer );

    SDL_GPUCommandBuffer *cmd = SDL_AcquireGPUCommandBuffer( ctx.device );
    if( !cmd ) {
        return false;
    }
    if( !upload_frame_resources( ctx, cmd, opaque_quads, particle_instances ) ||
        !detail::upload_mesh_instances( ctx, cmd, mesh_instances ) ||
        !detail::upload_lod_terrain( ctx, cmd ) ||
        !run_shadow_map_pass( ctx, cmd, cam, opaque_batches, mesh_batches, shadows_on ) ||
        !run_mrt_sprite_pass( ctx, cmd, cam, opaque_batches, overlay_batches, mesh_batches ) ||
        !run_lighting_pass( ctx, cmd, cam, shadows_on, ssao_on, debug_on ) ||
        !run_water_pass( ctx, cmd, water_on ) ||
        !run_particles_pass( ctx, cmd, particle_instances.size() ) ||
        !run_bloom_passes( ctx, cmd, bloom_on ) ||
        !run_tonemap_pass( ctx, cmd, cam, bloom_on, dof_on ) ) {
        SDL_CancelGPUCommandBuffer( cmd );
        return false;
    }
    SDL_SubmitGPUCommandBuffer( cmd );

    SDL_RenderTexture( renderer, ctx.output_sdl, nullptr, &dest );
    draw_captured_rects( renderer, ctx.frame.overlay_rects );
    return true;
}

detail::context_25d *prepare_capture_context( SDL_Renderer *renderer,
        const SDL_FRect &dest,
        cata_tiles *tilecontext )
{
    if( !renderer || !tilecontext || tilecontext->is_isometric() ||
        dest.w < 1.0f || dest.h < 1.0f ) {
        return nullptr;
    }
    SDL_GPUDevice *device = SDL_GetGPURendererDevice( renderer );
    if( !device ) {
        return nullptr;
    }
    const int vp_w = static_cast<int>( dest.w );
    const int vp_h = static_cast<int>( dest.h );
    detail::context_25d &ctx = detail::get_context();
    if( !detail::ensure_pipelines_and_static( ctx, renderer, device ) ||
        !detail::ensure_targets( ctx, renderer, vp_w, vp_h ) ) {
        return nullptr;
    }
    const auto &ts = tilecontext->get_tileset_3d();
    ctx.sidecars.sync_tileset( ts.get(), ts ? ts->get_gpu_textures_generation_at_upload() : 0 );

    ctx.frame.clear();
    ctx.frame.viewport_w = vp_w;
    ctx.frame.viewport_h = vp_h;
    ctx.frame.origin_x = static_cast<int>( dest.x );
    ctx.frame.origin_y = static_cast<int>( dest.y );
    ctx.frame.tile_w = tilecontext->get_tile_width();
    ctx.frame.tile_h = tilecontext->get_tile_height();
    ctx.frame.time_sec = elapsed_seconds();
    return &ctx;
}

} // namespace

bool draw_terrain_window( SDL_Renderer *renderer,
                          const SDL_FRect &dest,
                          const tripoint_bub_ms &view_p,
                          cata_tiles *tilecontext,
                          std::multimap<point, formatted_text> &overlay_strings,
                          color_block_overlay_container &color_blocks )
{
    detail::context_25d *ctx = prepare_capture_context( renderer, dest, tilecontext );
    if( !ctx ) {
        return false;
    }
    {
        scoped_capture capture( ctx->frame );
        tilecontext->draw( point( ctx->frame.origin_x, ctx->frame.origin_y ),
                           view_p, ctx->frame.viewport_w, ctx->frame.viewport_h,
                           overlay_strings, color_blocks );
    }
    if( !ctx->frame.capture_valid ) {
        return false;
    }
    ctx->frame.tile_w = tilecontext->get_tile_width();
    ctx->frame.tile_h = tilecontext->get_tile_height();
    publish_world_snapshot( get_map(), get_player_character(), view_p );
    return render_captured_frame( renderer, dest, view_p, *ctx );
}

bool draw_published_terrain_window( SDL_Renderer *renderer,
                                    const SDL_FRect &dest,
                                    cata_tiles *tilecontext,
                                    std::multimap<point, formatted_text> &overlay_strings,
                                    color_block_overlay_container &color_blocks )
{
    detail::context_25d *ctx = prepare_capture_context( renderer, dest, tilecontext );
    if( !ctx ) {
        return false;
    }
    bool ok = false;
    {
        scoped_capture capture( ctx->frame );
        ok = tilecontext->draw_from_published_snapshot(
                 point( ctx->frame.origin_x, ctx->frame.origin_y ),
                 ctx->frame.viewport_w, ctx->frame.viewport_h,
                 overlay_strings, color_blocks );
    }
    if( !ok || !ctx->frame.capture_valid ) {
        return false;
    }
    ctx->frame.tile_w = tilecontext->get_tile_width();
    ctx->frame.tile_h = tilecontext->get_tile_height();
    const auto hdr = tilecontext->latest_snapshot_header();
    const tripoint_bub_ms view_p = hdr.has_value() ? hdr->ter_view_p : tripoint_bub_ms::zero;
    return render_captured_frame( renderer, dest, view_p, *ctx );
}

bool try_unproject_screen_to_2d_px( const point &scr_pos,
                                    const point &win_size,
                                    float &out_x,
                                    float &out_y ) noexcept
{
    const detail::context_25d &ctx = detail::get_context();
    if( !ctx.last_camera_valid || !ctx.last_camera.hd2d_enabled ) {
        return false;
    }
    return unproject_screen_to_2d_px( ctx.last_camera, scr_pos, win_size, out_x, out_y );
}

bool handle_orbit_button( const bool down ) noexcept
{
    if( get_option<bool>( "RENDER3D_EXPERIMENTAL" ) ||
        !get_option<bool>( "RENDER25D_MODERN" ) ||
        !get_option<bool>( "RENDER25D_HD2D" ) ) {
        return false;
    }
    detail::context_25d &ctx = detail::get_context();
    if( !ctx.last_camera_valid ) {
        return false;
    }
    if( down ) {
        const Uint64 now = SDL_GetTicks();
        if( ctx.last_mid_click_ms != 0 && ( now - ctx.last_mid_click_ms ) <= 350 ) {
            ctx.live_yaw_deg = 0.0f;
            ctx.pitch_custom = false;
            ctx.live_pitch_deg = static_cast<float>( get_option<int>( "RENDER25D_PITCH" ) );
            ctx.last_mid_click_ms = 0;
            ctx.orbit_dragging = false;
        } else {
            ctx.last_mid_click_ms = now;
            ctx.orbit_dragging = true;
        }
    } else {
        ctx.orbit_dragging = false;
    }
    return true;
}

bool handle_orbit_motion( const float dx, const float dy ) noexcept
{
    detail::context_25d &ctx = detail::get_context();
    if( !ctx.orbit_dragging || get_option<bool>( "RENDER3D_EXPERIMENTAL" ) ||
        !get_option<bool>( "RENDER25D_MODERN" ) || !get_option<bool>( "RENDER25D_HD2D" ) ) {
        return false;
    }
    ctx.live_yaw_deg += dx * 0.35f;
    while( ctx.live_yaw_deg >= 180.0f ) {
        ctx.live_yaw_deg -= 360.0f;
    }
    while( ctx.live_yaw_deg < -180.0f ) {
        ctx.live_yaw_deg += 360.0f;
    }
    ctx.live_pitch_deg = std::clamp( ctx.live_pitch_deg + dy * 0.25f, 6.0f, 80.0f );
    ctx.pitch_custom = true;
    return true;
}

void cancel_orbit() noexcept
{
    detail::get_context().orbit_dragging = false;
}

void teardown()
{
    detail::teardown_context( detail::get_context() );
}

} // namespace render25d

#endif // TILES
