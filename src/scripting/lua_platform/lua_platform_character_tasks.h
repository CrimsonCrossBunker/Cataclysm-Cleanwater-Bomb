#pragma once
#ifndef CATA_SRC_LUA_PLATFORM_CHARACTER_TASKS_H
#define CATA_SRC_LUA_PLATFORM_CHARACTER_TASKS_H

#include <string>
#include <string_view>

#include "domains/systems/global_vars.h"

class Character;
class time_point;
namespace ccb::sim
{
class WorldRuntime;
} // namespace ccb::sim

namespace cata::lua_platform
{
inline constexpr std::string_view character_task_data_prefix = "data:";
void queue_character_task( Character &actor, time_point due, std::string_view mod,
                           std::string_view handler, const global_variables::impl_t &data = {} );
void queue_avatar_turn_task( ccb::sim::WorldRuntime *world, time_point due,
                             std::string_view mod, std::string_view handler );
void ensure_avatar_turn_task( ccb::sim::WorldRuntime *world, time_point due,
                              std::string_view mod, std::string_view handler );
bool has_avatar_turn_task( ccb::sim::WorldRuntime *world,
                           std::string_view mod, std::string_view handler );
bool has_character_turn_task( const Character &actor, std::string_view mod,
                              std::string_view handler );
void invoke_character_task( Character &actor, time_point due, const std::string &mod,
                            const std::string &handler, const global_variables::impl_t &context );
} // namespace cata::lua_platform

#endif // CATA_SRC_LUA_PLATFORM_CHARACTER_TASKS_H
