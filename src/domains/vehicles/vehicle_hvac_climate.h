#pragma once
#ifndef CATA_SRC_VEHICLE_HVAC_CLIMATE_H
#define CATA_SRC_VEHICLE_HVAC_CLIMATE_H

#include <optional>
#include <string>

#include "domains/map/coords_fwd.h"
#include "domains/systems/type_id.h"
#include "domains/systems/units_fwd.h"

class Character;
class item;
class map;
class veh_menu;
class vehicle;
struct vehicle_part;
class vpart_reference;

namespace ccb::sim
{
class WorldRuntime;
} // namespace ccb::sim

bool is_hvac_indoors( const map &here, const tripoint_bub_ms &position );
void set_hvac_link( item &unit, const tripoint_abs_ms &destination, const itype_id &material,
                    int quantity );
void update_vehicle_climate( map &here, vehicle &target );
bool has_active_vehicle_climate( const vehicle &target );
bool is_room_heat_source( const vpart_reference &part );
double room_appliance_watts( map &here, const vpart_reference &part, double outside_c,
                             double room_c );
units::power split_hvac_epower( const vehicle_part &part );
units::power split_hvac_epower( const vehicle_part &part, const ccb::sim::WorldRuntime *wr );
units::power split_hvac_input_power( map &here, const vpart_reference &indoor );
double cabin_temperature_delta( const map &here, const tripoint_bub_ms &position );

namespace ccb::internal::vehicle_hvac
{

std::optional<vpart_reference> split_hvac_outdoor( map &here, const vpart_reference &indoor );
std::string split_hvac_power_action( const vehicle_part &part );
void clear_split_hvac_load( const vpart_reference &indoor,
                            const std::optional<vpart_reference> &outdoor );
void update_split_hvac( map &here, const vpart_reference &indoor, double outside_c );
bool set_split_hvac_enabled( Character &who, map &here, const vpart_reference &indoor,
                             bool enabled );
void toggle_split_hvac( Character &who, map &here, const vpart_reference &indoor );
void add_hvac_menu( veh_menu &menu, map &here, vehicle &target, const tripoint_abs_ms &pos );

} // namespace ccb::internal::vehicle_hvac

#endif // CATA_SRC_VEHICLE_HVAC_CLIMATE_H
