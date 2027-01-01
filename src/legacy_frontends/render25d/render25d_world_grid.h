#pragma once
#ifndef CATA_SRC_LEGACY_FRONTENDS_RENDER25D_RENDER25D_WORLD_GRID_H
#define CATA_SRC_LEGACY_FRONTENDS_RENDER25D_RENDER25D_WORLD_GRID_H

#if defined(TILES)

#include "domains/systems/coordinates.h"
#include "legacy_frontends/render25d/render25d_frame.h"

class Character;
class map;

namespace render25d
{

void publish_world_snapshot( const map &here, const Character &player,
                             const tripoint_bub_ms &view_p );
void clear_world_snapshot();
void populate_world_lighting_and_grid( frame_25d &frame, const tripoint_bub_ms &view_p );

} // namespace render25d

#endif // TILES

#endif // CATA_SRC_LEGACY_FRONTENDS_RENDER25D_RENDER25D_WORLD_GRID_H
