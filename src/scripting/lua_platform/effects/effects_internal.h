#pragma once
#ifndef CATA_SRC_SCRIPTING_LUA_PLATFORM_EFFECTS_EFFECTS_INTERNAL_H
#define CATA_SRC_SCRIPTING_LUA_PLATFORM_EFFECTS_EFFECTS_INTERNAL_H

#include <cstddef> // IWYU pragma: export
#include <optional> // IWYU pragma: export
#include <string> // IWYU pragma: export

#include "scripting/lua_platform/lua_platform_sol.h" // IWYU pragma: export
#include "domains/systems/type_id.h" // IWYU pragma: export
#include "domains/systems/calendar.h" // IWYU pragma: export

class Creature;
class effect;
class mod_manager;

namespace cata::lua_platform
{
class game_handle;
class game_handle_runtime;
class script_game_id;
namespace effects_detail
{
#if CATA_ENABLE_LUA_PLATFORM
constexpr int default_effect_limit = 64;
constexpr int maximum_effect_limit = 256;
constexpr std::size_t maximum_effect_relation_ids = 64;
constexpr int maximum_effect_assignment_intensity = 1000000;
constexpr int maximum_effect_intensity_delta = 1000;

void require_id_kind( const script_game_id &id, const std::string &kind,
                      const std::string &api_name );
int effect_limit( const sol::optional<int> &requested, const std::string &api_name );
std::optional<bodypart_id> effect_body_part( const std::optional<script_game_id> &requested,
        const std::string &api_name );
sol::table snapshot_effect_record( sol::state_view lua, const effect &snapshot,
                                   const time_point &now = calendar::turn_zero,
                                   const mod_manager *mman = nullptr,
                                   const ccb::sim::WorldRuntime *world = nullptr );
sol::table snapshot_effect( sol::state_view lua, const effect &entry,
                            const time_point &now = calendar::turn_zero,
                            const mod_manager *mman = nullptr,
                            const ccb::sim::WorldRuntime *world = nullptr );
const effect *find_effect( const Creature &creature, const efftype_id &id,
                           const std::optional<bodypart_id> &body_part );
effect *find_effect( Creature &creature, const efftype_id &id,
                     const std::optional<bodypart_id> &body_part );
sol::table list_effects( sol::this_state lua, const game_handle &handle,
                         const sol::optional<int> &requested_limit,
                         const game_handle_runtime &runtime_generation, std::size_t world_generation );
sol::table has_effect( sol::this_state lua, const game_handle &handle,
                       const script_game_id &requested_id,
                       const std::optional<script_game_id> &requested_body_part,
                       const std::optional<double> &requested_intensity,
                       const game_handle_runtime &runtime_generation, std::size_t world_generation );
sol::table get_effect( sol::this_state lua, const game_handle &handle,
                       const script_game_id &requested_id,
                       const std::optional<script_game_id> &requested_body_part,
                       const game_handle_runtime &runtime_generation, std::size_t world_generation );
#endif
} // namespace effects_detail
} // namespace cata::lua_platform

#endif // CATA_SRC_SCRIPTING_LUA_PLATFORM_EFFECTS_EFFECTS_INTERNAL_H
