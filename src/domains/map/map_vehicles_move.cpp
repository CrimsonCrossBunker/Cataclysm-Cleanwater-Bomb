#include "map_internal.h"

#include <chrono>

#include "domains/systems/event_bus.h"
#include "domains/vehicles/vehicle_autopilot_planner.h"
#include "domains/vehicles/vehicle_fuel_solver.h"
#include "domains/vehicles/vehicle_kinematics.h"
#include "domains/vehicles/vehicle_power_grid_solver.h"
#include "domains/vehicles/vehicle_topology_ops.h"
#include "domains/vehicles/vehicle_types.h"
#include "domains/worldgen/north_america_elevation.h"
#include "sim/session/viewport_presentation_port.h"
#include "sim/vehicles/vehicle_ops.h"
#include "sim/world/world_mutation_log.h"
#include "sim/world/world_runtime.h"
#include "sim/world/world_session_hooks.h"

namespace
{

bool vehicle_has_pending_motion_step( map &map_self, const vehicle &veh )
{
    if( veh.is_falling || veh.vertical_velocity != 0 ) {
        return true;
    }
    const bool aircraft = ccb::domains::vehicles::kinematics::is_aircraft( veh, map_self );
    if( aircraft && ( veh.requested_z_change != 0 ||
                      ccb::domains::vehicles::kinematics::get_z_change( veh ) != 0 ) ) {
        return true;
    }
    if( veh.of_turn <= 0.0f ) {
        return false;
    }
    const int speed = std::abs( veh.velocity );
    if( speed < 20 ) {
        return false;
    }
    const float turn_cost = ::vehicles::vmiph_per_tile / static_cast<float>( speed );
    return ( veh.is_flying && aircraft ) || veh.of_turn > turn_cost;
}

bool has_pending_nearby_vehicle_motion( map &map_self, const Character &u,
                                        const std::vector<safe_reference<vehicle>> &vehicle_list )
{
    return std::any_of( vehicle_list.begin(), vehicle_list.end(),
    [&]( const safe_reference<vehicle> &cand ) {
        const vehicle *const v = cand.get();
        return v != nullptr &&
               vehicle_has_pending_motion_step( map_self, *v ) &&
               ( u.body_state().in_vehicle ||
                 rl_dist( u.pos_bub( map_self ), v->pos_bub( map_self ) ) <= 70 );
    } );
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
    for( vehicle *veh : ordered_in_bubble ) {
        if( resolved.count( veh ) ) {
            continue;
        }
        std::map<vehicle *, float> grid = ccb::domains::vehicles::power_grid::search_connected_vehicles( *
                                          ( veh ),  map_self );
        bool has_off_map_renewables = false;
        for( const auto &[grid_veh, loss] : grid ) {
            resolved.insert( grid_veh );
            if( !is_loaded( grid_veh ) &&
                ( !grid_veh->solar_panels.empty() ||
                  !grid_veh->wind_turbines.empty() ||
                  !grid_veh->water_wheels.empty() ) ) {
                has_off_map_renewables = true;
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
            int energy = ccb::domains::vehicles::power_grid::catchup_off_map_renewables( *( grid_veh ),
                         calendar::now( map_self.world() ) );
            if( energy > 0 ) {
                ccb::domains::vehicles::power_grid::charge_battery( *( grid_veh ),  map_self, energy );
            }
        }
    }
}

void ccb::domains::maps::vehmove( map &map_self )
{
    CATA_PROFILE_SCOPE();
    ccb::domains::maps::move_vehicles( map_self,  nullptr );
    ccb::domains::maps::idle_vehicles( map_self,  nullptr, nullptr );
    std::unordered_set<vehicle *> resolved;
    ccb::sim::WorldRuntime *const rt = map_self.world();
    if( rt != nullptr && rt->power_networks() != nullptr ) {
        power_network_manager &power = *rt->power_networks();
        power.begin_rebuild();
        ccb::domains::maps::resolve_off_map_grid_generation( map_self, nullptr, resolved );
        power.finish_rebuild();
    }
    resolved.clear();
    ccb::domains::maps::resolve_appliance_grid_power( map_self, resolved );
    if( rt != nullptr && rt->zones() != nullptr ) {
        rt->zones()->cache_vzones( &map_self );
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
                    ccb::domains::vehicles::topology::part_removal_cleanup( *( veh ), *owner );
                }
            }
        }
    }
    advanced.clear();
    for( map &view : views ) {
        const swap_map context( view );
        ccb::domains::maps::idle_vehicles( view, &advanced, &regions );
    }
    std::unordered_set<vehicle *> resolved;
    if( rt != nullptr && rt->power_networks() != nullptr ) {
        power_network_manager &power = *rt->power_networks();
        power.begin_rebuild();
        for( map &view : views ) {
            const swap_map context( view );
            ccb::domains::maps::resolve_off_map_grid_generation( view, &regions, resolved );
        }
        power.finish_rebuild();
    }
    resolved.clear();
    for( map &view : views ) {
        const swap_map context( view );
        ccb::domains::maps::resolve_appliance_grid_power( view, resolved );
    }
    if( rt != nullptr && rt->zones() != nullptr ) {
        rt->zones()->cache_vzones( &map_self );
    }
}


void ccb::domains::maps::move_vehicles( map &map_self,  std::unordered_set<int64_t> *advanced )
{
    // give vehicles movement points
    std::vector<safe_reference<vehicle>> vehicle_list;
    std::unordered_set<int64_t> assigned;
    const int minz = map_self.supports_zlevels() ? map_self.min_z() : map_self.abs_sub.z();
    const int maxz = map_self.supports_zlevels() ? map_self.max_z() : map_self.abs_sub.z();
    std::vector<safe_reference<vehicle>> candidates;
    for( int zlev = minz; zlev <= maxz; ++zlev ) {
        level_cache *cache_lazy = map_self.get_cache_lazy( zlev );
        if( !cache_lazy ) {
            continue;
        }
        for( vehicle *veh : cache_lazy->vehicle_list ) {
            candidates.push_back( veh->get_safe_reference() );
        }
    }
    for( const safe_reference<vehicle> &candidate : candidates ) {
        vehicle *const veh = candidate.get();
        if( !veh ) {
            continue;
        }
        if( advanced ) {
            veh->ensure_uid();
            if( !advanced->insert( veh->uid().get_value() ).second ) {
                continue;
            }
            assigned.insert( veh->uid().get_value() );
        }
        if( veh->is_following ) {
            ccb::domains::vehicles::autopilot::autopilot_follow( *( veh ),  map_self );
        } else if( veh->is_patrolling ) {
            ccb::domains::vehicles::autopilot::autopilot_patrol( *( veh ), ( &map_self ) );
        }
        if( candidate ) {
            ccb::domains::vehicles::kinematics::gain_moves( *( veh ),  map_self );
        }
        if( candidate ) {
            ccb::domains::vehicles::fuel::slow_leak( *( veh ),  map_self );
        }
    }
    for( const safe_reference<vehicle> &candidate : candidates ) {
        if( vehicle *const veh = candidate.get();
            veh && ( !advanced || assigned.count( veh->uid().get_value() ) > 0 ) ) {
            vehicle_list.push_back( candidate );
        }
    }

    // 15 equals 3 >50mph vehicles, or up to 15 slow (1 square move) ones
    // But 15 is too low for V12 death-bikes, let's put 100 here
    auto last_mid_redraw = std::chrono::steady_clock::now();
    int paced_step = 0;
    for( int count = 0; count < 100; count++ ) {
        ccb::sim::WorldMutationLog step_log;
        if( !ccb::domains::maps::vehproceed( map_self,  vehicle_list, advanced ? &assigned : nullptr,
                                             &step_log ) ) {
            break;
        }
        const bool vehicle_stepped = !step_log.empty();
        if( vehicle_stepped && map_self.world() != nullptr && map_self.world()->events() != nullptr ) {
            map_self.world()->events()->publish_mutation_log( step_log );
        }
        if( map_self.world() != nullptr && map_self.world()->mp_hooks() != nullptr ) {
            map_self.world()->mp_hooks()->host_broadcast_vehicle_step( *map_self.world() );
        }
        Character *const u =
            map_self.world() != nullptr ? map_self.world()->primary_character() : nullptr;
        if( !advanced && vehicle_stepped && u != nullptr && !u->mind().activity &&
            !u->in_sleep_state() && has_pending_nearby_vehicle_motion( map_self, *u, vehicle_list ) ) {
            if( ccb::sim::session::present_vehicle_substep( paced_step++, true ) ) {
                last_mid_redraw = std::chrono::steady_clock::now();
            } else if( count > 0 &&
                       std::chrono::steady_clock::now() - last_mid_redraw >= std::chrono::milliseconds( 40 ) ) {
                ccb::sim::session::invalidate_main_ui();
                ccb::sim::session::redraw_viewport();
                handle_key_blocking_activity();
                last_mid_redraw = std::chrono::steady_clock::now();
            }
        }
    }
    if( !advanced ) {
        ccb::domains::maps::clean_vehicle_parts( map_self,  vehicle_list );
    }
}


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
            ccb::domains::vehicles::topology::part_removal_cleanup( *( elem ),  map_self );
        }
    }
    map_self.dirty_vehicle_list.clear();
}


void ccb::domains::maps::idle_vehicles( map &map_self,  std::unordered_set<int64_t> *advanced,
                                        const map_simulation_regions *regions )
{
    const int minz = map_self.supports_zlevels() ? map_self.min_z() : map_self.abs_sub.z();
    const int maxz = map_self.supports_zlevels() ? map_self.max_z() : map_self.abs_sub.z();
    std::map<vehicle *, bool> vehs; // value true means in on map
    std::unordered_set<vehicle *> connected_vehs;
    for( int zlev = minz; zlev <= maxz; ++zlev ) {
        const level_cache *cache = map_self.get_cache_lazy( zlev );
        if( !cache ) {
            continue;
        }
        for( vehicle *veh : cache->vehicle_list ) {
            if( regions && !regions->owns( map_self, veh->sm_pos ) ) {
                continue;
            }
            vehs[veh] = true; // force on map vehicles to true
            ccb::domains::vehicles::power_grid::get_connected_vehicles( *( veh ),  map_self, connected_vehs );
        }
    }
    std::vector<vehicle *> ordered_connected( connected_vehs.begin(), connected_vehs.end() );
    std::sort( ordered_connected.begin(), ordered_connected.end(),
    []( const vehicle * a, const vehicle * b ) {
        return a->pos_abs() < b->pos_abs();
    } );
    for( vehicle *connected_veh : ordered_connected ) {
        if( !regions || !regions->owner_at( connected_veh->sm_pos ) ) {
            vehs.emplace( connected_veh, false ); // add with 'false' if does not exist (off map)
        }
    }
    for( const std::pair<vehicle *const, bool> &veh_pair : vehs ) {
        if( advanced ) {
            veh_pair.first->ensure_uid();
            if( !advanced->insert( veh_pair.first->uid().get_value() ).second ) {
                continue;
            }
        }
        veh_pair.first->process_effects();
        veh_pair.first->recalculate_enchantment_cache();
        ccb::domains::vehicles::kinematics::idle( *( veh_pair.first ),
                map_self, /* on_map = */ veh_pair.second );
    }
}


bool ccb::domains::maps::vehproceed( map &map_self,
                                     std::vector<safe_reference<vehicle>> &vehicle_list,
                                     const std::unordered_set<int64_t> *assigned,
                                     ccb::sim::WorldMutationLog *mutation_log )
{
    safe_reference<vehicle> *cur_veh = nullptr;
    float max_of_turn = 0.0f;
    // First horizontal movement
    for( auto &candidate : vehicle_list ) {
        if( candidate && candidate->of_turn > max_of_turn ) {
            cur_veh = &candidate;
            max_of_turn = candidate->of_turn;
        }
    }

    // Then vertical-only movement
    if( cur_veh == nullptr ) {
        for( auto &candidate : vehicle_list ) {
            if( candidate && ( candidate->is_falling ||
                               ( ccb::domains::vehicles::kinematics::is_aircraft( *( candidate ),  map_self ) &&
                                 ccb::domains::vehicles::kinematics::get_z_change( *( candidate ) ) != 0 ) ) ) {
                cur_veh = &candidate;
                break;
            }
        }
    }

    if( cur_veh == nullptr ) {
        return false;
    }

    const bool flying = ( *cur_veh )->is_flying_in_air();
    if( ( flying || ( *cur_veh )->is_falling ) &&
        north_america::elevation_active( map_self.world() ) ) {
        const tripoint_bub_ms current = ( *cur_veh )->pos_bub( map_self );
        const int ahead = current.z() <= map_self.min_z() + 1 ? -2 :
                          flying && current.z() >= map_self.max_z() - 1 ? 2 : 0;
        if( ahead != 0 ) {
            map_self.ensure_z_in_window( current + tripoint( 0, 0, ahead ) );
            if( !*cur_veh ) {
                return true;
            }
        }
    }

    vehicle *const target_veh = cur_veh->get();
    std::uint64_t pre_uid = 0;
    tripoint_abs_ms pre_pos = tripoint_abs_ms::zero;
    units::angle pre_face = 0_degrees;
    units::angle pre_turn_dir = 0_degrees;
    int pre_velocity = 0;
    int pre_cruise = 0;
    if( mutation_log && target_veh ) {
        target_veh->ensure_uid();
        pre_uid = static_cast<std::uint64_t>( target_veh->uid().get_value() );
        pre_pos = target_veh->pos_abs();
        pre_face = target_veh->face.dir();
        pre_turn_dir = target_veh->turn_dir;
        pre_velocity = target_veh->velocity;
        pre_cruise = target_veh->cruise_velocity;
    }

    vehicle *const moved = ccb::domains::vehicles::kinematics::act_on_map( *( ( *cur_veh ) ),
                           map_self );
    if( moved ) {
        *cur_veh = moved->get_safe_reference();
        if( mutation_log ) {
            moved->ensure_uid();
            const std::uint64_t post_uid = static_cast<std::uint64_t>( moved->uid().get_value() );
            const tripoint_abs_ms post_pos = moved->pos_abs();
            const auto to_wc = []( const tripoint_abs_ms & p ) {
                return ccb::protocol::world_coord{ p.x(), p.y(), p.z() };
            };
            if( post_pos != pre_pos ) {
                ccb::sim::vehicles::record_vehicle_moved(
                    *mutation_log, post_uid, to_wc( pre_pos ), to_wc( post_pos ) );
            } else if( moved->face.dir() != pre_face || moved->turn_dir != pre_turn_dir ||
                       moved->velocity != pre_velocity || moved->cruise_velocity != pre_cruise ) {
                ccb::sim::vehicles::record_vehicle_changed(
                    *mutation_log, post_uid, to_wc( post_pos ), "vehicle_step" );
            }
        }
    } else {
        if( mutation_log && pre_uid != 0 ) {
            ccb::sim::vehicles::record_vehicle_removed(
                *mutation_log, pre_uid,
                ccb::protocol::world_coord{ pre_pos.x(), pre_pos.y(), pre_pos.z() } );
        }
        vehicle_list.clear();
        for( const wrapped_vehicle &entry : map_self.get_vehicles() ) {
            if( !assigned || assigned->count( entry.v->uid().get_value() ) > 0 ) {
                vehicle_list.push_back( entry.v->get_safe_reference() );
            }
        }
    }

    return true;
}
