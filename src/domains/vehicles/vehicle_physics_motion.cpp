#include "vehicle_control.h"
#include "character_action_guard.h"
#include "cata_scope_helpers.h"
#include "mp_client_conn.h"
#include "vpart_position.h"
#include "vpart_range.h"

#include <active_item_cache.h>
#include <calendar.h>
#include <character_id.h>
#include <effect.h>
#include <global_vars.h>
#include <item_location.h>
#include <item_stack.h>
#include <line.h>
#include <magic_enchantment.h>
#include <point.h>
#include <safe_reference.h>
#include <talker.h>
#include <tileray.h>
#include <type_id.h>
#include <units.h>
#include <vehicle_uid.h>
#include <algorithm>
#include <array>
#include <cmath>
#include <complex>
#include <cstdint>
#include <cstdlib>
#include <list>
#include <memory>
#include <numeric>
#include <optional>
#include <queue>
#include <set>
#include <sstream>
#include <tuple>
#include <unordered_map>
#include <unordered_set>
#include <utility>

#include "bionics.h"
#include "bodypart.h"
#include "cached_options.h"
#include "cata_assert.h"
#include "cata_bitset.h"
#include "cata_utility.h"
#include "clzones.h"
#include "colony.h"
#include "coordinates.h"
#include "craft_reservation.h"
#include "creature.h"
#include "creature_tracker.h"
#include "damage.h"
#include "debug.h"
#include "effect_source.h"
#include "enum_traits.h"
#include "enums.h"
#include "event.h"
#include "event_bus.h"
#include "explosion.h"
#include "faction.h"
#include "field_type.h"
#include "flag.h"
#include "flexbuffer_json.h"
#include "game_constants.h"
#include "hsv_color.h"
#include "item_components.h"
#include "item_group.h"
#include "item_uid.h"
#include "itype.h"
#include "json.h"
#include "json_loader.h"
#include "map_iterator.h"
#include "map_scale_constants.h"
#include "mapbuffer.h"
#include "mapdata.h"
#include "material.h"
#include "math_defines.h"
#include "math_parser_diag_value.h"
#include "messages.h"
#include "mod_manager.h"
#include "monster.h"
#include "move_mode.h"
#include "options.h"
#include "output.h"
#include "overmap_ui.h"
#include "overmapbuffer.h"
#include "pimpl.h"
#include "player_activity.h"
#include "pocket_type.h"
#include "proficiency.h"
#include "recipe.h"
#include "ret_val.h"
#include "rng.h"
#include "sounds.h"
#include "string_formatter.h"
#include "submap.h"
#include "talker_vehicle.h"
#include "translation.h"
#include "translations.h"
#include "units_utility.h"
#include "value_ptr.h"
#include "veh_type.h"
#include "vehicle_palette.h"
#include "vehicle_part_location.h"
#include "vehicle_selector.h"
#include "weather.h"
#include "weather_gen.h"
#include "weather_type.h"


#include "domains/vehicles/vehicle_internal.h"
#include "domains/items/item_crafting_ops.h"
#include "domains/map/map_vehicle_ops.h"

using namespace ccb::internal::vehicle_split;

static const fault_id fault_tire_treads( "fault_tire_treads" );

int vehicle::lift_strength( map &here ) const
{
    units::mass mass = total_mass( here );
    return std::max<std::int64_t>( mass / 10000_gram, 1 );
}

units::mass vehicle::total_mass( map &here ) const
{
    // local_center_of_mass() is more frequently called
    // than rotated_center_of_mass().
    // To improve performance, refresh mass_center_no_precalc.
    if( mass_dirty ) {
        calc_mass_center( here, false );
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

units::mass vehicle::weight_on_wheels( map &here ) const
{
    const units::mass vehicle_mass = total_mass( here );
    units::mass animal_mass = 0_gram;
    for( const int e : engines ) {
        const vehicle_part &vp = parts[e];
        if( vp.info().fuel_type == fuel_type_animal ) {
            monster *mon = get_monster( here, e );
            if( mon != nullptr && mon->has_effect( effect_harnessed ) ) {
                animal_mass += mon->get_weight();
            }
        }
    }
    return enchantment_cache.modify_value( enchant_vals::mod::TOTAL_WEIGHT,
                                           vehicle_mass - animal_mass );
}

const point_rel_ms &vehicle::rotated_center_of_mass( map &here ) const
{
    // TODO: Bring back caching of this point
    calc_mass_center( here, true );

    return mass_center_precalc;
}

const point_rel_ms &vehicle::local_center_of_mass( map &here ) const
{
    if( mass_center_no_precalc_dirty ) {
        calc_mass_center( here, false );
    }

    return mass_center_no_precalc;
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

int vehicle::ground_acceleration( map &here, const bool fueled, int at_vel_in_vmi ) const
{
    if( !( engine_on || skidding ) ) {
        return 0;
    }
    int target_vmiph = std::max( { at_vel_in_vmi, 1000, max_velocity( here, fueled ) / 4 } );
    int cmps = vmiph_to_cmps( target_vmiph );
    double weight = to_kilogram( total_mass( here ) );
    if( is_towing() ) {
        vehicle *other_veh = tow_data.get_towed();
        if( other_veh ) {
            weight = weight + to_kilogram( other_veh->total_mass( here ) );
        }
    }
    int engine_power_ratio = units::to_watt( total_power( here, fueled ) ) / weight;
    int accel_at_vel = 100 * 100 * engine_power_ratio / cmps;
    add_msg_debug( debugmode::DF_VEHICLE, "%s: accel at %d vimph is %d", name, target_vmiph,
                   cmps_to_vmiph( accel_at_vel ) );
    return cmps_to_vmiph( accel_at_vel );
}

int vehicle::rotor_acceleration( map &here, const bool fueled, int at_vel_in_vmi ) const
{
    ( void )at_vel_in_vmi;
    if( !( engine_on || is_flying ) ) {
        return 0;
    }
    // Horizontal thrust comes from rotors and/or aircraft propellers.  An airship
    // with no propeller gets no forward acceleration at all, matching CBN.
    const double thrust = total_aircraft_thrust( here, fueled );
    if( thrust <= 0.0 ) {
        return 0;
    }
    const int accel_at_vel = 100 * thrust / to_kilogram( total_mass( here ) );
    return cmps_to_vmiph( accel_at_vel );
}

int vehicle::water_acceleration( map &here, const bool fueled, int at_vel_in_vmi ) const
{
    if( !( engine_on || skidding ) ) {
        return 0;
    }
    int target_vmiph = std::max( { at_vel_in_vmi, 1000, max_water_velocity( here, fueled ) / 4 } );
    int cmps = vmiph_to_cmps( target_vmiph );
    double weight = to_kilogram( total_mass( here ) );
    if( is_towing() ) {
        vehicle *other_veh = tow_data.get_towed();
        if( other_veh ) {
            weight = weight + to_kilogram( other_veh->total_mass( here ) );
        }
    }
    int engine_power_ratio = units::to_watt( total_power( here, fueled ) ) / weight;
    int accel_at_vel = 100 * 100 * engine_power_ratio / cmps;
    add_msg_debug( debugmode::DF_VEHICLE, "%s: water accel at %d vimph is %d", name, target_vmiph,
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
        return water_acceleration( here, fueled, at_vel_in_vmi );
    } else if( is_aircraft( here ) && is_flying ) {
        return rotor_acceleration( here, fueled, at_vel_in_vmi );
    }
    return ground_acceleration( here, fueled, at_vel_in_vmi );
}

int vehicle::current_acceleration( map &here, const bool fueled ) const
{
    return acceleration( here, fueled, std::abs( velocity ) );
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
int vehicle::max_ground_velocity( map &here, const bool fueled ) const
{
    int total_engine_w = units::to_watt( total_power( here, fueled ) );
    double c_rolling_drag = coeff_rolling_drag( here );
    double max_in_mps = simple_cubic_solution( coeff_air_drag(), c_rolling_drag,
        c_rolling_drag * vehicles::rolling_constant_to_variable,
        -total_engine_w );
    add_msg_debug( debugmode::DF_VEHICLE,
                   "%s: power %d, c_air %3.2f, c_rolling %3.2f, max_in_mps %3.2f",
                   name, total_engine_w, coeff_air_drag(), c_rolling_drag, max_in_mps );
    return mps_to_vmiph( max_in_mps );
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
int vehicle::max_water_velocity( map &here, const bool fueled ) const
{
    int total_engine_w = units::to_watt( total_power( here, fueled ) );
    double total_drag = coeff_water_drag( here ) + coeff_air_drag();
    double max_in_mps = std::cbrt( total_engine_w / total_drag );
    add_msg_debug( debugmode::DF_VEHICLE,
                   "%s: power %d, c_air %3.2f, c_water %3.2f, water max_in_mps %3.2f",
                   name, total_engine_w, coeff_air_drag(), coeff_water_drag( here ), max_in_mps );
    return mps_to_vmiph( max_in_mps );
}

int vehicle::max_rotor_velocity( map &here, const bool fueled ) const
{
    // Top speed is reached when all available thrust overcomes air drag:
    // F_thrust = c_air_drag * v^2  ->  v = sqrt( F_thrust / c_air_drag )
    const double thrust = total_aircraft_thrust( here, fueled );
    if( thrust <= 0.0 ) {
        return 0;
    }
    const double max_air_mps = std::sqrt( thrust / coeff_air_drag() );
    if( is_airship( here ) ) {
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
    if( is_flying && is_aircraft( here ) ) {
        return max_rotor_velocity( here, fueled );
    } else if( is_watercraft() ) {
        return max_water_velocity( here, fueled );
    } else {
        return max_ground_velocity( here, fueled );
    }
}

int vehicle::max_reverse_velocity( map &here, const bool fueled ) const
{
    int max_vel = max_velocity( here, fueled );
    if( has_engine_type( fuel_type_battery, true ) ) {
        // Electric motors can go in reverse as well as forward
        return -max_vel;
    } else {
        // All other motive powers do poorly in reverse
        return -max_vel / 4;
    }
}

// the same physics as max_ground_velocity, but with a smaller engine power
int vehicle::safe_ground_velocity( map &here, const bool fueled ) const
{
    int effective_engine_w = units::to_watt( total_power( here, fueled, true ) );
    double c_rolling_drag = coeff_rolling_drag( here );
    double safe_in_mps = simple_cubic_solution( coeff_air_drag(), c_rolling_drag,
        c_rolling_drag * vehicles::rolling_constant_to_variable,
        -effective_engine_w );
    return mps_to_vmiph( safe_in_mps );
}

int vehicle::safe_rotor_velocity( map &here, const bool fueled ) const
{
    const double thrust = total_aircraft_thrust( here, fueled, true );
    if( thrust <= 0.0 ) {
        return 0;
    }
    const double safe_air_mps = std::sqrt( thrust / coeff_air_drag() );
    if( is_airship( here ) ) {
        return std::min( 4501, mps_to_vmiph( safe_air_mps ) );
    }
    return std::min( 22501, mps_to_vmiph( safe_air_mps ) );
}

// the same physics as max_water_velocity, but with a smaller engine power
int vehicle::safe_water_velocity( map &here, const bool fueled ) const
{
    int total_engine_w = units::to_watt( total_power( here, fueled, true ) );
    double total_drag = coeff_water_drag( here ) + coeff_air_drag();
    double safe_in_mps = std::cbrt( total_engine_w / total_drag );
    return mps_to_vmiph( safe_in_mps );
}

int vehicle::safe_velocity( map &here, const bool fueled ) const
{
    if( is_flying && is_aircraft( here ) ) {
        return safe_rotor_velocity( here, fueled );
    } else if( is_watercraft() ) {
        return safe_water_velocity( here, fueled );
    } else {
        return safe_ground_velocity( here, fueled );
    }
}

int vehicle::wheel_area() const
{
    int total_area = 0;
    for( const int wheel_index : wheelcache ) {
        total_area += parts[wheel_index].contact_area();
    }

    return total_area;
}

float vehicle::average_offroad_rating() const
{
    if( wheelcache.empty() ) {
        return 0.0f;
    }
    float total_rating = 0.0f;
    for( const int wheel_index : wheelcache ) {
        const vehicle_part &vp = part( wheel_index );
        total_rating += vp.info().wheel_info->offroad_rating;
    }
    return total_rating / wheelcache.size();
}

float vehicle::k_traction( map &here, float wheel_traction_area ) const
{
    return k_traction( here, wheel_traction_area, weight_on_wheels( here ) );
}

float vehicle::k_traction( map &here, float wheel_traction_area, units::mass mass ) const
{
    if( in_deep_water ) {
        return can_float( here ) ? 1.0f : -1.0f;
    }
    if( is_flying ) {
        return is_aircraft( here ) ? 1.0f : -1.0f;
    }
    if( is_watercraft() && can_float( here ) ) {
        return 1.0f;
    }

    const float fraction_without_traction = 1.0f - wheel_traction_area / wheel_area();
    if( fraction_without_traction == 0 ) {
        return 1.0f;
    }
    const float mass_penalty = fraction_without_traction * to_kilogram( mass );
    float traction = std::min( 1.0f, wheel_traction_area / mass_penalty );
    add_msg_debug( debugmode::DF_VEHICLE, "%s has traction %.2f", name, traction );

    // For now make it easy until it gets properly balanced: add a low cap of 0.1
    return std::max( 0.1f, traction );
}

int vehicle::drag_str_req_at( map &here, const tripoint_bub_ms &tile_pos,
                              units::mass projected_mass ) const
{
    const int max_str = projected_mass / 10_kilogram;
    if( !sufficient_wheel_config() ) {
        return max_str;
    }
    const int n = static_cast < int >( wheelcache.size() );
    const int base = max_str / 10;
    int mc = 0;
    for( const int p : wheelcache ) {
        const tripoint_bub_ms wp = tile_pos + part( p ).precalc[0];
        // Exclude self: at current position the vehicle is on the tile;
        // at a hypothetical position there is no vehicle, so this is a no-op.
        const int mapcost = here.move_cost( wp, this );
        mc += base * mapcost / n;
    }
    const int eff = ( n > 4 || n == 1 ) ? 4 : n;
    int str_req = mc / eff + 1;
    const float wta = ccb::domains::maps::vehicle_wheel_traction( here,  *this, tile_pos );
    str_req = static_cast < int >( str_req / k_traction( here, wta, projected_mass ) );
    return std::min( str_req, max_str );
}

int vehicle::drag_str_req_at( map &here, const tripoint_bub_ms &tile_pos ) const
{
    return drag_str_req_at( here, tile_pos, total_mass( here ) );
}

units::power vehicle::static_drag( bool actual ) const
{
    bool is_actively_towed = is_towed();
    if( is_actively_towed ) {
        vehicle *towing_veh = tow_data.get_towed_by();
        if( !towing_veh ) {
            is_actively_towed = false;
        } else {
            const int tow_index = get_tow_part();
            if( tow_index == -1 ) {
                is_actively_towed = false;
            } else {
                const int other_tow_index = towing_veh->get_tow_part();
                if( other_tow_index == -1 ) {
                    is_actively_towed = false;
                } else {
                    const tripoint_abs_ms towed_tow_point = abs_part_pos( tow_index );
                    const tripoint_abs_ms tower_tow_point =  towing_veh->abs_part_pos(
                            other_tow_index );
                    is_actively_towed = rl_dist( towed_tow_point, tower_tow_point ) >= 6;
                }
            }
        }
    }

    return extra_drag + ( actual && !engine_on && !is_actively_towed ? -1500_W : 0_W );
}

float vehicle::strain( map &here ) const
{
    if( velocity == 0.0 ) {
        return 0.0f;
    }
    int mv = max_velocity( here );
    int sv = safe_velocity( here );
    if( mv <= sv ) {
        mv = sv + 1;
    }
    if( velocity < sv && velocity > -sv ) {
        return 0;
    } else {
        return static_cast < float >( std::abs( velocity ) - sv ) / static_cast < float >( mv - sv );
    }
}

bool vehicle::sufficient_wheel_config() const
{
    if( wheelcache.empty() ) {
        // No wheels!
        return false;
    } else if( wheelcache.size() == 1 ) {
        //Has to be a stable wheel, and one wheel can only support a 1-3 tile vehicle
        if( !part( wheelcache[0] ).info().has_flag( "STABLE" ) ||
            all_parts_at_location( vpart_location_structure ).size() > 3 ) {
            return false;
        }
    }
    return true;
}

bool vehicle::balanced_wheel_config( map &here ) const
{
    // Check center of mass inside wheels convex hull
    const point_rel_ms &com = local_center_of_mass( here );

    // Calculate angle from COM to each wheel
    std::vector < double > angles;
    for( const int &w : wheelcache ) {
        const point_rel_ms &pt = parts[ w ].mount;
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

bool vehicle::valid_wheel_config( map &here ) const
{
    return sufficient_wheel_config() && balanced_wheel_config( here );
}

float vehicle::steering_effectiveness( map &here ) const
{
    if( in_deep_water ) {
        // I'M ON A BOAT
        return can_float( here ) ? 1.0f : 0.0f;
    }
    if( is_flying ) {
        // I'M IN THE AIR
        return is_aircraft( here ) ? 1.0f : 0.0f;
    }
    // irksome special case for boats in shallow water
    if( is_watercraft() && can_float( here ) ) {
        return 1.0f;
    }

    if( steering.empty() ) {
        return -1.0f; // No steering installed
    }
    // no steering if only steering part is animal harness without animal in it
    const vehicle_part &vp = parts[steering[0]];
    if( steering.size() == 1 && vp.info().fuel_type == fuel_type_animal &&
        !get_harnessed_animal( here ) ) {
        return -2.0f;
    }

    // total_steering_capacity is a sum of its parts. Each wheel contributes proportional to the total amount of wheels.
    // e.g. a 4-wheeled vehicle with 1 wheel at 0 total capacity has 0.25+0.25+0.25+0 = 75% total steering.
    // A 3-wheeled vehicle with wheels at 33%, 67%, and 100% has 0.11 + 0.22 + 0.33 = ~67% total capacity.
    float total_steering_capacity = 0.0f;
    for( const int p : steering ) {
        const vehicle_part &vp = parts[p];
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
        total_steering_capacity += ( 1.0f / steering.size() ) * part_steer_capacity;
    }

    return total_steering_capacity;
}

float vehicle::handling_difficulty( map &here ) const
{
    const float steer = std::max( 0.0f, steering_effectiveness( here ) );
    const float ktraction = k_traction( here, ccb::domains::maps::vehicle_wheel_traction( here,  *this ) );
    const float aligned = std::max( 0.0f, 1.0f - ( face_vec() - dir_vec() ).magnitude() );

    // TestVehicle: perfect steering, moving on road at 100 mph (25 tiles per turn) = 0.0
    // TestVehicle but on grass (0.75 friction) = 2.5
    // TestVehicle but with bad steering (0.5 steer) = 5
    // TestVehicle but on fungal bed (0.5 friction) and bad steering = 10
    // TestVehicle but turned 90 degrees during this turn (0 align) = 10
    const float diff_mod = ( 1.0f - steer ) + ( 1.0f - ktraction ) + ( 1.0f - aligned );
    return enchantment_cache.modify_value( enchant_vals::mod::TURNING_DIFFICULTY,
                                           velocity * diff_mod / vehicles::vmiph_per_tile );
}

void vehicle::invalidate_mass()
{
    mass_dirty = true;
    mass_center_precalc_dirty = true;
    mass_center_no_precalc_dirty = true;
    // Anything that affects mass will also affect the pivot
    pivot_dirty = true;
    coeff_rolling_dirty = true;
    coeff_water_dirty = true;
}

void vehicle::calc_mass_center( map &here, bool use_precalc ) const
{
    units::quantity < float, units::mass::unit_type > xf;
    units::quantity < float, units::mass::unit_type > yf;
    units::mass m_total = 0_gram;
    for( const vpart_reference &vp : get_all_parts() ) {
        const size_t i = vp.part_index();
        if( vp.part().removed || vp.part().is_fake ) {
            continue;
        }

        units::mass m_part = 0_gram;
        units::mass m_part_items = 0_gram;
        m_part += vp.part().base.weight();
        for( const item &j : get_items( vp.part() ) ) {
            m_part_items += j.weight();
        }
        for( const item &j : get_tools( vp.part() ) ) {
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

        if( vp.has_feature( VPFLAG_BOARDABLE ) ) {
            const Character *p = get_passenger( i );
            const monster *z = get_monster( here,  i );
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

    mass_cache = m_total;
    mass_dirty = false;

    // If no reall parts remain the weight is zero, and we'd end up with division by zero.
    const float x = mass_cache == 0_gram ? 0 : xf / mass_cache;
    const float y = mass_cache == 0_gram ? 0 : yf / mass_cache;
    if( use_precalc ) {
        mass_center_precalc.x() = std::round( x );
        mass_center_precalc.y() = std::round( y );
    } else {
        mass_center_no_precalc.x() = std::round( x );
        mass_center_no_precalc.y() = std::round( y );
    }

    mass_center_no_precalc_dirty = false;
}
