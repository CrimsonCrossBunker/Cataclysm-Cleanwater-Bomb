#pragma once
#ifndef CATA_SRC_LEGACY_FRONTENDS_RENDER3D_RENDER3D_ENTITY_TINT_H
#define CATA_SRC_LEGACY_FRONTENDS_RENDER3D_RENDER3D_ENTITY_TINT_H

#if defined(TILES)

#include <optional>
#include <vector>

#include "domains/systems/color_grading_mask.h"
#include "legacy_frontends/render3d/render3d_internal.h"

class item;

namespace render3d::detail
{

void grade_fallback_color( const std::optional<color_grading_mask> &mask,
                           float &r, float &g, float &b );

SDL_GPUGraphicsPipeline *create_translucent_pipeline(
    SDL_GPUDevice *device, SDL_GPUGraphicsPipelineCreateInfo &pi,
    SDL_GPUColorTargetDescription &color_desc );

void populate_item_fallback_sprite(
    const item &itm, const std::optional<color_grading_mask> &mask,
    const tile_tone &tone, bool nv_tint, sprite_info &ispr, bool &itex,
    float &ir, float &ig, float &ib );

void assemble_bucket_instances(
    const std::vector<instance_bucket> &buckets, size_t bucket_count,
    const vec3 &eye, std::vector<draw_segment> &segments,
    std::vector<decal_instance> &translucent, std::vector<float> &inst );

void append_translucent_segments(
    std::vector<decal_instance> &translucent, std::vector<draw_segment> &segments,
    std::vector<float> &inst );

void render_translucent_pass(
    SDL_GPUCommandBuffer *cmd, const frame_slot &slot,
    SDL_GPUColorTargetInfo &color_target, SDL_GPUDepthStencilTargetInfo &depth_target,
    const SDL_GPUBufferBinding &inst_bind, const std::vector<draw_segment> &segments,
    vert_uniforms &uniforms, frag_uniforms &frag_ub );

} // namespace render3d::detail

#endif // TILES
#endif // CATA_SRC_LEGACY_FRONTENDS_RENDER3D_RENDER3D_ENTITY_TINT_H
