#pragma once
#ifndef CATA_SRC_LEGACY_FRONTENDS_MENUS_LUA_PLATFORM_INTERACTION_UI_H
#define CATA_SRC_LEGACY_FRONTENDS_MENUS_LUA_PLATFORM_INTERACTION_UI_H

#include <memory>
#include <string>
#include <vector>

#include "scripting/lua_platform/lua_platform_sol.h"

class string_input_popup_imgui;
class uilist;

namespace cata::lua_platform
{

// Populate a fresh native menu without querying it; return entry IDs in native row order.
std::vector<std::string> prepare_game_interaction_menu(
    uilist &menu, const sol::table &entries, const sol::optional<sol::table> &options );

// Prepare an owned native popup, including deferred label/help/history text,
// without querying input. The caller owns the window; providers are invoked
// during preparation and are never stored in the popup or exposed to Lua.
std::unique_ptr<string_input_popup_imgui> prepare_game_text_input_popup(
    const sol::object &title, const sol::optional<sol::table> &options );

} // namespace cata::lua_platform

#endif // CATA_SRC_LEGACY_FRONTENDS_MENUS_LUA_PLATFORM_INTERACTION_UI_H
