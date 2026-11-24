#pragma once
#ifndef CATA_SRC_SIM_VEHICLES_VEHICLE_OPS_H
#define CATA_SRC_SIM_VEHICLES_VEHICLE_OPS_H

#include <string>

#include "core/arch_layer.h"

namespace ccb::sim::vehicles
{

struct vehicle_command_spec {
    std::string vehicle_name;
    int target_velocity = 0;
    int turn_delta_deg = 0;
    bool toggle_engine = false;
};

core::status validate_vehicle_command( const vehicle_command_spec &spec );

} // namespace ccb::sim::vehicles

#endif // CATA_SRC_SIM_VEHICLES_VEHICLE_OPS_H
