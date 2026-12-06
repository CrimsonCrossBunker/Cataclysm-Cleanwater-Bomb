#pragma once
#ifndef CATA_SRC_DOMAINS_MAP_MAP_DESTRUCTION_OPS_H
#define CATA_SRC_DOMAINS_MAP_MAP_DESTRUCTION_OPS_H

// Domain service declarations for map bashing, terrain/furniture destruction, and z-level collapse operations.

#include <map>
#include <string>

#include "domains/systems/coordinates.h"
#include "domains/map/map_types.h"
#include "domains/systems/type_id.h"

class Creature;
struct map_data_common_t;
struct projectile;
struct vehicle_part;

namespace ccb::domains::maps
{
bool try_fall( map &map_self, const tripoint_bub_ms &p, Creature *c );
bool is_bashable( const map &map_self, const tripoint_bub_ms &p, bool allow_floor = false );
bool is_bashable_ter( const map &map_self, const tripoint_bub_ms &p, bool allow_floor = false );
bool is_bashable_furn( const map &map_self, const tripoint_bub_ms &p );
int bash_rating( const map &map_self, const std::map<damage_type_id, int> &str, const tripoint_bub_ms &p, bool allow_floor = false );
void batter( map &map_self, const tripoint_bub_ms &p, int power, int tries = 1, bool silent = false );
void destroy( map &map_self, const tripoint_bub_ms &p, bool silent = false );
void destroy_furn( map &map_self, const tripoint_bub_ms &, bool silent = false );
void crush( map &map_self, const tripoint_bub_ms &p );
double shoot( map &map_self, const tripoint_bub_ms &p, projectile &proj, bool hit_items );
int collapse_check( const map &map_self, const tripoint_bub_ms &p );
void collapse_at( map &map_self, const tripoint_bub_ms &p, bool silent, bool was_supporting = false, bool destroy_pos = true );
void smash_items( map &map_self, const tripoint_bub_ms &p, int power, const std::string &cause_message, vehicle_part *vp_wheel = nullptr, vehicle *veh = nullptr );
bash_params bash( map &map_self, const tripoint_bub_ms &p, const std::map<damage_type_id, int> &str, bool silent = false, bool destroy = false, bool bash_floor = false, const vehicle *bashing_vehicle = nullptr, bool repair_missing_ground = true );
bash_params bash( map &map_self, const tripoint_bub_ms &p, int str, bool silent = false, bool destroy = false, bool bash_floor = false, const vehicle *bashing_vehicle = nullptr, bool repair_missing_ground = true );
bool hit_with_acid( map &map_self, const tripoint_bub_ms &p );
bool hit_with_fire( map &map_self, const tripoint_bub_ms &p );
void support_dirty( map &map_self, const tripoint_bub_ms &p );
bool has_floor( const map &map_self, const tripoint_bub_ms &p );
bool has_floor_or_water( const map &map_self, const tripoint_bub_ms &p );
bool supports_above( const map &map_self, const tripoint_bub_ms &p );
bool has_floor_or_support( const map &map_self, const tripoint_bub_ms &p );
bool has_vehicle_floor( const map &map_self, const tripoint_bub_ms &p );
void drop_everything( map &map_self, const tripoint_bub_ms &p );
void drop_furniture( map &map_self, const tripoint_bub_ms &p );
void drop_items( map &map_self, const tripoint_bub_ms &p );
void drop_vehicle( map &map_self, const tripoint_bub_ms &p );
void drop_fields( map &map_self, const tripoint_bub_ms &p );
void drop_creature( map &map_self, const tripoint_bub_ms &p );
void process_falling( map &map_self );
bool is_cornerfloor( const map &map_self, const tripoint_bub_ms &p );
int bash_rating_internal( const map &map_self, const std::map<damage_type_id, int> &str, const furn_t &furniture, const ter_t &terrain, bool allow_floor, const vehicle *veh, int part );
void bash_ter_furn( map &map_self, const tripoint_bub_ms &p, bash_params &params, bool repair_missing_ground = true );
void bash_items( map &map_self, const tripoint_bub_ms &p, bash_params &params );
void bash_vehicle( map &map_self, const tripoint_bub_ms &p, bash_params &params );
void bash_field( map &map_self, const tripoint_bub_ms &p, bash_params &params );
ter_str_id get_roof( const map &map_self, const tripoint_bub_ms &p, bool allow_air );
void drop_bash_results( map &map_self, const map_data_common_t &ter_furn, const tripoint_bub_ms &p );
} // namespace ccb::domains::maps

#endif // CATA_SRC_DOMAINS_MAP_MAP_DESTRUCTION_OPS_H
