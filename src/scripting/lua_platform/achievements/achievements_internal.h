#pragma once
#ifndef CATA_SRC_SCRIPTING_LUA_PLATFORM_ACHIEVEMENTS_ACHIEVEMENTS_INTERNAL_H
#define CATA_SRC_SCRIPTING_LUA_PLATFORM_ACHIEVEMENTS_ACHIEVEMENTS_INTERNAL_H

#include <cstddef> // IWYU pragma: export
#include <optional> // IWYU pragma: export
#include <string> // IWYU pragma: export
#include <unordered_set> // IWYU pragma: export
#include <vector> // IWYU pragma: export

#include "scripting/lua_platform/lua_platform_sol.h" // IWYU pragma: export
#include "domains/systems/calendar.h" // IWYU pragma: export
#include "domains/systems/type_id.h" // IWYU pragma: export

class achievement;
namespace ccb::sim
{
class WorldRuntime;
} // namespace ccb::sim

namespace cata::lua_platform
{
class script_game_id;
namespace achievements_detail
{
#if CATA_ENABLE_LUA_PLATFORM
constexpr int default_achievement_limit = 64;
constexpr int maximum_achievement_limit = 256;
constexpr int maximum_achievement_offset = 1000000;
constexpr std::size_t maximum_query_bytes = 128;
constexpr std::size_t maximum_nested_values = 128;

struct achievement_list_options {
    int offset = 0;
    int limit = default_achievement_limit;
    std::string query;
    std::optional<std::string> completion;
    std::optional<bool> conduct;
    std::optional<bool> manually_given;
    std::optional<bool> valid;
};

const achievement &resolve_achievement( const script_game_id &id, const std::string &api_name );
sol::table snapshot_achievement_definition( sol::state_view lua, const achievement &entry,
        const time_point &now );
achievement_list_options read_list_options( const sol::optional<sol::table> &requested,
        const std::string &api_name );
std::vector<const achievement *> matching_achievements(
    const ccb::sim::WorldRuntime *world, const achievement_list_options &options,
    bool include_live_filters, const std::unordered_set<achievement_id> &valid_ids );
sol::table list_achievement_definitions( sol::this_state lua,
        const sol::optional<sol::table> &requested, const time_point &now );
sol::table get_achievement_definition( sol::this_state lua, const script_game_id &id,
                                       const time_point &now );
#endif
} // namespace achievements_detail
} // namespace cata::lua_platform

#endif // CATA_SRC_SCRIPTING_LUA_PLATFORM_ACHIEVEMENTS_ACHIEVEMENTS_INTERNAL_H
