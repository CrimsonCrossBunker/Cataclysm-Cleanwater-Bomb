#pragma once
#ifndef CATA_SRC_LEGACY_FRONTENDS_RENDER3D_RENDER3D_POSTPROCESS_H
#define CATA_SRC_LEGACY_FRONTENDS_RENDER3D_RENDER3D_POSTPROCESS_H

#if defined(TILES)

#include <vector>

#include "domains/systems/coordinates.h"
#include "legacy_frontends/render3d/render3d_internal.h"

namespace render3d::detail
{

void init_postprocess( SDL_Renderer *renderer, SDL_GPUDevice *device );
void teardown_postprocess();
bool composite_postprocess_texture( SDL_Renderer *renderer, SDL_Texture *color_tex_sdl,
                                  const SDL_FRect &dest );
bool build_compass_atlas( SDL_Renderer *renderer );
void push_world_compass( bucket_collector &collector, const tripoint_bub_ms &upos,
                         const tripoint_bub_ms &center, int &count );
void mark_same_level_wall( std::vector<float> &out, bool current_level );

} // namespace render3d::detail

#endif // TILES
#endif // CATA_SRC_LEGACY_FRONTENDS_RENDER3D_RENDER3D_POSTPROCESS_H
