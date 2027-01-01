#pragma once
#ifndef CATA_SRC_DOMAINS_MAP_MAP_PATHFINDING_OPS_H
#define CATA_SRC_DOMAINS_MAP_MAP_PATHFINDING_OPS_H

// Domain service declarations for map pathfinding, movement cost, and reachability operations.

#include <functional>
#include <optional>
#include <vector>

#include "domains/systems/coordinates.h"
#include "domains/map/pathfinding.h"
#include "domains/systems/type_id.h"

class Creature;
class field;
class item;
class vehicle;

namespace ccb::domains::maps
{
bool passable_skip_fields( const map &map_self, const tripoint_bub_ms &p );
bool is_wall_adjacent( const map &map_self, const tripoint_bub_ms &center );
bool is_open_air( const map &map_self, const tripoint_bub_ms &p );
int move_cost_ter_furn( const map &map_self, const tripoint_bub_ms &p );
bool impassable_ter_furn( const map &map_self, const tripoint_bub_ms &p );
int combined_movecost( const map &map_self, const tripoint_bub_ms &from, const tripoint_bub_ms &to,
                       const vehicle *ignored_vehicle = nullptr, int modifier = 0, bool flying = false,
                       bool via_ramp = false, bool ignore_fields = false );
bool valid_move( const map &map_self, const tripoint_bub_ms &from, const tripoint_bub_ms &to,
                 bool bash = false, bool flying = false, bool via_ramp = false );
std::vector<tripoint_bub_ms> reachable_flood_steps( const map &map_self, const tripoint_bub_ms &f,
        int range, int cost_min, int cost_max );
std::vector<tripoint_bub_ms> reachable_item_points( const map &map_self, const tripoint_bub_ms &f,
        int range, int cost_min, int cost_max );
inline constexpr int crafting_storage_zone_range = 30;
std::vector<tripoint_bub_ms> crafting_storage_zone_points(
    const map &map_self, const tripoint_bub_ms &origin, const Character *who = nullptr );
void append_crafting_storage_zone_points(
    const map &map_self, const tripoint_bub_ms &origin, int requested_range,
    const Character *who, std::vector<tripoint_bub_ms> &pts );
std::vector<tripoint_bub_ms> find_clear_path( const map &map_self, const tripoint_bub_ms &source,
        const tripoint_bub_ms &destination, bool empty_on_fail = false );
bool accessible_items( const map &map_self, const tripoint_bub_ms &t );
void for_each_reachable_item( map &map_self, const tripoint_bub_ms &center, int radius,
                              const Character *ch, const std::function<void( const item & )> &fn );
void for_each_visible_item( map &map_self, const tripoint_bub_ms &center, int radius,
                            const Character *ch, const std::function<void( const item & )> &fn );
std::vector<tripoint_bub_ms> get_dir_circle( const map &map_self, const tripoint_bub_ms &f,
        const tripoint_bub_ms &t );
std::vector<tripoint_bub_ms> route( const map &map_self, const tripoint_bub_ms &f,
                                    const pathfinding_target &target, const pathfinding_settings &settings,
                                    const std::function<bool( const tripoint_bub_ms & )> &avoid = []( const tripoint_bub_ms & )
{
    return false;
} );
std::vector<tripoint_bub_ms> route( const map &map_self, const Creature &who,
                                    const pathfinding_target &target );
std::vector<tripoint_bub_ms> straight_route( const map &map_self, const tripoint_bub_ms &f,
        const tripoint_bub_ms &t );
int cost_to_pass( const map &map_self, const tripoint_bub_ms &cur, const tripoint_bub_ms &p,
                  const pathfinding_settings &settings, PathfindingFlags p_special );
int cost_to_avoid( const map &map_self, const tripoint_bub_ms &cur, const tripoint_bub_ms &p,
                   const pathfinding_settings &settings, PathfindingFlags p_special );
int extra_cost( const map &map_self, const tripoint_bub_ms &cur, const tripoint_bub_ms &p,
                const pathfinding_settings &settings, PathfindingFlags p_special );
std::optional<tripoint_bub_ms> vehicle_ladder_destination( const map &map_self,
        const tripoint_bub_ms &from, int movez );
std::optional<furn_id> vehicle_ladder_furniture_at( const map &map_self,
        const tripoint_bub_ms &pt );
bool has_vehicle_ladder_at( const map &map_self, const tripoint_bub_ms &pt );
int climb_difficulty( const map &map_self, const tripoint_bub_ms &p );
int move_cost_internal( const map &map_self, const furn_t &furniture, const ter_t &terrain,
                        const field &field, const vehicle *veh, int vpart );
void update_pathfinding_cache( const map &map_self, const tripoint_bub_ms &p );
void update_pathfinding_cache( const map &map_self, int zlev );
} // namespace ccb::domains::maps

#endif // CATA_SRC_DOMAINS_MAP_MAP_PATHFINDING_OPS_H
