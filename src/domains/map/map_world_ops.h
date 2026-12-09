#pragma once
#ifndef CATA_SRC_DOMAINS_MAP_MAP_WORLD_OPS_H
#define CATA_SRC_DOMAINS_MAP_MAP_WORLD_OPS_H

// Domain service declarations for map terrain/furniture/trap/radiation/spawn/mapgen operations.

#include <array>
#include <bitset>
#include <cstddef>
#include <cstdint>
#include <list>
#include <map>
#include <memory>
#include <set>
#include <string>
#include <vector>

#include "domains/systems/calendar.h"
#include "domains/systems/coordinates.h"
#include "domains/systems/enums.h"
#include "domains/map/mapdata.h"
#include "domains/systems/type_id.h"
#include "domains/systems/units.h"
#include "domains/systems/weighted_list.h"

class Character;
class Creature;
class basecamp;
class item;
class map;
class mapgendata;
class vehicle;
struct mongroup;
struct partial_con;
struct terrain_growth_state;

namespace ccb::domains::maps
{
void temp_based_phase_change_at( map &map_self, const tripoint_bub_ms &p, const class weather_generator &wgen );
bool has_original_terrain_at( const map &map_self, const tripoint_bub_ms &p );
ter_id get_original_terrain_at( const map &map_self, const tripoint_bub_ms &p );
void set_original_terrain_at( map &map_self, const tripoint_bub_ms &p, const ter_id &t );
void clear_original_terrain_at( map &map_self, const tripoint_bub_ms &p );
void vertical_shift( map &map_self, int newz );
void clear_spawns( map &map_self );
void clear_traps( map &map_self );
std::string obstacle_name( map &map_self, const tripoint_bub_ms &p );
bool can_move_furniture( const map &map_self, const tripoint_bub_ms &pos, Character *you = nullptr );
int get_map_damage( const map &map_self, const tripoint_bub_ms &p );
void set_map_damage( map &map_self, const tripoint_bub_ms &p, int dmg );
const terrain_growth_state *get_terrain_growth( const map &map_self, const tripoint_bub_ms &p );
void set_terrain_growth( map &map_self, const tripoint_bub_ms &p, const terrain_growth_state &state );
void clear_terrain_growth( map &map_self, const tripoint_bub_ms &p );
uint8_t get_known_connections( const map &map_self, const tripoint_bub_ms &p, const std::bitset<NUM_TERCONN> &connect_group, const std::map<tripoint_bub_ms, ter_id> &override = {}, bool include_wall_surfaces = false );
uint8_t get_known_connections_f( const map &map_self, const tripoint_bub_ms &p, const std::bitset<NUM_TERCONN> &connect_group, const std::map<tripoint_bub_ms, furn_id> &override = {} );
uint8_t get_known_rotates_to( const map &map_self, const tripoint_bub_ms &p, const std::bitset<NUM_TERCONN> &rotate_to_group, const std::map<tripoint_bub_ms, ter_id> &override = {} );
uint8_t get_known_rotates_to_f( const map &map_self, const tripoint_bub_ms &p, const std::bitset<NUM_TERCONN> &rotate_to_group, const std::map<tripoint_bub_ms, ter_id> &override = {}, const std::map<tripoint_bub_ms, furn_id> &override_f = {} );
void get_rotation_and_subtile( char val, char rot_to, int &rotation, int &subtile );
int get_rotation_unconnected( char rot_to );
int get_rotation_edge_ns( char rot_to );
int get_rotation_edge_ew( char rot_to );
void get_connect_values( const map &here, const tripoint_bub_ms &p, int &subtile, int &rotation, const std::bitset<NUM_TERCONN> &connect_group, const std::bitset<NUM_TERCONN> &rotate_to_group, const std::map<tripoint_bub_ms, ter_id> &ter_override = {}, bool include_wall_surfaces = false );
void get_furn_connect_values( const map &here, const tripoint_bub_ms &p, int &subtile, int &rotation, const std::bitset<NUM_TERCONN> &connect_group, const std::bitset<NUM_TERCONN> &rotate_to_group, const std::map<tripoint_bub_ms, furn_id> &furn_override = {} );
void get_terrain_orientation( const map &here, const tripoint_bub_ms &p, int &rota, int &subtile, const std::map<tripoint_bub_ms, ter_id> &ter_override, const std::array<bool, 5> &invisible, const std::bitset<NUM_TERCONN> &rotate_group );
void get_tile_values_with_ter( const map &here, const tripoint_bub_ms &p, int t, const std::array<int, 4> &tn, int &subtile, int &rotation, const std::bitset<NUM_TERCONN> &rotate_to_group );
// STEP3-LEGACY-WRAPPER (LF-ONLY)
void get_connect_values( const tripoint_bub_ms &p, int &subtile, int &rotation, const std::bitset<NUM_TERCONN> &connect_group, const std::bitset<NUM_TERCONN> &rotate_to_group, const std::map<tripoint_bub_ms, ter_id> &ter_override = {} );
// STEP3-LEGACY-WRAPPER (LF-ONLY)
void get_furn_connect_values( const tripoint_bub_ms &p, int &subtile, int &rotation, const std::bitset<NUM_TERCONN> &connect_group, const std::bitset<NUM_TERCONN> &rotate_to_group, const std::map<tripoint_bub_ms, furn_id> &furn_override = {} );
// STEP3-LEGACY-WRAPPER (LF-ONLY)
void get_terrain_orientation( const tripoint_bub_ms &p, int &rota, int &subtile, const std::map<tripoint_bub_ms, ter_id> &ter_override, const std::array<bool, 5> &invisible, const std::bitset<NUM_TERCONN> &rotate_group );
void get_tile_values( int t, const std::array<int, 4> &tn, int &subtile, int &rotation, char rotation_targets );
// STEP3-LEGACY-WRAPPER (LF-ONLY)
void get_tile_values_with_ter( const tripoint_bub_ms &p, int t, const std::array<int, 4> &tn, int &subtile, int &rotation, const std::bitset<NUM_TERCONN> &rotate_to_group );
const harvest_id &get_harvest( const map &map_self, const tripoint_bub_ms &p );
const std::set<std::string> &get_harvest_names( const map &map_self, const tripoint_bub_ms &p );
ter_id get_ter_transforms_into( const map &map_self, const tripoint_bub_ms &p );
void kill_creature( map &map_self, const tripoint_bub_ms &p, bool remove_corpse );
void examine( const map &map_self, Character &you, const tripoint_bub_ms &pos );
bool is_harvestable( const map &map_self, const tripoint_bub_ms &pos );
std::string features( const map &map_self, const tripoint_bub_ms &p );
void draw_line_ter( map &map_self, const ter_id &type, const point_bub_ms &p1, const point_bub_ms &p2, int z, bool avoid_creature = false );
void draw_line_furn( map &map_self, const furn_id &type, const point_bub_ms &p1, const point_bub_ms &p2, int z, bool avoid_creatures = false );
void draw_fill_background( map &map_self, const ter_id &type );
void draw_fill_background( map &map_self, ter_id( *f )() );
void draw_fill_background( map &map_self, const weighted_int_list<ter_id> &f );
void draw_square_ter( map &map_self, const ter_id &type, const point_bub_ms &p1, const point_bub_ms &p2, int z, bool avoid_creature = false );
void draw_square_furn( map &map_self, const furn_id &type, const point_bub_ms &p1, const point_bub_ms &p2, int z, bool avoid_creatures = false );
void draw_square_ter( map &map_self, ter_id( *f )(), const point_bub_ms &p1, const point_bub_ms &p2, bool avoid_creatures = false );
void draw_square_ter( map &map_self, const weighted_int_list<ter_id> &f, const point_bub_ms &p1, const point_bub_ms &p2, bool avoid_creatures = false );
void draw_rough_circle_ter( map &map_self, const ter_id &type, const point_bub_ms &p, int rad );
void draw_rough_circle_furn( map &map_self, const furn_id &type, const point_bub_ms &p, int rad );
void draw_circle_ter( map &map_self, const ter_id &type, const rl_vec2d &p, double rad );
void draw_circle_ter( map &map_self, const ter_id &type, const point_bub_ms &p, int rad );
void draw_circle_furn( map &map_self, const furn_id &type, const point_bub_ms &p, int rad );
void translate( map &map_self, const ter_id &from, const ter_id &to );
void translate_radius( map &map_self, const ter_id &from, const ter_id &to, float radi, const tripoint_bub_ms &p, bool same_submap = false, bool toggle_between = false );
void delete_signage( map &map_self, const tripoint_bub_ms &p );
int get_radiation( const map &map_self, const tripoint_bub_ms &p );
void set_radiation( map &map_self, const tripoint_bub_ms &p, int value );
void set_radiation( map &map_self, const point_bub_ms &p, const int value );
void adjust_radiation( map &map_self, const tripoint_bub_ms &p, int delta );
void adjust_radiation( map &map_self, const point_bub_ms &p, const int delta );
units::temperature_delta get_temperature_mod( const map &map_self, const tripoint_bub_ms &p );
void set_temperature_mod( map &map_self, const tripoint_bub_ms &p, units::temperature_delta temperature_mod );
void set_temperature_mod( map &map_self, const point_bub_ms &p, units::temperature_delta new_temperature_mod );
std::vector<item *> put_items_from_loc( map &map_self, const item_group_id &group_id, const tripoint_bub_ms &p, const time_point &turn = calendar::before_time_starts );
void create_anomaly( map &map_self, const tripoint_bub_ms &p, artifact_natural_property prop, bool create_rubble = true );
void create_anomaly( map &map_self, const point_bub_ms &cp, artifact_natural_property prop, bool create_rubble = true );
void partial_con_set( map &map_self, const tripoint_bub_ms &p, const partial_con &con );
void partial_con_remove( map &map_self, const tripoint_bub_ms &p );
void partial_con_remove_no_vision_for_testing( map &map_self, const tripoint_bub_ms &p );
partial_con *partial_con_at( map &map_self, const tripoint_bub_ms &p );
void partial_con_remove_impl( map &map_self, const tripoint_bub_ms &p );
const std::vector<tripoint_bub_ms> &trap_locations( const map &map_self, const trap_id &type );
void maybe_trigger_trap( map &map_self, const tripoint_bub_ms &pos, Creature &c, bool may_avoid );
void maybe_trigger_prox_trap( map &map_self, const tripoint_bub_ms &pos, Creature &c, bool may_avoid );
void creature_on_trap( map &map_self, Creature &critter, bool may_avoid = true );
void refresh_furniture_cache( map &map_self, const tripoint_bub_ms &p, const furn_t &old_f, const furn_t &new_f );
void refresh_terrain_cache( map &map_self, const tripoint_bub_ms &p, const ter_t &old_t, const ter_t &new_t, const trap_id &placed_trap );
void refresh_trap_cache( map &map_self, const tripoint_bub_ms &p, const trap_id &old_trap, const trap_id &new_trap );
void remove_submap_camp( map &map_self, const tripoint_bub_ms & );
basecamp hoist_submap_camp( map &map_self, const tripoint_bub_ms &p );
bool has_graffiti_at( const map &map_self, const tripoint_bub_ms &p );
const std::string &graffiti_at( const map &map_self, const tripoint_bub_ms &p );
void clip_to_bounds( const map &map_self, tripoint_bub_ms &p );
void clip_to_bounds( const map &map_self, int &x, int &y );
void clip_to_bounds( const map &map_self, int &x, int &y, int &z );
void rotate( map &map_self, int turns );
void mirror( map &map_self, bool mirror_horizontal, bool mirror_vertical );
void spawn_monsters_submap( map &map_self, const tripoint_rel_sm &gp, bool ignore_sight, bool spawn_nonlocal = false );
void spawn_monsters_submap_group( map &map_self, const tripoint_rel_sm &gp, mongroup &group, bool ignore_sight );
void add_tree_tops( map &map_self, const tripoint_rel_sm &grid );
void shift_traps( map &map_self, const point_rel_sm &shift );
void draw_map( map &map_self, mapgendata &dat );
int calc_max_populated_zlev( map &map_self );
void invalidate_max_populated_zlev( map &map_self, int zlev );
int determine_wall_corner( const map &map_self, const tripoint_bub_ms &p );
std::unique_ptr<vehicle> add_vehicle_to_map( map &map_self, std::unique_ptr<vehicle> veh, bool merge_wrecks );
void update_submaps_with_active_items( map &map_self );
std::list < tripoint_bub_ms > find_furnitures_with_flag_in_radius( const map &map_self, const tripoint_bub_ms &center, size_t radius, const std::string &flag, size_t radiusz = 0 );
std::list < tripoint_bub_ms > find_furnitures_with_flag_in_radius( const map &map_self, const tripoint_bub_ms &center, size_t radius, ter_furn_flag flag, size_t radiusz = 0 );
std::list < Creature * > get_creatures_in_radius( const map &map_self, const tripoint_bub_ms &center, size_t radius, size_t radiusz = 0 );
std::list < Creature * > get_creatures_in_radius_circ( const map &map_self, const tripoint_bub_ms &center, size_t radius, size_t radiusz = 0 );
} // namespace ccb::domains::maps

#endif // CATA_SRC_DOMAINS_MAP_MAP_WORLD_OPS_H
