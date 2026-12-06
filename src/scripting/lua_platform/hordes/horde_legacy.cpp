#if CATA_ENABLE_LUA_PLATFORM

#include "scripting/lua_platform/lua_platform_hordes.h"

#include "domains/systems/enums.h"
extern "C" {
#include <lua.h>
}
#include "domains/map/map_scale_constants.h"
#include <algorithm>
#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <initializer_list>
#include <iterator>
#include <limits>
#include <map>
#include <memory>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <unordered_set>
#include <utility>
#include <vector>

#include "domains/systems/coordinates.h"
#include "domains/creatures/horde_entity.h"
#include "domains/creatures/horde_map.h"
#include "sim/world/world_runtime.h"
#include "scripting/lua_platform/lua_platform_bindings_coords.h"
#include "scripting/lua_platform/lua_platform_bindings_values.h"
#include "scripting/lua_platform/lua_platform_handle.h"
#include "domains/creatures/mongroup.h"
#include "domains/creatures/monster.h"
#include "domains/creatures/mtype.h"
#include "domains/worldgen/overmap.h"
#include "domains/systems/overmapbuffer.h"
#include "domains/map/point.h"
#include "sim/world/world_runtime.h"
#include "domains/systems/type_id.h"

#include "scripting/lua_platform/hordes/hordes_internal.h"

namespace cata::lua_platform::hordes_detail
{
void read_legacy_setting(
    legacy_settings &settings,
    const std::string &key,
    const sol::object &value,
    const std::string &api_name )
{
    if( key == "population" ) {
        const lua_Integer requested =
            require_integer(
                value, api_name, key );
        if( requested < 0 ||
            requested >
            static_cast<lua_Integer>(
                maximum_legacy_population ) ) {
            throw std::invalid_argument(
                api_name +
                " population must be within 0..1000000" );
        }
        settings.population =
            static_cast<unsigned int>( requested );
    } else if( key == "interest" ) {
        const lua_Integer requested =
            require_integer(
                value, api_name, key );
        if( requested < 15 || requested > 100 ) {
            throw std::invalid_argument(
                api_name +
                " interest must be within 15..100" );
        }
        settings.interest =
            static_cast<int>( requested );
    } else if( key == "dying" ) {
        settings.dying =
            require_boolean(
                value, api_name, key );
    } else if( key == "horde" ) {
        settings.horde =
            require_boolean(
                value, api_name, key );
    } else if( key == "behavior" ) {
        if( !value.is<std::string>() ) {
            throw std::invalid_argument(
                api_name +
                " option 'behavior' must be a string" );
        }
        settings.behavior =
            require_legacy_behavior(
                value.as<std::string>(),
                api_name );
    } else if( key == "target" ||
               key == "nemesis_target" ) {
        if( !value.is<script_tripoint_coord>() ) {
            throw std::invalid_argument(
                std::string( api_name ).append( " option '" ).append(
                    key ).append( "' must be an absolute submap Tripoint" ) );
        }
        const tripoint_abs_sm requested =
            require_absolute_sm(
                value.as<const script_tripoint_coord &>(),
                api_name );
        if( key == "target" ) {
            settings.target = requested;
        } else {
            settings.nemesis_target = requested;
        }
    } else {
        throw std::invalid_argument(
            std::string( api_name ).append( " received unknown option '" ).append( key ).append( "'" ) );
    }
}

legacy_settings read_legacy_settings(
    const sol::table &requested,
    const std::string &api_name )
{
    legacy_settings result;
    for( const auto &entry : requested ) {
        if( entry.first.get_type() != sol::type::string ) {
            throw std::invalid_argument(
                api_name + " option keys must be strings" );
        }
        read_legacy_setting(
            result,
            entry.first.as<std::string>(),
            entry.second,
            api_name );
    }
    return result;
}

void apply_legacy_settings(
    mongroup &group,
    const legacy_settings &settings,
    const std::string &api_name )
{
    if( settings.target &&
        settings.target->z() != group.abs_pos.z() ) {
        throw std::invalid_argument(
            api_name +
            " target must use the group's z-level" );
    }
    if( settings.nemesis_target &&
        settings.nemesis_target->z() !=
        group.abs_pos.z() ) {
        throw std::invalid_argument(
            api_name +
            " nemesis_target must use the group's z-level" );
    }
    if( settings.population ) {
        group.population = *settings.population;
    }
    if( settings.interest ) {
        group.set_interest( *settings.interest );
    }
    if( settings.dying ) {
        group.dying = *settings.dying;
    }
    if( settings.horde ) {
        group.horde = *settings.horde;
    }
    if( settings.behavior ) {
        group.behaviour = *settings.behavior;
    }
    if( settings.target ) {
        group.set_target(
            settings.target->xy() );
    }
    if( settings.nemesis_target ) {
        group.set_nemesis_target(
            settings.nemesis_target->xy() );
    }
}

sol::table spawn_legacy_group(
    sol::this_state lua,
    const sol::table &requested,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation )
{
    constexpr std::string_view api_name =
        "services.hordes.spawn_legacy_group";
    std::optional<std::string> group_id;
    std::optional<tripoint_abs_sm> position;
    legacy_settings settings;
    settings.population = 100;
    settings.horde = true;
    settings.behavior =
        mongroup::horde_behaviour::roam;
    for( const auto &entry : requested ) {
        if( entry.first.get_type() != sol::type::string ) {
            throw std::invalid_argument(
                std::string( api_name ) +
                " option keys must be strings" );
        }
        const std::string key =
            entry.first.as<std::string>();
        if( key == "group" ) {
            if( !entry.second.is<script_game_id>() ) {
                throw std::invalid_argument(
                    std::string( api_name ) +
                    " option 'group' must be GameId<monster_group>" );
            }
            const script_game_id &id =
                entry.second.as<const script_game_id &>();
            if( id.kind() != "monster_group" ||
                !id.is_valid() ) {
                throw std::invalid_argument(
                    std::string( api_name ) +
                    " option 'group' must be a valid GameId<monster_group>" );
            }
            group_id = id.value();
        } else if( key == "position" ) {
            if( !entry.second.is<script_tripoint_coord>() ) {
                throw std::invalid_argument(
                    std::string( api_name ) +
                    " option 'position' must be an absolute submap Tripoint" );
            }
            position = require_absolute_sm(
                           entry.second.as<const script_tripoint_coord &>(),
                           std::string( api_name ) );
        } else {
            read_legacy_setting(
                settings, key, entry.second,
                std::string( api_name ) );
        }
    }
    if( !group_id || !position ) {
        throw std::invalid_argument(
            std::string( api_name ) +
            " requires group and position" );
    }
    sol::state_view state( lua );
    if( !runtime_generation.has_live_owner() ) {
        return make_game_error_result(
        state, game_handle_error{
            "stale_runtime",
            "Legacy horde creation requires an active Lua runtime"
        } );
    }
    if( world_generation == 0 ) {
        return make_game_error_result(
        state, game_handle_error{
            "stale_world",
            "Legacy horde creation requires an active world generation"
        } );
    }
    mongroup created(
        mongroup_id( *group_id ),
        *position,
        settings.population.value_or( 100 ) );
    apply_legacy_settings(
        created, settings,
        std::string( api_name ) );
    const ccb::sim::WorldRuntime *const world = runtime_generation.world_runtime();
    overmapbuffer *const omb = world != nullptr ? world->overmaps() : nullptr;
    mongroup *inserted = omb != nullptr
                         ? omb->add_mongroup_existing(
                             created )
                         : nullptr;
    if( inserted == nullptr ) {
        return make_game_error_result(
        state, game_handle_error{
            "not_found",
            "The target overmap does not already exist"
        } );
    }
    sol::table value = snapshot_legacy_group(
                           state, *inserted,
                           runtime_generation,
                           world_generation );
    value["status"] = "committed";
    return make_game_value_result(
               state,
               sol::make_object(
                   state, std::move( value ) ) );
}

sol::table update_legacy_group(
    sol::this_state lua,
    const legacy_horde_token &token,
    const sol::table &requested,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation )
{
    constexpr std::string_view api_name =
        "services.hordes.update_legacy_group";
    const legacy_settings settings =
        read_legacy_settings(
            requested, std::string( api_name ) );
    sol::state_view state( lua );
    std::optional<game_handle_error> error;
    mongroup *resolved =
        resolve_legacy_token(
            token, runtime_generation,
            world_generation, error );
    if( resolved == nullptr ) {
        return make_game_error_result(
                   state, *error );
    }
    sol::table before = snapshot_legacy_group(
                            state, *resolved,
                            runtime_generation,
                            world_generation );
    apply_legacy_settings(
        *resolved, settings,
        std::string( api_name ) );
    sol::table after = snapshot_legacy_group(
                           state, *resolved,
                           runtime_generation,
                           world_generation );
    sol::table value = state.create_table();
    value["status"] = "committed";
    value["before"] = std::move( before );
    value["after"] = std::move( after );
    return make_game_value_result(
               state,
               sol::make_object(
                   state, std::move( value ) ) );
}

sol::table remove_legacy_group(
    sol::this_state lua,
    const legacy_horde_token &token,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation )
{
    sol::state_view state( lua );
    std::optional<game_handle_error> error;
    mongroup *resolved =
        resolve_legacy_token(
            token, runtime_generation,
            world_generation, error );
    if( resolved == nullptr ) {
        return make_game_error_result(
                   state, *error );
    }
    sol::table value = snapshot_legacy_group(
                           state, *resolved,
                           runtime_generation,
                           world_generation );
    const ccb::sim::WorldRuntime *const world = runtime_generation.world_runtime();
    overmapbuffer *const omb = world != nullptr ? world->overmaps() : nullptr;
    const bool removed = omb != nullptr &&
                         omb->remove_mongroup_existing(
                             token.native_position(), resolved );
    if( !removed ) {
        return make_game_error_result(
        state, game_handle_error{
            "missing_legacy_horde",
            "The legacy monster group disappeared before removal"
        } );
    }
    value["removed"] = true;
    value["status"] = "committed";
    return make_game_value_result(
               state,
               sol::make_object(
                   state, std::move( value ) ) );
}

sol::table horde_summary(
    sol::this_state lua,
    const ccb::sim::WorldRuntime *world,
    const script_tripoint_coord &position )
{
    constexpr std::string_view api_name =
        "services.hordes.summary";
    const tripoint_abs_omt native_position =
        require_absolute_omt(
            position, std::string( api_name ) );
    horde_query_options entity_options;
    const entity_scan entities =
        scan_entities(
            world, native_position, entity_options,
            std::string( api_name ) );
    horde_query_options legacy_options;
    legacy_options.horde_only = true;
    const legacy_scan legacy =
        scan_legacy_groups(
            world, native_position, legacy_options,
            std::string( api_name ) );

    std::size_t active = 0;
    std::size_t idle = 0;
    std::size_t dormant = 0;
    std::size_t immobile = 0;
    for( const entity_match &entry :
         entities.matches ) {
        switch( entry.flavor ) {
            case horde_map_flavors::active:
                ++active;
                break;
            case horde_map_flavors::idle:
                ++idle;
                break;
            case horde_map_flavors::dormant:
                ++dormant;
                break;
            case horde_map_flavors::immobile:
                ++immobile;
                break;
        }
    }
    std::uint64_t legacy_population = 0;
    for( const legacy_match &entry :
         legacy.matches ) {
        legacy_population +=
            entry.group->monsters.empty() ?
            entry.group->population :
            entry.group->monsters.size();
    }
    sol::state_view state( lua );
    sol::table result = state.create_table();
    result["position"] = position;
    result["entities"] =
        entities.matches.size();
    result["active"] = active;
    result["idle"] = idle;
    result["dormant"] = dormant;
    result["immobile"] = immobile;
    result["legacy_hordes"] =
        legacy.matches.size();
    result["legacy_population"] =
        legacy_population;
    result["estimated_size"] =
        legacy_population +
        entities.matches.size();
    result["has_horde"] =
        !entities.matches.empty() ||
        !legacy.matches.empty();
    result["existing_only"] = true;
    return result;
}

sol::table horde_limits( sol::this_state lua )
{
    sol::state_view state( lua );
    sol::table flavors = state.create_table( 4, 0 );
    for( std::size_t index = 0;
         index < individual_horde_flavors.size();
         ++index ) {
        flavors[index + 1] =
            horde_flavor_name(
                individual_horde_flavors[index] );
    }
    sol::table result = state.create_table();
    result["maximum_radius"] =
        maximum_query_radius;
    result["maximum_radius_z"] =
        maximum_query_radius_z;
    result["maximum_limit"] =
        maximum_page_limit;
    result["maximum_offset"] =
        maximum_offset;
    result["maximum_tracking_intensity"] =
        maximum_tracking_intensity;
    result["maximum_signal_power"] =
        maximum_signal_power;
    result["maximum_legacy_population"] =
        maximum_legacy_population;
    result["flavors"] = std::move( flavors );
    result["existing_only"] = true;
    return result;
}

} // namespace cata::lua_platform::hordes_detail

#endif // CATA_ENABLE_LUA_PLATFORM
