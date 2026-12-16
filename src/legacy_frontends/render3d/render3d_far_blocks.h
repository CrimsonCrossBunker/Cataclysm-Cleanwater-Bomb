#pragma once
#ifndef CATA_SRC_LEGACY_FRONTENDS_RENDER3D_RENDER3D_FAR_BLOCKS_H
#define CATA_SRC_LEGACY_FRONTENDS_RENDER3D_RENDER3D_FAR_BLOCKS_H

#if defined(TILES)

#include <array>
#include <functional>
#include <string>
#include <vector>

#include "legacy_frontends/render3d/render3d_context.h"

class Character;
using avatar = Character;
class map;
struct WORLD;
struct graded_surface;
struct ter_t;

namespace render3d::detail
{

struct far_gather_callbacks {
    std::function<std::vector<float> &( int, SDL_Texture * )> bucket_for;
    std::function<bool( const tripoint_abs_ms & )> gray_los_visible;
    std::function<void( const tripoint_bub_ms &, point, float, bool, const graded_surface * )>
    gather_memory_tile;
    std::function<void( const ter_t &, const tripoint_bub_ms &, point, float,
                        const graded_surface *, const std::array<ter_id, 4> & )>
    gather_structure_tile;
};

bool gather_distant_terrain(
    map &here, avatar &you, const tripoint_bub_ms &center, const tripoint_bub_ms &upos,
    const WORLD *current_world, const std::string &current_dimension,
    std::vector<instance_bucket> &buckets, int &count,
    const view_frustum &frustum, const view_frustum *caster_frustum,
    const far_gather_callbacks &cb );

} // namespace render3d::detail

#endif // TILES
#endif // CATA_SRC_LEGACY_FRONTENDS_RENDER3D_RENDER3D_FAR_BLOCKS_H
