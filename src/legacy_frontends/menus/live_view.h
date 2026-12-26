#pragma once
#ifndef CATA_SRC_LIVE_VIEW_H
#define CATA_SRC_LIVE_VIEW_H

#include <cstdint>
#include <memory>
#include <optional>

#include "domains/systems/calendar.h"
#include "legacy_frontends/curses/cursesdef.h"
#include "domains/map/point.h"

class map;
class ui_adaptor;

class live_view
{
    public:
        live_view();
        ~live_view();

        void init();
        bool show( const tripoint &p, std::optional<point> subtile = std::nullopt );
        void refresh_if_enabled( const map &here );
        bool is_enabled();
        bool hide();

    private:
        tripoint mouse_position;
        std::optional<point> mouse_subtile;
        time_point last_turn = calendar::before_time_starts;
        std::uint64_t last_seen_gen = 0;

        catacurses::window win;
        std::unique_ptr<ui_adaptor> ui;
};

#endif // CATA_SRC_LIVE_VIEW_H
