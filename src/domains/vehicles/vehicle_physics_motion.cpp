#include "domains/vehicles/vehicle_control.h"
#include "domains/character/character_action_guard.h"
#include "domains/vehicles/vpart_position.h"
#include "domains/vehicles/vpart_range.h"

#include "domains/systems/calendar.h"
#include "domains/character/effect.h"
#include "domains/items/item_location.h"
#include "domains/items/item_stack.h"
#include "domains/map/line.h"
#include "domains/systems/magic_enchantment.h"
#include "domains/dialogue/talker.h"
#include "domains/systems/type_id.h"
#include "domains/systems/units.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <complex>
#include <cstdint>
#include <cstdlib>
#include <optional>

#include "domains/character/bionics.h"
#include "domains/systems/cata_assert.h"
#include "domains/map/clzones.h"
#include "domains/systems/coordinates.h"
#include "domains/crafting/craft_reservation.h"
#include "domains/creatures/creature_tracker.h"
#include "domains/combat/damage.h"
#include "domains/systems/debug.h"
#include "domains/character/effect_source.h"
#include "domains/systems/event_bus.h"
#include "domains/combat/explosion.h"
#include "domains/npc/faction.h"
#include "domains/items/item_components.h"
#include "domains/items/itype.h"
#include "domains/map/mapbuffer.h"
#include "domains/map/mapdata.h"
#include "domains/systems/messages.h"
#include "domains/creatures/monster.h"
#include "domains/worldgen/overmap_ui.h"
#include "domains/systems/overmapbuffer.h"
#include "activities/player_activity.h"
#include "domains/character/proficiency.h"
#include "domains/crafting/recipe.h"
#include "domains/systems/rng.h"
#include "domains/systems/sounds.h"
#include "domains/map/submap.h"
#include "domains/dialogue/talker_vehicle.h"
#include "domains/systems/translation.h"
#include "domains/systems/translations.h"
#include "domains/vehicles/veh_type.h"
#include "domains/vehicles/vehicle_selector.h"
#include "domains/worldgen/weather.h"


#include "domains/vehicles/vehicle_fuel_solver.h"
#include "domains/vehicles/vehicle_internal.h"
#include "domains/items/item_crafting_ops.h"
#include "domains/map/map_vehicle_ops.h"

using namespace ccb::internal::vehicle_split;

static const fault_id fault_tire_treads( "fault_tire_treads" );

int ccb::domains::vehicles::kinematics::lift_strength( const vehicle &veh_self,  map &here )
{
    units::mass mass = veh_self.total_mass( here );
    return std::max<std::int64_t>( mass / 10000_gram, 1 );
}

units::mass vehicle::total_mass( map &here ) const
{
    // local_center_of_mass() is more frequently called
    // than rotated_center_of_mass().
    // To improve performance, refresh mass_center_no_precalc.
    if( mass_dirty ) {
        ccb::domains::vehicles::kinematics::calc_mass_center( *this,  here, false );
    }

    return enchantment_cache.modify_value( enchant_vals::mod::TOTAL_WEIGHT, mass_cache );
}

units::mass vehicle::unloaded_mass() const
{
    units::mass m_total = 0_gram;
    for( const vpart_reference &vp : get_all_parts() ) {
        if( vp.part().removed || vp.part().is_fake ) {
            continue;
        }
        m_total += vp.part().base.weight();

    }
    return enchantment_cache.modify_value( enchant_vals::mod::TOTAL_WEIGHT, m_total );
}

units::mass ccb::domains::vehicles::kinematics::weight_on_wheels( const vehicle &veh_self,  map &here )
{
    const units::mass vehicle_mass = veh_self.total_mass( here );
    units::mass animal_mass = 0_gram;
    for( const int e : veh_self.engines ) {
        const vehicle_part &vp = veh_self.parts[e];
        if( vp.info().fuel_type == fuel_type_animal ) {
            monster *mon = veh_self.get_monster( here, e );
            if( mon != nullptr && mon->has_effect( effect_harnessed ) ) {
                animal_mass += mon->get_weight();
            }
        }
    }
    return veh_self.enchantment_cache.modify_value( enchant_vals::mod::TOTAL_WEIGHT,
                                           vehicle_mass - animal_mass );
}

const point_rel_ms &ccb::domains::vehicles::kinematics::rotated_center_of_mass( const vehicle &veh_self,  map &here )
{
    // TODO: Bring back caching of this point
    ccb::domains::vehicles::kinematics::calc_mass_center( veh_self,  here, true );

    return veh_self.mass_center_precalc;
}

const point_rel_ms &ccb::domains::vehicles::kinematics::local_center_of_mass( const vehicle &veh_self,  map &here )
{
    if( veh_self.mass_center_no_precalc_dirty ) {
        ccb::domains::vehicles::kinematics::calc_mass_center( veh_self,  here, false );
    }

    return veh_self.mass_center_no_precalc;
}

bool vehicle::is_moving() const
{
    return velocity != 0;
}

bool vehicle::can_use_rails( map &here ) const
{
    // do not allow vehicles without rail wheels or with mixed wheels
    bool can_use = !rail_wheelcache.empty() && wheelcache.size() == rail_wheelcache.size();
    if( !can_use ) {
        return false;
    }
    bool is_wheel_on_rail = false;
    for( int part_index : rail_wheelcache ) {
        // at least one wheel should be on track
        if( here.has_flag_ter_or_furn( ter_furn_flag::TFLAG_RAIL, bub_part_pos( here, part_index ) ) ) {
            is_wheel_on_rail = true;
            break;
        }
    }
    return is_wheel_on_rail;
}

int ccb::domains::vehicles::kinematics::ground_acceleration( const vehicle &veh_self,  map &here, const bool fueled, int at_vel_in_vmi )
{
    if( !( veh_self.engine_on || veh_self.skidding ) ) {
        return 0;
    }
    if( veh_self.uses_road_transmission() || veh_self.tags.count( "DRIVELINE_REQUIRED" ) ) {
        const double speed = std::abs( vmiph_to_mps( at_vel_in_vmi >= 0 ? at_vel_in_vmi : veh_self.velocity ) );
        const double own_mass = std::max( 1.0, static_cast<double>( to_kilogram( veh_self.total_mass( here ) ) ) );
        double mass = own_mass;
        if( veh_self.is_towing() && veh_self.tow_data.get_towed() != nullptr ) {
            mass += to_kilogram( veh_self.tow_data.get_towed()->total_mass( here ) );
        }
        const double drive = veh_self.wheel_drive_force( here, speed, fueled );
        const double tire_friction = veh_self.tire_grip( here );
        double force = std::min( drive, own_mass * 9.81 * tire_friction );
        for( int iteration = 0; iteration < 6; ++iteration ) {
            const double grip = own_mass * 9.81 * tire_friction *
                                veh_self.driven_axle_load( here, force / mass );
            force = ( force + std::min( drive, grip ) ) / 2;
        }
        return mps_to_vmiph( force / mass );
    }
    int target_vmiph = std::max( { at_vel_in_vmi, 1000, veh_self.max_velocity( here, fueled ) / 4 } );
    int cmps = vmiph_to_cmps( target_vmiph );
    double weight = to_kilogram( veh_self.total_mass( here ) );
    if( veh_self.is_towing() ) {
        vehicle *other_veh = veh_self.tow_data.get_towed();
        if( other_veh ) {
            weight = weight + to_kilogram( other_veh->total_mass( here ) );
        }
    }
    int engine_power_ratio = units::to_watt( ccb::domains::vehicles::kinematics::total_power( veh_self,  here, fueled ) ) / weight;
    int accel_at_vel = 100 * 100 * engine_power_ratio / cmps;
    add_msg_debug( debugmode::DF_VEHICLE, "%s: accel at %d vimph is %d", veh_self.name, target_vmiph,
                   cmps_to_vmiph( accel_at_vel ) );
    return cmps_to_vmiph( accel_at_vel );
}

int ccb::domains::vehicles::kinematics::rotor_acceleration( const vehicle &veh_self,  map &here, const bool fueled, int at_vel_in_vmi )
{
    ( void )at_vel_in_vmi;
    if( !( veh_self.engine_on || veh_self.is_flying ) ) {
        return 0;
    }
    // Horizontal thrust comes from rotors and/or aircraft propellers.  An airship
    // with no propeller gets no forward acceleration at all, matching CBN.
    const double thrust = ccb::domains::vehicles::kinematics::total_aircraft_thrust( veh_self,  here, fueled );
    if( thrust <= 0.0 ) {
        return 0;
    }
    const int accel_at_vel = 100 * thrust / to_kilogram( veh_self.total_mass( here ) );
    return cmps_to_vmiph( accel_at_vel );
}

int ccb::domains::vehicles::kinematics::water_acceleration( const vehicle &veh_self,  map &here, const bool fueled, int at_vel_in_vmi )
{
    if( !( veh_self.engine_on || veh_self.skidding ) ) {
        return 0;
    }
    int target_vmiph = std::max( { at_vel_in_vmi, 1000, ccb::domains::vehicles::kinematics::max_water_velocity( veh_self,  here, fueled ) / 4 } );
    int cmps = vmiph_to_cmps( target_vmiph );
    double weight = to_kilogram( veh_self.total_mass( here ) );
    if( veh_self.is_towing() ) {
        vehicle *other_veh = veh_self.tow_data.get_towed();
        if( other_veh ) {
            weight = weight + to_kilogram( other_veh->total_mass( here ) );
        }
    }
    int engine_power_ratio = units::to_watt( ccb::domains::vehicles::kinematics::total_power( veh_self,  here, fueled ) ) / weight;
    int accel_at_vel = 100 * 100 * engine_power_ratio / cmps;
    add_msg_debug( debugmode::DF_VEHICLE, "%s: water accel at %d vimph is %d", veh_self.name, target_vmiph,
                   cmps_to_vmiph( accel_at_vel ) );
    return cmps_to_vmiph( accel_at_vel );
}

// cubic equation solution
// don't use complex numbers unless necessary and it's usually not
// see https://math.vanderbilt.edu/schectex/courses/cubic/ for the gory details
static double simple_cubic_solution( double a, double b, double c, double d )
{
    double p = -b / ( 3 * a );
    double q = p * p * p + ( b * c - 3 * a * d ) / ( 6 * a * a );
    double r = c / ( 3 * a );
    double t = r - p * p;
    double tricky_bit = q * q + t * t * t;
    if( tricky_bit < 0 ) {
        double cr = 1.0 / 3.0; // approximate the cube root of a complex number
        std::complex<double> q_complex( q );
        std::complex<double> tricky_complex( std::sqrt( std::complex<double>( tricky_bit ) ) );
        std::complex<double> term1( std::pow( q_complex + tricky_complex, cr ) );
        std::complex<double> term2( std::pow( q_complex - tricky_complex, cr ) );
        std::complex<double> term_sum( term1 + term2 );

        if( imag( term_sum ) < 2 ) {
            return p + real( term_sum );
        } else {
            debugmsg( "cubic solution returned imaginary values" );
            return 0;
        }
    } else {
        double tricky_final = std::sqrt( tricky_bit );
        double term1_part = q + tricky_final;
        double term2_part = q - tricky_final;
        double term1 = std::cbrt( term1_part );
        double term2 = std::cbrt( term2_part );
        return p + term1 + term2;
    }
}

int vehicle::acceleration( map &here, const bool fueled, int at_vel_in_vmi ) const
{
    if( is_watercraft() ) {
        return ccb::domains::vehicles::kinematics::water_acceleration( *this,  here, fueled, at_vel_in_vmi );
    } else if( ccb::domains::vehicles::kinematics::is_aircraft( *this,  here ) &&
               ( is_flying || requested_z_change > 0 ) ) {
        return ccb::domains::vehicles::kinematics::rotor_acceleration( *this,  here, fueled, at_vel_in_vmi );
    }
    return ccb::domains::vehicles::kinematics::ground_acceleration( *this,  here, fueled, at_vel_in_vmi );
}

int ccb::domains::vehicles::kinematics::current_acceleration( const vehicle &veh_self,  map &here, const bool fueled )
{
    return veh_self.acceleration( here, fueled, std::abs( veh_self.velocity ) );
}

// Ugly physics below:
// maximum speed occurs when all available thrust is used to overcome air/rolling resistance
// sigma F = 0 as we were taught in Engineering Mechanics 301
// engine power is torque * rotation rate (in rads for simplicity)
// torque / wheel radius = drive force at where the wheel meets the road
// velocity is wheel radius * rotation rate (in rads for simplicity)
// air resistance is -1/2 * air density * drag coeff * cross area * v^2
//        and c_air_drag is -1/2 * air density * drag coeff * cross area
// rolling resistance is mass * accel_g * rolling coeff * 0.000225 * ( 33.3 + v )
//        and c_rolling_drag is mass * accel_g * rolling coeff * 0.000225
//        and rolling_constant_to_variable is 33.3
// or by formula:
// max velocity occurs when F_drag = F_wheel
// F_wheel = engine_power / rotation_rate / wheel_radius
// velocity = rotation_rate * wheel_radius
// F_wheel * velocity = engine_power * rotation_rate * wheel_radius / rotation_rate / wheel_radius
// F_wheel * velocity = engine_power
// F_wheel = engine_power / velocity
// F_drag = F_air_drag + F_rolling_drag
// F_air_drag = c_air_drag * velocity^2
// F_rolling_drag = c_rolling_drag * velocity + rolling_constant_to_variable * c_rolling_drag
// engine_power / v = c_air_drag * v^2 + c_rolling_drag * v + 33 * c_rolling_drag
// c_air_drag * v^3 + c_rolling_drag * v^2 + c_rolling_drag * 33.3 * v - engine power = 0
// solve for v with the simplified cubic equation solver
// got it? quiz on Wednesday.
int ccb::domains::vehicles::kinematics::max_ground_velocity( const vehicle &veh_self,  map &here, const bool fueled )
{
    return mps_to_vmiph( veh_self.road_speed_limit( here, fueled, false ) );
}

// the same physics as ground velocity, but there's no rolling resistance so the math is easy
// F_drag = F_water_drag + F_air_drag
// F_drag = c_water_drag * velocity^2 + c_air_drag * velocity^2
// F_drag = ( c_water_drag + c_air_drag ) * velocity^2
// F_prop = engine_power / velocity
// F_prop = F_drag
// engine_power / velocity = ( c_water_drag + c_air_drag ) * velocity^2
// engine_power = ( c_water_drag + c_air_drag ) * velocity^3
// velocity^3 = engine_power / ( c_water_drag + c_air_drag )
// velocity = cube root( engine_power / ( c_water_drag + c_air_drag ) )
int ccb::domains::vehicles::kinematics::max_water_velocity( const vehicle &veh_self,  map &here, const bool fueled )
{
    int total_engine_w = units::to_watt( ccb::domains::vehicles::kinematics::total_power( veh_self,  here, fueled ) );
    double total_drag = ccb::domains::vehicles::kinematics::coeff_water_drag( veh_self,  here ) + ccb::domains::vehicles::kinematics::coeff_air_drag( veh_self );
    double max_in_mps = std::cbrt( total_engine_w / total_drag );
    add_msg_debug( debugmode::DF_VEHICLE,
                   "%s: power %d, c_air %3.2f, c_water %3.2f, water max_in_mps %3.2f",
                   veh_self.name, total_engine_w, ccb::domains::vehicles::kinematics::coeff_air_drag( veh_self ), ccb::domains::vehicles::kinematics::coeff_water_drag( veh_self,  here ), max_in_mps );
    return mps_to_vmiph( max_in_mps );
}

int ccb::domains::vehicles::kinematics::max_rotor_velocity( const vehicle &veh_self,  map &here, const bool fueled )
{
    // Top speed is reached when all available thrust overcomes air drag:
    // F_thrust = c_air_drag * v^2  ->  v = sqrt( F_thrust / c_air_drag )
    const double thrust = ccb::domains::vehicles::kinematics::total_aircraft_thrust( veh_self,  here, fueled );
    if( thrust <= 0.0 ) {
        return 0;
    }
    const double max_air_mps = std::sqrt( thrust / ccb::domains::vehicles::kinematics::coeff_air_drag( veh_self ) );
    if( veh_self.is_airship( here ) ) {
        // airships are slow, cap their top speed well below rotorcraft
        return std::min( 5001, mps_to_vmiph( max_air_mps ) );
    }
    // helicopters just cannot go over 250mph at very maximum
    // weird things start happening to their rotors if they do.
    // due to the rotor tips going supersonic.
    return std::min( 25501, mps_to_vmiph( max_air_mps ) );
}

int vehicle::max_velocity( map &here, const bool fueled ) const
{
    if( is_flying && ccb::domains::vehicles::kinematics::is_aircraft( *this,  here ) ) {
        return ccb::domains::vehicles::kinematics::max_rotor_velocity( *this,  here, fueled );
    } else if( is_watercraft() ) {
        return ccb::domains::vehicles::kinematics::max_water_velocity( *this,  here, fueled );
    } else {
        return ccb::domains::vehicles::kinematics::max_ground_velocity( *this,  here, fueled );
    }
}

int vehicle::max_reverse_velocity( map &here, const bool fueled ) const
{
    int max_vel = max_velocity( here, fueled );
    if( ccb::domains::vehicles::fuel::has_engine_type( *this,  fuel_type_battery, true ) ) {
        // Electric motors can go in reverse as well as forward
        return -max_vel;
    } else {
        // All other motive powers do poorly in reverse
        return -max_vel / 4;
    }
}

// the same physics as max_ground_velocity, but with a smaller engine power
int ccb::domains::vehicles::kinematics::safe_ground_velocity( const vehicle &veh_self,  map &here, const bool fueled )
{
    return mps_to_vmiph( veh_self.road_speed_limit( here, fueled, true ) );
}

int ccb::domains::vehicles::kinematics::safe_rotor_velocity( const vehicle &veh_self,  map &here, const bool fueled )
{
    const double thrust = ccb::domains::vehicles::kinematics::total_aircraft_thrust( veh_self,  here, fueled, true );
    if( thrust <= 0.0 ) {
        return 0;
    }
    const double safe_air_mps = std::sqrt( thrust / ccb::domains::vehicles::kinematics::coeff_air_drag( veh_self ) );
    if( veh_self.is_airship( here ) ) {
        return std::min( 4501, mps_to_vmiph( safe_air_mps ) );
    }
    return std::min( 22501, mps_to_vmiph( safe_air_mps ) );
}

// the same physics as max_water_velocity, but with a smaller engine power
int ccb::domains::vehicles::kinematics::safe_water_velocity( const vehicle &veh_self,  map &here, const bool fueled )
{
    int total_engine_w = units::to_watt( ccb::domains::vehicles::kinematics::total_power( veh_self,  here, fueled, true ) );
    double total_drag = ccb::domains::vehicles::kinematics::coeff_water_drag( veh_self,  here ) + ccb::domains::vehicles::kinematics::coeff_air_drag( veh_self );
    double safe_in_mps = std::cbrt( total_engine_w / total_drag );
    return mps_to_vmiph( safe_in_mps );
}

int vehicle::safe_velocity( map &here, const bool fueled ) const
{
    if( is_flying && ccb::domains::vehicles::kinematics::is_aircraft( *this,  here ) ) {
        return ccb::domains::vehicles::kinematics::safe_rotor_velocity( *this,  here, fueled );
    } else if( is_watercraft() ) {
        return ccb::domains::vehicles::kinematics::safe_water_velocity( *this,  here, fueled );
    } else {
        return ccb::domains::vehicles::kinematics::safe_ground_velocity( *this,  here, fueled );
    }
}

int ccb::domains::vehicles::kinematics::wheel_area( const vehicle &veh_self )
{
    int total_area = 0;
    for( const int wheel_index : veh_self.wheelcache ) {
        total_area += veh_self.parts[wheel_index].contact_area();
    }

    return total_area;
}

float ccb::domains::vehicles::kinematics::average_offroad_rating( const vehicle &veh_self )
{
    if( veh_self.wheelcache.empty() ) {
        return 0.0f;
    }
    float total_rating = 0.0f;
    for( const int wheel_index : veh_self.wheelcache ) {
        const vehicle_part &vp = veh_self.part( wheel_index );
        total_rating += vp.info().wheel_info->offroad_rating;
    }
    return total_rating / veh_self.wheelcache.size();
}

float ccb::domains::vehicles::kinematics::k_traction( const vehicle &veh_self,  map &here, float wheel_traction_area )
{
    return ccb::domains::vehicles::kinematics::k_traction( veh_self,  here, wheel_traction_area, ccb::domains::vehicles::kinematics::weight_on_wheels( veh_self,  here ) );
}

float ccb::domains::vehicles::kinematics::k_traction( const vehicle &veh_self,  map &here, float wheel_traction_area, units::mass mass )
{
    if( veh_self.in_deep_water ) {
        return veh_self.can_float( here ) ? 1.0f : -1.0f;
    }
    if( veh_self.is_flying ) {
        return ccb::domains::vehicles::kinematics::is_aircraft( veh_self,  here ) ? 1.0f : -1.0f;
    }
    if( veh_self.is_watercraft() && veh_self.can_float( here ) ) {
        return 1.0f;
    }
    const int area = ccb::domains::vehicles::kinematics::wheel_area( veh_self );
    if( area <= 0 ) {
        return ccb::domains::vehicles::kinematics::is_aircraft( veh_self, here ) ? 1.0f : 0.1f;
    }

    const float fraction_without_traction = 1.0f - wheel_traction_area / area;
    if( fraction_without_traction == 0 ) {
        return 1.0f;
    }
    const float mass_penalty = fraction_without_traction * to_kilogram( mass );
    float traction = std::min( 1.0f, wheel_traction_area / mass_penalty );
    add_msg_debug( debugmode::DF_VEHICLE, "%s has traction %.2f", veh_self.name, traction );

    // For now make it easy until it gets properly balanced: add a low cap of 0.1
    return std::max( 0.1f, traction );
}

int ccb::domains::vehicles::kinematics::drag_str_req_at( const vehicle &veh_self,  map &here, const tripoint_bub_ms &tile_pos,
                              units::mass projected_mass )
{
    const int max_str = projected_mass / 10_kilogram;
    if( !ccb::domains::vehicles::kinematics::sufficient_wheel_config( veh_self ) ) {
        return max_str;
    }
    const int n = static_cast < int >( veh_self.wheelcache.size() );
    const int base = max_str / 10;
    int mc = 0;
    for( const int p : veh_self.wheelcache ) {
        const tripoint_bub_ms wp = tile_pos + veh_self.part( p ).precalc[0];
        // Exclude self: at current position the vehicle is on the tile;
        // at a hypothetical position there is no vehicle, so this is a no-op.
        const int mapcost = here.move_cost( wp, (&veh_self) );
        mc += base * mapcost / n;
    }
    const int eff = ( n > 4 || n == 1 ) ? 4 : n;
    int str_req = mc / eff + 1;
    const float wta = ccb::domains::maps::vehicle_wheel_traction( here,  veh_self, tile_pos );
    str_req = static_cast < int >( str_req / ccb::domains::vehicles::kinematics::k_traction( veh_self,  here, wta, projected_mass ) );
    return std::min( str_req, max_str );
}

int ccb::domains::vehicles::kinematics::drag_str_req_at( const vehicle &veh_self,  map &here, const tripoint_bub_ms &tile_pos )
{
    return ccb::domains::vehicles::kinematics::drag_str_req_at( veh_self,  here, tile_pos, veh_self.total_mass( here ) );
}

units::power ccb::domains::vehicles::kinematics::static_drag( const vehicle &veh_self,  bool actual )
{
    bool is_actively_towed = veh_self.is_towed();
    if( is_actively_towed ) {
        vehicle *towing_veh = veh_self.tow_data.get_towed_by();
        if( !towing_veh ) {
            is_actively_towed = false;
        } else {
            const int tow_index = ccb::domains::vehicles::kinematics::get_tow_part( veh_self );
            if( tow_index == -1 ) {
                is_actively_towed = false;
            } else {
                const int other_tow_index = ccb::domains::vehicles::kinematics::get_tow_part( *(towing_veh) );
                if( other_tow_index == -1 ) {
                    is_actively_towed = false;
                } else {
                    const tripoint_abs_ms towed_tow_point = veh_self.abs_part_pos( tow_index );
                    const tripoint_abs_ms tower_tow_point =  towing_veh->abs_part_pos(
                            other_tow_index );
                    is_actively_towed = rl_dist( towed_tow_point, tower_tow_point ) >= 6;
                }
            }
        }
    }

    return veh_self.extra_drag + ( actual && !veh_self.engine_on && !is_actively_towed ? -1500_W : 0_W );
}

float ccb::domains::vehicles::kinematics::strain( const vehicle &veh_self,  map &here )
{
    if( veh_self.velocity == 0.0 ) {
        return 0.0f;
    }
    int mv = veh_self.max_velocity( here );
    int sv = veh_self.safe_velocity( here );
    if( mv <= sv ) {
        mv = sv + 1;
    }
    if( veh_self.velocity < sv && veh_self.velocity > -sv ) {
        return 0;
    } else {
        return static_cast < float >( std::abs( veh_self.velocity ) - sv ) / static_cast < float >( mv - sv );
    }
}

bool ccb::domains::vehicles::kinematics::sufficient_wheel_config( const vehicle &veh_self )
{
    if( veh_self.wheelcache.empty() ) {
        // No wheels!
        return false;
    } else if( veh_self.wheelcache.size() == 1 ) {
        if( !veh_self.part( veh_self.wheelcache[0] ).info().has_flag( "STABLE" ) ) {
            return false;
        }
        if( veh_self.is_subtile() ) {
            return veh_self.metric_length() * veh_self.metric_width() <= 3.5;
        }
        // Has to be a stable wheel, and one wheel can only support a 1-3 tile vehicle
        if( veh_self.all_parts_at_location( vpart_location_structure ).size() > 3 ) {
            return false;
        }
    }
    return true;
}

bool ccb::domains::vehicles::kinematics::balanced_wheel_config( const vehicle &veh_self,  map &here )
{
    // Check center of mass inside wheels convex hull
    const point_rel_ms &com = ccb::domains::vehicles::kinematics::local_center_of_mass( veh_self,  here );

    // Calculate angle from COM to each wheel
    std::vector < double > angles;
    for( const int &w : veh_self.wheelcache ) {
        const point_rel_ms &pt = veh_self.parts[ w ].mount;
        if( pt == com ) {
            // if com coincides with a wheel position, it's on the convex hull
            return true;
        }
        angles.push_back( std::atan2( pt.y() - com.y(), pt.x() - com.x() ) );
    }

    // Find gaps between angles
    std::sort( angles.begin(), angles.end() );
    double max_angle_gap = 0;
    const size_t count = angles.size();
    for( size_t i = 0; i < count; i++ ) {
        const double angle_gap = ( ( i == count - 1 ) ? ( angles[ 0 ] + M_PI * 2 ) : angles[i + 1] ) -
                                 angles[i];
        max_angle_gap = std::max( max_angle_gap, angle_gap );
    }

    // Any gap greater than 180 degrees means the COM is outside the convex hull of the wheels
    return max_angle_gap <= M_PI;
}

bool ccb::domains::vehicles::kinematics::valid_wheel_config( const vehicle &veh_self,  map &here )
{
    return ccb::domains::vehicles::kinematics::sufficient_wheel_config( veh_self ) && ccb::domains::vehicles::kinematics::balanced_wheel_config( veh_self,  here );
}

float ccb::domains::vehicles::kinematics::steering_effectiveness( const vehicle &veh_self,  map &here )
{
    if( veh_self.in_deep_water ) {
        // I'M ON A BOAT
        return veh_self.can_float( here ) ? 1.0f : 0.0f;
    }
    if( veh_self.is_flying ) {
        // I'M IN THE AIR
        return ccb::domains::vehicles::kinematics::is_aircraft( veh_self,  here ) ? 1.0f : 0.0f;
    }
    // irksome special case for boats in shallow water
    if( veh_self.is_watercraft() && veh_self.can_float( here ) ) {
        return 1.0f;
    }

    if( veh_self.steering.empty() ) {
        return -1.0f; // No steering installed
    }
    // no steering if only steering part is animal harness without animal in it
    const vehicle_part &vp = veh_self.parts[veh_self.steering[0]];
    if( veh_self.steering.size() == 1 && vp.info().fuel_type == fuel_type_animal &&
        !ccb::domains::vehicles::fuel::get_harnessed_animal( veh_self,  here ) ) {
        return -2.0f;
    }

    // total_steering_capacity is a sum of its parts. Each wheel contributes proportional to the total amount of wheels.
    // e.g. a 4-wheeled vehicle with 1 wheel at 0 total capacity has 0.25+0.25+0.25+0 = 75% total steering.
    // A 3-wheeled vehicle with wheels at 33%, 67%, and 100% has 0.11 + 0.22 + 0.33 = ~67% total capacity.
    float total_steering_capacity = 0.0f;
    for( const int p : veh_self.steering ) {
        const vehicle_part &vp = veh_self.parts[p];
        // Damage linearly degrades capacity.
        float part_steer_capacity = 1.0f - vp.damage_percent();
        // TODO: Wheel faults modify steering in a json way, and not this hardcoded check
        if( ccb::domains::items::has_fault( vp.get_base(),  fault_punctured_tires ) ) {
            part_steer_capacity *= 0.5f;
        }
        if( ccb::domains::items::has_fault( vp.get_base(),  fault_flat_tire_riding_on_rims ) ) {
            part_steer_capacity *= 0.1f;
        }
        if( ccb::domains::items::has_fault( vp.get_base(),  fault_tire_treads ) ) {
            part_steer_capacity *= 0.9f;
        }
        if( !vp.is_available() ) {
            part_steer_capacity = 0.0f;
        }
        total_steering_capacity += ( 1.0f / veh_self.steering.size() ) * part_steer_capacity;
    }

    if( !veh_self.wheelcache.empty() && !veh_self.is_flying && !veh_self.is_watercraft() ) {
        total_steering_capacity = std::clamp( total_steering_capacity *
                                              static_cast<float>( veh_self.tire_grip( here, false ) / 0.85 ),
                                              0.0f, 1.0f );
    }
    if( veh_self.tags.count( "DRIVELINE_REQUIRED" ) && veh_self.engine_on && veh_self.engine_load > 0.5 &&
        veh_self.drive_layout() == "FWD" ) {
        // Front tyres share their friction budget between driving and steering.
        total_steering_capacity *= 1.0 - 0.2 * veh_self.engine_load *
                                   ( 1.0 - veh_self.driven_axle_load( here, 2.0 ) );
    }

    return total_steering_capacity;
}

float ccb::domains::vehicles::kinematics::handling_difficulty( const vehicle &veh_self,  map &here )
{
    const float steer = std::max( 0.0f, ccb::domains::vehicles::kinematics::steering_effectiveness( veh_self,  here ) );
    const float ktraction = ccb::domains::vehicles::kinematics::k_traction( veh_self,  here, ccb::domains::maps::vehicle_wheel_traction( here,  veh_self ) );
    const float aligned = std::max( 0.0f, 1.0f - ( ccb::domains::vehicles::kinematics::face_vec( veh_self ) - ccb::domains::vehicles::kinematics::dir_vec( veh_self ) ).magnitude() );

    // TestVehicle: perfect steering, moving on road at 100 mph (25 tiles per turn) = 0.0
    // TestVehicle but on grass (0.75 friction) = 2.5
    // TestVehicle but with bad steering (0.5 steer) = 5
    // TestVehicle but on fungal bed (0.5 friction) and bad steering = 10
    // TestVehicle but turned 90 degrees during this turn (0 align) = 10
    const float tire_traction = veh_self.wheelcache.empty() || veh_self.is_flying || veh_self.is_watercraft() ?
                                1.0f : std::min( 1.0f, static_cast<float>( veh_self.tire_grip( here, false ) / 0.85 ) );
    const float effective_traction = ktraction * tire_traction;
    const float rear_slip = veh_self.tags.count( "DRIVELINE_REQUIRED" ) && veh_self.engine_on &&
                            veh_self.drive_layout() == "RWD" ?
                            std::max( 0.0, veh_self.engine_load - 0.5 ) * ( 1.0f - aligned ) *
                            ( 1.0f - effective_traction ) : 0.0;
    const float diff_mod = ( 1.0f - steer ) + ( 1.0f - effective_traction ) + ( 1.0f - aligned ) + rear_slip;
    return veh_self.enchantment_cache.modify_value( enchant_vals::mod::TURNING_DIFFICULTY,
                                           veh_self.velocity * diff_mod / ::vehicles::vmiph_per_tile );
}

void ccb::domains::vehicles::kinematics::invalidate_mass( vehicle &veh_self )
{
    veh_self.mass_dirty = true;
    veh_self.mass_center_precalc_dirty = true;
    veh_self.mass_center_no_precalc_dirty = true;
    // Anything that affects mass will also affect the pivot
    veh_self.pivot_dirty = true;
    veh_self.coeff_rolling_dirty = true;
    veh_self.coeff_water_dirty = true;
}

void ccb::domains::vehicles::kinematics::calc_mass_center( const vehicle &veh_self,  map &here, bool use_precalc )
{
    units::quantity < float, units::mass::unit_type > xf;
    units::quantity < float, units::mass::unit_type > yf;
    units::mass m_total = 0_gram;
    for( const vpart_reference &vp : veh_self.get_all_parts() ) {
        const size_t i = vp.part_index();
        if( vp.part().removed || vp.part().is_fake ) {
            continue;
        }

        units::mass m_part = 0_gram;
        units::mass m_part_items = 0_gram;
        m_part += vp.part().base.weight();
        for( const item &j : veh_self.get_items( vp.part() ) ) {
            m_part_items += j.weight();
        }
        for( const item &j : veh_self.get_tools( vp.part() ) ) {
            m_part_items += j.weight();
        }
        if( vp.part().info().cargo_weight_modifier != 100 ) {
            m_part_items *= static_cast < float >( vp.part().info().cargo_weight_modifier ) / 100.0f;
        }
        if( vp.has_feature( "FURNITURE_TIEDOWN" ) &&
            vp.part().get_base().has_var( "tied_down_furniture" ) ) {
            furn_str_id carried_furniture( vp.part().get_base().get_var( "tied_down_furniture" ) );
            m_part_items += carried_furniture->mass;
        }
        m_part += m_part_items;

        if( vp.has_feature( VPFLAG_BOARDABLE ) || vp.part().has_flag( vp_flag::passenger_flag ) ) {
            const Character *p = veh_self.get_passenger( i );
            const monster *z = veh_self.get_monster( here,  i );
            // Sometimes flag is wrongly set, don't crash!
            m_part += p != nullptr ? p->get_weight() : 0_gram;
            m_part += z != nullptr ? z->get_weight() : 0_gram;
        }
        if( use_precalc ) {
            xf += vp.part().precalc[0].x() * m_part;
            yf += vp.part().precalc[0].y() * m_part;
        } else {
            xf += vp.mount_pos().x() * m_part;
            yf += vp.mount_pos().y() * m_part;
        }

        m_total += m_part;
    }

    const units::mass ballast = veh_self.current_chassis_ballast();
    if( ballast > 0_gram ) {
        if( m_total > 0_gram ) {
            const float cx = xf / m_total;
            const float cy = yf / m_total;
            xf += cx * ballast;
            yf += cy * ballast;
        }
        m_total += ballast;
    }

    veh_self.mass_cache = m_total;
    veh_self.mass_dirty = false;

    // If no reall parts remain the weight is zero, and we'd end up with division by zero.
    const float x = veh_self.mass_cache == 0_gram ? 0 : xf / veh_self.mass_cache;
    const float y = veh_self.mass_cache == 0_gram ? 0 : yf / veh_self.mass_cache;
    if( use_precalc ) {
        veh_self.mass_center_precalc.x() = std::round( x );
        veh_self.mass_center_precalc.y() = std::round( y );
    } else {
        veh_self.mass_center_no_precalc.x() = std::round( x );
        veh_self.mass_center_no_precalc.y() = std::round( y );
    }

    veh_self.mass_center_no_precalc_dirty = false;
}
