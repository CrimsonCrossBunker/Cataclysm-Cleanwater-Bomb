#pragma once
#ifndef CATA_SRC_SCRIPTING_LUA_PLATFORM_MAPGEN_MAPGEN_INTERNAL_H
#define CATA_SRC_SCRIPTING_LUA_PLATFORM_MAPGEN_MAPGEN_INTERNAL_H

#include <array> // IWYU pragma: export
#include <cstddef> // IWYU pragma: export
#include <cstdint> // IWYU pragma: export
#include <optional> // IWYU pragma: export
#include <stdexcept> // IWYU pragma: export
#include <string> // IWYU pragma: export
#include <string_view> // IWYU pragma: export
#include <utility> // IWYU pragma: export
#include <vector> // IWYU pragma: export

#include "domains/map/clzones.h" // IWYU pragma: export
#include "domains/systems/coordinates.h" // IWYU pragma: export
#include "domains/worldgen/mapgen.h" // IWYU pragma: export
#include "domains/worldgen/mapgen_functions.h" // IWYU pragma: export
#include "scripting/lua_platform/lua_platform_sol.h" // IWYU pragma: export
#include "domains/map/map_scale_constants.h" // IWYU pragma: export
#include "domains/systems/memory_fast.h" // IWYU pragma: export
#include "domains/map/point.h" // IWYU pragma: export
#include "domains/systems/type_id.h" // IWYU pragma: export
#include "scripting/lua_platform/lua_platform_mapgen.h" // IWYU pragma: export

class mapgendata;

namespace cata::lua_platform
{
class mapgen_update_token;
class overmap_tile_token;
class script_game_id;
class script_tripoint_coord;
class script_mapgen_context;

struct script_mapgen_context::context_state {
    struct deferred_npc {
        tripoint_bub_ms position;
        npc_template_id type;
        std::string unique_id;
    };
    struct deferred_zone {
        tripoint_abs_ms start;
        tripoint_abs_ms end;
        zone_type_id type;
        faction_id faction;
        std::string name;
        shared_ptr_fast<zone_options> options;
    };
    mapgendata *data = nullptr;
    bool allow_write = false;
    std::string platform_mod_id;
    std::uint64_t random_state = 0;
    std::size_t operations = 0;
    std::vector<deferred_npc> npcs;
    std::vector<deferred_zone> zones;
    bool published = false;
    bool publication_succeeded = true;
};

namespace mapgen_detail
{
#if CATA_ENABLE_LUA_PLATFORM
int patch_integer( const sol::object &value, int min, int max, std::string_view field );

struct mapgen_apply_options {
    bool mirror_horizontal = false;
    bool mirror_vertical = false;
    bool cancel_on_collision = true;
    int rotation = 0;
};

template<typename Id>
Id patch_placement_id( const sol::object &entry )
{
    if( entry.get_type() != sol::type::string ) {
        throw std::invalid_argument( "Mapgen patch placement ids must be strings" );
    }
    Id id( entry.as<std::string>() );
    if( id.is_empty() || ( !id.is_null() && !id.is_valid() ) ) {
        throw std::invalid_argument( "Mapgen patch references unknown placement id '" + id.str() + "'" );
    }
    return id;
}

template<typename Id>
std::vector<std::pair<Id, int>> patch_choices( const sol::table &entries )
{
    std::vector<std::pair<Id, int>> choices;
    const std::size_t count = entries.size();
    if( count == 0 ) {
        throw std::invalid_argument( "Mapgen patch choices must contain at least one id" );
    }
    choices.reserve( count );
    for( std::size_t index = 1; index <= count; ++index ) {
        const sol::object value = entries.raw_get<sol::object>( index );
        if( value.get_type() == sol::type::table ) {
            const sol::table weighted = value.as<sol::table>();
            if( weighted.size() != 2 ) {
                throw std::invalid_argument( "Weighted mapgen choices require an id and weight" );
            }
            choices.emplace_back( patch_placement_id<Id>( weighted.raw_get<sol::object>( 1 ) ),
                                  patch_integer( weighted.raw_get<sol::object>( 2 ), 1,
                                                 std::numeric_limits<int>::max(), "choice weight" ) );
        } else {
            choices.emplace_back( patch_placement_id<Id>( value ), 1 );
        }
    }
    return choices;
}

template<typename Id, typename Apply>
void add_patch_tile( const sol::object &entry, const Apply &apply )
{
    if( entry.get_type() == sol::type::table ) {
        apply( patch_choices<Id>( entry.as<sol::table>() ) );
    } else {
        apply( patch_placement_id<Id>( entry ) );
    }
}

constexpr std::int64_t minimum_direction_factor = -1000000;

constexpr std::int64_t maximum_direction_factor = 1000000;

constexpr int minimum_random_integer = -1000000000;

constexpr int maximum_random_integer = 1000000000;

constexpr std::array<std::string_view, 4> rotation_suffixes = {
    "_north", "_east", "_south", "_west"
};

static_assert( script_mapgen_context::map_width == SEEX * 2 );

static_assert( script_mapgen_context::map_height == SEEY * 2 );

template<typename State>
tripoint_bub_ms bounded_position(
    State &state, const point &position )
{
    if( position.x < 0 || position.x >= script_mapgen_context::map_width ||
        position.y < 0 || position.y >= script_mapgen_context::map_height ) {
        throw std::out_of_range(
            "Lua mapgen coordinates must stay within the current "
            "24x24 OMT" );
    }
    const tripoint_bub_ms result( tripoint( position, state.data->zlevel() ) );
    if( !state.data->m.inbounds( result ) ) {
        throw std::out_of_range(
            "Lua mapgen coordinate is outside the bound map" );
    }
    return result;
}


void require_native_mapgen_target_range(
    const tripoint_abs_omt &target, const std::string_view api_name );
std::optional<game_handle_error> read_mapgen_apply_options(
    const sol::optional<sol::object> &requested,
    mapgen_apply_options &result );
bool mapgen_transaction_has_footprint(
    const platform_mapgen_transaction_footprint &footprint );
sol::table mapgen_transaction_footprint_value(
    sol::state_view state,
    const platform_mapgen_transaction_footprint &footprint );
const char *mapgen_transaction_state_name(
    const platform_mapgen_transaction_state state );
sol::table mapgen_transaction_value(
    sol::state_view state,
    const overmap_tile_token &target,
    const mapgen_update_token &update,
    const platform_mapgen_transaction_report &report );
sol::table mapgen_transaction_error(
    const sol::state_view &state,
    const overmap_tile_token &target,
    const mapgen_update_token &update,
    const platform_mapgen_transaction_report &report );
sol::table apply_mapgen_update(
    sol::this_state lua,
    const sol::object &requested_target,
    const sol::object &requested_update,
    const sol::optional<sol::object> &requested_options,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation,
    const std::function<void()> &require_write );
jmapgen_int patch_range( const sol::object &value, int min, int max, std::string_view field );
jmapgen_place patch_at( const sol::object &x, const sol::object &y );
jmapgen_int patch_stamp_height( const sol::object &value );
void add_patch_monster_group( mapgen_patch &patch, std::string group,
                              const sol::object &x, const sol::object &y,
                              const sol::optional<sol::table> &options );
sol::table run_mapgen_update(
    sol::this_state lua,
    const sol::object &requested_target,
    const sol::object &requested_update,
    const sol::optional<sol::object> &requested_options,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation,
    const std::function<void()> &require_write );
sol::table schedule_mapgen_update(
    sol::this_state lua,
    const sol::object &requested_target,
    const sol::object &requested_update,
    const script_time_duration &requested_delay,
    const sol::optional<std::string> &requested_key,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation,
    const std::function<void()> &require_write );
void require_id_kind( const script_game_id &id, const std::string_view kind,
                      const std::string_view api_name );
void require_mapgen_id( const std::string_view id, const std::string_view api_name );
void require_rectangle( const point &from, const point &to,
                        const std::string_view api_name );
script_game_id overmap_terrain_id( const oter_id &id );
#endif
} // namespace mapgen_detail
} // namespace cata::lua_platform

#endif // CATA_SRC_SCRIPTING_LUA_PLATFORM_MAPGEN_MAPGEN_INTERNAL_H
