#pragma once
#ifndef CATA_SRC_LEGACY_FRONTENDS_RENDER3D_RENDER3D_DISTANT_TERRAIN_H
#define CATA_SRC_LEGACY_FRONTENDS_RENDER3D_RENDER3D_DISTANT_TERRAIN_H

#if defined(TILES)

#include <functional>

#include "domains/systems/coordinates.h"
#include "legacy_frontends/render3d/render3d_internal.h"

class Character;
using avatar = Character;
class cata_tiles;
class map;

namespace render3d::detail
{

using distant_memory_tile_fn = std::function<bool( const tripoint_bub_ms &p, const point &d,
        float wz, bool with_furniture )>;

bool distant_terrain_enabled();

void prepare_distant_memory_window( map &here, avatar &you,
                                    const tripoint_bub_ms &center );

void gather_distant_terrain(
    cata_tiles *tiles, map &here, const avatar &you, const tripoint_bub_ms &center,
    const tripoint_bub_ms &observer_pos, const tripoint_bub_ms &upos,
    const view_frustum &frustum, bucket_collector &collector,
    const distant_memory_tile_fn &emit_memory_tile, int &count );

} // namespace render3d::detail

#endif // TILES
#endif // CATA_SRC_LEGACY_FRONTENDS_RENDER3D_RENDER3D_DISTANT_TERRAIN_H
