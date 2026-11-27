#pragma once
#ifndef CATA_SRC_DOMAINS_COMBAT_COMBAT_SYSTEM_H
#define CATA_SRC_DOMAINS_COMBAT_COMBAT_SYSTEM_H

#include "mp_firearm.h"
#include "mp_melee.h"
#include "mp_throw.h"
#include "protocol/command.h"

class Character;
class map;

namespace cata_mp
{
struct peek_authorization;
} // namespace cata_mp

namespace ccb::sim
{
class WorldMutationLog;
} // namespace ccb::sim

namespace ccb::domains::combat
{

class CombatSystem
{
    public:
        protocol::CommandResult execute( const protocol::WorldCommand &cmd,
                                         Character &actor,
                                         map &here,
                                         const cata_mp::peek_authorization *peek = nullptr,
                                         ccb::sim::WorldMutationLog *log = nullptr ) const;

        protocol::CommandResult execute_melee( Character &actor,
                                               map &here,
                                               const cata_mp::melee_intent &intent,
                                               ccb::sim::WorldMutationLog *log = nullptr ) const;

        protocol::CommandResult execute_throw( Character &actor,
                                               map &here,
                                               const cata_mp::throw_intent &intent,
                                               const cata_mp::peek_authorization *peek = nullptr,
                                               ccb::sim::WorldMutationLog *log = nullptr ) const;

        cata_mp::firearm_outcome execute_firearm( Character &actor,
                map &here,
                cata_mp::firearm_state &state,
                const cata_mp::firearm_intent &intent,
                ccb::sim::WorldMutationLog *log = nullptr ) const;
};

CombatSystem &default_combat_system();

} // namespace ccb::domains::combat

#endif // CATA_SRC_DOMAINS_COMBAT_COMBAT_SYSTEM_H
