#pragma once
#ifndef CATA_SRC_SCRIPTING_LUA_PLATFORM_INTERACTION_INTERACTION_SPECS_H
#define CATA_SRC_SCRIPTING_LUA_PLATFORM_INTERACTION_INTERACTION_SPECS_H

#include <optional>
#include <string>
#include <vector>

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

} // namespace cata::lua_platform

#endif // CATA_SRC_SCRIPTING_LUA_PLATFORM_INTERACTION_INTERACTION_SPECS_H
