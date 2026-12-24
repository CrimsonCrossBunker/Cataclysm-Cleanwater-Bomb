#pragma once
#ifndef CATA_SRC_DOMAINS_CHARACTER_CHAR_INVENTORY_OPS_H
#define CATA_SRC_DOMAINS_CHARACTER_CHAR_INVENTORY_OPS_H

// Domain service declarations for Character inventory, wielding, and attire operations.

#include <functional>
#include <list>
#include <map>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "domains/character/body_part_set.h"
#include "domains/character/bodypart.h"
#include "domains/systems/cata_utility.h"
#include "core/character_fwd.h"
#include "domains/character/char_thermal_wounds_ops.h"
#include "domains/combat/damage.h"
#include "domains/character/character_components.h"
#include "domains/character/character_types.h"
#include "domains/systems/enums.h"
#include "domains/systems/game_constants.h"
#include "domains/items/item_location.h"
#include "domains/items/item_pocket.h"
#include "domains/items/item_types.h"
#include "domains/systems/ret_val.h"
#include "domains/character/subbodypart.h"
#include "domains/systems/units.h"

class JsonObject;
class JsonOut;
class item;
class map;
class vpart_reference;

namespace ccb::domains::character
{
bool has_mission_item( const Character &char_self, int mission_id );
bool is_wearing_power_armor( const Character &char_self, bool *hasHelmet = nullptr );
bool is_wearing_active_power_armor( const Character &char_self );
bool is_wearing_active_optcloak( const Character &char_self );
body_part_set exclusive_flag_coverage( const Character &char_self, const flag_id &flag );
void flag_encumbrance( Character &char_self );
void check_item_encumbrance_flag( Character &char_self );
bool natural_attack_restricted_on( const Character &char_self, const bodypart_id &bp );
bool natural_attack_restricted_on( const Character &char_self, const sub_bodypart_id &bp );
bool unwield( Character &char_self );
std::string weapname( const Character &char_self, bool color_faults = false );
std::string weapname_simple( const Character &char_self, bool color_faults = false );
std::string weapname_mode( const Character &char_self );
std::string weapname_ammo( const Character &char_self );
thermal_hit absorb_damage( Character &char_self, const bodypart_id &bp,
                           const std::optional<sub_bodypart_id> &sbp, damage_instance &dam,
                           bool damage_armor = true, bool resolve_wound = false );
void armor_use_power_when_hit( Character &char_self, damage_unit &du, item &armor );
bool armor_absorb( Character &char_self, damage_unit &du, item &armor, const bodypart_id &bp,
                   int roll, bool damage_armor = true );
bool armor_absorb( Character &char_self, damage_unit &du, item &armor, const bodypart_id &bp,
                   const sub_bodypart_id &sbp, int roll, bool damage_armor = true );
bool ablative_armor_absorb( Character &char_self, damage_unit &du, item &armor,
                            const sub_bodypart_id &bp, int roll, bool damage_armor = true );
void describe_damage( const Character &char_self, damage_unit &du, item &armor );
bool can_interface_armor( const Character &char_self );
void migrate_items_to_storage( Character &char_self, bool disintegrate );
resistances mutation_armor( const Character &char_self, bodypart_id bp );
float mutation_armor( const Character &char_self, bodypart_id bp, const damage_type_id &dt );
float mutation_armor( const Character &char_self, bodypart_id bp, const damage_unit &du );
std::vector<const item *> get_pseudo_items( const Character &char_self );
std::vector<item> crafting_pseudo_items( const Character &char_self );
void invalidate_pseudo_items( Character &char_self );
bool wield_contents( Character &char_self, item &container, item *internal_item = nullptr,
                     bool penalties = true, int base_cost = INVENTORY_HANDLING_PENALTY );
void use_wielded( Character &char_self );
void on_worn_item_transform( Character &char_self, const item &old_it, const item &new_it );
void toolmod_add( Character &char_self, item_location tool, item_location mod );
void process_items( Character &char_self, map *here );
void leak_items( Character &char_self );
void search_surroundings( Character &char_self );
bool has_worn_module_with_flag( Character &char_self, const flag_id &f );
bool consume_charges( Character &char_self, item &used, int qty );
item reduce_charges( Character &char_self, item *it, int quantity );
int item_handling_cost( const Character &char_self, const item &it, bool penalties = true,
                        int base_cost = INVENTORY_HANDLING_PENALTY, int charges_in_it = -1, bool bulk_cost = false );
int item_store_cost( const Character &char_self, const item &it, const item &container,
                     bool penalties = true, int base_cost = INVENTORY_HANDLING_PENALTY );
int item_retrieve_cost( const Character &char_self, const item &it, const item &container,
                        bool penalties = true, int base_cost = INVENTORY_HANDLING_PENALTY );
int item_wear_cost( const Character &char_self, const item &it );
int count_softwares( Character &char_self, const itype_id &id );
std::vector < item_location > nearby( const Character &char_self,
                                      const std::function < bool( const item *, const item * ) > &func, int radius = 1 );
std::list < item > remove_worn_items_with( Character &char_self,
        const std::function < bool( item & ) > &filter );
void clear_worn( Character &char_self );
std::vector < item_location > top_items_loc( Character &char_self );
item *invlet_to_item( const Character &char_self, int invlet );
item &i_at( Character &char_self, int position );
const item &i_at( const Character &char_self, int position );
int get_item_position( const Character &char_self, const item *it );
item_location transfer_item_to_inventory( Character &char_self, item_location &source,
        item prepared, bool allow_wield = true, Character *donor = nullptr );
bool transfer_furniture_item_to_inventory( Character &char_self, item_location &source );
ret_val < item_location > i_add_or_fill( Character &char_self, item &it, bool should_stack = true,
        const item *avoid = nullptr, const item *original_inventory_item = nullptr, bool allow_drop = true,
        bool allow_wield = true, bool ignore_pkt_settings = false );
bool pour_into( Character &char_self, item_location &container, item &liquid, bool ignore_settings,
                bool silent );
bool pour_into( const Character &char_self, const vpart_reference &vp, item &liquid );
void i_rem_keep_contents( Character &char_self, const item *it );
bool i_drop_at( Character &char_self, item &it, int qty = 1 );
void handle_contents_changed( Character &char_self,
                              const std::vector < item_location > &containers );
std::bitset < std::numeric_limits < char>::max() > allocated_invlets( const Character &char_self );
bool has_active_item( const Character &char_self, const itype_id &id );
void remove_mission_items( Character &char_self, int mission_id );
bool add_or_drop_with_msg( Character &char_self, item &it, bool unloading = false,
                           const item *avoid = nullptr, const item *original_inventory_item = nullptr );
bool unload( Character &char_self, item_location &loc, bool bypass_activity = false,
             const item_location &new_container = item_location::nowhere );
units::length max_single_item_length( const Character &char_self );
units::volume max_single_item_volume( const Character &char_self );
units::mass weight_carried_with_tweaks( const Character &char_self,
                                        const CharacterItemTweaks &tweaks );
units::mass weight_carried_with_tweaks( const Character &char_self,
                                        const std::vector < std::pair < item_location, int>> &locations );
units::volume volume_capacity( const Character &char_self,
                               const std::function < bool( const item_pocket & ) > &include_pocket =
                                   item_pocket::ok_default_containers );
units::volume volume_capacity_recursive( const Character &char_self,
        const std::function < bool( const item_pocket & ) > &include_pocket,
        const std::function < bool( const item_pocket & ) > &check_pocket_tree );
units::volume free_space( const Character &char_self,
                          const std::function < bool( const item_pocket & ) > &include_pocket = [](
                                      const item_pocket &pocket )
{
    return !pocket.is_restricted() && item_pocket::ok_for_solids( pocket );
}, const std::function < bool( const item_pocket & ) > &check_pocket_tree =
    item_pocket::ok_default_containers );
bool can_pickVolume_partial( const Character &char_self, const item &it, bool safe = false,
                             const item *avoid = nullptr, bool ignore_pkt_settings = true,
                             bool ignore_non_container_pocket = false );
bool can_pickWeight( const Character &char_self, const item &it, bool safe = true );
bool can_pickWeight_partial( const Character &char_self, const item &it, bool safe = true );
std::pair < item_location, item_pocket * > best_pocket( Character &char_self, const item &it,
        const item *avoid = nullptr, bool ignore_settings = false );
std::vector < CharacterPocketWithConstraints > get_all_pockets_with_constraints(
    Character &char_self, const std::function < bool( const item_pocket & ) > &include_pocket,
    const std::function < bool( const item_pocket & ) > &check_pocket_tree );
std::vector < pocket_data_with_parent > get_all_pocket_with_parent( Character &char_self,
        const std::function < bool( const item_pocket * ) > &filter = return_true < const item_pocket * >,
        const std::function < bool( const pocket_data_with_parent &a, const pocket_data_with_parent &b ) >
        *sort_func = nullptr );
bool wield_charges( Character &char_self, item_location source, int quantity );
void clear_inventory_search_cache( Character &char_self );
void reassign_item( Character &char_self, item &it, int invlet );
void drop_invalid_inventory( Character &char_self );
std::list < item * > get_dependent_worn_items( Character &char_self, const item &it );
bool covered_with_flag( const Character &char_self, const flag_id &flag,
                        const body_part_set &parts );
bool is_waterproof( const Character &char_self, const body_part_set &parts );
bool is_wearing_on_bp( const Character &char_self, const itype_id &it, const bodypart_id &bp );
item item_worn_with_flag( const Character &char_self, const flag_id &flag, const bodypart_id &bp );
item item_worn_with_flag( const Character &char_self, const flag_id &flag );
item *item_worn_with_id( Character &char_self, const itype_id &id );
bool meets_stat_requirements( const Character &char_self, const item &it );
bodypart_id most_staunchable_bp( Character &char_self );
bodypart_id most_staunchable_bp( Character &char_self, int &max );
void store_carried_items( const Character &char_self, JsonOut &json );
void load_carried_items( Character &char_self, const JsonObject &data );
void refresh_carried_item_caches( Character &char_self );
void toggle_hauling( Character &char_self );
void start_hauling( Character &char_self, const std::vector < item_location > &items_to_haul );
void stop_hauling( Character &char_self );
void start_autohaul( Character &char_self );
void stop_autohaul( Character &char_self );
bool is_autohauling( const Character &char_self );
bool trim_haul_list( Character &char_self, const std::vector < item_location > &valid_items );
void cache_visit_items_with( Character &char_self, const itype_id &type,
                             const std::function < void( item_location & ) > &do_func );
void cache_visit_items_with( Character &char_self, const flag_id &type_flag,
                             const std::function < void( item_location & ) > &do_func );
void cache_visit_items_with( Character &char_self, const std::string &key,
                             bool( item::*filter_func )() const, const std::function < void( item_location & ) > &do_func );
void cache_visit_items_with( Character &char_self, const std::string &key, const itype_id &type,
                             const flag_id &type_flag, bool( item::*filter_func )() const,
                             const std::function < void( item_location & ) > &do_func );
void cache_visit_items_with( const Character &char_self, const itype_id &type,
                             const std::function < void( const item_location & ) > &do_func );
void cache_visit_items_with( const Character &char_self, const flag_id &type_flag,
                             const std::function < void( const item_location & ) > &do_func );
void cache_visit_items_with( const Character &char_self, const std::string &key,
                             bool( item::*filter_func )() const,
                             const std::function < void( const item_location & ) > &do_func );
void cache_visit_items_with( const Character &char_self, const std::string &key,
                             const itype_id &type, const flag_id &type_flag, bool( item::*filter_func )() const,
                             const std::function < void( const item_location & ) > &do_func );
bool cache_has_item_with_flag( const Character &char_self, const flag_id &type_flag,
                               bool need_charges = false );
std::vector < item_location > cache_get_items_with( Character &char_self, const itype_id &type,
        const std::function < bool( item_location & ) > &do_and_check_func = return_true
                < item_location > );
std::vector < item_location > cache_get_items_with( Character &char_self, const flag_id &type_flag,
        const std::function < bool( item_location & ) > &do_and_check_func = return_true
                < item_location > );
std::vector < item_location > cache_get_items_with( Character &char_self, const std::string &key,
        bool( item::*filter_func )() const,
        const std::function < bool( item_location & ) > &do_and_check_func = return_true
                < item_location > );
std::vector < item_location > cache_get_items_with( Character &char_self, const std::string &key,
        const itype_id &type, const flag_id &type_flag, bool( item::*filter_func )() const,
        const std::function < bool( item_location & ) > &do_and_check_func = return_true
                < item_location > );
std::vector < item_location > cache_get_items_with( const Character &char_self,
        const itype_id &type, const std::function < bool( const item_location & ) > &check_func =
            return_true < item_location > );
std::vector < item_location > cache_get_items_with( const Character &char_self,
        const flag_id &type_flag, const std::function < bool( const item_location & ) > &check_func =
            return_true < item_location > );
std::vector < item_location > cache_get_items_with( const Character &char_self,
        const std::string &key, bool( item::*filter_func )() const,
        const std::function < bool( const item_location & ) > &check_func = return_true < item_location > );
std::vector < item_location > cache_get_items_with( const Character &char_self,
        const std::string &key, const itype_id &type, const flag_id &type_flag,
        bool( item::*filter_func )() const,
        const std::function < bool( const item_location & ) > &check_func = return_true < item_location > );
void add_to_inv_search_caches( const Character &char_self, item &it );
units::energy available_ups( const Character &char_self );
units::energy consume_ups( Character &char_self, units::energy qty, int radius = -1 );
item find_firestarter_with_charges( const Character &char_self, int quantity );
bool has_fire( const Character &char_self, int quantity );
void use_fire( Character &char_self, int quantity );
bool can_stash( Character &char_self, const item &it, bool ignore_pkt_settings = false );
bool can_stash( Character &char_self, const item &it, int &copies_remaining,
                bool ignore_pkt_settings = false );
bool can_stash_partial( Character &char_self, const item &it, bool ignore_pkt_settings = false );
bool can_stash_partial( Character &char_self, const item &it, int &copies_remaining,
                        bool ignore_pkt_settings = false );
std::map < bodypart_id, int > get_all_armor_type( const Character &char_self,
        const damage_type_id &dt );
void on_item_wear( Character &char_self, const item &it );
void on_item_takeoff( Character &char_self, const item &it );
void on_worn_item_washed( Character &char_self, const item &it );
void on_item_acquire( Character &char_self, const item &it );
void clear_moncams( Character &char_self );
void remove_moncam( Character &char_self, const mtype_id &moncam_id );
void add_moncam( Character &char_self, const std::pair < mtype_id, int > &moncam );
void set_moncams( Character &char_self, std::map < mtype_id, int > nmoncams );
std::map < mtype_id, int > const &get_moncams( const Character &char_self );
CharacterMoncamCache get_active_moncams( const Character &char_self );
std::string is_snuggling( const Character &char_self );
ret_val < crush_tool_type > can_crush_frozen_liquid( const Character &char_self,
        item_location const &loc );
void place_corpse( Character &char_self, map *here );
void place_corpse( Character &char_self, const tripoint_abs_omt &om_target );
bool can_use_pockets( const Character &char_self );
bool can_use_hood( const Character &char_self );
bool can_use_collar( const Character &char_self );
bool wearing_something_on( const Character &char_self, const bodypart_id &bp );
bool wearing_fitting_on( const Character &char_self, const bodypart_id &bp );
double armwear_factor( const Character &char_self );
int shoe_type_count( const Character &char_self, const itype_id &it );
bool is_wearing_shoes( const Character &char_self, const side &check_side = side::BOTH );
bool is_barefoot( const Character &char_self );
bool is_worn_item_visible( const Character &char_self, std::list < item >::const_iterator );
std::list < item_location > get_visible_worn_items( const Character &char_self );
bool change_side( Character &char_self, item &it, bool interactive = true );
bool change_side( Character &char_self, item_location &loc, bool interactive = true );
void echo_pulse( Character &char_self );
item &best_item_with_quality( Character &char_self, const quality_id &qid );
const item &best_item_with_quality( const Character &char_self, const quality_id &qid );
std::vector < intrinsic_quality_source > intrinsic_quality_sources( const Character &char_self,
        const quality_id &qual, int level );
item &best_unreserved_item_with_quality( Character &char_self, const quality_id &qid );
bool wield_transferred_item( Character &char_self, item_location &source, Character &donor );
bool wear_transferred_item( Character &char_self, item_location &source, Character &donor );
struct ActiveSelectAmmoContext {
    Character *you = nullptr;
    const item_location *loc = nullptr;
    bool prompt = false;
    bool empty = true;
    bool has_result = false;
    ccb::domains::items::ItemReloadOption result;
};

item_location try_add_impl( Character &char_self, item it, const item *avoid,
                            const item *original_inventory_item, bool allow_wield, bool ignore_pkt_settings,
                            item_location *source );
bool wield_impl( Character &char_self, item &it, std::optional < int > obtain_cost, bool combat,
                 item_location *source, item_location *result, int source_charges = 0 );
bool has_alarm_clock( const Character &char_self );
bool has_watch( const Character &char_self );
int worn_position_to_index( int position );
bool has_software( const Character &char_self, const itype_id &software_id, int min_charges = 0,
                   const itype_id &device_id = itype_id::NULL_ID() );
units::volume get_total_volume( const Character &char_self );
units::mass free_weight_capacity( const Character &char_self );
ret_val<void> can_unwield( const Character &char_self, const item &it );
void invalidate_inventory_validity_cache( Character &char_self );
bool meets_requirements( const Character &char_self, const item &it );
bool meets_requirements( const Character &char_self, const item &it, const item &context );
std::string enumerate_unmet_requirements( const Character &char_self, const item &it );
std::string enumerate_unmet_requirements( const Character &char_self, const item &it,
        const item &context );
} // namespace ccb::domains::character

#endif // CATA_SRC_DOMAINS_CHARACTER_CHAR_INVENTORY_OPS_H
