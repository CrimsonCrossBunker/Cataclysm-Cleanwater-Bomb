#pragma once
#ifndef CATA_SRC_DOMAINS_VEHICLES_VEHICLE_FUEL_SOLVER_H
#define CATA_SRC_DOMAINS_VEHICLES_VEHICLE_FUEL_SOLVER_H

// Stateless vehicle fuel storage, engine power/consumption, and exhaust/leak solvers.

#include <functional>
#include <list>
#include <map>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "domains/systems/calendar.h"
#include "domains/systems/cata_utility.h"
#include "domains/systems/coordinates.h"
#include "domains/systems/type_id.h"
#include "domains/systems/units.h"

class Character;
class item;
class map;
class monster;
class vehicle;
class vpart_info;
struct vehicle_part;

namespace ccb::domains::vehicles::fuel
{
units::power part_vpower_w( const vehicle &veh_self, map &here, const vehicle_part &vp, bool at_full_hp = false );
bool do_environmental_effects( const vehicle &veh_self, map &here );
std::string print_fuel_indicator( vehicle &veh_self, map &here, const itype_id &fuel_type, std::map<itype_id, units::energy> fuel_usages );
time_duration engine_start_time( const vehicle &veh_self, map &here, const vehicle_part &vp );
double engine_cold_factor( const vehicle &veh_self, map &here, const vehicle_part &vp );
void leak_fuel( const vehicle &veh_self, map &here, vehicle_part &pt );
bool auto_select_fuel( vehicle &veh_self, map &here, vehicle_part &vp );
void start_engines( vehicle &veh_self, map &here, Character *driver = nullptr, bool take_control = false, bool autodrive = false );
void backfire( const vehicle &veh_self, map *here, const vehicle_part &vp );
std::vector < itype_id > get_printable_fuel_types( const vehicle &veh_self, map &here );
std::string print_fuel_indicators( vehicle &veh_self, map &here, int start_index = 0 );
std::list < item * > fuel_items_left( vehicle &veh_self );
int engine_fuel_left( const vehicle &veh_self, map &here, const vehicle_part &vp );
int drain( vehicle &veh_self, map &here, const itype_id &ftype, int amount, const std::function < bool( vehicle_part & ) > &filter = return_true < vehicle_part & >, bool apply_loss = true );
int drain( vehicle &veh_self, map *here, const itype_id &ftype, int amount, const std::function < bool( vehicle_part & ) > &filter = return_true < vehicle_part & >, bool apply_loss = true );
int drain( vehicle &veh_self, map &here, int index, int amount, bool apply_loss = true );
units::energy drain_energy( vehicle &veh_self, const itype_id &ftype, units::energy wanted_energy );
units::power basic_consumption( const vehicle &veh_self, map &here, const itype_id &ftype );
int consumption_per_hour( const vehicle &veh_self, const itype_id &ftype, units::energy fuel_per_s );
void consume_fuel( vehicle &veh_self, map &here, int load, bool idling );
units::power engine_fuel_usage( const vehicle &veh_self, const vehicle_part &vp );
void spew_field( const vehicle &veh_self, map &here, double joules, int part, field_type_id type, int intensity = 1 );
void noise_and_smoke( vehicle &veh_self, map &here, int load, time_duration time = 1_turns );
void slow_leak( vehicle &veh_self, map &here );
bool is_engine_type_on( const vehicle &veh_self, const vehicle_part &vp, const itype_id &ft );
bool is_engine_on( const vehicle &veh_self, const vehicle_part &vp );
bool is_engine_type( const vehicle &veh_self, const vehicle_part &vp, const itype_id &ft );
bool is_engine_type_combustion( const vehicle &veh_self, const vehicle_part &vp );
bool is_alternator_on( const vehicle &veh_self, map &here, const vehicle_part &vp );
bool has_engine_type( const vehicle &veh_self, const itype_id &ft, bool enabled );
monster *get_harnessed_animal( const vehicle &veh_self, const map &here );
bool has_engine_type_not( const vehicle &veh_self, const itype_id &ft, bool enabled );
std::optional < std::string > has_engine_conflict( const vehicle &veh_self, const vpart_info &possible_conflict );
bool is_perpetual_type( const vehicle &veh_self, const vehicle_part &vp );
void do_engine_damage( vehicle &veh_self, map &here, vehicle_part &vp, int strain );
std::pair < int, double > get_exhaust_part( const vehicle &veh_self, int engine = -1 );
tripoint_bub_ms exhaust_dest( const vehicle &veh_self, map *here, int part );
} // namespace ccb::domains::vehicles::fuel

namespace ccb::domains::vehicles
{
namespace FuelSolver = fuel;
} // namespace ccb::domains::vehicles

#endif // CATA_SRC_DOMAINS_VEHICLES_VEHICLE_FUEL_SOLVER_H
