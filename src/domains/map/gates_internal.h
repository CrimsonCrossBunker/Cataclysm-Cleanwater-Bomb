#pragma once
#ifndef CATA_SRC_DOMAINS_MAP_GATES_INTERNAL_H
#define CATA_SRC_DOMAINS_MAP_GATES_INTERNAL_H

#include "domains/map/coords_fwd.h"
#include "domains/map/gates.h"

class Character;
class Creature;
class map;
class vehicle;
struct vehicle_part;
class vpart_position;

namespace ccb::internal::gates_subtile
{

int try_unlock_door_part_with_key( map &here, Character &who, const tripoint_bub_ms &target,
                                   vehicle &veh, int part_index );
void report_locked_or_open_vehicle_part( map &here, Character &who, const tripoint_bub_ms &target,
        vehicle &veh, const vpart_position &vp );
bool try_begin_open_subtile_door( map &here, Character &who, const tripoint_bub_ms &target,
                                  doors::opening &out_opening );
bool try_finish_open_subtile_door( map &here, Character &who, const tripoint_bub_ms &target,
                                   const doors::opening &started, bool &out_result );
const vehicle_part *find_locked_door_at( map &m, vehicle &veh, const tripoint_bub_ms &lockp );
bool try_unlock_vehicle_door_with_key( map &m, Creature &who, vehicle &veh,
                                       const tripoint_bub_ms &lockp,
                                       const vehicle_part *locked_door_vp );
bool has_key_unlockable_door_at( const map &m, const vehicle &veh, const tripoint_bub_ms &lockp,
                                 const Creature &who );

} // namespace ccb::internal::gates_subtile

#endif // CATA_SRC_DOMAINS_MAP_GATES_INTERNAL_H
