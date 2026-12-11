#pragma once
#ifndef CATA_SRC_DOMAINS_MAP_MAP_QUERY_OPS_H
#define CATA_SRC_DOMAINS_MAP_MAP_QUERY_OPS_H

// Domain service declarations for lightweight map spatial, terrain, field, vehicle, and item queries.

#include <climits>
#include <cstddef>
#include <set>
#include <string>
#include <vector>

#include "domains/systems/calendar.h"
#include "domains/systems/coordinates.h"
#include "core/map_fwd.h"
#include "domains/character/effect_source.h"
#include "domains/systems/enums.h"
#include "domains/items/item_stack.h"
#include "domains/map/map_iterator.h"
#include "domains/map/mapdata.h"
#include "domains/map/point.h"
#include "domains/systems/safe_reference.h"
#include "domains/systems/type_id.h"
#include "domains/vehicles/vpart_position.h"

class Character;
class item;
struct trap;

namespace ccb::domains::maps
{

tripoint_abs_sm get_abs_sub( const map &m );
tripoint_abs_ms get_abs( const map &m, const tripoint_bub_ms &p );
tripoint_bub_ms get_bub( const map &m, const tripoint_abs_ms &p );
point_bub_ms get_bub( const map &m, const point_abs_ms &p );

bool inbounds( const map &m, const tripoint_bub_ms &p );
bool inbounds( const map &m, const tripoint_abs_ms &p );
bool inbounds( const map &m, const tripoint_abs_sm &p );
bool inbounds( const map &m, const tripoint_abs_omt &p );
bool inbounds( const map &m, const point_bub_ms &p );

tripoint_range<tripoint_bub_ms> points_in_radius( const map &m, const tripoint_bub_ms &center,
        std::size_t radius, std::size_t radiusz = 0 );

ter_id ter( const map &m, const tripoint_bub_ms &p );
ter_id ter( const map &m, const point_bub_ms &p );
bool ter_set( map &m, const tripoint_bub_ms &p, const ter_id &new_terrain,
              bool avoid_creatures = false );
bool ter_set( map &m, const point_bub_ms &p, const ter_id &new_terrain,
              bool avoid_creatures = false );

bool has_furn( const map &m, const tripoint_bub_ms &p );
bool has_furn( const map &m, const point_bub_ms &p );
furn_id furn( const map &m, const tripoint_bub_ms &p );
furn_id furn( const map &m, const point_bub_ms &p );
bool furn_set( map &m, const tripoint_bub_ms &p, const furn_id &new_furniture,
               bool furn_reset = false, bool avoid_creatures = false,
               bool allow_on_open_air = false );
bool furn_set( map &m, const point_bub_ms &p, const furn_id &new_furniture,
               bool avoid_creatures = false, bool allow_on_open_air = false );
void furn_clear( map &m, const tripoint_bub_ms &p );
void furn_clear( map &m, const point_bub_ms &p );

bool has_flag( const map &m, const std::string &flag, const tripoint_bub_ms &p );
bool has_flag( const map &m, ter_furn_flag flag, const tripoint_bub_ms &p );
bool has_flag( const map &m, ter_furn_flag flag, const point_bub_ms &p );
bool has_flag_ter( const map &m, const std::string &flag, const tripoint_bub_ms &p );
bool has_flag_ter( const map &m, ter_furn_flag flag, const tripoint_bub_ms &p );
bool has_flag_ter( const map &m, ter_furn_flag flag, const point_bub_ms &p );
bool has_flag_furn( const map &m, const std::string &flag, const tripoint_bub_ms &p );
bool has_flag_furn( const map &m, ter_furn_flag flag, const tripoint_bub_ms &p );
bool has_flag_ter_or_furn( const map &m, const std::string &flag, const tripoint_bub_ms &p );
bool has_flag_ter_or_furn( const map &m, ter_furn_flag flag, const tripoint_bub_ms &p );

bool impassable( const map &m, const tripoint_bub_ms &p );
bool impassable( const map &m, const point_bub_ms &p );
bool passable( const map &m, const tripoint_bub_ms &p );
bool is_outside( const map &m, const tripoint_bub_ms &p );
bool clear_path( const map &m, const tripoint_bub_ms &f, const tripoint_bub_ms &t, int range,
                 int cost_min, int cost_max );
bool sees( const map &m, const tripoint_bub_ms &f, const tripoint_bub_ms &t, int range,
           bool with_fields = true );
bool pl_sees( const map &m, const tripoint_bub_ms &t, int max_range );

const trap &tr_at( const map &m, const tripoint_bub_ms &p );
const trap &tr_at( const map &m, const tripoint_abs_ms &p );
bool has_items( const map &m, const tripoint_bub_ms &p );

safe_reference<map> get_context_reference( map &m );
void invalidate_map_cache( map &m, int zlev );
void set_seen_cache_dirty( map &m, const tripoint_bub_ms &change_location );
void set_seen_cache_dirty( map &m, int zlevel );

void emit_field( map &m, const tripoint_bub_ms &pos, const emit_id &src, float mul = 1.0f );
bool add_field( map &m, const tripoint_bub_ms &p, const field_type_id &type_id,
                int intensity = INT_MAX, const time_duration &age = 0_turns,
                bool hit_player = true, effect_source source = effect_source() );

optional_vpart_position veh_at( const map &m, const tripoint_bub_ms &p );
optional_vpart_position veh_at( const map &m, const tripoint_abs_ms &p );

std::vector<item *> items_at( map &m, const tripoint_bub_ms &p );
void i_rem( map &m, const tripoint_bub_ms &p, item *it );
item &add_item_or_charges( map &m, const tripoint_bub_ms &pos, item obj, bool overflow = true,
                           Character *dropper = nullptr );
item &add_item( map &m, const tripoint_bub_ms &p, item new_item );
void spawn_item( map &m, const tripoint_bub_ms &p, const itype_id &type_id,
                 unsigned quantity = 1, int charges = 0,
                 const time_point &birthday = calendar::before_time_starts, int damlevel = 0,
                 const std::set<flag_id> &flags = {}, const std::string &variant = "",
                 const std::string &faction = "" );

} // namespace ccb::domains::maps

#endif // CATA_SRC_DOMAINS_MAP_MAP_QUERY_OPS_H
