#include "map_internal.h"
#include "domains/character/char_inventory_ops.h"
#include "domains/character/char_movement_ops.h"
#include "domains/character/player_session_state.h"
#include "sim/world/world_runtime.h"
#include "domains/vehicles/vehicle.h"
#include "domains/vehicles/vehicle_sleep.h"

void map::set_transparency_cache_dirty( const int zlev )
{
    if( inbounds_z( zlev ) ) {
        if( level_cache *const cache = get_cache_lazy( zlev ) ) {
            cache->transparency_cache_dirty.set();
        }
        ++cache_state_.lightmap_revision_;
        ccb::domains::maps::set_lightmap_cache_dirty_below( *this, zlev );
    }
}

void map::set_transparency_cache_dirty( const tripoint_bub_ms &p, bool field )
{
    if( inbounds( p ) ) {
        const tripoint_bub_sm smp = coords::project_to<coords::sm>( p );
        if( level_cache *const cache = get_cache_lazy( smp.z() ) ) {
            cache->transparency_cache_dirty.set( smp.x() * MAPSIZE + smp.y() );
        }
        ++cache_state_.lightmap_revision_;
        ccb::domains::maps::set_lightmap_cache_dirty_below( *this, smp.z() );
        if( !field && world() != nullptr && world()->creatures() != nullptr ) {
            world()->creatures()->invalidate_reachability_cache();
        }
    }
}

void map::set_seen_cache_dirty( const tripoint_bub_ms &change_location )
{
    if( inbounds( change_location ) ) {
        level_cache *const cache = get_cache_lazy( change_location.z() );
        if( cache == nullptr || cache->seen_cache_dirty ) {
            return;
        }
        if( cache->seen_cache[change_location.x()][change_location.y()] != 0.0 ||
            cache->camera_cache[change_location.x()][change_location.y()] != 0.0 ) {
            cache->seen_cache_dirty = true;
        }
    }
}

void map::set_seen_cache_dirty( const int zlevel )
{
    if( inbounds_z( zlevel ) ) {
        if( level_cache *const cache = get_cache_lazy( zlevel ) ) {
            cache->seen_cache_dirty = true;
        }
    }
}

void map::set_draw_points_cache_dirty()
{
    // Saturation keeps all observers dirty instead of wrapping to a version
    // they may have already acknowledged.
    if( cache_state_.draw_cache_revision_ != std::numeric_limits<uint64_t>::max() ) {
        ++cache_state_.draw_cache_revision_;
    }
}

void map::set_outside_cache_dirty( const int zlev )
{
    if( inbounds_z( zlev ) ) {
        if( level_cache *const cache = get_cache_lazy( zlev ) ) {
            cache->outside_cache_dirty = true;
        }
        ccb::domains::maps::set_lightmap_cache_dirty_below( *this, zlev );
    }
}

void map::set_floor_cache_dirty( const int zlev )
{
    if( inbounds_z( zlev ) ) {
        if( level_cache *const ch = get_cache_lazy( zlev ) ) {
            ch->floor_cache_dirty = true;
        }
        ccb::domains::maps::set_lightmap_cache_dirty_below( *this, zlev );
        ccb::domains::vehicles::sleep::wake_vehicles_on_floor_dirty( *this, zlev );
    }
}

void ccb::domains::maps::set_lightmap_cache_dirty( map &map_self, const int zlev )
{
    if( map_self.inbounds_z( zlev ) ) {
        if( level_cache *const cache = map_self.get_cache_lazy( zlev ) ) {
            cache->lightmap_dirty = true;
            ++map_self.cache_state().lightmap_revision_;
        }
    }
}

void ccb::domains::maps::set_lightmap_cache_dirty_below( map &map_self, const int zlev )
{
    for( int z = zlev; z >= map_self.min_z(); z-- ) {
        if( map_self.inbounds_z( z ) ) {
            if( level_cache *const cache = map_self.get_cache_lazy( z ) ) {
                cache->lightmap_dirty = true;
                ++map_self.cache_state().lightmap_revision_;
                if( !cache->floor_cache_dirty && cache->no_floor_gaps ) {
                    break;
                }
            }
        }
    }
}

bool ccb::domains::maps::memory_cache_dec_is_dirty( const map &map_self,
        const tripoint_bub_ms &p )
{
    if( !map_self.inbounds( p ) ) {
        debugmsg( "memory_cache_dec_is_dirty called on out of bounds position" );
        return true;
    }
    const level_cache *const cache = map_self.get_cache_lazy( p.z() );
    return cache == nullptr || !cache->map_memory_cache_dec[p.x() + p.y() * MAPSIZE_Y];
}

void ccb::domains::maps::memory_cache_dec_set_dirty( const map &map_self,
        const tripoint_bub_ms &p,
        bool value )
{
    if( !map_self.inbounds( p ) ) {
        debugmsg( "memory_cache_dec_set_dirty called on out of bounds position" );
        return;
    }
    level_cache *const cache = value ? map_self.get_cache_lazy( p.z() ) : &map_self.get_cache( p.z() );
    if( cache != nullptr ) {
        const size_t idx = static_cast<size_t>( p.x() + p.y() * MAPSIZE_Y );
        cache->map_memory_cache_dec[idx] = !value;
        if( value ) {
            cache->map_memory_cache_itm[idx] = false;
        }
    }
    if( value ) {
        map_self.cache_state().bump_memory_dirty_revision();
    }
}

bool ccb::domains::maps::memory_cache_ter_is_dirty( const map &map_self,
        const tripoint_bub_ms &p )
{
    if( !map_self.inbounds( p ) ) {
        debugmsg( "memory_cache_ter_is_dirty called on out of bounds position" );
        return true;
    }
    const level_cache *const cache = map_self.get_cache_lazy( p.z() );
    return cache == nullptr || !cache->map_memory_cache_ter[p.x() + p.y() * MAPSIZE_Y];
}

void ccb::domains::maps::memory_cache_ter_set_dirty( const map &map_self,
        const tripoint_bub_ms &p,
        bool value )
{
    if( !map_self.inbounds( p ) ) {
        debugmsg( "memory_cache_ter_set_dirty called on out of bounds position" );
        return;
    }
    level_cache *const cache = value ? map_self.get_cache_lazy( p.z() ) : &map_self.get_cache( p.z() );
    if( cache != nullptr ) {
        const size_t idx = static_cast<size_t>( p.x() + p.y() * MAPSIZE_Y );
        cache->map_memory_cache_ter[idx] = !value;
        if( value ) {
            cache->map_memory_cache_itm[idx] = false;
        }
    }
    if( value ) {
        map_self.cache_state().bump_memory_dirty_revision();
    }
}

bool ccb::domains::maps::memory_cache_itm_is_dirty( const map &map_self,
        const tripoint_bub_ms &p )
{
    if( !map_self.inbounds( p ) ) {
        debugmsg( "memory_cache_itm_is_dirty called on out of bounds position" );
        return true;
    }
    const level_cache *const cache = map_self.get_cache_lazy( p.z() );
    return cache == nullptr || !cache->map_memory_cache_itm[p.x() + p.y() * MAPSIZE_Y];
}

void ccb::domains::maps::memory_cache_itm_set_dirty( const map &map_self,
        const tripoint_bub_ms &p,
        bool value )
{
    if( !map_self.inbounds( p ) ) {
        debugmsg( "memory_cache_itm_set_dirty called on out of bounds position" );
        return;
    }
    level_cache *const cache = value ? map_self.get_cache_lazy( p.z() ) : &map_self.get_cache( p.z() );
    if( cache != nullptr ) {
        cache->map_memory_cache_itm[p.x() + p.y() * MAPSIZE_Y] = !value;
    }
    if( value ) {
        map_self.cache_state().bump_memory_dirty_revision();
    }
}

void ccb::domains::maps::memory_clear_vehicle_points( const map &map_self, const vehicle &veh )
{
    Character *const player_character = map_self.world() != nullptr ? map_self.world()->primary_avatar()
                                        : nullptr;
    if( player_character == nullptr ) {
        return;
    }
    for( const tripoint_abs_ms &p : veh.get_points() ) {
        if( !map_self.inbounds( p ) ) {
            continue;
        }
        ccb::domains::maps::memory_cache_dec_set_dirty( map_self, map_self.get_bub( p ), true );
        ccb::domains::character::memorize_clear_decoration( *player_character, p, "vp_" );
    }
}

void ccb::domains::maps::invalidate_map_memory_cache( map &map_self )
{
    for( auto &cache : map_self.cache_state().caches ) {
        if( cache ) {
            cache->map_memory_cache_ter.reset();
            cache->map_memory_cache_dec.reset();
            cache->map_memory_cache_itm.reset();
        }
    }
    map_self.cache_state().bump_memory_dirty_revision();
}

void map::invalidate_map_cache( const int zlev )
{
    if( inbounds_z( zlev ) ) {
        level_cache &ch = get_cache( zlev );
        ch.floor_cache_dirty = true;
        ch.seen_cache_dirty = true;
        ch.outside_cache_dirty = true;
        ch.lightmap_dirty = true;
        ch.seen_cache_empty = false;
        ch.camera_cache_empty = false;
        ch.floor_blocked_seen_empty = false;
        ch.visibility_cache_all_blank = false;
        ++cache_state_.lightmap_revision_;
        cache_state_.bump_memory_dirty_revision();
        set_transparency_cache_dirty( zlev );
    }
}
