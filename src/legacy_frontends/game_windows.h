#pragma once
#ifndef CATA_SRC_LEGACY_FRONTENDS_GAME_WINDOWS_H
#define CATA_SRC_LEGACY_FRONTENDS_GAME_WINDOWS_H

#include <memory>

#include "legacy_frontends/curses/cursesdef.h"

class game;
class live_view;
class static_popup;

struct game_frontend_windows {
    game_frontend_windows();
    ~game_frontend_windows();

    catacurses::window w_terrain;
    catacurses::window w_overmap;
    catacurses::window w_omlegend;
    catacurses::window w_minimap;
    catacurses::window w_pixel_minimap;
    catacurses::window w_terrain_ptr;
    catacurses::window w_minimap_ptr;
    std::unique_ptr<static_popup> wait_popup;
    std::unique_ptr<live_view> liveview;
};

game_frontend_windows &game_windows( game &g );
const game_frontend_windows &game_windows( const game &g );

#endif // CATA_SRC_LEGACY_FRONTENDS_GAME_WINDOWS_H
