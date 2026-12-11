#include "domains/creatures/creature_internal.h"

#include <algorithm>

#include "domains/character/character.h"
#include "domains/creatures/creature.h"
#include "domains/map/map_iterator.h"
#include "sim/map/map_world_access.h"
#include "domains/creatures/monster.h"
#include "domains/creatures/mtype.h"
#include "domains/systems/rng.h"
#include "sim/world/world_runtime.h"
#include "domains/systems/type_id.h"
#include "domains/character/char_health_ops.h"

static const efftype_id effect_ridden( "ridden" );

namespace ccb::internal::creature_split
{

bool majority_rule( const bool a_vote, const bool b_vote, const bool c_vote )
{
    // Helper function suggested on discord by jbtw
    return ( a_vote + b_vote + c_vote ) > 1;
}

// Helper function to check if potential area of effect of a weapon overlaps vehicle
// Maybe TODO: If this is too slow, precalculate a bounding box and clip the tested area to it
bool overlaps_vehicle( const std::set<tripoint_abs_ms> &veh_area, const tripoint_abs_ms &pos,
                       const int area )
{
    for( const tripoint_abs_ms &tmp : tripoint_range<tripoint_abs_ms>( pos - tripoint( area, area, 0 ),
            pos + tripoint( area - 1, area - 1, 0 ) ) ) {
        if( veh_area.count( tmp ) > 0 ) {
            return true;
        }
    }

    return false;
}

Character *mounted_rider_hit_redirect( Creature &target )
{
    if( !target.has_effect( effect_ridden ) ) {
        return nullptr;
    }
    monster *mons = target.as_monster();
    if( mons && mons->mounted_player && !mons->has_flag( mon_flag_MECH_DEFENSIVE ) &&
        ccb::sim::random::chance( target.world(),  std::max( 2,
                                  mons->get_size() - mons->mounted_player->get_size() ) ) ) {
        return mons->mounted_player;
    }
    return nullptr;
}

void notify_pyromania_fire_seen( const map &here, const Creature &target )
{
    const ccb::sim::WorldRuntime *const rt = ccb::sim::map_world( here ) != nullptr ? ccb::sim::map_world( here ) : target.world();
    if( rt == nullptr || rt->primary_character() == nullptr ) {
        return;
    }
    Character &player_character = rt->player();
    if( ccb::domains::character::has_unfulfilled_pyromania( player_character ) ) {
        ccb::domains::character::fulfill_pyromania_sees( player_character,  here, target );
    }
}

} // namespace ccb::internal::creature_split
