#pragma once
#ifndef CATA_SRC_LEGACY_FRONTENDS_RENDER25D_RENDER25D_ENTRY_H
#define CATA_SRC_LEGACY_FRONTENDS_RENDER25D_RENDER25D_ENTRY_H

#if defined(TILES)

#include <map>

#include "domains/map/mapdata.h"
#include "domains/map/point.h"
#include "domains/systems/coordinates.h"
#include "legacy_frontends/sdl/cata_tiles_types.h"
#include "legacy_frontends/sdl/sdl_wrappers.h"

class cata_tiles;

namespace render25d
{

bool draw_terrain_window( SDL_Renderer *renderer,
                          const SDL_FRect &dest,
                          const tripoint_bub_ms &view_p,
                          cata_tiles *tilecontext,
                          std::multimap<point, formatted_text> &overlay_strings,
                          color_block_overlay_container &color_blocks );

bool draw_published_terrain_window( SDL_Renderer *renderer,
                                    const SDL_FRect &dest,
                                    cata_tiles *tilecontext,
                                    std::multimap<point, formatted_text> &overlay_strings,
                                    color_block_overlay_container &color_blocks );

bool try_unproject_screen_to_2d_px( const point &scr_pos,
                                    const point &win_size,
                                    float &out_x,
                                    float &out_y ) noexcept;

bool handle_orbit_button( bool down ) noexcept;
bool handle_orbit_motion( float dx, float dy ) noexcept;
void cancel_orbit() noexcept;

void teardown();

} // namespace render25d

#endif // TILES

#endif // CATA_SRC_LEGACY_FRONTENDS_RENDER25D_RENDER25D_ENTRY_H
