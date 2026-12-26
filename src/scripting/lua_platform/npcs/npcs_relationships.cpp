#include "sim/world/world_runtime.h"
#include "domains/npc/faction.h"
#include "domains/systems/messages.h"
#include "scripting/lua_platform/npcs/npcs_internal.h"
#include "sim/world/world_sim_ops.h"
#include "domains/npc/npc.h"

#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM

static const faction_id faction_no_faction( "no_faction" );
static const faction_id faction_your_followers( "your_followers" );

namespace cata::lua_platform::npcs_detail
{

namespace
{

void reset_npc_follow_destination( npc &entry )
{
    entry.set_mission( NPC_MISSION_NULL );
    entry.goal = npc::no_goal_point;
    entry.guard_pos = std::nullopt;
    entry.clear_ai_guard_pos();
    entry.clear_committed_goal();
}

sol::table set_npc_relationship_state(
    sol::this_state lua, const game_handle &handle,
    const npc_attitude attitude, const bool reset_stranger_topic,
    const bool non_ally_only,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation )
{
    sol::state_view state( lua );
    std::optional<game_handle_error> error;
    npc *entry = resolve_exact_npc(
                     handle, runtime_generation,
                     world_generation, error );
    if( entry == nullptr ) {
        return make_game_error_result( state, *error );
    }
    const npc_attitude attitude_before = entry->get_attitude();
    const std::string topic_before = entry->chatbin.first_topic;
    const bool blocked_by_ally = non_ally_only && entry->is_player_ally();
    bool follow_state_changed = false;
    if( !blocked_by_ally ) {
        if( non_ally_only ) {
            talk_function::stop_following( *entry );
        } else if( reset_stranger_topic ) {
            talk_function::stranger_neutral( *entry );
        } else if( attitude == NPCATT_FLEE ) {
            talk_function::flee( *entry );
        } else if( attitude == NPCATT_MUG ) {
            talk_function::start_mugging( *entry );
        } else {
            entry->set_attitude( attitude );
        }
        if( attitude == NPCATT_FOLLOW ) {
            follow_state_changed = entry->mission != NPC_MISSION_NULL ||
                                   entry->goal != npc::no_goal_point || entry->guard_pos.has_value() ||
                                   entry->get_ai_guard_pos().has_value() || !entry->get_committed_goal().empty();
            reset_npc_follow_destination( *entry );
        }
    }
    sol::table value = state.create_table();
    value["attitude_before"] = npc_attitude_id( attitude_before );
    value["attitude_after"] = npc_attitude_id(
                                  entry->get_attitude() );
    value["topic_before"] = topic_before;
    value["topic_after"] = entry->chatbin.first_topic;
    value["changed"] =
        follow_state_changed || attitude_before != entry->get_attitude() ||
        topic_before != entry->chatbin.first_topic;
    value["blocked_by_ally"] = blocked_by_ally;
    return make_game_value_result(
               state, sol::make_object(
                   state, std::move( value ) ) );
}

sol::table join_npc_to_player(
    sol::this_state lua, const game_handle &handle,
    const game_handle &avatar_handle,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation,
    const std::function<void()> &require_write )
{
    require_write();
    sol::state_view state( lua );
    std::optional<game_handle_error> error;
    npc *entry = nullptr;
    Character *owner = nullptr;
    if( !resolve_exact_npc_with_avatar_owner(
            handle, avatar_handle, runtime_generation, world_generation,
            entry, owner, error ) ) {
        return make_game_error_result( state, *error );
    }
    const ccb::sim::WorldRuntime *const world =
        owner->world() != nullptr ? owner->world() :
        ( entry->world() != nullptr ? entry->world() : runtime_generation.world_runtime() );
    if( world == nullptr ) {
        return make_game_error_result(
                   state, { "unavailable", "No active game is available" } );
    }
    const npc_snapshot_data before_snapshot = capture_npc_snapshot(
                *entry, runtime_generation, world_generation );
    sol::table before = snapshot_npc(
                            state, before_snapshot, runtime_generation,
                            world_generation );
    if( !resolve_exact_npc_with_avatar_owner(
            handle, avatar_handle, runtime_generation, world_generation,
            entry, owner, error ) ) {
        return make_game_error_result( state, *error );
    }
    const int transferred_cash = entry->identity().cash;
    if( owner->world() != nullptr && owner->world()->sim_ops() != nullptr ) {
        owner->world()->sim_ops()->insert_follower_id( *owner, entry->getID().get_value() );
    } else if( runtime_generation.world_runtime() != nullptr &&
               runtime_generation.world_runtime()->sim_ops() != nullptr ) {
        runtime_generation.world_runtime()->sim_ops()->insert_follower_id(
            *owner, entry->getID().get_value() );
    }
    entry->set_attitude( NPCATT_FOLLOW );
    entry->set_fac( faction_your_followers );
    reset_npc_follow_destination( *entry );
    owner->identity().cash += transferred_cash;
    entry->identity().cash = 0;
    entry->identity().custom_profession.clear();
    if( !resolve_exact_npc_with_avatar_owner(
            handle, avatar_handle, runtime_generation, world_generation,
            entry, owner, error ) ) {
        return make_game_error_result( state, *error );
    }
    const npc_snapshot_data after = capture_npc_snapshot(
                                        *entry, runtime_generation, world_generation );
    const std::int64_t avatar_id = owner->getID().get_value();
    sol::table value = state.create_table();
    value["before"] = std::move( before );
    value["after"] = snapshot_npc(
                         state, after, runtime_generation, world_generation );
    value["transferred_cash"] = transferred_cash;
    value["avatar_id"] = avatar_id;
    return make_game_value_result(
               state, sol::make_object( state, std::move( value ) ) );
}

sol::table leave_npc_player(
    sol::this_state lua, const game_handle &handle,
    const game_handle &avatar_handle,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation,
    const std::function<void()> &require_write )
{
    require_write();
    sol::state_view state( lua );
    std::optional<game_handle_error> error;
    npc *entry = nullptr;
    Character *owner = nullptr;
    if( !resolve_exact_npc_with_avatar_owner(
            handle, avatar_handle, runtime_generation, world_generation,
            entry, owner, error ) ) {
        return make_game_error_result( state, *error );
    }
    const ccb::sim::WorldRuntime *const world =
        owner->world() != nullptr ? owner->world() :
        ( entry->world() != nullptr ? entry->world() : runtime_generation.world_runtime() );
    if( world == nullptr || world->factions() == nullptr ) {
        return make_game_error_result(
                   state, { "unavailable", "No active game is available" } );
    }
    const npc_snapshot_data before_snapshot = capture_npc_snapshot(
                *entry, runtime_generation, world_generation );
    sol::table before = snapshot_npc(
                            state, before_snapshot, runtime_generation,
                            world_generation );
    if( !resolve_exact_npc_with_avatar_owner(
            handle, avatar_handle, runtime_generation, world_generation,
            entry, owner, error ) ) {
        return make_game_error_result( state, *error );
    }
    ccb::sim::messages::push( owner->world(), _( "%s leaves." ), entry->get_name() );
    if( world->sim_ops() != nullptr ) {
        const_cast<ccb::sim::WorldRuntime *>( world )->sim_ops()->erase_follower_id(
            *owner, entry->getID().get_value() );
    }
    const faction_id solo_faction(
        "solo_" + entry->identity().name +
        std::to_string( entry->getID().get_value() ) );
    entry->job.clear_all_priorities();
    faction *created = world->factions()->add_new_faction(
                           entry->identity().name, solo_faction,
                           faction_no_faction );
    entry->set_fac(
        created == nullptr ? faction_no_faction : created->id );
    if( created != nullptr ) {
        created->known_by_u = true;
    }
    entry->chatbin.first_topic =
        entry->chatbin.talk_stranger_neutral;
    entry->set_attitude( NPCATT_NULL );
    entry->mission = NPC_MISSION_NULL;
    entry->long_term_goal_action();
    if( !resolve_exact_npc_with_avatar_owner(
            handle, avatar_handle, runtime_generation, world_generation,
            entry, owner, error ) ) {
        return make_game_error_result( state, *error );
    }
    const npc_snapshot_data after = capture_npc_snapshot(
                                        *entry, runtime_generation, world_generation );
    const bool created_faction = created != nullptr;
    const std::int64_t avatar_id = owner->getID().get_value();
    sol::table value = state.create_table();
    value["before"] = std::move( before );
    value["after"] = snapshot_npc(
                         state, after, runtime_generation, world_generation );
    value["created_faction"] = created_faction;
    value["avatar_id"] = avatar_id;
    return make_game_value_result(
               state, sol::make_object( state, std::move( value ) ) );
}

sol::table set_npc_guarding(
    sol::this_state lua, const game_handle &handle,
    const bool enabled,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation )
{
    sol::state_view state( lua );
    std::optional<game_handle_error> error;
    npc *entry = resolve_exact_npc(
                     handle, runtime_generation,
                     world_generation, error );
    if( entry == nullptr ) {
        return make_game_error_result( state, *error );
    }
    const npc_snapshot_data before_snapshot = capture_npc_snapshot(
                *entry, runtime_generation, world_generation );
    sol::table before = snapshot_npc(
                            state, before_snapshot, runtime_generation,
                            world_generation );
    entry = resolve_exact_npc(
                handle, runtime_generation, world_generation, error );
    if( entry == nullptr ) {
        return make_game_error_result( state, *error );
    }
    if( enabled ) {
        talk_function::assign_guard( *entry );
    } else {
        talk_function::stop_guard( *entry );
    }
    entry = resolve_exact_npc(
                handle, runtime_generation, world_generation, error );
    if( entry == nullptr ) {
        return make_game_error_result( state, *error );
    }
    const npc_snapshot_data after = capture_npc_snapshot(
                                        *entry, runtime_generation, world_generation );
    sol::table value = state.create_table();
    value["before"] = std::move( before );
    value["after"] = snapshot_npc(
                         state, after, runtime_generation, world_generation );
    return make_game_value_result(
               state, sol::make_object( state, std::move( value ) ) );
}

sol::table request_npc_talk(
    sol::this_state lua, const game_handle &handle,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation )
{
    sol::state_view state( lua );
    std::optional<game_handle_error> error;
    npc *entry = resolve_exact_npc( handle, runtime_generation, world_generation, error );
    if( entry == nullptr ) {
        return make_game_error_result( state, *error );
    }
    const bool changed = entry->get_attitude() != NPCATT_TALK;
    if( changed ) {
        const ccb::sim::WorldRuntime *const world =
            entry->world() != nullptr ? entry->world() : runtime_generation.world_runtime();
        const map &here = world->current_map();
        if( entry->sees( here, world->player() ) ) {
            ccb::sim::messages::push( world,  _( "%s wants to talk to you." ), entry->get_name() );
        }
        entry->set_attitude( NPCATT_TALK );
    }
    sol::table value = state.create_table();
    value["changed"] = changed;
    return make_game_value_result( state, sol::make_object( state, std::move( value ) ) );
}

sol::table make_npc_hostile(
    sol::this_state lua, const game_handle &handle,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation )
{
    sol::state_view state( lua );
    std::optional<game_handle_error> error;
    npc *entry = resolve_exact_npc(
                     handle, runtime_generation,
                     world_generation, error );
    if( entry == nullptr ) {
        return make_game_error_result( state, *error );
    }
    const npc_attitude before = entry->get_attitude();
    const bool changed = before != NPCATT_KILL;
    talk_function::hostile( *entry );
    sol::table value = state.create_table();
    value["before"] = npc_attitude_id( before );
    value["after"] = npc_attitude_id( entry->get_attitude() );
    value["changed"] = changed;
    value["event_emitted"] = changed;
    return make_game_value_result(
               state, sol::make_object( state, std::move( value ) ) );
}

sol::table set_npc_departure_warning(
    sol::this_state lua, const game_handle &handle,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation )
{
    sol::state_view state( lua );
    std::optional<game_handle_error> error;
    npc *entry = resolve_exact_npc(
                     handle, runtime_generation,
                     world_generation, error );
    if( entry == nullptr ) {
        return make_game_error_result( state, *error );
    }
    const int before = entry->patience;
    entry->set_attitude( NPCATT_WAIT_FOR_LEAVE );
    entry->patience = 15 - entry->personality.aggression;
    sol::table value = state.create_table();
    value["patience_before"] = before;
    value["patience_after"] = entry->patience;
    value["attitude"] = npc_attitude_id(
                            entry->get_attitude() );
    return make_game_value_result(
               state, sol::make_object( state, std::move( value ) ) );
}

sol::table clear_npc_stolen_item_claim(
    sol::this_state lua, const game_handle &handle,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation )
{
    sol::state_view state( lua );
    std::optional<game_handle_error> error;
    npc *entry = resolve_exact_npc(
                     handle, runtime_generation,
                     world_generation, error );
    if( entry == nullptr ) {
        return make_game_error_result( state, *error );
    }
    const bool had_claim = entry->known_stolen_item != nullptr;
    entry->known_stolen_item = nullptr;
    entry->set_attitude( NPCATT_NULL );
    sol::table value = state.create_table();
    value["cleared"] = had_claim;
    value["attitude"] = npc_attitude_id(
                            entry->get_attitude() );
    return make_game_value_result(
               state, sol::make_object( state, std::move( value ) ) );
}

} // namespace

void register_npc_relationship_services(
    sol::table &npcs,
    const std::function<game_handle_runtime()> &current_runtime_generation,
    const std::function<std::size_t()> &current_world_generation,
    const std::function<void()> &require_write )
{
    npcs.set_function(
        "follow",
        [current_runtime_generation, current_world_generation, require_write](
            sol::this_state lua_state, const game_handle & follower,
    const game_handle & leader ) {
        require_write();
        sol::state_view state( lua_state );
        const game_handle_runtime runtime_generation = current_runtime_generation();
        const std::size_t world_generation = current_world_generation();
        std::optional<game_handle_error> error;
        npc *const entry = resolve_exact_npc( follower, runtime_generation, world_generation, error );
        if( entry == nullptr ) {
            return make_game_error_result( state, *error );
        }
        Character *const actor = resolve_exact_character( leader, runtime_generation, world_generation,
                                 error );
        if( actor == nullptr ) {
            return make_game_error_result( state, *error );
        }
        talk_function::follow( *entry, *actor );
        return make_game_value_result( state, sol::make_object( state, true ) );
    } );
    npcs.set_function(
        "follow_temporarily",
        [current_runtime_generation, current_world_generation, require_write](
    sol::this_state lua_state, const game_handle & handle ) {
        require_write();
        return set_npc_relationship_state(
                   lua_state, handle, NPCATT_FOLLOW, false, false,
                   current_runtime_generation(), current_world_generation() );
    } );
    npcs.set_function(
        "stop_temporary_following",
        [current_runtime_generation, current_world_generation, require_write](
    sol::this_state lua_state, const game_handle & handle ) {
        require_write();
        return set_npc_relationship_state(
                   lua_state, handle, NPCATT_NULL, false, true,
                   current_runtime_generation(), current_world_generation() );
    } );
    npcs.set_function(
        "make_neutral",
        [current_runtime_generation, current_world_generation, require_write](
    sol::this_state lua_state, const game_handle & handle ) {
        require_write();
        return set_npc_relationship_state(
                   lua_state, handle, NPCATT_NULL, true, false,
                   current_runtime_generation(), current_world_generation() );
    } );
    npcs.set_function(
        "start_fleeing",
        [current_runtime_generation, current_world_generation, require_write](
    sol::this_state lua_state, const game_handle & handle ) {
        require_write();
        return set_npc_relationship_state(
                   lua_state, handle, NPCATT_FLEE, false, false,
                   current_runtime_generation(), current_world_generation() );
    } );
    npcs.set_function(
        "start_mugging",
        [current_runtime_generation, current_world_generation, require_write](
    sol::this_state lua_state, const game_handle & handle ) {
        require_write();
        return set_npc_relationship_state(
                   lua_state, handle, NPCATT_MUG, false, false,
                   current_runtime_generation(), current_world_generation() );
    } );
    npcs.set_function(
        "join_player",
        [current_runtime_generation, current_world_generation, require_write](
            sol::this_state lua_state, const game_handle & handle,
    const game_handle & avatar_handle ) {
        return join_npc_to_player(
                   lua_state, handle, avatar_handle,
                   current_runtime_generation(), current_world_generation(),
                   require_write );
    } );
    npcs.set_function(
        "leave_player",
        [current_runtime_generation, current_world_generation, require_write](
            sol::this_state lua_state, const game_handle & handle,
    const game_handle & avatar_handle ) {
        return leave_npc_player(
                   lua_state, handle, avatar_handle,
                   current_runtime_generation(), current_world_generation(),
                   require_write );
    } );
    npcs.set_function(
        "set_guarding",
        [current_runtime_generation, current_world_generation, require_write](
            sol::this_state lua_state, const game_handle & handle,
    const bool enabled ) {
        require_write();
        return set_npc_guarding(
                   lua_state, handle, enabled,
                   current_runtime_generation(), current_world_generation() );
    } );
    npcs.set_function(
        "request_talk",
        [current_runtime_generation, current_world_generation, require_write](
    sol::this_state lua_state, const game_handle & handle ) {
        require_write();
        return request_npc_talk( lua_state, handle,
                                 current_runtime_generation(), current_world_generation() );
    } );
    npcs.set_function(
        "become_hostile",
        [current_runtime_generation, current_world_generation, require_write](
    sol::this_state lua_state, const game_handle & handle ) {
        require_write();
        return make_npc_hostile(
                   lua_state, handle,
                   current_runtime_generation(), current_world_generation() );
    } );
    npcs.set_function(
        "warn_player_departure",
        [current_runtime_generation, current_world_generation, require_write](
    sol::this_state lua_state, const game_handle & handle ) {
        require_write();
        return set_npc_departure_warning(
                   lua_state, handle,
                   current_runtime_generation(), current_world_generation() );
    } );
    npcs.set_function(
        "clear_stolen_item_claim",
        [current_runtime_generation, current_world_generation, require_write](
    sol::this_state lua_state, const game_handle & handle ) {
        require_write();
        return clear_npc_stolen_item_claim(
                   lua_state, handle,
                   current_runtime_generation(), current_world_generation() );
    } );
}

} // namespace cata::lua_platform::npcs_detail

#endif // CATA_ENABLE_LUA_PLATFORM
