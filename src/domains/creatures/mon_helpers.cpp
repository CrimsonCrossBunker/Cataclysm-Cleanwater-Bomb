#include "mon_internal.h"
#include "sim/world/world_runtime.h"
#include "rng.h"

namespace ccb::internal::mon_split
{

bool within_target_range( const monster *const z, const Creature *const target, int range )
{
    const Creature *const owner = z != nullptr ? static_cast<const Creature *>( z ) : target;
    const map &here = ( owner != nullptr && owner->world() != nullptr &&
                        owner->world()->active_map_context() != nullptr )
                      ? owner->world()->current_map()
                      : g->runtime().current_map();

    return target != nullptr &&
           rl_dist( z->pos_abs(), target->pos_abs() ) <= range &&
           z->sees( here, *target );
}

bodypart_id body_part_hit_by_plant( const ccb::sim::WorldRuntime *world )
{
    bodypart_id hit;
    if( ccb::sim::random::chance( world,  2 ) ) {
        hit = bodypart_id( "leg_l" );
    } else {
        hit = bodypart_id( "leg_r" );
    }
    if( ccb::sim::random::chance( world,  4 ) ) {
        hit = bodypart_id( "torso" );
    } else if( ccb::sim::random::chance( world,  2 ) ) {
        if( ccb::sim::random::chance( world,  2 ) ) {
            hit = bodypart_id( "foot_l" );
        } else {
            hit = bodypart_id( "foot_r" );
        }
    }
    return hit;
}

} // namespace ccb::internal::mon_split
