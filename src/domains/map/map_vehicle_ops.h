#pragma once
#ifndef CATA_SRC_DOMAINS_MAP_MAP_VEHICLE_OPS_H
#define CATA_SRC_DOMAINS_MAP_MAP_VEHICLE_OPS_H

// Domain service declarations for map vehicle caching, movement, collision, and zoning operations.

#include <cstdint>
#include <memory>
#include <set>
#include <unordered_set>
#include <utility>
#include <vector>

#include "domains/systems/coordinates.h"
#include "domains/systems/enums.h"
#include "domains/map/map_scale_constants.h"
#include "domains/systems/safe_reference.h"
#include "domains/systems/units.h"

class Character;
class Creature;
class map;
class map_simulation_regions;
class submap;
class tileray;
class vehicle;
class vpart_reference;
class zone_data;
struct veh_collision;

namespace ccb::sim
{
class WorldMutationLog;
} // namespace ccb::sim

namespace ccb::domains::maps
{
void on_vehicle_moved( map &map_self, int smz );
void on_vehicle_opening_changed( map &map_self, vehicle &veh, const tripoint_abs_ms &part );
void resolve_off_map_grid_generation( map &map_self, const map_simulation_regions *regions,
                                      std::unordered_set<vehicle *> &resolved );
void resolve_appliance_grid_power( map &map_self, std::unordered_set<vehicle *> &resolved );
void cache_vehicle_parts( map &map_self, vehicle &veh );
void refresh_vehicle_in_shared_views( map &map_self, vehicle &veh, const tripoint_abs_sm &old_pos,
                                      const submap *old_storage );
void forget_vehicle_projection( map &map_self, vehicle &veh );
void move_vehicles( map &map_self, std::unordered_set<int64_t> *advanced );
void clean_vehicle_parts( map &map_self, const std::vector<safe_reference<vehicle>> &vehicles,
                          bool only_listed_vehicles = false );
void idle_vehicles( map &map_self, std::unordered_set<int64_t> *advanced,
                    const map_simulation_regions *regions, bool scan_sleeping_wakes = true );
bool vehproceed( map &map_self, std::vector<safe_reference<vehicle>> &vehicles,
                 const std::unordered_set<int64_t> *assigned,
                 ccb::sim::WorldMutationLog *mutation_log = nullptr );
vehicle *restore_vehicle_snapshot( map &map_self, std::unique_ptr<vehicle> replica,
                                   const tripoint_abs_ms &position, vehicle *previous );
void add_vehicle_to_cache( map &map_self, vehicle * );
void clear_vehicle_point_from_cache( map &map_self, vehicle *veh, const tripoint_bub_ms &pt );
void clear_vehicle_level_caches( map &map_self );
void remove_vehicle_from_cache( map &map_self, vehicle *veh, int zmin = -OVERMAP_DEPTH,
                                int zmax = OVERMAP_HEIGHT );
void reset_vehicles_sm_pos( map &map_self );
void rebuild_vehicle_level_caches( map &map_self, bool notify_moved = true );
void clear_vehicle_list( map &map_self, int zlev );
void update_vehicle_list( map &map_self, const submap *to, int zlev );
bool check_vehicle_zones( map &map_self, int zlev );
std::vector<zone_data *> get_vehicle_zones( map &map_self, int zlev );
void register_vehicle_zone( map &map_self, vehicle * );
bool deregister_vehicle_zone( const map &map_self, zone_data &zone );
std::set<tripoint_bub_ms> get_moving_vehicle_targets( map &map_self, const Creature &z,
        int max_range );
std::unique_ptr<vehicle> detach_vehicle( map &map_self, vehicle *veh );
void vehmove( map &map_self );
void vehmove( map &map_self, const std::vector<std::reference_wrapper<map>> &views,
              const map_simulation_regions &regions );
vehicle *veh_at_internal( map &map_self, const tripoint_bub_ms &p, int &part_num );
const vehicle *veh_at_internal( const map &map_self, const tripoint_bub_ms &p, int &part_num );
void board_vehicle( map &map_self, const tripoint_bub_ms &p, Character *pl );
void board_vehicle_part( map &map_self, vehicle &veh, int part_idx, Character *pl );
void unboard_vehicle( map &map_self, const vpart_reference &, Character *passenger,
                      bool dead_passenger = false );
void unboard_vehicle( map &map_self, const tripoint_bub_ms &p, bool dead_passenger = false );
bool displace_vehicle( map &map_self, vehicle &veh, const tripoint_rel_ms &dp,
                       bool adjust_pos = true, const std::set<int> &parts_to_move = {} );
void level_vehicle( map &map_self, vehicle &veh );
bool displace_water( map &map_self, const tripoint_bub_ms &dp );
float vehicle_wheel_traction( map &map_self, const vehicle &veh,
                              bool ignore_movement_modifiers = false );
float vehicle_wheel_traction( map &map_self, const vehicle &veh, const tripoint_bub_ms &at_origin,
                              bool ignore_movement_modifiers = false );
float vehicle_vehicle_collision( map &map_self, vehicle &veh, vehicle &veh2,
                                 const std::vector<veh_collision> &collisions );
units::angle shake_vehicle( map &map_self, vehicle &veh, int velocity_before,
                            const units::angle &direction );
vehicle *move_vehicle( map &map_self, vehicle &veh, const tripoint_rel_ms &dp,
                       const tileray &facing,
                       bool cleared_flight_path = false );
} // namespace ccb::domains::maps

#endif // CATA_SRC_DOMAINS_MAP_MAP_VEHICLE_OPS_H
