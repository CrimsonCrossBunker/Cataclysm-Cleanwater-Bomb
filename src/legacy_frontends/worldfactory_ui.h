#pragma once
#ifndef CATA_SRC_LEGACY_FRONTENDS_WORLDFACTORY_UI_H
#define CATA_SRC_LEGACY_FRONTENDS_WORLDFACTORY_UI_H

#include <cstddef>
#include <map>
#include <string>
#include <vector>

#include "domains/map/cuboid_rectangle.h"
#include "domains/map/point.h"
#include "domains/systems/type_id.h"

class input_context;
class worldfactory;
struct WORLD;

namespace catacurses
{
class window;
} // namespace catacurses

struct worldfactory_ui {
    static std::map<size_t, inclusive_rectangle<point>> draw_worldgen_tabs(
        const catacurses::window &w, size_t current );
    static void show_active_world_mods( worldfactory &wf,
                                        const std::vector<mod_id> &world_mods );
    static int show_worldgen_tab_options( const catacurses::window &win, WORLD *world,
                                          bool with_tabs );
    static int show_worldgen_tab_modselection( worldfactory &wf, const catacurses::window &win,
            WORLD *world, bool with_tabs );
    static int show_worldgen_basic( worldfactory &wf, WORLD *world );
    static int show_worldgen_advanced( worldfactory &wf, WORLD *world );
    static void draw_modselection_borders( const catacurses::window &win,
                                           const input_context &ctxtp );
    static std::map<int, inclusive_rectangle<point>> draw_mod_list(
        worldfactory &wf, const catacurses::window &w, int &start, size_t cursor,
        const std::vector<mod_id> &mods, bool is_active_list,
        const std::string &text_if_empty, const catacurses::window &w_shift,
        bool recalc_start,
        const std::vector<mod_id> &potential_conflicts = std::vector<mod_id>() );
};

#endif // CATA_SRC_LEGACY_FRONTENDS_WORLDFACTORY_UI_H
