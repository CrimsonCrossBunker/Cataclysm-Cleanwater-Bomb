#include "domains/vehicles/vehicle.h" // IWYU pragma: associated
#include "domains/vehicles/vehicle_control.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <vector>

#include "domains/systems/cata_utility.h"
#include "domains/character/character.h"
#include "domains/map/map.h"
#include "domains/systems/calendar.h"
#include "domains/systems/coordinates.h"
#include "domains/systems/debug.h"
#include "domains/systems/enums.h"
#include "domains/map/mapdata.h"
#include "domains/creatures/monster.h"
#include "domains/systems/options.h"
#include "domains/systems/rng.h"
#include "domains/systems/safe_reference.h"
#include "domains/systems/translations.h"
#include "domains/systems/type_id.h"
#include "domains/systems/units.h"
#include "domains/systems/units_utility.h"
#include "domains/vehicles/veh_type.h"
#include "domains/map/map_vehicle_ops.h"
#include "domains/map/map_vision_ops.h"
#include "domains/vehicles/vehicle_collision.h"
#include "domains/vehicles/vehicle_fuel_solver.h"
#include "domains/vehicles/vehicle_kinematics.h"
#include "domains/vehicles/vehicle_rails.h"
#include "domains/vehicles/vehicle_power_grid_solver.h"
#include "sim/world/world_runtime.h"

static const efftype_id effect_harnessed( "harnessed" );

static const itype_id fuel_type_animal( "animal" );
static const itype_id fuel_type_battery( "battery" );
static const itype_id fuel_type_muscle( "muscle" );

// miles per hour to vehicle 100ths of miles per hour
static const int mi_to_vmi = 100;
// meters per second to miles per hour
static const float mps_to_miph = 2.23694f;

// convert m/s to vehicle 100ths of a mile per hour
int mps_to_vmiph( double mps )
{
    return mps * mps_to_miph * mi_to_vmi;
}

// convert vehicle 100ths of a mile per hour to m/s
double vmiph_to_mps( int vmiph )
{
    return vmiph / mps_to_miph / mi_to_vmi;
}

int cmps_to_vmiph( int cmps )
{
    return cmps * mps_to_miph;
}

int vmiph_to_cmps( int vmiph )
{
    return vmiph / mps_to_miph;
}

int ccb::domains::vehicles::kinematics::slowdown( const vehicle &veh_self,  map &here,
        int at_velocity )
{
    double mps = vmiph_to_mps( std::abs( at_velocity ) );

    // slowdown due to air resistance is proportional to square of speed
    double f_total_drag = ccb::domains::vehicles::kinematics::coeff_air_drag( veh_self ) * mps * mps;
    if( veh_self.is_watercraft() ) {
        // same with water resistance
        f_total_drag += ccb::domains::vehicles::kinematics::coeff_water_drag( veh_self,  here ) * mps * mps;
    } else if( !veh_self.is_falling && !veh_self.is_flying ) {
        double f_rolling_drag = ccb::domains::vehicles::kinematics::coeff_rolling_drag( veh_self,
                                here ) * ( ::vehicles::rolling_constant_to_variable +
                                           mps );
        if( ccb::domains::vehicles::rails::is_on_rails( here, veh_self ) ) {
            // vehicles on rails don't skid
            f_total_drag += f_rolling_drag;
        } else {
            // increase rolling resistance by up to 25x if the vehicle is skidding at right angle to facing
            const double skid_factor = 1.0 + 24.0 * std::abs( units::sin( veh_self.face.dir() -
                                       veh_self.move.dir() ) );
            f_total_drag += f_rolling_drag * skid_factor;
        }
    }
    // check mass to make sure it's not 0 which happens for some reason
    double accel_slowdown = veh_self.total_mass( here ).value() > 0 ? f_total_drag / to_kilogram(
                                veh_self.total_mass(
                                    here ) ) : 0;
    // converting m/s^2 to vmiph/s
    int slowdown = mps_to_vmiph( accel_slowdown );
    if( veh_self.is_towing() ) {
        vehicle *other_veh = veh_self.tow_data.get_towed();
        if( other_veh ) {
            slowdown += ccb::domains::vehicles::kinematics::slowdown( *( other_veh ),  here,  at_velocity );
        }
    }
    if( slowdown < 0 ) {
        debugmsg( "vehicle %s has negative drag slowdown %d\n", veh_self.name, slowdown );
    }
    add_msg_debug( debugmode::DF_VEHICLE_MOVE,
                   "%s at %d vimph, f_drag %3.2f, drag accel %d vmiph - extra drag %d",
                   veh_self.name, at_velocity, f_total_drag, slowdown,
                   units::to_watt( ccb::domains::vehicles::kinematics::static_drag( veh_self ) ) );
    // plows slow rolling vehicles, but not falling or floating vehicles
    if( !( veh_self.is_falling || ( veh_self.is_watercraft() && veh_self.can_float( here ) ) ||
           veh_self.is_flying ) ) {
        slowdown -= units::to_watt( ccb::domains::vehicles::kinematics::static_drag( veh_self ) );
    }

    return std::max( 1, slowdown );
}

namespace
{

bool can_vehicle_thrust_on_surface( vehicle &veh_self, map &here,
                                    Character *operator_character, int z )
{
    // No need to change velocity if there are no wheels
    if( ( veh_self.is_watercraft() && veh_self.can_float( here ) ) ||
        ( ccb::domains::vehicles::kinematics::is_aircraft( veh_self,  here ) && ( z != 0 ||
                veh_self.is_flying ) ) ) {
        return true;
    }
    if( veh_self.in_deep_water && !veh_self.can_float( here ) ) {
        veh_self.stop( here );
        if( operator_character ) {
            operator_character->add_msg_if_player( _( "The %s is too leaky!" ), veh_self.name );
        }
        return false;
    }
    if( !ccb::domains::vehicles::kinematics::valid_wheel_config( veh_self,  here ) && z == 0 ) {
        veh_self.stop( here );
        if( operator_character ) {
            operator_character->add_msg_if_player( _( "The %s doesn't have enough wheels to move!" ),
                                                   veh_self.name );
        }
        return false;
    }
    return true;
}

int compute_thrust_load_and_vel_inc( vehicle &veh_self, map &here, int thd, int z,
                                     int accel, int max_vel, bool &thrusting, int &vel_inc )
{
    const int max_brake = !veh_self.wheelcache.empty() && !veh_self.is_flying &&
                          !veh_self.is_watercraft() ?
                          mps_to_vmiph( 9.81 * veh_self.tire_grip( here, false ) ) : 2000;
    //pos or neg if accelerator or brake
    vel_inc = ( accel + ( thrusting ? 0 : max_brake ) ) * thd;
    // Reverse is only 60% acceleration, unless an electric motor is in use
    if( thd == -1 && thrusting &&
        !ccb::domains::vehicles::fuel::has_engine_type( veh_self,  fuel_type_battery, true ) ) {
        vel_inc = .6 * vel_inc;
    }
    if( thrusting && veh_self.uses_road_transmission() ) {
        const vpslot_transmission &box = veh_self.transmission();
        const double ratio = ( thd < 0 ? box.reverse_ratio : box.type == "CVT" ? box.cvt_min_ratio :
                               box.ratios[std::clamp( veh_self.transmission_gear, 1,
                                                      static_cast<int>( box.ratios.size() ) ) - 1] ) *
                             box.final_drive;
        int limit = max_vel;
        for( const vpart_reference &vp : veh_self.get_avail_parts( "ENGINE" ) ) {
            if( ccb::domains::vehicles::fuel::is_engine_on( veh_self, vp.part() ) &&
                ccb::domains::vehicles::fuel::is_engine_type_combustion( veh_self, vp.part() ) ) {
                limit = std::min( limit, mps_to_vmiph( veh_self.engine_redline( vp.part() ) *
                                                       2.0 * M_PI * veh_self.driven_wheel_radius() /
                                                       ( 60.0 * ratio ) ) );
            }
        }
        vel_inc = thd > 0
                  ? std::min( vel_inc, std::max( 0, limit - veh_self.velocity ) )
                  : std::max( vel_inc, std::min( 0, -limit - veh_self.velocity ) );
    }

    int load;
    if( accel != 0 ) {
        int effective_cruise = veh_self.cruise_velocity > 0
                               ? std::min( veh_self.cruise_velocity, max_vel )
                               : std::max( veh_self.cruise_velocity, -max_vel );
        vel_inc = thd > 0
                  ? std::min( vel_inc, effective_cruise - veh_self.velocity )
                  : std::max( vel_inc, effective_cruise - veh_self.velocity );
        load = thrusting ? 1000 * std::abs( vel_inc ) / accel :
               1000 * std::max( 0, std::abs( vel_inc ) - max_brake ) / accel;
    } else {
        load = ( thrusting ? 1000 : 0 );
    }
    if( ccb::domains::vehicles::kinematics::is_aircraft( veh_self,  here ) && ( z > 0 ||
            veh_self.is_flying_in_air() ) ) {
        if( veh_self.is_rotorcraft( here ) ) {
            load = std::max( load, z > 0 ? 300 : 150 );
        }
        thrusting = true;
    }
    if( thrusting && z != 0 && ( veh_self.is_airship( here ) || veh_self.engine_on ) ) {
        veh_self.requested_z_change = z;
    }
    if( thrusting && veh_self.engine_on && veh_self.uses_road_transmission() ) {
        const double available = units::to_watt( veh_self.wheel_power( here ) );
        if( available > 0 ) {
            const double road_load = veh_self.propulsion_power_w( here,
                                     std::abs( vmiph_to_mps( veh_self.velocity ) ), false, false ) / available;
            load = std::max( load, static_cast<int>( std::clamp( road_load, 0.0, 1.0 ) * 1000 ) );
        }
    }
    veh_self.engine_load = thrusting ? std::clamp( load / 1000.0, 0.0, 1.0 ) : 0.0;
    return load;
}

bool check_road_drivetrain_for_thrust( vehicle &veh_self, map &here, Character *operator_character,
                                       int thd, bool thrusting, int accel, float traction )
{
    const int gearbox = veh_self.transmission_part();
    if( thrusting && veh_self.engine_on && veh_self.uses_road_transmission() &&
        ( ( gearbox < 0 && veh_self.tags.count( "TRANSMISSION_REQUIRED" ) ) ||
          ( gearbox >= 0 && !veh_self.part( gearbox ).is_available() ) ) ) {
        if( operator_character ) {
            operator_character->add_msg_if_player( m_warning,
                                                   _( "The %s cannot drive with a missing or broken transmission." ),
                                                   veh_self.name );
        }
        veh_self.cruise_velocity = 0;
        return false;
    }
    if( veh_self.uses_road_transmission() && veh_self.transmission_gear == 0 && thrusting ) {
        return false;
    }
    if( thrusting && veh_self.engine_on && veh_self.tags.count( "DRIVELINE_REQUIRED" ) &&
        veh_self.driven_wheels().empty() ) {
        if( operator_character ) {
            const ccb::domains::vehicles::drivetrain::driveline_status st =
                ccb::domains::vehicles::drivetrain::diagnose_driveline( veh_self );
            if( !st.disconnect_reason.empty() ) {
                operator_character->add_msg_if_player( m_warning,
                                                       _( "The driveline is disconnected: %s." ),
                                                       st.disconnect_reason );
            } else {
                operator_character->add_msg_if_player( m_warning,
                                                       _( "The driveline is disconnected.  Check the axle differentials, propeller shaft and transfer case." ) );
            }
        }
        veh_self.cruise_velocity = 0;
        return false;
    }
    if( thrusting && veh_self.engine_on && veh_self.uses_road_transmission() &&
        !veh_self.has_gear_selector() && operator_character &&
        calendar::once_every( here.world(), 10_seconds ) ) {
        operator_character->add_msg_if_player( m_warning,
                                               _( "The gear selector is missing or broken; the transmission cannot change gear." ) );
    }
    if( thrusting && veh_self.engine_on && veh_self.uses_road_transmission() &&
        veh_self.transmission().type == "MT" && !veh_self.is_autodriving &&
        veh_self.transmission_gear > 1 && thd > 0 && veh_self.velocity >= 0 &&
        vmiph_to_mps( veh_self.velocity ) < 2.5 && accel > 0 &&
        !ccb::domains::vehicles::fuel::has_engine_type( veh_self, fuel_type_battery, true ) ) {
        const vpslot_transmission &box = veh_self.transmission();
        const double ratio = box.ratios[veh_self.transmission_gear - 1];
        const double coupled_rpm = vmiph_to_mps( veh_self.velocity ) * 60.0 * ratio * box.final_drive /
                                   ( 2.0 * M_PI * veh_self.driven_wheel_radius() );
        double lugging = 0;
        for( const int p : veh_self.engines ) {
            const vehicle_part &vp = veh_self.part( p );
            if( ccb::domains::vehicles::fuel::is_engine_on( veh_self, vp ) &&
                ccb::domains::vehicles::fuel::is_engine_type_combustion( veh_self, vp ) ) {
                lugging = std::max( lugging, std::clamp( 1.0 - coupled_rpm /
                                    ( vp.info().engine_info->idle_rpm * 0.9 ), 0.0, 1.0 ) );
            }
        }
        const double gearing_loss = 1.0 - ratio / box.ratios.front();
        const double launch_load = std::clamp( static_cast<double>( mps_to_vmiph( 1.0 ) ) *
                                               traction / accel, 0.1, 1.0 );
        if( ccb::sim::random::ratio( here.world(),
                                     lugging * gearing_loss * launch_load * std::clamp( traction, 0.0f, 1.0f ), 1.0 ) ) {
            if( operator_character ) {
                operator_character->add_msg_if_player( m_warning,
                                                       _( "The %s's engine shudders and stalls: gear %d is too high to pull away.  "
                                                               "Select a lower gear and restart the engine." ),
                                                       veh_self.name, veh_self.transmission_gear );
            }
            veh_self.engine_load = 0;
            veh_self.cruise_velocity = 0;
            veh_self.stop_engines( here );
            return false;
        }
    }
    return true;
}

bool consume_thrust_engine_resources( vehicle &veh_self, map &here,
                                      Character *operator_character,
                                      const safe_reference<vehicle> &lifetime,
                                      int z, int accel, float traction, int &load )
{
    //abort if engines not operational
    if( ccb::domains::vehicles::kinematics::total_power( veh_self,  here ) <= 0_W ||
        !veh_self.engine_on || ( z == 0 && accel == 0 ) ) {
        if( operator_character && !ccb::domains::vehicles::kinematics::is_aircraft( veh_self,  here ) ) {
            if( ccb::domains::vehicles::kinematics::total_power( veh_self,  here, false ) <= 0_W ) {
                operator_character->add_msg_if_player( m_info, _( "The %s doesn't have an engine!" ),
                                                       veh_self.name );
            } else if( ccb::domains::vehicles::fuel::has_engine_type( veh_self,  fuel_type_muscle, true ) ) {
                operator_character->add_msg_if_player( m_info, _( "The %s's mechanism is out of reach!" ),
                                                       veh_self.name );
            } else if( !veh_self.engine_on ) {
                operator_character->add_msg_if_player( _( "The %s's engine isn't on!" ), veh_self.name );
            } else if( traction < 0.01f ) {
                operator_character->add_msg_if_player( _( "The %s is stuck." ), veh_self.name );
            } else {
                operator_character->add_msg_if_player( _( "The %s's engine emits a sneezing sound." ),
                                                       veh_self.name );
            }
        }
        veh_self.cruise_velocity = 0;
        return false;
    }
    // helicopters improve efficiency the closer they get to 50-70 knots
    // then it drops off as they go over that.
    // see https://i.stack.imgur.com/0zIO7.jpg
    if( veh_self.is_rotorcraft( here ) && veh_self.is_flying_in_air() ) {
        const int velocity_kt = veh_self.velocity * 0.01;
        int value;
        if( velocity_kt < 70 ) {
            value = 49 * std::pow( velocity_kt, 3 ) -
                    4118 * std::pow( velocity_kt, 2 ) - 76512 * velocity_kt + 18458000;
        } else {
            value = 1864 * std::pow( velocity_kt, 2 ) - 272190 * velocity_kt + 19473000;
        }
        value *= 0.0001;
        load = std::max( 200, std::min( 1000, ( ( value / 2 ) + 100 ) ) );
    }
    //make noise and consume fuel
    ccb::domains::vehicles::fuel::noise_and_smoke( veh_self,  here, load + veh_self.alternator_load );
    ccb::domains::vehicles::collision::check_flats_do_rim_damage_or_sounds( veh_self,  here );
    ccb::domains::vehicles::fuel::consume_fuel( veh_self,  here, load + veh_self.alternator_load,
            false );
    if( !lifetime ) {
        return false;
    }
    // Non-road engines retain their existing strain model.
    const int strn = static_cast<int>( ccb::domains::vehicles::kinematics::strain( veh_self,
                                       here ) * ccb::domains::vehicles::kinematics::strain( veh_self,  here ) * 100 );
    for( const int p : veh_self.engines ) {
        if( !veh_self.uses_road_transmission() ) {
            ccb::domains::vehicles::fuel::do_engine_damage( veh_self,  here, veh_self.parts[p], strn );
        }
    }
    return true;
}

void damage_overdriven_animal_harnesses( vehicle &veh_self, map &here )
{
    // If you are going faster than the animal can handle, harness is damaged
    // Animal may come free ( and possibly hit by vehicle )
    for( size_t e = 0; e < veh_self.parts.size(); e++ ) {
        vehicle_part &vp = veh_self.parts[e];
        if( vp.info().fuel_type == fuel_type_animal && veh_self.engines.size() != 1 ) {
            monster *mon = veh_self.get_monster( here, e );
            if( mon != nullptr && mon->has_effect( effect_harnessed ) ) {
                if( veh_self.velocity > mon->get_speed() * 12 ) {
                    if( Character *operator_character = vehicle_operator( veh_self, here ) ) {
                        operator_character->add_msg_if_player( m_bad,
                                                               _( "Your %s is not fast enough to keep up with the %s" ), mon->get_name(), veh_self.name );
                    }
                    int dmg = ccb::sim::random::range( here.world(),  0, 10 );
                    ccb::domains::vehicles::collision::damage_direct( veh_self,  here, vp, dmg );
                }
            }
        }
    }
}

void apply_thick_ice_skid_check( vehicle &veh_self, map &here )
{
    if( veh_self.skidding || veh_self.wheelcache.empty() ) {
        return;
    }
    int thick_ice_wheels = 0;
    for( const int wheel_idx : veh_self.wheelcache ) {
        const vehicle_part &wp = veh_self.part( wheel_idx );
        const tripoint_bub_ms pwp = veh_self.bub_part_pos( here, wp );
        if( here.ter( pwp ).obj().has_flag( ter_furn_flag::TFLAG_THICK_ICE ) ) {
            thick_ice_wheels++;
        }
    }
    if( thick_ice_wheels > 0 &&
        ( ccb::sim::random::chance( here.world(), 4 ) || std::abs( veh_self.velocity ) > 1000 ) ) {
        veh_self.skidding = true;
    }
}

void handle_zero_accel_thrust( vehicle &veh_self, map &here, Character *operator_character, int z )
{
    if( veh_self.uses_road_transmission() && veh_self.engine_on &&
        ccb::domains::vehicles::kinematics::total_power( veh_self, here ) > 0_W &&
        ( veh_self.transmission_part() < 0 ||
          veh_self.part( veh_self.transmission_part() ).is_available() ) ) {
        return;
    }
    if( z != 0 && veh_self.is_airship( here ) ) {
        // buoyant craft can still change altitude without engine power;
        // rotorcraft must not bypass engine-on checks this way
        veh_self.requested_z_change = z;
        return;
    } else if( veh_self.is_airship( here ) ) {
        return;
    }
    if( z != 0 && ccb::domains::vehicles::kinematics::is_aircraft( veh_self, here ) &&
        veh_self.engine_on &&
        ccb::domains::vehicles::kinematics::total_power( veh_self, here ) > 0_W ) {
        return;
    }
    if( operator_character ) {
        if( ccb::domains::vehicles::fuel::has_engine_type( veh_self, fuel_type_muscle, true ) ) {
            operator_character->add_msg_if_player( _( "The %s is too heavy to move!" ), veh_self.name );
        } else {
            operator_character->add_msg_if_player(
                n_gettext( "The %s is too heavy for its engine!",
                           "The %s is too heavy for its engines!", veh_self.engines.size() ),
                veh_self.name );
        }
    }
}

} // namespace

void ccb::domains::vehicles::kinematics::thrust( vehicle &veh_self,  map &here, int thd, int z )
{
    //if vehicle is stopped, set target direction to forward.
    //ensure it is not skidding. Set turns used to 0.
    if( !veh_self.is_moving() && z == 0 ) {
        veh_self.turn_dir = veh_self.face.dir();
        veh_self.stop( here );
    }
    const safe_reference<vehicle> lifetime = veh_self.get_safe_reference();
    Character *operator_character = vehicle_operator( veh_self, here );
    if( !can_vehicle_thrust_on_surface( veh_self, here, operator_character, z ) ) {
        return;
    }
    // Accelerate (true) or brake (false)
    bool thrusting = true;
    if( veh_self.velocity ) {
        int sgn = ( veh_self.velocity < 0 ) ? -1 : 1;
        thrusting = ( sgn == thd );
    }

    // TODO: Pass this as an argument to avoid recalculating
    float traction = ( ccb::domains::vehicles::kinematics::is_aircraft( veh_self, here ) &&
                       ( z != 0 || veh_self.is_flying ) )
                     ? 1.0f
                     : ccb::domains::vehicles::kinematics::k_traction( veh_self,  here,
                             ccb::domains::maps::vehicle_wheel_traction( here,  veh_self ) );

    apply_thick_ice_skid_check( veh_self, here );

    if( thrusting ) {
        ccb::domains::vehicles::power_grid::smart_controller_handle_turn( veh_self,  here, traction );
    }

    veh_self.update_transmission( here, thrusting );
    int accel = ( ccb::domains::vehicles::kinematics::is_aircraft( veh_self, here ) &&
                  ( z != 0 || veh_self.is_flying )
                  ? ccb::domains::vehicles::kinematics::rotor_acceleration( veh_self, here, true,
                          std::abs( veh_self.velocity ) )
                  : ccb::domains::vehicles::kinematics::current_acceleration( veh_self, here ) ) * traction;
    if( !check_road_drivetrain_for_thrust( veh_self, here, operator_character, thd, thrusting, accel,
                                           traction ) ) {
        return;
    }
    // A balloon craft can glide on its buoyancy: without propellers or rotors
    // the engine cannot provide horizontal thrust, even though it stays aloft.
    if( veh_self.is_flying && veh_self.has_part( "BALLOON" ) &&
        !( veh_self.has_part( "PROPELLER" ) || veh_self.has_part( "ROTOR" ) ) ) {
        accel = 0;
    }
    if( accel < 200 && veh_self.velocity > 0 && veh_self.is_towing() ) {
        if( operator_character ) {
            operator_character->add_msg_if_player( _( "The %s struggles to pull the %s on this surface!" ),
                                                   veh_self.name,
                                                   veh_self.tow_data.get_towed()->name );
        }
        return;
    }
    if( thrusting && accel == 0 ) {
        handle_zero_accel_thrust( veh_self, here, operator_character, z );
        return;
    }
    const int max_vel = traction * veh_self.max_velocity( here );
    int vel_inc = 0;
    int load = compute_thrust_load_and_vel_inc( veh_self, here, thd, z, accel, max_vel,
               thrusting, vel_inc );

    // only consume resources if engine accelerating
    if( load >= 1 && thrusting ) {
        if( !consume_thrust_engine_resources( veh_self, here, operator_character, lifetime,
                                              z, accel, traction, load ) ) {
            return;
        }
    }

    //wheels aren't facing the right way to change velocity properly
    //lower down, since engines should be getting damaged anyway
    if( veh_self.skidding ) {
        return;
    }

    //change vehicles velocity
    if( ( veh_self.velocity > 0 && veh_self.velocity + vel_inc < 0 ) || ( veh_self.velocity < 0 &&
            veh_self.velocity + vel_inc > 0 ) ) {
        //velocity within braking distance of 0
        veh_self.stop( here );
    } else {
        // Increase velocity up to max_vel or min_vel, but not above.
        const int min_vel = veh_self.max_reverse_velocity( here );
        if( vel_inc > 0 ) {
            // Don't allow braking by accelerating (could happen with damaged engines)
            veh_self.velocity = std::max( veh_self.velocity, std::min( veh_self.velocity + vel_inc, max_vel ) );
        } else {
            veh_self.velocity = std::min( veh_self.velocity, std::max( veh_self.velocity + vel_inc, min_vel ) );
        }
    }
    damage_overdriven_animal_harnesses( veh_self, here );
}

void ccb::domains::vehicles::kinematics::cruise_thrust( vehicle &veh_self,  map &here, int amount )
{
    if( amount == 0 ) {
        return;
    }
    int safe_vel = veh_self.safe_velocity( here );
    int max_vel = veh_self.autopilot_on ? veh_self.safe_velocity( here ) : veh_self.max_velocity(
                      here );
    int max_rev_vel = veh_self.max_reverse_velocity( here );

    //if the safe velocity is between the cruise velocity and its next value, set to safe velocity
    if( ( veh_self.cruise_velocity < safe_vel && safe_vel < ( veh_self.cruise_velocity + amount ) ) ||
        ( veh_self.cruise_velocity > safe_vel && safe_vel > ( veh_self.cruise_velocity + amount ) ) ) {
        veh_self.cruise_velocity = safe_vel;
    } else {
        if( amount < 0 && ( veh_self.cruise_velocity == safe_vel ||
                            veh_self.cruise_velocity == max_vel ) ) {
            // If coming down from safe_velocity or max_velocity decrease by one so
            // the rounding below will drop velocity to a multiple of amount.
            veh_self.cruise_velocity += -1;
        } else if( amount > 0 && veh_self.cruise_velocity == max_rev_vel ) {
            // If increasing from max_rev_vel, do the opposite.
            veh_self.cruise_velocity += 1;
        } else {
            // Otherwise just add the amount.
            veh_self.cruise_velocity += amount;
        }
        // Integer round to lowest multiple of amount.
        // The result is always equal to the original or closer to zero,
        // even if negative
        veh_self.cruise_velocity = ( veh_self.cruise_velocity / std::abs( amount ) ) * std::abs( amount );
    }
    // Can't have a cruise speed faster than max speed
    // or reverse speed faster than max reverse speed.
    if( veh_self.cruise_velocity > max_vel ) {
        veh_self.cruise_velocity = max_vel;
    } else if( veh_self.cruise_velocity < max_rev_vel ) {
        veh_self.cruise_velocity = max_rev_vel;
    }
}

void ccb::domains::vehicles::kinematics::turn( vehicle &veh_self,  units::angle deg )
{
    veh_self.turning_arc.reset();
    if( deg == 0_degrees ) {
        return;
    }
    if( veh_self.velocity < 0 &&
        !options_manager::get_option<bool>( veh_self.world() != nullptr ? veh_self.world()->options() :
                                            nullptr, "REVERSE_STEERING" ) ) {
        deg = -deg;
    }
    veh_self.last_turn = deg;
    veh_self.turn_dir = normalize( veh_self.turn_dir + deg );
    // quick rounding the turn dir to a multiple of 15
    veh_self.turn_dir = round_to_multiple_of( veh_self.turn_dir, ::vehicles::steer_increment );
}

void vehicle::stop( map &here )
{
    const bool was_moving = velocity != 0 || skidding || turning_arc.has_value() ||
                            move.dir() != face.dir();
    turning_arc.reset();
    velocity = 0;
    skidding = false;
    move = face;
    last_turn = 0_degrees;
    of_turn_carry = 0;
    if( !was_moving ) {
        return;
    }
    for( const tripoint_abs_ms &p : get_points() ) {
        if( here.inbounds( p ) ) {
            ccb::domains::maps::memory_cache_dec_set_dirty( here,  here.get_bub( p ), true );
        }
    }
}
