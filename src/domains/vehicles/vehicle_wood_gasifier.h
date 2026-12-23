#pragma once
#ifndef CATA_SRC_DOMAINS_VEHICLES_VEHICLE_WOOD_GASIFIER_H
#define CATA_SRC_DOMAINS_VEHICLES_VEHICLE_WOOD_GASIFIER_H

// Vehicle downdraft wood gasifier simulation, piping connectivity, and exhaust pipe reach helpers.

#include <string>
#include <utility>

#include "domains/map/coords_fwd.h"
#include "domains/systems/type_id.h"
#include "domains/systems/units.h"

class Character;
class item;
class map;
class vehicle;
struct vehicle_part;

namespace ccb::domains::vehicles::gasifier
{

const itype_id &wood_gas_id();
bool is_wood_gas_fuel( const itype_id &ft );
bool is_wood_gas_engine( const vehicle_part &vp );
bool is_gasifier_fuel_item( const item &it );
bool is_gasifier_charcoal_item( const item &it );

// Subtile-aware Manhattan adjacency test shared by exhaust and wood gas pipe BFS runs.
bool pipe_sections_touch( const vehicle &veh_self, const vehicle_part &a, const vehicle_part &b );
std::pair<int, double> find_required_exhaust_part( const vehicle &veh_self, int engine );

// Returns true if a working, continuous run of WOOD_GAS_PIPE links any working WOOD_GASIFIER
// to the given engine part on the same mount_level.
bool is_engine_piped_to_gasifier( const vehicle &veh_self, const vehicle_part &engine_vp );

// Real-world downdraft producer-gas derating factors for unmodified gasoline engines.
constexpr double power_multiplier = 0.60;
constexpr double fuel_usage_multiplier = 0.65;

int64_t wood_gas_fuel_left( const vehicle &veh_self );
int64_t wood_gas_fuel_left_for_engine( const vehicle &veh_self, const vehicle_part &engine_vp );
int64_t wood_gas_fuel_capacity( const vehicle &veh_self );
units::energy drain_wood_gas_energy( vehicle &veh_self, units::energy wanted_energy );

void update_wood_gasifiers( vehicle &veh_self, map &here, bool on_map );
bool light_wood_gasifier( vehicle &veh_self, map &here, Character &who );
bool extinguish_wood_gasifier( vehicle &veh_self, map &here, Character &who );
void report_wood_gasifier_status( const vehicle &veh_self, map &here, Character &who );
std::string wood_gas_start_failure_reason( const vehicle &veh_self, map &here,
        const vehicle_part &engine_vp );
void open_wood_gasifier_menu( vehicle &veh_self, map &here, Character &who,
                              const tripoint_bub_ms &pos );

} // namespace ccb::domains::vehicles::gasifier

#endif // CATA_SRC_DOMAINS_VEHICLES_VEHICLE_WOOD_GASIFIER_H
