#pragma once
#ifndef CATA_SRC_SCRIPTING_LUA_PLATFORM_WORLD_CONTENT_VEHICLE_POWERTRAIN_TYPES_H
#define CATA_SRC_SCRIPTING_LUA_PLATFORM_WORLD_CONTENT_VEHICLE_POWERTRAIN_TYPES_H

#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM

#include <array>
#include <cstdint>
#include <optional>
#include <string>

#include "domains/vehicles/veh_type.h"

namespace cata::lua_platform::world_content_detail
{

struct vpart_powertrain_data {
    std::optional<engine_fuel_economy> typical_fuel_economy;
    std::optional<engine_acceleration_reference> typical_acceleration;
    std::optional<vpslot_transmission> transmission;
    std::optional<vpslot_shell> shell;
    std::optional<int> displacement_ml;
    std::optional<int> rated_rpm;
    std::optional<int> idle_rpm;
    std::optional<int> redline_rpm;
    std::optional<int> continuous_rpm;
    std::optional<int> peak_torque_nm;
    std::optional<int> peak_torque_rpm;
    std::optional<int> altitude_compensation_m;
    std::optional<bool> fuel_model_turbine;
    std::optional<int> max_flight_altitude_m;
    std::optional<int> hardness;
    std::optional<std::array<int, 2>> sub_size;
};

struct vehicle_powertrain_data {
    std::optional<int> grid_scale;
    std::optional<std::int64_t> curb_mass_grams;
    std::optional<std::string> drive_layout;
    std::optional<std::string> engine_orientation;
    std::optional<std::string> gear_selector;
    std::optional<std::string> front_tire;
    std::optional<std::string> rear_tire;
};

} // namespace cata::lua_platform::world_content_detail

#endif // CATA_ENABLE_LUA_PLATFORM

#endif // CATA_SRC_SCRIPTING_LUA_PLATFORM_WORLD_CONTENT_VEHICLE_POWERTRAIN_TYPES_H
