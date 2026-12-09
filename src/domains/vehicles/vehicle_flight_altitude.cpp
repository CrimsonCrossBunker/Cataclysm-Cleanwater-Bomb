#include "domains/vehicles/vehicle.h"
#include "domains/vehicles/vehicle_drivetrain.h"

#include <algorithm>
#include <cmath>
#include <optional>
#include <vector>

#include "domains/character/character.h"
#include "domains/creatures/creature_tracker.h"
#include "domains/items/itype.h"
#include "domains/map/map.h"
#include "domains/map/map_fields_scent_ops.h"
#include "domains/map/map_vehicle_ops.h"
#include "domains/map/mapdata.h"
#include "domains/systems/messages.h"
#include "domains/systems/translations.h"
#include "domains/systems/units.h"
#include "domains/vehicles/veh_type.h"
#include "domains/vehicles/vehicle_fuel_solver.h"
#include "domains/vehicles/vehicle_internal.h"
#include "domains/vehicles/vehicle_kinematics.h"
#include "domains/vehicles/vehicle_topology_ops.h"
#include "sim/world/world_runtime.h"

namespace
{

constexpr double altitude_limit_m = 15000.0;
constexpr int translational_lift_speed = 1800; // hundredths of mph
constexpr double translational_lift_factor = 1.15;

int flight_part_limit( const std::vector<int> &indices,
                       const std::vector<vehicle_part> &parts, bool rotor )
{
    int ceiling = static_cast<int>( altitude_limit_m );
    for( const int index : indices ) {
        const vehicle_part &vp = parts[index];
        if( vp.is_fake || vp.removed ) {
            continue;
        }
        ceiling = std::min( ceiling, rotor ? vp.info().rotor_info->max_flight_altitude_m :
                            vp.info().balloon_info->max_flight_altitude_m );
    }
    return ceiling;
}

template <typename LiftFn>
std::optional<int> find_altitude_ceiling( double weight, int limit, const LiftFn &lift )
{
    int low = -500;
    if( limit < low || lift( low ) <= weight ) {
        return std::nullopt;
    }
    while( low < limit ) {
        const int mid = low + ( limit - low + 1 ) / 2;
        if( lift( mid ) > weight ) {
            low = mid;
        } else {
            limit = mid - 1;
        }
    }
    return low;
}

bool atlas_tile_is_safe( const vehicle &veh, const map &here, const creature_tracker *creatures,
                         const tripoint_bub_ms &tile )
{
    if( !here.inbounds( tile ) ) {
        return false;
    }
    const optional_vpart_position other = here.veh_at( tile );
    const Creature *creature = creatures != nullptr ? creatures->creature_at( tile ) : nullptr;
    return here.passable_ter_furn( tile ) &&
           !ccb::domains::maps::get_impassable_field_at( here, tile ).has_value() &&
           ( !other || &other->vehicle() == &veh ) &&
           ( !creature || ( other && &other->vehicle() == &veh ) );
}

bool atlas_part_clearance_ok( const vehicle &veh, map &here, const creature_tracker *creatures,
                              const vehicle_part &part, const tripoint_rel_ms &dp,
                              const tripoint_rel_ms &displacement, int command, bool landing,
                              double target )
{
    const tripoint_bub_ms p = here.get_bub( part.next_pos );
    if( !atlas_tile_is_safe( veh, here, creatures, p ) ) {
        return false;
    }
    if( dp.z() != 0 && dp.xy() != point_rel_ms::zero &&
        !atlas_tile_is_safe( veh, here, creatures, p - tripoint( 0, 0, dp.z() ) ) &&
        !atlas_tile_is_safe( veh, here, creatures, here.get_bub( part.next_pos - displacement.xy() ) ) ) {
        return false;
    }
    if( part.info().has_flag( VPFLAG_ROTOR ) ) {
        const int radius = static_cast<int>( std::lround( part.info().rotor_info->rotor_diameter / 2.0 ) );
        for( const tripoint_bub_ms &tile : here.points_in_radius( p, radius ) ) {
            if( !atlas_tile_is_safe( veh, here, creatures, tile ) ) {
                return false;
            }
        }
    }
    if( part.info().location != ccb::internal::vehicle_split::vpart_location_structure ) {
        return true;
    }
    const double surface = ccb::domains::vehicles::drivetrain::ground_elevation_m( here, p );
    const bool has_floor = !here.has_flag_ter_or_furn( ter_furn_flag::TFLAG_NO_FLOOR, p );
    if( landing && part.mount_level == 0 ) {
        return has_floor && !here.has_flag_ter( ter_furn_flag::TFLAG_SWIMMABLE, p ) &&
               std::abs( surface - target ) <= 0.5;
    }
    const double part_height = target + part.mount_level * ccb::domains::vehicles::drivetrain::floor_height_m;
    if( has_floor && surface >= part_height ) {
        return false;
    }
    const tripoint_bub_ms below = p + tripoint::below;
    if( here.inbounds( below ) && !here.passable_ter_furn( below ) &&
        ccb::domains::vehicles::drivetrain::ground_elevation_m( here, below ) +
        ccb::domains::vehicles::drivetrain::floor_height_m > part_height &&
        !( command > 0 && dp.xy() == point_rel_ms::zero && !veh.is_flying && part.mount_level == 0 ) ) {
        return false;
    }
    return true;
}

} // namespace

namespace ccb::domains::vehicles::drivetrain
{

double ground_elevation_m( const map &/*here*/, const tripoint_bub_ms &pos )
{
    // Clean Batch B seam: Track-C1 swaps this to north_america::surface_elevation.
    return pos.z() * floor_height_m;
}

double air_density_ratio_at_height( double altitude_m )
{
    const double clamped = std::max( 0.0, 1.0 - 2.25577e-5 * altitude_m );
    return std::pow( clamped, 4.25588 );
}

bool within_altitude_limits( double altitude_m )
{
    return std::isfinite( altitude_m ) && altitude_m >= -500.0 && altitude_m <= altitude_limit_m;
}

double propulsor_thrust( units::power power, double disk_area, double altitude_m )
{
    const double horsepower = 0.00134102 * units::to_watt( power );
    if( disk_area <= 0.0 || horsepower <= 0.0 ) {
        return 0.0;
    }
    const double density = air_density_ratio_at_height( altitude_m );
    return 8.8658 * std::pow( horsepower / disk_area, -0.3107 ) * horsepower * 4.45 *
           std::cbrt( density );
}

} // namespace ccb::domains::vehicles::drivetrain

std::optional<double> vehicle::flight_altitude() const
{
    return is_flying ? flight_altitude_m : std::nullopt;
}

double vehicle::operating_altitude( const map &here ) const
{
    if( const std::optional<double> flight_height = flight_altitude() ) {
        return *flight_height;
    }
    return ccb::domains::vehicles::drivetrain::ground_elevation_m( here, pos_bub( here ) );
}

units::power vehicle::total_power_at_altitude( map &here, bool fueled, bool safe,
        double altitude_m ) const
{
    const double density = ccb::domains::vehicles::drivetrain::air_density_ratio_at_height( altitude_m );
    units::power pwr = 0_W;
    int count = 0;

    for( const int p : engines ) {
        const vehicle_part &vp = parts[p];
        if( !ccb::domains::vehicles::fuel::is_engine_on( *this, vp ) ||
            ( fueled && !ccb::domains::vehicles::fuel::engine_fuel_left( *this, here, vp ) ) ) {
            continue;
        }
        int m2c = safe ? vp.info().engine_info->m2c : 100;
        if( vp.has_fault_flag( "REDUCE_ENG_POWER" ) ) {
            m2c *= 0.6;
        }
        units::power output = ccb::domains::vehicles::fuel::part_vpower_w( *this, here, vp ) * m2c / 100;
        const vpslot_engine &engine = *vp.info().engine_info;
        if( engine.turbine ) {
            output *= std::min( 1.0, std::pow( density, 0.7 ) );
        } else if( ccb::domains::vehicles::fuel::is_engine_type_combustion( *this, vp ) &&
                   !vp.info().fuel_type.is_null() && vp.info().fuel_type->phase != phase_id::SOLID ) {
            const double rated_density = engine.altitude_compensation_m > 0 ?
                                         ccb::domains::vehicles::drivetrain::air_density_ratio_at_height(
                                             engine.altitude_compensation_m ) :
                                         1.0;
            output *= std::min( 1.0, density / rated_density );
        }
        pwr += output;
        count++;
    }
    for( const int p : alternators ) {
        const vehicle_part &vp = parts[p];
        if( ccb::domains::vehicles::fuel::is_alternator_on( *this, here, vp ) ) {
            pwr += ccb::domains::vehicles::fuel::part_vpower_w( *this, here, vp );
        }
    }
    pwr = std::max( 0_W, pwr );
    if( count > 1 && !uses_road_transmission() && !tags.count( "DRIVELINE_REQUIRED" ) ) {
        pwr = pwr * 4 / ( 4 + count - 1 );
    }
    return pwr;
}

double vehicle::rotor_disk_area() const
{
    double area = 0.0;
    for( const int rotor : rotors ) {
        const vehicle_part &vp = parts[rotor];
        if( vp.is_fake || !vp.is_available() ) {
            continue;
        }
        const double diameter = ( vp.info().rotor_info->rotor_diameter + vp.info().bonus ) * 3.28084;
        area += ( M_PI / 4 ) * diameter * diameter * vp.health_percent();
    }
    return area;
}

double vehicle::rotor_lift_at_altitude( map &here, bool fueled, bool safe, double altitude_m,
        double disk_area ) const
{
    if( disk_area <= 0.0 ) {
        return 0.0;
    }
    return ccb::domains::vehicles::drivetrain::propulsor_thrust(
               total_power_at_altitude( here, fueled, safe, altitude_m ), disk_area, altitude_m );
}

double vehicle::rotor_ground_effect( const map &here, const tripoint_bub_ms &position,
                                     double altitude_m ) const
{
    int diameter = 0;
    for( const int rotor : rotors ) {
        const vehicle_part &vp = parts[rotor];
        if( !vp.is_fake && vp.is_available() ) {
            diameter = std::max( diameter, vp.info().rotor_info->rotor_diameter + vp.info().bonus );
        }
    }
    if( diameter <= 0 ) {
        return 1.0;
    }
    double clearance = diameter;
    const int search_depth = static_cast<int>( std::ceil(
                                 diameter / ccb::domains::vehicles::drivetrain::floor_height_m ) );
    for( int z = std::min( position.z(), here.max_z() );
         z >= std::max( here.min_z(), position.z() - search_depth ); --z ) {
        const tripoint_bub_ms below( position.xy(), z );
        if( !here.inbounds( below ) ||
            here.has_flag_ter_or_furn( ter_furn_flag::TFLAG_NO_FLOOR, below ) ) {
            continue;
        }
        const double floor = ccb::domains::vehicles::drivetrain::ground_elevation_m( here, below );
        if( altitude_m >= floor ) {
            clearance = std::min( altitude_m - floor, static_cast<double>( diameter ) );
            break;
        }
    }
    return 1.0 + 0.12 * ( 1.0 - clearance / diameter );
}

bool vehicle::can_climb_to( map &here, const tripoint_bub_ms &position, double altitude_m ) const
{
    const double weight = to_kilogram( total_mass( here ) ) * 9.8;
    if( !balloons.empty() && altitude_m <= flight_part_limit( balloons, parts, false ) &&
        total_balloon_lift() *
        ccb::domains::vehicles::drivetrain::air_density_ratio_at_height( altitude_m ) > weight ) {
        return true;
    }
    if( rotors.empty() || altitude_m > flight_part_limit( rotors, parts, true ) ) {
        return false;
    }
    const double lift_factor = std::abs( velocity ) >= translational_lift_speed ?
                               translational_lift_factor : rotor_ground_effect( here, position, altitude_m );
    return rotor_lift_at_altitude( here, true, false, altitude_m, rotor_disk_area() ) * lift_factor >
           weight;
}

std::optional<vehicle::flight_limits> vehicle::estimate_flight_limits( map &here ) const
{
    if( rotors.empty() && balloons.empty() ) {
        return std::nullopt;
    }
    const double weight = to_kilogram( total_mass( here ) ) * 9.8;
    const bool rotorcraft = !rotors.empty();
    const double static_buoyancy = total_balloon_lift();
    const int balloon_limit = balloons.empty() ? 0 : flight_part_limit( balloons, parts, false );
    const auto balloon_ceiling = find_altitude_ceiling( weight, balloon_limit,
    [static_buoyancy]( int altitude ) {
        return static_buoyancy *
               ccb::domains::vehicles::drivetrain::air_density_ratio_at_height( altitude );
    } );
    if( !rotorcraft ) {
        return flight_limits{ balloon_limit, balloon_ceiling, balloon_ceiling, false };
    }
    const int rotor_limit = flight_part_limit( rotors, parts, true );
    const double disk_area = rotor_disk_area();
    const auto rotor_lift = [&]( int altitude ) {
        return rotor_lift_at_altitude( here, false, false, altitude, disk_area );
    };
    const auto rotor_hover = find_altitude_ceiling( weight, rotor_limit, rotor_lift );
    const auto rotor_climb = find_altitude_ceiling( weight, rotor_limit, [&]( int altitude ) {
        return rotor_lift( altitude ) * translational_lift_factor;
    } );
    return flight_limits{ std::max( rotor_limit, balloon_limit ),
                          std::max( balloon_ceiling, rotor_climb ),
                          std::max( balloon_ceiling, rotor_hover ), true };
}

bool vehicle::change_speed_on_grade( map &here, const tripoint_bub_ms &from,
                                     const tripoint_bub_ms &to, float traction )
{
    const double distance = std::hypot( to.x() - from.x(), to.y() - from.y() );
    if( distance <= 0.0 ) {
        return true;
    }
    const double rise = ccb::domains::vehicles::drivetrain::ground_elevation_m( here, to ) -
                        ccb::domains::vehicles::drivetrain::ground_elevation_m( here, from );
    const double grade = rise / distance;
    if( std::abs( grade ) < 0.02 ) {
        return true;
    }
    const double run_factor = std::hypot( 1.0, grade );
    const double speed = std::abs( vmiph_to_mps( velocity ) );
    const double mass = std::max( 1.0, static_cast<double>( to_kilogram( total_mass( here ) ) ) );
    const vehicle *towed = is_towing() ? tow_data.get_towed() : nullptr;
    const double train_mass = mass + ( towed ? to_kilogram( towed->total_mass( here ) ) : 0.0 );
    const bool rail = ccb::domains::vehicles::kinematics::can_use_rails( *this, here );

    constexpr double gravity = 9.81;
    const double opposing = train_mass * gravity * grade / run_factor;
    const bool paved = here.has_flag_ter( ter_furn_flag::TFLAG_ROAD, from );
    const double grip = rail ? 0.25 : paved ? 0.75 :
                        std::clamp( static_cast<double>(
                                        ccb::domains::vehicles::kinematics::average_offroad_rating( *this ) ), 0.15, 0.7 );
    const double adhesion = grip * traction * mass * gravity / run_factor;
    const double crawl = ccb::domains::vehicles::fuel::has_engine_type(
                             *this, ccb::internal::vehicle_split::fuel_type_battery, true ) ? 1.5 : 2.5;
    const double drive = engine_on && !skidding ? wheel_drive_force( here, speed ) : 0;
    const double available = std::min( drive, adhesion );
    if( grade > 1.0 || grade < -1.0 ||
        ( grade > 0.0 && opposing > available &&
          0.5 * train_mass * speed * speed < ( opposing - available ) * distance * run_factor ) ) {
        return false;
    }
    const double next_squared = speed * speed - 2.0 * gravity * rise;
    const double at_speed = opposing <= available && drive > 0.0 ?
                            std::max( next_squared, std::min( speed * speed, crawl * crawl ) ) :
                            next_squared;
    velocity = ( velocity < 0 ? -1 : 1 ) * mps_to_vmiph( std::sqrt( std::max( 0.0, at_speed ) ) );
    return true;
}

vehicle *vehicle::move_atlas_aircraft( map &here, tripoint_rel_ms dp, const tileray &facing,
                                       Character *pilot )
{
    const tripoint_bub_ms from = pos_bub( here );
    const int command = dp.z();
    const double current = flight_altitude_m ? *flight_altitude_m :
                           ccb::domains::vehicles::drivetrain::ground_elevation_m( here, from );
    double target = current + command * 2.0;
    const tripoint_bub_ms over = from + dp.xy();
    const double base = ccb::domains::vehicles::drivetrain::ground_elevation_m(
                            here, tripoint_bub_ms( over.xy(), 0 ) );
    if( !here.inbounds( over ) ||
        !ccb::domains::vehicles::drivetrain::within_altitude_limits( target ) ) {
        return this;
    }

    int target_z = static_cast<int>( std::ceil( ( target - base - 0.01 ) /
                                     ccb::domains::vehicles::drivetrain::floor_height_m ) );
    bool landing = false;
    if( command < 0 ) {
        for( const int z : {
                 from.z(), from.z() - 1
             } ) {
            const tripoint_bub_ms below( over.xy(), z );
            if( !here.inbounds( below ) ||
                here.has_flag_ter_or_furn( ter_furn_flag::TFLAG_NO_FLOOR, below ) ) {
                continue;
            }
            const double height = ccb::domains::vehicles::drivetrain::ground_elevation_m( here, below );
            if( target <= height && height <= current ) {
                target = height;
                target_z = z;
                landing = true;
                break;
            }
        }
    }
    const tripoint_bub_ms destination( over.xy(), target_z );
    if( command > 0 && !can_climb_to( here, destination, target ) ) {
        if( pilot ) {
            pilot->add_msg_if_player( m_bad, _( "The %s has reached its climb limit." ), name );
        }
        return this;
    }
    const auto blocked = [&]() {
        if( pilot ) {
            pilot->add_msg_if_player( m_warning, _( "There is no safe clearance for that flight path." ) );
        }
        if( command == 0 ) {
            stop( here );
        }
        return this;
    };
    dp.z() = target_z - from.z();
    if( !here.inbounds( destination ) || std::abs( dp.z() ) > 1 ||
        ( !landing && target <= base && from.z() >= 0 ) || ( landing && velocity != 0 ) ) {
        return blocked();
    }

    ccb::domains::vehicles::topology::precalc_mounts(
        *this, 1, skidding ? turn_dir : facing.dir(),
        ccb::domains::vehicles::kinematics::pivot_point( *this, here ) );
    const tripoint_rel_ms displacement =
        dp - ccb::domains::vehicles::kinematics::pivot_displacement( *this );
    ccb::domains::vehicles::topology::part_project_points( *this, displacement );
    const creature_tracker *creatures = world() != nullptr ? world()->creatures()
                                        : ( here.world() != nullptr ? here.world()->creatures() : nullptr );
    for( const vehicle_part &part : parts ) {
        if( part.removed || !part.is_real_or_active_fake() ||
            ( part.info().location != ccb::internal::vehicle_split::vpart_location_structure &&
              !part.info().has_flag( VPFLAG_ROTOR ) ) ) {
            continue;
        }
        if( !atlas_part_clearance_ok( *this, here, creatures, part, dp, displacement, command,
                                      landing, target ) ) {
            return blocked();
        }
    }

    const std::optional<double> previous = flight_altitude_m;
    flight_altitude_m = target;
    is_flying = true;
    if( dp != tripoint_rel_ms::zero ) {
        vehicle *const moved = ccb::domains::maps::move_vehicle( here, *this, dp, facing );
        if( !moved ) {
            return nullptr;
        }
        if( moved->pos_bub( here ).z() != target_z ) {
            moved->flight_altitude_m = previous;
            return moved;
        }
        if( moved != this ) {
            return moved;
        }
    }
    if( landing ) {
        flight_altitude_m.reset();
        is_flying = false;
        vertical_velocity = 0;
        ccb::domains::vehicles::kinematics::check_falling_or_floating( *this );
    }
    return this;
}
