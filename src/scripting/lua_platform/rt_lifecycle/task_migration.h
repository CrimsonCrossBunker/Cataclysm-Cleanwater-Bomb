#pragma once
#ifndef CATA_SRC_SCRIPTING_LUA_PLATFORM_RT_LIFECYCLE_TASK_MIGRATION_H
#define CATA_SRC_SCRIPTING_LUA_PLATFORM_RT_LIFECYCLE_TASK_MIGRATION_H

#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM

#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "scripting/lua_platform/lua_platform_sol.h"

class Character;
class character_action_guard;

namespace cata::lua_platform
{

class game_handle;
struct persistent_task;
class runtime;

namespace rt_lifecycle_detail
{

void register_hook_task_handler( runtime &owner );
void migrate_registered_task_handlers(
    const std::vector<std::shared_ptr<runtime>> &runtimes );
bool dispatch_persistent_hook_task(
    runtime &owner, const persistent_task &task,
    const std::optional<game_handle> &actor_handle,
    const sol::table &participant_handles );
std::optional<std::int64_t> read_character_recurring_due(
    const Character &character, const std::string &due_variable );
struct recurring_step_result {
    bool cacheable = true;
    std::int64_t next_due = 0;
};

recurring_step_result process_hook_character_recurring(
    runtime &owner, const std::size_t reg_index,
    Character &character, const character_action_guard &lifetime,
    std::int64_t now );
void reactivate_character_recurring_hooks(
    runtime &owner, Character &character,
    const character_action_guard &lifetime );

} // namespace rt_lifecycle_detail
} // namespace cata::lua_platform

#endif // CATA_ENABLE_LUA_PLATFORM
#endif // CATA_SRC_SCRIPTING_LUA_PLATFORM_RT_LIFECYCLE_TASK_MIGRATION_H
