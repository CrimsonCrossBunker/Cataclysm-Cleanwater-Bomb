#pragma once
#ifndef CATA_SRC_DOMAINS_VEHICLES_VEHICLE_DRIVETRAIN_H
#define CATA_SRC_DOMAINS_VEHICLES_VEHICLE_DRIVETRAIN_H

#include <optional>
#include <set>
#include <string>
#include <vector>

#include "domains/systems/coordinates.h"
#include "domains/systems/units.h"

class Character;
class map;
class vehicle;
class vpart_info;
struct vehicle_part;
struct vpslot_transmission;

namespace ccb::domains::vehicles::drivetrain
{

enum class driveline_issue {
    none,
    no_driveline_required,
    no_wheels,
    no_working_engine,
    no_differential,
    misaligned_differential,
    broken_differential,
    missing_propeller_shaft,
    broken_propeller_shaft,
    transfer_case_broken,
    transverse_needs_transfer_case,
    remote_axle_needs_transfer_case,
};

struct driveline_status {
    std::vector<int> driven_wheels;
    std::set<int> wheel_axles;
    std::set<int> local_axles;
    std::set<int> live_differential_axles;
    std::set<int> broken_differential_axles;
    bool requires_driveline = false;
    bool has_working_engine = false;
    bool engine_transverse = false;
    bool has_shaft = false;
    bool shaft_present = false;
    bool has_transfer = false;
    bool transfer_present = false;
    bool misaligned_differential = false;
    std::string layout;
    driveline_issue issue = driveline_issue::none;
    std::string disconnect_reason;
};

driveline_status diagnose_driveline( const vehicle &veh );
std::string format_driveline_status_line( const vehicle &veh );
std::string format_driveline_detail_hint( const vehicle &veh );
std::string format_driveline_install_hint( const vehicle &veh, const vpart_info &part,
        const point_rel_ms &mount_xy );

inline constexpr double floor_height_m = 4.0;

// Clean Batch B ground-elevation seam (returns floor-scaled altitude until Batch C terrain relief lands).
double ground_elevation_m( const map &here, const tripoint_bub_ms &pos );
double air_density_ratio_at_height( double altitude_m );
bool within_altitude_limits( double altitude_m );

const vpslot_transmission &legacy_transmission();
int compute_engine_redline( const vehicle_part &vp );
double compute_engine_rpm( const vehicle &veh, const vehicle_part &vp,
                           double speed_mps, int gear );
double compute_driven_wheel_radius( const vehicle &veh );
double compute_tire_grip( const vehicle &veh, map &here, bool driven_only );
std::vector<int> collect_driven_wheels( const vehicle &veh );
std::string detect_drive_layout( const vehicle &veh );
double compute_driveline_efficiency( const vehicle &veh );
double compute_driven_axle_load( const vehicle &veh, map &here, double acceleration );
double compute_wheel_drive_force( const vehicle &veh, map &here, double speed_mps,
                                  bool fueled, int gear, bool safe );
double compute_road_speed_limit( const vehicle &veh, map &here, bool fueled, bool safe );
double compute_transmission_speed_limit( const vehicle &veh, bool safe );
void step_transmission( vehicle &veh, map &here, bool accelerating );
bool shift_vehicle_gear( vehicle &veh, Character &driver, int direction );
std::string format_engine_sound_state( const vehicle &veh, const vehicle_part &vp );
std::optional<double> compute_combined_liquid_fuel_consumption( const vehicle &veh, map &here );
double compute_propulsion_power_w( const vehicle &veh, map &here, double speed_mps,
                                   bool afloat, bool flying );
bool uses_liquid_fuel_model( const vehicle_part &part );
double liquid_fuel_input_w( const vehicle_part &part, double shaft_w, double speed_mps, bool road );
double propulsor_thrust( units::power power, double disk_area, double altitude_m );
double solve_cubic_resistance( double a, double b, double c, double d );

} // namespace ccb::domains::vehicles::drivetrain

#endif // CATA_SRC_DOMAINS_VEHICLES_VEHICLE_DRIVETRAIN_H
