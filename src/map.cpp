#include "domains/map/map_internal.h"
#include "domains/map/map_vision_ops.h"
#include "sim/world/world_runtime.h"

// a check to see if the lower floor needs to be rendered in tiles
bool ccb::domains::maps::dont_draw_lower_floor( const map &map_self,  const tripoint_bub_ms &p )
{
    if( !map_self.supports_zlevels() || p.z() <= -OVERMAP_DEPTH ) {
        return true;
    } else if( !map_self.inbounds( p ) ) {
        return false;
    } else {
        return map_self.get_cache( p.z() ).floor_cache[p.x()][p.y()];
    }
}

// STEP3-LEGACY-WRAPPER (LF-ONLY)
tripoint_bub_ms drawsq_params::center() const
{
    if( view_center.raw() == tripoint::min ) {
        avatar &player_character = g->runtime().u();
        return player_character.pos_bub() + player_character.mind().view_offset;
    } else {
        return view_center;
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
