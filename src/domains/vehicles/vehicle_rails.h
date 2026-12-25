#pragma once
#ifndef CATA_SRC_DOMAINS_VEHICLES_VEHICLE_RAILS_H
#define CATA_SRC_DOMAINS_VEHICLES_VEHICLE_RAILS_H

#include "domains/systems/coordinates.h"
#include "domains/systems/units.h"

class map;
class vehicle;

namespace ccb::domains::vehicles::rails
{

struct rail_processing_result {
    bool do_turn = false;
    bool do_shift = false;
    units::angle turn_dir = 0_degrees;
    tripoint_rel_ms shift_amount = tripoint_rel_ms::zero;
};

/**
 * Returns whether the vehicle has rail wheels and no non-rail wheels.
 */
bool can_use_rails( const vehicle &veh );

/**
 * Decides how the vehicle should move in order to follow rails, or get back on rails.
 */
rail_processing_result process_movement_on_rails( map &m, const vehicle &veh );

/**
 * Returns whether the vehicle is currently aligned on valid rails.
 */
bool is_on_rails( map &m, const vehicle &veh );

/**
 * Returns whether the vehicle would be aligned on valid rails at at_origin.
 */
bool is_on_rails( map &m, const vehicle &veh, const tripoint_bub_ms &at_origin );

} // namespace ccb::domains::vehicles::rails

#endif // CATA_SRC_DOMAINS_VEHICLES_VEHICLE_RAILS_H
