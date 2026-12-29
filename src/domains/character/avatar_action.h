#pragma once
#ifndef CATA_SRC_AVATAR_ACTION_H
#define CATA_SRC_AVATAR_ACTION_H

#include <functional>
#include <optional>
#include <string>

#include "domains/systems/coordinates.h"
#include "domains/movement/walking.h"

class Character;
class item;
class item_location;
class map;
class monster;
class turret_data;
struct walk_move_choices;

namespace ccb::domains::vehicles::subtile
{
struct subtile_step_plan;
} // namespace ccb::domains::vehicles::subtile

namespace avatar_action
{

/** Eat food or fuel  'E' (or 'a') */
void eat( Character &you, item_location &loc );

// special rules for eating: grazing etc
// returns false if no rules are needed
bool eat_here( Character &you );
void eat_or_use( Character &you, item_location loc );

// Standard movement; handles attacks, traps, &c. Returns false if auto move
// should be canceled
bool move( Character &you, map &m, const tripoint_rel_ms &d );
// Shared native simulation. Explicit choices never open the host player's UI.
bool move( Character &you, map &m, const tripoint_rel_ms &d,
           const walk_move_choices *choices );
/** Handles swimming by the player. Called by avatar_action::move(). */
void swim( map &m, Character &you, const tripoint_bub_ms &p );
void swim( map &m, Character &you, const tripoint_bub_ms &p,
           const walk_move_choices *choices );

bool confirm_non_hostile_melee_attack( Character &you, const monster &critter );
void autoattack( Character &you, map &m );
/** Whether the currently wielded weapon offers a usable mounted charge. */
bool mounted_charge_available( const Character &you, bool body_charge = false );
void mounted_charge( Character &you, bool body_charge = false );

void mend( Character &you, item_location loc );

/**
 * Checks if the weapon is valid and if the player meets certain conditions for firing it.
 * Used for validating ACT_AIM and turret weapon
 * @return True if all conditions are true, otherwise false.
 */
bool can_fire_weapon( Character &you, const map &m, const item &weapon );

/** Checks if the wielded weapon is a gun and can be fired then starts interactive aiming */
void fire_wielded_weapon( Character &you, bool sweeping = false );

/** Stores fake gun specified by the mutation and starts interactive aiming */
void fire_ranged_mutation( Character &you, const item &fake_gun );

/** Stores fake gun specified by the bionic and starts interactive aiming */
void fire_ranged_bionic( Character &you, const item &fake_gun, unsigned int uid );

/**
 * Checks if the player can manually (with their 2 hands, not via vehicle controls)
 * fire a turret and then starts interactive aiming.
 * Assumes that the turret is on player position.
 * @return true if attempt to fire was successful (aim then cancel is also considered success)
 */
bool fire_turret_manual( Character &you, map &m, turret_data &turret, bool sweeping = false );

// Throw an item  't'
void plthrow( Character &you, item_location loc,
              const std::optional<tripoint_bub_ms> &blind_throw_from_pos = std::nullopt );

// Throw the wielded item
void plthrow_wielded( Character &you,
                      const std::optional<tripoint_bub_ms> &blind_throw_from_pos = std::nullopt );

// Use item; also tries E,R,W  'a'
void use_item( Character &you, item_location &loc, std::string const &method = {} );

/** Check if avatar is stealing a weapon. */
bool check_stealing( Character &who, item &weapon );

bool handle_subtile_vehicle_step(
    Character &you, map &m, const tripoint_bub_ms &you_pos,
    const tripoint_bub_ms &dest_loc,
    const walk_move_choices *choices, bool local_input,
    const std::function<bool()> &at_origin, bool &out_result,
    std::optional<ccb::domains::vehicles::subtile::subtile_step_plan> *out_plan = nullptr );
} // namespace avatar_action

#endif // CATA_SRC_AVATAR_ACTION_H
