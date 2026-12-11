#pragma once
#ifndef CATA_SRC_VEH_INTERACT_INTERNAL_H
#define CATA_SRC_VEH_INTERACT_INTERNAL_H

#include <cstddef>
#include <string>
#include <vector>

#include "legacy_frontends/curses/cursesdef.h"
#include "legacy_frontends/menus/veh_interact.h"

class map;
class vehicle;
class vpart_category;
class vpart_info;
struct vehicle_part;

struct veh_interact::install_info_t {
    int pos = 0;
    size_t tab = 0;
    std::vector<const vpart_info *> tab_vparts;
    std::vector<vpart_category> tab_list;
};

struct veh_interact::remove_info_t {
    int pos = 0;
    size_t tab = 0;
};

namespace ccb::legacy_frontends::menus::veh_interact_detail
{
std::string status_color( bool status );
std::string health_color( bool status );
bool can_refill_part( const map &here, const vehicle_part &pt );
void act_vehicle_unload_fuel( map &here, vehicle *veh );
void print_tank_details( const vehicle_part &pt, const catacurses::window &w, int y );
} // namespace ccb::legacy_frontends::menus::veh_interact_detail

#endif // CATA_SRC_VEH_INTERACT_INTERNAL_H
