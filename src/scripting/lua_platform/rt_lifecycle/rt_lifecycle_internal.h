#pragma once
#ifndef CATA_SRC_SCRIPTING_LUA_PLATFORM_RT_LIFECYCLE_RT_LIFECYCLE_INTERNAL_H
#define CATA_SRC_SCRIPTING_LUA_PLATFORM_RT_LIFECYCLE_RT_LIFECYCLE_INTERNAL_H

#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM

#include "scripting/lua_platform/lua_platform_runtime_internal.h" // IWYU pragma: export
#include "scripting/lua_platform/lua_platform_sol.h" // IWYU pragma: export

class Character;
class cata_path;
class JsonObject;
class JsonOut;

namespace ccb::sim
{
class WorldRuntime;
} // namespace ccb::sim

namespace cata::lua_platform::rt_lifecycle_detail
{
using persistent_state = script_persistent_state;

using persistent_value = script_persistent_value;

struct persistent_scope_record {
    persistent_state values;
    std::vector<persistent_task> tasks;
    std::uint64_t last_task_id = 0;
};

constexpr std::uintmax_t maximum_platform_state_file_bytes =
    16U * 1024U * 1024U;

extern std::map<std::string, persistent_scope_record> orphan_character_records;
extern std::map<std::string, persistent_scope_record> orphan_world_records;

std::map<std::string, persistent_scope_record> &orphan_records(
    const std::string &scope );
std::string_view persistent_task_participant_kind_name(
    const persistent_task_participant_kind kind );
std::optional<persistent_task_participant_kind> persistent_task_participant_kind_from_string(
    const std::string_view value );
bool valid_persistent_task_participant_role( const std::string_view role );
std::int64_t nonnegative_turn_difference( const std::int64_t later,
        const std::int64_t earlier );
persistent_value persistent_from_lua( const sol::object &value,
                                      const std::string &api_name,
                                      bool allow_nested_maps = false );
sol::object get_persistent_value( const persistent_state &store,
                                  sol::this_state lua,
                                  const std::string &key,
                                  const sol::optional<sol::object> &fallback );
sol::table persistent_table( sol::state &lua, const persistent_state &values );
persistent_state persistent_table_from_lua( const sol::table &table,
        const std::string &api_name, bool allow_nested_maps = false );
persistent_state persistent_table_from_lua( const sol::optional<sol::table> &table,
        const std::string &api_name, bool allow_nested_maps = false );
void write_typed_values( JsonOut &json, const persistent_state &values );
persistent_state read_typed_values( const JsonObject &values );
cata_path character_state_path( const ccb::sim::WorldRuntime *world );
std::optional<cata_path> world_state_path( const ccb::sim::WorldRuntime *world );
void clear_scope( const std::string &scope );
void load_scope( const cata_path &path, const std::string &scope,
                 const ccb::sim::WorldRuntime *world, std::string &error );
void write_scope_record( JsonOut &json, const persistent_state &state,
                         const std::vector<persistent_task> &tasks,
                         const std::uint64_t last_task_id,
                         const std::string &scope, const std::string &mod_id );
void write_scope( const cata_path &path, const std::string &scope,
                  const ccb::sim::WorldRuntime *world );
Character &state_character( runtime &owner );
bool task_belongs_to_callback( runtime &owner, const persistent_task &task );
persistent_state &state_values( runtime &owner, persistent_state runtime::*member );
std::int64_t schedule_persistent_task_for_runtime(
    const std::weak_ptr<runtime> &weak,
    std::int64_t delay_turns,
    std::int64_t interval_turns,
    const std::string &handler_id,
    const sol::optional<sol::table> &payload,
    const sol::optional<std::int64_t> &payload_version,
    const sol::optional<std::string> &scope,
    const sol::optional<game_handle> &actor,
    const sol::optional<sol::table> &participants,
    const std::string &api_name );
} // namespace cata::lua_platform::rt_lifecycle_detail

#endif // CATA_ENABLE_LUA_PLATFORM

#endif // CATA_SRC_SCRIPTING_LUA_PLATFORM_RT_LIFECYCLE_RT_LIFECYCLE_INTERNAL_H
