#pragma once
#ifndef CATA_SRC_SCRIPTING_LUA_PLATFORM_MUTATIONS_MUTATIONS_INTERNAL_H
#define CATA_SRC_SCRIPTING_LUA_PLATFORM_MUTATIONS_MUTATIONS_INTERNAL_H

#include <cstddef> // IWYU pragma: export
#include <optional> // IWYU pragma: export
#include <string> // IWYU pragma: export
#include <vector> // IWYU pragma: export

#include "scripting/lua_platform/lua_platform_sol.h" // IWYU pragma: export
#include "domains/systems/type_id.h" // IWYU pragma: export

class Character;
struct trait_and_var;

namespace cata::lua_platform
{
class game_handle;
class game_handle_runtime;
class script_game_id;
namespace mutations_detail
{
#if CATA_ENABLE_LUA_PLATFORM
constexpr int default_definition_limit = 64;
constexpr int maximum_definition_limit = 256;
constexpr std::size_t maximum_definition_offset = 1000000;
constexpr std::size_t maximum_relation_values = 128;
constexpr int default_state_limit = 128;
constexpr int maximum_state_limit = 256;
constexpr int maximum_random_mutation_chance = 1000000;

struct mutation_state_snapshot {
    std::string id;
    std::string name;
    std::string description;
    std::string variant;
    bool functioning = false;
    bool permanent = false;
    bool base_trait = false;
    bool activatable = false;
    bool active = false;
    bool can_activate = false;
    time_duration cost_timer = 0_turns;
};

std::string mutation_variant_id( const Character &character, const trait_id &id,
                                 bool include_enchantment );
void require_mutation_id(
    const script_game_id &id, const std::string &api_name );
mutation_category_id resolve_mutation_category(
    const sol::optional<script_game_id> &requested,
    const std::string &api_name );
std::vector<trait_and_var> mutation_state( const Character &character );
sol::table mutation_operation_result(
    sol::state_view lua, const std::vector<trait_and_var> &before,
    const std::vector<trait_and_var> &after,
    const std::optional<bool> &accepted = std::nullopt );
sol::table list_definitions(
    sol::this_state lua,
    const sol::optional<sol::table> &requested_options );
sol::table get_definition(
    sol::this_state lua, const script_game_id &requested_id );
mutation_state_snapshot capture_state(
    const Character &character, const trait_id &id,
    const std::string &variant );
sol::table snapshot_state(
    sol::state_view lua, const mutation_state_snapshot &state );
sol::table list_states(
    sol::this_state lua, const game_handle &handle,
    const sol::optional<sol::table> &requested_options,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation );
sol::table has_state(
    sol::this_state lua, const game_handle &handle,
    const script_game_id &requested_id,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation );
sol::table has_id_text_state(
    sol::this_state lua, const game_handle &handle,
    const std::string &requested_id_text,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation );
sol::table category_count(
    sol::this_state lua, const game_handle &handle,
    const script_game_id &requested_category,
    const sol::optional<std::string> &requested_type,
    const sol::optional<bool> &requested_permanent_only,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation );
sol::table is_visible_to(
    sol::this_state lua, const game_handle &observed_handle,
    const game_handle &observer_handle,
    const script_game_id &requested_id,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation );
sol::table is_purifiable(
    sol::this_state lua, const game_handle &handle,
    const script_game_id &requested_id,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation );
sol::table is_purifiable_id_text(
    sol::this_state lua, const game_handle &handle,
    const std::string &requested_id_text,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation );
sol::table set_purifiable(
    sol::this_state lua, const game_handle &handle,
    const script_game_id &requested_id, const bool purifiable,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation );
sol::table remove_category(
    sol::this_state lua, const game_handle &handle,
    const script_game_id &requested_category,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation );
sol::table remove_type(
    sol::this_state lua, const game_handle &handle,
    const std::string &type,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation );
sol::table get_state(
    sol::this_state lua, const game_handle &handle,
    const script_game_id &requested_id,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation );
sol::table mutate_state(
    sol::this_state lua, const game_handle &handle,
    const sol::optional<double> &requested_chance,
    const sol::optional<bool> &requested_use_vitamins,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation );
sol::table mutate_category_state(
    sol::this_state lua, const game_handle &handle,
    const sol::optional<script_game_id> &requested_category,
    const sol::optional<bool> &requested_use_vitamins,
    const sol::optional<bool> &requested_true_random,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation );
sol::table mutate_towards_state(
    sol::this_state lua, const game_handle &handle,
    const script_game_id &requested_mutation,
    const sol::optional<script_game_id> &requested_category,
    const sol::optional<bool> &requested_use_vitamins,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation );
#endif
} // namespace mutations_detail
} // namespace cata::lua_platform

#endif // CATA_SRC_SCRIPTING_LUA_PLATFORM_MUTATIONS_MUTATIONS_INTERNAL_H
