#pragma once
#ifndef CATA_SRC_DOMAINS_ITEMS_ITEM_COMBAT_OPS_H
#define CATA_SRC_DOMAINS_ITEMS_ITEM_COMBAT_OPS_H

// Domain service declarations for item melee, material, pricing, and comestible query operations.

#include <algorithm>
#include <cstdint>
#include <functional>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>
#include <vector>

#include "domains/systems/calendar.h"
#include "domains/systems/coordinates.h"
#include "core/item_fwd.h"
#include "domains/items/item_types.h"
#include "domains/items/item_reload.h"
#include "domains/systems/type_id.h"
#include "domains/systems/units.h"
#include "domains/items/visitable.h"

class Character;
class item;
class map;
struct itype_variant_data;
struct mtype;

namespace ccb::sim
{
class WorldRuntime;
} // namespace ccb::sim

namespace ccb::domains::items
{
bool activate_thrown( map &here, item &item_self, const tripoint_bub_ms &pos );
bool activate_thrown( item &item_self, const tripoint_bub_ms &pos ); // WAVE2-CROSS-SHARD
bool can_revive( const item &item_self );
bool ready_to_revive( const item &item_self, map &here, const tripoint_bub_ms &pos );
bool made_of_any_food_components( const item &item_self, bool deep_search = false );
std::string display_money( const item &item_self, unsigned int quantity, unsigned int total, const std::optional<unsigned int> &selected = std::nullopt );
std::string display_name_with_count( const item &item_self, unsigned int quantity, bool color_faults = false );
std::string print_compatible_mags_or_flags( const item &item_self,
        const ccb::sim::WorldRuntime *world = nullptr );
std::string layer_to_string( layer_level data );
bool is_internal_plutonium_fuel( const item &item_self );
void mark_internal_plutonium_fuel( item &item_self );
bool normalize_plutonium_fuel( item &item_self, bool allow_legacy_representation = false );
units::volume corpse_volume( const item &item_self, const mtype *corpse );
units::volume collapsed_volume_delta( const item &item_self );
int lift_strength( const item &item_self );
bool item_has_uses_recursive( const item &item_self, bool contents_only = false );
void add_rain_to_container( item &item_self, int charges = 1,
                            time_point turn = calendar::turn_zero );
bool has_quality_nonrecursive( const item &item_self, const quality_id &qual, int level = 1 );
int get_quality_nonrecursive( const item &item_self, const quality_id &id, bool strict_boiling = true );
int get_quality_nonrecursive( const item &item_self, const quality_id &id, bool strict_boiling,
                              const ccb::sim::WorldRuntime *world );
float get_quality_speed( const item &item_self, const quality_id &id, int level, const Character *crafter = nullptr );
void compress_charges_or_liquid( item &item_self, int &compcount );
bool craft_has_charges( const item &item_self );
time_duration brewing_time( const item &item_self, const ccb::sim::WorldRuntime *world = nullptr );
const std::map<std::pair<itype_id, std::string>, int> &brewing_results( const item &item_self );
time_duration composting_time( const item &item_self, const ccb::sim::WorldRuntime *world = nullptr );
const std::map<std::pair<itype_id, std::string>, int> &composting_results( const item &item_self );
std::vector<const material_type *> made_of_types( const item &item_self );
bool made_of_any( const item &item_self, const std::set<material_id> &mat_idents );
bool only_made_of( const item &item_self, const std::set<material_id> &mat_idents );
bool is_frozen_liquid( const item &item_self );
int charges_per_volume( const item &item_self, const units::volume &vol, bool suppress_warning = false );
int charges_per_weight( const item &item_self, const units::mass &m, bool suppress_warning = false );
bool read_extended_photos( const item &item_self, std::vector<ItemExtendedPhotoDef> &extended_photos, std::string_view var_name, bool insert_at_begin );
void write_extended_photos( item &item_self, const std::vector<ItemExtendedPhotoDef> &, const std::string & );
const ItemFlagsSet &get_prefix_flags( const item &item_self );
const ItemFlagsSet &get_suffix_flags( const item &item_self );
item &set_flag_recursive( item &item_self, const flag_id &flag );
void unset_flags( item &item_self );
bool has_vitamin( const item &item_self, const vitamin_id &vitamin );
template<typename Container, typename T = std::decay_t<decltype( *std::declval<const Container &>().begin() )>>
inline bool has_any_vitamin( const item &item_self, const Container &vitamins )
{
    return std::any_of( vitamins.begin(), vitamins.end(), [&]( const T &vitamin ) {
        return has_vitamin( item_self, vitamin );
    } );
}
bool has_property( const item &item_self, const std::string &prop );
std::string get_property_string( const item &item_self, const std::string &prop, const std::string &def = "" );
int64_t get_property_int64_t( const item &item_self, const std::string &prop, int64_t def = 0 );
bool has_itype_variant( const item &item_self, bool check_option = true );
bool has_itype_variant( const item &item_self, bool check_option, const ccb::sim::WorldRuntime *world );
const itype_variant_data &itype_variant( const item &item_self );
void set_itype_variant( item &item_self, const std::string &variant,
                        const ccb::sim::WorldRuntime *world = nullptr );
void clear_itype_variant( item &item_self );
std::string variant_description( const item &item_self );
bool release_monster( item &item_self, const tripoint_bub_ms &target, int radius = 0,
                      ccb::sim::WorldRuntime *world = nullptr );
int contain_monster( item &item_self, const tripoint_bub_ms &target,
                     ccb::sim::WorldRuntime *world = nullptr );
VisitResponse visit_contents( item &item_self, const std::function < VisitResponse( item *, item * ) > &func, item *parent = nullptr );
void select_itype_variant( item &item_self, const ccb::sim::WorldRuntime *world = nullptr );
bool can_have_itype_variant( const item &item_self );
bool possible_itype_variant( const item &item_self, const std::string &test );
} // namespace ccb::domains::items

#endif // CATA_SRC_DOMAINS_ITEMS_ITEM_COMBAT_OPS_H
