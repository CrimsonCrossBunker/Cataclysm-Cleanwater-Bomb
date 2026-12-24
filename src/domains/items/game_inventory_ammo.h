#pragma once
#ifndef CATA_SRC_DOMAINS_ITEMS_GAME_INVENTORY_AMMO_H
#define CATA_SRC_DOMAINS_ITEMS_GAME_INVENTORY_AMMO_H

#include "item.h"

class Character;
class item_location;

namespace game_menus::inv
{
item::reload_option select_ammo( Character &you, const item_location &loc, bool prompt = false,
                                 bool empty = true );
} // namespace game_menus::inv

#endif // CATA_SRC_DOMAINS_ITEMS_GAME_INVENTORY_AMMO_H
