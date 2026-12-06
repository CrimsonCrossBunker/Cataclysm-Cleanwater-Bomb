#pragma once
#ifndef CATA_SRC_SCRIPTING_LUA_PLATFORM_CAMPS_CAMPS_INTERNAL_H
#define CATA_SRC_SCRIPTING_LUA_PLATFORM_CAMPS_CAMPS_INTERNAL_H

#include "scripting/lua_platform/lua_platform_camps.h"

#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM

#include "domains/character/character.h"
#include "domains/character/character_id.h"

extern "C" {
#include <lua.h>
}
#include "domains/map/map_scale_constants.h"
#include "domains/systems/mapgendata.h"
#include "domains/worldgen/overmap.h"
#include "domains/character/pimpl.h"
#include "domains/map/point.h"
#include "domains/systems/type_id.h"
#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <exception>
#include <functional>
#include <limits>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <stdexcept>
#include <string>
#include <string_view>
#include <tuple>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

#include "domains/camp/basecamp.h"
#include "domains/systems/calendar.h"
#include "domains/systems/cata_variant.h"
#include "domains/systems/coordinates.h"
#include "domains/npc/faction.h"
#include "sim/world/world_runtime.h"
#include "scripting/lua_platform/lua_platform_bindings_coords.h"
#include "scripting/lua_platform/lua_platform_bindings_values.h"
#include "scripting/lua_platform/lua_platform_content.h"
#include "scripting/lua_platform/lua_platform_handle.h"
#include "scripting/lua_platform/lua_platform_items.h"
#include "scripting/lua_platform/lua_platform_world.h"
#include "domains/npc/npc.h"
#include "domains/systems/overmapbuffer.h"
#include "domains/character/stomach.h"

namespace cata::lua_platform::camps_service_detail
{

constexpr int default_radius_omt = 0;
constexpr int maximum_radius_omt = 360;
constexpr int default_limit = 64;
constexpr int maximum_limit = 256;
constexpr std::size_t maximum_name_bytes = 25;
constexpr int default_resource_limit = 128;
constexpr int maximum_resource_limit = 512;
constexpr int default_storage_tile_limit = 64;
constexpr int maximum_storage_tile_limit = 256;
constexpr std::size_t maximum_resource_changes = 64;
constexpr std::int64_t maximum_platform_food_kcal = 1000000000;
constexpr int default_task_limit = 64;
constexpr int maximum_task_limit = 256;
constexpr std::size_t maximum_task_kind_bytes = 64;
constexpr std::int64_t maximum_task_duration_turns = 1000000;

struct camp_page_options {
    std::size_t offset = 0;
    int limit = default_resource_limit;
};

struct resolved_platform_task {
    basecamp *camp = nullptr;
    Character *manager = nullptr;
    npc_ptr worker;
    basecamp_platform_task task;
};

// Token identity helpers (camps_tokens.cpp).
bool same_game_handle_identity( const game_handle &lhs,
                                const game_handle &rhs ) noexcept;
camp_task_token make_camp_task_token(
    const basecamp_platform_task &task, const game_handle &camp,
    const game_handle &manager, const game_handle &worker,
    const game_handle_runtime &runtime, std::size_t world_generation );
camp_expansion_token make_camp_expansion_token(
    const basecamp_platform_expansion &expansion, basecamp &camp,
    const game_handle &camp_handle, const game_handle_runtime &runtime,
    std::size_t world_generation );

// Common resolution and coordinate helpers (camps_common.cpp).
tripoint_abs_omt require_omt( const script_tripoint_coord &value,
                              const std::string &api_name );
game_handle make_camp_handle( basecamp &camp,
                              const game_handle_runtime &runtime,
                              std::size_t world_generation );
basecamp *resolve_camp( const game_handle &handle,
                        const game_handle_runtime &runtime,
                        std::size_t world_generation,
                        std::optional<game_handle_error> &error );
Character *resolve_manager( basecamp &camp, const game_handle &handle,
                            const game_handle_runtime &runtime,
                            std::size_t world_generation,
                            std::optional<game_handle_error> &error );
npc_ptr resolve_worker( basecamp &camp, const game_handle &handle,
                        const game_handle_runtime &runtime,
                        std::size_t world_generation,
                        std::optional<game_handle_error> &error );
std::uint64_t persistent_character_identity_generation( const Character &value );
camp_page_options read_camp_page_options(
    const sol::optional<sol::table> &requested,
    const std::string &api_name, int default_limit_value,
    int maximum_limit_value );

// Task descriptor readers and snapshot serializers
// (camps_task_descriptors.cpp & camps_task_snapshots.cpp).
basecamp_platform_resource_work read_resource_work_descriptor(
    const sol::table &descriptor );
bool recipe_holder_equals( const basecamp_platform_recipe_holder &lhs,
                           const basecamp_platform_recipe_holder &rhs );
basecamp_platform_recipe_work read_recipe_work_descriptor(
    const sol::table &descriptor, const game_handle_runtime &runtime,
    std::size_t world_generation );
basecamp_platform_upgrade_work read_upgrade_work_descriptor(
    const sol::table &descriptor, const game_handle_runtime &runtime,
    std::size_t world_generation );
std::vector<platform_recipe_item_request> read_recipe_item_requests(
    const sol::object &requested );
sol::table snapshot_platform_task(
    sol::state_view lua, const basecamp_platform_task &task,
    const game_handle &camp, const game_handle &manager, const game_handle &worker,
    const game_handle_runtime &runtime, std::size_t world_generation,
    const std::optional<camp_task_token> &token );

// Task management and resolution helpers (camps_tasks_manage.cpp).
game_handle_error task_rejection( const std::string &message );
std::optional<game_handle_error> resolve_platform_task(
    const camp_task_token &token, const game_handle &camp_handle,
    const game_handle &manager_handle, const game_handle &worker_handle,
    const game_handle_runtime &runtime, std::size_t world_generation,
    resolved_platform_task &resolved );
std::optional<camp_task_token> current_platform_task_token(
    const basecamp_platform_task &task, const game_handle &camp_handle,
    const game_handle &manager_handle, const game_handle &worker_handle,
    const game_handle_runtime &runtime, std::size_t world_generation );
sol::table create_platform_task(
    sol::this_state lua, const game_handle &camp_handle,
    const game_handle &manager_handle, const game_handle &worker_handle,
    const std::string &kind, const sol::optional<sol::table> &requested_descriptor,
    const game_handle_runtime &runtime, std::size_t world_generation );
sol::table get_platform_task(
    sol::this_state lua, const game_handle &camp_handle,
    const game_handle &manager_handle, const game_handle &worker_handle,
    const camp_task_token &token, const game_handle_runtime &runtime,
    std::size_t world_generation );
sol::table page_platform_tasks(
    sol::this_state lua, const game_handle &camp_handle,
    const game_handle &manager_handle, const game_handle &worker_handle,
    const sol::optional<sol::table> &requested,
    const game_handle_runtime &runtime, std::size_t world_generation );

// Sub-table installers invoked by install_camp_api().
void register_camp_core_services(
    sol::table &camps,
    const std::function<game_handle_runtime()> &current_runtime_generation,
    const std::function<std::size_t()> &current_world_generation,
    const std::function<void()> &require_read,
    const std::function<void()> &require_write );
void register_camp_expansion_services(
    sol::state_view lua,
    sol::table &camps,
    const std::function<game_handle_runtime()> &current_runtime_generation,
    const std::function<std::size_t()> &current_world_generation,
    const std::function<void()> &require_read,
    const std::function<void()> &require_write );
void register_camp_task_services(
    sol::state_view lua,
    sol::table &camps,
    const std::function<game_handle_runtime()> &current_runtime_generation,
    const std::function<std::size_t()> &current_world_generation,
    const std::function<void()> &require_read,
    const std::function<void()> &require_write );
void register_camp_resource_services(
    sol::state_view lua,
    sol::table &camps,
    const std::function<game_handle_runtime()> &current_runtime_generation,
    const std::function<std::size_t()> &current_world_generation,
    const std::function<void()> &require_read,
    const std::function<void()> &require_write );

} // namespace cata::lua_platform::camps_service_detail

#endif // CATA_ENABLE_LUA_PLATFORM

#endif // CATA_SRC_SCRIPTING_LUA_PLATFORM_CAMPS_CAMPS_INTERNAL_H
