#pragma once
#ifndef CATA_SRC_DOMAINS_GAME_LEGACY_COMMAND_BRIDGE_H
#define CATA_SRC_DOMAINS_GAME_LEGACY_COMMAND_BRIDGE_H

#include <string>

#include "protocol/command.h"

class map;
struct spell_casting_choice;
struct walk_move_choices;

namespace Pickup
{
struct selection;
} // namespace Pickup

namespace cata_mp
{
struct firearm_intent;
struct melee_intent;
struct throw_intent;
} // namespace cata_mp

namespace ccb::domains::game
{

protocol::WalkMoveCmd to_walk_move_cmd( const walk_move_choices &choices,
        int dx = 0, int dy = 0, int dz = 0 );
walk_move_choices from_walk_move_cmd( const protocol::WalkMoveCmd &cmd );

protocol::PickupCmd to_pickup_cmd( const Pickup::selection &selection, const map &here );

protocol::ThrowCmd to_throw_cmd( const cata_mp::throw_intent &intent );
cata_mp::throw_intent from_throw_cmd( const protocol::ThrowCmd &cmd );

protocol::MeleeAttackCmd to_melee_cmd( const cata_mp::melee_intent &intent );
cata_mp::melee_intent from_melee_cmd( const protocol::MeleeAttackCmd &cmd );

protocol::FirearmActionCmd to_firearm_cmd( const cata_mp::firearm_intent &intent );
cata_mp::firearm_intent from_firearm_cmd( const protocol::FirearmActionCmd &cmd );

protocol::CastSpellCmd to_cast_spell_cmd( const spell_casting_choice &choice,
        const std::string &spell_id = {} );

} // namespace ccb::domains::game

#endif // CATA_SRC_DOMAINS_GAME_LEGACY_COMMAND_BRIDGE_H
