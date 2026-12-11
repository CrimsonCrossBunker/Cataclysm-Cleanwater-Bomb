#pragma once
#ifndef CATA_SRC_SCRIPTING_LUA_PLATFORM_STATISTICS_STATISTICS_INTERNAL_H
#define CATA_SRC_SCRIPTING_LUA_PLATFORM_STATISTICS_STATISTICS_INTERNAL_H

#include <cstddef> // IWYU pragma: export
#include <map> // IWYU pragma: export
#include <set> // IWYU pragma: export
#include <string> // IWYU pragma: export
#include <unordered_map> // IWYU pragma: export
#include <vector> // IWYU pragma: export

#include "domains/systems/cata_variant.h" // IWYU pragma: export
#include "domains/systems/event_statistics.h" // IWYU pragma: export
#include "scripting/lua_platform/lua_platform_sol.h" // IWYU pragma: export
#include "domains/systems/type_id.h" // IWYU pragma: export

namespace cata::lua_platform
{
class script_game_id;
namespace statistics_detail
{
#if CATA_ENABLE_LUA_PLATFORM
constexpr int default_catalog_limit = 64;
constexpr int maximum_catalog_limit = 256;
constexpr int maximum_catalog_offset = 1000000;
constexpr std::size_t maximum_query_bytes = 128;
constexpr std::size_t maximum_nested_values = 128;

struct page_options {
    int offset = 0;
    int limit = default_catalog_limit;
    std::string query;
};

std::string lowercase_ascii( std::string value );
std::string monotonicity_name(
    const monotonically value );
int require_integer(
    const sol::object &value,
    const std::string &api_name,
    const std::string &key );
std::string require_string(
    const sol::object &value,
    const std::string &api_name,
    const std::string &key );
page_options read_page_options(
    const sol::optional<sol::table> &requested,
    const std::string &api_name );
sol::table snapshot_variant(
    sol::state_view lua,
    const cata_variant &value );
sol::table snapshot_sources(
    sol::state_view lua,
    const std::vector<std::pair<
    string_id<event_statistic>,
    mod_id>> &sources );
sol::table snapshot_sources(
    sol::state_view lua,
    const std::vector<std::pair<
    string_id<event_transformation>,
    mod_id>> &sources );
sol::table snapshot_sources(
    sol::state_view lua,
    const std::vector<std::pair<
    string_id<score>,
    mod_id>> &sources );
sol::table list_statistic_definitions(
    sol::this_state lua,
    const sol::optional<sol::table> &requested );
sol::table get_statistic_definition(
    sol::this_state lua,
    const script_game_id &id );
sol::table list_statistic_values(
    sol::this_state lua,
    const ccb::sim::WorldRuntime *world,
    const sol::optional<sol::table> &requested );
sol::table get_statistic_value(
    sol::this_state lua,
    const ccb::sim::WorldRuntime *world,
    const script_game_id &id );
#endif
} // namespace statistics_detail
} // namespace cata::lua_platform

#endif // CATA_SRC_SCRIPTING_LUA_PLATFORM_STATISTICS_STATISTICS_INTERNAL_H
