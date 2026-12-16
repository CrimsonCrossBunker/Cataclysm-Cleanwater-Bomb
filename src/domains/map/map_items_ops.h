#pragma once
#ifndef CATA_SRC_DOMAINS_MAP_MAP_ITEMS_OPS_H
#define CATA_SRC_DOMAINS_MAP_MAP_ITEMS_OPS_H

// Domain service declarations for map item transfer, processing, and item/charge queries.

#include <functional>
#include <list>
#include <utility>
#include <vector>

#include "domains/items/active_item_cache.h"
#include "domains/systems/coordinates.h"
#include "domains/systems/enums.h"
#include "domains/items/item_location.h"
#include "domains/systems/type_id.h"
#include "domains/systems/units.h"

class Creature;
class map_simulation_regions;
class submap;
class vehicle;

namespace ccb::domains::maps
{
bool sees_some_items( const map &map_self, const tripoint_bub_ms &p, const Creature &who );
bool sees_some_items( const map &map_self, const tripoint_bub_ms &p, const tripoint_bub_ms &from );
bool could_see_items( const map &map_self, const tripoint_bub_ms &p, const Creature &who );
bool could_see_items( const map &map_self, const tripoint_bub_ms &p, const tripoint_bub_ms &from );
bool only_liquid_in_liquidcont( map &map_self, const tripoint_bub_ms &p );
void add_corpse( map &map_self, const tripoint_bub_ms &p );
item liquid_from( map &map_self, const tripoint_bub_ms &p );
void spawn_artifact( map &map_self, const tripoint_bub_ms &p, const relic_procgen_id &id,
                     int max_attributes = 5, int power_level = 1000, int max_negative_power = -2000,
                     bool is_resonant = false );
units::volume max_volume( map &map_self, const tripoint_bub_ms &p );
units::volume free_volume( map &map_self, const tripoint_bub_ms &p );
units::volume stored_volume( map &map_self, const tripoint_bub_ms &p );
int transfer_item_or_charges( map &map_self, const tripoint_bub_ms &pos, item_location source,
                              item prepared, Character &dropper, int source_range = 1, bool overflow = false,
                              item_location *placed = nullptr );
bool is_safe_item_drop_tile( const map &here, const tripoint_bub_ms &tile );
int unload_furniture_item( map &map_self, item_location source, Character &who,
                           item_location *placed = nullptr );
int unload_furniture_item( map &map_self, const tripoint_bub_ms &destination,
                           const item_location &source, item portion, Character &who, item_location *placed = nullptr );
int settle_item_on_ground( map &map_self, const tripoint_bub_ms &pos, item_location source,
                           Character *dropper, item_location *placed = nullptr );
float item_category_spawn_rate( map &map_self, const item &itm );
item &add_item_unprocessed( map &map_self, const tripoint_bub_ms &p, item new_item,
                            bool retain_liquid = false );
void make_active( map &map_self, item_location &loc );
void make_active( map &map_self, tripoint_abs_sm const &loc );
void update_lum( map &map_self, item_location &loc, bool add );
units::energy consume_ups( map &map_self, const std::vector<tripoint_bub_ms> &reachable_pts,
                           units::energy qty );
units::energy consume_ups( map &map_self, const tripoint_bub_ms &origin, int range,
                           units::energy qty );
std::list<std::pair<tripoint_bub_ms, item *> > get_rc_items( map &map_self,
        const tripoint_bub_ms &p = { -1, -1, -1 } );
std::pair<item *, tripoint_bub_ms> _add_item_or_charges( map &map_self, const tripoint_bub_ms &pos,
        item obj, int &copies_remaining, bool overflow = true, Character *dropper = nullptr,
        const std::function<bool( int )> &take_source = {} );
int transfer_item_or_charges_impl( map &map_self, const tripoint_bub_ms &pos, item_location source,
                                   item prepared, Character *dropper, int source_range, bool overflow, item_location *placed,
                                   bool direct_map_source );
void process_items( map &map_self, const map_simulation_regions *regions = nullptr );
std::vector<item_reference> item_network_connections( map &map_self, vehicle *power_grid );
void process_items_in_submap( map &map_self, submap &current_submap, const tripoint_rel_sm &gridp,
                              bool process_all = false );
void process_items_in_vehicles( map &map_self, submap &current_submap, bool process_all = false );
void process_items_in_vehicle( map &map_self, vehicle &cur_veh, submap &current_submap,
                               bool process_all = false );
std::list < item_location > get_active_items_in_radius( map &map_self,
        const tripoint_bub_ms &center, int radius );
std::list < item_location > get_active_items_in_radius( map &map_self,
        const tripoint_bub_ms &center, int radius, special_item_type type );
bool has_haulable_items( map &map_self, const tripoint_bub_ms &pos );
std::vector < item_location > get_haulable_items( map &map_self, const tripoint_bub_ms &pos );
} // namespace ccb::domains::maps

#endif // CATA_SRC_DOMAINS_MAP_MAP_ITEMS_OPS_H
