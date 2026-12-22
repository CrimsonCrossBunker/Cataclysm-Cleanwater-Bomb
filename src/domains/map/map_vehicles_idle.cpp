#include "domains/map/map_vehicle_ops.h"

#include <algorithm>
#include <cstdint>
#include <map>
#include <unordered_set>
#include <utility>
#include <vector>

#include "domains/map/level_cache.h"
#include "domains/map/map.h"
#include "domains/map/map_simulation_regions.h"
#include "domains/systems/safe_reference.h"
#include "domains/vehicles/vehicle.h"
#include "domains/vehicles/vehicle_kinematics.h"
#include "domains/vehicles/vehicle_power_grid_solver.h"
#include "domains/vehicles/vehicle_sleep.h"
#include "domains/vehicles/vehicle_topology_ops.h"

namespace
{

bool should_recalculate_enchantments( const vehicle &veh )
{
    return veh.enchantment_cache_dirty || veh.has_dynamic_enchantments || !veh.effects.empty();
}

} // namespace

void ccb::domains::maps::clean_vehicle_parts( map &map_self,
        const std::vector<safe_reference<vehicle>> &vehicles )
{
    // Cleanup may destroy a vehicle and mutate the dirty set.
    auto temp = map_self.dirty_vehicle_list;
    for( vehicle * const &elem : temp ) {
        auto same_ptr = [ elem ]( const safe_reference<vehicle> &tgt ) {
            return elem == tgt.get();
        };
        if( map_self.dirty_vehicle_list.count( elem ) &&
            std::find_if( vehicles.begin(), vehicles.end(), same_ptr ) != vehicles.end() ) {
            map_self.dirty_vehicle_list.erase( elem );
            ccb::domains::vehicles::topology::part_removal_cleanup( *( elem ), map_self );
        }
    }
    map_self.dirty_vehicle_list.clear();
}

void ccb::domains::maps::idle_vehicles( map &map_self, std::unordered_set<int64_t> *advanced,
                                        const map_simulation_regions *regions )
{
    const int minz = map_self.supports_zlevels() ? map_self.min_z() : map_self.abs_sub.z();
    const int maxz = map_self.supports_zlevels() ? map_self.max_z() : map_self.abs_sub.z();
    std::map<vehicle *, bool> vehs; // value true means on map
    std::unordered_set<vehicle *> connected_vehs;
    for( int zlev = minz; zlev <= maxz; ++zlev ) {
        level_cache *cache = map_self.get_cache_lazy( zlev );
        if( !cache ) {
            continue;
        }
        std::vector<vehicle *> wake_candidates;
        for( vehicle *veh : cache->vehicle_list ) {
            if( veh != nullptr && veh->sim_sleeping &&
                ccb::domains::vehicles::sleep::should_wake_for_state( *veh ) ) {
                wake_candidates.push_back( veh );
            }
        }
        for( vehicle *veh : wake_candidates ) {
            ccb::domains::vehicles::sleep::wake_vehicle( map_self, *veh );
        }
        for( vehicle *veh : cache->active_vehicle_list ) {
            if( regions && !regions->owns( map_self, veh->sm_pos ) ) {
                continue;
            }
            vehs[veh] = true; // force on-map vehicles to true
            if( !veh->loose_parts.empty() && connected_vehs.insert( veh ).second ) {
                ccb::domains::vehicles::power_grid::get_connected_vehicles( *( veh ), map_self,
                        connected_vehs );
            }
        }
    }
    std::vector<vehicle *> ordered_connected( connected_vehs.begin(), connected_vehs.end() );
    std::sort( ordered_connected.begin(), ordered_connected.end(),
    []( const vehicle * a, const vehicle * b ) {
        return a->pos_abs() < b->pos_abs();
    } );
    for( vehicle *connected_veh : ordered_connected ) {
        if( !regions || !regions->owner_at( connected_veh->sm_pos ) ) {
            vehs.emplace( connected_veh, false ); // add with 'false' if not already on map
        }
    }
    for( const std::pair<vehicle *const, bool> &veh_pair : vehs ) {
        vehicle *const veh = veh_pair.first;
        if( advanced ) {
            veh->ensure_uid();
            if( !advanced->insert( veh->uid().get_value() ).second ) {
                continue;
            }
        }
        veh->process_effects();
        if( should_recalculate_enchantments( *veh ) ) {
            veh->recalculate_enchantment_cache();
        }
        ccb::domains::vehicles::kinematics::idle( *( veh ), map_self, /* on_map = */ veh_pair.second );
        if( veh_pair.second && ccb::domains::vehicles::sleep::can_sleep_simulation( *veh ) ) {
            veh->sim_sleeping = true;
            if( level_cache *const ch = map_self.get_cache_lazy( veh->sm_pos.z() ) ) {
                ch->active_vehicle_list.erase( veh );
            }
        }
    }
    ccb::domains::vehicles::sleep::update_sleeping_weather_gen( map_self, advanced, regions );
}
