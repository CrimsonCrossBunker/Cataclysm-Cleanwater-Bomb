#pragma once
#ifndef CATA_SRC_EXPLOSION_SPLIT_INTERNAL_H
#define CATA_SRC_EXPLOSION_SPLIT_INTERNAL_H

#include <vector> // IWYU pragma: export

#include "domains/systems/coordinates.h" // IWYU pragma: export
#include "domains/systems/type_id.h" // IWYU pragma: export
#include "item.h" // IWYU pragma: export
#include "domains/map/map.h" // IWYU pragma: export
#include "domains/npc/npc.h" // IWYU pragma: export

class Creature;
class map;

namespace explosion_handler
{
map *resolve_bubble_map( const map *m, const Creature *critter = nullptr );
void do_blast( map *m, const Creature *source, const tripoint_bub_ms &p, float power,
               float distance_factor, bool fire,
               const explosion_light_str_id &light_effect = explosion_light_str_id() );
std::vector<tripoint_bub_ms> shrapnel( map *m, const Creature *source,
                                       const tripoint_bub_ms &src, int power,
                                       int casing_mass, float per_fragment_mass, int range = -1 );
} // namespace explosion_handler

#endif // CATA_SRC_EXPLOSION_SPLIT_INTERNAL_H
