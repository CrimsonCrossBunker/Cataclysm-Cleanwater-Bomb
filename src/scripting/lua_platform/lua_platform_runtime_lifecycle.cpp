#include "scripting/lua_platform/lua_platform_runtime_internal.h"

#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM

#include <algorithm>
#include <cstdint>
#include <limits>
#include <memory>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "domains/creatures/creature_tracker.h"
#include "scripting/lua_platform/lua_platform_bindings_coords.h"
#include "scripting/lua_platform/lua_platform_character_tasks.h"
#include "scripting/lua_platform/lua_platform_handle.h"
#include "scripting/lua_platform/lua_platform_sol.h"
#include "scripting/lua_platform/lua_platform_values.h"
#include "domains/creatures/monster.h"
#include "domains/vehicles/vehicle.h"
#include "scripting/lua_platform/hook_registry.h"
#include "sim/world/world_runtime.h"
#include "scripting/lua_platform/rt_lifecycle/rt_lifecycle_internal.h"
#include "domains/character/character.h"

namespace cata::lua_platform
{
using namespace rt_lifecycle_detail;

namespace
{

sol::table make_state_scope_table( const std::weak_ptr<runtime> &weak, sol::state &lua,
                                   persistent_state runtime::*member, const std::string &name )
{
    sol::table scope = lua.create_table();
    scope.set_function( "get", [weak, member, name]( sol::this_state state,
            const std::string & key, const sol::optional<sol::object> &fallback ) {
        const std::shared_ptr<runtime> owner = weak.lock();
        if( !owner || !owner->world_is_ready ) {
            throw std::runtime_error( "state." + name + " is only available after world_ready" );
        }
        return get_persistent_value( state_values( *owner, member ), state, key, fallback );
    } );
    scope.set_function( "set", [weak, member, name]( const std::string & key,
            const sol::object & entry ) {
        const std::shared_ptr<runtime> owner = weak.lock();
        if( !owner || !owner->world_is_ready ) {
            throw std::runtime_error( "state." + name + " is only available after world_ready" );
        }
        require_hook_purity( owner.get(), "state." + name + ".set" );
        if( entry.get_type() == sol::type::nil ) {
            state_values( *owner, member ).erase( key );
        } else {
            // Conversion may run Lua finalizers. Resolve the actor afterwards.
            const persistent_value converted = persistent_from_lua( entry, "state." + name + ".set" );
            assign_persistent_value( state_values( *owner, member ), key, converted );
        }
    } );
    scope.set_function( "keys", [weak, member, name]( sol::this_state state,
            const sol::optional<std::string> &after_key, const sol::optional<std::int64_t> &requested_limit ) {
        const std::shared_ptr<runtime> owner = weak.lock();
        if( !owner || !owner->world_is_ready ) {
            throw std::runtime_error( "state." + name + " is only available after world_ready" );
        }
        const std::int64_t limit = requested_limit.value_or( 20 );
        if( limit < 1 || limit > 200 ) {
            throw std::invalid_argument( "state.keys limit must be between 1 and 200" );
        }
        const persistent_state &values = state_values( *owner, member );
        const std::size_t total = values.size();
        std::size_t matched = 0;
        std::set<std::string> keys;
        for( const auto &entry : values ) {
            // API cursors are bytewise keys, independent of UI language.
            // NOLINTNEXTLINE(cata-use-localized-sorting)
            if( after_key && entry.first <= *after_key ) {
                continue;
            }
            ++matched;
            keys.insert( entry.first );
            if( keys.size() > static_cast<std::size_t>( limit ) ) {
                auto last = keys.end();
                keys.erase( --last );
            }
        }
        // Finish traversing native state before Lua allocation can run GC.
        // Keep only one page of copied keys, never borrowed value references.
        sol::state_view lua_state( state );
        sol::table result = lua_state.create_table();
        sol::table items = lua_state.create_table();
        int index = 1;
        for( const std::string &key : keys ) {
            items[index++] = key;
        }
        result["items"] = std::move( items );
        result["total"] = total;
        result["matched"] = matched;
        result["returned"] = keys.size();
        result["limit"] = limit;
        result["truncated"] = matched > keys.size();
        if( matched > keys.size() ) {
            result["next_after"] = *keys.rbegin();
        }
        return result;
    } );
    return scope;
}

game_handle_locator sanitize_actor_hint( const game_handle &actor, const std::int64_t uid,
        const char *kind_label )
{
    game_handle_locator hint = actor.locator();
    if( hint.scope.size() > 64 || hint.scope.find( '\0' ) != std::string::npos ) {
        throw std::invalid_argument(
            std::string( "persistent task " ) + kind_label + " actor hint scope is invalid" );
    }
    hint.stable_id = uid;
    hint.path.clear();
    hint.owner_generation = 0;
    return hint;
}

void assign_task_actor( runtime &owner, const game_handle &actor, persistent_task &task )
{
    if( actor.kind() == game_handle_kind::creature ) {
        std::optional<game_handle_error> handle_error;
        if( actor.subtype_name() == "monster" ) {
            monster *actor_monster = resolve_exact_monster(
                                         actor, owner.handle_runtime(),
                                         detail::runtime_world_generation_storage(), handle_error );
            if( actor_monster == nullptr ) {
                throw std::invalid_argument(
                    handle_error ? handle_error->message :
                    "persistent task actor is not an exact live Monster" );
            }
            const std::int64_t uid = actor_monster->uid().get_value();
            if( uid <= 0 ) {
                throw std::invalid_argument( "persistent task Monster actor has no stable uid" );
            }
            const shared_ptr_fast<monster> tracked_actor =
                ( owner.world_runtime != nullptr && owner.world_runtime->creatures() != nullptr )
                ? owner.world_runtime->creatures()->find_by_uid( uid )
                : shared_ptr_fast<monster> {};
            if( !tracked_actor || tracked_actor.get() != actor_monster ) {
                throw std::invalid_argument(
                    "persistent task Monster actor is not the exact loaded tracker occupant" );
            }
            task.actor_monster_uid = uid;
            task.actor_monster_hint = sanitize_actor_hint( actor, uid, "Monster" );
        } else {
            Character *actor_character = resolve_exact_character(
                                             actor, owner.handle_runtime(),
                                             detail::runtime_world_generation_storage(),
                                             handle_error );
            if( actor_character == nullptr ) {
                throw std::invalid_argument(
                    handle_error ? handle_error->message :
                    "persistent task actor is not an exact live Character" );
            }
            task.actor_character_id = actor_character->getID();
        }
    } else if( actor.kind() == game_handle_kind::item ) {
        const native_handle_result<item> resolved =
            actor.resolve_item( owner.handle_runtime(),
                                detail::runtime_world_generation_storage() );
        if( !resolved ) {
            throw std::invalid_argument(
                resolved.error ? resolved.error->message :
                "persistent task actor is not an exact live Item" );
        }
        const std::int64_t uid = resolved.value->uid().get_value();
        if( uid <= 0 ) {
            throw std::invalid_argument( "persistent task Item actor has no stable uid" );
        }
        task.actor_item_uid = uid;
        task.actor_item_hint = sanitize_actor_hint( actor, uid, "Item" );
    } else if( actor.kind() == game_handle_kind::vehicle ) {
        const native_handle_result<vehicle> resolved =
            actor.resolve_vehicle( owner.handle_runtime(),
                                   detail::runtime_world_generation_storage() );
        if( !resolved ) {
            throw std::invalid_argument(
                resolved.error ? resolved.error->message :
                "persistent task actor is not an exact live Vehicle" );
        }
        const std::int64_t uid = resolved.value->uid().get_value();
        if( uid <= 0 || actor.locator().stable_id != uid ) {
            throw std::invalid_argument(
                "persistent task Vehicle actor has no matching stable uid" );
        }
        vehicle *loaded_actor =
            ( owner.world_runtime != nullptr &&
              owner.world_runtime->active_map_context() != nullptr )
            ? vehicle::find_vehicle_by_uid( owner.world_runtime->current_map(), uid )
            : nullptr;
        if( loaded_actor == nullptr || loaded_actor != resolved.value ) {
            throw std::invalid_argument(
                "persistent task Vehicle actor is not the exact loaded map occupant" );
        }
        task.actor_vehicle_uid = uid;
        task.actor_vehicle_hint = sanitize_actor_hint( actor, uid, "Vehicle" );
    } else {
        throw std::invalid_argument(
            "persistent task actor must be an exact live Character, Item, Monster, or Vehicle" );
    }
}

void resolve_task_participant_handle( runtime &owner, const game_handle &handle,
                                      persistent_task_participant &participant )
{
    if( handle.kind() == game_handle_kind::creature ) {
        std::optional<game_handle_error> handle_error;
        if( handle.subtype_name() == "monster" ) {
            monster *value = resolve_exact_monster(
                                 handle, owner.handle_runtime(),
                                 detail::runtime_world_generation_storage(), handle_error );
            if( value == nullptr || !value->uid().is_valid() ||
                owner.world_runtime == nullptr || owner.world_runtime->creatures() == nullptr ||
                owner.world_runtime->creatures()->find_by_uid(
                    value->uid().get_value() ).get() != value ) {
                throw std::invalid_argument(
                    handle_error ? handle_error->message :
                    "persistent task participant is not an exact loaded Monster" );
            }
            participant.kind = persistent_task_participant_kind::monster;
            participant.stable_id = value->uid().get_value();
        } else {
            Character *value = resolve_exact_character(
                                   handle, owner.handle_runtime(),
                                   detail::runtime_world_generation_storage(), handle_error );
            if( value == nullptr || !value->getID().is_valid() ) {
                throw std::invalid_argument(
                    handle_error ? handle_error->message :
                    "persistent task participant is not an exact Character" );
            }
            participant.kind = persistent_task_participant_kind::character;
            participant.stable_id = value->getID().get_value();
        }
    } else if( handle.kind() == game_handle_kind::item ) {
        const native_handle_result<item> value =
            handle.resolve_item( owner.handle_runtime(),
                                 detail::runtime_world_generation_storage() );
        if( !value || !value.value->uid().is_valid() ) {
            throw std::invalid_argument(
                value.error ? value.error->message :
                "persistent task participant is not an exact Item" );
        }
        participant.kind = persistent_task_participant_kind::item;
        participant.stable_id = value.value->uid().get_value();
    } else if( handle.kind() == game_handle_kind::vehicle ) {
        const native_handle_result<vehicle> value =
            handle.resolve_vehicle( owner.handle_runtime(),
                                    detail::runtime_world_generation_storage() );
        if( !value || !value.value->uid().is_valid() ||
            owner.world_runtime == nullptr ||
            owner.world_runtime->active_map_context() == nullptr ||
            vehicle::find_vehicle_by_uid(
                owner.world_runtime->current_map(),
                value.value->uid().get_value() ) != value.value ) {
            throw std::invalid_argument(
                value.error ? value.error->message :
                "persistent task participant is not an exact loaded Vehicle" );
        }
        participant.kind = persistent_task_participant_kind::vehicle;
        participant.stable_id = value.value->uid().get_value();
    } else {
        throw std::invalid_argument(
            "persistent task participant must be a Character, Item, Monster, or Vehicle" );
    }
}

void populate_task_participants( runtime &owner, const sol::table &participants,
                                 persistent_task &task )
{
    std::set<std::string> roles;
    for( const auto &entry : participants ) {
        if( task.participants.size() >= maximum_task_participants ) {
            throw std::invalid_argument( "persistent task participant limit of 4 reached" );
        }
        const sol::object raw_role = entry.first;
        const sol::object raw_handle = entry.second;
        if( !raw_role.is<std::string>() || !raw_handle.is<game_handle>() ) {
            throw std::invalid_argument(
                "persistent task participants must map string roles to GameHandle values" );
        }
        persistent_task_participant participant;
        participant.role = raw_role.as<std::string>();
        if( !valid_persistent_task_participant_role( participant.role ) ||
            !roles.insert( participant.role ).second ) {
            throw std::invalid_argument(
                "persistent task participant role is invalid or repeated" );
        }
        // Keep a value snapshot independent of later callback mutations.
        // NOLINTNEXTLINE(performance-unnecessary-copy-initialization)
        const game_handle handle = raw_handle.as<game_handle>();
        participant.hint = handle.locator();
        if( participant.hint.scope.size() > 64 ||
            participant.hint.scope.find( '\0' ) != std::string::npos ) {
            throw std::invalid_argument(
                "persistent task participant hint scope is invalid" );
        }
        participant.hint.path.clear();
        participant.hint.owner_generation = 0;
        resolve_task_participant_handle( owner, handle, participant );
        participant.hint.stable_id = participant.stable_id;
        task.participants.push_back( std::move( participant ) );
    }
    std::sort( task.participants.begin(), task.participants.end(),
               []( const persistent_task_participant & lhs,
                   const persistent_task_participant & rhs ) {
        // Participant roles are stable protocol keys, not display text.
        // NOLINTNEXTLINE(cata-use-localized-sorting)
        return lhs.role < rhs.role;
    } );
}

std::int64_t schedule_persistent_task_impl(
    const std::weak_ptr<runtime> &weak,
    const std::int64_t delay_turns,
    const std::int64_t interval_turns,
    const std::string &handler_id,
    const sol::optional<sol::table> &payload,
    const sol::optional<std::int64_t> &payload_version,
    const sol::optional<std::string> &scope,
    const sol::optional<game_handle> &actor,
    const sol::optional<sol::table> &participants,
    const std::string &api_name )
{
    const std::shared_ptr<runtime> owner = weak.lock();
    if( !owner || !owner->world_is_ready ) {
        throw std::runtime_error( "persistent tasks are only available after world_ready" );
    }
    require_hook_purity( owner.get(), api_name );
    if( owner->task_migration_active ) {
        throw std::runtime_error(
            "persistent tasks cannot be modified during payload migration" );
    }
    if( delay_turns < 0 ) {
        throw std::runtime_error( "task delay cannot be negative" );
    }
    if( interval_turns < 0 ) {
        throw std::runtime_error( "task interval cannot be negative" );
    }
    if( owner->tasks.size() >= maximum_tasks_per_mod ) {
        throw std::runtime_error( "persistent task limit of 1024 per Mod reached" );
    }
    const auto handler = owner->handlers.find( handler_id );
    if( handler == owner->handlers.end() ) {
        throw std::runtime_error( "task references missing handler '" + handler_id + "'" );
    }
    const std::string owner_scope = scope.value_or( "world" );
    if( owner_scope != "world" && owner_scope != "character" ) {
        throw std::runtime_error( "task owner must be 'world' or 'character'" );
    }
    const std::uint64_t next_id =
        std::max( owner->next_world_task_id, owner->next_character_task_id );
    if( next_id > static_cast<std::uint64_t>( std::numeric_limits<std::int64_t>::max() ) ) {
        throw std::runtime_error( "persistent task id space exhausted" );
    }
    const std::int64_t now = to_turn<std::int64_t>( calendar::now( owner->world_runtime ) );
    if( delay_turns > 0 && now > std::numeric_limits<std::int64_t>::max() - delay_turns ) {
        throw std::runtime_error( "persistent task due turn overflows" );
    }
    persistent_task task;
    task.handler_id = handler_id;
    task.due_turn = now + delay_turns;
    task.interval_turns = interval_turns;
    task.owner = owner_scope;
    task.owner_mod_id = owner->mod_id;
    if( actor ) {
        assign_task_actor( *owner, *actor, task );
    }
    if( task.actor_character_id ) {
        task.state_character_id = task.actor_character_id;
    } else if( owner_scope == "character" ||
               ( owner->callback_character &&
                 owner->callback_character->kind() != game_handle_kind::none ) ) {
        task.state_character_id = state_character( *owner ).getID();
    }
    if( participants ) {
        populate_task_participants( *owner, *participants, task );
    }
    const std::int64_t requested_version = payload_version.value_or(
            handler->second.payload_version );
    if( requested_version <= 0 || requested_version > std::numeric_limits<int>::max() ) {
        throw std::runtime_error( "task payload version is outside the native range" );
    }
    if( requested_version != handler->second.payload_version ) {
        throw std::runtime_error(
            "new tasks must use the registered handler payload version" );
    }
    task.payload_version = static_cast<int>( requested_version );
    task.payload = persistent_table_from_lua(
                       payload, api_name, handler_id == "__ccb_hook_task" );
    task.id = next_id;
    std::uint64_t &scope_next_id = owner_scope == "character" ?
                                   owner->next_character_task_id : owner->next_world_task_id;
    scope_next_id = next_id + 1;
    owner->tasks.push_back( task );
    return static_cast<std::int64_t>( task.id );
}

sol::table build_task_snapshot( runtime &owner, const persistent_task &task )
{
    const std::int64_t now = to_turn<std::int64_t>( calendar::now( owner.world_runtime ) );
    const auto handler = owner.handlers.find( task.handler_id );
    const bool handler_available = handler != owner.handlers.end();
    const bool payload_current = handler_available &&
                                 handler->second.payload_version == task.payload_version;
    sol::table result = owner.lua->create_table();
    result["id"] = static_cast<std::int64_t>( task.id );
    result["handler"] = task.handler_id;
    result["due_turn"] = task.due_turn;
    result["remaining_turns"] = nonnegative_turn_difference( task.due_turn, now );
    result["overdue_turns"] = nonnegative_turn_difference( now, task.due_turn );
    result["recurring"] = task.interval_turns > 0;
    result["interval_turns"] = task.interval_turns;
    result["owner"] = task.owner;
    result["owner_mod_id"] = task.owner_mod_id;
    result["actor_kind"] = sol::nil;
    result["actor_character_id"] = sol::nil;
    result["actor_item_uid"] = sol::nil;
    result["actor_item_pending"] = false;
    result["actor_monster_uid"] = sol::nil;
    result["actor_monster_pending"] = false;
    result["actor_vehicle_uid"] = sol::nil;
    result["actor_vehicle_pending"] = false;
    if( task.actor_character_id ) {
        result["actor_kind"] = "character";
        result["actor_character_id"] = task.actor_character_id->get_value();
    } else if( task.actor_item_uid ) {
        result["actor_kind"] = "item";
        result["actor_item_uid"] = *task.actor_item_uid;
        result["actor_item_pending"] = task.actor_item_pending;
    } else if( task.actor_monster_uid ) {
        result["actor_kind"] = "monster";
        result["actor_monster_uid"] = *task.actor_monster_uid;
        result["actor_monster_pending"] = task.actor_monster_pending;
    } else if( task.actor_vehicle_uid ) {
        result["actor_kind"] = "vehicle";
        result["actor_vehicle_uid"] = *task.actor_vehicle_uid;
        result["actor_vehicle_pending"] = task.actor_vehicle_pending;
    }
    sol::table participant_snapshots = owner.lua->create_table();
    for( const persistent_task_participant &participant : task.participants ) {
        sol::table descriptor = owner.lua->create_table();
        descriptor["kind"] = persistent_task_participant_kind_name( participant.kind );
        descriptor["pending"] = participant.pending;
        descriptor["character_id"] = sol::nil;
        descriptor["item_uid"] = sol::nil;
        descriptor["monster_uid"] = sol::nil;
        descriptor["vehicle_uid"] = sol::nil;
        switch( participant.kind ) {
            case persistent_task_participant_kind::character:
                descriptor["character_id"] = participant.stable_id;
                break;
            case persistent_task_participant_kind::item:
                descriptor["item_uid"] = participant.stable_id;
                break;
            case persistent_task_participant_kind::monster:
                descriptor["monster_uid"] = participant.stable_id;
                break;
            case persistent_task_participant_kind::vehicle:
                descriptor["vehicle_uid"] = participant.stable_id;
                break;
        }
        participant_snapshots[participant.role] = std::move( descriptor );
    }
    result["participants"] = std::move( participant_snapshots );
    result["payload_version"] = task.payload_version;
    result["handler_available"] = handler_available;
    result["payload_current"] = payload_current;
    result["payload"] = persistent_table( *owner.lua, task.payload );
    return result;
}

void schedule_avatar_turn_impl( const std::weak_ptr<runtime> &weak, const std::int64_t turns,
                                const std::string &handler, const bool ensure )
{
    const std::shared_ptr<runtime> owner = weak.lock();
    if( !owner || !owner->world_is_ready || owner->task_migration_active ) {
        throw std::runtime_error( "Avatar turn tasks require an active world" );
    }
    require_hook_purity( owner.get(), ensure ? "tasks.ensure_avatar_turn" : "tasks.after_avatar_turn" );
    if( owner->handlers.find( handler ) == owner->handlers.end() ) {
        throw std::runtime_error( "Avatar turn task references missing handler '" + handler + "'" );
    }
    const std::int64_t now = to_turn<std::int64_t>( calendar::now( owner->world_runtime ) );
    if( turns < std::numeric_limits<int>::min() - now ||
        turns > std::numeric_limits<int>::max() - now ) {
        throw std::invalid_argument( "Avatar turn task delay must fit the game calendar" );
    }
    const time_point due = time_point::from_turn( static_cast<int>( now + turns ) );
    if( ensure ) {
        ensure_avatar_turn_task( owner->world_runtime, due, owner->mod_id, handler );
    } else {
        queue_avatar_turn_task( owner->world_runtime, due, owner->mod_id, handler );
    }
}

void register_turn_task_functions( const std::weak_ptr<runtime> &weak, sol::table &tasks )
{
    tasks.set_function( "has_character_turn", [weak]( const game_handle & handle,
            const std::string & handler ) {
        const std::shared_ptr<runtime> owner = weak.lock();
        if( !owner || !owner->world_is_ready ) {
            throw std::runtime_error( "Character turn tasks require an active world" );
        }
        std::optional<game_handle_error> error;
        Character *actor = resolve_exact_character( handle, owner->handle_runtime(),
                           detail::runtime_world_generation_storage(), error );
        if( !actor ) {
            throw std::invalid_argument( error->message );
        }
        return has_character_turn_task( *actor, owner->mod_id, handler );
    } );
    tasks.set_function( "after_character_turn", [weak]( const game_handle & handle,
            const std::int64_t turns, const std::string & handler, const sol::optional<sol::table> &data ) {
        const std::shared_ptr<runtime> owner = weak.lock();
        if( !owner || !owner->world_is_ready || owner->task_migration_active ) {
            throw std::runtime_error( "Character turn tasks require an active world" );
        }
        require_hook_purity( owner.get(), "tasks.after_character_turn" );
        if( owner->handlers.find( handler ) == owner->handlers.end() ) {
            throw std::runtime_error( "Character turn task references missing handler '" + handler + "'" );
        }
        const std::int64_t now = to_turn<std::int64_t>( calendar::now( owner->world_runtime ) );
        if( turns < std::numeric_limits<int>::min() - now ||
            turns > std::numeric_limits<int>::max() - now ) {
            throw std::invalid_argument( "Character turn task delay must fit the game calendar" );
        }
        std::optional<game_handle_error> error;
        Character *actor = resolve_exact_character( handle, owner->handle_runtime(),
                           detail::runtime_world_generation_storage(), error );
        if( !actor ) {
            throw std::invalid_argument( error->message );
        }
        global_variables::impl_t copied_data;
        if( data ) {
            for( const auto &entry : *data ) {
                if( entry.first.get_type() != sol::type::string ) {
                    throw std::invalid_argument( "Character turn task data keys must be strings" );
                }
                const script_persistent_value value = script_persistent_value_from_lua(
                        entry.second, "Character turn task data", 8192 );
                std::ostringstream serialized;
                JsonOut json( serialized );
                json.start_object();
                detail::write_persistent_value( json, value );
                json.end_object();
                copied_data.emplace( entry.first.as<std::string>(), diag_value( serialized.str() ) );
            }
        }
        queue_character_task( *actor, time_point::from_turn( static_cast<int>( now + turns ) ),
                              owner->mod_id, handler, copied_data );
    } );
    tasks.set_function( "after_avatar_turn", [weak]( const std::int64_t turns,
            const std::string & handler ) {
        schedule_avatar_turn_impl( weak, turns, handler, false );
    } );
    tasks.set_function( "ensure_avatar_turn", [weak]( const std::int64_t turns,
            const std::string & handler ) {
        schedule_avatar_turn_impl( weak, turns, handler, true );
    } );
    tasks.set_function( "has_avatar_turn", [weak]( const std::string & handler ) {
        const std::shared_ptr<runtime> owner = weak.lock();
        if( !owner || !owner->world_is_ready ) {
            throw std::runtime_error( "Avatar turn tasks require an active world" );
        }
        return has_avatar_turn_task( owner->world_runtime, owner->mod_id, handler );
    } );
}

void register_persistent_task_mutation_functions( const std::weak_ptr<runtime> &weak,
        sol::table &tasks )
{
    tasks.set_function( "after", [weak](
                            const std::int64_t turns,
                            const std::string & handler_id,
                            const sol::object & payload,
                            const sol::optional<std::int64_t> &payload_version,
                            const sol::optional<std::string> &scope,
                            const sol::optional<game_handle> &actor,
                            const sol::optional<sol::table> &participants ) {
        return schedule_persistent_task_impl(
                   weak, turns, 0, handler_id, read_optional_table( payload, "tasks.after payload" ),
                   payload_version, scope, actor, participants, "tasks.after" );
    } );
    tasks.set_function( "every", [weak](
                            const std::int64_t interval_turns,
                            const std::string & handler_id,
                            const sol::object & payload,
                            const sol::optional<std::int64_t> &payload_version,
                            const sol::optional<std::string> &scope,
                            const sol::optional<game_handle> &actor,
                            const sol::optional<sol::table> &participants ) {
        if( interval_turns <= 0 ) {
            throw std::runtime_error( "task interval must be positive" );
        }
        return schedule_persistent_task_impl(
                   weak, interval_turns, interval_turns,
                   handler_id, read_optional_table( payload, "tasks.every payload" ), payload_version,
                   scope, actor, participants, "tasks.every" );
    } );
    tasks.set_function( "cancel", [weak]( std::int64_t id ) {
        const std::shared_ptr<runtime> owner = weak.lock();
        if( !owner || !owner->world_is_ready ) {
            throw std::runtime_error( "persistent tasks are only available after world_ready" );
        }
        require_hook_purity( owner.get(), "tasks.cancel" );
        if( owner->task_migration_active ) {
            throw std::runtime_error(
                "persistent tasks cannot be modified during payload migration" );
        }
        if( id <= 0 ) {
            throw std::runtime_error( "persistent task id must be positive" );
        }
        const std::uint64_t task_id = static_cast<std::uint64_t>( id );
        const std::size_t old_size = owner->tasks.size();
        owner->tasks.erase( std::remove_if( owner->tasks.begin(), owner->tasks.end(),
                                            [&owner, task_id]( const persistent_task & task ) {
            return task.id == task_id && task_belongs_to_callback( *owner, task );
        } ), owner->tasks.end() );
        return owner->tasks.size() != old_size;
    } );
}

sol::table list_persistent_tasks_impl( const std::weak_ptr<runtime> &weak,
                                       sol::this_state state,
                                       const sol::optional<std::string> &handler_id,
                                       const sol::optional<std::string> &scope,
                                       const sol::optional<std::int64_t> &requested_limit )
{
    const std::shared_ptr<runtime> owner = weak.lock();
    if( !owner || !owner->world_is_ready ) {
        throw std::runtime_error( "persistent tasks are only available after world_ready" );
    }
    if( handler_id && ( handler_id->empty() || handler_id->size() > 256 ) ) {
        throw std::runtime_error( "persistent task handler id must be a bounded non-empty string" );
    }
    if( scope && *scope != "world" && *scope != "character" ) {
        throw std::runtime_error( "task owner must be 'world' or 'character'" );
    }
    const std::int64_t limit = requested_limit.value_or( 128 );
    if( limit < 0 || limit > static_cast<std::int64_t>( maximum_tasks_per_mod ) ) {
        throw std::runtime_error( "persistent task list limit must be within 0..1024" );
    }
    std::vector<const persistent_task *> matches;
    matches.reserve( owner->tasks.size() );
    for( const persistent_task &task : owner->tasks ) {
        if( ( !handler_id || task.handler_id == *handler_id ) &&
            ( !scope || task.owner == *scope ) && task_belongs_to_callback( *owner, task ) ) {
            matches.push_back( &task );
        }
    }
    std::sort( matches.begin(), matches.end(),
               []( const persistent_task * lhs, const persistent_task * rhs ) {
        return std::tie( lhs->due_turn, lhs->id ) < std::tie( rhs->due_turn, rhs->id );
    } );
    const std::size_t returned = std::min(
                                     matches.size(), static_cast<std::size_t>( limit ) );
    // Copy only the selected page, before allocations can invalidate any
    // pointer into owner->tasks. Remaining matches are never dereferenced.
    std::vector<persistent_task> snapshots;
    snapshots.reserve( returned );
    for( std::size_t index = 0; index < returned; ++index ) {
        snapshots.push_back( *matches[index] );
    }
    sol::state_view lua_state( state );
    sol::table entries = lua_state.create_table( static_cast<int>( returned ), 0 );
    for( std::size_t index = 0; index < returned; ++index ) {
        entries[index + 1] = build_task_snapshot( *owner, snapshots[index] );
    }
    sol::table result = lua_state.create_table();
    result["items"] = std::move( entries );
    result["total"] = matches.size();
    result["returned"] = returned;
    result["limit"] = limit;
    result["truncated"] = returned < matches.size();
    return result;
}

void register_persistent_task_query_functions( const std::weak_ptr<runtime> &weak,
        sol::table &tasks )
{
    tasks.set_function( "get", [weak]( sol::this_state state, const std::int64_t id ) {
        const std::shared_ptr<runtime> owner = weak.lock();
        if( !owner || !owner->world_is_ready ) {
            throw std::runtime_error( "persistent tasks are only available after world_ready" );
        }
        if( id <= 0 ) {
            throw std::runtime_error( "persistent task id must be positive" );
        }
        const std::uint64_t task_id = static_cast<std::uint64_t>( id );
        const auto found = std::find_if(
                               owner->tasks.begin(), owner->tasks.end(),
                               [&owner, task_id]( const persistent_task & task ) {
            return task.id == task_id && task_belongs_to_callback( *owner, task );
        } );
        sol::state_view lua_state( state );
        if( found == owner->tasks.end() ) {
            return sol::make_object( lua_state, sol::nil );
        }
        // Lua allocation may run a finalizer that cancels or schedules tasks.
        // Detach the native record before creating any Lua return values.
        // NOLINTNEXTLINE(performance-unnecessary-copy-initialization)
        const persistent_task snapshot = *found;
        return sol::make_object( lua_state, build_task_snapshot( *owner, snapshot ) );
    } );
    tasks.set_function( "next", [weak]( sol::this_state state, const std::string & handler_id,
                                        const sol::optional<std::string> &scope ) {
        const std::shared_ptr<runtime> owner = weak.lock();
        if( !owner || !owner->world_is_ready ) {
            throw std::runtime_error( "persistent tasks are only available after world_ready" );
        }
        if( handler_id.empty() || handler_id.size() > 256 ) {
            throw std::runtime_error( "persistent task handler id must be a bounded non-empty string" );
        }
        if( scope && *scope != "world" && *scope != "character" ) {
            throw std::runtime_error( "task owner must be 'world' or 'character'" );
        }
        const persistent_task *next = nullptr;
        for( const persistent_task &task : owner->tasks ) {
            if( task.handler_id != handler_id ||
                ( scope && task.owner != *scope ) || !task_belongs_to_callback( *owner, task ) ) {
                continue;
            }
            if( next == nullptr ||
                std::tie( task.due_turn, task.id ) < std::tie( next->due_turn, next->id ) ) {
                next = &task;
            }
        }
        sol::state_view lua_state( state );
        if( next == nullptr ) {
            return sol::make_object( lua_state, sol::nil );
        }
        const persistent_task snapshot = *next;
        return sol::make_object( lua_state, build_task_snapshot( *owner, snapshot ) );
    } );
    tasks.set_function( "list", [weak]( sol::this_state state,
                                        const sol::optional<std::string> &handler_id,
                                        const sol::optional<std::string> &scope,
                                        const sol::optional<std::int64_t> &requested_limit ) {
        return list_persistent_tasks_impl( weak, state, handler_id, scope, requested_limit );
    } );
}

} // namespace

void detail::install_runtime_state_task_api(
    const std::shared_ptr<runtime> &value, sol::state &lua, sol::table &ccb )
{
    const std::weak_ptr<runtime> weak = value;
    sol::table state_api = lua.create_table();
    state_api["character"] = make_state_scope_table( weak, lua, &runtime::character_state,
        "character" );
    state_api["world"] = make_state_scope_table( weak, lua, &runtime::world_state, "world" );
    ccb["state"] = std::move( state_api );

    sol::table tasks = lua.create_table();
    register_turn_task_functions( weak, tasks );
    register_persistent_task_mutation_functions( weak, tasks );
    register_persistent_task_query_functions( weak, tasks );
    ccb["tasks"] = std::move( tasks );
}

namespace rt_lifecycle_detail
{

std::int64_t schedule_persistent_task_for_runtime(
    const std::weak_ptr<runtime> &weak,
    const std::int64_t delay_turns,
    const std::int64_t interval_turns,
    const std::string &handler_id,
    const sol::optional<sol::table> &payload,
    const sol::optional<std::int64_t> &payload_version,
    const sol::optional<std::string> &scope,
    const sol::optional<game_handle> &actor,
    const sol::optional<sol::table> &participants,
    const std::string &api_name )
{
    return schedule_persistent_task_impl(
               weak, delay_turns, interval_turns, handler_id, payload,
               payload_version, scope, actor, participants, api_name );
}

} // namespace rt_lifecycle_detail
} // namespace cata::lua_platform

#endif // CATA_ENABLE_LUA_PLATFORM
