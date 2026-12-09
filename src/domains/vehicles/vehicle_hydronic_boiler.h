#pragma once
#ifndef CATA_SRC_VEHICLE_HYDRONIC_BOILER_H
#define CATA_SRC_VEHICLE_HYDRONIC_BOILER_H

#include <string>

#include "domains/systems/type_id.h"
#include "domains/systems/units_fwd.h"

class item;
class map;
class vehicle;
class vpart_reference;
struct tripoint_abs_ms;
struct tripoint_bub_ms;

namespace ccb::sim
{
class WorldRuntime;
} // namespace ccb::sim

void store_boiler_water( item &boiler, double liters, double temperature_c, bool clean );
bool has_wood_boiler( const map &here, const tripoint_bub_ms &position );
void record_wood_boiler_burn( map &here, const tripoint_bub_ms &position, double fuel_grams );
units::power room_appliance_power_draw( const vehicle &target );

namespace ccb::internal::vehicle_hvac
{

const tripoint_abs_ms &no_hvac_link();
constexpr int hvac_link_range = 8;
constexpr int hvac_pipe_span = 2;
constexpr int hvac_hose_span = 4;
const itype_id &wood_boiler_id();

int boiler_capacity_liters( const item &boiler );
int hvac_part_at( const vehicle &target, const tripoint_abs_ms &p, const std::string &flag );
int hvac_minute( const ccb::sim::WorldRuntime *wr );
bool hvac_is_client( const ccb::sim::WorldRuntime *wr );
ccb::sim::WorldRuntime *resolve_hvac_world( map &here, vehicle *target = nullptr );
const ccb::sim::WorldRuntime *resolve_hvac_world( const map &here,
        const vehicle *target = nullptr );
double resolve_hvac_outside_celsius( const ccb::sim::WorldRuntime *wr, bool use_precise = false );
double resolve_hvac_tile_celsius( const map &here, const ccb::sim::WorldRuntime *wr,
                                  const tripoint_bub_ms &pos, double fallback_c );
double update_boiler( map &here, vehicle &target, item &boiler, const tripoint_bub_ms &position,
                      double ambient );
double radiator_room_watts( map &here, const vpart_reference &part, double outside_c,
                            double room_c );

} // namespace ccb::internal::vehicle_hvac

#endif // CATA_SRC_VEHICLE_HYDRONIC_BOILER_H
