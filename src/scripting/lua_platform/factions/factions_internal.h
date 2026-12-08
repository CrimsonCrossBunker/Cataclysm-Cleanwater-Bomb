#pragma once
#ifndef CATA_SRC_SCRIPTING_LUA_PLATFORM_FACTIONS_FACTIONS_INTERNAL_H
#define CATA_SRC_SCRIPTING_LUA_PLATFORM_FACTIONS_FACTIONS_INTERNAL_H

#include <bitset> // IWYU pragma: export
#include <cstddef> // IWYU pragma: export
#include <string> // IWYU pragma: export

#include "domains/npc/faction.h" // IWYU pragma: export
#include "scripting/lua_platform/lua_platform_sol.h" // IWYU pragma: export

class faction;

namespace ccb::sim
{
class WorldRuntime;
} // namespace ccb::sim

namespace cata::lua_platform
{
class script_game_id;
namespace factions_detail
{
#if CATA_ENABLE_LUA_PLATFORM
constexpr int default_faction_limit = 64;
constexpr int maximum_faction_limit = 256;
constexpr int maximum_faction_offset = 1000000;
constexpr std::size_t maximum_query_bytes = 128;
constexpr int default_detail_limit = 64;
constexpr int maximum_detail_limit = 256;
constexpr int maximum_detail_offset = 1000000;
constexpr std::size_t maximum_faction_name_bytes =
    MAX_FAC_NAME_SIZE;
constexpr int maximum_reputation_delta = 1000000;
constexpr int maximum_resource_delta = 1000000000;
constexpr int maximum_food_delta_kcal = 1000000000;

struct detail_options {
    int offset = 0;
    int limit = default_detail_limit;
};


using relationship_bits =
    std::bitset<static_cast<std::size_t>( npc_factions::relationship::rel_types )>;
enum class reputation_operation { modify, set };

sol::table snapshot_reputation(
    sol::state_view lua, const faction &entry );
sol::table snapshot_resources(
    sol::state_view lua, const faction &entry );
sol::table snapshot_relationship( sol::state_view lua, const std::string &target,
                                  const relationship_bits &bits );
void require_faction_id( const script_game_id &id );
detail_options read_detail_options(
    const sol::optional<sol::table> &requested,
    const std::string &api_name );
faction *resolve_faction(
    const ccb::sim::WorldRuntime *world,
    const script_game_id &id );
sol::table snapshot_policy(
    sol::state_view lua, const faction &entry );
sol::table snapshot_faction(
    sol::state_view lua, const faction &entry );
sol::table list_factions(
    sol::this_state lua,
    const ccb::sim::WorldRuntime *world,
    const sol::optional<sol::table> &requested );
sol::table get_faction(
    sol::this_state lua,
    const ccb::sim::WorldRuntime *world,
    const script_game_id &id );
sol::table faction_members(
    sol::this_state lua,
    const ccb::sim::WorldRuntime *world,
    const script_game_id &id,
    const sol::optional<sol::table> &requested );
sol::table faction_relationships(
    sol::this_state lua,
    const ccb::sim::WorldRuntime *world,
    const script_game_id &id,
    const sol::optional<sol::table> &requested );
sol::table faction_relationship(
    sol::this_state lua,
    const ccb::sim::WorldRuntime *world,
    const script_game_id &id,
    const script_game_id &target );
sol::table faction_food(
    sol::this_state lua,
    const ccb::sim::WorldRuntime *world,
    const script_game_id &id,
    const sol::optional<sol::table> &requested );
sol::table rename_faction(
    sol::this_state lua,
    const ccb::sim::WorldRuntime *world,
    const script_game_id &id,
    const std::string &requested_name );
sol::table set_faction_known(
    sol::this_state lua,
    const ccb::sim::WorldRuntime *world,
    const script_game_id &id,
    const bool known );
int adjusted_integer(
    const int current, const int delta,
    const int minimum =
        std::numeric_limits<int>::min() );
sol::table update_faction_reputation(
    sol::this_state lua,
    const ccb::sim::WorldRuntime *world,
    const script_game_id &id,
    const sol::table &requested, const reputation_operation operation );
sol::table modify_faction_resources(
    sol::this_state lua,
    const ccb::sim::WorldRuntime *world,
    const script_game_id &id,
    const sol::table &requested );
sol::table modify_faction_food(
    sol::this_state lua,
    const ccb::sim::WorldRuntime *world,
    const script_game_id &id,
    const int requested_kcal );
#endif
} // namespace factions_detail
} // namespace cata::lua_platform

#endif // CATA_SRC_SCRIPTING_LUA_PLATFORM_FACTIONS_FACTIONS_INTERNAL_H
