#pragma once
#ifndef CATA_SRC_LEGACY_FRONTENDS_RENDER3D_RENDER3D_INSTANCES_H
#define CATA_SRC_LEGACY_FRONTENDS_RENDER3D_RENDER3D_INSTANCES_H

#if defined(TILES)

#include <array>
#include <vector>

#include "domains/map/lightmap.h"
#include "legacy_frontends/render3d/render3d_context.h"

namespace render3d::detail
{

std::array<float, 4> emission_from_light( float emitted,
        const light_color_rgb &light_color = {} );
void push_instance( instance_sink out, float dx, float dy,
                    float z, float sx, float sy, float sz,
                    const sprite_info &spr, float r, float g, float b,
                    bool no_discard = false, int rota4 = 0,
                    bool side_strip = false, float pad_value = -1.0f,
                    bool ghost = false, float saturation = 1.0f,
                    bool memory = false, bool soft_alpha = false,
                    bool edge_skirt = false, int creature_relation = 0,
                    const std::array<float, 4> &emission = {}, bool water = false,
                    bool shadow_only = false, float flat_angle_rad = 0.0f );
void mark_cursor( std::vector<float> &out );
void mark_terrain_height( std::vector<float> &out );
void mark_water_surface( std::vector<float> &out );
void mark_same_level_wall( std::vector<float> &out, bool current_level,
                           const terrain_class &tc );
void mark_sun_transparent( std::vector<float> &out, bool transmits_sun,
                           bool sun_portal = false );
void push_lod_instance( instance_sink out, float dx, float dy,
                        float z, float sx, float sy, float sz,
                        const sprite_info &spr, float r, float g, float b,
                        bool no_discard = false, int rota4 = 0 );
int push_utility_shell( std::vector<float> &top_out, std::vector<float> &side_out,
                        float dx, float dy, float wz,
                        const sprite_info &spr, float r, float g, float b,
                        int rota4, bool ghost, float saturation,
                        bool memory, const std::array<float, 4> &emission = {} );

} // namespace render3d::detail

#endif // TILES
#endif // CATA_SRC_LEGACY_FRONTENDS_RENDER3D_RENDER3D_INSTANCES_H
