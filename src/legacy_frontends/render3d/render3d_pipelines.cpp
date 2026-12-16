#include "legacy_frontends/render3d/render3d_pipelines.h"

#if defined(TILES)

#include <array>
#include <cstdlib>
#include <cstring>
#include <string>
#include <utility>

#include "domains/systems/debug.h"
#include "legacy_frontends/render3d/render3d_math_geometry.h"
#include "legacy_frontends/render3d/render3d_scene_uploads.h"

namespace render3d::detail
{

namespace
{

void fill_world_vertex_layout( SDL_GPUVertexBufferDescription( &vb_descs )[2],
                               SDL_GPUVertexAttribute( &attrs )[11] )
{
    vb_descs[0].slot = 0;
    vb_descs[0].pitch = 6 * sizeof( float );
    vb_descs[0].input_rate = SDL_GPU_VERTEXINPUTRATE_VERTEX;
    vb_descs[1].slot = 1;
    vb_descs[1].pitch = INSTANCE_STRIDE;
    vb_descs[1].input_rate = SDL_GPU_VERTEXINPUTRATE_INSTANCE;

    const std::array<std::pair<SDL_GPUVertexElementFormat, Uint32>, 11> spec = {{
            { SDL_GPU_VERTEXELEMENTFORMAT_FLOAT3, 0 },
            { SDL_GPU_VERTEXELEMENTFORMAT_FLOAT3, 3 * sizeof( float ) },
            { SDL_GPU_VERTEXELEMENTFORMAT_FLOAT3, 0 },
            { SDL_GPU_VERTEXELEMENTFORMAT_FLOAT3, 3 * sizeof( float ) },
            { SDL_GPU_VERTEXELEMENTFORMAT_FLOAT2, 6 * sizeof( float ) },
            { SDL_GPU_VERTEXELEMENTFORMAT_FLOAT2, 8 * sizeof( float ) },
            { SDL_GPU_VERTEXELEMENTFORMAT_FLOAT4, 10 * sizeof( float ) },
            { SDL_GPU_VERTEXELEMENTFORMAT_FLOAT, 14 * sizeof( float ) },
            { SDL_GPU_VERTEXELEMENTFORMAT_FLOAT, 15 * sizeof( float ) },
            { SDL_GPU_VERTEXELEMENTFORMAT_FLOAT4, 16 * sizeof( float ) },
            { SDL_GPU_VERTEXELEMENTFORMAT_FLOAT, 20 * sizeof( float ) },
        }
    };
    for( Uint32 i = 0; i < 11; ++i ) {
        attrs[i].location = i;
        attrs[i].buffer_slot = i < 2 ? 0 : 1;
        attrs[i].format = spec[i].first;
        attrs[i].offset = spec[i].second;
    }
}

void create_terrain_grid_pipelines( SDL_GPUDevice *device,
                                    const SDL_GPUGraphicsPipelineCreateInfo &pi,
                                    SDL_GPUShader *fs,
                                    const SDL_GPUColorTargetDescription &color_desc,
                                    const std::array<SDL_GPUColorTargetDescription, 2> &mrt_colors )
{
    SDL_GPUShader *grid_vs = load_shader( device, "terrain_grid.vert", SDL_GPU_SHADERSTAGE_VERTEX,
                                          1, 2 );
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
}

bool create_world_and_grid_pipelines( SDL_GPUDevice *device,
                                      SDL_GPUGraphicsPipelineCreateInfo &pi,
                                      SDL_GPUColorTargetDescription &color_desc )
{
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
        return false;
    }

    pi.vertex_shader = vs;
    pi.fragment_shader = fs;
    pi.primitive_type = SDL_GPU_PRIMITIVETYPE_TRIANGLELIST;
    pi.rasterizer_state.fill_mode = SDL_GPU_FILLMODE_FILL;
    pi.rasterizer_state.cull_mode = SDL_GPU_CULLMODE_NONE;
    pi.depth_stencil_state.enable_depth_test = true;
    pi.depth_stencil_state.enable_depth_write = true;
    pi.depth_stencil_state.compare_op = SDL_GPU_COMPAREOP_LESS_OR_EQUAL;
    color_desc.format = SDL_GPU_TEXTUREFORMAT_R16G16B16A16_FLOAT;
    pi.target_info.num_color_targets = 1;
    pi.target_info.color_target_descriptions = &color_desc;
    pi.target_info.depth_stencil_format = SDL_GPU_TEXTUREFORMAT_D32_FLOAT;
    pi.target_info.has_depth_stencil_target = true;

    g_ctx.pipeline = SDL_CreateGPUGraphicsPipeline( device, &pi );
    pi.depth_stencil_state.enable_depth_write = false;
    g_ctx.pipeline_decal = SDL_CreateGPUGraphicsPipeline( device, &pi );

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

    create_terrain_grid_pipelines( device, pi, fs, color_desc, mrt_colors );
    SDL_ReleaseGPUShader( device, vs );
    SDL_ReleaseGPUShader( device, fs );
    return true;
}

void create_shadow_and_sky_pipelines( SDL_GPUDevice *device,
                                      const SDL_GPUGraphicsPipelineCreateInfo &pi )
{
    SDL_GPUShader *shadow_vs = load_shader( device, "terrain3d_shadow.vert",
                                            SDL_GPU_SHADERSTAGE_VERTEX, 1, 2 );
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

    SDL_GPUShader *sky_vs = load_shader( device, "sky.vert", SDL_GPU_SHADERSTAGE_VERTEX, 0 );
    SDL_GPUShader *sky_fs = load_shader( device, "sky.frag", SDL_GPU_SHADERSTAGE_FRAGMENT, 1 );
    if( sky_vs && sky_fs ) {
        SDL_GPUGraphicsPipelineCreateInfo spi{};
        spi.vertex_shader = sky_vs;
        spi.fragment_shader = sky_fs;
        spi.primitive_type = SDL_GPU_PRIMITIVETYPE_TRIANGLELIST;
        spi.rasterizer_state.fill_mode = SDL_GPU_FILLMODE_FILL;
        spi.rasterizer_state.cull_mode = SDL_GPU_CULLMODE_NONE;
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
}

SDL_GPUGraphicsPipeline *create_fullscreen_pipeline( SDL_GPUDevice *device, SDL_GPUShader *post_vs,
        const char *frag_name, const unsigned int num_ubos, const unsigned int num_samplers,
        const SDL_GPUTextureFormat format, const bool additive_blend = false )
{
    if( !post_vs ) {
        return nullptr;
    }
    SDL_GPUShader *fs = load_shader( device, frag_name, SDL_GPU_SHADERSTAGE_FRAGMENT,
                                     num_ubos, num_samplers );
    if( !fs ) {
        return nullptr;
    }
    SDL_GPUGraphicsPipelineCreateInfo ppi{};
    ppi.vertex_shader = post_vs;
    ppi.fragment_shader = fs;
    ppi.primitive_type = SDL_GPU_PRIMITIVETYPE_TRIANGLELIST;
    ppi.rasterizer_state.fill_mode = SDL_GPU_FILLMODE_FILL;
    ppi.rasterizer_state.cull_mode = SDL_GPU_CULLMODE_NONE;
    ppi.target_info.num_color_targets = 1;
    SDL_GPUColorTargetDescription color_desc{};
    color_desc.format = format;
    if( additive_blend ) {
        color_desc.blend_state.enable_blend = true;
        color_desc.blend_state.src_color_blendfactor = SDL_GPU_BLENDFACTOR_ONE;
        color_desc.blend_state.dst_color_blendfactor = SDL_GPU_BLENDFACTOR_ONE;
        color_desc.blend_state.color_blend_op = SDL_GPU_BLENDOP_ADD;
        color_desc.blend_state.src_alpha_blendfactor = SDL_GPU_BLENDFACTOR_ZERO;
        color_desc.blend_state.dst_alpha_blendfactor = SDL_GPU_BLENDFACTOR_ONE;
        color_desc.blend_state.alpha_blend_op = SDL_GPU_BLENDOP_ADD;
    }
    ppi.target_info.color_target_descriptions = &color_desc;
    SDL_GPUGraphicsPipeline *out = SDL_CreateGPUGraphicsPipeline( device, &ppi );
    SDL_ReleaseGPUShader( device, fs );
    return out;
}

void create_precipitation_pipeline( SDL_GPUDevice *device )
{
    SDL_GPUShader *vs = load_shader( device, "precipitation3d.vert",
                                     SDL_GPU_SHADERSTAGE_VERTEX, 1 );
    SDL_GPUShader *fs = load_shader( device, "precipitation3d.frag",
                                     SDL_GPU_SHADERSTAGE_FRAGMENT, 1, 3 );
    if( vs && fs ) {
        SDL_GPUGraphicsPipelineCreateInfo pi{};
        pi.vertex_shader = vs;
        pi.fragment_shader = fs;
        pi.primitive_type = SDL_GPU_PRIMITIVETYPE_TRIANGLELIST;
        pi.rasterizer_state.fill_mode = SDL_GPU_FILLMODE_FILL;
        pi.rasterizer_state.cull_mode = SDL_GPU_CULLMODE_NONE;
        pi.depth_stencil_state.enable_depth_test = true;
        pi.depth_stencil_state.enable_depth_write = false;
        pi.depth_stencil_state.compare_op = SDL_GPU_COMPAREOP_LESS_OR_EQUAL;
        SDL_GPUColorTargetDescription color{};
        color.format = SDL_GPU_TEXTUREFORMAT_R16G16B16A16_FLOAT;
        color.blend_state.enable_blend = true;
        color.blend_state.src_color_blendfactor = SDL_GPU_BLENDFACTOR_SRC_ALPHA;
        color.blend_state.dst_color_blendfactor = SDL_GPU_BLENDFACTOR_ONE_MINUS_SRC_ALPHA;
        color.blend_state.color_blend_op = SDL_GPU_BLENDOP_ADD;
        color.blend_state.src_alpha_blendfactor = SDL_GPU_BLENDFACTOR_ZERO;
        color.blend_state.dst_alpha_blendfactor = SDL_GPU_BLENDFACTOR_ONE;
        color.blend_state.alpha_blend_op = SDL_GPU_BLENDOP_ADD;
        color.blend_state.enable_color_write_mask = true;
        color.blend_state.color_write_mask = SDL_GPU_COLORCOMPONENT_R |
                                             SDL_GPU_COLORCOMPONENT_G | SDL_GPU_COLORCOMPONENT_B;
        pi.target_info.num_color_targets = 1;
        pi.target_info.color_target_descriptions = &color;
        pi.target_info.has_depth_stencil_target = true;
        pi.target_info.depth_stencil_format = SDL_GPU_TEXTUREFORMAT_D32_FLOAT;
        g_ctx.precipitation_pipeline = SDL_CreateGPUGraphicsPipeline( device, &pi );
    }
    if( vs ) {
        SDL_ReleaseGPUShader( device, vs );
    }
    if( fs ) {
        SDL_ReleaseGPUShader( device, fs );
    }
}

bool create_post_and_weather_pipelines( SDL_Renderer *renderer, SDL_GPUDevice *device )
{
    SDL_GPUShader *post_vs = load_shader( device, "post3d.vert", SDL_GPU_SHADERSTAGE_VERTEX, 0 );
    g_ctx.post_pipeline = create_fullscreen_pipeline(
                              device, post_vs, "tonemap3d.frag", 1, 1, SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM );
    g_ctx.gtao_pipeline = create_fullscreen_pipeline(
                              device, post_vs, "gtao3d.frag", 1, 1, SDL_GPU_TEXTUREFORMAT_R16G16_FLOAT );
    g_ctx.ao_blur_pipeline = create_fullscreen_pipeline(
                                 device, post_vs, "gtao3d_blur.frag", 0, 1, SDL_GPU_TEXTUREFORMAT_R16_FLOAT );
    g_ctx.cloud_bake_pipeline = create_fullscreen_pipeline(
                                    device, post_vs, "cloud3d_bake.frag", 1, 0, SDL_GPU_TEXTUREFORMAT_R8G8_UNORM );
    g_ctx.bloom_extract_pipeline = create_fullscreen_pipeline(
                                       device, post_vs, "bloom3d_extract.frag", 0, 2,
                                       SDL_GPU_TEXTUREFORMAT_R16G16B16A16_FLOAT );
    g_ctx.bloom_blur_pipeline = create_fullscreen_pipeline(
                                    device, post_vs, "bloom3d_blur.frag", 1, 1,
                                    SDL_GPU_TEXTUREFORMAT_R16G16B16A16_FLOAT );
    g_ctx.bounce_extract_pipeline = create_fullscreen_pipeline(
                                        device, post_vs, "bounce3d_extract.frag", 1, 4,
                                        SDL_GPU_TEXTUREFORMAT_R16G16B16A16_FLOAT );
    g_ctx.bounce_blur_pipeline = create_fullscreen_pipeline(
                                     device, post_vs, "bounce3d_blur.frag", 1, 1,
                                     SDL_GPU_TEXTUREFORMAT_R16G16B16A16_FLOAT );
    g_ctx.bounce_apply_pipeline = create_fullscreen_pipeline(
                                      device, post_vs, "bounce3d_apply.frag", 1, 4,
                                      SDL_GPU_TEXTUREFORMAT_R16G16B16A16_FLOAT, true );
    g_ctx.post_bloom_pipeline = create_fullscreen_pipeline(
                                    device, post_vs, "tonemap3d_bloom.frag", 1, 6,
                                    SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM );
    g_ctx.water_pipeline = create_fullscreen_pipeline(
                               device, post_vs, "water3d.frag", 1, 5,
                               SDL_GPU_TEXTUREFORMAT_R16G16B16A16_FLOAT );
    if( post_vs ) {
        SDL_ReleaseGPUShader( device, post_vs );
    }
    create_precipitation_pipeline( device );

    if( !g_ctx.post_pipeline ) {
        write_status( "unavailable: HDR post pipeline creation failed" );
        return false;
    }
    if( !g_ctx.gtao_pipeline || !g_ctx.ao_blur_pipeline ) {
        write_status( "GTAO pipeline unavailable; ambient occlusion disabled" );
    }
    if( !g_ctx.cloud_bake_pipeline ) {
        write_status( "cloud bake pipeline unavailable; cloud shadows disabled" );
    }
    if( !g_ctx.bloom_extract_pipeline || !g_ctx.bloom_blur_pipeline || !g_ctx.post_bloom_pipeline ) {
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

    g_ctx.tilt_shift_shader = cata_shader::shader::load_fragment( device, "tiltshift.frag", 1, 1 );
    if( g_ctx.tilt_shift_shader.is_valid() ) {
        g_ctx.tilt_shift_state = cata_shader::render_state::create( renderer,
                                 g_ctx.tilt_shift_shader );
    }
    if( !g_ctx.tilt_shift_state.is_valid() ) {
        write_status( "tilt-shift composite unavailable; using the normal composite" );
    }
    return true;
}

bool create_static_buffers_and_samplers( SDL_GPUDevice *device )
{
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
        return false;
    }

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
        return false;
    }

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
        return false;
    }
    return true;
}

bool upload_static_geometry( SDL_GPUDevice *device )
{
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
        return false;
    }
    char *mapped = static_cast<char *>( SDL_MapGPUTransferBuffer( device, tb, false ) );
    std::memcpy( mapped, cube_vertices().data(), cube_bytes );
    std::memcpy( mapped + cube_bytes, xquad_vertices().data(), xquad_bytes );
    std::memcpy( mapped + cube_bytes + xquad_bytes, quad_vertices().data(), quad_bytes );
    std::memcpy( mapped + cube_bytes + xquad_bytes + quad_bytes, flatquad_vertices().data(),
                 flatquad_bytes );
    std::memcpy( mapped + cube_bytes + xquad_bytes + quad_bytes + flatquad_bytes,
                 &white_pixel, sizeof( white_pixel ) );
    SDL_UnmapGPUTransferBuffer( device, tb );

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
    const bool ok = SDL_SubmitGPUCommandBuffer( cmd );
    SDL_ReleaseGPUTransferBuffer( device, tb );
    if( !ok ) {
        DebugLog( D_ERROR, DC_ALL ) << "render3d: static upload submit failed: " << SDL_GetError();
        write_status( "unavailable: static upload submit failed" );
        return false;
    }
    return true;
}

} // namespace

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

    SDL_GPUVertexBufferDescription vb_descs[2] {};
    SDL_GPUVertexAttribute attrs[11] {};
    fill_world_vertex_layout( vb_descs, attrs );
    SDL_GPUGraphicsPipelineCreateInfo pi{};
    pi.vertex_input_state.vertex_buffer_descriptions = vb_descs;
    pi.vertex_input_state.num_vertex_buffers = 2;
    pi.vertex_input_state.vertex_attributes = attrs;
    pi.vertex_input_state.num_vertex_attributes = 11;
    SDL_GPUColorTargetDescription color_desc{};

    if( !create_world_and_grid_pipelines( device, pi, color_desc ) ) {
        g_ctx.teardown();
        return false;
    }
    create_shadow_and_sky_pipelines( device, pi );
    if( !create_post_and_weather_pipelines( renderer, device ) ||
        !create_static_buffers_and_samplers( device ) ||
        !upload_static_geometry( device ) ) {
        g_ctx.teardown();
        return false;
    }

    build_glyph_atlas( renderer );
    build_compass_atlas( renderer );
    g_available = true;
    DebugLog( D_INFO, DC_ALL ) << "render3d: probe OK";
    write_status( "probe OK: device + pipeline + buffers created" );
    return true;
}

} // namespace render3d::detail

#endif // TILES
