#pragma once
#ifndef CATA_SRC_DOMAINS_ITEMS_ITEM_DISPLAY_OPS_H
#define CATA_SRC_DOMAINS_ITEMS_ITEM_DISPLAY_OPS_H

// Domain service declarations for item UI info formatting and menu query operations.

#include <string>
#include <vector>

#include "color.h"
#include "core/item_fwd.h"
#include "domains/items/item_types.h"
#include "type_id.h"

class Character;
class item;
class iteminfo_query;

namespace ccb::domains::items
{
nc_color color_in_inventory( const item &item_self, const Character *ch = nullptr );
std::vector<iteminfo> get_info( const item &item_self, bool showtext );
std::vector<iteminfo> get_info( const item &item_self, bool showtext, int batch );
std::vector<iteminfo> get_info( const item &item_self, const iteminfo_query *parts, int batch );
std::string info( const item &item_self, bool showtext = false );
std::string info( const item &item_self, bool showtext, std::vector<iteminfo> &iteminfo );
std::string info( const item &item_self, bool showtext, std::vector<iteminfo> &iteminfo, int batch );
std::string info( const item &item_self, std::vector<iteminfo> &info, const iteminfo_query *parts = nullptr, int batch = 1 );
void basic_info( const item &item_self, std::vector<iteminfo> &info, const iteminfo_query *parts, int batch, bool debug );
void debug_info( const item &item_self, std::vector<iteminfo> &info, const iteminfo_query *parts, int batch, bool debug );
void med_info( const item &item_self, const item *med_item, std::vector<iteminfo> &info, const iteminfo_query *parts, int batch, bool debug );
void food_info( const item &item_self, const item *food_item, std::vector<iteminfo> &info, const iteminfo_query *parts, int batch, bool debug );
void rot_info( const item &item_self, const item *food_item, std::vector<iteminfo> &info, const iteminfo_query *parts, int batch, bool debug );
void magazine_info( const item &item_self, std::vector<iteminfo> &info, const iteminfo_query *parts, int batch, bool debug );
void ammo_info( const item &item_self, std::vector<iteminfo> &info, const iteminfo_query *parts, int batch, bool debug );
void gun_info( const item &item_self, const item *mod, std::vector<iteminfo> &info, const iteminfo_query *parts, int batch, bool debug );
void gunmod_info( const item &item_self, std::vector<iteminfo> &info, const iteminfo_query *parts, int batch, bool debug );
void armor_protection_info( const item &item_self, std::vector<iteminfo> &info, const iteminfo_query *parts, int batch, bool debug, const sub_bodypart_id &sbp = sub_bodypart_id() );
void armor_material_info( const item &item_self, std::vector<iteminfo> &info, const iteminfo_query *parts, int batch, bool debug, const sub_bodypart_id &sbp = sub_bodypart_id() );
void armor_attribute_info( const item &item_self, std::vector<iteminfo> &info, const iteminfo_query *parts, int batch, bool debug, const sub_bodypart_id &sbp = sub_bodypart_id() );
void pet_armor_protection_info( const item &item_self, std::vector<iteminfo> &info, const iteminfo_query *parts );
void armor_info( const item &item_self, std::vector<iteminfo> &info, const iteminfo_query *parts, int batch, bool debug );
void animal_armor_info( const item &item_self, std::vector<iteminfo> &info, const iteminfo_query *parts, int batch, bool debug );
void armor_fit_info( const item &item_self, std::vector<iteminfo> &info, const iteminfo_query *parts, int batch, bool debug );
void book_info( const item &item_self, std::vector<iteminfo> &info, const iteminfo_query *parts, int batch, bool debug );
void battery_info( const item &item_self, std::vector<iteminfo> &info, const iteminfo_query *parts, int batch, bool debug );
void tool_info( const item &item_self, std::vector<iteminfo> &info, const iteminfo_query *parts, int batch, bool debug );
void actions_info( const item &item_self, std::vector<iteminfo> &info, const iteminfo_query *parts, int batch, bool debug );
void component_info( const item &item_self, std::vector<iteminfo> &info, const iteminfo_query *parts, int batch, bool debug );
void enchantment_info( const item &item_self, std::vector<iteminfo> &info, const iteminfo_query *parts, int batch, bool debug );
void repair_info( const item &item_self, std::vector<iteminfo> &info, const iteminfo_query *parts, int batch, bool debug );
void disassembly_info( const item &item_self, std::vector<iteminfo> &info, const iteminfo_query *parts, int batch, bool debug );
void qualities_info( const item &item_self, std::vector<iteminfo> &info, const iteminfo_query *parts, int batch, bool debug );
void bionic_info( const item &item_self, std::vector<iteminfo> &info, const iteminfo_query *parts, int batch, bool debug );
void melee_combat_info( const item &item_self, std::vector<iteminfo> &info, const iteminfo_query *parts, int batch, bool debug );
void throwing_info( const item &item_self, std::vector<iteminfo> &info, const iteminfo_query *parts, int batch, bool debug );
void contents_info( const item &item_self, std::vector<iteminfo> &info, const iteminfo_query *parts, int batch, bool debug );
void properties_info( const item &item_self, std::vector<iteminfo> &info, const iteminfo_query *parts, int batch, bool debug );
void ascii_art_info( const item &item_self, std::vector<iteminfo> &info, const iteminfo_query *parts, int batch, bool debug );
void final_info( const item &item_self, std::vector<iteminfo> &info, const iteminfo_query *parts, int batch, bool debug );
bool armor_full_protection_info( const item &item_self, std::vector < iteminfo > &info, const iteminfo_query *parts );
} // namespace ccb::domains::items

#endif // CATA_SRC_DOMAINS_ITEMS_ITEM_DISPLAY_OPS_H
