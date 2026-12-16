#pragma once
#ifndef CATA_SRC_LEGACY_FRONTENDS_RENDER3D_RENDER3D_PIPELINES_H
#define CATA_SRC_LEGACY_FRONTENDS_RENDER3D_RENDER3D_PIPELINES_H

#if defined(TILES)

#include "legacy_frontends/render3d/render3d_context.h"

namespace render3d::detail
{

bool probe( SDL_Renderer *renderer );

} // namespace render3d::detail

#endif // TILES
#endif // CATA_SRC_LEGACY_FRONTENDS_RENDER3D_RENDER3D_PIPELINES_H
