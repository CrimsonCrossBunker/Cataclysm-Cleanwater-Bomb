#pragma once
#ifndef CATA_SRC_DOMAINS_VEHICLES_VEHICLE_INTERNAL_H
#define CATA_SRC_DOMAINS_VEHICLES_VEHICLE_INTERNAL_H

#include <array>
#include <string>

#include "domains/systems/coordinates.h"
#include "domains/map/point.h"
#include "domains/systems/translation.h"
#include "domains/systems/type_id.h"
#include "domains/systems/units.h"
#include "domains/vehicles/vehicle_autopilot_planner.h"
#include "domains/vehicles/vehicle_collision.h"
#include "domains/vehicles/vehicle_fuel_solver.h"
#include "domains/vehicles/vehicle_interaction_ops.h"
#include "domains/vehicles/vehicle_kinematics.h"
#include "domains/vehicles/vehicle_power_grid_solver.h"
#include "domains/vehicles/vehicle_topology_ops.h"
#include "sim/vehicles/vehicle_topology.h"

class vehicle;

namespace ccb::sim
{
class WorldRuntime;
} // namespace ccb::sim

namespace ccb::internal::vehicle_split
{

extern const efftype_id effect_harnessed;
extern const fault_id fault_engine_immobiliser;
extern const fault_id fault_flat_tire_riding_on_rims;
extern const fault_id fault_punctured_tires;
extern const itype_id fuel_type_animal;
extern const itype_id fuel_type_battery;
extern const itype_id fuel_type_mana;
extern const itype_id fuel_type_muscle;
extern const itype_id fuel_type_wind;
extern const itype_id itype_battery;
extern const vpart_location_id vpart_location_on_roof;
extern const vpart_location_id vpart_location_structure;
extern const vproto_id vehicle_prototype_none;
extern const std::string flag_APPLIANCE;
extern const std::string flag_WIRING;
extern const translation power_grid_name;

inline constexpr std::array<tripoint, 6> vehicle_structure_neighbors = {{
        tripoint( 1, 0, 0 ), tripoint( -1, 0, 0 ), tripoint( 0, 1, 0 ),
        tripoint( 0, -1, 0 ), tripoint::above, tripoint::below
    }
};

bool is_sm_tile_over_water( const ccb::sim::WorldRuntime *world,
                             const tripoint_abs_ms &real_global_pos );
bool is_sm_tile_outside( const ccb::sim::WorldRuntime *world,
                         const tripoint_abs_ms &real_global_pos );
int get_turn_from_angle( const units::angle &angle, const tripoint_abs_ms &vehpos,
                         const tripoint_abs_ms &target, bool reverse = false );
ccb::sim::vehicles::VehicleTopologyGraph build_vehicle_topology_graph( const vehicle &veh );

} // namespace ccb::internal::vehicle_split

#endif // CATA_SRC_DOMAINS_VEHICLES_VEHICLE_INTERNAL_H
