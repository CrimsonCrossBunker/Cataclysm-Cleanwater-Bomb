#include "legacy_frontends/render3d/render3d_entity_tint.h"

#if defined(TILES)

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <string>

#include <imgui/imgui.h>

#include "domains/systems/hsv_color.h"
#include "item.h"

namespace render3d::detail
{

void grade_fallback_color( const std::optional<color_grading_mask> &mask,
                           float &r, float &g, float &b )
{
    if( !mask || !mask->active() ) {
        return;
    }
    const RGBColor graded = mask->apply( RGBColor{
        static_cast<uint8_t>( std::lround( r * 255.0f ) ),
        static_cast<uint8_t>( std::lround( g * 255.0f ) ),
        static_cast<uint8_t>( std::lround( b * 255.0f ) ), 255
    } );
    r = graded.r / 255.0f;
    g = graded.g / 255.0f;
    b = graded.b / 255.0f;
}

SDL_GPUGraphicsPipeline *create_translucent_pipeline(
    SDL_GPUDevice *device, SDL_GPUGraphicsPipelineCreateInfo &pi,
    SDL_GPUColorTargetDescription &color_desc )
{
    color_desc.blend_state.enable_color_write_mask = true;
    color_desc.blend_state.color_write_mask = SDL_GPU_COLORCOMPONENT_R |
            SDL_GPU_COLORCOMPONENT_G | SDL_GPU_COLORCOMPONENT_B;
    color_desc.blend_state.enable_blend = true;
    color_desc.blend_state.src_color_blendfactor = SDL_GPU_BLENDFACTOR_SRC_ALPHA;
    color_desc.blend_state.dst_color_blendfactor = SDL_GPU_BLENDFACTOR_ONE_MINUS_SRC_ALPHA;
    color_desc.blend_state.color_blend_op = SDL_GPU_BLENDOP_ADD;
    color_desc.blend_state.src_alpha_blendfactor = SDL_GPU_BLENDFACTOR_ONE;
    color_desc.blend_state.dst_alpha_blendfactor = SDL_GPU_BLENDFACTOR_ZERO;
    color_desc.blend_state.alpha_blend_op = SDL_GPU_BLENDOP_ADD;
    return SDL_CreateGPUGraphicsPipeline( device, &pi );
}

void populate_item_fallback_sprite(
    const item &itm, const std::optional<color_grading_mask> &mask,
    const tile_tone &tone, const bool nv_tint, sprite_info &ispr, bool &itex,
    float &ir, float &ig, float &ib )
{
    ispr.opacity = mask ? mask->opacity : 1.0f;
    ispr.translucent = ispr.opacity < 1.0f;
    ispr.vertex_color_is_source = true;
    ImVec4 ic( 1.0f, 1.0f, 1.0f, 1.0f );
    if( g_ctx.glyph_tex ) {
        const std::string &sym = itm.symbol();
        const uint32_t cp = sym.empty() ? '?' : static_cast<unsigned char>( sym[0] );
        const int gc = ( cp > 32 && cp <= 126 ) ? static_cast<int>( cp ) - 32 : '?' - 32;
        ispr.atlas = g_ctx.glyph_tex;
        ispr.u0 = ( gc % 16 ) * g_ctx.glyph_cell_w /
                  static_cast<float>( g_ctx.glyph_atlas_w );
        const int glyph_row = gc / 16;
        ispr.v0 = glyph_row * g_ctx.glyph_cell_h /
                  static_cast<float>( g_ctx.glyph_atlas_h );
        ispr.u1 = ispr.u0 + g_ctx.glyph_cell_w /
                  static_cast<float>( g_ctx.glyph_atlas_w );
        ispr.v1 = ispr.v0 + g_ctx.glyph_cell_h /
                  static_cast<float>( g_ctx.glyph_atlas_h );
        ispr.aspect = g_ctx.glyph_cell_h > 0
                      ? static_cast<float>( g_ctx.glyph_cell_w ) / g_ctx.glyph_cell_h : 1.0f;
        ispr.base_drop = 0.0f;
        itex = true;
        ic = itm.color();
    }
    if( mask ) {
        const RGBColor source{
            static_cast<uint8_t>( std::lround( ic.x * 255.0f ) ),
            static_cast<uint8_t>( std::lround( ic.y * 255.0f ) ),
            static_cast<uint8_t>( std::lround( ic.z * 255.0f ) ), 255
        };
        const RGBColor graded = mask->apply( source );
        ic.x = graded.r / 255.0f;
        ic.y = graded.g / 255.0f;
        ic.z = graded.b / 255.0f;
    }
    const float shade = nv_tint ? 1.0f : tone.shade;
    ir = ic.x * shade;
    ig = ic.y * shade;
    ib = ic.z * shade;
}

void assemble_bucket_instances(
    const std::vector<instance_bucket> &buckets, const size_t bucket_count,
    const vec3 &eye, std::vector<draw_segment> &segments,
    std::vector<decal_instance> &translucent, std::vector<float> &inst )
{
    constexpr size_t stride = INSTANCE_STRIDE / sizeof( float );
    for( size_t bucket_index = 0; bucket_index < bucket_count; ++bucket_index ) {
        const instance_bucket &b = buckets[bucket_index];
        if( b.data.empty() ) {
            continue;
        }
        const int first = static_cast<int>( inst.size() / stride );
        for( size_t offset = 0; offset < b.data.size(); offset += stride ) {
            const float *const entry = b.data.data() + offset;
            if( ( static_cast<int>( entry[14] ) & INST_FLAG_TRANSLUCENT ) != 0 ) {
                decal_instance sprite;
                sprite.mode = b.mode;
                sprite.atlas = b.atlas;
                std::copy_n( entry, stride, sprite.f );
                sprite.sort_key = ( entry[0] - eye.x ) * g_basis_f.x +
                                  ( entry[1] - eye.y ) * g_basis_f.y;
                translucent.push_back( sprite );
            } else {
                inst.insert( inst.end(), entry, entry + stride );
            }
        }
        const int size = static_cast<int>( inst.size() / stride ) - first;
        if( size > 0 ) {
            segments.push_back( draw_segment{ b.mode, b.atlas, first, size } );
        }
    }
}

void append_translucent_segments(
    std::vector<decal_instance> &translucent, std::vector<draw_segment> &segments,
    std::vector<float> &inst )
{
    constexpr size_t stride_floats = INSTANCE_STRIDE / sizeof( float );
    std::stable_sort( translucent.begin(), translucent.end(),
    []( const decal_instance & a, const decal_instance & b ) {
        return a.sort_key > b.sort_key;
    } );
    for( size_t i = 0; i < translucent.size(); ) {
        size_t j = i + 1;
        while( j < translucent.size() && translucent[j].atlas == translucent[i].atlas &&
               translucent[j].mode == translucent[i].mode ) {
            ++j;
        }
        segments.push_back( draw_segment{ translucent[i].mode, translucent[i].atlas,
                                          static_cast<int>( inst.size() / stride_floats ),
                                          static_cast<int>( j - i ), true } );
        for( size_t k = i; k < j; ++k ) {
            inst.insert( inst.end(), translucent[k].f, translucent[k].f + stride_floats );
        }
        i = j;
    }
}

void render_translucent_pass(
    SDL_GPUCommandBuffer *cmd, const frame_slot &slot,
    SDL_GPUColorTargetInfo &color_target, SDL_GPUDepthStencilTargetInfo &depth_target,
    const SDL_GPUBufferBinding &inst_bind, const std::vector<draw_segment> &segments,
    vert_uniforms &uniforms, frag_uniforms &frag_ub )
{
    ( void )slot;
    color_target.load_op = SDL_GPU_LOADOP_LOAD;
    depth_target.load_op = SDL_GPU_LOADOP_LOAD;
    depth_target.store_op = SDL_GPU_STOREOP_DONT_CARE;
    SDL_GPURenderPass *transparent_pass = SDL_BeginGPURenderPass( cmd, &color_target, 1,
                                          &depth_target );
    SDL_BindGPUGraphicsPipeline( transparent_pass, g_ctx.pipeline_translucent );
    const SDL_GPUBufferBinding vbs[2] = { { g_ctx.quad_vb, 0 }, inst_bind };
    SDL_BindGPUVertexBuffers( transparent_pass, 0, vbs, 2 );
    uniforms.params = { static_cast<float>( MODE_BILLBOARD ), 0.0f, 0.0f, 0.0f };
    SDL_PushGPUVertexUniformData( cmd, 0, &uniforms, sizeof( uniforms ) );
    frag_ub.mask_params[3] = 0.0f;
    SDL_PushGPUFragmentUniformData( cmd, 0, &frag_ub, sizeof( frag_ub ) );
    for( const draw_segment &seg : segments ) {
        if( !seg.translucent ) {
            continue;
        }
        SDL_GPUTextureSamplerBinding binding{};
        SDL_GPUTexture *const atlas_gpu = seg.atlas ? gpu_texture_of( seg.atlas ) : nullptr;
        binding.texture = atlas_gpu ? atlas_gpu : g_ctx.fallback_tex;
        binding.sampler = g_ctx.sampler;
        SDL_BindGPUFragmentSamplers( transparent_pass, 0, &binding, 1 );
        SDL_DrawGPUPrimitives( transparent_pass, 6, seg.num_instances, 0, seg.first_instance );
    }
    SDL_EndGPURenderPass( transparent_pass );
}

} // namespace render3d::detail

#endif // TILES
