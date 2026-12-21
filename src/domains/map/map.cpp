#include "domains/map/map_internal.h"
#include "domains/map/map_movement_query.h"
#include "domains/map/map_pathfinding_ops.h"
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

map_movement_query::map_movement_query( const map &world, const tripoint_bub_ms &position ) :
    world_( world ), position_( position ), in_bounds_( world.inbounds( position ) ),
    tile_( in_bounds_ ? ccb::domains::maps::maptile_at_internal( world, position ) : world.maptile_at( position ) ),
    vehicle_( std::nullopt ) {}

const field &map_movement_query::fields() const
{
    return available() ? tile_.get_field() : world_.field_at( position_ );
}

bool map_movement_query::has_flag( ter_furn_flag flag ) const
{
    return available() ? terrain().has_flag( flag ) || furniture().has_flag( flag ) :
           world_.has_flag( flag, position_ );
}

bool map_movement_query::has_terrain_flag( ter_furn_flag flag ) const
{
    return available() ? terrain().has_flag( flag ) : world_.has_flag_ter( flag, position_ );
}

bool map_movement_query::passable_skip_fields() const
{
    if( !available() ) {
        return ccb::domains::maps::passable_skip_fields( world_, position_ );
    }
    static const field no_fields;
    const optional_vpart_position &vp = vehicle_position();
    return ccb::domains::maps::move_cost_internal( world_, furniture(), terrain(), no_fields,
                                      vp ? &vp->vehicle() : nullptr,
                                      vp ? static_cast<int>( vp->part_index() ) : -1 ) != 0;
}

bool map_movement_query::has_vehicle_floor() const
{
    const optional_vpart_position &vp = vehicle_position();
    return vp.part_with_feature( "BOARDABLE", false ) ||
           vp.part_with_feature( "OBSTACLE", false );
}

bool map_movement_query::available() const
{
    return in_bounds_ && tile_.wrapped_submap();
}

const ter_t &map_movement_query::terrain() const
{
    if( !terrain_ ) {
        terrain_ = &tile_.get_ter_t();
    }
    return *terrain_;
}

const furn_t &map_movement_query::furniture() const
{
    if( !furniture_ ) {
        furniture_ = &tile_.get_furn_t();
    }
    return *furniture_;
}

const optional_vpart_position &map_movement_query::vehicle_position() const
{
    if( !vehicle_loaded_ ) {
        vehicle_ = world_.veh_at( position_ );
        vehicle_loaded_ = true;
    }
    return vehicle_;
}
