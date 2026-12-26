#include "map_internal.h"

#include <cstddef>
#include <map>
#include <set>
#include <vector>

#include "domains/character/character.h"
#include "domains/game/world_ops.h"
#include "domains/systems/messages.h"
#include "domains/systems/rng.h"
#include "domains/vehicles/vehicle.h"
#include "domains/vehicles/vehicle_autopilot_planner.h"
#include "domains/vehicles/vehicle_collision.h"
#include "domains/vehicles/vehicle_kinematics.h"
#include "domains/vehicles/vehicle_topology_ops.h"
#include "domains/vehicles/vehicle_types.h"
#include "sim/session/viewport_presentation_port.h"
#include "sim/world/world_runtime.h"

static const damage_type_id damage_bash( "bash" );
static const ter_str_id ter_t_dirt( "t_dirt" );
static const ter_str_id ter_t_grass( "t_grass" );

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
        !player_character->in_sleep_state() &&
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
