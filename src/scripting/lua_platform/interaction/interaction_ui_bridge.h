#pragma once
#ifndef CATA_SRC_SCRIPTING_LUA_PLATFORM_INTERACTION_INTERACTION_UI_BRIDGE_H
#define CATA_SRC_SCRIPTING_LUA_PLATFORM_INTERACTION_INTERACTION_UI_BRIDGE_H

#include <functional>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "coordinates.h"
#include "item_location.h"
#include "lua_platform_sol.h"

class Character;

namespace cata::lua_platform
{

struct prepared_text_input_spec {
    int width = 40;
    std::string default_text;
    std::string label;
    std::string description;
    std::string identifier;
};

struct prepared_interaction_choice {
    std::string id;
    std::string label;
    std::string description;
    bool enabled = true;
    std::optional<int> hotkey;
};

struct prepared_interaction_menu_spec {
    std::string title = "Select an option.";
    bool allow_cancel = true;
    bool highlight_disabled = false;
    bool desc_enabled = false;
    std::vector<prepared_interaction_choice> choices;
};

#if CATA_ENABLE_LUA_PLATFORM
prepared_text_input_spec parse_interaction_text_input_spec(
    const sol::object &title, const sol::optional<sol::table> &requested_options );

prepared_interaction_menu_spec parse_interaction_menu_spec(
    const sol::table &entries, const sol::optional<sol::table> &requested_options );

std::optional<tripoint_bub_ms> choose_map_square_ui(
    const tripoint_bub_ms &center, const std::string &message, bool allow_vertical );

std::optional<tripoint_bub_ms> choose_visible_map_square_ui(
    const std::string &message, int range );

std::optional<std::pair<tripoint_bub_ms, tripoint_bub_ms>> choose_area_ui(
    const tripoint_bub_ms &center, const std::string &message, bool allow_vertical );

bool is_interaction_prompt_headless();

std::optional<tripoint_abs_omt> choose_overmap_point_ui(
    const std::string &message, const tripoint_abs_omt &center,
    const std::optional<int> &distance );

bool confirm_interaction_ui( const std::string &message );

std::optional<std::string> prompt_interaction_text_headless_ui(
    const std::string &title, const std::string &default_text );

std::pair<std::string, bool> run_text_input_popup_ui(
    const prepared_text_input_spec &spec );

std::optional<int> prompt_interaction_number_headless_ui(
    const std::string &description, int default_value );

std::pair<int, bool> run_number_input_popup_ui(
    const std::string &description, int default_value );

std::optional<int> prompt_interaction_choose_headless_ui(
    const std::string &title, const std::vector<prepared_interaction_choice> &choices,
    bool allow_cancel );

int run_interaction_menu_ui( const prepared_interaction_menu_spec &spec );

int choose_simple_menu_ui(
    const std::string &title, const std::vector<std::string> &labels, bool allow_cancel );

void notify_interaction_popup_ui( const char *source, const std::string &message );

item_location choose_inventory_item_ui(
    Character &who, const std::string &title,
    const std::function<bool( const item_location & )> &filter );

drop_locations choose_inventory_items_ui(
    Character &who, const std::string &title,
    const std::function<bool( const item_location & )> &filter );

drop_locations choose_map_inventory_items_ui(
    Character &who, const std::string &title,
    const std::vector<tripoint_bub_ms> &positions, bool accessible, bool multiple,
    const std::function<bool( const item_location & )> &filter );
#endif

} // namespace cata::lua_platform

#endif // CATA_SRC_SCRIPTING_LUA_PLATFORM_INTERACTION_INTERACTION_UI_BRIDGE_H
