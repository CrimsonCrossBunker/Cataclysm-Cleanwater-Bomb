#pragma once
#ifndef CATA_SRC_SCRIPTING_LUA_PLATFORM_MARTIAL_ARTS_MARTIAL_ARTS_INTERNAL_H
#define CATA_SRC_SCRIPTING_LUA_PLATFORM_MARTIAL_ARTS_MARTIAL_ARTS_INTERNAL_H

#include <cstddef> // IWYU pragma: export
#include <string> // IWYU pragma: export
#include <string_view> // IWYU pragma: export

#include "scripting/lua_platform/lua_platform_sol.h" // IWYU pragma: export

class ma_technique;

namespace cata::lua_platform
{
class script_game_id;
namespace martial_arts_detail
{
#if CATA_ENABLE_LUA_PLATFORM
    void require_style_id( const script_game_id &id, std::string_view api_name );
    sol::table snapshot_technique_definition( sol::state_view lua, const ma_technique &tech );
    sol::table list_definitions( sol::this_state lua, const sol::optional<sol::table> &requested );
    sol::table get_definition( sol::this_state lua, const script_game_id &id );
    sol::table list_technique_definitions( sol::this_state lua,
    const sol::optional<sol::table> &requested );
    sol::table get_technique_definition( sol::this_state lua, const script_game_id &id );
#endif
} // namespace martial_arts_detail
} // namespace cata::lua_platform

#endif // CATA_SRC_SCRIPTING_LUA_PLATFORM_MARTIAL_ARTS_MARTIAL_ARTS_INTERNAL_H
