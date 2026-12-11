#pragma once
#ifndef CATA_SRC_DOMAINS_VEHICLES_VEHICLE_AUTOPILOT_PLANNER_H
#define CATA_SRC_DOMAINS_VEHICLES_VEHICLE_AUTOPILOT_PLANNER_H

// Stateless vehicle autodrive, patrol, and animal/magical following planner entry points.

#include <cstdint>
#include <set>
#include <string>
#include <tuple>
#include <vector>

#include "domains/systems/coordinates.h"
#include "domains/vehicles/vehicle_types.h"
#include "domains/systems/units.h"

namespace ccb::domains::vehicles::autopilot
{
enum class autodrive_overlay_color : std::uint8_t {
    red,
    green,
    yellow,
    bright_yellow,
    cyan,
    white,
};

std::set<point_abs_ms> immediate_path( vehicle &veh_self, map *here, const units::angle &rotate = 0_degrees );
void autopilot_patrol( vehicle &veh_self, map *here );
units::angle get_angle_from_targ( const vehicle &veh_self, const tripoint_abs_ms &targ );
void drive_to_local_target( vehicle &veh_self, map *here, const tripoint_abs_ms &target, bool follow_protocol );
Character *get_follow_target( const vehicle &veh_self );
void autopilot_follow( vehicle &veh_self, map &here );
autodrive_result do_autodrive( vehicle &veh_self, map &here, Character &driver );
void stop_autodriving( vehicle &veh_self, bool apply_brakes = true );
bool precollision_check( vehicle &veh_self, units::angle &angle, map &here, bool follow_protocol );
void activate_magical_follow( vehicle &veh_self, Character &who );
void activate_animal_follow( vehicle &veh_self, map &here, Character &who );
void toggle_autopilot( vehicle &veh_self, map &here );
void enable_patrol( vehicle &veh_self, map &here, Character &who );
std::vector<std::tuple<point_rel_ms, autodrive_overlay_color, std::string>> get_debug_overlay_data(
    const vehicle &veh_self );
} // namespace ccb::domains::vehicles::autopilot

namespace ccb::domains::vehicles
{
namespace AutopilotPlanner = autopilot;
} // namespace ccb::domains::vehicles

#endif // CATA_SRC_DOMAINS_VEHICLES_VEHICLE_AUTOPILOT_PLANNER_H
