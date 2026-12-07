#pragma once
#ifndef CATA_SRC_LEGACY_FRONTENDS_MENUS_CHARACTER_UI_H
#define CATA_SRC_LEGACY_FRONTENDS_MENUS_CHARACTER_UI_H

class Character;
class item;
class ui_adaptor;

namespace catacurses
{
class window;
} // namespace catacurses

struct character_ui {
    static void print_encumbrance(
        const Character &who, ui_adaptor &ui, const catacurses::window &win,
        int line = -1, const item *selected_clothing = nullptr );
    static void show_power_bionics( Character &who );
    static void show_power_mutations( Character &who );
    static void disp_morale( Character &who );
};

#endif // CATA_SRC_LEGACY_FRONTENDS_MENUS_CHARACTER_UI_H
