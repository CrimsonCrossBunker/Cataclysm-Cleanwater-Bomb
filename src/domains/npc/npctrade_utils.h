#pragma once
#ifndef CATA_SRC_NPCTRADE_UTILS_H
#define CATA_SRC_NPCTRADE_UTILS_H
#include <list>
#include <vector>

#include "domains/systems/coordinates.h"

class npc;
class item;
class time_duration;

constexpr char const *fallback_name = "NPC Shopkeeper unsorted fallback zone";

void add_fallback_zone( npc &guy );
std::list<item> distribute_items_to_npc_zones( std::list<item> &items, npc &guy,
        std::vector<tripoint_abs_ms> *changed_tiles = nullptr );
void consume_items_in_zones( npc &guy, time_duration const &elapsed );

#endif // CATA_SRC_NPCTRADE_UTILS_H
