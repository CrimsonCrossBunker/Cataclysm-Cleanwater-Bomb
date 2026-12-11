#pragma once
#ifndef CATA_SRC_LIVE_VIEW_H
#define CATA_SRC_LIVE_VIEW_H

#include <memory>
#include <optional>

#include "legacy_frontends/curses/cursesdef.h"
#include "domains/map/point.h"

class ui_adaptor;

class live_view
{
    public:
        live_view();
        ~live_view();

        void init();
        void show( const tripoint &p, std::optional<point> subtile = std::nullopt );
        bool is_enabled();
        void hide();

    private:
        tripoint mouse_position;
        std::optional<point> mouse_subtile;

        catacurses::window win;
        std::unique_ptr<ui_adaptor> ui;
};

#endif // CATA_SRC_LIVE_VIEW_H
