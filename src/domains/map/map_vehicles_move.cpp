#include "map_internal.h"

#include <chrono>

#include "sim/world/world_session_hooks.h"
#include "sim/session/sim_ui_marshal_port.h"
#include "sim/session/viewport_presentation_port.h"
#include "domains/systems/event_bus.h"
#include "sim/vehicles/vehicle_ops.h"
#include "sim/world/world_mutation_log.h"
#include "domains/map/clzones.h"
#include "domains/map/power_network.h"
#include "domains/vehicles/vehicle_autopilot_planner.h"
#include "domains/vehicles/vehicle_fuel_solver.h"
#include "domains/vehicles/vehicle_kinematics.h"
#include "domains/vehicles/vehicle_power_grid_solver.h"
#include "domains/vehicles/vehicle_sleep.h"
#include "domains/vehicles/vehicle_topology_ops.h"
#include "domains/vehicles/vehicle_types.h"
#include "domains/worldgen/north_america_elevation.h"
#include "sim/session/viewport_presentation_port.h"
#include "sim/vehicles/vehicle_ops.h"
#include "sim/world/world_mutation_log.h"
#include "sim/world/world_runtime.h"
#include "sim/world/world_session_hooks.h"

#include "domains/game/world_ops.h"
#include "domains/systems/messages.h"
#include "domains/systems/rng.h"
#include "domains/character/character.h"
#include "domains/vehicles/vehicle.h"
static const damage_type_id damage_bash( "bash" );
static const ter_str_id ter_t_dirt( "t_dirt" );
static const ter_str_id ter_t_grass( "t_grass" );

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


namespace
{
std::vector<safe_reference<vehicle>> collect_active_vehicle_candidates(
                                      map &map_self, const int minz, const int maxz )
{
    std::vector<safe_reference<vehicle>> candidates;
    for( int zlev = minz; zlev <= maxz; ++zlev ) {
        level_cache *cache_lazy = map_self.get_cache_lazy( zlev );
        if( !cache_lazy ) {
            continue;
        }
        std::vector<vehicle *> to_wake;
        for( vehicle *veh : cache_lazy->vehicle_list ) {
            if( veh != nullptr &&
                ( veh->sim_sleeping || cache_lazy->active_vehicle_list.count( veh ) == 0 ) &&
                ccb::domains::vehicles::sleep::should_wake_for_state( *veh ) ) {
                to_wake.push_back( veh );
            }
        }
        for( vehicle *veh : to_wake ) {
            ccb::domains::vehicles::sleep::wake_vehicle( map_self, *veh );
        }
        std::vector<vehicle *> active_ordered(
            cache_lazy->active_vehicle_list.begin(), cache_lazy->active_vehicle_list.end() );
        std::sort( active_ordered.begin(), active_ordered.end(),
                   ccb::domains::vehicles::sleep::vehicle_deterministic_less );
        for( vehicle *veh : active_ordered ) {
            candidates.push_back( veh->get_safe_reference() );
        }
    }
    std::sort( candidates.begin(), candidates.end(),
    []( const safe_reference<vehicle> &a, const safe_reference<vehicle> &b ) {
        return ccb::domains::vehicles::sleep::vehicle_deterministic_less( a.get(), b.get() );
    } );
    return candidates;
}
} // namespace

void ccb::domains::maps::move_vehicles( map &map_self,  std::unordered_set<int64_t> *advanced )
{
    map_self.cache_state().last_veh_substep_attempts = 0;
    map_self.cache_state().last_veh_substep_paces = 0;
    // give vehicles movement points
    std::vector<safe_reference<vehicle>> vehicle_list;
    std::unordered_set<int64_t> assigned;
    const int minz = map_self.supports_zlevels() ? map_self.min_z() : map_self.abs_sub.z();
    const int maxz = map_self.supports_zlevels() ? map_self.max_z() : map_self.abs_sub.z();
    std::vector<safe_reference<vehicle>> candidates =
                                          collect_active_vehicle_candidates( map_self, minz, maxz );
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
            !u->in_sleep_state() ) {
            const bool can_pace = ccb::sim::session::can_pace_vehicle_substep( paced_step );
            const bool any_moving = has_pending_nearby_vehicle_motion( map_self, *u, vehicle_list );
            const bool more = can_pace && any_moving;
            if( more ) {
                ++map_self.cache_state().last_veh_substep_attempts;
            }
            if( more && ccb::sim::session::present_vehicle_substep( paced_step++, more ) ) {
                ++map_self.cache_state().last_veh_substep_paces;
                last_mid_redraw = std::chrono::steady_clock::now();
            } else if( count > 0 &&
                       std::chrono::steady_clock::now() - last_mid_redraw >= std::chrono::milliseconds( 40 ) ) {
                if( ccb::sim::session::on_sim_thread() ) {
                    ccb::sim::session::invalidate_main_ui();
                    if( ccb::sim::session::consume_key_interrupt_from_sim() ) {
                        handle_key_blocking_activity();
                    }
                } else {
                    ccb::sim::session::invalidate_main_ui();
                    ccb::sim::session::redraw_viewport();
                    handle_key_blocking_activity();
                }
                last_mid_redraw = std::chrono::steady_clock::now();
            }
        }
    }
    if( !advanced ) {
        ccb::domains::maps::clean_vehicle_parts( map_self, vehicle_list, /*only_listed_vehicles=*/false );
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
