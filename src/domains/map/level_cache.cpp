#include "domains/map/level_cache.h"
#include "domains/systems/coordinates.h"
#include "domains/map/map_scale_constants.h"

#include <cstring>

namespace
{
uint64_t cache_generation_last = 0;
} // namespace

level_cache::level_cache()
{
    clear();
}

uint64_t next_cache_generation()
{
    return ++cache_generation_last;
}

void level_cache::clear()
{
    // Blast zeroes over the entire region. Some compilers, looking at you msvc, aren't smart enough
    // to turn this into a single fused memset. Sometimes it doesn't even optimize fill_n into memset
    // but emits scalar loops. This murders map test performance.
#pragma GCC diagnostic push
    // It's safe to disable this because we static_assert that level_cache_default_zero_members is
    // trivially copyable, and we know all zeros bit pattern is a legal representation for the type.
#pragma GCC diagnostic ignored "-Wclass-memaccess"
    std::memset( static_cast<level_cache_default_zero_members *>( this ), 0,
                 sizeof( level_cache_default_zero_members ) );
#pragma GCC diagnostic pop

    transparency_cache_dirty.set();
    vision_transparency_override_origin.reset();
    vision_transparency_low_profile = false;
    outside_cache_dirty = true;
    floor_cache_dirty = false;
    vehicle_overlay_dirty = true;
    vehicle_roof_cache.fill( false );
    seen_cache_dirty = false;
    lightmap_dirty = true;
    has_colored_lights = false;
    no_floor_gaps = false;
    seen_cache_empty = false;
    camera_cache_empty = false;
    floor_blocked_seen_empty = false;
    visibility_cache_all_blank = false;

    natural_light_level_cache = 0.0f;

    vehicle_list.clear();
    active_vehicle_list.clear();
    weather_gen_vehicles.clear();
    zone_vehicles.clear();

    clear_vehicle_cache();
}

bool level_cache::get_veh_in_active_range() const
{
    return !veh_cached_parts.empty();
}

bool level_cache::get_veh_exists_at( const tripoint_bub_ms &pt ) const
{
    return veh_exists_at[ pt.x() * MAPSIZE_X + pt.y()];
}

std::pair<vehicle *, int> level_cache::get_veh_cached_parts( const tripoint_bub_ms &pt ) const
{
    auto it = veh_cached_parts.find( pt );
    if( it != veh_cached_parts.end() ) {
        return it->second;
    }
    vehicle *veh = nullptr;
    return std::make_pair( veh, -1 );
}

void level_cache::set_veh_exists_at( const tripoint_bub_ms &pt, bool exists_at )
{
    veh_cache_cleared = false;
    veh_exists_at[ pt.x() * MAPSIZE_X + pt.y()] = exists_at;
}

void level_cache::set_veh_cached_parts( const tripoint_bub_ms &pt, vehicle &veh, int part_num )
{
    veh_cache_cleared = false;
    veh_cached_parts[ pt ] = std::make_pair( &veh, part_num );
}

void level_cache::clear_vehicle_cache()
{
    if( veh_cache_cleared ) {
        return;
    }
    veh_exists_at.reset();
    veh_cached_parts.clear();
    veh_cache_cleared = true;
}

void level_cache::clear_veh_from_veh_cached_parts( const tripoint_bub_ms &pt, vehicle *veh )
{
    auto it = veh_cached_parts.find( pt );
    if( it != veh_cached_parts.end() && it->second.first == veh ) {
        veh_cached_parts.erase( it );
    }
}

bool level_cache::forget_vehicle( vehicle &veh )
{
    bool changed = vehicle_list.erase( &veh ) != 0;
    active_vehicle_list.erase( &veh );
    weather_gen_vehicles.erase( &veh );
    zone_vehicles.erase( &veh );
    for( auto it = veh_cached_parts.begin(); it != veh_cached_parts.end(); ) {
        if( it->second.first != &veh ) {
            ++it;
            continue;
        }
        const tripoint_bub_ms &p = it->first;
        if( p.x() >= 0 && p.x() < MAPSIZE_X && p.y() >= 0 && p.y() < MAPSIZE_Y ) {
            set_veh_exists_at( p, false );
        }
        it = veh_cached_parts.erase( it );
        changed = true;
    }
    return changed;
}
