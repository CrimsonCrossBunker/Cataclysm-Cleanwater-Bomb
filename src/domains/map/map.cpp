#include "domains/map/map_internal.h"
#include "domains/map/map_vision_ops.h"
#include "sim/map/map_world_access.h"
#include "sim/world/world_runtime.h"

ccb::sim::WorldRuntime *ccb::sim::map_world( const map &m ) noexcept
{
    return m.world();
}

// a check to see if the lower floor needs to be rendered in tiles
bool ccb::domains::maps::dont_draw_lower_floor( const map &map_self,  const tripoint_bub_ms &p )
{
    if( !map_self.supports_zlevels() || p.z() <= map_self.min_z() ) {
        return true;
    } else if( !map_self.inbounds( p ) ) {
        return false;
    } else {
        return map_self.get_cache( p.z() ).floor_cache[p.x()][p.y()];
    }
}



const ter_str_id &drawsq_params::terrain_override() const
{
    return ter_override;
}


const furn_str_id &drawsq_params::furniture_override() const
{
    return furn_override;
}
