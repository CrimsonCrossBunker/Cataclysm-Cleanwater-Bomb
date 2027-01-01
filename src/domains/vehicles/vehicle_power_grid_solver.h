#pragma once
#ifndef CATA_SRC_DOMAINS_VEHICLES_VEHICLE_POWER_GRID_SOLVER_H
#define CATA_SRC_DOMAINS_VEHICLES_VEHICLE_POWER_GRID_SOLVER_H

// Stateless vehicle electrical power grid, alternator, renewables, and battery solvers.

#include <cstdint>
#include <map>
#include <memory>
#include <optional>
#include <unordered_set>
#include <utility>
#include <vector>

#include "domains/systems/calendar.h"
#include "domains/systems/units.h"

namespace ccb::sim
{
class WorldRuntime;
} // namespace ccb::sim

class map;
class vehicle;
class vpart_reference;
struct vehicle_part;

namespace ccb::domains::vehicles::power_grid
{
struct PowerGraphScope {
    const map *terrain = nullptr;
    const vehicle *root = nullptr;
    std::map<const vehicle *, float> distances;
    bool ready = false;
};

struct PowerGraphState {
    std::vector<PowerGraphScope *> scopes;
};

class ScopedPowerGraph
{
    public:
        ScopedPowerGraph( const ccb::sim::WorldRuntime *world, const map &here, const vehicle &veh );
        ~ScopedPowerGraph();
        ScopedPowerGraph( const ScopedPowerGraph & ) = delete;
        ScopedPowerGraph &operator=( const ScopedPowerGraph & ) = delete;

    private:
        std::shared_ptr<PowerGraphState> state_;
        PowerGraphScope scope_;
};

PowerGraphScope *active_power_graph_scope( const ccb::sim::WorldRuntime *world );
void invalidate_power_graphs( const ccb::sim::WorldRuntime *world );
units::power part_epower( const vehicle &veh_self, const vehicle_part &vp );
int power_to_energy_bat( const vehicle &veh_self, units::power power, const time_duration &d );
std::map<vehicle *, float> search_connected_vehicles( vehicle &veh_self, const map &here );
std::map<const vehicle *, float> search_connected_vehicles( const vehicle &veh_self,
        const map &here );
void get_connected_vehicles( vehicle &veh_self, const map &here,
                             std::unordered_set<vehicle *> &dest );
std::map<vpart_reference, float> search_connected_batteries( vehicle &veh_self, map &here );
std::vector < vehicle_part * > lights( vehicle &veh_self );
void update_alternator_load( vehicle &veh_self, map &here );
units::power total_engine_epower( const vehicle &veh_self );
units::power total_alternator_epower( const vehicle &veh_self, map &here );
units::power total_solar_epower( const vehicle &veh_self, map &here );
units::power total_wind_epower( const vehicle &veh_self, map &here );
units::power total_water_wheel_epower( const vehicle &veh_self, map &here );
units::power rated_solar_epower( const vehicle &veh_self );
units::power rated_wind_epower( const vehicle &veh_self );
units::power rated_water_epower( const vehicle &veh_self );
units::power total_accessory_epower( const vehicle &veh_self );
units::power max_reactor_epower( const vehicle &veh_self );
units::power active_reactor_epower( const vehicle &veh_self, map &here );
void power_parts( vehicle &veh_self, map &here );
std::pair < int, int > battery_power_level( const vehicle &veh_self );
int64_t battery_left( const vehicle &veh_self, map &here, bool apply_loss = true );
int charge_battery( vehicle &veh_self, map &here, int amount, bool apply_loss = true );
int discharge_battery( vehicle &veh_self, map &here, int amount, bool apply_loss = true );
void smart_controller_handle_turn( vehicle &veh_self, map &here,
                                   const std::optional < float > &k_traction_cache = std::nullopt );
bool has_available_electric_engine( vehicle &veh_self );
void disable_smart_controller_if_needed( vehicle &veh_self );
void update_time( vehicle &veh_self, map &here, const time_point &update_to );
void record_live_power_turn( vehicle &veh_self, const time_point &now );
int catchup_off_map_renewables( vehicle &veh_self, const time_point &now );
} // namespace ccb::domains::vehicles::power_grid

namespace ccb::domains::vehicles
{
namespace PowerGridSolver = power_grid;
} // namespace ccb::domains::vehicles

#endif // CATA_SRC_DOMAINS_VEHICLES_VEHICLE_POWER_GRID_SOLVER_H
