#include "domains/map/map_internal.h"

// a check to see if the lower floor needs to be rendered in tiles
bool map::dont_draw_lower_floor( const tripoint_bub_ms &p ) const
{
    if( !zlevels || p.z() <= -OVERMAP_DEPTH ) {
        return true;
    } else if( !inbounds( p ) ) {
        return false;
    } else {
        return get_cache( p.z() ).floor_cache[p.x()][p.y()];
    }
}

tripoint_bub_ms drawsq_params::center() const
{
    if( view_center.raw() == tripoint::min ) {
        avatar &player_character = get_avatar();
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
