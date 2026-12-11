#pragma once
#ifndef CATA_SRC_LEGACY_FRONTENDS_SDL_CATA_TILES_SNOW_WATER_H
#define CATA_SRC_LEGACY_FRONTENDS_SDL_CATA_TILES_SNOW_WATER_H

#if defined(TILES)

#include "domains/systems/coordinates.h"

class map;

// Deep swimmable water (excluding water cubes) hides its submerged column
// when viewed from above water (#1415).
bool is_opaque_deep_water( const map &here, const tripoint_bub_ms &pos,
                           bool underwater_view );

#endif // TILES
#endif // CATA_SRC_LEGACY_FRONTENDS_SDL_CATA_TILES_SNOW_WATER_H
