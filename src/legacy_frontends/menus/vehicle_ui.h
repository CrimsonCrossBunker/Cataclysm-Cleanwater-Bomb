#pragma once
#ifndef CATA_SRC_LEGACY_FRONTENDS_MENUS_VEHICLE_UI_H
#define CATA_SRC_LEGACY_FRONTENDS_MENUS_VEHICLE_UI_H

#include <map>

#include "domains/map/point.h"
#include "domains/systems/type_id.h"
#include "domains/systems/units.h"

class map;
class vehicle;

namespace catacurses
{
class window;
} // namespace catacurses

struct vehicle_ui {
    static void print_fuel_indicator(
        vehicle &veh, map &here, const catacurses::window &w, const point &p,
        const itype_id &fuel_type, bool verbose = false, bool desc = false );
    static void print_fuel_indicator(
        vehicle &veh, map &here, const catacurses::window &w, const point &p,
        const itype_id &fuel_type, std::map<itype_id, units::energy> fuel_usages,
        bool verbose = false, bool desc = false );
    static int print_part_list(
        const vehicle &veh, const catacurses::window &win, int y1, int max_y,
        int width, int p, int hl = -1, bool detail = false, bool include_fakes = true,
        bool world_tile = false );
    static void print_vparts_descs(
        const vehicle &veh, const catacurses::window &win, int max_y, int width,
        int p, int &start_at, int &start_limit );
    static void print_fuel_indicators(
        vehicle &veh, map &here, const catacurses::window &win, const point &p,
        int start_index = 0, bool fullsize = false, bool verbose = false,
        bool desc = false, bool isHorizontal = false );
    static void print_speed_gauge(
        const vehicle &veh, map &here, const catacurses::window &win,
        const point &p, int spacing = 0 );
};

#endif // CATA_SRC_LEGACY_FRONTENDS_MENUS_VEHICLE_UI_H
