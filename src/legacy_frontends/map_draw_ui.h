#pragma once
#ifndef CATA_SRC_LEGACY_FRONTENDS_MAP_DRAW_UI_H
#define CATA_SRC_LEGACY_FRONTENDS_MAP_DRAW_UI_H

#include "coordinates.h"
#include "maptile_fwd.h"

class map;
struct drawsq_params;

namespace catacurses
{
class window;
} // namespace catacurses

struct map_draw_ui {
    static void draw( map &here, const catacurses::window &w, const tripoint_bub_ms &center );
    static void drawsq( const map &here, const catacurses::window &w, const tripoint_bub_ms &p,
                        const drawsq_params &params );
    static bool draw_maptile( const map &here, const catacurses::window &w,
                              const tripoint_bub_ms &p, const const_maptile &tile,
                              const drawsq_params &params );
    static void draw_from_above( const map &here, const catacurses::window &w,
                                 const tripoint_bub_ms &p, const const_maptile &tile,
                                 const drawsq_params &params );
};

#endif // CATA_SRC_LEGACY_FRONTENDS_MAP_DRAW_UI_H
