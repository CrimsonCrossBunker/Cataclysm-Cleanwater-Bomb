#if CATA_ENABLE_LUA_PLATFORM

#include "scripting/lua_platform/lua_platform_missions.h"

#include "domains/systems/coordinates.h"
#include "domains/dialogue/dialogue_chatbin.h"

extern "C" {
#include <lua.h>
}
#include "domains/map/point.h"
#include "domains/systems/translation.h"
#include <algorithm>
#include <cstddef>
#include <exception>
#include <map>
#include <memory>
#include <optional>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

#include "domains/systems/calendar.h"
#include "domains/character/character.h"
#include "domains/character/character_action_guard.h"
#include "domains/character/character_id.h"
#include "domains/dialogue/dialogue_helpers.h"
#include "scripting/lua_platform/lua_platform_bindings_coords.h"
#include "scripting/lua_platform/lua_platform_bindings_enums.h"
#include "scripting/lua_platform/lua_platform_bindings_values.h"
#include "scripting/lua_platform/lua_platform_handle.h"
#include "domains/map/map_scale_constants.h"
#include "domains/missions/mission.h"
#include "domains/missions/mission_dialogue.h"
#include "domains/systems/type_id.h"

#include "scripting/lua_platform/missions/missions_internal.h"
#include "sim/world/world_runtime.h"
#include "domains/character/char_progression_social_ops.h"

namespace cata::lua_platform::missions_detail
{
namespace
{
struct instance_options {
    std::size_t offset = 0;
    int limit = default_instance_limit;
    std::string status = "all";
};

bool valid_status( const std::string &status )
{
    return status == "all" ||
           status == "reserved" ||
           status == "active" ||
           status == "success" ||
           status == "failure";
}

instance_options read_instance_options(
    const sol::optional<sol::table> &requested )
{
    instance_options result;
    if( !requested ) {
        return result;
    }
    for( const auto &entry : *requested ) {
        const sol::object key_object = entry.first;
        if( key_object.get_type() != sol::type::string ) {
            throw std::invalid_argument(
                "services.missions.list option keys must be strings" );
        }
        const std::string key = key_object.as<std::string>();
        const sol::object value = entry.second;
        if( key == "offset" || key == "limit" ) {
            if( !value.is<lua_Integer>() ) {
                throw std::invalid_argument(
                    "services.missions.list pagination options must be integers" );
            }
            const lua_Integer number =
                value.as<lua_Integer>();
            if( number < 0 ) {
                throw std::invalid_argument(
                    "services.missions.list pagination options cannot be negative" );
            }
            if( key == "offset" ) {
                result.offset = static_cast<std::size_t>(
                                    std::min<lua_Integer>(
                                        number, maximum_offset ) );
            } else {
                result.limit = static_cast<int>(
                                   std::min<lua_Integer>(
                                       number,
                                       maximum_instance_limit ) );
            }
        } else if( key == "status" ) {
            if( value.get_type() != sol::type::string ) {
                throw std::invalid_argument(
                    "services.missions.list filters must be strings" );
            }
            result.status = value.as<std::string>();
            if( !valid_status( result.status ) ) {
                throw std::invalid_argument(
                    "services.missions.list received an unknown status" );
            }
        } else {
            throw std::invalid_argument(
                "services.missions.list received unknown option '" +
                key + "'" );
        }
    }
    return result;
}

page_options read_active_instance_options(
    const sol::optional<sol::table> &requested )
{
    page_options result;
    result.limit = default_instance_limit;
    if( !requested ) {
        return result;
    }
    for( const auto &entry : *requested ) {
        const sol::object key_object = entry.first;
        if( key_object.get_type() != sol::type::string ) {
            throw std::invalid_argument(
                "services.missions.active option keys must be strings" );
        }
        const std::string key = key_object.as<std::string>();
        const sol::object value = entry.second;
        if( !value.is<lua_Integer>() ) {
            throw std::invalid_argument(
                "services.missions.active pagination options must be integers" );
        }
        const lua_Integer number = value.as<lua_Integer>();
        if( number < 0 ) {
            throw std::invalid_argument(
                "services.missions.active pagination options cannot be negative" );
        }
        if( key == "offset" ) {
            if( number > static_cast<lua_Integer>( maximum_offset ) ) {
                throw std::invalid_argument(
                    "services.missions.active offset exceeds its bounded range" );
            }
            result.offset = static_cast<std::size_t>( number );
        } else if( key == "limit" ) {
            if( number == 0 ) {
                throw std::invalid_argument(
                    "services.missions.active limit must be positive" );
            }
            result.limit = static_cast<int>(
                               std::min<lua_Integer>(
                                   number,
                                   maximum_instance_limit ) );
        } else {
            throw std::invalid_argument(
                "services.missions.active received unknown option '" +
                key + "'" );
        }
    }
    return result;
}

mission_origin require_origin(
    const script_enum_value &origin,
    const std::string &api_name )
{
    if( origin.kind() != "MissionOrigin" ||
        origin.ordinal() >=
        static_cast<std::size_t>( mission_origin::NUM_ORIGIN ) ) {
        throw std::invalid_argument(
            api_name + " requires GameEnum<MissionOrigin>" );
    }
    return static_cast<mission_origin>(
               origin.ordinal() );
}

tripoint_abs_omt require_absolute_omt(
    const script_tripoint_coord &position,
    const std::string &api_name )
{
    if( position.native_origin() != coords::origin::abs ||
        position.native_scale() !=
        coords::scale::overmap_terrain ) {
        throw std::invalid_argument(
            api_name +
            " requires an absolute overmap-terrain Tripoint" );
    }
    return tripoint_abs_omt( position.to_native() );
}

} // namespace

character_id requested_npc_id(
    const sol::optional<int> &requested )
{
    if( !requested ) {
        return character_id();
    }
    if( *requested < -1 ) {
        throw std::invalid_argument(
            "mission npc_id cannot be less than -1" );
    }
    return character_id( *requested );
}


sol::table active_instances(
    sol::this_state lua,
    const game_handle &owner_handle,
    const sol::optional<sol::table> &requested_options,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation )
{
    const page_options options =
        read_active_instance_options( requested_options );
    sol::state_view state( lua );
    std::optional<game_handle_error> error;
    Character *owner = resolve_exact_character(
                           owner_handle, runtime_generation,
                           world_generation, error );
    if( owner == nullptr ) {
        return make_game_error_result( state, *error );
    }

    // Native dialogue effects iterate this vector directly. Preserve its
    // order so callers can reproduce first-match behavior even when mission
    // UIDs have a different ordering.
    const std::vector<mission *> entries =
        owner->get_active_missions();
    const std::size_t offset = std::min(
                                   options.offset, entries.size() );
    const std::size_t returned = std::min(
                                     entries.size() - offset,
                                     static_cast<std::size_t>(
                                         options.limit ) );
    sol::table items = state.create_table(
                           static_cast<int>( returned ), 0 );
    for( std::size_t index = 0; index < returned; ++index ) {
        items[index + 1] = snapshot_instance(
                               state,
                               *entries[offset + index],
                               runtime_generation,
                               world_generation,
                               owner->getID() );
    }
    sol::table result = state.create_table();
    result["items"] = std::move( items );
    result["total"] = entries.size();
    result["offset"] = offset;
    result["limit"] = options.limit;
    result["returned"] = returned;
    result["has_more"] =
        offset + returned < entries.size();
    result["owner"] = owner_handle;
    return result;
}

sol::table list_instances(
    sol::this_state lua,
    const game_handle &owner_handle,
    const sol::optional<sol::table> &requested_options,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation )
{
    const instance_options options =
        read_instance_options( requested_options );
    sol::state_view state( lua );
    std::optional<game_handle_error> error;
    Character *owner = resolve_exact_avatar(
                           owner_handle, runtime_generation,
                           world_generation, error );
    if( owner == nullptr ) {
        return make_game_error_result( state, *error );
    }
    ccb::sim::WorldRuntime *const world = runtime_generation.world_runtime();
    if( world == nullptr || world->missions() == nullptr ) {
        return make_game_error_result( state, {
            "unavailable", "Mission store is unavailable without an active world"
        } );
    }
    std::vector<mission *> entries =
        world->missions()->get_all_active();
    entries.erase(
        std::remove_if(
            entries.begin(), entries.end(),
    [&options, owner]( const mission * entry ) {
        if( entry == nullptr ) {
            return true;
        }
        if( entry->get_assigned_player_id() != owner->getID() ) {
            return true;
        }
        return options.status != "all" &&
               mission_status_name( *entry ) !=
               options.status;
    } ),
    entries.end() );
    std::sort(
        entries.begin(), entries.end(),
    []( const mission * lhs, const mission * rhs ) {
        return lhs->get_id() < rhs->get_id();
    } );
    const std::size_t offset = std::min(
                                   options.offset, entries.size() );
    const std::size_t returned = std::min(
                                     entries.size() - offset,
                                     static_cast<std::size_t>(
                                         options.limit ) );
    sol::table items = state.create_table(
                           static_cast<int>( returned ), 0 );
    for( std::size_t index = 0; index < returned; ++index ) {
        items[index + 1] = snapshot_instance(
                               state,
                               *entries[offset + index],
                               runtime_generation,
                               world_generation,
                               owner->getID() );
    }
    sol::table result = state.create_table();
    result["items"] = std::move( items );
    result["total"] = entries.size();
    result["offset"] = offset;
    result["limit"] = options.limit;
    result["returned"] = returned;
    result["has_more"] =
        offset + returned < entries.size();
    result["owner"] = owner_handle;
    result["status"] = options.status;
    return result;
}

sol::table get_instance(
    sol::this_state lua, const mission_token &token,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation )
{
    sol::state_view state( lua );
    std::optional<game_handle_error> error;
    mission *entry = resolve_mission(
                         token, runtime_generation,
                         world_generation, error );
    if( entry == nullptr ) {
        return make_game_error_result( state, *error );
    }
    sol::table value = snapshot_instance(
                           state, *entry,
                           runtime_generation,
                           world_generation );
    return make_game_value_result(
               state,
               sol::make_object( state, std::move( value ) ) );
}

sol::table selected_instance(
    sol::this_state lua,
    const game_handle &owner_handle,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation )
{
    sol::state_view state( lua );
    std::optional<game_handle_error> error;
    Character *owner = resolve_exact_avatar(
                           owner_handle, runtime_generation,
                           world_generation, error );
    if( owner == nullptr ) {
        return make_game_error_result( state, *error );
    }
    mission *entry = ccb::domains::character::get_active_mission( *owner );
    if( entry == nullptr ) {
        return make_game_error_result(
        state, game_handle_error{
            "not_found", "The Character has no selected mission"
        } );
    }
    sol::table value = snapshot_instance(
                           state, *entry,
                           runtime_generation,
                           world_generation,
                           owner->getID() );
    return make_game_value_result(
               state,
               sol::make_object( state, std::move( value ) ) );
}

sol::table has_active_instance(
    sol::this_state lua, const game_handle &owner_handle,
    const script_game_id &requested_id,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation )
{
    require_mission_id(
        requested_id, "services.missions.has_active" );
    const mission_type_id requested_type(
        requested_id.value() );
    sol::state_view state( lua );
    std::optional<game_handle_error> error;
    Character *owner = resolve_exact_character(
                           owner_handle, runtime_generation,
                           world_generation, error );
    if( owner == nullptr ) {
        return make_game_error_result( state, *error );
    }
    for( mission *entry : owner->get_active_missions() ) {
        if( mission_dialogue::is_live_mission( entry ) &&
            entry->get_assigned_player_id() == owner->getID() &&
            entry->mission_id() == requested_type ) {
            return make_game_value_result(
                       state,
                       sol::make_object( state, true ) );
        }
    }
    return make_game_value_result(
               state,
               sol::make_object( state, false ) );
}

sol::table random_definition(
    sol::this_state lua, const script_enum_value &origin,
    const script_tripoint_coord &position )
{
    const mission_origin native_origin =
        require_origin(
            origin, "services.missions.random_definition" );
    const tripoint_abs_omt native_position =
        require_absolute_omt(
            position, "services.missions.random_definition" );
    sol::state_view state( lua );
    const mission_type_id id =
        mission_type::get_random_id(
            native_origin, native_position );
    if( id.is_null() ) {
        return make_game_error_result(
        state, game_handle_error{
            "not_found",
            "No mission definition matched the requested origin and position"
        } );
    }
    return make_game_value_result(
               state,
               sol::make_object(
                   state,
                   script_game_id(
                       "mission", id.str() ) ) );
}

sol::table reserve_instance(
    sol::this_state lua, const script_game_id &requested_id,
    const sol::optional<int> &npc_id,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation )
{
    require_mission_id(
        requested_id, "services.missions.reserve" );
    sol::state_view state( lua );
    ccb::sim::WorldRuntime *const world = runtime_generation.world_runtime();
    if( world == nullptr || world->missions() == nullptr ) {
        return make_game_error_result( state, {
            "unavailable", "Mission store is unavailable without an active world"
        } );
    }
    mission *entry = world->missions()->reserve_new(
                         mission_type_id(
                             requested_id.value() ),
                         requested_npc_id( npc_id ) );
    if( entry == nullptr ) {
        return make_game_error_result(
        state, game_handle_error{
            "rejected",
            "The engine rejected the mission reservation"
        } );
    }
    sol::table value = snapshot_instance(
                           state, *entry,
                           runtime_generation,
                           world_generation );
    return make_game_value_result(
               state,
               sol::make_object( state, std::move( value ) ) );
}

sol::table reserve_random_instance(
    sol::this_state lua, const script_enum_value &origin,
    const script_tripoint_coord &position,
    const sol::optional<int> &npc_id,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation )
{
    const mission_origin native_origin =
        require_origin(
            origin, "services.missions.reserve_random" );
    const tripoint_abs_omt native_position =
        require_absolute_omt(
            position, "services.missions.reserve_random" );
    sol::state_view state( lua );
    ccb::sim::WorldRuntime *const world = runtime_generation.world_runtime();
    if( world == nullptr || world->missions() == nullptr ) {
        return make_game_error_result( state, {
            "unavailable", "Mission store is unavailable without an active world"
        } );
    }
    mission *entry = world->missions()->reserve_random(
                         native_origin, native_position,
                         requested_npc_id( npc_id ) );
    if( entry == nullptr ) {
        return make_game_error_result(
        state, game_handle_error{
            "not_found",
            "No mission could be reserved for the requested origin and position"
        } );
    }
    sol::table value = snapshot_instance(
                           state, *entry,
                           runtime_generation,
                           world_generation );
    return make_game_value_result(
               state,
               sol::make_object( state, std::move( value ) ) );
}

sol::table assign_instance(
    sol::this_state lua, const game_handle &owner_handle,
    const mission_token &token,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation )
{
    sol::state_view state( lua );
    std::optional<game_handle_error> error;
    Character *owner = resolve_exact_character(
                           owner_handle, runtime_generation,
                           world_generation, error );
    if( owner == nullptr ) {
        return make_game_error_result( state, *error );
    }
    const character_action_guard owner_guard( *owner );
    if( !owner_guard ) {
        return make_game_error_result( state, {
            "invalid_owner", "The Character cannot accept a mission"
        } );
    }
    mission *entry = resolve_mission(
                         token, runtime_generation,
                         world_generation, error );
    if( entry == nullptr ) {
        return make_game_error_result( state, *error );
    }
    if( entry->is_assigned() ) {
        return make_game_error_result(
        state, game_handle_error{
            "already_assigned",
            "The mission is already assigned"
        } );
    }
    const character_id owner_id = owner->getID();
    entry->assign( *owner );
    if( !owner_guard ) {
        return make_game_error_result( state, {
            "invalid_owner", "The Character became unavailable during mission assignment"
        } );
    }
    entry = resolve_mission( token, runtime_generation, world_generation, error );
    if( entry == nullptr ) {
        return make_game_error_result( state, *error );
    }
    if( entry->get_assigned_player_id() != owner_id ) {
        return make_game_error_result(
        state, game_handle_error{
            "rejected",
            "The engine rejected mission assignment"
        } );
    }
    sol::table value = snapshot_instance(
                           state, *entry,
                           runtime_generation,
                           world_generation,
                           owner_id );
    return make_game_value_result(
               state,
               sol::make_object( state, std::move( value ) ) );
}

sol::table set_instance_deadline(
    sol::this_state lua, const mission_token &token,
    const sol::optional<script_time_point> &deadline,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation )
{
    sol::state_view state( lua );
    std::optional<game_handle_error> error;
    mission *entry = resolve_mission(
                         token, runtime_generation,
                         world_generation, error );
    if( entry == nullptr ) {
        return make_game_error_result( state, *error );
    }
    sol::table before = snapshot_instance(
                            state, *entry,
                            runtime_generation,
                            world_generation );
    entry->set_deadline(
        deadline ? deadline->to_native() : calendar::turn_zero );
    sol::table value = state.create_table();
    value["before"] = std::move( before );
    value["after"] = snapshot_instance(
                         state, *entry,
                         runtime_generation,
                         world_generation );
    value["cleared"] = !deadline.has_value();
    return make_game_value_result(
               state,
               sol::make_object( state, std::move( value ) ) );
}

bool assigned_to_owner( const mission &entry, const Character &owner )
{
    return entry.get_assigned_player_id() ==
           owner.getID();
}

sol::table set_instance_target(
    sol::this_state lua, const game_handle &owner_handle,
    const mission_token &token, const script_tripoint_coord &position,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation )
{
    const tripoint_abs_omt target = require_absolute_omt(
                                        position, "services.missions.set_target" );
    sol::state_view state( lua );
    if( target.is_invalid() || target.z() < -OVERMAP_DEPTH || target.z() > OVERMAP_HEIGHT ) {
        return make_game_error_result( state, {
            "invalid_target",
            "The mission target is outside the native overmap coordinate range"
        } );
    }
    std::optional<game_handle_error> error;
    Character *owner = resolve_exact_character(
                           owner_handle, runtime_generation, world_generation, error );
    if( owner == nullptr ) {
        return make_game_error_result( state, *error );
    }
    mission *entry = resolve_mission( token, runtime_generation, world_generation, error );
    if( entry == nullptr ) {
        return make_game_error_result( state, *error );
    }
    if( !assigned_to_owner( *entry, *owner ) || !entry->in_progress() ) {
        return make_game_error_result( state, {
            "not_active",
            "Only a mission active for the supplied Character can change target"
        } );
    }
    entry->set_target( target );
    return make_game_value_result( state, sol::make_object( state, position ) );
}

sol::table select_instance(
    sol::this_state lua, const game_handle &owner_handle,
    const mission_token &token,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation )
{
    sol::state_view state( lua );
    std::optional<game_handle_error> error;
    Character *owner = resolve_exact_avatar(
                           owner_handle, runtime_generation,
                           world_generation, error );
    if( owner == nullptr ) {
        return make_game_error_result( state, *error );
    }
    mission *entry = resolve_mission(
                         token, runtime_generation,
                         world_generation, error );
    if( entry == nullptr ) {
        return make_game_error_result( state, *error );
    }
    if( !assigned_to_owner( *entry, *owner ) ||
        !entry->in_progress() ) {
        return make_game_error_result(
        state, game_handle_error{
            "not_active",
            "Only an active avatar mission can be selected"
        } );
    }
    owner->set_active_mission( *entry );
    sol::table value = snapshot_instance(
                           state, *entry,
                           runtime_generation,
                           world_generation,
                           owner->getID() );
    return make_game_value_result(
               state,
               sol::make_object( state, std::move( value ) ) );
}


} // namespace cata::lua_platform::missions_detail

#endif // CATA_ENABLE_LUA_PLATFORM
