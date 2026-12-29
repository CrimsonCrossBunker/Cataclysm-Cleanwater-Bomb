#pragma once
#ifndef CATA_SRC_LEGACY_FRONTENDS_SDL_CATA_TILES_SUBTILE_H
#define CATA_SRC_LEGACY_FRONTENDS_SDL_CATA_TILES_SUBTILE_H

#if defined(TILES)

#include "legacy_frontends/sdl/view_snapshot.h"

class map;
class memorized_tile;
class optional_vpart_position;

class Character;
class vehicle;
void capture_subtile_vpart( const vehicle &veh, const tripoint_rel_ms &world_rel,
                            Character &you, const tile_render_info &tri,
                            tile_render_info::sprite *var, const std::optional<RGBColor> &tint );
void capture_subtile_vpart( const optional_vpart_position &ovp, Character &you,
                            const tile_render_info &tri,
                            tile_render_info::sprite *var, const std::optional<RGBColor> &tint );
void capture_memorized_subtile_vparts( const memorized_tile &t, const tile_render_info &tri,
                                       tile_render_info::sprite *var );

#endif // TILES
#endif // CATA_SRC_LEGACY_FRONTENDS_SDL_CATA_TILES_SUBTILE_H
