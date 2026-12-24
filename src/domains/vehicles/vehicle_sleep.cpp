#include "domains/vehicles/vehicle_sleep.h"

#include <algorithm>
#include <array>
#include <cstdint>
#include <unordered_set>
#include <vector>

#include "domains/map/level_cache.h"
#include "domains/map/map.h"
#include "domains/map/map_simulation_regions.h"
#include "domains/map/power_network.h"
#include "domains/systems/calendar.h"
#include "domains/vehicles/vehicle.h"
#include "domains/vehicles/vehicle_hvac_climate.h"
#include "domains/vehicles/veh_type.h"
#include "domains/vehicles/vehicle_part.h"
#include "domains/vehicles/vehicle_power_grid_solver.h"
#include "sim/world/world_runtime.h"
#include "sim/world/world_session_hooks.h"

namespace
{

bool has_enabled_part_with_avail_check( const vehicle &veh, const std::vector<int> &indices,
                                        const bool require_available )
{
    for( const int idx : indices ) {
        if( idx < 0 || static_cast<std::size_t>( idx ) >= veh.parts.size() ) {
            continue;
        }
        const vehicle_part &vp = veh.parts[idx];
        if( !vp.removed && ( !require_available || !vp.is_unavailable() ) && vp.enabled ) {
            return true;
        }
    }
    return false;
}

bool has_leaking_indexed_parts( const vehicle &veh, const std::vector<int> &indices )
{
    for( const int idx : indices ) {
        if( idx < 0 || static_cast<std::size_t>( idx ) >= veh.parts.size() ) {
            continue;
        }
        const vehicle_part &vp = veh.parts[idx];
        if( !vp.removed && vp.is_leaking() && vp.ammo_remaining() > 0 ) {
            return true;
        }
    }
    return false;
}

bool has_enabled_or_leaking_indexed_parts( const vehicle &veh )
{
    if( has_enabled_part_with_avail_check( veh, veh.reactors, true ) ||
        has_enabled_part_with_avail_check( veh, veh.emitters, true ) ||
        has_enabled_part_with_avail_check( veh, veh.accessories, false ) ||
        has_enabled_part_with_avail_check( veh, veh.planters, false ) ||
        has_enabled_part_with_avail_check( veh, veh.misc_active_parts, false ) ) {
        return true;
    }
    for( const int idx : veh.turret_locations ) {
        if( idx >= 0 && static_cast<std::size_t>( idx ) < veh.parts.size() &&
            !veh.parts[idx].removed ) {
            return true;
        }
    }
    return has_leaking_indexed_parts( veh, veh.fuel_containers ) ||
           has_leaking_indexed_parts( veh, veh.batteries ) ||
           has_leaking_indexed_parts( veh, veh.reactors );
}

void wake_level_for_floor_change( map &here, const int zlev )
{
    if( !here.inbounds_z( zlev ) ) {
        return;
    }
    level_cache *const ch = here.get_cache_lazy( zlev );
    if( ch == nullptr || ch->vehicle_list.empty() ) {
        return;
    }
    for( vehicle *const veh : ch->vehicle_list ) {
        if( veh != nullptr ) {
            veh->support_check_dirty = true;
            veh->sim_sleeping = false;
            ch->active_vehicle_list.insert( veh );
        }
    }
}

} // namespace

bool ccb::domains::vehicles::sleep::is_weather_gen_vehicle( const vehicle &veh )
{
    return !veh.solar_panels.empty() || !veh.wind_turbines.empty() ||
           !veh.water_wheels.empty() || !veh.funnels.empty();
}

bool ccb::domains::vehicles::sleep::vehicle_deterministic_less(
    const vehicle *const a, const vehicle *const b ) noexcept
{
    if( a == b ) {
        return false;
    }
    if( a == nullptr || b == nullptr ) {
        return a != nullptr;
    }
    if( a->pos_abs() != b->pos_abs() ) {
        return a->pos_abs() < b->pos_abs();
    }
    if( a->sm_pos != b->sm_pos ) {
        return a->sm_pos < b->sm_pos;
    }
    if( a->uid().is_valid() != b->uid().is_valid() ) {
        return a->uid().is_valid();
    }
    if( a->uid().is_valid() && a->uid().get_value() != b->uid().get_value() ) {
        return a->uid().get_value() < b->uid().get_value();
    }
    if( a->name != b->name ) {
        return a->name < b->name;
    }
    return a->part_count() < b->part_count();
}

bool ccb::domains::vehicles::sleep::should_wake_for_state( const vehicle &veh )
{
    if( veh.velocity != 0 || veh.avg_velocity != 0 || veh.cruise_velocity != 0 ||
        veh.vertical_velocity != 0 || veh.of_turn > 0.0f || veh.of_turn_carry > 0.0f ||
        veh.is_moving() || veh.is_falling || veh.is_flying || veh.in_water ||
        veh.in_deep_water || veh.skidding || veh.turning_arc.has_value() ||
        veh.requested_z_change != 0 ) {
        return true;
    }
    if( veh.engine_on || veh.is_following || veh.is_patrolling || veh.is_autodriving ||
        veh.is_alarm_on || veh.camera_on || veh.has_enabled_smart_controller ) {
        return true;
    }
    if( veh.support_check_dirty || veh.enchantment_cache_dirty || veh.has_dynamic_enchantments ||
        !veh.effects.empty() || veh.summon_time_limit.has_value() ||
        veh.active_autodrive_controller != nullptr ) {
        return true;
    }
    if( veh.linked_item_epower_this_turn != 0_W || veh.recharge_epower_this_turn != 0_W ||
        veh.vehicle_noise != 0 || veh.engine_load != 0.0 || veh.alternator_load != 0 ||
        veh.check_environmental_effects ) {
        return true;
    }
    return has_active_vehicle_climate( veh ) || has_enabled_or_leaking_indexed_parts( veh );
}

bool ccb::domains::vehicles::sleep::can_sleep_simulation( const vehicle &veh )
{
    return !should_wake_for_state( veh );
}

void ccb::domains::vehicles::sleep::sync_level_cache_vehicle_lists( level_cache &ch, vehicle &veh )
{
    if( veh.sim_sleeping ) {
        ch.active_vehicle_list.erase( &veh );
    } else {
        ch.active_vehicle_list.insert( &veh );
    }
    if( is_weather_gen_vehicle( veh ) ) {
        ch.weather_gen_vehicles.insert( &veh );
    } else {
        ch.weather_gen_vehicles.erase( &veh );
    }
}

void ccb::domains::vehicles::sleep::wake_vehicle( map &here, vehicle &veh,
        const bool check_support )
{
    veh.sim_sleeping = false;
    if( check_support ) {
        veh.support_check_dirty = true;
    }
    if( !here.inbounds_z( veh.sm_pos.z() ) ) {
        return;
    }
    level_cache *const ch = here.get_cache_lazy( veh.sm_pos.z() );
    if( ch != nullptr && ch->vehicle_list.count( &veh ) != 0 ) {
        sync_level_cache_vehicle_lists( *ch, veh );
    }
}

void ccb::domains::vehicles::sleep::wake_vehicle_grid( map &here, vehicle &veh,
        const bool check_support )
{
    wake_vehicle( here, veh, check_support );
    if( veh.loose_parts.empty() ) {
        return;
    }
    std::unordered_set<vehicle *> connected;
    connected.insert( &veh );
    ccb::domains::vehicles::power_grid::get_connected_vehicles( veh, here, connected );
    for( vehicle *const peer : connected ) {
        if( peer != nullptr && peer != &veh ) {
            wake_vehicle( here, *peer, false );
        }
    }
}

void ccb::domains::vehicles::sleep::wake_world_appliances_and_power(
    const ccb::sim::WorldRuntime *const world )
{
    if( world == nullptr ) {
        return;
    }
    if( world->power_networks() != nullptr ) {
        world->power_networks()->mark_topology_dirty();
    }
    if( world->active_map_context() != nullptr ) {
        world->current_map().cache_state().appliance_power_dirty = true;
    }
    map *const primary = world->primary_map();
    if( primary == nullptr ) {
        return;
    }
    primary->cache_state().appliance_power_dirty = true;
    if( world->mp_hooks() != nullptr ) {
        world->mp_hooks()->for_each_active_map( *world, *primary, [&]( map & view ) {
            view.cache_state().appliance_power_dirty = true;
        } );
    }
}

void ccb::domains::vehicles::sleep::wake_vehicles_on_floor_dirty( map &here, const int zlev )
{
    wake_level_for_floor_change( here, zlev );
    wake_level_for_floor_change( here, zlev + 1 );
}

void ccb::domains::vehicles::sleep::update_sleeping_weather_gen(
    map &here, const std::unordered_set<int64_t> *const advanced,
    const map_simulation_regions *const regions )
{
    const ccb::sim::WorldRuntime *const wr = here.world();
    if( wr == nullptr ) {
        return;
    }
    const time_point now = calendar::now( wr );
    const int minz = here.supports_zlevels() ? here.min_z() : here.abs_sub.z();
    const int maxz = here.supports_zlevels() ? here.max_z() : here.abs_sub.z();
    std::vector<vehicle *> due_vehicles;
    for( int zlev = minz; zlev <= maxz; ++zlev ) {
        const level_cache *const ch = here.get_cache_lazy( zlev );
        if( ch == nullptr || ch->weather_gen_vehicles.empty() ) {
            continue;
        }
        for( vehicle *const veh : ch->weather_gen_vehicles ) {
            if( veh == nullptr || !veh->sim_sleeping ) {
                continue;
            }
            if( regions != nullptr && !regions->owns( here, veh->sm_pos ) ) {
                continue;
            }
            if( veh->sm_pos.z() >= 0 &&
                ( veh->last_update == time_point( 0 ) || now < veh->last_update ||
                  now - veh->last_update >= 1_minutes ) ) {
                due_vehicles.push_back( veh );
            }
        }
    }
    std::sort( due_vehicles.begin(), due_vehicles.end(), vehicle_deterministic_less );
    for( vehicle *const veh : due_vehicles ) {
        if( advanced != nullptr ) {
            veh->ensure_uid();
            if( advanced->count( veh->uid().get_value() ) != 0 ) {
                continue;
            }
        }
        ccb::domains::vehicles::power_grid::update_time( *veh, here, now );
        if( can_sleep_simulation( *veh ) ) {
            veh->sim_sleeping = true;
            if( level_cache *const ch = here.get_cache_lazy( veh->sm_pos.z() ) ) {
                ch->active_vehicle_list.erase( veh );
            }
        }
    }
}
