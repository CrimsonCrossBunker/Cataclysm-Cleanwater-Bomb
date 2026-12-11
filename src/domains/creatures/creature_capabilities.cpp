#include "domains/creatures/creature_capabilities.h"

#include "domains/creatures/monster.h"
#include "domains/creatures/mtype.h"

namespace ccb::domains::creatures
{

ccb::sim::ActorCapabilities actor_capabilities_for( const Character & /*who*/ )
{
    return ccb::sim::ActorCapabilities::for_humanoid_character();
}

ccb::sim::ActorCapabilities actor_capabilities_for( const monster &mon )
{
    return ccb::sim::ActorCapabilities::for_monster(
               mon.has_flag( mon_flag_CAN_OPEN_DOORS ),
               mon.has_flag( mon_flag_CLIMBS ),
               mon.has_flag( mon_flag_SWIMS ) || mon.has_flag( mon_flag_AQUATIC ),
               mon.has_flag( mon_flag_BASHES ),
               mon.has_flag( mon_flag_FLIES ) );
}

} // namespace ccb::domains::creatures
