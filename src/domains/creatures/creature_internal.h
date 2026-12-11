#pragma once
#ifndef CATA_SRC_DOMAINS_CREATURES_CREATURE_INTERNAL_H
#define CATA_SRC_DOMAINS_CREATURES_CREATURE_INTERNAL_H

#include <set> // IWYU pragma: export

#include "domains/systems/coordinates.h" // IWYU pragma: export

class Character;
class Creature;
class map;

namespace ccb::internal::creature_split
{

bool majority_rule( bool a_vote, bool b_vote, bool c_vote );
bool overlaps_vehicle( const std::set<tripoint_abs_ms> &veh_area, const tripoint_abs_ms &pos,
                       int area );
Character *mounted_rider_hit_redirect( Creature &target );
void notify_pyromania_fire_seen( const map &here, const Creature &target );

} // namespace ccb::internal::creature_split

#endif // CATA_SRC_DOMAINS_CREATURES_CREATURE_INTERNAL_H
