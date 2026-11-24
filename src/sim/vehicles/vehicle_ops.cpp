#include "sim/vehicles/vehicle_ops.h"

namespace ccb::sim::vehicles
{

namespace
{

constexpr int MIN_TARGET_VELOCITY = -20000;
constexpr int MAX_TARGET_VELOCITY = 50000;
constexpr int MAX_TURN_DELTA_DEG = 180;

} // namespace

core::status validate_vehicle_command( const vehicle_command_spec &spec )
{
    if( spec.vehicle_name.empty() ) {
        return core::status::failure( core::status_code::invalid_argument,
                                      "vehicle_command_spec requires a non-empty vehicle_name" );
    }

    if( spec.target_velocity < MIN_TARGET_VELOCITY ||
        spec.target_velocity > MAX_TARGET_VELOCITY ) {
        return core::status::failure( core::status_code::invalid_argument,
                                      "vehicle target_velocity out of allowed range" );
    }

    if( spec.turn_delta_deg < -MAX_TURN_DELTA_DEG ||
        spec.turn_delta_deg > MAX_TURN_DELTA_DEG ) {
        return core::status::failure( core::status_code::invalid_argument,
                                      "vehicle turn_delta_deg must be in [-180, 180]" );
    }

    return core::status::success();
}

} // namespace ccb::sim::vehicles
