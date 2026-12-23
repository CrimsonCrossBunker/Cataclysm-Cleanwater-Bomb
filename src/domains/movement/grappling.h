#pragma once
#ifndef CATA_SRC_DOMAINS_MOVEMENT_GRAPPLING_H
#define CATA_SRC_DOMAINS_MOVEMENT_GRAPPLING_H

#include <optional>
#include "domains/movement/grab.h"

class Creature;
namespace ccb::domains::grappling
{
// Ported from fairyarmadillo (worm-girl), CTLG #26 and #58, CC-BY-SA-3.0.
// Holds are ordinary sourced effects: savegames and MP snapshots share one codec.
Creature *held_creature( Character &who );
Character *holder( Creature &victim );
bool holding( const Character &who );
void release( Character &who );
void maintain( Character &who );
bool escape( Creature &victim, bool attacking = false );
bool prepare_drag( Character &who, map &here, const tripoint_bub_ms &destination );
void finish_drag( Character &who, map &here, const tripoint_abs_ms &previous );
void capture_target( grab_selection &choice, Creature &target );
Creature *selected_target( Character &who, const grab_selection &choice );
bool can_grab( Character &who, Creature &victim );
bool execute_creature_grab( Character &who, map &here, const grab_selection &choice );
std::optional<grab_selection> query_throw( Character &who, map &here );
bool execute_throw( Character &who, map &here, const grab_selection &choice );
} // namespace ccb::domains::grappling

// Object handling stays separate from creature-grapple validation and execution.
std::optional<grab_selection> query_object_grab( Character &, map &, const tripoint_bub_ms & );
bool execute_object_grab( Character &, map &, const grab_selection & );
#endif
