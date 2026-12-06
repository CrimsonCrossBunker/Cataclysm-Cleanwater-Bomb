#include "domains/worldgen/city.h"
#include "domains/systems/coordinates.h"
#include "domains/missions/mission.h" // IWYU pragma: associated
#include "domains/systems/overmapbuffer.h"
#include "sim/world/world_runtime.h"

// Input position is in global overmap terrain coordinates!
bool mission_place::near_town( const tripoint_abs_omt &pos_omt,
                               const ccb::sim::WorldRuntime *const world )
{
    if( world == nullptr || world->overmaps() == nullptr ) {
        return false;
    }
    const tripoint_abs_sm pos_sm = project_to<coords::sm>( pos_omt );
    const city_reference cref = world->overmaps()->closest_city( pos_sm );
    if( !cref ) {
        return false; // no nearby city at all.
    }
    // distance was calculated in submap coordinates
    return cref.distance / 2 - cref.city->size <= 40;
}
