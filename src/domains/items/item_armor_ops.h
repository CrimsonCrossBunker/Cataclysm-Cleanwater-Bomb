#pragma once
#ifndef CATA_SRC_DOMAINS_ITEMS_ITEM_ARMOR_OPS_H
#define CATA_SRC_DOMAINS_ITEMS_ITEM_ARMOR_OPS_H

// Domain service declarations for item armor, coverage, protection, and sizing operations.

#include <functional>
#include <list>
#include <string>
#include <utility>
#include <vector>

#include "domains/character/body_part_set.h"
#include "domains/crafting/clothing_mod.h"
#include "core/item_fwd.h"
#include "domains/combat/damage.h"
#include "domains/items/item_types.h"
#include "domains/items/item_reload.h"
#include "domains/character/subbodypart.h"
#include "domains/systems/type_id.h"
#include "domains/systems/units.h"

class Character;
class item;
struct armor_portion_data;
struct islot_armor;
struct part_material;

namespace ccb::sim
{
class WorldRuntime;
} // namespace ccb::sim

namespace ccb::domains::items
{
std::vector<const part_material *> armor_made_of( const item &item_self, const bodypart_id &bp );
std::vector<const part_material *> armor_made_of( const item &item_self, const sub_bodypart_id &bp );
float get_clothing_mod_val_for_damage_type( const item &item_self, const damage_type_id &dmg_type );
bool damage_type_can_damage_items( const item &item_self, const damage_type_id &dmg_type );
template<typename bodypart_target = bodypart_id> float resist( const item &item_self,
        const damage_type_id &dmg_type, bool to_self = false, const bodypart_target &bp = bodypart_target(),
        int resist_value = 0, const ccb::sim::WorldRuntime *world = nullptr );
extern template float resist<bodypart_id>( const item &item_self, const damage_type_id &dmg_type,
        bool to_self, const bodypart_id &bp, int resist_value, const ccb::sim::WorldRuntime *world );
extern template float resist<sub_bodypart_id>( const item &item_self,
        const damage_type_id &dmg_type, bool to_self, const sub_bodypart_id &bp, int resist_value,
        const ccb::sim::WorldRuntime *world );
float _resist( const item &item_self, const damage_type_id &dmg_type, bool to_self = false,
               int resist_value = 0, bool bp_null = true, const std::vector<const part_material *> &armor_mats = {},
               float avg_thickness = 1.0f, const ccb::sim::WorldRuntime *world = nullptr );
float _environmental_resist( const item &item_self, const damage_type_id &dmg_type,
                             bool to_self = false, int base_env_resist = 0, bool bp_null = true,
                             const std::vector<const part_material *> &armor_mats = {} );
int breathability( const item &item_self, const bodypart_id &bp );
int breathability( const item &item_self );
void mitigate_damage( const item &item_self, damage_unit &du, const bodypart_id &bp = bodypart_id(),
                      int roll = 0 );
void mitigate_damage( const item &item_self, damage_unit &du, const sub_bodypart_id &bp,
                      int roll = 0 );
int chip_resistance( const item &item_self, bool worst = false,
                     const bodypart_id &bp = bodypart_id() );
float damage_adjusted_armor_resist( const item &item_self, float value,
                                    const damage_type_id &dmg_type );
ItemArmorStatus damage_armor_durability( item &item_self, damage_unit &du,
        damage_unit &premitigated, const bodypart_id &bp, double enchant_multiplier = 1,
        const Character *holder = nullptr );
ItemArmorStatus damage_armor_transforms( const item &item_self, damage_unit &du,
        double enchant_multiplier = 1,
        const ccb::sim::WorldRuntime *world = nullptr );
bool is_pet_armor( const item &item_self, bool on_pet = false );
int wind_resist( const item &item_self );
bool is_comfortable( const item &item_self );
template <typename T> bool is_bp_rigid( const item &item_self, const T &bp );
template <typename T> bool is_bp_rigid_selective( const item &item_self, const T &bp );
template <typename T> bool is_bp_comfortable( const item &item_self, const T &bp );
void on_wear( item &item_self, Character &p );
void on_takeoff( item &item_self, Character &p );
bool covers( const item &item_self, const bodypart_id &bp, bool check_ablative_armor = true );
bool covers( const item &item_self, const sub_bodypart_id &bp, bool check_ablative_armor = true );
body_part_set get_covered_body_parts( const item &item_self );
body_part_set get_covered_body_parts( const item &item_self, side s );
std::vector<sub_bodypart_id> get_covered_sub_body_parts( const item &item_self );
std::vector<sub_bodypart_id> get_covered_sub_body_parts( const item &item_self, side s );
bool has_sublocations( const item &item_self );
side get_side( const item &item_self );
bool set_side( item &item_self, side s );
bool swap_side( item &item_self );
bool is_ablative( const item &item_self );
bool has_additional_encumbrance( const item &item_self );
bool has_ripoff_pockets( const item &item_self );
bool has_noisy_pockets( const item &item_self );
int get_warmth( const item &item_self );
int get_warmth( const item &item_self, const bodypart_id &bp );
void get_warmth_by_bodypart( const item &item_self, std::vector<std::pair<bodypart_id, int>> &result );
float get_thickness( const item &item_self );
float get_thickness( const item &item_self, const bodypart_id &bp );
float get_thickness( const item &item_self, const sub_bodypart_id &bp );
std::vector<layer_level> get_layer( const item &item_self );
std::vector<layer_level> get_layer( const item &item_self, bodypart_id bp );
std::vector<layer_level> get_layer( const item &item_self, sub_bodypart_id sbp );
bool has_layer( const item &item_self, const std::vector<layer_level> &ll, const bodypart_id &bp );
bool has_layer( const item &item_self, const std::vector<layer_level> &ll, const sub_bodypart_id &sbp );
bool has_layer( const item &item_self, const std::vector<layer_level> &ll );
layer_level get_highest_layer( const item &item_self, const sub_bodypart_id &sbp );
ItemCoverType get_cover_type( const damage_type_id &type );
int get_avg_coverage( const item &item_self, const ItemCoverType &type = ItemCoverType::COVER_DEFAULT );
int get_avg_coverage( const item &item_self, const ccb::sim::WorldRuntime *world,
                      const ItemCoverType &type = ItemCoverType::COVER_DEFAULT );
int get_avg_coverage( const item &item_self, const Character &viewer, const ItemCoverType &type = ItemCoverType::COVER_DEFAULT );
int get_avg_coverage( const item &item_self, const body_part_set &relevant_parts, const ItemCoverType &type = ItemCoverType::COVER_DEFAULT );
int get_coverage( const item &item_self, const bodypart_id &bodypart, const ItemCoverType &type = ItemCoverType::COVER_DEFAULT );
int get_coverage( const item &item_self, const sub_bodypart_id &bodypart, const ItemCoverType &type = ItemCoverType::COVER_DEFAULT );
const armor_portion_data *portion_for_bodypart( const item &item_self, const bodypart_id &bodypart );
const armor_portion_data *portion_for_bodypart( const item &item_self, const sub_bodypart_id &bodypart );
int get_avg_encumber( const item &item_self, const Character &, ItemEncumberFlags = ItemEncumberFlags::none );
int get_encumber( const item &item_self, const Character &, const bodypart_id &bodypart, ItemEncumberFlags = ItemEncumberFlags::none );
int get_env_resist( const item &item_self, int override_base_resist = 0 );
int get_base_env_resist_w_filter( const item &item_self );
const islot_armor *find_armor_data( const item &item_self );
bool is_worn_only_with( const item &item_self, const item &it );
bool is_worn_by_player( const item &item_self );
units::volume get_pet_armor_max_vol( const item &item_self );
units::volume get_pet_armor_min_vol( const item &item_self );
std::string get_pet_armor_bodytype( const item &item_self );
std::list < item * > all_ablative_armor( item &item_self );
std::list < const item * > all_ablative_armor( const item &item_self );
void iterate_covered_body_parts_internal( const item &item_self, side s, const std::function < void( const bodypart_str_id & ) > &cb, bool check_ablative_armor = true );
void iterate_covered_sub_body_parts_internal( const item &item_self, side s, const std::function < void( const sub_bodypart_str_id & ) > &cb, bool check_ablative_armor = true );
ItemSizing get_sizing( const item &item_self, const Character & );
bool has_clothing_mod( const item &item_self );
float get_clothing_mod_val( const item &item_self, clothing_mod_type type );
void update_clothing_mod_val( item &item_self, const Character *viewer = nullptr );
} // namespace ccb::domains::items

#endif // CATA_SRC_DOMAINS_ITEMS_ITEM_ARMOR_OPS_H
