#include "map_internal.h"

#include "domains/worldgen/north_america_elevation.h"
#include "sim/world/world_runtime.h"
#include "sim/world/world_session_hooks.h"


bool map::inbounds( const tripoint_abs_ms &p ) const
{
    return inbounds( get_bub( p ) );
}


bool map::inbounds( const tripoint_bub_ms &p ) const
{
    return p.x() >= 0 && p.x() < grid_view_.mapsize() * SEEX &&
           p.y() >= 0 && p.y() < grid_view_.mapsize() * SEEY &&
           p.z() >= min_z() && p.z() <= max_z();
    // && ( zlevels || p.z == get_abs_sub().z() );
    // Cannot actually let inbounds check the bounds for maps not supporting Z levels, as
    // tests explicitly expect other Z level coordinates to return t_null when read
    // and write terrain to the Z level of the map rather than fail or do nothing.
}


bool map::inbounds( const tripoint_abs_omt &p ) const
{
    const tripoint_abs_omt map_origin = project_to<coords::omt>( abs_sub );
    return  p.z() >= min_z() && p.z() <= max_z() &&
            ( grid_view_.zlevels() || p.z() == get_abs_sub().z() ) &&
            p.x() >= map_origin.x() &&
            p.y() >= map_origin.y() &&
            p.x() <= map_origin.x() + grid_view_.half_mapsize() &&
            p.y() <= map_origin.y() + grid_view_.half_mapsize();
}


bool map::has_loaded_submap( const tripoint_bub_ms &p ) const
{
    return inbounds( p ) && ( grid_view_.zlevels() || p.z() == abs_sub.z() ) && unsafe_get_submap_at( p );
}


bool map::has_loaded_submap( const tripoint_abs_sm &p ) const
{
    const tripoint_rel_sm local = p - abs_sub.xy();
    return local.x() >= 0 && local.x() < grid_view_.mapsize() &&
           local.y() >= 0 && local.y() < grid_view_.mapsize() && inbounds_z( local.z() ) &&
           ( grid_view_.zlevels() || local.z() == abs_sub.z() ) && get_submap_at_grid( local );
}


//////////
///// coordinate helpers

tripoint_abs_ms map::get_abs( const tripoint_bub_ms &p ) const
{
    return tripoint_abs_ms{ p.x() + abs_ms.x(), p.y() + abs_ms.y(), p.z() };
}


tripoint_bub_ms map::get_bub( const tripoint_abs_ms &p ) const
{
    return tripoint_bub_ms { p.x() - abs_ms.x(), p.y() - abs_ms.y(), p.z()};
}


void map::set_abs_sub( const tripoint_abs_sm &p )
{
    cache_state_.context_lifetime_.reset();
    cache_state_.viewpoint_.reset();
    cache_state_.previous_visibility_observer.reset();
    invalidate_visibility_cache();
    abs_sub = p;
    grid_view_.set_origin( p.x(), p.y(), p.z() );
    abs_ms = point_abs_ms{ project_to<coords::ms>( abs_sub.xy() ) };
}


tripoint_abs_sm map::get_abs_sub() const
{
    return abs_sub;
}


submap *map::getsubmap( const size_t grididx )
{
    if( grididx >= grid_view_.grid_size() ) {
        debugmsg( "Tried to access invalid grid index %d. Grid size: %d", grididx, grid_view_.grid_size() );
        return nullptr;
    }
    return grid_view_.at( grididx );
}


const submap *map::getsubmap( const size_t grididx ) const
{
    if( grididx >= grid_view_.grid_size() ) {
        debugmsg( "Tried to access invalid grid index %d. Grid size: %d", grididx, grid_view_.grid_size() );
        return nullptr;
    }
    return grid_view_.at( grididx );
}


submap *map::unsafe_get_submap_at( const tripoint_bub_ms &p )
{
    cata_assert( inbounds( p ) );
    return grid_view_.submap_at_tile( p.x(), p.y(), p.z() );
}


const submap *map::unsafe_get_submap_at( const tripoint_bub_ms &p ) const
{
    cata_assert( inbounds( p ) );
    return grid_view_.submap_at_tile( p.x(), p.y(), p.z() );
}


void map::setsubmap( const size_t grididx, submap *const smap )
{
    if( grididx >= grid_view_.grid_size() ) {
        debugmsg( "Tried to access invalid grid index %d", grididx );
        return;
    } else if( smap == nullptr ) {
        debugmsg( "Tried to set NULL submap pointer at index %d", grididx );
        return;
    }
    grid_view_.set( grididx, smap );
}


submap *map::get_submap_at( const tripoint_bub_ms &p )
{
    if( !inbounds( p ) ) {
        debugmsg( "Tried to access invalid map position %s", p.to_string() );
        return nullptr;
    }
    return unsafe_get_submap_at( p );
}


const submap *map::get_submap_at( const tripoint_bub_ms &p ) const
{
    if( !inbounds( p ) ) {
        debugmsg( "Tried to access invalid map position %s", p.to_string() );
        return nullptr;
    }
    return unsafe_get_submap_at( p );
}


submap *map::get_submap_at_grid( const tripoint_rel_sm &gridp )
{
    if( !grid_view_.inbounds_grid( gridp.x(), gridp.y(), gridp.z() ) ) {
        debugmsg( "Tried to access invalid map position at grid (%d,%d,%d)", gridp.x(), gridp.y(),
                  gridp.z() );
        return nullptr;
    }
    return grid_view_.submap_at_grid( gridp.x(), gridp.y(), gridp.z() );
}


const submap *map::get_submap_at_grid( const tripoint_rel_sm &gridp ) const
{
    if( !grid_view_.inbounds_grid( gridp.x(), gridp.y(), gridp.z() ) ) {
        debugmsg( "Tried to access invalid map position at grid (%d,%d,%d)", gridp.x(), gridp.y(),
                  gridp.z() );
        return nullptr;
    }
    return grid_view_.submap_at_grid( gridp.x(), gridp.y(), gridp.z() );
}


size_t map::get_nonant( const tripoint_rel_sm &gridp ) const
{
    if( !grid_view_.inbounds_grid( gridp.x(), gridp.y(), gridp.z() ) ) {
        debugmsg( "Tried to access invalid map position at grid (%d,%d,%d)", gridp.x(), gridp.y(),
                  gridp.z() );
        return 0;
    }
    return grid_view_.index( gridp.x(), gridp.y(), gridp.z() );
}


tripoint_range<tripoint_bub_ms> map::points_in_rectangle( const tripoint_bub_ms &from,
        const tripoint_bub_ms &to ) const
{
    const tripoint_bub_ms min( std::max( 0, std::min( from.x(), to.x() ) ), std::max( 0,
            std::min( from.y(),
                      to.y() ) ), std::max( min_z(), std::min( from.z(), to.z() ) ) );
    const tripoint_bub_ms max( std::min( SEEX * grid_view_.mapsize() - 1, std::max( from.x(), to.x() ) ),
                               std::min( SEEX * grid_view_.mapsize() - 1, std::max( from.y(), to.y() ) ), std::min( max_z(),
                                       std::max( from.z(), to.z() ) ) );
    return tripoint_range<tripoint_bub_ms>( min, max );
}


tripoint_range<tripoint_bub_ms> map::points_in_radius(
    const tripoint_bub_ms &center, size_t radius, size_t radiusz ) const
{
    const tripoint_bub_ms min(
        std::max<int>( 0, center.x() - radius ), std::max<int>( 0, center.y() - radius ),
        clamp<int>( center.z() - radiusz, min_z(), max_z() ) );
    const tripoint_bub_ms max(
        std::min<int>( SEEX * grid_view_.mapsize() - 1, center.x() + radius ),
        std::min<int>( SEEX * grid_view_.mapsize() - 1, center.y() + radius ),
        clamp<int>( center.z() + radiusz, min_z(), max_z() ) );
    return tripoint_range<tripoint_bub_ms>( min, max );
}


tripoint_range<tripoint_bub_ms> map::points_on_zlevel( const int z ) const
{
    if( z < min_z() || z > max_z() ) {
        // TODO: need a default constructor that creates an empty range.
        return tripoint_range<tripoint_bub_ms>( tripoint_bub_ms::zero,
                                                tripoint_bub_ms::zero - tripoint_rel_ms::above );
    }
    return tripoint_range<tripoint_bub_ms>(
    { 0, 0, z }, { SEEX * grid_view_.mapsize() - 1, SEEY * grid_view_.mapsize() - 1, z } );
}


tripoint_range<tripoint_bub_ms> map::points_on_zlevel() const
{
    return points_on_zlevel( abs_sub.z() );

}


std::list<tripoint_bub_ms> ccb::domains::maps::find_furnitures_with_flag_in_radius( const map &map_self,  const tripoint_bub_ms &center,
        size_t radius,
        const std::string &flag,
        size_t radiusz )
{
    std::list<tripoint_bub_ms> furn_locs;
    for( const tripoint_bub_ms &furn_loc : map_self.points_in_radius( center, radius, radiusz ) ) {
        if( map_self.has_flag_furn( flag, furn_loc ) ) {
            furn_locs.push_back( furn_loc );
        }
    }
    return furn_locs;
}


std::list<tripoint_bub_ms> ccb::domains::maps::find_furnitures_with_flag_in_radius( const map &map_self,  const tripoint_bub_ms &center,
        size_t radius,
        const ter_furn_flag flag,
        size_t radiusz )
{
    std::list<tripoint_bub_ms> furn_locs;
    for( const tripoint_bub_ms &furn_loc : map_self.points_in_radius( center, radius, radiusz ) ) {
        if( map_self.has_flag_furn( flag, furn_loc ) ) {
            furn_locs.push_back( furn_loc );
        }
    }
    return furn_locs;
}


std::list<Creature *> ccb::domains::maps::get_creatures_in_radius( const map &map_self,
        const tripoint_bub_ms &center, size_t radius,
        size_t radiusz )
{
    creature_tracker *const creatures = map_self.world() != nullptr ? map_self.world()->creatures() : nullptr;
    std::list<Creature *> creature_list;
    if( creatures == nullptr ) {
        return creature_list;
    }
    for( const tripoint_bub_ms &loc : map_self.points_in_radius( center, radius, radiusz ) ) {
        Creature *tmp_critter = creatures->creature_at( loc );
        if( tmp_critter != nullptr ) {
            creature_list.push_back( tmp_critter );
        }

    }
    return creature_list;
}


std::list<Creature *> ccb::domains::maps::get_creatures_in_radius_circ( const map &map_self,
        const tripoint_bub_ms &center,
        size_t radius, size_t radiusz )
{
    creature_tracker *const creatures = map_self.world() != nullptr ? map_self.world()->creatures() : nullptr;
    std::list<Creature *> creature_list;
    if( creatures == nullptr ) {
        return creature_list;
    }
    for( const tripoint_bub_ms &loc : points_in_radius_circ( center, radius, radiusz ) ) {
        Creature *tmp_critter = creatures->creature_at( loc );
        if( tmp_critter != nullptr ) {
            creature_list.push_back( tmp_critter );
        }

    }
    return creature_list;
}


level_cache &map::access_cache( int zlev )
{
    if( zlev >= min_z() && zlev <= max_z() ) {
        std::unique_ptr<level_cache, ccb::domains::maps::MapCacheState::level_cache_free> &cache =
            cache_state_.caches[layer_for_z( zlev )];
        if( !cache ) {
            cache = ccb::domains::maps::MapCacheState::alloc_cache();
        }
        return *cache;
    }

    debugmsg( "access_cache called with invalid z-level: %d", zlev );
    return cache_state_.oob_cache();
}


const level_cache &map::access_cache( int zlev ) const
{
    if( zlev >= min_z() && zlev <= max_z() ) {
        std::unique_ptr<level_cache, ccb::domains::maps::MapCacheState::level_cache_free> &cache =
            cache_state_.caches[layer_for_z( zlev )];
        if( !cache ) {
            cache = ccb::domains::maps::MapCacheState::alloc_cache();
        }
        return *cache;
    }

    debugmsg( "access_cache called with invalid z-level: %d", zlev );
    return cache_state_.oob_cache();
}


void ccb::domains::maps::clip_to_bounds( const map &map_self,  tripoint_bub_ms &p )
{
    ccb::domains::maps::clip_to_bounds( map_self,  p.x(), p.y(), p.z() );
}


void ccb::domains::maps::clip_to_bounds( const map &map_self,  int &x, int &y )
{
    if( x < 0 ) {
        x = 0;
    } else if( x >= SEEX * map_self.getmapsize() ) {
        x = SEEX * map_self.getmapsize() - 1;
    }

    if( y < 0 ) {
        y = 0;
    } else if( y >= SEEY * map_self.getmapsize() ) {
        y = SEEY * map_self.getmapsize() - 1;
    }
}


void ccb::domains::maps::clip_to_bounds( const map &map_self,  int &x, int &y, int &z )
{
    ccb::domains::maps::clip_to_bounds( map_self,  x, y );
    if( z < map_self.min_z() ) {
        z = map_self.min_z();
    } else if( z > map_self.max_z() ) {
        z = map_self.max_z();
    }
}


int ccb::domains::maps::calc_max_populated_zlev( map &map_self )
{
    // cache is filled and valid, skip recalculation
    if( map_self.cache_state().max_populated_zlev && map_self.cache_state().max_populated_zlev->first == map_self.get_abs_sub() ) {
        return map_self.cache_state().max_populated_zlev->second;
    }

    // Ground is always populated when it belongs to the resident window.
    int max_z = std::clamp( 0, map_self.min_z(), map_self.max_z() );

    for( int sz = max_z + 1; sz <= map_self.max_z(); sz++ ) {
        bool level_done = false;
        for( int sx = 0; sx < map_self.getmapsize(); sx++ ) {
            for( int sy = 0; sy < map_self.getmapsize(); sy++ ) {
                const submap *sm = map_self.get_submap_at_grid( tripoint_rel_sm{ sx, sy, sz } );
                if( sm == nullptr ) {
                    debugmsg( "Tried to calc max populated zlev at (%d,%d,%d) but the submap is not loaded", sx, sy,
                              sz );
                    continue;
                }
                if( !sm->is_uniform() ) {
                    max_z = sz;
                    level_done = true;
                    break;
                }
            }
            if( level_done ) {
                break;
            }
        }
    }

    map_self.cache_state().max_populated_zlev = std::make_pair( map_self.get_abs_sub(), max_z );
    return max_z;
}


void ccb::domains::maps::invalidate_max_populated_zlev( map &map_self,  int zlev )
{
    if( map_self.cache_state().max_populated_zlev && map_self.cache_state().max_populated_zlev->second < zlev ) {
        map_self.cache_state().max_populated_zlev->second = zlev;
    }
}

namespace
{
bool mp_session_active( const ccb::sim::WorldRuntime *const world )
{
    return world != nullptr && world->mp_hooks() != nullptr &&
           world->mp_hooks()->is_session_active( *world );
}
} // namespace

int ccb::domains::maps::altitude_window::resolve_next_origin(
    const ccb::sim::WorldRuntime *const world, const tripoint_abs_sm &w,
    const std::optional<int> z_origin_override )
{
    if( z_origin_override.has_value() ) {
        return *z_origin_override;
    }
    return north_america::elevation_active( world ) &&
           ( w.z() < -OVERMAP_DEPTH || w.z() > OVERMAP_HEIGHT ) ? w.z() : 0;
}

int ccb::domains::maps::altitude_window::compute_scrolled_origin(
    const tripoint_abs_sm &previous, const int dest_z, const int current_origin )
{
    return dest_z > max_z_for_origin( current_origin ) ?
           std::min( dest_z - OVERMAP_HEIGHT + window_prefetch_levels, previous.z() + OVERMAP_DEPTH ) :
           std::max( dest_z + OVERMAP_DEPTH - window_prefetch_levels, previous.z() - OVERMAP_HEIGHT );
}

int map::z_range() const
{
    const ccb::sim::WorldRuntime *const rt = world();
    return grid_view_.zlevels() && north_america::elevation_active( rt ) &&
           !mp_session_active( rt ) ? OVERMAP_LAYERS - 1 : fov_3d_z_range;
}

bool map::ensure_z_in_window( const tripoint_bub_ms &destination )
{
    if( inbounds_z( destination.z() ) ) {
        return true;
    }
    const ccb::sim::WorldRuntime *const rt = world();
    if( !grid_view_.zlevels() || !north_america::elevation_active( rt ) ||
        mp_session_active( rt ) ||
        !north_america::within_altitude_limits( north_america::altitude_at( *this, destination ) ) ) {
        return false;
    }
    const tripoint_abs_sm previous = abs_sub;
    if( std::abs( previous.z() - destination.z() ) > z_range() ) {
        return false;
    }
    const int origin = ccb::domains::maps::altitude_window::compute_scrolled_origin(
                           previous, destination.z(), cache_state_.vertical_origin );
    const auto previous_viewpoint = cache_state_.viewpoint_;
    save();
    load( previous, true, false, nullptr, origin );
    if( previous_viewpoint && inbounds( previous_viewpoint->position ) ) {
        cache_state_.viewpoint_ = previous_viewpoint;
    }
    return true;
}

bool map::ensure_z_in_window( const tripoint_abs_ms &destination )
{
    return ensure_z_in_window( get_bub( destination ) );
}

void map::ensure_z_in_window( const int z )
{
    const int cx = ( grid_view_.mapsize() * SEEX ) / 2;
    const int cy = ( grid_view_.mapsize() * SEEY ) / 2;
    ensure_z_in_window( tripoint_bub_ms( cx, cy, z ) );
}
