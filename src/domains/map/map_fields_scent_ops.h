#pragma once
#ifndef CATA_SRC_DOMAINS_MAP_MAP_FIELDS_SCENT_OPS_H
#define CATA_SRC_DOMAINS_MAP_MAP_FIELDS_SCENT_OPS_H

// Domain service declarations for map fields, fire, scent, decay, weather, and plant operations.

#include <array>
#include <functional>
#include <optional>
#include <tuple>
#include <utility>
#include <vector>

#include "domains/systems/calendar.h"
#include "domains/systems/coordinates.h"
#include "domains/systems/enums.h"
#include "domains/map/map_scale_constants.h"
#include "domains/map/maptile_fwd.h"
#include "domains/systems/type_id.h"
#include "domains/systems/units.h"

class Character;
class Creature;
class field_entry;
class item;
class map;
class map_simulation_regions;
class monster;
class scent_map;
struct field_effect;
struct scent_block;

namespace ccb::domains::maps
{
std::tuple<maptile, maptile, maptile> get_wind_blockers( map &map_self, const int &winddirection,
        const tripoint_bub_ms &pos );
std::pair<tripoint_bub_ms, maptile> maptile_has_bounds( map &map_self, const tripoint_bub_ms &p,
        bool bounds_checked );
std::array<std::pair<tripoint_bub_ms, maptile>, 8> get_neighbors( map &map_self,
        const tripoint_bub_ms &p );
void spread_gas( map &map_self, field_entry &cur, const tripoint_bub_ms &p, int percent_spread,
                 const time_duration &outdoor_age_speedup, scent_block &sblk, const oter_id &om_ter );
void create_hot_air( map &map_self, const tripoint_bub_ms &p, int intensity );
bool gas_can_spread_to( map &map_self, field_entry &cur, const maptile &dst );
void gas_spread_to( map &map_self, field_entry &cur, maptile &dst, const tripoint_bub_ms &p );
int burn_body_part( map &map_self, Character &you, field_entry &cur, const bodypart_id &bp,
                    int scale );
void furniture_terrain_emit_fields( map &map_self,
                                    const map_simulation_regions *regions = nullptr );
bool has_nearby_fire( const map &map_self, const tripoint_bub_ms &p, int radius = 1 );
bool has_nearby_table( const map &map_self, const tripoint_bub_ms &p, int radius = 1 );
bool has_nearby_chair( const map &map_self, const tripoint_bub_ms &p, int radius = 1 );
bool has_nearby_ter( const map &map_self, const tripoint_bub_ms &p, const ter_id &type,
                     int radius = 1 );
bool is_roofed( const map &map_self, const tripoint_bub_ms &p, bool include_vehicles = true );
bool is_water_shallow_current( const map &map_self, const tripoint_bub_ms &p );
bool is_last_ter_wall( const map &map_self, bool no_furn, const point_bub_ms &p,
                       const point_bub_ms &max, direction dir );
bool tinder_at( map &map_self, const tripoint_bub_ms &p );
bool flammable_items_at( map &map_self, const tripoint_bub_ms &p, int threshold = 0 );
bool is_flammable( map &map_self, const tripoint_bub_ms &p );
point_bub_ms random_outdoor_tile( const map &map_self );
bool has_adjacent_furniture_with( const map &map_self, const tripoint_bub_ms &p,
                                  const std::function<bool( const furn_t & )> &filter );
bool terrain_moppable( map &map_self, const tripoint_bub_ms &p );
bool mop_spills( map &map_self, const tripoint_bub_ms &p );
void decay_fields_and_scent( map &map_self, const time_duration &amount,
                             const map_simulation_regions *regions = nullptr );
const std::vector<tripoint_bub_ms> &get_furn_field_locations( const map &map_self );
const std::vector<tripoint_bub_ms> &get_ter_field_locations( const map &map_self );
void create_burnproducts( map &map_self, const tripoint_bub_ms &p, const item &fuel,
                          const units::mass &burned_mass );
void process_fields( map &map_self );
void process_fields( map &map_self, scent_map &scents, const map_simulation_regions &regions );
void creature_in_field( map &map_self, Creature &critter );
time_duration mod_field_age( map &map_self, const tripoint_bub_ms &p, const field_type_id &type,
                             const time_duration &offset );
int mod_field_intensity( map &map_self, const tripoint_bub_ms &p, const field_type_id &type,
                         int offset );
time_duration set_field_age( map &map_self, const tripoint_bub_ms &p, const field_type_id &type,
                             const time_duration &age, bool isoffset = false );
int set_field_intensity( map &map_self, const tripoint_bub_ms &p, const field_type_id &type,
                         int new_intensity, bool isoffset = false );
bool has_field_at( const map &map_self, const tripoint_bub_ms &p, bool check_bounds = true );
bool has_field_at( const map &map_self, const tripoint_bub_ms &p, const field_type_id &type );
std::optional<field_entry> get_impassable_field_at( map &map_self, const tripoint_bub_ms &p );
std::vector<field_type_id> get_impassable_field_type_ids_at( map &map_self,
        const tripoint_bub_ms &p );
bool impassable_field_at( map &map_self, const tripoint_bub_ms &p );
bool mopsafe_field_at( map &map_self, const tripoint_bub_ms &p );
const field_type_str_id &get_applicable_electricity_field( const map &map_self,
        const tripoint_bub_ms &p );
void on_field_modified( map &map_self, const tripoint_bub_ms &p, const field_type &fd_type );
void on_field_intensity_changed( map &map_self, const tripoint_bub_ms &p, const field_type &fd_type,
                                 int prev_intensity, int new_intensity );
void add_splatter( map &map_self, const field_type_id &type, const tripoint_bub_ms &where,
                   int intensity = 1 );
void add_splatter_trail( map &map_self, const field_type_id &type, const tripoint_bub_ms &from,
                         const tripoint_bub_ms &to );
void add_splash( map &map_self, const field_type_id &type, const tripoint_bub_ms &center,
                 int radius, int intensity );
void propagate_field( map &map_self, const tripoint_bub_ms &center, const field_type_id &type,
                      int amount, int max_intensity = 0 );
void scent_blockers( map &map_self,
                     std::array<std::array<bool, MAPSIZE_X>, MAPSIZE_Y> &blocks_scent,
                     std::array<std::array<bool, MAPSIZE_X>, MAPSIZE_Y> &reduces_scent, const point_bub_ms &min,
                     const point_bub_ms &max );
void handle_decayed_corpse( map &map_self, const item &it, const tripoint_abs_ms &pnt );
void rotten_item_spawn( map &map_self, const item &item, const tripoint_bub_ms &p );
void fill_funnels( map &map_self, const tripoint_bub_ms &p, const time_point &since );
void restock_fruits( map &map_self, const tripoint_bub_ms &p,
                     const time_duration &time_since_last_actualize );
void grow_plant( map &map_self, const tripoint_bub_ms &p );
void grow_plant( map &map_self, const tripoint_bub_ms &p, Character *grower );
void grow_terrain_plant( map &map_self, const tripoint_bub_ms &p );
void produce_sap( map &map_self, const tripoint_bub_ms &p,
                  const time_duration &time_since_last_actualize );
void cut_down_tree( map &map_self, tripoint_bub_ms p, point_rel_ms dir );
void maybe_apply_field_effect( const map &map_self, const std::vector<field_effect> &vfe,
                               Creature &critter );
void rad_scorch( map &map_self, const tripoint_bub_ms &p,
                 const time_duration &time_since_last_actualize );
void decay_cosmetic_fields( map &map_self, const tripoint_bub_ms &p,
                            const time_duration &time_since_last_actualize );
void player_in_field( map &map_self, Character &you );
void monster_in_field( map &map_self, monster &z );
void process_fields( map &map_self, scent_map &scents, const map_simulation_regions *regions );
void process_fields_in_submap( map &map_self, submap *current_submap,
                               const tripoint_bub_sm &submap_pos, scent_map &scents );
} // namespace ccb::domains::maps

#endif // CATA_SRC_DOMAINS_MAP_MAP_FIELDS_SCENT_OPS_H
