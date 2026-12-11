#pragma once
#ifndef CATA_SRC_LEGACY_FRONTENDS_MENUS_CREATURE_UI_H
#define CATA_SRC_LEGACY_FRONTENDS_MENUS_CREATURE_UI_H

#include "domains/systems/coordinates.h"

class Creature;
class Character;
class monster;
class npc;

namespace catacurses
{
class window;
} // namespace catacurses

struct creature_ui {
    static void draw( const Creature &c, const catacurses::window &w,
                      const point_bub_ms &origin, bool inverted );
    static void draw( const Creature &c, const catacurses::window &w,
                      const tripoint_bub_ms &origin, bool inverted );
    static int print_info( const Creature &c, const catacurses::window &w,
                           int vStart, int vLines, int column );
    static int print_avatar_info( const Character &a, const catacurses::window &w,
                                  int vStart, int vLines, int column );
    static int print_npc_info( const npc &n, const catacurses::window &w,
                               int line, int vLines, int column );
    static int print_monster_info( const monster &m, const catacurses::window &w,
                                   int vStart, int vLines, int column );
};

#endif // CATA_SRC_LEGACY_FRONTENDS_MENUS_CREATURE_UI_H
