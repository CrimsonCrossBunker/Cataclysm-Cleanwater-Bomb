#include "city.h"
#include "coordinates.h"
#include "game.h"
#include "mission.h" // IWYU pragma: associated
#include "overmapbuffer.h"
#include "sim/world/world_runtime.h"

// Input position is in global overmap terrain coordinates!
bool mission_place::near_town( const tripoint_abs_omt &pos_omt )
{
    const tripoint_abs_sm pos_sm = project_to<coords::sm>( pos_omt );
    // WAVE2-CROSS-SHARD
    const city_reference cref = g->runtime().overmaps()->closest_city( pos_sm );
    if( !cref ) {
        return false; // no nearby city at all.
    }
    // distance was calculated in submap coordinates
    return cref.distance / 2 - cref.city->size <= 40;
}
