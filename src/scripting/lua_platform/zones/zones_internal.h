#pragma once
#ifndef CATA_SRC_SCRIPTING_LUA_PLATFORM_ZONES_ZONES_INTERNAL_H
#define CATA_SRC_SCRIPTING_LUA_PLATFORM_ZONES_ZONES_INTERNAL_H

#include <algorithm> // IWYU pragma: export
#include <cstddef> // IWYU pragma: export
#include <cstdint> // IWYU pragma: export
#include <memory> // IWYU pragma: export
#include <optional> // IWYU pragma: export
#include <stdexcept> // IWYU pragma: export
#include <string> // IWYU pragma: export
#include <utility> // IWYU pragma: export
#include <vector> // IWYU pragma: export

#include "domains/systems/coordinates.h" // IWYU pragma: export
#include "domains/systems/type_id.h" // IWYU pragma: export
#include "scripting/lua_platform/lua_platform_bindings_coords.h" // IWYU pragma: export
#include "scripting/lua_platform/lua_platform_handle.h" // IWYU pragma: export
#include "scripting/lua_platform/lua_platform_sol.h" // IWYU pragma: export

class zone_data;
class zone_type;

namespace ccb::sim
{
class WorldRuntime;
} // namespace ccb::sim

namespace cata::lua_platform
{
class game_handle_runtime;
class script_game_id;
class script_tripoint_coord;
namespace zones_detail
{
#if CATA_ENABLE_LUA_PLATFORM
constexpr int default_definition_limit = 64;

constexpr int maximum_definition_limit = 256;

constexpr int maximum_definition_offset = 1000000;

constexpr int default_zone_limit = 64;

constexpr int maximum_zone_limit = 256;

constexpr int maximum_zone_offset = 1000000;

constexpr std::size_t maximum_query_bytes = 128;

constexpr std::size_t maximum_nested_values = 128;

constexpr std::size_t maximum_zone_name_bytes = 55;

constexpr std::int64_t maximum_zone_axis_length = 256;

constexpr std::int64_t maximum_zone_volume = 65536;

struct script_zone_token {
    game_handle_runtime runtime;
    std::size_t world_generation = 0;
    std::string faction;
    std::string type;
    std::string name;
    tripoint_abs_ms start = tripoint_abs_ms::zero;
    tripoint_abs_ms end = tripoint_abs_ms::zero;
    tripoint_rel_ms personal_start = tripoint_rel_ms::zero;
    tripoint_rel_ms personal_end = tripoint_rel_ms::zero;
    bool personal = false;
    bool vehicle = false;
    std::weak_ptr<const void> lifetime_identity;
};

template<typename Point>
std::pair<Point, Point> normalize_zone_bounds(
    const Point &first, const Point &second,
    const std::string &api_name )
{
    if( first.z() != second.z() ) {
        throw std::invalid_argument(
            api_name +
            " zone corners must use the same z-level" );
    }
    const Point start(
        std::min( first.x(), second.x() ),
        std::min( first.y(), second.y() ),
        first.z() );
    const Point end(
        std::max( first.x(), second.x() ),
        std::max( first.y(), second.y() ),
        first.z() );
    const std::int64_t width =
        static_cast<std::int64_t>(
            end.x() ) -
        static_cast<std::int64_t>(
            start.x() ) + 1;
    const std::int64_t height =
        static_cast<std::int64_t>(
            end.y() ) -
        static_cast<std::int64_t>(
            start.y() ) + 1;
    if( width > maximum_zone_axis_length ||
        height > maximum_zone_axis_length ) {
        throw std::invalid_argument(
            api_name +
            " zone axes cannot exceed 256 map squares" );
    }
    if( width > maximum_zone_volume /
        height ) {
        throw std::invalid_argument(
            api_name +
            " zone cannot exceed 65536 map squares" );
    }
    return { start, end };
}

struct definition_options {
    int offset = 0;
    int limit = default_definition_limit;
    std::string query;
};

struct zone_list_options {
    int offset = 0;
    int limit = default_zone_limit;
    std::string query;
    faction_id faction =
        faction_id( "your_followers" );
    std::optional<zone_type_id> type;
    std::optional<std::string> kind;
};

struct zone_create_options {
    std::string name;
    std::optional<zone_type_id> type;
    faction_id faction =
        faction_id( "your_followers" );
    std::optional<script_tripoint_coord> start;
    std::optional<script_tripoint_coord> end;
    bool invert = false;
    bool enabled = true;
    std::string kind;
};

struct zone_match {
    zone_data *zone = nullptr;
};

std::string zone_kind( const bool personal, const bool vehicle );
bool valid_zone_kind( const std::string &kind );
bool invalid_native_zone_state( const bool personal, const bool vehicle );
std::string lowercase_ascii( std::string value );
tripoint_abs_ms require_absolute_ms(
    const script_tripoint_coord &position,
    const std::string &api_name );
tripoint_rel_ms require_relative_ms(
    const script_tripoint_coord &position,
    const std::string &api_name );
void validate_zone_name(
    const std::string &name,
    const std::string &api_name );
void require_id_kind(
    const script_game_id &id,
    const std::string &kind,
    const std::string &api_name );
bool token_matches_zone(
    const script_zone_token &token,
    const zone_data &entry );
bool token_owns_zone(
    const script_zone_token &token,
    const zone_data &entry );
zone_data *resolve_zone(
    const script_zone_token &token,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation,
    std::optional<game_handle_error> &error );
script_zone_token make_zone_token(
    zone_data &entry,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation );
definition_options read_definition_options(
    const sol::optional<sol::table> &requested );
sol::table snapshot_zone_type(
    sol::state_view lua,
    const zone_type &definition );
std::vector<const zone_type *>
matching_zone_types(
    const std::string &requested_query );
sol::table list_zone_types(
    sol::this_state lua,
    const sol::optional<sol::table> &requested );
sol::table get_zone_type(
    sol::this_state lua,
    const script_game_id &id );
script_game_id read_table_id(
    const sol::table &table,
    const std::string &key,
    const std::string &kind,
    const std::string &api_name );
zone_list_options read_zone_list_options(
    const sol::optional<sol::table> &requested,
    const std::string &api_name );
bool require_boolean_option(
    const sol::object &value,
    const std::string &api_name,
    const std::string &key );
std::string require_string_option(
    const sol::object &value,
    const std::string &api_name,
    const std::string &key );
script_game_id require_id_option(
    const sol::object &value,
    const std::string &kind,
    const std::string &api_name,
    const std::string &key );
script_tripoint_coord require_coord_option(
    const sol::object &value,
    const std::string &api_name,
    const std::string &key );
zone_create_options read_zone_create_options(
    const sol::table &requested );
sol::table snapshot_option_descriptions(
    sol::state_view lua, const zone_data &entry );
sol::table snapshot_zone(
    sol::state_view lua, zone_data &entry,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation );
sol::table create_zone(
    sol::this_state lua,
    const sol::table &requested,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation );
bool duplicate_zone_exists(
    const ccb::sim::WorldRuntime *world,
    const script_zone_token &identity,
    const zone_data *excluded );
void recache_zone_state(
    const ccb::sim::WorldRuntime *world,
    const bool vehicle );
sol::table rename_zone(
    sol::this_state lua,
    const script_zone_token &token,
    const std::string &requested_name,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation );
sol::table set_zone_enabled(
    sol::this_state lua,
    const script_zone_token &token,
    const bool enabled,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation );
sol::table set_zone_temporary_disabled(
    sol::this_state lua,
    const script_zone_token &token,
    const bool disabled,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation );
sol::table set_zone_position(
    sol::this_state lua,
    const script_zone_token &token,
    const script_tripoint_coord &requested_start,
    const script_tripoint_coord &requested_end,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation );
sol::table remove_zone(
    sol::this_state lua,
    const script_zone_token &token,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation );
std::vector<zone_match> matching_zones(
    const ccb::sim::WorldRuntime *world,
    const zone_list_options &options,
    const std::optional<tripoint_abs_ms> &position );
sol::table list_zone_matches(
    sol::this_state lua,
    const zone_list_options &options,
    const std::optional<tripoint_abs_ms> &position,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation );
sol::table list_zones(
    sol::this_state lua,
    const sol::optional<sol::table> &requested,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation );
sol::table zones_at(
    sol::this_state lua,
    const script_tripoint_coord &position,
    const sol::optional<sol::table> &requested,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation );
sol::table get_zone(
    sol::this_state lua,
    const script_zone_token &token,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation );
sol::table zone_contains(
    sol::this_state lua,
    const script_zone_token &token,
    const script_tripoint_coord &position,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation );
#endif
} // namespace zones_detail
} // namespace cata::lua_platform

#endif // CATA_SRC_SCRIPTING_LUA_PLATFORM_ZONES_ZONES_INTERNAL_H
