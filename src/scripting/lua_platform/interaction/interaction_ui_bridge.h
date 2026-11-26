#pragma once
#ifndef CATA_SRC_SCRIPTING_LUA_PLATFORM_INTERACTION_INTERACTION_UI_BRIDGE_H
#define CATA_SRC_SCRIPTING_LUA_PLATFORM_INTERACTION_INTERACTION_UI_BRIDGE_H

#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "coordinates.h"
#include "lua_platform_sol.h"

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

bool confirm_interaction_ui( const std::string &message );

std::pair<std::string, bool> run_text_input_popup_ui(
    const prepared_text_input_spec &spec );

std::pair<int, bool> run_number_input_popup_ui(
    const std::string &description, int default_value );

int run_interaction_menu_ui( const prepared_interaction_menu_spec &spec );
#endif

} // namespace cata::lua_platform

#endif // CATA_SRC_SCRIPTING_LUA_PLATFORM_INTERACTION_INTERACTION_UI_BRIDGE_H
