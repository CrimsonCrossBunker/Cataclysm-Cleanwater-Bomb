#pragma once
#ifndef CATA_SRC_SCRIPTING_LUA_PLATFORM_OVERMAP_OVERMAP_INTERNAL_H
#define CATA_SRC_SCRIPTING_LUA_PLATFORM_OVERMAP_OVERMAP_INTERNAL_H

#include <atomic> // IWYU pragma: export
#include <cstddef> // IWYU pragma: export
#include <cstdint> // IWYU pragma: export
#include <map> // IWYU pragma: export
#include <memory> // IWYU pragma: export
#include <optional> // IWYU pragma: export
#include <string> // IWYU pragma: export
#include <string_view> // IWYU pragma: export
#include <vector> // IWYU pragma: export

#include "domains/systems/coordinates.h" // IWYU pragma: export
#include "scripting/lua_platform/lua_platform_handle.h" // IWYU pragma: export
#include "scripting/lua_platform/lua_platform_sol.h" // IWYU pragma: export
#include "domains/worldgen/omdata.h" // IWYU pragma: export
#include "domains/map/point.h" // IWYU pragma: export
#include "domains/systems/type_id.h" // IWYU pragma: export

struct mapgen_arguments;
class overmap;
enum class om_vision_level : int8_t;
namespace ccb::sim
{
class WorldRuntime;
} // namespace ccb::sim

namespace cata::lua_platform
{
class overmap_tile_token;
class script_enum_value;
class script_game_id;
class script_tripoint_coord;

struct overmap_tile_token_owner {
        explicit overmap_tile_token_owner( const std::size_t generation ) :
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

namespace overmap_detail
{
#if CATA_ENABLE_LUA_PLATFORM
constexpr int default_search_radius = 20;

constexpr int maximum_search_radius = 60;

constexpr int maximum_closest_radius = 2000;

constexpr int maximum_search_radius_z = 5;

constexpr int default_search_limit = 64;

constexpr int maximum_search_limit = 256;

constexpr std::size_t maximum_search_offset = 1000000;

constexpr std::size_t maximum_search_selectors = 16;

constexpr std::size_t maximum_selector_bytes = 256;

constexpr int maximum_native_square_search_radius = 23169;

constexpr std::size_t maximum_note_width = 1024;

constexpr std::size_t maximum_note_bytes = 4096;

constexpr int maximum_note_danger_radius = 100;

constexpr int maximum_reveal_radius = 30;

constexpr int maximum_native_reveal_radius = 36;

constexpr int maximum_location_near_radius = 30;

constexpr std::size_t initial_overmap_tile_owner_generation = 1;

constexpr std::size_t initial_overmap_mutation_epoch = 1;

struct overmap_tile_position_less {
    bool operator()( const tripoint_abs_omt &lhs,
                     const tripoint_abs_omt &rhs ) const noexcept {
        if( lhs.x() != rhs.x() ) {
            return lhs.x() < rhs.x();
        }
        if( lhs.y() != rhs.y() ) {
            return lhs.y() < rhs.y();
        }
        return lhs.z() < rhs.z();
    }
};

struct overmap_mutation_state {
    std::size_t epoch = initial_overmap_mutation_epoch;
    std::map<tripoint_abs_omt, std::size_t,
        overmap_tile_position_less> revisions;
};

struct terrain_selector {
    std::string terrain;
    ot_match_type match = ot_match_type::type;
};

struct overmap_target_options {
    bool random = false;
    bool unseen_only = false;
    bool fallback_to_origin = true;
    int search_range = OMAPX * 3;
    int min_distance = 0;
    std::optional<int> z;
    std::optional<tripoint_rel_omt> offset;
    std::optional<overmap_special_id> special;
    bool create_special = false;
};

struct overmap_search_options {
    std::vector<terrain_selector> types;
    std::vector<terrain_selector> exclude_types;
    std::optional<std::string> special;
    int minimum_radius = 0;
    int radius = default_search_radius;
    int radius_z = 0;
    std::optional<bool> seen;
    std::optional<bool> explored;
    std::size_t offset = 0;
    int limit = default_search_limit;
};

struct overmap_search_scan {
    std::vector<tripoint_abs_omt> matches;
    std::size_t scanned = 0;
    std::size_t existing = 0;
};

struct overmap_note_edit {
    bool clear = false;
    std::string value;
};

struct overmap_note_danger_edit {
    bool dangerous = false;
    int radius = 0;
};


int checked_axis_offset( const int value, const int offset,
                         const std::string &api_name );
overmap_mutation_state &active_overmap_mutation_state();
std::size_t next_overmap_mutation_epoch(
    const std::size_t epoch ) noexcept;
std::size_t current_overmap_mutation_epoch() noexcept;
std::size_t overmap_tile_revision(
    const tripoint_abs_omt &position ) noexcept;
void track_overmap_tile_revision(
    const tripoint_abs_omt &position );
std::size_t bump_overmap_tile_revision(
    const tripoint_abs_omt &position );
void bump_all_tracked_overmap_tile_revisions();
void reset_overmap_mutation_state() noexcept;
std::shared_ptr<overmap_tile_token_owner> &active_overmap_tile_owner();
bool same_overmap_tile_owner(
    const std::shared_ptr<const overmap_tile_token_owner> &lhs,
    const std::shared_ptr<const overmap_tile_token_owner> &rhs ) noexcept;
tripoint_abs_omt require_absolute_omt(
    const script_tripoint_coord &position,
    const std::string &api_name );
std::string require_selector_text(
    const std::string &value, const std::string &api_name );
ot_match_type require_match_type(
    const script_enum_value &value,
    const std::string &api_name );
terrain_selector read_selector(
    const sol::object &requested,
    const std::string &api_name );
terrain_selector read_target_selector(
    const sol::object &requested,
    const std::string &api_name );
std::vector<terrain_selector> read_selectors(
    const sol::object &requested,
    const std::string &api_name,
    const std::string &option_name );
int require_integer(
    const sol::object &requested,
    const std::string &api_name,
    const std::string &option_name );
int require_native_int(
    const sol::object &requested,
    const std::string &api_name,
    const std::string &option_name );
bool require_boolean(
    const sol::object &requested,
    const std::string &api_name,
    const std::string &option_name );
overmap_target_options read_overmap_target_options(
    const sol::optional<sol::table> &requested,
    const std::string &api_name );
void validate_native_target_search_range(
    const overmap_target_options &options,
    const tripoint_abs_omt &origin,
    const std::string &api_name );
overmap_search_options read_search_options(
    const sol::optional<sol::table> &requested,
    const std::string &api_name,
    const int maximum_radius );
bool matches_any(
    const oter_id &terrain,
    const std::vector<terrain_selector> &selectors );
bool matches_filters(
    const ccb::sim::WorldRuntime *world,
    const oter_id &terrain,
    const tripoint_abs_omt &position,
    const om_vision_level vision,
    const bool explored,
    const overmap_search_options &options );
std::int64_t distance_key(
    const tripoint_abs_omt &origin,
    const tripoint_abs_omt &position );
overmap_search_scan scan_existing_overmap(
    const ccb::sim::WorldRuntime *world,
    const tripoint_abs_omt &origin,
    const overmap_search_options &options );
script_enum_value vision_value(
    const om_vision_level vision );
om_vision_level require_vision_level(
    const script_enum_value &vision,
    const std::string &api_name );
sol::table snapshot_overmap_tile(
    sol::state_view lua,
    const ccb::sim::WorldRuntime *world,
    const tripoint_abs_omt &position );
sol::table overmap_tile_snapshot_from_token(
    sol::this_state lua,
    const overmap_tile_token &token,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation );
sol::table overmap_tile_token_from_position(
    sol::this_state lua, const script_tripoint_coord &position,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation );
sol::table overmap_limits( sol::this_state lua );
sol::table overmap_search(
    sol::this_state lua,
    const ccb::sim::WorldRuntime *world,
    const script_tripoint_coord &origin,
    const sol::optional<sol::table> &requested );
sol::table overmap_closest(
    sol::this_state lua,
    const ccb::sim::WorldRuntime *world,
    const script_tripoint_coord &origin,
    const sol::optional<sol::table> &requested );
std::optional<script_tripoint_coord> overmap_find_target(
    const ccb::sim::WorldRuntime *world,
    const script_tripoint_coord &origin,
    const sol::object &requested_selector,
    const sol::optional<sol::table> &requested_options,
    const std::function<void()> &require_write );
sol::table overmap_closest_city(
    sol::this_state lua,
    const ccb::sim::WorldRuntime *world,
    const script_tripoint_coord &origin,
    const sol::optional<bool> &requested_known );
sol::table overmap_random(
    sol::this_state lua,
    const ccb::sim::WorldRuntime *world,
    const script_tripoint_coord &origin,
    const sol::optional<sol::table> &requested,
    const std::function<std::size_t( std::size_t )> &random_index );
bool overmap_matches(
    const ccb::sim::WorldRuntime *world,
    const script_tripoint_coord &position,
    const sol::object &requested,
    const sol::optional<script_enum_value> &requested_match );
bool overmap_matches_terrain(
    const ccb::sim::WorldRuntime *world,
    const script_tripoint_coord &position,
    const std::string &requested );
bool overmap_matches_location(
    const ccb::sim::WorldRuntime *world,
    const script_tripoint_coord &position,
    const std::string &requested );
bool overmap_matches_location_near(
    const ccb::sim::WorldRuntime *world,
    const script_tripoint_coord &position,
    const std::string &requested,
    const int radius );
bool overmap_is_camp(
    const ccb::sim::WorldRuntime *world,
    const script_tripoint_coord &position,
    const bool include_legacy_terrain );
bool overmap_is_camp_start(
    const ccb::sim::WorldRuntime *world,
    const script_tripoint_coord &position );
sol::table edit_overmap(
    sol::this_state lua,
    const overmap_tile_token &token,
    const std::size_t expected_revision,
    const sol::table &changes,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation );
void validate_note(
    const std::string_view note,
    const std::string &api_name );
sol::table reveal_existing_overmap(
    sol::this_state lua,
    const ccb::sim::WorldRuntime *world,
    const script_tripoint_coord &center,
    const int radius );
bool reveal_native_overmap(
    const ccb::sim::WorldRuntime *world,
    const script_tripoint_coord &center,
    const sol::object &raw_radius );
bool reveal_overmap_route(
    const ccb::sim::WorldRuntime *world,
    const script_tripoint_coord &start,
    const script_tripoint_coord &end,
    const sol::object &raw_radius,
    const bool road_only );
#endif
} // namespace overmap_detail
} // namespace cata::lua_platform

#endif // CATA_SRC_SCRIPTING_LUA_PLATFORM_OVERMAP_OVERMAP_INTERNAL_H
