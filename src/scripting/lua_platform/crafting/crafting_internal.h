#pragma once
#ifndef CATA_SRC_SCRIPTING_LUA_PLATFORM_CRAFTING_CRAFTING_INTERNAL_H
#define CATA_SRC_SCRIPTING_LUA_PLATFORM_CRAFTING_CRAFTING_INTERNAL_H

#include <cstddef> // IWYU pragma: export
#include <optional> // IWYU pragma: export
#include <string> // IWYU pragma: export

#include "scripting/lua_platform/lua_platform_bindings_values.h" // IWYU pragma: export
#include "scripting/lua_platform/lua_platform_sol.h" // IWYU pragma: export

namespace cata::lua_platform
{
class game_handle;
class game_handle_runtime;
class script_game_id;
namespace crafting_detail
{
#if CATA_ENABLE_LUA_PLATFORM
constexpr int default_recipe_limit = 64;
constexpr int maximum_recipe_limit = 256;
constexpr std::size_t maximum_recipe_offset = 1000000;
constexpr int maximum_recipe_batch = 1000;
constexpr std::size_t maximum_recipe_relations = 128;
constexpr std::size_t maximum_filter_bytes = 128;
constexpr int default_requirement_limit = 64;
constexpr int maximum_requirement_limit = 256;
constexpr std::size_t maximum_requirement_offset = 1000000;
constexpr std::size_t maximum_requirement_groups = 128;
constexpr std::size_t maximum_requirement_alternatives = 64;
constexpr std::size_t maximum_requirement_text_bytes = 32768;


struct recipe_options {
    std::size_t offset = 0;
    int limit = default_recipe_limit;
    int batch = 1;
    bool include_obsolete = false;
    std::optional<bool> known;
    std::optional<bool> craftable;
    std::optional<script_game_id> skill;
    std::optional<script_game_id> result;
    std::optional<std::string> flag;
};

struct requirement_options {
    std::size_t offset = 0;
    int limit = default_requirement_limit;
    int batch = 1;
};

recipe_options read_recipe_options( const sol::optional<sol::table> &requested,
                                    const std::string &api_name );
requirement_options read_requirement_options( const sol::optional<sol::table> &requested,
        const std::string &api_name );
void require_id(
    const script_game_id &id, const std::string &kind,
    const std::string &api_name );
int require_integer(
    const sol::object &value, const std::string &api_name,
    const std::string &key );
bool require_boolean(
    const sol::object &value, const std::string &api_name,
    const std::string &key );
sol::table recipe_page(
    sol::this_state lua, Character &player,
    const recipe_options &options );
sol::table get_recipe(
    sol::this_state lua, const script_game_id &id,
    const int batch, Character &player );
sol::table recipe_limits( sol::this_state lua );
sol::object get_requirement(
    sol::this_state lua, const std::string &id_text,
    const int batch, Character &player );
sol::table requirements_for_recipe(
    sol::this_state lua, const script_game_id &id,
    const int batch, Character &player );
sol::table requirement_page(
    sol::this_state lua, Character &player,
    const requirement_options &options );
sol::table requirement_limits( sol::this_state lua );
#endif
} // namespace crafting_detail
} // namespace cata::lua_platform

#endif // CATA_SRC_SCRIPTING_LUA_PLATFORM_CRAFTING_CRAFTING_INTERNAL_H
