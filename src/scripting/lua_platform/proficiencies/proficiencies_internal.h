#pragma once
#ifndef CATA_SRC_SCRIPTING_LUA_PLATFORM_PROFICIENCIES_PROFICIENCIES_INTERNAL_H
#define CATA_SRC_SCRIPTING_LUA_PLATFORM_PROFICIENCIES_PROFICIENCIES_INTERNAL_H

#include <cstddef>
#include <string>
#include <string_view>

#include "scripting/lua_platform/lua_platform_sol.h"

namespace cata::lua_platform
{
class script_game_id;
namespace proficiencies_detail
{
#if CATA_ENABLE_LUA_PLATFORM
    void require_proficiency_id( const script_game_id &id, std::string_view api_name );
    void require_category_id( const script_game_id &id, std::string_view api_name );
    sol::table list_categories( sol::this_state lua, const sol::optional<sol::table> &requested );
    sol::table get_category( sol::this_state lua, const script_game_id &id );
    sol::table list_definitions( sol::this_state lua, const sol::optional<sol::table> &requested );
    sol::table get_definition( sol::this_state lua, const script_game_id &id );
#endif
} // namespace proficiencies_detail
} // namespace cata::lua_platform

#endif // CATA_SRC_SCRIPTING_LUA_PLATFORM_PROFICIENCIES_PROFICIENCIES_INTERNAL_H
