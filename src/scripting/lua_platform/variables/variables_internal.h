#pragma once
#ifndef CATA_SRC_SCRIPTING_LUA_PLATFORM_VARIABLES_VARIABLES_INTERNAL_H
#define CATA_SRC_SCRIPTING_LUA_PLATFORM_VARIABLES_VARIABLES_INTERNAL_H

#include <cstddef> // IWYU pragma: export
#include <functional> // IWYU pragma: export
#include <memory> // IWYU pragma: export
#include <optional> // IWYU pragma: export
#include <string> // IWYU pragma: export
#include <string_view> // IWYU pragma: export

#include "scripting/lua_platform/lua_platform_handle.h" // IWYU pragma: export
#include "scripting/lua_platform/lua_platform_sol.h" // IWYU pragma: export
#include "domains/systems/math_parser_diag_value.h" // IWYU pragma: export
#include "domains/dialogue/talker.h" // IWYU pragma: export

class item;

namespace cata::lua_platform::variables_detail
{
#if CATA_ENABLE_LUA_PLATFORM
struct variable_mutation_options {
    bool include_before = true;
};

struct resolved_variable_talker {
    std::unique_ptr<talker> value;
    item *item_value = nullptr;
    std::optional<game_handle_error> error;
};

void require_active_callback( const std::function<bool()> &has_active_callback,
                              std::string_view api_name );
bool read_variable_number_strict( const sol::optional<sol::table> &requested );
variable_mutation_options read_variable_mutation_options( const sol::optional<sol::table>
        &requested );
sol::object native_variable_value_to_lua( sol::state_view lua, const diag_value &value );
diag_value native_variable_value_from_lua( const sol::object &value, const std::string &key );
const diag_value *resolved_variable_get( const resolved_variable_talker &resolved,
        const std::string &key );
void resolved_variable_set( resolved_variable_talker &resolved, const std::string &key,
                            const diag_value &value );
void resolved_variable_remove( resolved_variable_talker &resolved, const std::string &key );
resolved_variable_talker resolve_variable_talker( const game_handle &handle,
        const game_handle_runtime &runtime_generation, std::size_t world_generation );
std::optional<game_handle> try_extract_variable_handle(
    const sol::object &actor, const game_handle_runtime &runtime_generation,
    std::size_t world_generation );
game_handle require_variable_handle(
    const sol::object &actor, const game_handle_runtime &runtime_generation,
    std::size_t world_generation, std::string_view api_name );
sol::table native_variable_number_read( sol::state_view state, const diag_value *stored,
                                        bool strict );
sol::table native_variable_tripoint_read( sol::state_view state, const diag_value *stored );
sol::table set_variable( sol::this_state lua, const game_handle &handle, const std::string &key,
                         const sol::object &requested, const game_handle_runtime &runtime_generation,
                         std::size_t world_generation, bool include_before );
double context_variable_number( const sol::object &stored, bool strict );
tripoint_abs_ms context_variable_tripoint( const sol::object &stored );
sol::table get_global_variable( sol::this_state lua, const std::string &key,
                                const game_handle_runtime &runtime_generation );
sol::table get_global_variable_string( sol::this_state lua, const std::string &key,
                                       const game_handle_runtime &runtime_generation );
sol::table get_global_variable_number( sol::this_state lua, const std::string &key,
                                       const game_handle_runtime &runtime_generation, bool strict );
sol::table get_global_variable_tripoint( sol::this_state lua, const std::string &key,
        const game_handle_runtime &runtime_generation );
sol::table get_context_variable_string( sol::this_state lua,
                                        const sol::optional<sol::table> &context, const std::string &key );
sol::table get_context_variable_number( sol::this_state lua,
                                        const sol::optional<sol::table> &context, const std::string &key, bool strict );
sol::table get_context_variable_tripoint( sol::this_state lua,
        const sol::optional<sol::table> &context, const std::string &key );
sol::table set_global_variable( sol::this_state lua, const std::string &key,
                                const sol::object &requested,
                                const game_handle_runtime &runtime_generation,
                                bool include_before );
sol::table remove_global_variable( sol::this_state lua, const std::string &key,
                                   const game_handle_runtime &runtime_generation,
                                   bool include_before );
sol::table resolve_variable( sol::this_state lua, const sol::optional<sol::table> &context,
                             const sol::optional<game_handle> &actor, const std::string &scope,
                             const std::string &key, const game_handle_runtime &runtime_generation,
                             std::size_t world_generation, const sol::optional<sol::table> &participants );
sol::table set_resolved_variable( sol::this_state lua, sol::optional<sol::table> context,
                                  const sol::optional<game_handle> &actor, const std::string &scope,
                                  const std::string &key, const sol::object &requested,
                                  const game_handle_runtime &runtime_generation, std::size_t world_generation,
                                  const sol::optional<sol::table> &participants, bool include_before );
sol::table copy_variable( sol::this_state lua, const sol::optional<game_handle> &source_owner,
                          const std::string &source_key, const sol::optional<game_handle> &target_owner,
                          const std::string &target_key, const game_handle_runtime &runtime_generation,
                          std::size_t world_generation );
#endif
} // namespace cata::lua_platform::variables_detail

#endif // CATA_SRC_SCRIPTING_LUA_PLATFORM_VARIABLES_VARIABLES_INTERNAL_H
