#pragma once
#ifndef CATA_SRC_LUA_PLATFORM_ADDICTION_QUERIES_H
#define CATA_SRC_LUA_PLATFORM_ADDICTION_QUERIES_H

#if CATA_ENABLE_LUA_PLATFORM

#include <string_view>

#include "scripting/lua_platform/lua_platform_sol.h"

namespace cata::lua_platform
{
class script_game_id;
} // namespace cata::lua_platform

namespace cata::lua_platform::addictions_detail
{

void require_addiction_id(
    const script_game_id &id, std::string_view api_name );
sol::table list_definitions(
    sol::this_state lua,
    const sol::optional<sol::table> &requested );
sol::table get_definition(
    sol::this_state lua,
    const script_game_id &id );

} // namespace cata::lua_platform::addictions_detail

#endif // CATA_ENABLE_LUA_PLATFORM

#endif // CATA_SRC_LUA_PLATFORM_ADDICTION_QUERIES_H
