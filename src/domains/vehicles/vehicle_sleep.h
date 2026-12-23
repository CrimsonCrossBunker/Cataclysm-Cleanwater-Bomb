#pragma once
#ifndef CATA_SRC_DOMAINS_VEHICLES_VEHICLE_SLEEP_H
#define CATA_SRC_DOMAINS_VEHICLES_VEHICLE_SLEEP_H

#include <cstdint>
#include <unordered_set>

class map;
class map_simulation_regions;
class vehicle;
struct level_cache;

namespace ccb::sim
{
class WorldRuntime;
} // namespace ccb::sim

namespace ccb::domains::vehicles::sleep
{

bool is_weather_gen_vehicle( const vehicle &veh );
bool vehicle_deterministic_less( const vehicle *a, const vehicle *b ) noexcept;
bool should_wake_for_state( const vehicle &veh );
bool can_sleep_simulation( const vehicle &veh );
void sync_level_cache_vehicle_lists( level_cache &ch, vehicle &veh );
void wake_vehicle( map &here, vehicle &veh, bool check_support = false );
void wake_vehicle_grid( map &here, vehicle &veh, bool check_support = false );
void wake_world_appliances_and_power( const ccb::sim::WorldRuntime *world );
void wake_vehicles_on_floor_dirty( map &here, int zlev );
void update_sleeping_weather_gen( map &here, const std::unordered_set<int64_t> *advanced,
                                  const map_simulation_regions *regions );

} // namespace ccb::domains::vehicles::sleep

#endif // CATA_SRC_DOMAINS_VEHICLES_VEHICLE_SLEEP_H
