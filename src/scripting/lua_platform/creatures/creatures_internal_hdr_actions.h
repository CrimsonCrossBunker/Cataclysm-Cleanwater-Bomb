#pragma once
#ifndef CATA_SRC_SCRIPTING_LUA_PLATFORM_CREATURES_CREATURES_INTERNAL_HDR_ACTIONS_H
#define CATA_SRC_SCRIPTING_LUA_PLATFORM_CREATURES_CREATURES_INTERNAL_HDR_ACTIONS_H

#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM

#include <cstddef>
#include <cstdint>
#include <string>

#include "domains/character/bodypart.h"
#include "scripting/lua_platform/lua_platform_sol.h"

class Creature;
struct character_damage_options;

namespace cata::lua_platform
{
class game_handle;
class game_handle_runtime;
class script_game_id;
} // namespace cata::lua_platform

namespace cata::lua_platform::creatures_service_detail
{

sol::table adjust_character(
    sol::this_state lua, const game_handle &handle,
    const sol::table &requested,
    const game_handle_runtime &runtime_generation,
    std::size_t world_generation );

sol::table heal_character(
    sol::this_state lua, const game_handle &handle,
    const script_game_id &body_part, int amount,
    const game_handle_runtime &runtime_generation,
    std::size_t world_generation );

sol::table pick_character_body_part(
    sol::this_state lua, const game_handle &handle,
    const sol::optional<sol::table> &requested_options,
    const game_handle_runtime &runtime_generation,
    std::size_t world_generation,
    bool interactive );

character_damage_options read_character_damage_options(
    const sol::optional<sol::table> &requested,
    const std::string &api_name = "services.characters.damage",
    bool allow_source = false );

bodypart_id creature_body_part(
    const Creature &creature, const script_game_id &requested,
    const std::string &api_name );

sol::table damage_character(
    sol::this_state lua, const game_handle &handle,
    const script_game_id &requested_damage_type, double amount,
    const sol::optional<sol::table> &requested_options,
    const game_handle_runtime &runtime_generation,
    std::size_t world_generation );

sol::table damage_creature(
    sol::this_state lua, const game_handle &target_handle,
    const script_game_id &requested_damage_type, double amount,
    const sol::optional<sol::table> &requested_options,
    const game_handle_runtime &runtime_generation,
    std::size_t world_generation );

sol::table heal_creature(
    sol::this_state lua, const game_handle &handle,
    const script_game_id &requested_body_part, int amount,
    const game_handle_runtime &runtime_generation,
    std::size_t world_generation );

sol::table add_character_faction_trust(
    sol::this_state lua, const game_handle &handle,
    std::int64_t amount,
    const game_handle_runtime &runtime_generation,
    std::size_t world_generation );

sol::table set_character_faction_relationship(
    sol::this_state lua, const game_handle &source_handle,
    const game_handle &target_handle, const std::string &relationship,
    bool enabled, const game_handle_runtime &runtime_generation,
    std::size_t world_generation );

sol::table set_character_movement_mode(
    sol::this_state lua, const game_handle &handle,
    const script_game_id &requested_mode,
    const game_handle_runtime &runtime_generation,
    std::size_t world_generation );

} // namespace cata::lua_platform::creatures_service_detail

#endif // CATA_ENABLE_LUA_PLATFORM

#endif // CATA_SRC_SCRIPTING_LUA_PLATFORM_CREATURES_CREATURES_INTERNAL_HDR_ACTIONS_H
