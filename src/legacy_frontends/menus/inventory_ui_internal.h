#pragma once
#ifndef CATA_SRC_INVENTORY_UI_INTERNAL_H
#define CATA_SRC_INVENTORY_UI_INTERNAL_H

#include <chrono>
#include <cstddef>
#include <functional>
#include <string>
#include <vector>

#include "domains/items/item_category.h"
#include "domains/items/item_location.h"
#include "domains/systems/color.h"
#include "domains/systems/string_formatter.h"
#include "domains/systems/translation.h"
#include "domains/systems/translations.h"
#include "domains/systems/type_id.h"
#include "domains/systems/units.h"
#include "domains/systems/units_utility.h"
#include "legacy_frontends/menus/inventory_ui.h"

class Character;
class item;

struct navigation_mode_data {
    navigation_mode next_mode;
    translation name;
    nc_color color;
};

struct inventory_input {
    std::string action;
    int ch = 0;
    inventory_entry *entry;
};

namespace ccb::legacy_frontends::menus::inv_ui_detail
{
using startup_timer = std::chrono::time_point<std::chrono::steady_clock, std::chrono::milliseconds>;

struct item_name_t {
    std::string sort_key;
    std::string full_name;
    unsigned int contents_count{};
};

struct container_data {
    units::volume actual_capacity;
    units::volume total_capacity;
    units::mass actual_capacity_weight;
    units::mass total_capacity_weight;
    units::length max_containable_length;

    std::string to_formatted_string() const {
        return string_format( _( "(remains %s, %s) max length %s" ),
                              unit_to_string( total_capacity - actual_capacity, true, true ),
                              unit_to_string( total_capacity_weight - actual_capacity_weight, true, true ),
                              unit_to_string( max_containable_length, true ) );
    }
};

constexpr size_t max_win_snap_distance = 4;
constexpr int min_cell_gap = 2;
constexpr int normal_cell_gap = 4;
constexpr int min_denial_gap = 2;
constexpr int min_column_gap = 2;
constexpr int normal_column_gap = 8;
constexpr double min_ratio_to_center = 0.85;

startup_timer &tp_start();
void debug_print_timer( startup_timer const &tp, std::string const &msg = "inv_ui setup took" );
void inc_item_name_cache_users();
void dec_item_name_cache_users();
item_name_t &get_cached_name( item const *it );
item_location get_topmost_parent( item_location const &topmost, item_location const &loc,
                                  bool loc_shown );
using parent_path_t = std::vector<item_location>;
parent_path_t path_to_top( inventory_entry const &e, inventory_selector_preset const &pr );
using pred_t = std::function<bool( inventory_entry const & )>;
void move_if( std::vector<inventory_entry> &src, std::vector<inventory_entry> &dst,
              pred_t const &pred );
bool always_yes( const inventory_entry & );
bool return_item( const inventory_entry &entry );
bool is_container( const item_location &loc );
bool is_worn_id( item_category_id const &id );
item_category const *wielded_worn_category( item_location const &loc, Character const &u );

const flag_id &flag_no_unload();
const flag_id &flag_shredded();
const item_category_id &cat_bionic_fuel_source();
const item_category_id &cat_integrated();
const item_category_id &cat_items_worn();
const item_category_id &cat_weapon_held();
const inventory_selector_preset &get_selection_preset();
item_location get_item_to_highlight_after_use( inventory_column &column,
        item_location const &loc );
} // namespace ccb::legacy_frontends::menus::inv_ui_detail

#endif // CATA_SRC_INVENTORY_UI_INTERNAL_H
