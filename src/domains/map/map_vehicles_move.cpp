#include "map_internal.h"

#include <chrono>

#include "sim/world/world_session_hooks.h"
#include "sim/session/viewport_presentation_port.h"
#include "domains/systems/event_bus.h"
#include "sim/vehicles/vehicle_ops.h"
#include "sim/world/world_mutation_log.h"
#include "domains/vehicles/vehicle_autopilot_planner.h"
#include "domains/vehicles/vehicle_collision.h"
#include "domains/vehicles/vehicle_fuel_solver.h"
#include "domains/vehicles/vehicle_kinematics.h"
#include "domains/vehicles/vehicle_power_grid_solver.h"
#include "domains/vehicles/vehicle_topology_ops.h"
#include "domains/worldgen/north_america_elevation.h"
#include "sim/world/world_runtime.h"

#include "domains/game/world_ops.h"
#include "domains/systems/messages.h"
#include "domains/systems/rng.h"
#include "domains/character/character.h"
#include "domains/vehicles/vehicle.h"
static const damage_type_id damage_bash( "bash" );
static const ter_str_id ter_t_dirt( "t_dirt" );
static const ter_str_id ter_t_grass( "t_grass" );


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
        if( !step_log.empty() && map_self.world() != nullptr && map_self.world()->events() != nullptr ) {
            map_self.world()->events()->publish_mutation_log( step_log );
        }
        if( map_self.world() != nullptr && map_self.world()->mp_hooks() != nullptr ) {
            map_self.world()->mp_hooks()->host_broadcast_vehicle_step( *map_self.world() );
        }
        Character *const u =
            map_self.world() != nullptr ? map_self.world()->primary_character() : nullptr;
        if( !advanced && u != nullptr && !u->mind().activity ) {
            const bool more = std::any_of( vehicle_list.begin(), vehicle_list.end(),
                                           [&]( const safe_reference<vehicle> &cand ) {
                const vehicle *const v = cand.get();
                return v != nullptr && v->of_turn > 0.0f &&
                       ( u->body_state().in_vehicle ||
                         rl_dist( u->pos_bub( map_self ), v->pos_bub( map_self ) ) <= 70 );
            } );
            if( ccb::sim::session::present_vehicle_substep( paced_step++, more ) ) {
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


// TODO: Make reality bubble independent.
static bool sees_veh( const Creature &c, vehicle &veh, bool force_recalc )
{
    if( c.world() == nullptr || c.world()->active_map_context() == nullptr ) {
        return false;
    }
    const map &here = c.world()->current_map();

    const std::set<tripoint_abs_ms> &veh_points = veh.get_points( force_recalc );
    return std::any_of( veh_points.begin(), veh_points.end(), [&c,
            &here]( const tripoint_abs_ms & pt ) {
        return c.sees( here, here.get_bub( pt ) );
    } );
}


namespace
{

bool resolve_vehicle_move_collisions( map &map_self, vehicle &veh, const tripoint_rel_ms &dp1,
                                      bool vertical, int velocity_before, int &impulse,
                                      bool cleared_flight_path, bool &had_collisions )
{
    const int &coll_velocity = vertical ? veh.vertical_velocity : veh.velocity;
    std::vector<veh_collision> collisions;
    bool veh_veh_coll_flag = false;
    // Try to collide multiple times
    size_t collision_attempts = 10;
    do {
        collisions.clear();
        if( !cleared_flight_path ) {
            ccb::domains::vehicles::collision::collision( veh, map_self, collisions, dp1, false );
        }
        ccb::sim::WorldRuntime *const rt = map_self.world();
        if( rt != nullptr && rt->mp_hooks() != nullptr &&
            rt->mp_hooks()->is_hosting( *rt ) && !collisions.empty() ) {
            for( const veh_collision &c : collisions ) {
                rt->mp_hooks()->mp_log( "[veh-coll] veh=" + veh.name +
                                        " type=" + std::to_string( static_cast<int>( c.type ) ) +
                                        " imp=" + std::to_string( c.imp ) +
                                        " target=" + c.target_name +
                                        " dp=" + std::to_string( dp1.x() ) + "," + std::to_string( dp1.y() ) );
            }
        }

        // Vehicle collisions
        std::map<vehicle *, std::vector<veh_collision> > veh_collisions;
        for( veh_collision &coll : collisions ) {
            if( coll.type != veh_coll_veh ) {
                continue;
            }
            vehicle *other_veh = static_cast<vehicle *>( coll.target );
            if( other_veh != nullptr && ( veh.is_subtile() || other_veh->is_subtile() ) &&
                !veh.subtile_overlaps_vehicle( *other_veh, dp1, map_self ) ) {
                continue;
            }

            veh_veh_coll_flag = true;
            // Only collide with each vehicle once
            veh_collisions[other_veh].push_back( coll );
        }

        for( auto &pair : veh_collisions ) {
            impulse += ccb::domains::maps::vehicle_vehicle_collision( map_self, veh, *pair.first, pair.second );
        }

        // Non-vehicle collisions
        for( const veh_collision &coll : collisions ) {
            if( coll.type == veh_coll_veh ) {
                continue;
            }
            int part_num = veh.get_non_fake_part( coll.part );

            const point_rel_ms &collision_point = veh.part( coll.part ).mount;
            const int coll_dmg = coll.imp;

            // Shock damage, if the target part is a rotor treat as an aimed hit.
            // don't try to deal damage to invalid part (probably removed or destroyed)
            if( part_num != -1 ) {
                if( veh.part( part_num ).info().has_flag( VPFLAG_ROTOR ) ) {
                    ccb::domains::vehicles::collision::damage( veh, map_self, part_num, coll_dmg, damage_bash, true );
                } else {
                    impulse += coll_dmg;
                    ccb::domains::vehicles::collision::damage( veh, map_self, part_num, coll_dmg, damage_bash );
                    ccb::domains::vehicles::collision::damage_all( veh, map_self, coll_dmg / 2, coll_dmg, damage_bash,
                            collision_point );
                }
            }
        }

        // prevent vehicle bouncing after the first collision
        if( vertical && velocity_before < 0 && coll_velocity > 0 ) {
            veh.vertical_velocity = 0; // also affects `coll_velocity` and thus exits the loop
        }

    } while( collision_attempts-- > 0 && coll_velocity != 0 &&
             sgn( coll_velocity ) == sgn( velocity_before ) &&
             !collisions.empty() && !veh_veh_coll_flag );

    had_collisions = !collisions.empty();
    return veh_veh_coll_flag;
}

void churn_ground_and_decay_turn( map &map_self, vehicle &veh, const tripoint_rel_ms &dp,
                                  bool vertical )
{
    if( !vertical && !ccb::domains::vehicles::kinematics::valid_wheel_config( veh, map_self ) &&
        !( veh.is_watercraft() && veh.can_float( map_self ) ) &&
        !veh.is_flying_in_air() && dp.z() == 0 ) {
        veh.velocity -= std::clamp( veh.velocity, -2000, 2000 );
        for( const tripoint_abs_ms &p : veh.get_points() ) {
            const tripoint_bub_ms pos = map_self.get_bub( p );
            const ter_id &pter = map_self.ter( pos );
            const ter_id base = north_america::canonical_soil( pter );
            if( base == ter_t_grass || base == ter_t_dirt ) {
                map_self.ter_set( pos, north_america::tilled_soil( pter ) );
            }
        }
    }
    const units::angle last_turn_dec = 1_degrees;
    if( veh.last_turn < 0_degrees ) {
        veh.last_turn = std::min( 0_degrees, veh.last_turn + last_turn_dec );
    } else if( veh.last_turn > 0_degrees ) {
        veh.last_turn = std::max( 0_degrees, veh.last_turn - last_turn_dec );
    }
}

void apply_vehicle_wheel_ground_effects( map &map_self, vehicle &veh )
{
    const auto wheel_indices = veh.wheelcache; // Don't use a reference here, it causes a crash.

    // Values to deal with crushing items.
    // The math needs to be floating-point to work, so the values might as well be.
    const float vehicle_grounded_wheel_area = static_cast<int>(
            ccb::domains::maps::vehicle_wheel_traction( map_self, veh, true ) );
    const float weight_to_damage_factor = 0.05f; // Nobody likes a magic number.
    const float vehicle_mass_kg = to_kilogram( veh.total_mass( map_self ) );
    const bool can_bump_on_rails = !veh.is_flying_in_air() && !veh.can_use_rails( map_self );
    bool bumped_on_rails = false;

    for( const int vp_wheel_idx : wheel_indices ) {
        vehicle_part &vp_wheel = veh.part( vp_wheel_idx );
        const tripoint_bub_ms wheel_p = veh.bub_part_pos( map_self, vp_wheel );
        const ter_t &wheel_terrain = map_self.ter( wheel_p ).obj();
        if( can_bump_on_rails && wheel_terrain.has_flag( ter_furn_flag::TFLAG_RAIL ) &&
            !wheel_terrain.has_flag( ter_furn_flag::TFLAG_NOCOLLIDE ) &&
            !wheel_terrain.has_flag( ter_furn_flag::TFLAG_NO_FLOOR ) &&
            !wheel_terrain.has_flag( ter_furn_flag::TFLAG_DEEP_WATER ) ) {
            bumped_on_rails = true;
        }
        if( ccb::sim::random::chance( map_self.world(),  2 ) &&
            ccb::domains::maps::displace_water( map_self, wheel_p ) ) {
            sounds::sound( map_self.world(), wheel_p, 4, sounds::sound_t::movement, _( "splash!" ),
                           false, "environment", "splash" );
        }
        ccb::domains::vehicles::collision::handle_trap( veh, &map_self, wheel_p, vp_wheel );
        if( map_self.has_items( wheel_p ) && !map_self.has_flag( ter_furn_flag::TFLAG_SEALED, wheel_p ) &&
            !map_self.has_flag( ter_furn_flag::TFLAG_DEEP_WATER, wheel_p ) ) {
            const int wheel_damage = vp_wheel.contact_area() / vehicle_grounded_wheel_area *
                                     vehicle_mass_kg * weight_to_damage_factor;
            ccb::domains::maps::smash_items( map_self, wheel_p, wheel_damage,
                                             string_format( _( "weight of %1$s" ), veh.disp_name() ),
                                             &vp_wheel, &veh );
        }
    }
    if( bumped_on_rails ) {
        sounds::sound( map_self.world(), veh.pos_bub( map_self ),
                       std::clamp( std::abs( veh.velocity ) / 400, 2, 12 ),
                       sounds::sound_t::movement, _( "thump-thump!" ) );
    }
}

units::angle handle_vehicle_move_impulse_and_turn( map &map_self, vehicle &veh,
        const tripoint_rel_ms &dp1, const bool vertical, const bool falling_step,
        const bool cleared_flight_path, const int velocity_before,
        const units::angle &facing_dir, bool &can_move )
{
    int impulse = 0;
    bool had_collisions = false;
    const bool veh_veh_coll_flag = resolve_vehicle_move_collisions(
                                       map_self, veh, dp1, vertical, velocity_before, impulse,
                                       cleared_flight_path, had_collisions );
    const int coll_velocity = vertical ? veh.vertical_velocity : veh.velocity;
    can_move = coll_velocity != 0 && sgn( coll_velocity ) == sgn( velocity_before );
    if( cleared_flight_path ||
        ( vertical && !falling_step &&
          ccb::domains::vehicles::kinematics::is_aircraft( veh, map_self ) ) ) {
        can_move = true;
    }
    if( falling_step && had_collisions && !veh_veh_coll_flag ) {
        // Damage can remove the blocker. Only advance if the entire downwards
        // move is now clear, including the floor directly underneath the craft.
        std::vector<veh_collision> remaining;
        if( !can_move ||
            ccb::domains::vehicles::collision::collision( veh, map_self, remaining, dp1, true ) ) {
            can_move = false;
            veh.vertical_velocity = 0;
        }
    }
    if( vertical ) {
        ccb::domains::vehicles::kinematics::check_falling_or_floating( veh );
    }
    units::angle coll_turn = 0_degrees;
    if( impulse > 0 ) {
        ccb::sim::session::snap_smooth_motion();
        coll_turn = ccb::domains::maps::shake_vehicle( map_self, veh, velocity_before, facing_dir );
        ccb::domains::vehicles::autopilot::stop_autodriving( veh );
        const int volume = std::min<int>( 100, std::sqrt( impulse ) );
        sounds::sound( map_self.world(), veh.pos_bub( map_self ), volume, sounds::sound_t::combat,
                       _( "crash!" ), false, "smash_success", "hit_vehicle" );
    }
    if( veh_veh_coll_flag ) {
        can_move = false;
        coll_turn = -1_degrees;
    }
    return coll_turn;
}

void finalize_vehicle_move( map &map_self, vehicle &veh, Character *player_character,
                            bool vertical, bool cleared_flight_path, bool can_move, bool seen )
{
    ccb::domains::vehicles::kinematics::check_falling_or_floating( veh );
    // If the PC is in the currently moved vehicle, adjust the
    //  view offset.
    if( player_character != nullptr && player_character->body_state().controlling_vehicle &&
        veh_pointer_or_null( map_self.veh_at( player_character->pos_bub() ) ) == &veh ) {
        if( ccb::sim::WorldRuntime *const rt =
                player_character->world() != nullptr ? player_character->world() : map_self.world() ) {
            ccb::domains::game::calc_driving_offset( *rt, &veh );
        }
        if( veh.skidding && can_move ) {
            // TODO: Make skid recovery in air hard
            ccb::domains::vehicles::kinematics::possibly_recover_from_skid( veh );
        }
    }
    // Now we're gonna handle traps we're standing on (if we're still moving).
    if( !vertical && can_move && !cleared_flight_path ) {
        apply_vehicle_wheel_ground_effects( map_self, veh );
    }
    if( veh.is_towing() ) {
        ccb::domains::vehicles::kinematics::do_towing_move( veh, map_self );
        // veh.do_towing_move() may cancel towing, so we need to recheck is_towing here
        if( veh.is_towing() &&
            ccb::domains::vehicles::kinematics::tow_cable_too_far( *veh.tow_data.get_towed() ) ) {
            ccb::sim::messages::push(
                player_character != nullptr ? player_character->world() : map_self.world(),
                m_info, _( "A towing cable snaps off of %s." ),
                veh.tow_data.get_towed()->disp_name() );
            ccb::domains::vehicles::kinematics::invalidate_towing( *veh.tow_data.get_towed(), map_self, true );
        }
    }
    // Mark UI dirty and poll interrupts once per vehicle step; actual present
    // happens at end of turn or on the 40ms safety throttle in move_vehicles().
    if( player_character != nullptr && !player_character->mind().activity &&
        ( seen || sees_veh( *player_character, veh, true ) ) ) {
        ccb::sim::session::invalidate_main_ui();
        handle_key_blocking_activity();
    }
}

} // namespace

vehicle *ccb::domains::maps::move_vehicle( map &map_self, vehicle &veh, const tripoint_rel_ms &dp,
        const tileray &facing, bool cleared_flight_path )
{
    if( dp == tripoint_rel_ms::zero ) {
        debugmsg( "Empty displacement vector" );
        return &veh;
    } else if( std::abs( dp.x() ) > 1 || std::abs( dp.y() ) > 1 || std::abs( dp.z() ) > 1 ) {
        debugmsg( "Invalid displacement vector: %d, %d, %d", dp.x(), dp.y(), dp.z() );
        return &veh;
    }
    // Split the movement into horizontal and vertical for easier processing
    if( !cleared_flight_path && dp.xy() != point_rel_ms::zero && dp.z() != 0 ) {
        vehicle *const new_pointer = ccb::domains::maps::move_vehicle( map_self, veh,
            tripoint_rel_ms( dp.xy(), 0 ), facing );
        if( !new_pointer ) {
            return nullptr;
        }

        const bool falling = dp.z() < 0 && new_pointer->vertical_velocity < 0;
        vehicle *const result = ccb::domains::maps::move_vehicle( map_self, *new_pointer,
            tripoint_rel_ms( 0, 0, dp.z() ), facing );
        if( !result ) {
            return nullptr;
        }

        if( !falling ) {
            result->is_falling = false;
        }
        return result;
    }
    const bool vertical = dp.z() != 0;
    // Ensured by the splitting above
    cata_assert( cleared_flight_path || vertical == ( dp.xy() == point_rel_ms::zero ) );

    const int target_z = dp.z() + veh.sm_pos.z();
    // limit vehicles to at most max_z() - 1; this mitigates getting to zlevel 10 easily
    // and causing `get_cache_ref( zlev + 1 );` call in map::build_sunlight_cache overflowing
    if( target_z < map_self.min_z() || target_z > map_self.max_z() - 1 ) {
        return &veh;
    }

    const units::angle next_dir = veh.skidding ? veh.turn_dir : facing.dir();
    const point_rel_ms next_pivot =
        ( veh.is_subtile() && next_dir == veh.pivot_rotation[0] )
        ? veh.pivot_anchor[0]
        : ccb::domains::vehicles::kinematics::pivot_point( veh, map_self );
    ccb::domains::vehicles::topology::precalc_mounts( veh, 1, next_dir, next_pivot );

    // cancel out any movement of the vehicle due only to a change in pivot
    const tripoint_rel_ms dp1 = dp - ccb::domains::vehicles::kinematics::pivot_displacement( veh );
    const int velocity_before = vertical ? veh.vertical_velocity : veh.velocity;
    if( velocity_before == 0 && !ccb::domains::vehicles::kinematics::is_aircraft( veh, map_self ) &&
        !veh.is_flying_in_air() ) {
        debugmsg( "%s tried to move %s with no velocity",
                  veh.name, vertical ? "vertically" : "horizontally" );
        return &veh;
    }

    const bool falling_step = dp.z() < 0 && velocity_before < 0 && !cleared_flight_path;
    bool can_move = false;
    const units::angle coll_turn = handle_vehicle_move_impulse_and_turn(
                                       map_self, veh, dp1, vertical, falling_step,
                                       cleared_flight_path, velocity_before, facing.dir(),
                                       can_move );
    if( coll_turn < 0_degrees ) {
        // Break here to let the hit vehicle move away
        return nullptr;
    }

    churn_ground_and_decay_turn( map_self, veh, dp, vertical );

    Character *const player_character = map_self.world() != nullptr ?
                                        map_self.world()->primary_character() : nullptr;
    const bool seen = player_character != nullptr && sees_veh( *player_character, veh, false );

    if( can_move || ( vertical && veh.is_falling && !falling_step ) ) {
        veh.face = veh.skidding ? tileray( veh.turn_dir ) : facing;
        veh.move = facing;
        if( coll_turn != 0_degrees ) {
            veh.skidding = true;
            ccb::domains::vehicles::kinematics::turn( veh, coll_turn );
        }
        const auto moving_vehicle = veh.get_safe_reference();
        const auto movement_context = map_self.get_context_reference();
        const tripoint_abs_ms movement_origin = veh.pos_abs();
        ccb::domains::vehicles::kinematics::on_move( veh, map_self );
        if( !movement_context || !moving_vehicle ) {
            return nullptr;
        }
        if( veh.pos_abs() != movement_origin ) {
            return &veh;
        }
        ccb::domains::maps::displace_vehicle( map_self, veh, dp1 );
        ccb::domains::maps::level_vehicle( map_self, veh );
    } else if( !vertical ) {
        veh.stop( map_self );
    }

    finalize_vehicle_move( map_self, veh, player_character, vertical, cleared_flight_path, can_move,
                           seen );
    return &veh;
}
