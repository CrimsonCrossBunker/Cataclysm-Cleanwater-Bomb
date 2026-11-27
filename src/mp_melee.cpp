#include "mp_melee.h"

#include "domains/combat/combat_system.h"

namespace cata_mp
{
void execute_melee_intent( Character &actor, map &here, const melee_intent &intent )
{
    ccb::domains::combat::default_combat_system().execute_melee( actor, here, intent );
}

} // namespace cata_mp
