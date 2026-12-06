#pragma once
#ifndef CATA_SRC_DOMAINS_CHARACTER_CHARACTER_ACTIONS_H
#define CATA_SRC_DOMAINS_CHARACTER_CHARACTER_ACTIONS_H

#include <string>

#include "core/character_fwd.h"
#include "core/npc_fwd.h"
#include "domains/systems/type_id.h"

class item_location;
struct bionic;

namespace ccb::domains::character
{

void disarm_npc( Character &actor, npc &target );
void steal_from_npc( Character &actor, npc &target );

bool read_book( Character &actor, item_location &book );
bool read_book( Character &actor, item_location &book, item_location ereader );

void longpull_interactive( Character &actor, const std::string &name );

bool is_walk_mode_desired( const Character &actor );
void set_walk_mode_desired( Character &actor );
bool is_run_mode_desired( const Character &actor );
void toggle_run_mode_desired( Character &actor );
bool is_crouch_mode_desired( const Character &actor );
void toggle_crouch_mode_desired( Character &actor );
bool is_prone_mode_desired( const Character &actor );
void toggle_prone_mode_desired( Character &actor );
void cycle_desired_move_mode( Character &actor );
void cycle_desired_move_mode_reverse( Character &actor );

void reassign_bionic_invlet( Character &actor, bionic &target, int new_invlet );

void assign_missing_mutation_invlets( Character &actor );
void reassign_mutation_invlet( Character &actor, const trait_id &mut_id, char new_invlet );
bool can_activate_mutation_manually( const Character &actor, const trait_id &mut_id,
                                     bool check_stamina = true );
bool toggle_mutation_power( Character &actor, const trait_id &mut_id );
void toggle_mutation_sprite( Character &actor, const trait_id &mut_id );

} // namespace ccb::domains::character

#endif // CATA_SRC_DOMAINS_CHARACTER_CHARACTER_ACTIONS_H
