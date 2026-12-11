#pragma once
#ifndef CATA_SRC_SCRIPTING_LUA_PLATFORM_WORLD_WORLD_INTERNAL_H
#define CATA_SRC_SCRIPTING_LUA_PLATFORM_WORLD_WORLD_INTERNAL_H

#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM

#include "scripting/lua_platform/lua_platform_world.h" // IWYU pragma: export
#include "scripting/lua_platform/lua_platform_values.h" // IWYU pragma: export

#include "domains/systems/enums.h" // IWYU pragma: export
#include "domains/items/item_uid.h" // IWYU pragma: export
extern "C" {
#include <lua.h> // IWYU pragma: export
}
#include "domains/systems/magic_teleporter_list.h" // IWYU pragma: export
#include "domains/map/map_iterator.h" // IWYU pragma: export
#include "domains/map/mapdata.h" // IWYU pragma: export
#include "domains/systems/memory_fast.h" // IWYU pragma: export
#include "domains/items/pocket_type.h" // IWYU pragma: export
#include "domains/vehicles/veh_type.h" // IWYU pragma: export
#include <algorithm> // IWYU pragma: export
#include <array> // IWYU pragma: export
#include <atomic> // IWYU pragma: export
#include <cmath> // IWYU pragma: export
#include <cstddef> // IWYU pragma: export
#include <cstdint> // IWYU pragma: export
#include <cstdlib> // IWYU pragma: export
#include <exception> // IWYU pragma: export
#include <initializer_list> // IWYU pragma: export
#include <iterator> // IWYU pragma: export
#include <limits> // IWYU pragma: export
#include <list> // IWYU pragma: export
#include <map> // IWYU pragma: export
#include <memory> // IWYU pragma: export
#include <optional> // IWYU pragma: export
#include <set> // IWYU pragma: export
#include <stdexcept> // IWYU pragma: export
#include <string> // IWYU pragma: export
#include <string_view> // IWYU pragma: export
#include <utility> // IWYU pragma: export
#include <vector> // IWYU pragma: export

#include "domains/systems/calendar.h" // IWYU pragma: export
#include "domains/systems/cata_assert.h" // IWYU pragma: export
#include "domains/systems/cata_scope_helpers.h" // IWYU pragma: export
#include "domains/map/clzones.h" // IWYU pragma: export
#include "domains/systems/coordinates.h" // IWYU pragma: export
#include "domains/creatures/creature_tracker.h" // IWYU pragma: export
#include "domains/map/field.h" // IWYU pragma: export
#include "domains/map/field_type.h" // IWYU pragma: export
#include "item.h" // IWYU pragma: export
#include "domains/items/item_category.h" // IWYU pragma: export
#include "domains/items/item_group.h" // IWYU pragma: export
#include "domains/items/item_location.h" // IWYU pragma: export
#include "scripting/lua_platform/lua_platform_bindings_coords.h" // IWYU pragma: export
#include "scripting/lua_platform/lua_platform_bindings_values.h" // IWYU pragma: export
#include "scripting/lua_platform/lua_platform_handle.h" // IWYU pragma: export
#include "domains/map/map.h" // IWYU pragma: export
#include "domains/map/map_scale_constants.h" // IWYU pragma: export
#include "domains/map/mapbuffer.h" // IWYU pragma: export
#include "domains/creatures/monster.h" // IWYU pragma: export
#include "domains/creatures/mtype.h" // IWYU pragma: export
#include "domains/npc/npc.h" // IWYU pragma: export
#include "domains/systems/overmapbuffer.h" // IWYU pragma: export
#include "domains/map/point.h" // IWYU pragma: export
#include "domains/systems/ret_val.h" // IWYU pragma: export
#include "domains/systems/rng.h" // IWYU pragma: export
#include "sim/world/world_runtime.h" // IWYU pragma: export
#include "sim/world/world_sim_ops.h" // IWYU pragma: export
#include "domains/map/submap.h" // IWYU pragma: export
#include "domains/systems/timed_event.h" // IWYU pragma: export
#include "domains/map/trap.h" // IWYU pragma: export
#include "domains/systems/type_id.h" // IWYU pragma: export
#include "domains/vehicles/vehicle.h" // IWYU pragma: export
#include "domains/items/visitable.h" // IWYU pragma: export
#include "domains/vehicles/vpart_position.h" // IWYU pragma: export

namespace cata::lua_platform
{

struct map_tile_token_owner {
        explicit map_tile_token_owner( const std::size_t generation ) :
            generation_( generation ) {}

        bool is_active() const noexcept {
            return active_.load( std::memory_order_acquire );
        }

        void retire() noexcept {
            active_.store( false, std::memory_order_release );
        }

        std::size_t generation() const noexcept {
            return generation_;
        }

    private:
        std::atomic<bool> active_ { true };
        std::size_t generation_ = 0;
};

namespace world_detail
{

inline constexpr int default_tile_item_limit = 32;
inline constexpr int maximum_tile_item_limit = 128;
inline constexpr int default_tile_field_limit = 32;
inline constexpr int maximum_tile_field_limit = 128;
inline constexpr int default_map_snapshot_field_limit = 32;
inline constexpr int maximum_map_snapshot_field_limit = 128;
inline constexpr std::size_t maximum_map_snapshot_signage_bytes = 4096;
inline constexpr int default_region_radius = 10;
inline constexpr int maximum_region_radius = 30;
inline constexpr int maximum_region_radius_z = 5;
inline constexpr int default_region_limit = 128;
inline constexpr int maximum_region_limit = 1024;
inline constexpr int default_map_item_limit = 128;
inline constexpr int maximum_map_item_limit = 1024;
inline constexpr int default_vehicle_limit = 64;
inline constexpr int maximum_vehicle_limit = 256;
inline constexpr std::int64_t maximum_spawn_quantity = 1000000;
inline constexpr int maximum_spawn_instances = 100;
inline constexpr time_duration maximum_field_age = 365_days;
inline constexpr std::size_t maximum_offset = 1000000;
inline constexpr int maximum_transform_line_length = 4096;
inline constexpr int maximum_transform_radius = 60;
inline constexpr time_duration maximum_world_change_delay = 10000_days;
inline constexpr std::size_t maximum_world_event_key_bytes = 256;
inline constexpr std::size_t maximum_world_spawn_flags = 128;
inline constexpr std::size_t maximum_world_group_items = 256;
inline constexpr int maximum_location_search_radius = 1000;
inline constexpr int maximum_location_random_attempts = 1000;
inline constexpr int maximum_location_adjustment = 1000000;

inline constexpr std::size_t initial_map_tile_owner_generation = 1;
inline constexpr std::uint64_t initial_map_mutation_epoch = 1;

struct tile_options {
    int item_limit = default_tile_item_limit;
    int field_limit = default_tile_field_limit;
};

struct region_options {
    int radius = default_region_radius;
    int radius_z = 0;
    std::size_t offset = 0;
    int limit = default_region_limit;
    tile_options tile;
};

struct vehicle_options {
    std::size_t offset = 0;
    int limit = default_vehicle_limit;
};

struct map_item_options {
    int min_radius = 0;
    int max_radius = 0;
    std::size_t offset = 0;
    int limit = default_map_item_limit;
    std::optional<sol::table> filters;
};

enum class location_selector_kind {
    none,
    terrain,
    furniture,
    field,
    trap,
    monster,
    species,
    npc,
    zone
};

struct location_selector {
    location_selector_kind kind = location_selector_kind::none;
    std::optional<script_game_id> id;
};

struct location_search_options {
    int min_radius = 0;
    int max_radius = 0;
    int target_min_radius = 0;
    int target_max_radius = 0;
    std::optional<tripoint_abs_ms> distance_origin;
    int random_attempts = 25;
    tripoint adjustment = tripoint::zero;
    bool z_override = false;
    bool outdoor_only = false;
    bool passable_only = false;
    bool allow_unloaded_candidates = false;
};

struct map_snapshot_options {
    int field_limit = default_map_snapshot_field_limit;
    std::size_t signage_limit = maximum_map_snapshot_signage_bytes;
};

struct map_tile_field_change {
    std::string id;
    int intensity = 1;
    time_duration age = 0_turns;
    bool hit_player = false;
    bool remove = false;
};

struct map_tile_field_plan {
    field_type_id id = INVALID_FIELD_TYPE_ID;
    int intensity = 1;
    time_duration age = 0_turns;
    bool remove = false;
    bool alive = true;
};

struct map_tile_changes {
    std::optional<std::string> terrain;
    bool furniture_requested = false;
    std::optional<std::string> furniture;
    bool trap_requested = false;
    std::optional<std::string> trap;
    std::vector<map_tile_field_change> fields;
};

struct map_tile_edit_plan {
    std::optional<ter_id> terrain;
    bool furniture_requested = false;
    furn_id furniture = furn_str_id::NULL_ID().id();
    bool trap_requested = false;
    trap_id trap = tr_null;
    std::vector<map_tile_field_plan> fields;
};

struct map_tile_original_state {
    ter_id terrain;
    furn_id furniture;
    trap_id trap = tr_null;
    std::vector<map_tile_field_plan> fields;
};

struct resolved_map_tile {
    map *value = nullptr;
    tripoint_bub_ms local = tripoint_bub_ms::zero;
};

// Map tile token ownership and epoch state (world_map_tokens.cpp)
std::shared_ptr<map_tile_token_owner> &active_map_tile_owner();
std::atomic<std::uint64_t> &active_map_mutation_epoch();
bool same_map_tile_owner(
    const std::shared_ptr<const map_tile_token_owner> &lhs,
    const std::shared_ptr<const map_tile_token_owner> &rhs ) noexcept;
std::optional<resolved_map_tile> resolve_map_tile_token(
    const map_tile_token &token,
    const game_handle_runtime &runtime_generation,
    std::size_t world_generation,
    std::optional<game_handle_error> &error );
sol::table map_tile_from_position(
    sol::this_state lua, const script_tripoint_coord &position,
    const game_handle_runtime &runtime_generation,
    std::size_t world_generation );

// Coordinate, validation, and basic world queries (world_coords_queries.cpp)
std::size_t require_dense_lua_array(
    const sol::table &values, const std::string &description,
    std::size_t minimum, std::size_t maximum );
void require_id_kind(
    const script_game_id &id, const std::string &kind,
    const std::string &api_name );
int require_integer_option(
    const sol::object &value, const std::string &api_name,
    const std::string &key );
int checked_scale_up_axis(
    int coordinate, int factor, int maximum_offset,
    std::string_view api_name );
std::optional<tripoint_bub_ms> map_bubble_position_if_representable(
    const map &here, const tripoint_abs_ms &absolute );
tripoint_abs_ms require_absolute_ms(
    const script_tripoint_coord &position,
    const std::string &api_name );
tripoint_bub_ms require_loaded_position(
    map &here, const script_tripoint_coord &position,
    const std::string &api_name );
tripoint_abs_omt require_absolute_omt(
    const script_tripoint_coord &position,
    std::string_view api_name );
script_tripoint_coord world_to_absolute(
    ccb::sim::WorldRuntime *world,
    const script_tripoint_coord &position );
script_tripoint_coord world_to_bubble(
    ccb::sim::WorldRuntime *world,
    const script_tripoint_coord &position );
bool world_has_line_of_sight(
    ccb::sim::WorldRuntime *world,
    const script_tripoint_coord &first,
    const script_tripoint_coord &second,
    const sol::optional<int> &requested_range,
    const sol::optional<bool> &requested_with_fields );
bool world_tile_has_flag(
    ccb::sim::WorldRuntime *world,
    const script_tripoint_coord &position,
    const std::string &layer, const std::string &flag );
int world_light_level(
    ccb::sim::WorldRuntime *world,
    const script_tripoint_coord &position );
int world_field_strength(
    ccb::sim::WorldRuntime *world,
    const script_tripoint_coord &position,
    const script_game_id &requested_field );
sol::table world_bounds(
    sol::this_state lua,
    ccb::sim::WorldRuntime *world );

// Snapshots and region queries (world_snapshots.cpp)
game_handle make_map_item_handle(
    item &entry, const tripoint_abs_ms &position,
    const game_handle_runtime &runtime_generation,
    std::size_t world_generation );
game_handle make_vehicle_handle(
    vehicle &entry, const tripoint_abs_ms &position,
    const game_handle_runtime &runtime_generation,
    std::size_t world_generation );
sol::table snapshot_fields(
    sol::state_view lua, const field &entries, int limit );
sol::table world_region(
    sol::this_state lua,
    const script_tripoint_coord &center,
    const sol::optional<sol::table> &requested_options,
    const game_handle_runtime &runtime_generation,
    std::size_t world_generation );

// Nearby points/items/vehicles queries (world_nearby_queries.cpp)
sol::table world_points_nearby(
    sol::this_state lua,
    const script_tripoint_coord &origin,
    const sol::optional<sol::table> &requested_options );
sol::table world_items_nearby(
    sol::this_state lua,
    const script_tripoint_coord &origin,
    const sol::optional<sol::table> &requested_options,
    const game_handle_runtime &runtime_generation,
    std::size_t world_generation );
sol::table world_vehicles(
    sol::this_state lua,
    const sol::optional<sol::table> &requested_options,
    const game_handle_runtime &runtime_generation,
    std::size_t world_generation );

// Location search (world_location_search.cpp)
sol::table find_world_location(
    sol::this_state lua,
    ccb::sim::WorldRuntime *world,
    const script_tripoint_coord &requested_origin,
    const sol::optional<sol::table> &requested_selector,
    const sol::optional<sol::table> &requested_options );

// Spawning, field emission, line transform, item removal (world_spawning.cpp)
std::vector<flag_id> read_world_spawn_flags(
    const sol::optional<sol::table> &requested,
    std::string_view api_name );
sol::table transform_line(
    sol::this_state lua,
    ccb::sim::WorldRuntime *world,
    const script_tripoint_coord &first_position,
    const script_tripoint_coord &second_position,
    const script_game_id &requested_transform );
sol::table emit_field_at(
    sol::this_state lua,
    ccb::sim::WorldRuntime *world,
    const script_tripoint_coord &position,
    const std::string &requested_emission,
    const sol::optional<double> &requested_chance );
sol::table spawn_item(
    sol::this_state lua,
    const script_tripoint_coord &position,
    const script_game_id &requested,
    std::int64_t quantity,
    bool allow_overflow,
    const std::vector<flag_id> &flags,
    const game_handle_runtime &runtime_generation,
    std::size_t world_generation );
sol::table spawn_world_item_group(
    sol::this_state lua, const script_tripoint_coord &position,
    const script_game_id &group,
    const sol::optional<sol::table> &requested_flags,
    const game_handle_runtime &runtime_generation,
    std::size_t world_generation );
sol::table spawn_world_item_in_container(
    sol::this_state lua, const script_tripoint_coord &position,
    const script_game_id &contents_id,
    std::int64_t quantity,
    const script_game_id &container_id,
    const sol::optional<sol::table> &requested_flags,
    const game_handle_runtime &runtime_generation,
    std::size_t world_generation );
sol::table remove_item(
    sol::this_state lua,
    const script_tripoint_coord &position,
    const game_handle &handle,
    const game_handle_runtime &runtime_generation,
    std::size_t world_generation );

// Timed events, OMT revert/copy, radius transforms (world_events_transform.cpp)
sol::table transform_world_radius(
    sol::this_state lua, ccb::sim::WorldRuntime *world,
    const script_tripoint_coord &position,
    int radius, const script_game_id &requested_transform,
    const sol::optional<sol::table> &requested_options );
sol::table schedule_world_location_revert(
    sol::this_state lua, ccb::sim::WorldRuntime *world,
    const script_tripoint_coord &position,
    const script_time_duration &requested_delay,
    const sol::object &requested_key );
sol::table schedule_world_location_copy(
    sol::this_state lua, ccb::sim::WorldRuntime *world,
    const script_tripoint_coord &source_position,
    const script_tripoint_coord &destination_position,
    const script_time_duration &requested_delay,
    const sol::object &requested_key );
sol::table override_world_place_name(
    sol::this_state lua, ccb::sim::WorldRuntime *world,
    const std::string &name,
    const script_time_duration &requested_duration,
    const sol::optional<std::string> &requested_key );
sol::table reschedule_world_events(
    sol::this_state lua, ccb::sim::WorldRuntime *world,
    const std::string &key,
    const script_time_duration &requested_delay );

// Map tile parsing and mutations (world_map_parse.cpp, world_map_mutate.cpp)
map_snapshot_options read_map_snapshot_options(
    const sol::optional<sol::table> &requested );
map_tile_changes read_map_tile_changes( const sol::table &requested );
sol::table snapshot_map_tile(
    sol::this_state lua, const map_tile_token &token,
    const sol::optional<sol::table> &requested_options,
    const game_handle_runtime &runtime_generation,
    std::size_t world_generation );
sol::table edit_map_tile(
    sol::this_state lua, const map_tile_token &token,
    std::uint64_t expected_revision,
    const map_tile_changes &changes,
    const game_handle_runtime &runtime_generation,
    std::size_t world_generation );
sol::table trap_set_map_tile(
    sol::this_state lua, const map_tile_token &token,
    std::uint64_t expected_revision,
    const script_game_id &requested_trap,
    const game_handle_runtime &runtime_generation,
    std::size_t world_generation );

} // namespace world_detail

} // namespace cata::lua_platform

#endif // CATA_ENABLE_LUA_PLATFORM
#endif // CATA_SRC_SCRIPTING_LUA_PLATFORM_WORLD_WORLD_INTERNAL_H
