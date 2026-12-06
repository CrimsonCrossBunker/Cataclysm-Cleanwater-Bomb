#pragma once
#ifndef CATA_SRC_CONSUMPTION_SPLIT_INTERNAL_H
#define CATA_SRC_CONSUMPTION_SPLIT_INTERNAL_H

#include <array>

#include "domains/systems/type_id.h"
#include "domains/character/character.h" // IWYU pragma: export
#include "item.h" // IWYU pragma: export

class Character;
class item;

namespace consumption_detail
{
const std::array<vitamin_id, 5> &carnivore_blacklist();
const std::array<vitamin_id, 2> &herbivore_blacklist();
bool eat( item &food, Character &you, bool force );
} // namespace consumption_detail

#endif // CATA_SRC_CONSUMPTION_SPLIT_INTERNAL_H
