#pragma once
#ifndef CATA_SRC_LEGACY_FRONTENDS_MENUS_INVENTORY_ACTION_UI_H
#define CATA_SRC_LEGACY_FRONTENDS_MENUS_INVENTORY_ACTION_UI_H

#include <optional>

#include "domains/items/item_location.h"
#include "domains/systems/coordinates.h"

class Character;
using avatar = Character;
class game;

namespace ccb::legacy_frontends::menus
{

void pickup_interactive( game &g_inst );
void pickup_tile_interactive( game &g_inst, const tripoint_bub_ms &p );
void pickup_all_interactive( game &g_inst );
void drop_in_direction_interactive( game &g_inst, const tripoint_bub_ms &pnt );
void unload_container_interactive( game &g_inst, const std::optional<tripoint_bub_ms> &p );
void insert_item_interactive( game &g_inst );
void insert_item_targets_interactive( game &g_inst, drop_locations &targets );
void disassemble_interactive( avatar &you );
void pick_martial_style_interactive( avatar &you );

} // namespace ccb::legacy_frontends::menus

#endif // CATA_SRC_LEGACY_FRONTENDS_MENUS_INVENTORY_ACTION_UI_H
