#pragma once
#ifndef CATA_SRC_DOMAINS_ITEMS_ITEM_POCKETS_OPS_H
#define CATA_SRC_DOMAINS_ITEMS_ITEM_POCKETS_OPS_H

// Domain service declarations for item container, pocket, capacity, and e-storage operations.

#include <climits>
#include <functional>
#include <list>
#include <string>
#include <utility>
#include <vector>

#include "domains/systems/coordinates.h"
#include "core/item_fwd.h"
#include "domains/items/item_types.h"
#include "domains/systems/enums.h"
#include "domains/items/item_location.h"
#include "domains/items/item_reload.h"
#include "domains/items/pocket_type.h"
#include "domains/systems/ret_val.h"
#include "domains/systems/type_id.h"
#include "domains/systems/units.h"

class Character;
class item;
class item_contents;
class item_pocket;
class map;
struct itype;

namespace ccb::sim
{
class WorldRuntime;
} // namespace ccb::sim

namespace ccb::domains::items
{
bool default_container_pocket( const item_pocket &pocket );
bool is_estorage( const item &item_self );
bool is_estorage_usable( const item &item_self, const Character &who );
bool is_estorable( const item &item_self );
bool is_estorable_exclusive( const item &item_self );
bool is_ecopiable( const item &item_self );
bool efiles_all_browsed( const item &item_self );
units::ememory ememory_size( const item &item_self );
units::ememory total_ememory( const item &item_self );
units::ememory occupied_ememory( const item &item_self );
units::ememory remaining_ememory( const item &item_self );
item *get_recipe_catalog( item &item_self );
const item *get_recipe_catalog( const item &item_self );
item *get_photo_gallery( item &item_self );
const item *get_photo_gallery( const item &item_self );
int total_photos( const item &item_self );
bool is_software( const item &item_self );
bool same_contents( const item &item_self, const item &rhs );
bool combine( item &item_self, const item &rhs );
bool seal( item &item_self );
bool all_pockets_sealed( const item &item_self );
bool any_pockets_sealed( const item &item_self );
bool is_container_with_restriction( const item &item_self );
bool is_single_container_with_restriction( const item &item_self );
bool has_pocket_type( const item &item_self, pocket_type pk_type );
bool has_any_with( const item &item_self, const std::function<bool( const item & )> &filter, pocket_type pk_type );
bool all_pockets_rigid( const item &item_self );
std::vector<item_pocket *> get_pockets( item &item_self, const std::function<bool( const item_pocket &pocket )> & include_pocket );
std::vector<const item_pocket *> get_pockets( const item &item_self, const std::function<bool( const item_pocket &pocket )> & include_pocket );
std::vector<const item_pocket *> get_container_pockets( const item &item_self );
std::vector<item_pocket *> get_container_pockets( item &item_self );
std::vector<const item_pocket *> get_standard_pockets( const item &item_self );
std::vector<item_pocket *> get_standard_pockets( item &item_self );
std::vector<item_pocket *> get_ablative_pockets( item &item_self );
std::vector<const item_pocket *> get_ablative_pockets( const item &item_self );
std::vector<const item_pocket *> get_container_and_mod_pockets( const item &item_self );
std::vector<item_pocket *> get_container_and_mod_pockets( item &item_self );
void update_modified_pockets( item &item_self );
void validate_mod_pocket_refs( const item &item_self );
item_pocket *contained_where( item &item_self, const item &contained );
const item_pocket *contained_where( const item &item_self, const item &contained );
bool is_container_full( const item &item_self, bool allow_bucket = false );
int fill_with( item &item_self, const item &contained, int amount = INT_MAX, bool unseal_pockets = false, bool allow_sealed = false, bool ignore_settings = false, bool into_bottom = false, bool allow_nested = true, Character *carrier = nullptr );
int get_remaining_capacity_for_liquid( const item &item_self, const item &liquid, bool allow_bucket = false, rem_cap_return *err = nullptr );
int get_remaining_capacity_for_liquid( const item &item_self, const item &liquid, const Character &p, rem_cap_return *err = nullptr );
units::volume get_volume_capacity( const item &item_self, const std::function<bool( const item_pocket & )> &include_pocket = default_container_pocket );
units::volume get_volume_capacity_recursive( const item &item_self, const std::function<bool( const item_pocket & )> & include_pocket, const std::function<bool( const item_pocket & )> &check_pocket_tree, units::volume &out_volume_expansion );
units::mass get_total_weight_capacity( const item &item_self, bool unrestricted_pockets_only = false );
units::volume get_remaining_volume( const item &item_self, const std::function<bool( const item_pocket & )> &include_pocket = default_container_pocket );
units::volume get_remaining_volume_recursive( const item &item_self, const std::function<bool( const item_pocket & )> & include_pocket, const std::function<bool( const item_pocket & )> &check_pocket_tree, units::volume &out_volume_expansion );
units::mass get_remaining_weight_capacity( const item &item_self, bool unrestricted_pockets_only = false );
units::volume get_contents_volume( const item &item_self, const std::function<bool( const item_pocket & )> &include_pocket = default_container_pocket );
units::mass get_total_contained_weight( const item &item_self, bool unrestricted_pockets_only = false );
units::volume get_biggest_pocket_capacity( const item &item_self );
bool has_unrestricted_pockets( const item &item_self );
int get_pocket_size( const item &item_self );
bool can_attach_as_pocket( const item &item_self );
int obtain_cost( const item &item_self, const item &it );
int insert_cost( const item &item_self, const item &it );
void force_insert_item( item &item_self, const item &it, pocket_type pk_type );
item in_its_container( const item &item_self, int qty = 0,
                       const ccb::sim::WorldRuntime *world = nullptr );
item in_container( const item &item_self, const itype_id &container_type, int qty = 0,
                   bool sealed = true, const std::string &container_variant = "",
                   const ccb::sim::WorldRuntime *world = nullptr );
void add_automatic_whitelist( item &item_self );
void clear_automatic_whitelist( item &item_self );
bool is_funnel_container( const item &item_self, units::volume &bigger_than );
bool leak( item &item_self, map &here, Character *carrier, const tripoint_bub_ms &pos, item_pocket *pocke = nullptr );
bool is_bucket_nonempty( const item &item_self );
ret_val<void> is_compatible( const item &item_self, const item &it );
ret_val<void> can_contain( const item &item_self, const item &it, bool nested = false, bool ignore_rigidity = false, bool ignore_pkt_settings = true, bool ignore_non_container_pocket = false, const item_location &parent_it = item_location(), units::volume remaining_parent_volume = 10000000_ml, bool allow_nested = true );
ret_val<void> can_contain( const item &item_self, const item &it, int &copies_remaining, bool nested = false, bool ignore_rigidity = false, bool ignore_pkt_settings = true, bool ignore_non_container_pocket = false, const item_location &parent_it = item_location(), units::volume remaining_parent_volume = 10000000_ml, bool allow_nested = true );
ret_val<void> can_contain( const item &item_self, const itype &tp );
ret_val<void> can_contain_partial( const item &item_self, const item &it );
ret_val<void> can_contain_partial( const item &item_self, const item &it, int &copies_remaining, bool nested = false );
ret_val<void> can_contain_directly( const item &item_self, const item &it );
ret_val<void> can_contain_partial_directly( const item &item_self, const item &it );
std::pair<item_location, item_pocket *> best_pocket( item &item_self, const item &it, item_location &this_loc, const item *avoid = nullptr, bool allow_sealed = false, bool ignore_settings = false, bool nested = false, bool ignore_rigidity = false, bool allow_nested = true );
units::length max_containable_length( const item &item_self, bool unrestricted_pockets_only = false );
units::length min_containable_length( const item &item_self );
units::volume max_containable_volume( const item &item_self );
bool can_unload( const item &item_self );
bool contains_no_solids( const item &item_self );
bool will_spill( const item &item_self );
bool will_spill_if_unsealed( const item &item_self );
bool spill_open_pockets( item &item_self, Character &guy, const item *avoid = nullptr );
void overflow( item &item_self, map &here, const tripoint_bub_ms &pos, const item_location &loc = item_location::nowhere );
bool can_holster( const item &item_self, const item &obj );
void handle_liquid_or_spill( item &item_self, Character &guy, const item *avoid = nullptr );
std::vector<item *> efiles( item &item_self );
std::vector<const item *> efiles( const item &item_self );
void remove_internal( item &item_self, const std::function < bool( item & ) > &filter, int &count, std::list < item > &res );
std::list < const item * > all_items_container_top( const item &item_self );
std::list < item * > all_items_container_top( item &item_self );
item const *this_or_single_content( const item &item_self );
bool contents_only_one_type( const item &item_self );
ItemAggregate aggregated_contents( const item &item_self, int depth = 0, int maxdepth = 2 );
std::list < const item * > all_items_ptr( const item &item_self );
std::list < item * > all_items_ptr( item &item_self );
std::list < const item * > all_items_ptr( const item &item_self, pocket_type pk_type );
std::list < item * > all_items_ptr( item &item_self, pocket_type pk_type );
std::list < item * > all_known_contents( item &item_self );
std::list < const item * > all_known_contents( const item &item_self );
std::list < item * > all_holstered_items( item &item_self );
std::list < const item * > all_holstered_items( const item &item_self );
void clear_items( item &item_self );
void begin_bulk_fill( item &item_self );
void end_bulk_fill( item &item_self );
bool empty_container( const item &item_self );
item *get_item_with( item &item_self, const std::function < bool( const item & ) > &filter );
const item *get_item_with( const item &item_self, const std::function < bool( const item & ) > &filter );
item &legacy_front( item &item_self );
const item &legacy_front( const item &item_self );
void favorite_settings_menu( item &item_self, item_location il );
void combine( item &item_self, const item_contents &read_input, bool convert = false );
bool is_collapsed( const item &item_self );
void migrate_content_item( item &item_self, const item &contained );
std::list < item * > all_items_top_recursive( item &item_self, pocket_type pk_type );
std::list < const item * > all_items_top_recursive( const item &item_self, pocket_type pk_type );
} // namespace ccb::domains::items

#endif // CATA_SRC_DOMAINS_ITEMS_ITEM_POCKETS_OPS_H
