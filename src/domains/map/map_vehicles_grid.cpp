#include "map_internal.h"

#include <chrono>
#include <cstdlib>

#include "domains/vehicles/vehicle_power_grid_solver.h"
#include "domains/vehicles/vehicle_sleep.h"
#include "domains/vehicles/vehicle_topology_ops.h"
#include "sim/world/world_runtime.h"
#include "sim/world/world_session_hooks.h"

#include "domains/vehicles/vehicle.h"

namespace
{

double vehmove_slow_threshold_ms()
{
    static const double threshold = []() {
        const char *const raw = std::getenv( "CCB_SLOW_TURN_MS" );
        if( raw == nullptr || raw[0] == '\0' ) {
            return 0.0;
        }
        char *end = nullptr;
        const double val = std::strtod( raw, &end );
        return ( end != raw && val > 0.0 ) ? val : 0.0;
    }
    ();
    return threshold;
}

template<typename Fn>
double timed_vehmove_ms( const double slow_ms, Fn &&fn )
{
    if( slow_ms <= 0.0 ) {
        fn();
        return 0.0;
    }
    const auto t0 = std::chrono::steady_clock::now();
    fn();
    return std::chrono::duration<double, std::milli>(
               std::chrono::steady_clock::now() - t0 ).count();
}

std::pair<int, int> count_loaded_vehicles( const map &map_self )
{
    const int minz = map_self.supports_zlevels() ? map_self.min_z() : map_self.abs_sub.z();
    const int maxz = map_self.supports_zlevels() ? map_self.max_z() : map_self.abs_sub.z();
    int total = 0;
    int active = 0;
    for( int zlev = minz; zlev <= maxz; ++zlev ) {
        if( const level_cache *const cache = map_self.get_cache_lazy( zlev ) ) {
            total += static_cast<int>( cache->vehicle_list.size() );
            active += static_cast<int>( cache->active_vehicle_list.size() );
        }
    }
    return { active, total };
}

void resolve_appliance_vehicle_grid( map &map_self, vehicle *veh,
                                     std::unordered_set<vehicle *> &resolved )
{
    bool has_power_disabled = false;
    for( const vpart_reference &vp : veh->get_all_parts() ) {
        if( vp.part().power_disabled ) {
            has_power_disabled = true;
            break;
        }
    }
    if( !has_power_disabled ) {
        return;
    }
    std::map<vehicle *, float> grid =
        ccb::domains::vehicles::power_grid::search_connected_vehicles( *veh, map_self );
    int total_charge = 0;
    for( const auto &[grid_veh, loss] : grid ) {
        total_charge += ccb::domains::vehicles::power_grid::battery_power_level( *grid_veh ).first;
    }
    if( total_charge > 0 ) {
        for( const auto &[grid_veh, loss] : grid ) {
            if( !grid_veh->is_appliance() ) {
                continue;
            }
            for( const vpart_reference &vp : grid_veh->get_all_parts() ) {
                vehicle_part &pt = vp.part();
                if( !pt.power_disabled ) {
                    continue;
                }
                if( !pt.is_unavailable() && !pt.enabled ) {
                    pt.enabled = true;
                }
                pt.power_disabled = false;
            }
            grid_veh->enchantment_cache_dirty = true;
            ccb::domains::vehicles::sleep::wake_vehicle( map_self, *grid_veh );
        }
    }
    for( const auto &[grid_veh, loss] : grid ) {
        resolved.insert( grid_veh );
    }
}

} // namespace

void ccb::domains::maps::resolve_off_map_grid_generation( map &map_self,
        const map_simulation_regions *regions,
        std::unordered_set<vehicle *> &resolved )
{
    const int minz = map_self.supports_zlevels() ? map_self.min_z() : map_self.abs_sub.z();
    const int maxz = map_self.supports_zlevels() ? map_self.max_z() : map_self.abs_sub.z();

    // Build set of in-bubble vehicles for fast membership check
    std::unordered_set<vehicle *> in_bubble;
    for( int zlev = minz; zlev <= maxz; ++zlev ) {
        const level_cache *cache = map_self.get_cache_lazy( zlev );
        if( !cache ) {
            continue;
        }
        in_bubble.insert( cache->vehicle_list.begin(), cache->vehicle_list.end() );
    }

    if( map_self.world() == nullptr || map_self.world()->power_networks() == nullptr ) {
        return;
    }
    power_network_manager &pnm = *map_self.world()->power_networks();
    const auto is_loaded = [&]( vehicle * veh ) {
        return regions ? regions->owner_at( veh->sm_pos ) != nullptr : in_bubble.count( veh ) != 0;
    };

    std::vector<vehicle *> ordered_in_bubble( in_bubble.begin(), in_bubble.end() );
    std::sort( ordered_in_bubble.begin(), ordered_in_bubble.end(),
    []( const vehicle * a, const vehicle * b ) {
        return a->pos_abs() < b->pos_abs();
    } );
    bool any_off_map_renewables = false;
    for( vehicle *veh : ordered_in_bubble ) {
        if( resolved.count( veh ) ) {
            continue;
        }
        std::map<vehicle *, float> grid;
        if( veh->loose_parts.empty() ) {
            grid.emplace( veh, 0.0f );
            resolved.insert( veh );
            pnm.add_grid( veh, grid );
            continue;
        }
        grid = ccb::domains::vehicles::power_grid::search_connected_vehicles( *veh, map_self );
        bool has_off_map_renewables = false;
        for( const auto &[grid_veh, loss] : grid ) {
            resolved.insert( grid_veh );
            if( !is_loaded( grid_veh ) &&
                ( !grid_veh->solar_panels.empty() ||
                  !grid_veh->wind_turbines.empty() ||
                  !grid_veh->water_wheels.empty() ) ) {
                has_off_map_renewables = true;
                any_off_map_renewables = true;
            }
        }

        // Record every grid in the power network manager
        pnm.add_grid( veh, grid );

        if( !has_off_map_renewables ) {
            continue;
        }
        // Process each off-map source individually so charge_battery()
        // computes the correct cable loss path from that source.
        for( const auto &[grid_veh, loss] : grid ) {
            if( is_loaded( grid_veh ) ) {
                continue;
            }
            const int energy = ccb::domains::vehicles::power_grid::catchup_off_map_renewables(
                                   *grid_veh, calendar::now( map_self.world() ) );
            if( energy > 0 ) {
                ccb::domains::vehicles::power_grid::charge_battery( *grid_veh, map_self, energy );
            }
        }
    }
    pnm.set_has_off_map_renewables( any_off_map_renewables );
}

void ccb::domains::maps::resolve_appliance_grid_power( map &map_self,
        std::unordered_set<vehicle *> &resolved )
{
    const int minz = map_self.supports_zlevels() ? map_self.min_z() : map_self.abs_sub.z();
    const int maxz = map_self.supports_zlevels() ? map_self.max_z() : map_self.abs_sub.z();

    for( int zlev = minz; zlev <= maxz; ++zlev ) {
        const level_cache *cache = map_self.get_cache_lazy( zlev );
        if( !cache ) {
            continue;
        }
        for( vehicle *veh : cache->vehicle_list ) {
            if( veh->is_appliance() && !resolved.count( veh ) ) {
                resolve_appliance_vehicle_grid( map_self, veh, resolved );
            }
        }
    }
}

void ccb::domains::maps::vehmove( map &map_self )
{
    CATA_PROFILE_SCOPE();
    const double slow_ms = vehmove_slow_threshold_ms();
    const auto t0 = slow_ms > 0.0 ? std::chrono::steady_clock::now()
                    : std::chrono::steady_clock::time_point{};
    const double move_ms = timed_vehmove_ms( slow_ms, [&]() {
        ccb::domains::maps::move_vehicles( map_self, nullptr );
    } );
    const double idle_ms = timed_vehmove_ms( slow_ms, [&]() {
        ccb::domains::maps::idle_vehicles( map_self, nullptr, nullptr,
                                           /*scan_sleeping_wakes=*/false );
    } );
    std::unordered_set<vehicle *> resolved;
    ccb::sim::WorldRuntime *const rt = map_self.world();
    const double grid_gen_ms = timed_vehmove_ms( slow_ms, [&]() {
        if( rt != nullptr && rt->power_networks() != nullptr ) {
            power_network_manager &power = *rt->power_networks();
            const bool need_rebuild = power.is_topology_dirty() ||
                                      ( power.has_off_map_renewables() &&
                                        calendar::once_every( rt, 1_minutes ) );
            if( need_rebuild ) {
                power.begin_rebuild();
                ccb::domains::maps::resolve_off_map_grid_generation( map_self, nullptr, resolved );
                power.finish_rebuild();
            } else {
                power.touch_last_resolved( calendar::now( rt ) );
            }
        }
    } );
    resolved.clear();
    const double app_power_ms = timed_vehmove_ms( slow_ms, [&]() {
        if( map_self.cache_state().appliance_power_dirty ) {
            map_self.cache_state().appliance_power_dirty = false;
            ccb::domains::maps::resolve_appliance_grid_power( map_self, resolved );
        }
    } );
    const double vzones_ms = timed_vehmove_ms( slow_ms, [&]() {
        if( rt != nullptr && rt->zones() != nullptr ) {
            rt->zones()->cache_vzones_if_dirty( &map_self );
        }
    } );
    if( slow_ms > 0.0 ) {
        const double total_ms = std::chrono::duration<double, std::milli>(
                                    std::chrono::steady_clock::now() - t0 ).count();
        if( total_ms >= slow_ms ) {
            const auto [active_vehs, total_vehs] = count_loaded_vehicles( map_self );
            const int substep_paces = map_self.cache_state().last_veh_substep_paces;
            const int substep_attempts = map_self.cache_state().last_veh_substep_attempts;
            DebugLog( D_WARNING, D_MAIN )
                    << "slow vehmove_detail: total_ms=" << total_ms
                    << " move_ms=" << move_ms
                    << " idle_ms=" << idle_ms
                    << " grid_gen_ms=" << grid_gen_ms
                    << " app_power_ms=" << app_power_ms
                    << " vzones_ms=" << vzones_ms
                    << " substep_paces=" << substep_paces
                    << " substep_attempts=" << substep_attempts
                    << " active_vehs=" << active_vehs
                    << " total_vehs=" << total_vehs;
        }
    }
}

void ccb::domains::maps::vehmove( map &map_self,
                                  const std::vector<std::reference_wrapper<map>> &views,
                                  const map_simulation_regions &regions )
{
    CATA_PROFILE_SCOPE();
    std::unordered_set<int64_t> advanced;
    for( map &view : views ) {
        const swap_map context( view );
        ccb::domains::maps::move_vehicles( view, &advanced );
    }
    std::vector<safe_reference<vehicle>> dirty;
    for( map &view : views ) {
        for( vehicle *veh : view.dirty_vehicle_list ) {
            dirty.push_back( veh->get_safe_reference() );
        }
        view.dirty_vehicle_list.clear();
    }
    ccb::sim::WorldRuntime *const rt = map_self.world();
    std::unordered_set<vehicle *> cleaned;
    if( rt != nullptr && rt->mp_hooks() != nullptr ) {
        const auto *hooks = rt->mp_hooks();
        for( const auto &candidate : dirty ) {
            if( vehicle *const veh = candidate.get(); veh && cleaned.insert( veh ).second ) {
                const ccb::protocol::world_coord sm_wc{
                    veh->sm_pos.x(), veh->sm_pos.y(), veh->sm_pos.z() };
                if( map *const owner = hooks->loaded_map_at_sm( *rt, map_self, sm_wc ) ) {
                    const swap_map context( *owner );
                    ccb::domains::vehicles::topology::part_removal_cleanup( *veh, *owner );
                }
            }
        }
    }
    advanced.clear();
    for( map &view : views ) {
        const swap_map context( view );
        ccb::domains::maps::idle_vehicles( view, &advanced, &regions,
                                           /*scan_sleeping_wakes=*/false );
    }
    std::unordered_set<vehicle *> resolved;
    if( rt != nullptr && rt->power_networks() != nullptr ) {
        power_network_manager &power = *rt->power_networks();
        const bool need_rebuild = power.is_topology_dirty() ||
                                  ( power.has_off_map_renewables() &&
                                    calendar::once_every( rt, 1_minutes ) );
        if( need_rebuild ) {
            power.begin_rebuild();
            for( map &view : views ) {
                const swap_map context( view );
                ccb::domains::maps::resolve_off_map_grid_generation( view, &regions, resolved );
            }
            power.finish_rebuild();
        } else {
            power.touch_last_resolved( calendar::now( rt ) );
        }
    }
    resolved.clear();
    for( map &view : views ) {
        if( view.cache_state().appliance_power_dirty ) {
            view.cache_state().appliance_power_dirty = false;
            const swap_map context( view );
            ccb::domains::maps::resolve_appliance_grid_power( view, resolved );
        }
    }
    if( rt != nullptr && rt->zones() != nullptr ) {
        rt->zones()->cache_vzones_if_dirty( &map_self );
    }
}
