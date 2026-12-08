#pragma once
#ifndef CATA_SRC_SCRIPTING_LUA_PLATFORM_WORLD_SERVICES_WORLD_SERVICES_INTERNAL_H
#define CATA_SRC_SCRIPTING_LUA_PLATFORM_WORLD_SERVICES_WORLD_SERVICES_INTERNAL_H

#include "scripting/lua_platform/lua_platform_world_services.h" // IWYU pragma: export

#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM

#include "domains/systems/enums.h" // IWYU pragma: export
#include "domains/items/item_uid.h" // IWYU pragma: export
extern "C" {
#include <lua.h> // IWYU pragma: export
}
#include "domains/map/map_iterator.h" // IWYU pragma: export
#include "domains/map/map_selector.h" // IWYU pragma: export
#include "domains/systems/memory_fast.h" // IWYU pragma: export
#include "domains/map/map_scale_constants.h" // IWYU pragma: export
#include "domains/creatures/monster_uid.h" // IWYU pragma: export
#include "activities/player_activity.h" // IWYU pragma: export
#include "domains/vehicles/veh_type.h" // IWYU pragma: export
#include "domains/vehicles/vpart_position.h" // IWYU pragma: export
#include "domains/vehicles/vpart_range.h" // IWYU pragma: export
#include <algorithm> // IWYU pragma: export
#include <cmath> // IWYU pragma: export
#include <cstddef> // IWYU pragma: export
#include <cstdint> // IWYU pragma: export
#include <exception> // IWYU pragma: export
#include <filesystem> // IWYU pragma: export
#include <functional> // IWYU pragma: export
#include <limits> // IWYU pragma: export
#include <memory> // IWYU pragma: export
#include <optional> // IWYU pragma: export
#include <set> // IWYU pragma: export
#include <stdexcept> // IWYU pragma: export
#include <string> // IWYU pragma: export
#include <string_view> // IWYU pragma: export
#include <system_error> // IWYU pragma: export
#include <unordered_set> // IWYU pragma: export
#include <utility> // IWYU pragma: export
#include <vector> // IWYU pragma: export

#include "domains/systems/calendar.h" // IWYU pragma: export
#include "domains/systems/cata_path.h" // IWYU pragma: export
#include "domains/character/character.h" // IWYU pragma: export
#include "domains/character/character_id.h" // IWYU pragma: export
#include "domains/systems/coordinates.h" // IWYU pragma: export
#include "domains/creatures/creature.h" // IWYU pragma: export
#include "domains/creatures/creature_tracker.h" // IWYU pragma: export
#include "domains/map/current_map.h" // IWYU pragma: export
#include "item.h" // IWYU pragma: export
#include "domains/items/item_location.h" // IWYU pragma: export
#include "scripting/lua_platform/lua_platform_bindings_coords.h" // IWYU pragma: export
#include "scripting/lua_platform/lua_platform_bindings_values.h" // IWYU pragma: export
#include "scripting/lua_platform/lua_platform_handle.h" // IWYU pragma: export
#include "scripting/lua_platform/lua_platform_overmap.h" // IWYU pragma: export
#include "scripting/lua_platform/lua_platform_world.h" // IWYU pragma: export
#include "domains/map/map.h" // IWYU pragma: export
#include "domains/creatures/mongroup.h" // IWYU pragma: export
#include "domains/creatures/monster.h" // IWYU pragma: export
#include "session/multiplayer/mp_gamestate.h" // IWYU pragma: export
#include "domains/creatures/mtype.h" // IWYU pragma: export
#include "domains/npc/npc.h" // IWYU pragma: export
#include "domains/systems/path_info.h" // IWYU pragma: export
#include "domains/map/point.h" // IWYU pragma: export
#include "domains/systems/rng.h" // IWYU pragma: export
#include "sim/world/world_runtime.h" // IWYU pragma: export
#include "sim/world/world_sim_ops.h" // IWYU pragma: export
#include "domains/map/submap.h" // IWYU pragma: export
#include "domains/combat/teleport.h" // IWYU pragma: export
#include "domains/systems/type_id.h" // IWYU pragma: export
#include "domains/vehicles/vehicle.h" // IWYU pragma: export
#include "domains/items/visitable.h" // IWYU pragma: export

namespace cata::lua_platform::world_services_detail
{

constexpr int maximum_monster_spawn_radius = 60;
constexpr int maximum_npc_spawn_radius = 60;
constexpr std::size_t maximum_follower_results = 128;
constexpr time_duration maximum_hallucination_lifespan = 10000_days;
constexpr std::size_t maximum_npc_spawn_traits = 128;
constexpr std::size_t maximum_npc_unique_id_bytes = 256;
constexpr std::size_t maximum_monster_unique_name_bytes = 256;

struct relocation_move_options {
    bool strict = true;
};

struct character_teleport_options {
    bool force = false;
    bool force_safe = false;
};

struct creature_teleport_outcome {
    bool accepted;
    bool changed;
};

enum class creature_teleport_scope : int {
    avatar,
    character,
    creature
};

// Common validation, coordinate, and handle helpers (ws_common.cpp).
void require_active_callback(
    const std::function<bool()> &has_active_callback,
    std::string_view api_name );
void require_game_id(
    const script_game_id &id, std::string_view kind,
    std::string_view api_name );
map &require_active_map(
    ccb::sim::WorldRuntime *world,
    std::string_view api_name );
tripoint_abs_ms require_absolute_ms(
    const script_tripoint_coord &position,
    std::string_view api_name );
std::optional<tripoint_bub_ms> map_bubble_position_if_representable(
    const map &here, const tripoint_abs_ms &absolute );
tripoint_rel_ms checked_world_coordinate_offset(
    const tripoint_abs_ms &destination, const tripoint_abs_ms &source,
    std::string_view api_name );
void require_native_omt_map_load_range(
    const tripoint_abs_omt &destination, int map_size_submaps,
    std::string_view api_name );
void require_avatar_overmap_load_range(
    const tripoint_abs_ms &destination, std::string_view api_name );
tripoint_bub_ms require_loaded_position(
    map &here, const script_tripoint_coord &position,
    std::string_view api_name );
std::string creature_scope( const Creature &creature );
game_handle make_creature_handle(
    Creature &creature,
    const game_handle_runtime &runtime_generation,
    std::size_t world_generation );
script_tripoint_coord absolute_position( const Creature &creature );

// Relocation shared helpers (ws_relocation_helpers.cpp).
sol::table relocation_snapshot(
    sol::state_view state, ccb::sim::WorldRuntime *world, bool changed );
character_teleport_options read_character_teleport_options(
    const sol::optional<sol::table> &requested_options, std::string_view api_name );
relocation_move_options read_relocation_move_options(
    const sol::optional<sol::table> &requested );
void translate_relocated_linked_items(
    visitable &items, const tripoint_rel_ms &offset );
void require_relocated_linked_item_targets_fit(
    visitable &items, const tripoint_rel_ms &offset,
    std::string_view api_name );
sol::table creature_relocation_snapshot(
    sol::state_view state, Creature &creature, bool changed,
    const game_handle_runtime &runtime_generation,
    std::size_t world_generation );
sol::table vehicle_relocation_snapshot(
    sol::state_view state, vehicle &entry, bool changed,
    const game_handle_runtime &runtime_generation,
    std::size_t world_generation );
std::optional<item_location> locate_relocation_item(
    ccb::sim::WorldRuntime *world,
    const game_handle &handle, item &resolved );
void translate_vehicle_item_links(
    vehicle &entry, const tripoint_rel_ms &offset );

// Relocation implementations across creature, teleport, and object TUs.
sol::table relocate_monster(
    sol::this_state lua, const game_handle &handle,
    const map_tile_token &target_token,
    const sol::optional<sol::table> &requested_options,
    const game_handle_runtime &runtime_generation,
    std::size_t world_generation );
sol::table relocate_avatar(
    sol::this_state lua, const game_handle &handle,
    const map_tile_token &target_token,
    const sol::optional<sol::table> &requested_options,
    const game_handle_runtime &runtime_generation,
    std::size_t world_generation );
sol::table travel_avatar_to_omt(
    sol::this_state lua, const game_handle &handle,
    const overmap_tile_token &target_token,
    const sol::optional<sol::table> &requested_options,
    const game_handle_runtime &runtime_generation,
    std::size_t world_generation );

creature_teleport_outcome perform_creature_teleport(
    ccb::sim::WorldRuntime *world,
    Creature &creature, const tripoint_abs_ms &destination,
    const character_teleport_options &options, std::string_view api_name );
sol::table teleport_creature_to_position(
    sol::this_state lua, const game_handle &handle,
    const script_tripoint_coord &requested_position,
    const sol::optional<sol::table> &requested_options,
    const game_handle_runtime &runtime_generation,
    std::size_t world_generation, creature_teleport_scope scope );
sol::table set_creature_position(
    sol::this_state lua, const game_handle &handle,
    const script_tripoint_coord &requested_position,
    const game_handle_runtime &runtime_generation,
    std::size_t world_generation );
sol::table relocate_npc(
    sol::this_state lua, const game_handle &handle,
    const map_tile_token &target_token,
    const sol::optional<sol::table> &requested_options,
    const game_handle_runtime &runtime_generation,
    std::size_t world_generation );
sol::table relocate_entity_move(
    sol::this_state lua, const game_handle &handle,
    const map_tile_token &target_token,
    const sol::optional<sol::table> &requested_options,
    const game_handle_runtime &runtime_generation,
    std::size_t world_generation );

sol::table relocate_vehicle_move(
    sol::this_state lua, const game_handle &handle,
    const map_tile_token &target_token,
    const sol::optional<sol::table> &requested_options,
    const game_handle_runtime &runtime_generation,
    std::size_t world_generation );
sol::table relocate_item(
    sol::this_state lua, const game_handle &handle,
    const script_tripoint_coord &requested_position,
    const game_handle_runtime &runtime_generation,
    std::size_t world_generation, bool teleport = false );

// Service registration entry points.
void register_monster_spawn_services(
    sol::table &spawns,
    const std::function<game_handle_runtime()> &current_runtime_generation,
    const std::function<std::size_t()> &current_world_generation,
    const std::function<void()> &require_read,
    const std::function<void()> &require_write,
    const std::function<bool()> &has_active_callback );
void register_spawn_services(
    sol::state_view state,
    sol::table &services,
    const std::function<game_handle_runtime()> &current_runtime_generation,
    const std::function<std::size_t()> &current_world_generation,
    const std::function<void()> &require_read,
    const std::function<void()> &require_write,
    const std::function<bool()> &has_active_callback );
void register_follower_services(
    sol::state_view state,
    sol::table &services,
    const std::function<game_handle_runtime()> &current_runtime_generation,
    const std::function<std::size_t()> &current_world_generation,
    const std::function<void()> &require_read,
    const std::function<void()> &require_write,
    const std::function<bool()> &has_active_callback );
void register_relocation_world_services(
    sol::table &relocation,
    const std::function<game_handle_runtime()> &current_runtime_generation,
    const std::function<std::size_t()> &current_world_generation,
    const std::function<void()> &require_write,
    const std::function<void()> &require_dangerous_relocation,
    const std::function<bool()> &has_active_callback,
    const std::function<bool()> &has_avatar_death_callback );

} // namespace cata::lua_platform::world_services_detail

#endif // CATA_ENABLE_LUA_PLATFORM

#endif // CATA_SRC_SCRIPTING_LUA_PLATFORM_WORLD_SERVICES_WORLD_SERVICES_INTERNAL_H
