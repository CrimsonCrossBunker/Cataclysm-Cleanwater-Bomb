#include "legacy_frontends/render25d/render25d_gpu.h"

#if defined(TILES)

#include <array>
#include <cstring>
#include <fstream>
#include <iterator>
#include <vector>

#include "domains/systems/debug.h"
#include "domains/systems/path_info.h"

namespace render25d::detail
{
namespace
{

struct shader_format_entry {
    SDL_GPUShaderFormat flag;
    const char *suffix;
};

constexpr std::array<shader_format_entry, 3> SHADER_FORMATS{{
        { SDL_GPU_SHADERFORMAT_SPIRV, ".spv" },
        { SDL_GPU_SHADERFORMAT_DXIL, ".dxil" },
        { SDL_GPU_SHADERFORMAT_MSL, ".msl" },
    }
};

std::vector<unsigned char> read_binary_file( const std::string &path )
{
    std::ifstream in( path, std::ios::binary );
    if( !in ) {
        return {};
    }
    return { std::istreambuf_iterator<char>( in ), std::istreambuf_iterator<char>() };
}

bool create_samplers( context_25d &ctx )
{
    SDL_GPUSamplerCreateInfo ni{};
    ni.min_filter = SDL_GPU_FILTER_NEAREST;
    ni.mag_filter = SDL_GPU_FILTER_NEAREST;
    ni.mipmap_mode = SDL_GPU_SAMPLERMIPMAPMODE_NEAREST;
    ni.address_mode_u = SDL_GPU_SAMPLERADDRESSMODE_CLAMP_TO_EDGE;
    ni.address_mode_v = SDL_GPU_SAMPLERADDRESSMODE_CLAMP_TO_EDGE;
    ni.address_mode_w = SDL_GPU_SAMPLERADDRESSMODE_CLAMP_TO_EDGE;
    ctx.nearest_sampler = SDL_CreateGPUSampler( ctx.device, &ni );

    SDL_GPUSamplerCreateInfo li = ni;
    li.min_filter = SDL_GPU_FILTER_LINEAR;
    li.mag_filter = SDL_GPU_FILTER_LINEAR;
    li.mipmap_mode = SDL_GPU_SAMPLERMIPMAPMODE_LINEAR;
    ctx.linear_sampler = SDL_CreateGPUSampler( ctx.device, &li );
    return ctx.nearest_sampler != nullptr && ctx.linear_sampler != nullptr;
}

SDL_GPUTexture *create_1x1_texture( SDL_GPUDevice *device,
                                    const std::array<std::uint8_t, 4> &rgba )
{
    SDL_GPUTextureCreateInfo ci{};
    ci.type = SDL_GPU_TEXTURETYPE_2D;
    ci.format = SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM;
    ci.usage = SDL_GPU_TEXTUREUSAGE_SAMPLER;
    ci.width = 1;
    ci.height = 1;
    ci.layer_count_or_depth = 1;
    ci.num_levels = 1;
    ci.sample_count = SDL_GPU_SAMPLECOUNT_1;
    SDL_GPUTexture *tex = SDL_CreateGPUTexture( device, &ci );

    SDL_GPUTransferBufferCreateInfo tbi{};
    tbi.usage = SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD;
    tbi.size = 4;
    SDL_GPUTransferBuffer *tb = tex ? SDL_CreateGPUTransferBuffer( device, &tbi ) : nullptr;
    if( !tex || !tb ) {
        if( tb ) {
            SDL_ReleaseGPUTransferBuffer( device, tb );
        }
        if( tex ) {
            SDL_ReleaseGPUTexture( device, tex );
        }
        return nullptr;
    }
    void *mapped = SDL_MapGPUTransferBuffer( device, tb, false );
    if( !mapped ) {
        SDL_ReleaseGPUTransferBuffer( device, tb );
        SDL_ReleaseGPUTexture( device, tex );
        return nullptr;
    }
    std::memcpy( mapped, rgba.data(), 4 );
    SDL_UnmapGPUTransferBuffer( device, tb );

    SDL_GPUCommandBuffer *cmd = SDL_AcquireGPUCommandBuffer( device );
    SDL_GPUCopyPass *copy = cmd ? SDL_BeginGPUCopyPass( cmd ) : nullptr;
    if( !cmd || !copy ) {
        if( cmd ) {
            SDL_CancelGPUCommandBuffer( cmd );
        }
        SDL_ReleaseGPUTransferBuffer( device, tb );
        SDL_ReleaseGPUTexture( device, tex );
        return nullptr;
    }
    SDL_GPUTextureTransferInfo src{};
    src.transfer_buffer = tb;
    src.pixels_per_row = 1;
    src.rows_per_layer = 1;
    SDL_GPUTextureRegion dst{};
    dst.texture = tex;
    dst.w = 1;
    dst.h = 1;
    dst.d = 1;
    SDL_UploadToGPUTexture( copy, &src, &dst, false );
    SDL_EndGPUCopyPass( copy );
    SDL_SubmitGPUCommandBuffer( cmd );
    SDL_ReleaseGPUTransferBuffer( device, tb );
    return tex;
}

bool create_quad_vertex_buffer( context_25d &ctx )
{
    static constexpr std::array<float, 12> quad_corners = {{
            0.0f, 0.0f, 1.0f, 0.0f, 1.0f, 1.0f,
            0.0f, 0.0f, 1.0f, 1.0f, 0.0f, 1.0f,
        }
    };
    const Uint32 bytes = static_cast<Uint32>( quad_corners.size() * sizeof( float ) );

    SDL_GPUBufferCreateInfo bi{};
    bi.usage = SDL_GPU_BUFFERUSAGE_VERTEX;
    bi.size = bytes;
    ctx.quad_vb = SDL_CreateGPUBuffer( ctx.device, &bi );

    SDL_GPUTransferBufferCreateInfo tbi{};
    tbi.usage = SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD;
    tbi.size = bytes;
    SDL_GPUTransferBuffer *tb = SDL_CreateGPUTransferBuffer( ctx.device, &tbi );
    if( !ctx.quad_vb || !tb ) {
        if( tb ) {
            SDL_ReleaseGPUTransferBuffer( ctx.device, tb );
        }
        return false;
    }
    void *mapped = SDL_MapGPUTransferBuffer( ctx.device, tb, false );
    if( !mapped ) {
        SDL_ReleaseGPUTransferBuffer( ctx.device, tb );
        return false;
    }
    std::memcpy( mapped, quad_corners.data(), bytes );
    SDL_UnmapGPUTransferBuffer( ctx.device, tb );

    SDL_GPUCommandBuffer *cmd = SDL_AcquireGPUCommandBuffer( ctx.device );
    SDL_GPUCopyPass *copy = cmd ? SDL_BeginGPUCopyPass( cmd ) : nullptr;
    if( !cmd || !copy ) {
        if( cmd ) {
            SDL_CancelGPUCommandBuffer( cmd );
        }
        SDL_ReleaseGPUTransferBuffer( ctx.device, tb );
        return false;
    }
    SDL_GPUTransferBufferLocation src{};
    src.transfer_buffer = tb;
    SDL_GPUBufferRegion dst{};
    dst.buffer = ctx.quad_vb;
    dst.size = bytes;
    SDL_UploadToGPUBuffer( copy, &src, &dst, false );
    SDL_EndGPUCopyPass( copy );
    SDL_SubmitGPUCommandBuffer( cmd );
    SDL_ReleaseGPUTransferBuffer( ctx.device, tb );
    return true;
}

bool create_sprite_mrt_pipeline( context_25d &ctx )
{
    SDL_GPUShader *vs = load_shader( ctx.device, "r25d_sprite.vert",
                                     SDL_GPU_SHADERSTAGE_VERTEX, 1, 0 );
    SDL_GPUShader *fs = load_shader( ctx.device, "r25d_sprite.frag",
                                     SDL_GPU_SHADERSTAGE_FRAGMENT, 0, 3 );
    if( !vs || !fs ) {
        if( vs ) {
            SDL_ReleaseGPUShader( ctx.device, vs );
        }
        if( fs ) {
            SDL_ReleaseGPUShader( ctx.device, fs );
        }
        return false;
    }

    SDL_GPUVertexBufferDescription vb_descs[2]{};
    vb_descs[0].slot = 0;
    vb_descs[0].pitch = 2 * sizeof( float );
    vb_descs[0].input_rate = SDL_GPU_VERTEXINPUTRATE_VERTEX;
    vb_descs[1].slot = 1;
    vb_descs[1].pitch = sizeof( gpu_quad_3d );
    vb_descs[1].input_rate = SDL_GPU_VERTEXINPUTRATE_INSTANCE;

    SDL_GPUVertexAttribute attrs[8]{};
    attrs[0] = { 0, 0, SDL_GPU_VERTEXELEMENTFORMAT_FLOAT2, 0 };
    attrs[1] = { 1, 1, SDL_GPU_VERTEXELEMENTFORMAT_FLOAT4, 0 };
    attrs[2] = { 2, 1, SDL_GPU_VERTEXELEMENTFORMAT_FLOAT4, 16 };
    attrs[3] = { 3, 1, SDL_GPU_VERTEXELEMENTFORMAT_FLOAT4, 32 };
    attrs[4] = { 4, 1, SDL_GPU_VERTEXELEMENTFORMAT_FLOAT4, 48 };
    attrs[5] = { 5, 1, SDL_GPU_VERTEXELEMENTFORMAT_FLOAT4, 64 };
    attrs[6] = { 6, 1, SDL_GPU_VERTEXELEMENTFORMAT_FLOAT4, 80 };
    attrs[7] = { 7, 1, SDL_GPU_VERTEXELEMENTFORMAT_FLOAT4, 96 };

    SDL_GPUColorTargetDescription rt[4]{};
    rt[0].format = SDL_GPU_TEXTUREFORMAT_R16G16B16A16_FLOAT;
    rt[0].blend_state.enable_blend = true;
    rt[0].blend_state.src_color_blendfactor = SDL_GPU_BLENDFACTOR_SRC_ALPHA;
    rt[0].blend_state.dst_color_blendfactor = SDL_GPU_BLENDFACTOR_ONE_MINUS_SRC_ALPHA;
    rt[0].blend_state.color_blend_op = SDL_GPU_BLENDOP_ADD;
    rt[0].blend_state.src_alpha_blendfactor = SDL_GPU_BLENDFACTOR_ONE;
    rt[0].blend_state.dst_alpha_blendfactor = SDL_GPU_BLENDFACTOR_ONE_MINUS_SRC_ALPHA;
    rt[0].blend_state.alpha_blend_op = SDL_GPU_BLENDOP_ADD;

    rt[1].format = SDL_GPU_TEXTUREFORMAT_R16G16B16A16_FLOAT;
    rt[1].blend_state.enable_blend = true;
    rt[1].blend_state.src_color_blendfactor = SDL_GPU_BLENDFACTOR_SRC_ALPHA;
    rt[1].blend_state.dst_color_blendfactor = SDL_GPU_BLENDFACTOR_ONE;
    rt[1].blend_state.color_blend_op = SDL_GPU_BLENDOP_ADD;
    rt[1].blend_state.src_alpha_blendfactor = SDL_GPU_BLENDFACTOR_ONE;
    rt[1].blend_state.dst_alpha_blendfactor = SDL_GPU_BLENDFACTOR_ONE_MINUS_SRC_ALPHA;
    rt[1].blend_state.alpha_blend_op = SDL_GPU_BLENDOP_ADD;

    rt[2].format = SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM;
    rt[2].blend_state.enable_blend = false;

    rt[3].format = SDL_GPU_TEXTUREFORMAT_R16G16B16A16_FLOAT;
    rt[3].blend_state.enable_blend = false;

    SDL_GPUGraphicsPipelineCreateInfo pi{};
    pi.vertex_shader = vs;
    pi.fragment_shader = fs;
    pi.primitive_type = SDL_GPU_PRIMITIVETYPE_TRIANGLELIST;
    pi.vertex_input_state.vertex_buffer_descriptions = vb_descs;
    pi.vertex_input_state.num_vertex_buffers = 2;
    pi.vertex_input_state.vertex_attributes = attrs;
    pi.vertex_input_state.num_vertex_attributes = 8;
    pi.rasterizer_state.fill_mode = SDL_GPU_FILLMODE_FILL;
    pi.rasterizer_state.cull_mode = SDL_GPU_CULLMODE_NONE;
    pi.rasterizer_state.front_face = SDL_GPU_FRONTFACE_COUNTER_CLOCKWISE;
    pi.depth_stencil_state.enable_depth_test = true;
    pi.depth_stencil_state.enable_depth_write = true;
    pi.depth_stencil_state.compare_op = SDL_GPU_COMPAREOP_LESS_OR_EQUAL;
    pi.target_info.color_target_descriptions = rt;
    pi.target_info.num_color_targets = 4;
    pi.target_info.depth_stencil_format = SDL_GPU_TEXTUREFORMAT_D32_FLOAT;
    pi.target_info.has_depth_stencil_target = true;

    ctx.sprite_mrt_pipeline = SDL_CreateGPUGraphicsPipeline( ctx.device, &pi );
    pi.depth_stencil_state.enable_depth_write = false;
    rt[2].blend_state.enable_color_write_mask = true;
    rt[2].blend_state.color_write_mask = 0;
    rt[3].blend_state.enable_color_write_mask = true;
    rt[3].blend_state.color_write_mask = 0;
    ctx.sprite_mrt_overlay_pipeline = SDL_CreateGPUGraphicsPipeline( ctx.device, &pi );
    SDL_ReleaseGPUShader( ctx.device, vs );
    SDL_ReleaseGPUShader( ctx.device, fs );
    if( !ctx.sprite_mrt_pipeline || !ctx.sprite_mrt_overlay_pipeline ) {
        DebugLog( D_ERROR, DC_ALL ) << "render25d: sprite MRT pipeline failed: "
                                    << SDL_GetError();
        return false;
    }
    return true;
}

bool create_shadow_pipeline( context_25d &ctx )
{
    SDL_GPUShader *vs = load_shader( ctx.device, "r25d_shadow.vert",
                                     SDL_GPU_SHADERSTAGE_VERTEX, 1, 0 );
    SDL_GPUShader *fs = load_shader( ctx.device, "r25d_shadow.frag",
                                     SDL_GPU_SHADERSTAGE_FRAGMENT, 0, 1 );
    if( !vs || !fs ) {
        if( vs ) {
            SDL_ReleaseGPUShader( ctx.device, vs );
        }
        if( fs ) {
            SDL_ReleaseGPUShader( ctx.device, fs );
        }
        return false;
    }

    SDL_GPUVertexBufferDescription vb_descs[2]{};
    vb_descs[0].slot = 0;
    vb_descs[0].pitch = 2 * sizeof( float );
    vb_descs[0].input_rate = SDL_GPU_VERTEXINPUTRATE_VERTEX;
    vb_descs[1].slot = 1;
    vb_descs[1].pitch = sizeof( gpu_quad_3d );
    vb_descs[1].input_rate = SDL_GPU_VERTEXINPUTRATE_INSTANCE;

    SDL_GPUVertexAttribute attrs[8]{};
    attrs[0] = { 0, 0, SDL_GPU_VERTEXELEMENTFORMAT_FLOAT2, 0 };
    attrs[1] = { 1, 1, SDL_GPU_VERTEXELEMENTFORMAT_FLOAT4, 0 };
    attrs[2] = { 2, 1, SDL_GPU_VERTEXELEMENTFORMAT_FLOAT4, 16 };
    attrs[3] = { 3, 1, SDL_GPU_VERTEXELEMENTFORMAT_FLOAT4, 32 };
    attrs[4] = { 4, 1, SDL_GPU_VERTEXELEMENTFORMAT_FLOAT4, 48 };
    attrs[5] = { 5, 1, SDL_GPU_VERTEXELEMENTFORMAT_FLOAT4, 64 };
    attrs[6] = { 6, 1, SDL_GPU_VERTEXELEMENTFORMAT_FLOAT4, 80 };
    attrs[7] = { 7, 1, SDL_GPU_VERTEXELEMENTFORMAT_FLOAT4, 96 };

    SDL_GPUGraphicsPipelineCreateInfo pi{};
    pi.vertex_shader = vs;
    pi.fragment_shader = fs;
    pi.primitive_type = SDL_GPU_PRIMITIVETYPE_TRIANGLELIST;
    pi.vertex_input_state.vertex_buffer_descriptions = vb_descs;
    pi.vertex_input_state.num_vertex_buffers = 2;
    pi.vertex_input_state.vertex_attributes = attrs;
    pi.vertex_input_state.num_vertex_attributes = 8;
    pi.rasterizer_state.fill_mode = SDL_GPU_FILLMODE_FILL;
    pi.rasterizer_state.cull_mode = SDL_GPU_CULLMODE_NONE;
    pi.depth_stencil_state.enable_depth_test = true;
    pi.depth_stencil_state.enable_depth_write = true;
    pi.depth_stencil_state.compare_op = SDL_GPU_COMPAREOP_LESS;
    pi.target_info.num_color_targets = 0;
    pi.target_info.color_target_descriptions = nullptr;
    pi.target_info.depth_stencil_format = SDL_GPU_TEXTUREFORMAT_D32_FLOAT;
    pi.target_info.has_depth_stencil_target = true;

    ctx.shadow_pipeline = SDL_CreateGPUGraphicsPipeline( ctx.device, &pi );
    SDL_ReleaseGPUShader( ctx.device, vs );
    SDL_ReleaseGPUShader( ctx.device, fs );
    if( !ctx.shadow_pipeline ) {
        DebugLog( D_ERROR, DC_ALL ) << "render25d: shadow pipeline failed: "
                                    << SDL_GetError();
        return false;
    }
    return true;
}

SDL_GPUGraphicsPipeline *create_fullscreen_pipeline( SDL_GPUDevice *device,
        SDL_GPUShader *vs,
        const char *frag_name,
        unsigned int num_ubos,
        unsigned int num_samplers,
        SDL_GPUTextureFormat target_fmt )
{
    SDL_GPUShader *fs = load_shader( device, frag_name,
                                     SDL_GPU_SHADERSTAGE_FRAGMENT, num_ubos, num_samplers );
    if( !fs ) {
        return nullptr;
    }
    SDL_GPUColorTargetDescription rt{};
    rt.format = target_fmt;
    rt.blend_state.enable_blend = false;

    SDL_GPUGraphicsPipelineCreateInfo pi{};
    pi.vertex_shader = vs;
    pi.fragment_shader = fs;
    pi.primitive_type = SDL_GPU_PRIMITIVETYPE_TRIANGLELIST;
    pi.rasterizer_state.fill_mode = SDL_GPU_FILLMODE_FILL;
    pi.rasterizer_state.cull_mode = SDL_GPU_CULLMODE_NONE;
    pi.target_info.color_target_descriptions = &rt;
    pi.target_info.num_color_targets = 1;

    SDL_GPUGraphicsPipeline *pipe = SDL_CreateGPUGraphicsPipeline( device, &pi );
    SDL_ReleaseGPUShader( device, fs );
    if( !pipe ) {
        DebugLog( D_ERROR, DC_ALL ) << "render25d: pipeline failed for " << frag_name
                                    << ": " << SDL_GetError();
    }
    return pipe;
}

bool create_particles_pipeline( context_25d &ctx )
{
    SDL_GPUShader *vs = load_shader( ctx.device, "r25d_particles.vert",
                                     SDL_GPU_SHADERSTAGE_VERTEX, 1, 0 );
    SDL_GPUShader *fs = load_shader( ctx.device, "r25d_particles.frag",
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

    SDL_GPUVertexBufferDescription vb_descs[2]{};
    vb_descs[0].slot = 0;
    vb_descs[0].pitch = 2 * sizeof( float );
    vb_descs[0].input_rate = SDL_GPU_VERTEXINPUTRATE_VERTEX;
    vb_descs[1].slot = 1;
    vb_descs[1].pitch = sizeof( gpu_particle_instance );
    vb_descs[1].input_rate = SDL_GPU_VERTEXINPUTRATE_INSTANCE;

    SDL_GPUVertexAttribute attrs[4]{};
    attrs[0] = { 0, 0, SDL_GPU_VERTEXELEMENTFORMAT_FLOAT2, 0 };
    attrs[1] = { 1, 1, SDL_GPU_VERTEXELEMENTFORMAT_FLOAT4, 0 };
    attrs[2] = { 2, 1, SDL_GPU_VERTEXELEMENTFORMAT_FLOAT4, 16 };
    attrs[3] = { 3, 1, SDL_GPU_VERTEXELEMENTFORMAT_FLOAT4, 32 };

    SDL_GPUColorTargetDescription rt{};
    rt.format = SDL_GPU_TEXTUREFORMAT_R16G16B16A16_FLOAT;
    rt.blend_state.enable_blend = true;
    rt.blend_state.src_color_blendfactor = SDL_GPU_BLENDFACTOR_SRC_ALPHA;
    rt.blend_state.dst_color_blendfactor = SDL_GPU_BLENDFACTOR_ONE;
    rt.blend_state.color_blend_op = SDL_GPU_BLENDOP_ADD;
    rt.blend_state.src_alpha_blendfactor = SDL_GPU_BLENDFACTOR_ONE;
    rt.blend_state.dst_alpha_blendfactor = SDL_GPU_BLENDFACTOR_ONE;
    rt.blend_state.alpha_blend_op = SDL_GPU_BLENDOP_ADD;

    SDL_GPUGraphicsPipelineCreateInfo pi{};
    pi.vertex_shader = vs;
    pi.fragment_shader = fs;
    pi.primitive_type = SDL_GPU_PRIMITIVETYPE_TRIANGLELIST;
    pi.vertex_input_state.vertex_buffer_descriptions = vb_descs;
    pi.vertex_input_state.num_vertex_buffers = 2;
    pi.vertex_input_state.vertex_attributes = attrs;
    pi.vertex_input_state.num_vertex_attributes = 4;
    pi.rasterizer_state.fill_mode = SDL_GPU_FILLMODE_FILL;
    pi.rasterizer_state.cull_mode = SDL_GPU_CULLMODE_NONE;
    pi.target_info.color_target_descriptions = &rt;
    pi.target_info.num_color_targets = 1;

    ctx.particles_pipeline = SDL_CreateGPUGraphicsPipeline( ctx.device, &pi );
    SDL_ReleaseGPUShader( ctx.device, vs );
    SDL_ReleaseGPUShader( ctx.device, fs );
    if( !ctx.particles_pipeline ) {
        DebugLog( D_ERROR, DC_ALL ) << "render25d: particles pipeline failed: "
                                    << SDL_GetError();
        return false;
    }
    return true;
}

bool create_post_pipelines( context_25d &ctx )
{
    SDL_GPUShader *vs = load_shader( ctx.device, "r25d_fullscreen.vert",
                                     SDL_GPU_SHADERSTAGE_VERTEX, 0, 0 );
    if( !vs ) {
        return false;
    }
    ctx.lighting_pipeline = create_fullscreen_pipeline(
                                ctx.device, vs, "r25d_lighting.frag", 1, 7,
                                SDL_GPU_TEXTUREFORMAT_R16G16B16A16_FLOAT );
    ctx.water_pipeline = create_fullscreen_pipeline(
                             ctx.device, vs, "r25d_water.frag", 1, 4,
                             SDL_GPU_TEXTUREFORMAT_R16G16B16A16_FLOAT );
    ctx.bloom_extract_pipeline = create_fullscreen_pipeline(
                                     ctx.device, vs, "r25d_bloom_extract.frag", 1, 2,
                                     SDL_GPU_TEXTUREFORMAT_R16G16B16A16_FLOAT );
    ctx.bloom_blur_pipeline = create_fullscreen_pipeline(
                                  ctx.device, vs, "r25d_bloom_blur.frag", 1, 1,
                                  SDL_GPU_TEXTUREFORMAT_R16G16B16A16_FLOAT );
    ctx.tonemap_pipeline = create_fullscreen_pipeline(
                               ctx.device, vs, "r25d_tonemap.frag", 1, 7,
                               SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM );
    SDL_ReleaseGPUShader( ctx.device, vs );
    return ctx.lighting_pipeline && ctx.water_pipeline && ctx.bloom_extract_pipeline &&
           ctx.bloom_blur_pipeline && ctx.tonemap_pipeline;
}

} // namespace

SDL_GPUShader *load_shader( SDL_GPUDevice *device, const std::string &basename,
                            SDL_GPUShaderStage stage, unsigned int num_uniform_buffers,
                            unsigned int num_samplers )
{
    const SDL_GPUShaderFormat available = SDL_GetGPUShaderFormats( device );
    if( available == SDL_GPU_SHADERFORMAT_INVALID ) {
        DebugLog( D_ERROR, DC_ALL ) << "render25d: GPU device reports no shader formats";
        return nullptr;
    }
    for( const shader_format_entry &fmt : SHADER_FORMATS ) {
        if( ( available & fmt.flag ) == 0 ) {
            continue;
        }
        const std::string path = ( PATH_INFO::datadir() + "shaders/" + basename ) + fmt.suffix;
        const std::vector<unsigned char> bytes = read_binary_file( path );
        if( bytes.empty() ) {
            continue;
        }
        SDL_GPUShaderCreateInfo info{};
        info.code_size = bytes.size();
        info.code = bytes.data();
        info.entrypoint = nullptr;
        info.format = fmt.flag;
        info.stage = stage;
        info.num_samplers = num_samplers;
        info.num_uniform_buffers = num_uniform_buffers;
        SDL_GPUShader *shader = SDL_CreateGPUShader( device, &info );
        if( !shader ) {
            DebugLog( D_ERROR, DC_ALL ) << "render25d: SDL_CreateGPUShader failed for " << path
                                        << ": " << SDL_GetError();
        }
        return shader;
    }
    DebugLog( D_ERROR, DC_ALL ) << "render25d: no matching shader artifact for " << basename;
    return nullptr;
}

bool ensure_pipelines_and_static( context_25d &ctx, SDL_Renderer *renderer,
                                  SDL_GPUDevice *device )
{
    if( ctx.device != device || ctx.renderer != renderer ) {
        teardown_context( ctx );
        ctx.device = device;
        ctx.renderer = renderer;
    }
    if( ctx.init_failed ) {
        return false;
    }
    if( ctx.shadow_pipeline && ctx.sprite_mrt_pipeline && ctx.sprite_mrt_overlay_pipeline &&
        ctx.lighting_pipeline && ctx.water_pipeline &&
        ctx.particles_pipeline && ctx.bloom_extract_pipeline &&
        ctx.bloom_blur_pipeline && ctx.tonemap_pipeline && ctx.quad_vb &&
        ctx.nearest_sampler && ctx.linear_sampler &&
        ctx.fallback_emissive && ctx.fallback_normal &&
        ctx.meshes.mrt_pipeline && ctx.meshes.shadow_pipeline &&
        ctx.lod_terrain.pipeline ) {
        return true;
    }
    ctx.fallback_emissive = create_1x1_texture( ctx.device, { 0, 0, 0, 0 } );
    ctx.fallback_normal = create_1x1_texture( ctx.device, { 128, 128, 255, 255 } );
    if( !ctx.fallback_emissive || !ctx.fallback_normal || !create_samplers( ctx ) ||
        !create_quad_vertex_buffer( ctx ) || !create_shadow_pipeline( ctx ) ||
        !create_sprite_mrt_pipeline( ctx ) ||
        !create_particles_pipeline( ctx ) || !create_post_pipelines( ctx ) ) {
        ctx.init_failed = true;
        return false;
    }
    ensure_mesh_pipelines( ctx );
    ensure_lod_terrain_pipeline( ctx );
    return true;
}

} // namespace render25d::detail

#endif // TILES
