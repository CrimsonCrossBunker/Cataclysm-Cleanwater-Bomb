#include "scripting/lua_platform/npcs/npcs_internal.h"
#include "sim/world/world_runtime.h"
#include "domains/npc/npc.h"

#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM

namespace cata::lua_platform::npcs_detail
{

namespace
{

overmapbuffer &actor_overmaps( const Character &who )
{
    if( who.world() && who.world()->overmaps() ) {
        return *who.world()->overmaps();
    }
    throw std::runtime_error( "services.npcs requires an active overmap buffer" );
}

tripoint_abs_omt require_npc_goal_position(
    const script_tripoint_coord &requested,
    const std::string_view api_name )
{
    if( requested.native_origin() != coords::origin::abs ||
        requested.native_scale() != coords::scale::overmap_terrain ) {
        throw std::invalid_argument(
            std::string( api_name ) +
            " requires an absolute overmap-terrain Tripoint" );
    }
    const tripoint_abs_omt result( requested.to_native() );
    if( result.z() < -OVERMAP_DEPTH || result.z() > OVERMAP_HEIGHT ) {
        throw std::invalid_argument(
            std::string( api_name ) + " z level is outside world bounds" );
    }
    return result;
}

tripoint_abs_ms require_npc_guard_position(
    const script_tripoint_coord &requested,
    const std::string_view api_name )
{
    if( requested.native_origin() != coords::origin::abs ||
        requested.native_scale() != coords::scale::map_square ) {
        throw std::invalid_argument(
            std::string( api_name ) +
            " requires an absolute map-square Tripoint" );
    }
    const tripoint_abs_ms result( requested.to_native() );
    if( result.z() < -OVERMAP_DEPTH || result.z() > OVERMAP_HEIGHT ) {
        throw std::invalid_argument(
            std::string( api_name ) + " z level is outside world bounds" );
    }
    return result;
}

sol::table plan_npc_travel(
    sol::this_state lua, const game_handle &handle,
    const script_tripoint_coord &requested_goal,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation )
{
    constexpr std::string_view api_name = "services.npcs.plan_travel";
    const tripoint_abs_omt destination = require_npc_goal_position(
            requested_goal, api_name );
    sol::state_view state( lua );
    std::optional<game_handle_error> error;
    const npc *entry = resolve_exact_npc(
                           handle, runtime_generation,
                           world_generation, error );
    if( entry == nullptr ) {
        return make_game_error_result( state, *error );
    }
    sol::table value = state.create_table();
    value["origin"] = script_tripoint_coord::from_native(
                          coords::origin::abs,
                          coords::scale::overmap_terrain,
                          entry->pos_abs_omt().raw() );
    value["destination"] = requested_goal;
    if( destination == tripoint_abs_omt::zero || destination.is_invalid() ) {
        value["reachable"] = false;
        value["reason"] = "invalid_target";
        value["path_length"] = 0;
        value["eta"] = script_time_duration::from_native( 0_turns );
        value["eta_min"] = script_time_duration::from_native( 0_turns );
        value["eta_max"] = script_time_duration::from_native( 0_turns );
        return make_game_value_result(
                   state, sol::make_object( state, std::move( value ) ) );
    }
    const auto path = actor_overmaps( *entry ).get_travel_path(
                          entry->pos_abs_omt(), destination,
                          overmap_path_params::for_npc() ).points;
    if( path.empty() ) {
        value["reachable"] = false;
        value["reason"] = "unreachable";
        value["path_length"] = 0;
        value["eta"] = script_time_duration::from_native( 0_turns );
        value["eta_min"] = script_time_duration::from_native( 0_turns );
        value["eta_max"] = script_time_duration::from_native( 0_turns );
        return make_game_value_result(
                   state, sol::make_object( state, std::move( value ) ) );
    }
    const int tiles = static_cast<int>(
                          std::min<std::size_t>(
                              path.size(),
                              static_cast<std::size_t>(
                                  std::numeric_limits<int>::max() ) ) );
    const time_duration eta = time_between_npc_OM_moves * tiles;
    value["reachable"] = true;
    value["reason"] = sol::nil;
    value["path_length"] = path.size();
    value["eta"] = script_time_duration::from_native( eta );
    value["eta_min"] = script_time_duration::from_native( eta * 0.8 );
    value["eta_max"] = script_time_duration::from_native( eta * 1.2 );
    return make_game_value_result(
               state, sol::make_object( state, std::move( value ) ) );
}

struct npc_destination_entry {
    std::string id;
    std::string kind;
    std::string label;
    tripoint_abs_omt position;
};

sol::table list_npc_destinations(
    sol::this_state lua, const game_handle &handle,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation )
{
    sol::state_view state( lua );
    std::optional<game_handle_error> error;
    const npc *entry = resolve_exact_npc(
                           handle, runtime_generation,
                           world_generation, error );
    if( entry == nullptr ) {
        return make_game_error_result( state, *error );
    }

    const ccb::sim::WorldRuntime *const world =
        entry->world() != nullptr ? entry->world() : runtime_generation.world_runtime();
    if( world == nullptr || world->primary_character() == nullptr ) {
        throw std::runtime_error( "services.npcs requires an active world runtime" );
    }
    const Character &player = world->player();
    const tripoint_abs_omt npc_position = entry->pos_abs_omt();
    std::vector<npc_destination_entry> destinations;
    destinations.reserve( player.identity().camps.size() + 2 );
    overmapbuffer &omb = actor_overmaps( *entry );

    for( const tripoint_abs_omt &camp_position : player.identity().camps ) {
        if( camp_position == npc_position ||
            omb.seen( camp_position ) == om_vision_level::unseen ) {
            continue;
        }
        const std::optional<basecamp *> camp =
            omb.find_camp( camp_position.xy() );
        if( !camp || *camp == nullptr || !( *camp )->is_valid() ) {
            continue;
        }
        const std::string position_id = camp_position.to_string();
        destinations.push_back( {
            "camp:" + position_id,
            "camp",
            ( *camp )->camp_name(),
            ( *camp )->camp_omt_pos()
        } );
    }

    if( player.pos_abs_omt() != npc_position ) {
        destinations.push_back( {
            "player_current", "player",
            to_translation( "My current location" ).translated(),
            player.pos_abs_omt()
        } );
    }
    if( !player.mind().omt_path.empty() ) {
        destinations.push_back( {
            "player_destination", "player",
            to_translation( "My destination" ).translated(),
            player.mind().omt_path.front()
        } );
    }

    std::sort( destinations.begin(), destinations.end(),
               []( const npc_destination_entry & lhs,
    const npc_destination_entry & rhs ) {
        if( lhs.kind != rhs.kind ) {
            // Protocol tags retain byte order independently of the UI locale.
            // NOLINTNEXTLINE(cata-use-localized-sorting)
            return lhs.kind < rhs.kind;
        }
        // IDs retain byte order independently of the UI locale.
        // NOLINTNEXTLINE(cata-use-localized-sorting)
        return lhs.id < rhs.id;
    } );

    const std::size_t returned = std::min(
                                     destinations.size(), maximum_nested_ids );
    sol::table items = state.create_table(
                           static_cast<int>( returned ), 0 );
    for( std::size_t index = 0; index < returned; ++index ) {
        const npc_destination_entry &destination = destinations[index];
        sol::table value = state.create_table();
        value["id"] = destination.id;
        value["kind"] = destination.kind;
        value["label"] = destination.label;
        value["position"] = script_tripoint_coord::from_native(
                                coords::origin::abs,
                                coords::scale::overmap_terrain,
                                destination.position.raw() );
        items[index + 1] = std::move( value );
    }
    sol::table value = state.create_table();
    value["items"] = std::move( items );
    value["total"] = destinations.size();
    value["returned"] = returned;
    value["truncated"] = returned < destinations.size();
    return make_game_value_result(
               state, sol::make_object( state, std::move( value ) ) );
}

sol::table set_npc_goal(
    sol::this_state lua, const game_handle &handle,
    const script_tripoint_coord &requested_goal,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation )
{
    constexpr std::string_view api_name = "services.npcs.set_goal";
    const tripoint_abs_omt destination = require_npc_goal_position(
            requested_goal, api_name );
    sol::state_view state( lua );
    std::optional<game_handle_error> error;
    npc *entry = resolve_exact_npc(
                     handle, runtime_generation,
                     world_generation, error );
    if( entry == nullptr ) {
        return make_game_error_result( state, *error );
    }
    const auto path = actor_overmaps( *entry ).get_travel_path(
                          entry->pos_abs_omt(), destination,
                          overmap_path_params::for_npc() ).points;
    const bool invalid = destination == tripoint_abs_omt() ||
                         destination.is_invalid() || path.empty();
    if( invalid ) {
        entry->goal = npc::no_goal_point;
        entry->mind().omt_path.clear();
        sol::table value = state.create_table();
        value["accepted"] = false;
        value["changed"] = false;
        value["reason"] = path.empty() ? "unreachable" : "invalid_target";
        value["path_length"] = 0;
        return make_game_value_result(
                   state, sol::make_object( state, std::move( value ) ) );
    }
    const bool changed = entry->goal != destination ||
                         entry->mission != NPC_MISSION_TRAVELLING;
    entry->goal = destination;
    entry->mind().omt_path = path;
    entry->set_mission( NPC_MISSION_TRAVELLING );
    entry->guard_pos = std::nullopt;
    entry->set_attitude( NPCATT_NULL );
    sol::table value = state.create_table();
    value["accepted"] = true;
    value["changed"] = changed;
    value["goal"] = script_tripoint_coord::from_native(
                        coords::origin::abs,
                        coords::scale::overmap_terrain,
                        entry->goal.raw() );
    value["path_length"] = entry->mind().omt_path.size();
    value["mission"] = io::enum_to_string( entry->mission );
    value["attitude"] = npc_attitude_id( entry->get_attitude() );
    return make_game_value_result(
               state, sol::make_object( state, std::move( value ) ) );
}

sol::table set_npc_leading_goal(
    sol::this_state lua, const game_handle &handle,
    const script_tripoint_coord &requested_goal,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation )
{
    constexpr std::string_view api_name =
        "services.npcs.lead_to";
    const tripoint_abs_omt destination =
        require_npc_goal_position( requested_goal, api_name );
    sol::state_view state( lua );
    std::optional<game_handle_error> error;
    npc *entry = resolve_exact_npc(
                     handle, runtime_generation,
                     world_generation, error );
    if( entry == nullptr ) {
        return make_game_error_result( state, *error );
    }
    const tripoint_abs_omt before = entry->goal;
    entry->goal = destination;
    entry->set_attitude( NPCATT_LEAD );
    sol::table value = state.create_table();
    value["changed"] = before != destination;
    value["goal"] = requested_goal;
    value["attitude"] = npc_attitude_id(
                            entry->get_attitude() );
    return make_game_value_result(
               state, sol::make_object( state, std::move( value ) ) );
}

sol::table set_npc_guard_position(
    sol::this_state lua, const game_handle &handle,
    const script_tripoint_coord &requested_position,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation )
{
    constexpr std::string_view api_name = "services.npcs.set_guard_position";
    const tripoint_abs_ms destination = require_npc_guard_position(
                                            requested_position, api_name );
    sol::state_view state( lua );
    std::optional<game_handle_error> error;
    npc *entry = resolve_exact_npc(
                     handle, runtime_generation,
                     world_generation, error );
    if( entry == nullptr ) {
        return make_game_error_result( state, *error );
    }
    const std::optional<tripoint_abs_ms> before = entry->get_guard_post();
    entry->set_guard_pos( destination );
    sol::table value = state.create_table();
    value["changed"] = !before || *before != destination;
    value["position"] = script_tripoint_coord::from_native(
                            coords::origin::abs,
                            coords::scale::map_square,
                            destination.raw() );
    return make_game_value_result(
               state, sol::make_object( state, std::move( value ) ) );
}

void require_companion_role(
    const std::string_view role, const std::string_view api_name,
    const bool allow_empty )
{
    if( ( role.empty() && !allow_empty ) ||
        role.size() > maximum_npc_role_bytes ||
        role.find( '\0' ) != std::string::npos ) {
        throw std::invalid_argument(
            std::string( api_name ) +
            " role must be a bounded non-NUL string" );
    }
}

bool is_native_companion_menu_role( const std::string &role )
{
    static const std::set<std::string> roles = {
        "SCAVENGER",
        "COMMUNE CROPS",
        "FOREMAN",
        "REFUGEE MERCHANT",
        "PLANT FIELD",
        "HARVEST FIELD"
    };
    return roles.count( role ) > 0;
}

sol::table get_npc_companion_state(
    sol::this_state lua, const game_handle &handle,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation )
{
    sol::state_view state( lua );
    std::optional<game_handle_error> error;
    const npc *entry = resolve_exact_npc(
                           handle, runtime_generation,
                           world_generation, error );
    if( entry == nullptr ) {
        return make_game_error_result( state, *error );
    }
    const companion_assignment_snapshot_data snapshot =
        capture_companion_assignment( *entry );
    return make_game_value_result(
               state, sol::make_object(
                   state,
                   snapshot_companion_assignment(
                       state, snapshot ) ) );
}

sol::table set_npc_companion_role(
    sol::this_state lua, const game_handle &handle,
    const std::string &role,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation )
{
    constexpr std::string_view api_name =
        "services.npcs.set_companion_role";
    require_companion_role( role, api_name, true );
    sol::state_view state( lua );
    std::optional<game_handle_error> error;
    npc *entry = resolve_exact_npc(
                     handle, runtime_generation,
                     world_generation, error );
    if( entry == nullptr ) {
        return make_game_error_result( state, *error );
    }
    const std::string before =
        entry->companion_mission_role_id;
    entry->companion_mission_role_id = role;
    sol::table value = state.create_table();
    value["before"] = before;
    value["after"] = role;
    value["changed"] = before != role;
    value["native_menu_role"] =
        is_native_companion_menu_role( role );
    return make_game_value_result(
               state, sol::make_object( state, std::move( value ) ) );
}

sol::table open_npc_companion_missions(
    sol::this_state lua, const game_handle &handle,
    const std::string &role,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation )
{
    constexpr std::string_view api_name =
        "services.npcs.open_companion_missions";
    require_companion_role( role, api_name, false );
    if( !is_native_companion_menu_role( role ) ) {
        throw std::invalid_argument(
            std::string( api_name ) +
            " role is not supported by the native companion mission menu" );
    }
    sol::state_view state( lua );
    std::optional<game_handle_error> error;
    npc *entry = resolve_exact_npc(
                     handle, runtime_generation,
                     world_generation, error );
    if( entry == nullptr ) {
        return make_game_error_result( state, *error );
    }
    const std::string before_role =
        entry->companion_mission_role_id;
    entry->companion_mission_role_id = role;
    talk_function::companion_mission( *entry );
    entry = resolve_exact_npc(
                handle, runtime_generation, world_generation, error );
    if( entry == nullptr ) {
        return make_game_error_result( state, *error );
    }
    const std::string after_role = entry->companion_mission_role_id;
    const companion_assignment_snapshot_data after_state =
        capture_companion_assignment( *entry );
    sol::table value = state.create_table();
    value["role_before"] = before_role;
    value["role_after"] = after_role;
    value["state"] = snapshot_companion_assignment( state, after_state );
    return make_game_value_result(
               state, sol::make_object( state, std::move( value ) ) );
}

} // namespace

void register_npc_travel_companion_services(
    sol::table &npcs,
    const std::function<game_handle_runtime()> &current_runtime_generation,
    const std::function<std::size_t()> &current_world_generation,
    const std::function<void()> &require_read,
    const std::function<void()> &require_write )
{
    npcs.set_function(
        "destinations",
        [current_runtime_generation, current_world_generation, require_read](
    sol::this_state lua_state, const game_handle & handle ) {
        require_read();
        return list_npc_destinations(
                   lua_state, handle,
                   current_runtime_generation(),
                   current_world_generation() );
    } );
    npcs.set_function(
        "plan_travel",
        [current_runtime_generation, current_world_generation, require_read](
            sol::this_state lua_state, const game_handle & handle,
    const script_tripoint_coord & goal ) {
        require_read();
        return plan_npc_travel(
                   lua_state, handle, goal,
                   current_runtime_generation(),
                   current_world_generation() );
    } );
    npcs.set_function(
        "set_goal",
        [current_runtime_generation, current_world_generation, require_write](
            sol::this_state lua_state, const game_handle & handle,
    const script_tripoint_coord & goal ) {
        require_write();
        return set_npc_goal(
                   lua_state, handle, goal,
                   current_runtime_generation(),
                   current_world_generation() );
    } );
    npcs.set_function(
        "lead_to",
        [current_runtime_generation, current_world_generation, require_write](
            sol::this_state lua_state, const game_handle & handle,
    const script_tripoint_coord & goal ) {
        require_write();
        return set_npc_leading_goal(
                   lua_state, handle, goal,
                   current_runtime_generation(),
                   current_world_generation() );
    } );
    npcs.set_function(
        "set_guard_position",
        [current_runtime_generation, current_world_generation, require_write](
            sol::this_state lua_state, const game_handle & handle,
    const script_tripoint_coord & position ) {
        require_write();
        return set_npc_guard_position(
                   lua_state, handle, position,
                   current_runtime_generation(),
                   current_world_generation() );
    } );
    npcs.set_function(
        "companion_state",
        [current_runtime_generation, current_world_generation, require_read](
    sol::this_state lua_state, const game_handle & handle ) {
        require_read();
        return get_npc_companion_state(
                   lua_state, handle,
                   current_runtime_generation(),
                   current_world_generation() );
    } );
    npcs.set_function(
        "set_companion_role",
        [current_runtime_generation, current_world_generation, require_write](
            sol::this_state lua_state, const game_handle & handle,
    const std::string & role ) {
        require_write();
        return set_npc_companion_role(
                   lua_state, handle, role,
                   current_runtime_generation(),
                   current_world_generation() );
    } );
    npcs.set_function(
        "open_companion_missions",
        [current_runtime_generation, current_world_generation, require_write](
            sol::this_state lua_state, const game_handle & handle,
    const std::string & role ) {
        require_write();
        return open_npc_companion_missions(
                   lua_state, handle, role,
                   current_runtime_generation(),
                   current_world_generation() );
    } );
}

} // namespace cata::lua_platform::npcs_detail

#endif // CATA_ENABLE_LUA_PLATFORM
