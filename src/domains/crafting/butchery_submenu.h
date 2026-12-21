#pragma once
#ifndef CATA_SRC_DOMAINS_CRAFTING_BUTCHERY_SUBMENU_H
#define CATA_SRC_DOMAINS_CRAFTING_BUTCHERY_SUBMENU_H

#include <optional>
#include <vector>

#include "domains/crafting/butchery.h"
#include "domains/map/map_deps.h"

class Character;

std::optional<butcher_type> butcher_submenu( Character &player_character,
        const std::vector<map_stack::iterator> &corpses, int index = -1 );

#endif // CATA_SRC_DOMAINS_CRAFTING_BUTCHERY_SUBMENU_H
