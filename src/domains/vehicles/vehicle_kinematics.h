#pragma once
#ifndef CATA_SRC_DOMAINS_VEHICLES_VEHICLE_KINEMATICS_H
#define CATA_SRC_DOMAINS_VEHICLES_VEHICLE_KINEMATICS_H

// Stateless vehicle mass, traction, aerodynamics/buoyancy, steering, propulsion, and towing solvers.

#include <optional>

#include "domains/systems/coordinates.h"
#include "domains/map/line.h"
#include "domains/systems/units.h"
#include "domains/vehicles/vehicle_turning.h"

class Character;
class map;
class vehicle;
class vpart_info;
struct vehicle_part;
enum class ter_furn_flag : int;

namespace ccb::domains::vehicles::kinematics
{
void refresh_pivot( const vehicle &veh_self, map &here );
void calc_mass_center( const vehicle &veh_self, map &here, bool precalc );
void invalidate_towing( vehicle &veh_self, map &here, bool first_vehicle = false, Character *remover = nullptr );
void do_towing_move( vehicle &veh_self, map &here );
bool tow_cable_too_far( const vehicle &veh_self );
bool no_towing_slack( const vehicle &veh_self );
int get_tow_part( const vehicle &veh_self );
void set_tow_directions( vehicle &veh_self );
void invalidate_mass( vehicle &veh_self );
units::mass weight_on_wheels( const vehicle &veh_self, map &here );
const point_rel_ms &rotated_center_of_mass( const vehicle &veh_self, map &here );
const point_rel_ms &local_center_of_mass( const vehicle &veh_self, map &here );
const point_rel_ms &pivot_point( const vehicle &veh_self, map &here );
point_rel_ms pivot_displacement( const vehicle &veh_self );
units::power total_power( const vehicle &veh_self, map &here, bool fueled = true, bool safe = false );
int ground_acceleration( const vehicle &veh_self, map &here, bool fueled = true, int at_vel_in_vmi = -1 );
int water_acceleration( const vehicle &veh_self, map &here, bool fueled = true, int at_vel_in_vmi = -1 );
int rotor_acceleration( const vehicle &veh_self, map &here, bool fueled = true, int at_vel_in_vmi = -1 );
int current_acceleration( const vehicle &veh_self, map &here, bool fueled = true );
int max_ground_velocity( const vehicle &veh_self, map &here, bool fueled = true );
int max_water_velocity( const vehicle &veh_self, map &here, bool fueled = true );
int max_rotor_velocity( const vehicle &veh_self, map &here, bool fueled = true );
int safe_ground_velocity( const vehicle &veh_self, map &here, bool fueled = true );
int safe_rotor_velocity( const vehicle &veh_self, map &here, bool fueled = true );
int safe_water_velocity( const vehicle &veh_self, map &here, bool fueled = true );
int wheel_area( const vehicle &veh_self );
float average_offroad_rating( const vehicle &veh_self );
double coeff_air_drag( const vehicle &veh_self );
double coeff_balloon_drag( const vehicle &veh_self );
double coeff_rolling_drag( const vehicle &veh_self, map &here );
double coeff_water_drag( const vehicle &veh_self, map &here );
double water_hull_height( const vehicle &veh_self, map &here );
double water_draft( const vehicle &veh_self, map &here );
double foward_thrust_of_propellers( const vehicle &veh_self, map &here, bool fuelled, bool safe = false );
double total_aircraft_thrust( const vehicle &veh_self, map &here, bool fuelled, bool safe = false );
int get_z_change( const vehicle &veh_self );
void set_flying( vehicle &veh_self, bool new_flying_value );
bool is_aircraft( const vehicle &veh_self, map &here );
void set_flyable( vehicle &veh_self, bool val );
bool would_install_prevent_flyable( const vehicle &veh_self, const vpart_info &vpinfo, const Character &pc );
bool would_removal_prevent_flyable( const vehicle &veh_self, const vehicle_part &vp, const Character &pc );
bool would_repair_prevent_flyable( const vehicle &veh_self, const vehicle_part &vp, const Character &pc );
bool can_control_in_air( const vehicle &veh_self, const Character &pc );
bool can_control_on_land( const vehicle &veh_self, const Character &pc );
float k_traction( const vehicle &veh_self, map &here, float wheel_traction_area );
float k_traction( const vehicle &veh_self, map &here, float wheel_traction_area, units::mass mass );
int drag_str_req_at( const vehicle &veh_self, map &here, const tripoint_bub_ms &tile_pos, units::mass projected_mass );
int drag_str_req_at( const vehicle &veh_self, map &here, const tripoint_bub_ms &tile_pos );
units::power static_drag( const vehicle &veh_self, bool actual = true );
float strain( const vehicle &veh_self, map &here );
bool sufficient_wheel_config( const vehicle &veh_self );
bool balanced_wheel_config( const vehicle &veh_self, map &here );
bool valid_wheel_config( const vehicle &veh_self, map &here );
float steering_effectiveness( const vehicle &veh_self, map &here );
float handling_difficulty( const vehicle &veh_self, map &here );
void idle( vehicle &veh_self, map &here, bool on_map );
void thrust( vehicle &veh_self, map &here, int thd, int z = 0 );
int slowdown( const vehicle &veh_self, map &here, int velocity );
void possibly_recover_from_skid( vehicle &veh_self );
void cruise_thrust( vehicle &veh_self, map &here, int amount );
void turn( vehicle &veh_self, units::angle deg );
void selfdrive( vehicle &veh_self, map &here, int trn, int acceleration );
bool check_heli_descend( const vehicle &veh_self, map &here, Character &p );
bool check_heli_ascend( const vehicle &veh_self, map &here, Character &p );
bool check_is_heli_landed( vehicle &veh_self, map &here );
void pldrive( vehicle &veh_self, map &here, Character &driver, int trn, int acceleration, int z = 0, std::optional<vehicle_turning_arc> assisted_arc = std::nullopt );
void gain_moves( vehicle &veh_self, map &here );
rl_vec2d velo_vec( const vehicle &veh_self );
rl_vec2d face_vec( const vehicle &veh_self );
rl_vec2d move_vec( const vehicle &veh_self );
rl_vec2d dir_vec( const vehicle &veh_self );
void on_move( vehicle &veh_self, map &here );
vehicle *act_on_map( vehicle &veh_self, map &here );
void check_falling_or_floating( vehicle &veh_self );
void precalculate_vehicle_turning( const vehicle &veh_self, map &here, units::angle new_turn_dir, bool check_rail_direction, ter_furn_flag ter_flag_to_check, int &wheels_on_rail, int &turning_wheels_that_are_one_axis_counter );
bool allow_auto_turn_on_rails( const vehicle &veh_self, map &here, units::angle &corrected_turn_dir );
bool allow_manual_turn_on_rails( const vehicle &veh_self, map &here, units::angle &corrected_turn_dir );
bool is_wheel_state_correct_to_turn_on_rails( const vehicle &veh_self, int wheels_on_rail, int wheel_count, int turning_wheels_that_are_one_axis );
int lift_strength( const vehicle &veh_self, map &here );
} // namespace ccb::domains::vehicles::kinematics

namespace ccb::domains::vehicles
{
namespace VehicleKinematics = kinematics;
} // namespace ccb::domains::vehicles

#endif // CATA_SRC_DOMAINS_VEHICLES_VEHICLE_KINEMATICS_H
