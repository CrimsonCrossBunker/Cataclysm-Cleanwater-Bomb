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
#include "domains/character/character_action_guard.h"
#include "domains/character/character_id.h"
#include "domains/creatures/creature_tracker.h"
#include "domains/dialogue/dialogue_helpers.h"
#include "scripting/lua_platform/lua_platform_bindings_coords.h"
#include "scripting/lua_platform/lua_platform_bindings_enums.h"
#include "scripting/lua_platform/lua_platform_bindings_values.h"
#include "scripting/lua_platform/lua_platform_handle.h"
#include "domains/map/map_scale_constants.h"
#include "domains/missions/mission.h"
#include "domains/missions/mission_dialogue.h"
#include "domains/npc/npc.h"
#include "domains/systems/type_id.h"

#include "scripting/lua_platform/missions/missions_internal.h"
#include "sim/world/world_runtime.h"
#include "domains/character/char_progression_social_ops.h"

namespace cata::lua_platform
{
using namespace missions_detail;

namespace
{
sol::table is_complete_instance(
    sol::this_state lua, const game_handle &owner_handle,
    const mission_token &token,
    const sol::optional<int> &npc_id,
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
    const bool complete = entry->is_complete(
                              requested_npc_id( npc_id ), *owner );
    return make_game_value_result(
               state,
               sol::make_object( state, complete ) );
}

sol::table step_instance(
    sol::this_state lua, const game_handle &owner_handle,
    const mission_token &token,
    const int step,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation )
{
    if( step < 0 || step > maximum_mission_step ) {
        throw std::invalid_argument(
            "services.missions.step_complete step is outside its limit" );
    }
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
            "Only an active avatar mission can advance"
        } );
    }
    sol::table before = snapshot_instance(
                            state, *entry,
                            runtime_generation,
                            world_generation );
    entry->step_complete( step );
    sol::table value = state.create_table();
    value["before"] = std::move( before );
    value["after"] = snapshot_instance(
                         state, *entry,
                         runtime_generation,
                         world_generation,
                         owner->getID() );
    value["step"] = step;
    return make_game_value_result(
               state,
               sol::make_object( state, std::move( value ) ) );
}

sol::table fail_instance(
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
            "Only an active avatar mission can fail"
        } );
    }
    sol::table before = snapshot_instance(
                            state, *entry,
                            runtime_generation,
                            world_generation );
    entry->fail( *owner );
    sol::table value = state.create_table();
    value["before"] = std::move( before );
    value["after"] = snapshot_instance(
                         state, *entry,
                         runtime_generation,
                         world_generation,
                         owner->getID() );
    return make_game_value_result(
               state,
               sol::make_object( state, std::move( value ) ) );
}

sol::table complete_instance(
    sol::this_state lua, const game_handle &owner_handle,
    const mission_token &token,
    const sol::optional<bool> &force,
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
            "Only an active avatar mission can complete"
        } );
    }
    const bool goal_complete =
        entry->is_complete( entry->get_npc_id(), *owner );
    if( !goal_complete && !force.value_or( false ) ) {
        return make_game_error_result(
        state, game_handle_error{
            "goal_incomplete",
            "The mission goal is incomplete; use force=true "
            "for an explicit override"
        } );
    }
    sol::table before = snapshot_instance(
                            state, *entry,
                            runtime_generation,
                            world_generation );
    entry->wrap_up( *owner );
    sol::table value = state.create_table();
    value["before"] = std::move( before );
    value["after"] = snapshot_instance(
                         state, *entry,
                         runtime_generation,
                         world_generation,
                         owner->getID() );
    value["forced"] =
        force.value_or( false ) && !goal_complete;
    return make_game_value_result(
               state,
               sol::make_object( state, std::move( value ) ) );
}

sol::table finish_instance(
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
            "Only an active mission assigned to this Character can be finished"
        } );
    }
    sol::table before = snapshot_instance(
                            state, *entry,
                            runtime_generation,
                            world_generation );
    // Unlike complete(), native finish_mission wraps the selected active
    // instance without evaluating its goal first.
    entry->wrap_up( *owner );
    sol::table value = state.create_table();
    value["before"] = std::move( before );
    value["after"] = snapshot_instance(
                         state, *entry,
                         runtime_generation,
                         world_generation,
                         owner->getID() );
    return make_game_value_result(
               state,
               sol::make_object( state, std::move( value ) ) );
}

sol::table cancel_reserved_instance(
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
    if( entry->is_assigned() ) {
        return make_game_error_result(
        state, game_handle_error{
            "assigned",
            "Assigned missions must be abandoned instead of cancelled"
        } );
    }
    sol::table before = snapshot_instance(
                            state, *entry,
                            runtime_generation,
                            world_generation );

    entry = resolve_mission( token, runtime_generation, world_generation, error );
    if( entry == nullptr ) {
        return make_game_error_result( state, *error );
    }
    if( entry->is_assigned() ) {
        return make_game_error_result( state, {
            "assigned",
            "Assigned missions must be abandoned instead of cancelled"
        } );
    }

    ccb::sim::WorldRuntime *const world = runtime_generation.world_runtime();
    if( world == nullptr || world->missions() == nullptr ) {
        return make_game_error_result( state, {
            "unavailable",
            "Mission store is unavailable without an active world"
        } );
    }
    npc *provider = nullptr;
    std::vector<mission *> available_after;
    std::vector<mission *> assigned_after;
    bool clear_selected = false;
    const character_id provider_id = entry->get_npc_id();
    if( provider_id.is_valid() ) {
        if( world->creatures() == nullptr ) {
            return make_game_error_result( state, {
                "unavailable",
                "The NPC mission owner cannot be resolved without an active game"
            } );
        }
        provider = world->creatures()->find_npc( provider_id );
        if( provider != nullptr ) {
            try {
                available_after = provider->chatbin.missions;
                available_after.erase(
                    std::remove( available_after.begin(), available_after.end(), entry ),
                    available_after.end() );
                assigned_after = provider->chatbin.missions_assigned;
                assigned_after.erase(
                    std::remove( assigned_after.begin(), assigned_after.end(), entry ),
                    assigned_after.end() );
            } catch( const std::exception & ) {
                return make_game_error_result( state, {
                    "rejected",
                    "The NPC mission cancellation could not be staged"
                } );
            }
            clear_selected = provider->chatbin.mission_selected == entry;
        }
    }

    const bool removed =
        world->missions()->remove_unassigned( token.uid() );
    if( removed && provider != nullptr ) {
        provider->chatbin.missions.swap( available_after );
        provider->chatbin.missions_assigned.swap( assigned_after );
        if( clear_selected ) {
            provider->chatbin.mission_selected = nullptr;
        }
    }
    sol::table value = state.create_table();
    value["cancelled"] = std::move( before );
    value["removed"] = removed;
    return make_game_value_result(
               state,
               sol::make_object( state, std::move( value ) ) );
}

sol::table abandon_instance(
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
            "Only an active avatar mission can be abandoned"
        } );
    }
    sol::table before = snapshot_instance(
                            state, *entry,
                            runtime_generation,
                            world_generation );
    ccb::domains::character::remove_active_mission( *owner,  *entry );
    ccb::sim::WorldRuntime *const world = runtime_generation.world_runtime();
    sol::table value = state.create_table();
    value["abandoned"] = std::move( before );
    value["removed"] =
        world == nullptr || world->missions() == nullptr ||
        world->missions()->find( token.uid(), true ) == nullptr;
    return make_game_value_result(
               state,
               sol::make_object( state, std::move( value ) ) );
}

void register_mission_read_functions(
    sol::table &missions,
    const std::function<game_handle_runtime()> &current_runtime_generation,
    const std::function<std::size_t()> &current_world_generation,
    const std::function<void()> &require_read )
{
    missions.set_function(
        "definitions",
        [require_read]( sol::this_state lua_state,
    const sol::optional<sol::table> &options ) {
        require_read();
        return list_definitions( lua_state, options );
    } );
    missions.set_function(
        "definition",
        [require_read]( sol::this_state lua_state, const script_game_id & id ) {
        require_read();
        return get_definition( lua_state, id );
    } );
    missions.set_function(
        "list",
        [current_runtime_generation, current_world_generation, require_read](
            sol::this_state lua_state, const game_handle & owner,
    const sol::optional<sol::table> &options ) {
        require_read();
        return list_instances(
                   lua_state, owner, options, current_runtime_generation(),
                   current_world_generation() );
    } );
    missions.set_function(
        "active",
        [current_runtime_generation, current_world_generation, require_read](
            sol::this_state lua_state, const game_handle & owner,
    const sol::optional<sol::table> &options ) {
        require_read();
        return active_instances(
                   lua_state, owner, options, current_runtime_generation(),
                   current_world_generation() );
    } );
    missions.set_function(
        "get",
        [current_runtime_generation, current_world_generation, require_read](
    sol::this_state lua_state, const mission_token & token ) {
        require_read();
        return get_instance(
                   lua_state, token, current_runtime_generation(), current_world_generation() );
    } );
    missions.set_function(
        "selected",
        [current_runtime_generation, current_world_generation, require_read](
    sol::this_state lua_state, const game_handle & owner ) {
        require_read();
        return selected_instance(
                   lua_state, owner, current_runtime_generation(), current_world_generation() );
    } );
    missions.set_function(
        "has_active",
        [current_runtime_generation, current_world_generation, require_read](
            sol::this_state lua_state, const game_handle & owner,
    const script_game_id & id ) {
        require_read();
        return has_active_instance(
                   lua_state, owner, id, current_runtime_generation(),
                   current_world_generation() );
    } );
    missions.set_function(
        "random_definition",
        [require_read]( sol::this_state lua_state, const script_enum_value & origin,
    const script_tripoint_coord & position ) {
        require_read();
        return random_definition( lua_state, origin, position );
    } );
    missions.set_function(
        "is_complete",
        [current_runtime_generation, current_world_generation, require_read](
            sol::this_state lua_state, const game_handle & owner,
            const mission_token & token, const sol::optional<int> &npc_id ) {
        require_read();
        return is_complete_instance(
                   lua_state, owner, token, npc_id, current_runtime_generation(),
                   current_world_generation() );
    } );
}

void register_mission_lifecycle_write_functions(
    sol::table &missions,
    const std::function<game_handle_runtime()> &current_runtime_generation,
    const std::function<std::size_t()> &current_world_generation,
    const std::function<void()> &require_write )
{
    missions.set_function(
        "reserve",
        [current_runtime_generation, current_world_generation, require_write](
            sol::this_state lua_state, const script_game_id & id,
    const sol::optional<int> &npc_id ) {
        require_write();
        return reserve_instance(
                   lua_state, id, npc_id, current_runtime_generation(),
                   current_world_generation() );
    } );
    missions.set_function(
        "reserve_random",
        [current_runtime_generation, current_world_generation, require_write](
            sol::this_state lua_state, const script_enum_value & origin,
            const script_tripoint_coord & position, const sol::optional<int> &npc_id ) {
        require_write();
        return reserve_random_instance(
                   lua_state, origin, position, npc_id, current_runtime_generation(),
                   current_world_generation() );
    } );
    missions.set_function(
        "assign",
        [current_runtime_generation, current_world_generation, require_write](
            sol::this_state lua_state, const game_handle & owner,
    const mission_token & token ) {
        require_write();
        return assign_instance(
                   lua_state, owner, token, current_runtime_generation(),
                   current_world_generation() );
    } );
    missions.set_function(
        "set_deadline",
        [current_runtime_generation, current_world_generation, require_write](
            sol::this_state lua_state, const mission_token & token,
    const sol::optional<script_time_point> &deadline ) {
        require_write();
        return set_instance_deadline(
                   lua_state, token, deadline, current_runtime_generation(),
                   current_world_generation() );
    } );
    missions.set_function(
        "set_target",
        [current_runtime_generation, current_world_generation, require_write](
            sol::this_state lua_state, const game_handle & owner,
    const mission_token & token, const script_tripoint_coord & position ) {
        require_write();
        return set_instance_target(
                   lua_state, owner, token, position, current_runtime_generation(),
                   current_world_generation() );
    } );
    missions.set_function(
        "select",
        [current_runtime_generation, current_world_generation, require_write](
            sol::this_state lua_state, const game_handle & owner,
    const mission_token & token ) {
        require_write();
        return select_instance(
                   lua_state, owner, token, current_runtime_generation(),
                   current_world_generation() );
    } );
}

void register_mission_resolution_write_functions(
    sol::table &missions,
    const std::function<game_handle_runtime()> &current_runtime_generation,
    const std::function<std::size_t()> &current_world_generation,
    const std::function<void()> &require_write )
{
    missions.set_function(
        "step_complete",
        [current_runtime_generation, current_world_generation, require_write](
            sol::this_state lua_state, const game_handle & owner,
            const mission_token & token, const int step ) {
        require_write();
        return step_instance(
                   lua_state, owner, token, step, current_runtime_generation(),
                   current_world_generation() );
    } );
    missions.set_function(
        "fail",
        [current_runtime_generation, current_world_generation, require_write](
            sol::this_state lua_state, const game_handle & owner,
    const mission_token & token ) {
        require_write();
        return fail_instance(
                   lua_state, owner, token, current_runtime_generation(),
                   current_world_generation() );
    } );
    missions.set_function(
        "complete",
        [current_runtime_generation, current_world_generation, require_write](
            sol::this_state lua_state, const game_handle & owner,
            const mission_token & token, const sol::optional<bool> &force ) {
        require_write();
        return complete_instance(
                   lua_state, owner, token, force, current_runtime_generation(),
                   current_world_generation() );
    } );
    missions.set_function(
        "finish",
        [current_runtime_generation, current_world_generation, require_write](
            sol::this_state lua_state, const game_handle & owner,
    const mission_token & token ) {
        require_write();
        return finish_instance(
                   lua_state, owner, token, current_runtime_generation(),
                   current_world_generation() );
    } );
    missions.set_function(
        "cancel",
        [current_runtime_generation, current_world_generation, require_write](
    sol::this_state lua_state, const mission_token & token ) {
        require_write();
        return cancel_reserved_instance(
                   lua_state, token, current_runtime_generation(), current_world_generation() );
    } );
    missions.set_function(
        "abandon",
        [current_runtime_generation, current_world_generation, require_write](
            sol::this_state lua_state, const game_handle & owner,
    const mission_token & token ) {
        require_write();
        return abandon_instance(
                   lua_state, owner, token, current_runtime_generation(),
                   current_world_generation() );
    } );
}

} // namespace

mission *resolve_mission(
    const mission_token &token,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation,
    std::optional<game_handle_error> &error )
{
    error = mission_token_error(
                token, runtime_generation, world_generation );
    ccb::sim::WorldRuntime *const world = runtime_generation.world_runtime();
    return error || world == nullptr || world->missions() == nullptr ? nullptr :
           world->missions()->find( token.uid(), true );
}

mission_token::mission_token(
    const int uid, const std::size_t identity_generation,
    const game_handle_runtime &runtime,
    const std::size_t world_generation )
    : uid_( uid ),
      identity_generation_( identity_generation ),
      runtime_( runtime ),
      world_generation_( world_generation )
{
}

int mission_token::uid() const noexcept
{
    return uid_;
}

std::size_t mission_token::identity_generation() const noexcept
{
    return identity_generation_;
}

std::size_t mission_token::runtime_generation() const noexcept
{
    return runtime_.generation();
}

std::size_t mission_token::world_generation() const noexcept
{
    return world_generation_;
}

bool mission_token::belongs_to(
    const game_handle_runtime &runtime ) const noexcept
{
    return runtime_.is_active_match( runtime );
}

std::string mission_token::to_string() const
{
    return "MissionToken<" + std::to_string( uid_ ) + ":" +
           std::to_string( identity_generation_ ) + ">";
}

void install_mission_api(
    sol::table &services,
    const std::function<game_handle_runtime()> &current_runtime_generation,
    const std::function<std::size_t()> &current_world_generation,
    const std::function<void()> &require_read,
    const std::function<void()> &require_write )
{
    sol::state_view lua( services.lua_state() );
    lua.new_usertype<mission_token>(
        "MissionToken", sol::no_constructor,
        "uid", sol::property( &mission_token::uid ),
        "identity_generation",
        sol::property( &mission_token::identity_generation ),
        "runtime_generation",
        sol::property(
            &mission_token::runtime_generation ),
        "world_generation",
        sol::property(
            &mission_token::world_generation ),
        "is_valid",
        [current_runtime_generation, current_world_generation, require_read](
    const mission_token & token ) {
        require_read();
        return !mission_token_error(
                   token, current_runtime_generation(),
                   current_world_generation() );
    },
    sol::meta_function::to_string,
    &mission_token::to_string,
    sol::meta_function::equal_to,
    []( const mission_token & lhs, const mission_token & rhs ) {
        return lhs == rhs;
    } );

    sol::table missions = lua.create_table();
    register_mission_read_functions(
        missions, current_runtime_generation, current_world_generation, require_read );
    register_mission_lifecycle_write_functions(
        missions, current_runtime_generation, current_world_generation, require_write );
    register_mission_resolution_write_functions(
        missions, current_runtime_generation, current_world_generation, require_write );
    services["missions"] = std::move( missions );
}

} // namespace cata::lua_platform

#endif // CATA_ENABLE_LUA_PLATFORM
