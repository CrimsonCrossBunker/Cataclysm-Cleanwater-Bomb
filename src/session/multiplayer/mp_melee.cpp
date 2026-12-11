#include "session/multiplayer/mp_melee.h"

#include "domains/combat/combat_system.h"
#include "session/multiplayer/mp_command_bridge.h"

namespace cata_mp
{
void execute_melee_intent( Character &actor, map &here, const melee_intent &intent )
{
    ccb::domains::combat::default_combat_system().execute_melee(
        actor, here, ccb::session::mp::to_melee_cmd( intent ) );
}

} // namespace cata_mp
