#pragma once
#ifndef CATA_SRC_SCRIPTING_LUA_PLATFORM_REGISTRY_REGISTRY_INTERNAL_H
#define CATA_SRC_SCRIPTING_LUA_PLATFORM_REGISTRY_REGISTRY_INTERNAL_H

#include <cstddef>
#include <string>
#include <string_view>
#include <vector>

#include "scripting/lua_platform/lua_platform_sol.h"

namespace cata::lua_platform
{
class script_game_id;
namespace registry_detail
{
constexpr int default_page_limit = 64;
constexpr int maximum_page_limit = 256;
constexpr int maximum_offset = 1000000;
constexpr std::size_t maximum_query_bytes = 128;

const std::vector<std::string> &registry_kinds();
const std::vector<std::string> &snapshot_fields( std::string_view kind );
bool valid_kind( std::string_view kind );
std::string lowercase_ascii( std::string value );
bool contains_query( const std::string &id, const std::string &name, const std::string &query );
sol::object definition_snapshot( const sol::state_view &lua, const std::string &kind,
                                 const std::string &id );
sol::object typed_definition_snapshot( sol::state_view lua, const script_game_id &id );
} // namespace registry_detail
} // namespace cata::lua_platform

#endif // CATA_SRC_SCRIPTING_LUA_PLATFORM_REGISTRY_REGISTRY_INTERNAL_H
