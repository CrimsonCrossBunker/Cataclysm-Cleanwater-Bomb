#pragma once
#ifndef CATA_SRC_DOMAINS_CRAFTING_FARMING_SPLIT_INTERNAL_H
#define CATA_SRC_DOMAINS_CRAFTING_FARMING_SPLIT_INTERNAL_H

#include "domains/systems/coordinates.h"

class Character;
class map;
struct farming_command;

namespace ccb::internal::farming_split
{

bool run_plant_relay_corn( Character &who, map &here, const tripoint_bub_ms &tile,
                           const farming_command &command );
bool run_work_maple_tree( Character &who, map &here, const farming_command &command );
bool run_harvest_flower( Character &who, map &here, const farming_command &command );
bool run_harvest_special_tree( Character &who, map &here, const farming_command &command );

} // namespace ccb::internal::farming_split

#endif // CATA_SRC_DOMAINS_CRAFTING_FARMING_SPLIT_INTERNAL_H
