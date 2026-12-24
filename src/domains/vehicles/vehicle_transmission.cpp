#include "domains/vehicles/vehicle.h"
#include "domains/vehicles/vehicle_drivetrain.h"

#include <algorithm>
#include <cmath>
#include <complex>
#include <limits>
#include <vector>

#include "domains/character/character.h"
#include "domains/systems/calendar.h"
#include "domains/systems/debug.h"
#include "domains/systems/messages.h"
#include "domains/systems/translations.h"
#include "domains/systems/units.h"
#include "domains/vehicles/veh_type.h"
#include "domains/vehicles/vehicle_fuel_solver.h"
#include "domains/vehicles/vehicle_kinematics.h"

namespace
{

struct engine_drive_entry {
    double power = 0.0;
    bool combustion_rated = false;
    int idle_rpm = 0;
    int rated_rpm = 0;
    double redline = 0.0;
    double continuous = 0.0;
    double peak_at = 0.0;
    double rated_torque = 0.0;
    double peak = 0.0;
    double launch_floor = 0.0;
};

struct road_drive_context {
    bool has_drivable_wheels = true;
    bool road_transmission = false;
    bool transmission_ok = false;
    bool explicit_gear = true;
    bool reverse = false;
    double available_power = 0.0;
    double radius = 0.0;
    double driveline_eff = 0.0;
    double engine_load = 0.0;
    double shift_loss = 0.0;
    const vpslot_transmission *box = nullptr;
    double condition = 0.0;
    std::vector<engine_drive_entry> active_engines;

    static road_drive_context build( const vehicle &veh, map &here, const bool fueled,
                                     const bool safe, const bool known_road_trans );

    double wheel_force( const double speed_mps, const int gear, const bool rev,
                        const bool is_explicit_gear, const bool safe ) const;
};

double eval_combustion_wheel_force( const engine_drive_entry &e, const vpslot_transmission &box,
                                    const double speed_mps, const double wheel_rpm,
                                    const double fixed_ratio, const double radius,
                                    const bool rev, const bool is_explicit_gear,
                                    const bool safe, const double engine_load )
{
    double ratio = fixed_ratio;
    if( !rev && box.type == "CVT" ) {
        const double target = safe ? e.continuous : is_explicit_gear ? e.rated_rpm :
                              e.idle_rpm + ( e.rated_rpm - e.idle_rpm ) *
                              std::clamp( engine_load, 0.15, 1.0 );
        ratio = std::clamp( target / std::max( 1.0, wheel_rpm * box.final_drive ),
                            box.cvt_min_ratio, box.cvt_max_ratio );
    }
    const double coupled_rpm = std::max( static_cast<double>( e.idle_rpm ),
                                         wheel_rpm * ratio * box.final_drive );
    if( coupled_rpm >= ( safe ? e.continuous : e.redline ) ) {
        return 0.0;
    }
    const double rpm = std::max( coupled_rpm, e.launch_floor );
    double torque = e.rated_torque;
    if( rpm < e.peak_at ) {
        torque = e.peak * ( 0.6 + 0.4 * std::clamp( ( rpm - e.idle_rpm ) /
                            std::max( 1.0, e.peak_at - e.idle_rpm ), 0.0, 1.0 ) );
    } else if( rpm < e.rated_rpm ) {
        torque = e.peak + ( e.rated_torque - e.peak ) * ( rpm - e.peak_at ) /
                 std::max( 1.0, e.rated_rpm - e.peak_at );
    } else {
        torque = e.rated_torque * ( 1.0 - 0.12 * ( rpm - e.rated_rpm ) /
                                    std::max( 1.0, e.redline - e.rated_rpm ) );
    }
    const double wf = torque * ratio * box.final_drive / radius;
    return std::min( wf, e.power / std::max( 0.5, speed_mps ) );
}

engine_drive_entry make_engine_drive_entry( const vehicle &veh, map &here, const vehicle_part &vp )
{
    engine_drive_entry entry;
    entry.power = units::to_watt(
                      ccb::domains::vehicles::fuel::part_vpower_w( veh, here, vp ) );
    entry.combustion_rated =
        ccb::domains::vehicles::fuel::is_engine_type_combustion( veh, vp ) &&
        vp.info().engine_info->rated_rpm > 0;
    if( entry.combustion_rated ) {
        const vpslot_engine &engine = *vp.info().engine_info;
        const double redline = veh.engine_redline( vp );
        entry.idle_rpm = engine.idle_rpm;
        entry.rated_rpm = engine.rated_rpm;
        entry.redline = redline;
        entry.continuous = engine.continuous_rpm > 0 ? engine.continuous_rpm : redline * 0.9;
        entry.peak_at = engine.peak_torque_rpm > 0 ? engine.peak_torque_rpm :
                        engine.rated_rpm * 0.65;
        entry.rated_torque = entry.power * 60.0 / ( 2.0 * M_PI * engine.rated_rpm );
        entry.peak = std::max( entry.rated_torque, engine.peak_torque_nm > 0 ?
                               engine.peak_torque_nm * entry.power / std::max( 1.0,
                                       static_cast<double>( units::to_watt( vp.info().power ) ) ) :
                               entry.rated_torque * 1.12 );
        entry.launch_floor = std::min( entry.peak_at, redline * 0.45 );
    }
    return entry;
}

road_drive_context road_drive_context::build( const vehicle &veh, map &here, const bool fueled,
        const bool safe, const bool known_road_trans )
{
    road_drive_context ctx;
    if( veh.tags.count( "DRIVELINE_REQUIRED" ) && veh.driven_wheels().empty() ) {
        ctx.has_drivable_wheels = false;
        return ctx;
    }
    ctx.available_power = units::to_watt(
                              ccb::domains::vehicles::kinematics::total_power( veh, here, fueled, safe ) );
    ctx.radius = veh.driven_wheel_radius();
    ctx.driveline_eff = veh.driveline_efficiency();
    ctx.road_transmission = known_road_trans ? true : veh.uses_road_transmission();
    if( !ctx.road_transmission ) {
        return ctx;
    }
    const int index = veh.transmission_part();
    if( ( index >= 0 && !veh.parts[index].is_available() ) ||
        ( index < 0 && veh.tags.count( "TRANSMISSION_REQUIRED" ) ) ) {
        return ctx;
    }
    ctx.transmission_ok = true;
    ctx.engine_load = veh.engine_load;
    ctx.shift_loss = veh.transmission_shift_loss;
    ctx.box = index >= 0 ? &*veh.parts[index].info().transmission_info :
              &ccb::domains::vehicles::drivetrain::legacy_transmission();
    ctx.active_engines.reserve( veh.engines.size() );
    double rated_power = 0.0;
    for( const int p : veh.engines ) {
        const vehicle_part &vp = veh.parts[p];
        if( !ccb::domains::vehicles::fuel::is_engine_on( veh, vp ) ||
            ( fueled && !ccb::domains::vehicles::fuel::engine_fuel_left( veh, here, vp ) ) ) {
            continue;
        }
        const engine_drive_entry entry = make_engine_drive_entry( veh, here, vp );
        rated_power += entry.power;
        ctx.active_engines.push_back( entry );
    }
    ctx.condition = rated_power > 0 ? std::clamp( ctx.available_power / rated_power, 0.0, 1.0 ) : 0.0;
    return ctx;
}

double road_drive_context::wheel_force( const double speed_mps, const int gear, const bool rev,
                                        const bool is_explicit_gear, const bool safe ) const
{
    if( !has_drivable_wheels ) {
        return 0.0;
    }
    if( !road_transmission ) {
        return std::max( 0.0, available_power ) * driveline_eff / std::max( 2.5, speed_mps );
    }
    if( gear == 0 || !transmission_ok || box == nullptr ) {
        return 0.0;
    }
    const vpslot_transmission &tbox = *box;
    const double wheel_rpm = speed_mps * 60.0 / ( 2.0 * M_PI * radius );
    const double fixed_ratio = rev ? tbox.reverse_ratio :
                               tbox.ratios[std::clamp( gear, 1, static_cast<int>( tbox.ratios.size() ) ) - 1];
    double force = 0.0;
    for( const engine_drive_entry &e : active_engines ) {
        if( !e.combustion_rated ) {
            force += e.power / std::max( 2.5, speed_mps );
            continue;
        }
        force += eval_combustion_wheel_force( e, tbox, speed_mps, wheel_rpm, fixed_ratio,
                                              radius, rev, is_explicit_gear, safe, engine_load );
    }
    return force * condition * tbox.efficiency * driveline_eff *
           ( is_explicit_gear ? 1.0 : 1.0 - shift_loss );
}

double single_engine_wheel_force( const vehicle &veh, map &here, const vehicle_part &vp,
                                  double speed_mps, double radius, bool reverse, bool explicit_gear,
                                  int gear, bool safe, const vpslot_transmission &box )
{
    const engine_drive_entry entry = make_engine_drive_entry( veh, here, vp );
    if( !entry.combustion_rated ) {
        return entry.power / std::max( 2.5, speed_mps );
    }
    const double wheel_rpm = speed_mps * 60.0 / ( 2.0 * M_PI * radius );
    const double fixed_ratio = reverse ? box.reverse_ratio :
                               box.ratios[std::clamp( gear, 1, static_cast<int>( box.ratios.size() ) ) - 1];
    return eval_combustion_wheel_force( entry, box, speed_mps, wheel_rpm, fixed_ratio,
                                        radius, reverse, explicit_gear, safe, veh.engine_load );
}

int select_auto_gear( const vehicle &veh, map &here, const vpslot_transmission &box,
                      bool accelerating )
{
    int selected = std::max( 1, veh.transmission_gear );
    const double speed = std::abs( vmiph_to_mps( veh.velocity ) );
    const double resistance = ccb::domains::vehicles::kinematics::coeff_air_drag(
                                  veh ) * speed * speed +
                              ccb::domains::vehicles::kinematics::coeff_rolling_drag( veh, here ) *
                              ( speed + vehicles::rolling_constant_to_variable );
    const road_drive_context ctx = road_drive_context::build( veh, here, true, false, true );
    const double current_force = ctx.wheel_force( speed, selected, false, true, false );
    const bool power_shift = accelerating && veh.velocity >= 0 &&
                             ( veh.engine_load > 0.65 || current_force < resistance * 1.10 );
    const int ratio_count = static_cast<int>( box.ratios.size() );
    if( power_shift ) {
        double best_force = current_force;
        for( int candidate = 1; candidate <= ratio_count; ++candidate ) {
            const double force = ctx.wheel_force( speed, candidate, false, true, false );
            if( force > best_force * 1.03 ) {
                best_force = force;
                selected = candidate;
            }
        }
    }
    const double radius = ctx.has_drivable_wheels ? ctx.radius : veh.driven_wheel_radius();
    const double wheel_rpm = speed * 60.0 / ( 2.0 * M_PI * radius );
    for( int p : veh.engines ) {
        const vehicle_part &vp = veh.parts[p];
        if( !ccb::domains::vehicles::fuel::is_engine_on( veh, vp ) ||
            !ccb::domains::vehicles::fuel::is_engine_type_combustion( veh, vp ) ) {
            continue;
        }
        const vpslot_engine &engine = *vp.info().engine_info;
        const double redline = veh.engine_redline( vp );
        const double up = redline * ( power_shift ? 0.94 : 0.45 );
        const double down = redline * ( power_shift ? 0.5 : 0.22 );
        const auto rpm_for_gear = [&]( const int g ) {
            if( !veh.engine_on ) {
                return 0.0;
            }
            double ratio = box.ratios[std::clamp( g, 1, ratio_count ) - 1];
            if( veh.velocity < 0 ) {
                ratio = box.reverse_ratio;
            } else if( box.type == "CVT" ) {
                const double target = engine.idle_rpm + ( engine.rated_rpm - engine.idle_rpm ) *
                                      std::clamp( veh.engine_load, 0.15, 1.0 );
                ratio = std::clamp( target / std::max( 1.0, wheel_rpm * box.final_drive ),
                                    box.cvt_min_ratio, box.cvt_max_ratio );
            }
            const double launch_rpm = speed < 2.5 && veh.engine_load > 0.6 ?
                                      std::min( redline * 0.45,
                                                engine.peak_torque_rpm > 0 ? engine.peak_torque_rpm : engine.rated_rpm * 0.65 ) :
                                      engine.idle_rpm;
            return std::max( launch_rpm, wheel_rpm * ratio * box.final_drive );
        };
        while( selected < ratio_count && rpm_for_gear( selected ) > up ) {
            ++selected;
        }
        while( selected > 1 && rpm_for_gear( selected ) < down &&
               rpm_for_gear( selected - 1 ) < up * 0.95 ) {
            --selected;
        }
        break;
    }
    return selected;
}

} // namespace

namespace ccb::domains::vehicles::drivetrain
{

const vpslot_transmission &legacy_transmission()
{
    static const vpslot_transmission legacy;
    return legacy;
}

double solve_cubic_resistance( double a, double b, double c, double d )
{
    const double p = -b / ( 3 * a );
    const double q = p * p * p + ( b * c - 3 * a * d ) / ( 6 * a * a );
    const double r = c / ( 3 * a );
    const double t = r - p * p;
    const double tricky_bit = q * q + t * t * t;
    if( tricky_bit < 0 ) {
        constexpr double cr = 1.0 / 3.0;
        const std::complex<double> q_complex( q );
        const std::complex<double> tricky_complex( std::sqrt( std::complex<double>( tricky_bit ) ) );
        const std::complex<double> term_sum =
            std::pow( q_complex + tricky_complex, cr ) + std::pow( q_complex - tricky_complex, cr );
        if( std::imag( term_sum ) < 2 ) {
            return p + std::real( term_sum );
        }
        debugmsg( "cubic solution returned imaginary values" );
        return 0;
    }
    const double tricky_final = std::sqrt( tricky_bit );
    return p + std::cbrt( q + tricky_final ) + std::cbrt( q - tricky_final );
}

double compute_engine_rpm( const vehicle &veh, const vehicle_part &vp, double speed_mps, int gear )
{
    return veh.engine_rpm( vp, speed_mps, gear );
}

int compute_engine_redline( const vehicle_part &vp )
{
    const vpslot_engine &engine = *vp.info().engine_info;
    return engine.redline_rpm > 0 ? engine.redline_rpm :
           std::max( engine.idle_rpm + 1000, static_cast<int>( engine.rated_rpm * 1.12 ) );
}

double compute_wheel_drive_force( const vehicle &veh, map &here, double speed_mps,
                                  bool fueled, int gear, bool safe )
{
    return veh.wheel_drive_force( here, speed_mps, fueled, gear, safe );
}

double compute_road_speed_limit( const vehicle &veh, map &here, bool fueled, bool safe )
{
    return veh.road_speed_limit( here, fueled, safe );
}

double compute_transmission_speed_limit( const vehicle &veh, bool safe )
{
    return veh.transmission_speed_limit( safe );
}

void step_transmission( vehicle &veh, map &here, bool accelerating )
{
    veh.update_transmission( here, accelerating );
}

bool shift_vehicle_gear( vehicle &veh, Character &driver, int direction )
{
    return veh.shift_transmission( driver, direction );
}

std::string format_engine_sound_state( const vehicle &veh, const vehicle_part &vp )
{
    return veh.engine_sound_state( vp );
}

} // namespace ccb::domains::vehicles::drivetrain

int vehicle::transmission_part() const
{
    for( int i = 0; i < part_count(); ++i ) {
        if( !parts[i].removed && !parts[i].is_fake && parts[i].info().transmission_info ) {
            return i;
        }
    }
    return -1;
}

const vpslot_transmission &vehicle::transmission() const
{
    const int index = transmission_part();
    return index >= 0 ? *parts[index].info().transmission_info :
           ccb::domains::vehicles::drivetrain::legacy_transmission();
}

bool vehicle::uses_road_transmission() const
{
    if( wheelcache.empty() || is_watercraft() || has_part( "ROTOR" ) || has_part( "BALLOON" ) ||
        has_part( "PROPELLER" ) ) {
        return false;
    }
    if( transmission_part() < 0 && !tags.count( "TRANSMISSION_REQUIRED" ) ) {
        return false;
    }
    for( const int p : engines ) {
        const vehicle_part &vp = parts[p];
        if( ccb::domains::vehicles::fuel::is_engine_type_combustion( *this, vp ) &&
            vp.info().engine_info->rated_rpm > 0 && !vp.info().engine_info->turbine ) {
            return true;
        }
    }
    return false;
}

bool vehicle::is_manual_transmission() const
{
    return transmission().type == "MT" ||
           ( transmission().type == "AMT" && tags.count( "AMT_MANUAL" ) );
}

void vehicle::set_transmission_manual_mode( bool manual )
{
    if( manual && transmission().type == "AMT" ) {
        tags.insert( "AMT_MANUAL" );
    } else {
        tags.erase( "AMT_MANUAL" );
    }
}

int vehicle::engine_redline( const vehicle_part &vp ) const
{
    return ccb::domains::vehicles::drivetrain::compute_engine_redline( vp );
}

double vehicle::engine_rpm( const vehicle_part &vp, double speed_mps, int gear ) const
{
    const vpslot_engine &engine = *vp.info().engine_info;
    if( !engine_on || !ccb::domains::vehicles::fuel::is_engine_on( *this, vp ) ) {
        return 0;
    }
    if( speed_mps < 0 ) {
        speed_mps = std::abs( vmiph_to_mps( velocity ) );
    }
    if( !uses_road_transmission() ) {
        return std::max( engine.idle_rpm, engine.rated_rpm ) *
               ( 0.3 + 0.7 * std::clamp( engine_load, 0.0, 1.0 ) );
    }
    const vpslot_transmission &box = transmission();
    gear = gear < 0 ? transmission_gear : gear;
    if( gear == 0 ) {
        return engine.idle_rpm;
    }
    const double wheel_rpm = speed_mps * 60.0 / ( 2.0 * M_PI * driven_wheel_radius() );
    double ratio = box.ratios[std::clamp( gear, 1, static_cast<int>( box.ratios.size() ) ) - 1];
    if( velocity < 0 ) {
        ratio = box.reverse_ratio;
    } else if( box.type == "CVT" ) {
        const double target = engine.idle_rpm + ( engine.rated_rpm - engine.idle_rpm ) *
                              std::clamp( engine_load, 0.15, 1.0 );
        ratio = std::clamp( target / std::max( 1.0, wheel_rpm * box.final_drive ),
                            box.cvt_min_ratio, box.cvt_max_ratio );
    }
    const double launch_rpm = speed_mps < 2.5 && engine_load > 0.6 ?
                              std::min( engine_redline( vp ) * 0.45,
                                        engine.peak_torque_rpm > 0 ? engine.peak_torque_rpm : engine.rated_rpm * 0.65 ) :
                              engine.idle_rpm;
    return std::max( launch_rpm, wheel_rpm * ratio * box.final_drive );
}

double vehicle::wheel_drive_force( map &here, double speed_mps, bool fueled, int gear,
                                   bool safe ) const
{
    if( tags.count( "DRIVELINE_REQUIRED" ) && driven_wheels().empty() ) {
        return 0;
    }
    const double available_power = units::to_watt(
                                       ccb::domains::vehicles::kinematics::total_power( *this, here, fueled, safe ) );
    const bool explicit_gear = gear >= 0;
    const bool reverse = !explicit_gear && velocity < 0;
    gear = explicit_gear ? gear : transmission_gear;
    const double radius = driven_wheel_radius();
    if( !uses_road_transmission() ) {
        return std::max( 0.0, available_power ) * driveline_efficiency() /
               std::max( 2.5, speed_mps );
    }
    const int index = transmission_part();
    if( gear == 0 || ( index >= 0 && !parts[index].is_available() ) ||
        ( index < 0 && tags.count( "TRANSMISSION_REQUIRED" ) ) ) {
        return 0;
    }
    const vpslot_transmission &box = transmission();
    double force = 0;
    double rated_power = 0;
    for( int p : engines ) {
        const vehicle_part &vp = parts[p];
        if( !ccb::domains::vehicles::fuel::is_engine_on( *this, vp ) ||
            ( fueled && !ccb::domains::vehicles::fuel::engine_fuel_left( *this, here, vp ) ) ) {
            continue;
        }
        rated_power += units::to_watt( ccb::domains::vehicles::fuel::part_vpower_w( *this, here, vp ) );
        force += single_engine_wheel_force( *this, here, vp, speed_mps, radius, reverse,
                                            explicit_gear, gear, safe, box );
    }
    const double condition = rated_power > 0 ? std::clamp( available_power / rated_power, 0.0,
                             1.0 ) : 0;
    return force * condition * box.efficiency * driveline_efficiency() *
           ( explicit_gear ? 1.0 : 1.0 - transmission_shift_loss );
}

double vehicle::transmission_speed_limit( bool safe ) const
{
    if( !uses_road_transmission() ) {
        return std::numeric_limits<double>::max();
    }
    const vpslot_transmission &box = transmission();
    const double ratio = ( box.type == "CVT" ? box.cvt_min_ratio : box.ratios.back() ) *
                         box.final_drive;
    double limit = std::numeric_limits<double>::max();
    for( int p : engines ) {
        const vehicle_part &vp = parts[p];
        if( ccb::domains::vehicles::fuel::is_engine_on( *this, vp ) &&
            ccb::domains::vehicles::fuel::is_engine_type_combustion( *this, vp ) &&
            vp.info().engine_info->rated_rpm > 0 ) {
            const int continuous = vp.info().engine_info->continuous_rpm;
            const double rpm = safe ? ( continuous > 0 ? continuous : engine_redline( vp ) * 0.9 ) :
                               engine_redline( vp );
            limit = std::min( limit, rpm * 2.0 * M_PI * driven_wheel_radius() / ( 60.0 * ratio ) );
        }
    }
    return limit;
}

double vehicle::road_speed_limit( map &here, bool fueled, bool safe ) const
{
    const double power = units::to_watt( wheel_power( here, fueled, safe ) );
    if( power <= 0 ) {
        return 0;
    }
    const double air = ccb::domains::vehicles::kinematics::coeff_air_drag( *this );
    const double rolling = ccb::domains::vehicles::kinematics::coeff_rolling_drag( *this, here );
    double upper = ccb::domains::vehicles::drivetrain::solve_cubic_resistance(
                       air, rolling, rolling * vehicles::rolling_constant_to_variable, -power );
    if( !uses_road_transmission() ) {
        return std::max( 0.0, upper );
    }
    const road_drive_context ctx = road_drive_context::build( *this, here, fueled, safe, true );
    const vpslot_transmission &box =
        ctx.box != nullptr ? *ctx.box : transmission();
    const double radius = ctx.has_drivable_wheels ? ctx.radius : driven_wheel_radius();
    const double top_ratio = ( box.type == "CVT" ? box.cvt_min_ratio : box.ratios.back() ) *
                             box.final_drive;
    double trans_limit = std::numeric_limits<double>::max();
    for( const int p : engines ) {
        const vehicle_part &vp = parts[p];
        if( ccb::domains::vehicles::fuel::is_engine_on( *this, vp ) &&
            ccb::domains::vehicles::fuel::is_engine_type_combustion( *this, vp ) &&
            vp.info().engine_info->rated_rpm > 0 ) {
            const int continuous = vp.info().engine_info->continuous_rpm;
            const double rpm = safe ? ( continuous > 0 ? continuous : engine_redline( vp ) * 0.9 ) :
                               engine_redline( vp );
            trans_limit = std::min( trans_limit, rpm * 2.0 * M_PI * radius / ( 60.0 * top_ratio ) );
        }
    }
    upper = std::min( upper, trans_limit );
    const int ratio_count = static_cast<int>( box.ratios.size() );
    double lower = 0;
    for( int iteration = 0; iteration < 28; ++iteration ) {
        const double speed = ( lower + upper ) / 2.0;
        const double resistance = air * speed * speed +
                                  rolling * ( speed + vehicles::rolling_constant_to_variable );
        double force = 0;
        for( int gear = 1; gear <= ratio_count; ++gear ) {
            force = std::max( force, ctx.wheel_force( speed, gear, false, true, safe ) );
        }
        if( force >= resistance ) {
            lower = speed;
        } else {
            upper = speed;
        }
    }
    return lower;
}

void vehicle::update_transmission( map &here, bool accelerating )
{
    const time_point now = calendar::now( world() );
    engine_load = accelerating ? std::clamp( std::abs( cruise_velocity - velocity ) / 1200.0,
                  0.15, 1.0 ) : 0.0;
    transmission_shift_loss = last_transmission_shift == now ? transmission().shift_seconds : 0.0;
    if( !uses_road_transmission() ) {
        return;
    }
    const vpslot_transmission &box = transmission();
    if( accelerating ) {
        const double speed = std::abs( vmiph_to_mps( velocity ) );
        const double available = units::to_watt( wheel_power( here ) );
        if( available > 0 ) {
            engine_load = std::clamp( engine_load +
                                      propulsion_power_w( here, speed, false, false ) / available, 0.0, 1.0 );
        }
    }
    transmission_gear = std::clamp( transmission_gear, 0, static_cast<int>( box.ratios.size() ) );
    if( !has_gear_selector() || ( is_manual_transmission() && !is_autodriving ) ) {
        return;
    }
    if( box.type == "CVT" ) {
        transmission_gear = 1;
        return;
    }
    if( last_transmission_shift == now ) {
        return;
    }
    const int selected = select_auto_gear( *this, here, box, accelerating );
    if( selected != transmission_gear ) {
        transmission_gear = selected;
        last_transmission_shift = now;
        transmission_shift_loss = box.shift_seconds;
    }
}

bool vehicle::shift_transmission( Character &driver, int direction )
{
    if( !uses_road_transmission() || !is_manual_transmission() ||
        ( direction != -1 && direction != 1 ) ) {
        return false;
    }
    if( !has_gear_selector() ) {
        driver.add_msg_if_player( m_warning,
                                  _( "There is no working gear selector.  Install a floor or column shifter before changing gear." ) );
        return false;
    }
    const int next = std::clamp( transmission_gear + direction, 0,
                                 static_cast<int>( transmission().ratios.size() ) );
    if( next == transmission_gear ) {
        return false;
    }
    if( next > 0 ) {
        for( int p : engines ) {
            const vehicle_part &vp = parts[p];
            if( ccb::domains::vehicles::fuel::is_engine_on( *this, vp ) &&
                engine_rpm( vp, -1, next ) > engine_redline( vp ) ) {
                driver.add_msg_if_player( m_warning,
                                          _( "That gear is too low for this speed!  "
                                             "Mechanical over-revving can damage the engine; shift up or slow down." ) );
                break;
            }
        }
    }
    transmission_gear = next;
    last_transmission_shift = calendar::now( world() );
    transmission_shift_loss = transmission().shift_seconds;
    driver.mod_moves( -25 );
    if( next == 0 ) {
        driver.add_msg_if_player( _( "You shift into neutral." ) );
    } else {
        driver.add_msg_if_player( _( "You shift into gear %d." ), next );
    }
    return true;
}

std::string vehicle::engine_sound_state( const vehicle_part &vp ) const
{
    if( last_transmission_shift == calendar::now( world() ) ) {
        return "shift";
    }
    if( engine_rpm( vp ) >= engine_redline( vp ) * 0.98 ) {
        return "limiter";
    }
    if( std::abs( velocity ) < 20 || transmission_gear == 0 ) {
        return "idle";
    }
    if( engine_load > 0.6 ) {
        return "acceleration";
    }
    if( engine_load < 0.05 ) {
        return "overrun";
    }
    return "cruise";
}
