#pragma once
#ifndef CATA_SRC_SCRIPTING_LUA_PLATFORM_ACTIVITIES_ACTIVITIES_INTERNAL_H
#define CATA_SRC_SCRIPTING_LUA_PLATFORM_ACTIVITIES_ACTIVITIES_INTERNAL_H

#include <cstddef> // IWYU pragma: export
#include <cstdint> // IWYU pragma: export
#include <functional> // IWYU pragma: export
#include <limits> // IWYU pragma: export
#include <optional> // IWYU pragma: export
#include <set> // IWYU pragma: export
#include <string> // IWYU pragma: export
#include <string_view> // IWYU pragma: export
#include <vector> // IWYU pragma: export

#include "activities/activity_type.h" // IWYU pragma: export
#include "domains/systems/calendar.h" // IWYU pragma: export
#include "domains/creatures/creature_tracker.h" // IWYU pragma: export
#include "domains/items/item_location.h" // IWYU pragma: export
#include "scripting/lua_platform/lua_platform_activities.h" // IWYU pragma: export
#include "scripting/lua_platform/lua_platform_activities_helpers.h" // IWYU pragma: export
#include "scripting/lua_platform/lua_platform_bindings_coords.h" // IWYU pragma: export
#include "scripting/lua_platform/lua_platform_bindings_values.h" // IWYU pragma: export
#include "scripting/lua_platform/lua_platform_handle.h" // IWYU pragma: export
#include "scripting/lua_platform/lua_platform_sol.h" // IWYU pragma: export
#include "domains/systems/memory_fast.h" // IWYU pragma: export
#include "domains/npc/npctalk.h" // IWYU pragma: export
#include "domains/map/point.h" // IWYU pragma: export
#include "sim/world/world_runtime.h" // IWYU pragma: export

class Character;
class player_activity;

namespace cata::lua_platform::activities_detail
{
#if CATA_ENABLE_LUA_PLATFORM
constexpr std::int64_t maximum_activity_turns =
    std::numeric_limits<int>::max() / 100;
constexpr std::size_t maximum_activity_job_bytes = 64;
constexpr std::size_t maximum_training_participants = 64;
constexpr std::size_t maximum_backlog_snapshot = 128;
constexpr std::size_t maximum_interruption_message_bytes = 8192;

struct pickup_at_options {
    int extra_moves_per_item = 0;
    units::volume max_volume = units::from_milliliter( -1 );
    units::mass max_mass = units::from_milligram( std::int64_t{ -1000 } );
};


template<typename T>
shared_ptr_fast<T> retain_activity_target( const ccb::sim::WorldRuntime *world, T &target )
{
    const ccb::sim::WorldRuntime *const rt =
        target.world() != nullptr ? target.world() : world;
    return rt == nullptr || rt->creatures() == nullptr ?
           shared_ptr_fast<T>() : rt->creatures()->shared_from( target );
}


void require_active_callback(
    const std::function<bool()> &has_active_callback,
    const std::string_view api_name );
pickup_at_options read_pickup_at_options(
    const sol::optional<sol::table> &requested );
struct activity_snapshot_data {
    bool active = false;
    std::optional<std::string> id;
    std::string verb;
    int moves_total = 0;
    int moves_left = 0;
    bool interruptible = false;
    bool interruptible_with_keyboard = false;
    bool auto_resume = false;
    bool rooted = false;
    bool resumable = false;
    double progress = 0.0;
};

struct character_activity_snapshot_data {
    activity_snapshot_data activity;
    std::size_t backlog_size = 0;
    std::vector<activity_snapshot_data> backlog;
};

activity_snapshot_data capture_activity_snapshot( const player_activity &current );
character_activity_snapshot_data capture_character_activity_snapshot( const Character &character );
sol::table activity_snapshot(
    sol::state_view lua, const activity_snapshot_data &data );
sol::table character_activity_snapshot(
    sol::state_view lua, const character_activity_snapshot_data &data );
time_duration checked_activity_duration(
    const script_time_duration &duration,
    const std::string &api_name );
std::optional<item_location> owned_item_location(
    Character &character, item *target );
std::optional<item_location> resolve_owned_item_location(
    Character &character, const game_handle &character_handle,
    const game_handle &item_handle,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation,
    std::optional<game_handle_error> &error );
talk_function::teach_domain checked_teach_domain(
    const script_game_id &subject );
sol::table handle_drop_item(
    const activity_api_context &ctx,
    sol::this_state lua,
    const game_handle &character_handle,
    const game_handle &item_handle,
    std::int64_t quantity,
    const sol::optional<script_tripoint_coord> &placement,
    const sol::optional<bool> &force_ground );
void install_activity_api_extended(
    sol::table &activities,
    const std::function<game_handle_runtime()> &current_runtime_generation,
    const std::function<std::size_t()> &current_world_generation,
    const std::function<void()> &require_read,
    const std::function<void()> &require_write,
    const std::function<bool()> &has_active_callback,
    const activity_pickup_selector &pickup_selector );
#endif
} // namespace cata::lua_platform::activities_detail

#endif // CATA_SRC_SCRIPTING_LUA_PLATFORM_ACTIVITIES_ACTIVITIES_INTERNAL_H
