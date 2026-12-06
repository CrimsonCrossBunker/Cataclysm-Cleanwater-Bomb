#pragma once
#ifndef CATA_SRC_LEGACY_FRONTENDS_MAP_DRAW_UI_H
#define CATA_SRC_LEGACY_FRONTENDS_MAP_DRAW_UI_H

#include <map>
#include <optional>
#include <string>

#include "domains/systems/color.h"
#include "domains/systems/coordinates.h"
#include "domains/map/maptile_fwd.h"
#include "domains/systems/type_id.h"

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
    static void draw_explosion_ui( const tripoint_bub_ms &p, int r, const nc_color &col );
    static void draw_custom_explosion_ui(
        const std::map<tripoint_bub_ms, nc_color> &all_area,
        const std::optional<std::string> &tile_id,
        const explosion_light_str_id &light_effect,
        const std::optional<tripoint_bub_ms> &epicenter,
        bool circular_shockwave,
        const std::optional<tripoint_bub_ms> &shock_target,
        double arc_degrees );
};

#endif // CATA_SRC_LEGACY_FRONTENDS_MAP_DRAW_UI_H
