#pragma once
#ifndef CATA_SRC_NPC_ATTACK_SPLIT_INTERNAL_H
#define CATA_SRC_NPC_ATTACK_SPLIT_INTERNAL_H

#include "domains/systems/coordinates.h" // IWYU pragma: export
#include "item.h" // IWYU pragma: export
#include "domains/map/map.h" // IWYU pragma: export
#include "domains/npc/npc.h" // IWYU pragma: export

class Creature;
class creature_tracker;
struct damage_instance;
class map;
class npc;

namespace npc_attack_constants
{
// if you are attacking your target, multiply potential by this number
inline constexpr float target_modifier = 1.5f;
// if you kill the creature, multiply the potential by this number
inline constexpr float kill_modifier = 1.5f;
// the amount of penalty if the npc has to change what it's wielding
// update this number and comment when that is no longer a flat -15 moves
inline constexpr int base_time_penalty = 3;
// we want this out of our hands, pronto.
// give a large buff to the attack value so it prioritizes this
inline constexpr int base_throw_now = 10000;
} // namespace npc_attack_constants

namespace npc_attack_detail
{
bool has_obstruction( const map &here, const creature_tracker &creatures,
                      const tripoint_bub_ms &from, const tripoint_bub_ms &to,
                      bool check_ally = false );
double damage_after_armor( const damage_instance &damage, const Creature &target );
bool can_move( const npc &source );
} // namespace npc_attack_detail

#endif // CATA_SRC_NPC_ATTACK_SPLIT_INTERNAL_H
