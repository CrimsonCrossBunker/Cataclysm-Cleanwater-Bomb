#pragma once
#ifndef CATA_SRC_SESSION_MULTIPLAYER_MP_COMMAND_BRIDGE_H
#define CATA_SRC_SESSION_MULTIPLAYER_MP_COMMAND_BRIDGE_H

#include "protocol/command.h"

namespace cata_mp
{
struct firearm_intent;
struct melee_intent;
struct throw_intent;
} // namespace cata_mp

namespace ccb::session::mp
{

protocol::ThrowCmd to_throw_cmd( const cata_mp::throw_intent &intent );
cata_mp::throw_intent from_throw_cmd( const protocol::ThrowCmd &cmd );

protocol::MeleeAttackCmd to_melee_cmd( const cata_mp::melee_intent &intent );
cata_mp::melee_intent from_melee_cmd( const protocol::MeleeAttackCmd &cmd );

protocol::FirearmActionCmd to_firearm_cmd( const cata_mp::firearm_intent &intent );
cata_mp::firearm_intent from_firearm_cmd( const protocol::FirearmActionCmd &cmd );

} // namespace ccb::session::mp

#endif // CATA_SRC_SESSION_MULTIPLAYER_MP_COMMAND_BRIDGE_H
