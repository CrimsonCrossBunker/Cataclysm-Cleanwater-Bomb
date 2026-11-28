#include "lua_platform_runtime_internal.h"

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

#include "creature_tracker.h"
#include "lua_platform_bindings_coords.h"
#include "lua_platform_character_tasks.h"
#include "lua_platform_handle.h"
#include "lua_platform_sol.h"
#include "lua_platform_values.h"
#include "monster.h"
#include "vehicle.h"
#include "scripting/lua_platform/rt_lifecycle/rt_lifecycle_internal.h"

namespace cata::lua_platform
{
using namespace rt_lifecycle_detail;

void detail::install_runtime_state_task_api(
    const std::shared_ptr<runtime> &value, sol::state &lua, sol::table &ccb )
{
    const std::weak_ptr<runtime> weak = value;
    auto install_state_scope = [&lua, weak]( persistent_state runtime::*member,
    const std::string & name ) {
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
    };
    sol::table state_api = lua.create_table();
    state_api["character"] = install_state_scope( &runtime::character_state, "character" );
    state_api["world"] = install_state_scope( &runtime::world_state, "world" );
    ccb["state"] = std::move( state_api );

    const auto schedule_persistent_task = [weak](
            const std::int64_t delay_turns,
            const std::int64_t interval_turns,
            const std::string & handler_id,
            const sol::optional<sol::table> &payload,
            const sol::optional<std::int64_t> &payload_version,
            const sol::optional<std::string> &scope,
            const sol::optional<cata::lua_platform::game_handle> &actor,
            const sol::optional<sol::table> &participants,
    const std::string & api_name ) {
        const std::shared_ptr<runtime> owner = weak.lock();
        if( !owner || !owner->world_is_ready ) {
            throw std::runtime_error( "persistent tasks are only available after world_ready" );
        }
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
        if( owner->next_task_id > static_cast<std::uint64_t>(
                std::numeric_limits<std::int64_t>::max() ) ) {
            throw std::runtime_error( "persistent task id space exhausted" );
        }
        const std::int64_t now = to_turn<std::int64_t>( calendar::turn );
        if( delay_turns > 0 &&
            now > std::numeric_limits<std::int64_t>::max() - delay_turns ) {
            throw std::runtime_error( "persistent task due turn overflows" );
        }
        persistent_task task;
        task.handler_id = handler_id;
        task.due_turn = now + delay_turns;
        task.interval_turns = interval_turns;
        task.owner = owner_scope;
        task.owner_mod_id = owner->mod_id;
        if( actor ) {
            if( actor->kind() == cata::lua_platform::game_handle_kind::creature ) {
                std::optional<cata::lua_platform::game_handle_error> handle_error;
                if( actor->subtype_name() == "monster" ) {
                    monster *actor_monster = cata::lua_platform::resolve_exact_monster(
                                                 *actor, owner->handle_runtime(),
                                                 detail::runtime_world_generation_storage(), handle_error );
                    if( actor_monster == nullptr ) {
                        throw std::invalid_argument(
                            handle_error ? handle_error->message :
                            "persistent task actor is not an exact live Monster" );
                    }
                    const std::int64_t uid = actor_monster->uid().get_value();
                    if( uid <= 0 ) {
                        throw std::invalid_argument(
                            "persistent task Monster actor has no stable uid" );
                    }
                    const shared_ptr_fast<monster> tracked_actor =
                        get_creature_tracker().find_by_uid( uid );
                    if( !tracked_actor || tracked_actor.get() != actor_monster ) {
                        throw std::invalid_argument(
                            "persistent task Monster actor is not the exact loaded tracker occupant" );
                    }
                    cata::lua_platform::game_handle_locator hint = actor->locator();
                    if( hint.scope.size() > 64 ||
                        hint.scope.find( '\0' ) != std::string::npos ) {
                        throw std::invalid_argument(
                            "persistent task Monster actor hint scope is invalid" );
                    }
                    hint.stable_id = uid;
                    hint.path.clear();
                    hint.owner_generation = 0;
                    task.actor_monster_uid = uid;
                    task.actor_monster_hint = std::move( hint );
                } else {
                    Character *actor_character = cata::lua_platform::resolve_exact_character(
                                                     *actor, owner->handle_runtime(),
                                                     detail::runtime_world_generation_storage(), handle_error );
                    if( actor_character == nullptr ) {
                        throw std::invalid_argument(
                            handle_error ? handle_error->message :
                            "persistent task actor is not an exact live Character" );
                    }
                    task.actor_character_id = actor_character->getID();
                }
            } else if( actor->kind() == cata::lua_platform::game_handle_kind::item ) {
                const cata::lua_platform::native_handle_result<item> resolved =
                    actor->resolve_item( owner->handle_runtime(),
                                         detail::runtime_world_generation_storage() );
                if( !resolved ) {
                    throw std::invalid_argument(
                        resolved.error ? resolved.error->message :
                        "persistent task actor is not an exact live Item" );
                }
                const std::int64_t uid = resolved.value->uid().get_value();
                if( uid <= 0 ) {
                    throw std::invalid_argument(
                        "persistent task Item actor has no stable uid" );
                }
                cata::lua_platform::game_handle_locator hint = actor->locator();
                if( hint.scope.size() > 64 ||
                    hint.scope.find( '\0' ) != std::string::npos ) {
                    throw std::invalid_argument(
                        "persistent task Item actor hint scope is invalid" );
                }
                hint.stable_id = uid;
                hint.path.clear();
                hint.owner_generation = 0;
                task.actor_item_uid = uid;
                task.actor_item_hint = std::move( hint );
            } else if( actor->kind() == cata::lua_platform::game_handle_kind::vehicle ) {
                const cata::lua_platform::native_handle_result<vehicle> resolved =
                    actor->resolve_vehicle( owner->handle_runtime(),
                                            detail::runtime_world_generation_storage() );
                if( !resolved ) {
                    throw std::invalid_argument(
                        resolved.error ? resolved.error->message :
                        "persistent task actor is not an exact live Vehicle" );
                }
                const std::int64_t uid = resolved.value->uid().get_value();
                if( uid <= 0 || actor->locator().stable_id != uid ) {
                    throw std::invalid_argument(
                        "persistent task Vehicle actor has no matching stable uid" );
                }
                vehicle *loaded_actor = vehicle::find_vehicle_by_uid( get_map(), uid );
                if( loaded_actor == nullptr || loaded_actor != resolved.value ) {
                    throw std::invalid_argument(
                        "persistent task Vehicle actor is not the exact loaded map occupant" );
                }
                cata::lua_platform::game_handle_locator hint = actor->locator();
                if( hint.scope.size() > 64 ||
                    hint.scope.find( '\0' ) != std::string::npos ) {
                    throw std::invalid_argument(
                        "persistent task Vehicle actor hint scope is invalid" );
                }
                hint.stable_id = uid;
                hint.path.clear();
                hint.owner_generation = 0;
                task.actor_vehicle_uid = uid;
                task.actor_vehicle_hint = std::move( hint );
            } else {
                throw std::invalid_argument(
                    "persistent task actor must be an exact live Character, Item, Monster, or Vehicle" );
            }
        }
        if( task.actor_character_id ) {
            task.state_character_id = task.actor_character_id;
        } else if( owner->callback_character || owner_scope == "character" ) {
            task.state_character_id = state_character( *owner ).getID();
        }
        if( participants ) {
            std::set<std::string> roles;
            for( const auto &entry : *participants ) {
                if( task.participants.size() >= maximum_task_participants ) {
                    throw std::invalid_argument(
                        "persistent task participant limit of 4 reached" );
                }
                const sol::object raw_role = entry.first;
                const sol::object raw_handle = entry.second;
                if( !raw_role.is<std::string>() ||
                    !raw_handle.is<cata::lua_platform::game_handle>() ) {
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
                const cata::lua_platform::game_handle handle =
                    raw_handle.as<cata::lua_platform::game_handle>();
                participant.hint = handle.locator();
                if( participant.hint.scope.size() > 64 ||
                    participant.hint.scope.find( '\0' ) != std::string::npos ) {
                    throw std::invalid_argument(
                        "persistent task participant hint scope is invalid" );
                }
                participant.hint.path.clear();
                participant.hint.owner_generation = 0;
                if( handle.kind() == cata::lua_platform::game_handle_kind::creature ) {
                    std::optional<cata::lua_platform::game_handle_error> handle_error;
                    if( handle.subtype_name() == "monster" ) {
                        monster *value = cata::lua_platform::resolve_exact_monster(
                                             handle, owner->handle_runtime(),
                                             detail::runtime_world_generation_storage(), handle_error );
                        if( value == nullptr || !value->uid().is_valid() ||
                            get_creature_tracker().find_by_uid(
                                value->uid().get_value() ).get() != value ) {
                            throw std::invalid_argument(
                                handle_error ? handle_error->message :
                                "persistent task participant is not an exact loaded Monster" );
                        }
                        participant.kind = persistent_task_participant_kind::monster;
                        participant.stable_id = value->uid().get_value();
                    } else {
                        Character *value = cata::lua_platform::resolve_exact_character(
                                               handle, owner->handle_runtime(),
                                               detail::runtime_world_generation_storage(), handle_error );
                        if( value == nullptr || !value->getID().is_valid() ) {
                            throw std::invalid_argument(
                                handle_error ? handle_error->message :
                                "persistent task participant is not an exact Character" );
                        }
                        participant.kind = persistent_task_participant_kind::character;
                        participant.stable_id = value->getID().get_value();
                    }
                } else if( handle.kind() == cata::lua_platform::game_handle_kind::item ) {
                    const cata::lua_platform::native_handle_result<item> value =
                        handle.resolve_item( owner->handle_runtime(),
                                             detail::runtime_world_generation_storage() );
                    if( !value || !value.value->uid().is_valid() ) {
                        throw std::invalid_argument(
                            value.error ? value.error->message :
                            "persistent task participant is not an exact Item" );
                    }
                    participant.kind = persistent_task_participant_kind::item;
                    participant.stable_id = value.value->uid().get_value();
                } else if( handle.kind() == cata::lua_platform::game_handle_kind::vehicle ) {
                    const cata::lua_platform::native_handle_result<vehicle> value =
                        handle.resolve_vehicle( owner->handle_runtime(),
                                                detail::runtime_world_generation_storage() );
                    if( !value || !value.value->uid().is_valid() ||
                        vehicle::find_vehicle_by_uid(
                            get_map(), value.value->uid().get_value() ) != value.value ) {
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
        task.payload = persistent_table_from_lua( payload, api_name );
        task.id = owner->next_task_id++;
        owner->tasks.push_back( task );
        return static_cast<std::int64_t>( task.id );
    };

    sol::table tasks = lua.create_table();
    const auto task_snapshot = []( runtime & owner,
    const persistent_task & task ) {
        const std::int64_t now =
            to_turn<std::int64_t>( calendar::turn );
        const auto handler = owner.handlers.find( task.handler_id );
        const bool handler_available = handler != owner.handlers.end();
        const bool payload_current = handler_available &&
                                     handler->second.payload_version == task.payload_version;
        sol::table result = owner.lua->create_table();
        result["id"] = static_cast<std::int64_t>( task.id );
        result["handler"] = task.handler_id;
        result["due_turn"] = task.due_turn;
        result["remaining_turns"] =
            nonnegative_turn_difference( task.due_turn, now );
        result["overdue_turns"] =
            nonnegative_turn_difference( now, task.due_turn );
        result["recurring"] = task.interval_turns > 0;
        result["interval_turns"] = task.interval_turns;
        result["owner"] = task.owner;
        result["owner_mod_id"] = task.owner_mod_id;
        if( task.actor_character_id ) {
            result["actor_kind"] = "character";
            result["actor_character_id"] = task.actor_character_id->get_value();
            result["actor_item_uid"] = sol::nil;
            result["actor_item_pending"] = false;
            result["actor_monster_uid"] = sol::nil;
            result["actor_monster_pending"] = false;
            result["actor_vehicle_uid"] = sol::nil;
            result["actor_vehicle_pending"] = false;
        } else if( task.actor_item_uid ) {
            result["actor_kind"] = "item";
            result["actor_character_id"] = sol::nil;
            result["actor_item_uid"] = *task.actor_item_uid;
            result["actor_item_pending"] = task.actor_item_pending;
            result["actor_monster_uid"] = sol::nil;
            result["actor_monster_pending"] = false;
            result["actor_vehicle_uid"] = sol::nil;
            result["actor_vehicle_pending"] = false;
        } else if( task.actor_monster_uid ) {
            result["actor_kind"] = "monster";
            result["actor_character_id"] = sol::nil;
            result["actor_item_uid"] = sol::nil;
            result["actor_item_pending"] = false;
            result["actor_monster_uid"] = *task.actor_monster_uid;
            result["actor_monster_pending"] = task.actor_monster_pending;
            result["actor_vehicle_uid"] = sol::nil;
            result["actor_vehicle_pending"] = false;
        } else if( task.actor_vehicle_uid ) {
            result["actor_kind"] = "vehicle";
            result["actor_character_id"] = sol::nil;
            result["actor_item_uid"] = sol::nil;
            result["actor_item_pending"] = false;
            result["actor_monster_uid"] = sol::nil;
            result["actor_monster_pending"] = false;
            result["actor_vehicle_uid"] = *task.actor_vehicle_uid;
            result["actor_vehicle_pending"] = task.actor_vehicle_pending;
        } else {
            result["actor_kind"] = sol::nil;
            result["actor_character_id"] = sol::nil;
            result["actor_item_uid"] = sol::nil;
            result["actor_item_pending"] = false;
            result["actor_monster_uid"] = sol::nil;
            result["actor_monster_pending"] = false;
            result["actor_vehicle_uid"] = sol::nil;
            result["actor_vehicle_pending"] = false;
        }
        sol::table participant_snapshots = owner.lua->create_table();
        for( const persistent_task_participant &participant : task.participants ) {
            sol::table descriptor = owner.lua->create_table();
            descriptor["kind"] =
                persistent_task_participant_kind_name( participant.kind );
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
    };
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
        if( owner->handlers.find( handler ) == owner->handlers.end() ) {
            throw std::runtime_error( "Character turn task references missing handler '" + handler + "'" );
        }
        const std::int64_t now = to_turn<std::int64_t>( calendar::turn );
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
    const auto schedule_avatar_turn = [weak]( const std::int64_t turns,
    const std::string & handler, const bool ensure ) {
        const std::shared_ptr<runtime> owner = weak.lock();
        if( !owner || !owner->world_is_ready || owner->task_migration_active ) {
            throw std::runtime_error( "Avatar turn tasks require an active world" );
        }
        if( owner->handlers.find( handler ) == owner->handlers.end() ) {
            throw std::runtime_error( "Avatar turn task references missing handler '" + handler + "'" );
        }
        const std::int64_t now = to_turn<std::int64_t>( calendar::turn );
        if( turns < std::numeric_limits<int>::min() - now ||
            turns > std::numeric_limits<int>::max() - now ) {
            throw std::invalid_argument( "Avatar turn task delay must fit the game calendar" );
        }
        const time_point due = time_point::from_turn( static_cast<int>( now + turns ) );
        if( ensure ) {
            ensure_avatar_turn_task( due, owner->mod_id, handler );
        } else {
            queue_avatar_turn_task( due, owner->mod_id, handler );
        }
    };
    tasks.set_function( "after_avatar_turn", [schedule_avatar_turn]( const std::int64_t turns,
    const std::string & handler ) {
        schedule_avatar_turn( turns, handler, false );
    } );
    tasks.set_function( "ensure_avatar_turn", [schedule_avatar_turn]( const std::int64_t turns,
    const std::string & handler ) {
        schedule_avatar_turn( turns, handler, true );
    } );
    tasks.set_function( "has_avatar_turn", [weak]( const std::string & handler ) {
        const std::shared_ptr<runtime> owner = weak.lock();
        if( !owner || !owner->world_is_ready ) {
            throw std::runtime_error( "Avatar turn tasks require an active world" );
        }
        return has_avatar_turn_task( owner->mod_id, handler );
    } );
    tasks.set_function( "after", [schedule_persistent_task](
                            const std::int64_t turns,
                            const std::string & handler_id,
                            const sol::object & payload,
                            const sol::optional<std::int64_t> &payload_version,
                            const sol::optional<std::string> &scope,
                            const sol::optional<cata::lua_platform::game_handle> &actor,
    const sol::optional<sol::table> &participants ) {
        return schedule_persistent_task(
                   turns, 0, handler_id, read_optional_table( payload, "tasks.after payload" ),
                   payload_version, scope, actor, participants, "tasks.after" );
    } );
    tasks.set_function( "every", [schedule_persistent_task](
                            const std::int64_t interval_turns,
                            const std::string & handler_id,
                            const sol::object & payload,
                            const sol::optional<std::int64_t> &payload_version,
                            const sol::optional<std::string> &scope,
                            const sol::optional<cata::lua_platform::game_handle> &actor,
    const sol::optional<sol::table> &participants ) {
        if( interval_turns <= 0 ) {
            throw std::runtime_error( "task interval must be positive" );
        }
        return schedule_persistent_task(
                   interval_turns, interval_turns,
                   handler_id, read_optional_table( payload, "tasks.every payload" ), payload_version,
                   scope, actor, participants, "tasks.every" );
    } );
    tasks.set_function( "cancel", [weak]( std::int64_t id ) {
        const std::shared_ptr<runtime> owner = weak.lock();
        if( !owner || !owner->world_is_ready ) {
            throw std::runtime_error( "persistent tasks are only available after world_ready" );
        }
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
    tasks.set_function( "get", [weak, task_snapshot](
    sol::this_state state, const std::int64_t id ) {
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
        return sol::make_object(
                   lua_state, task_snapshot( *owner, snapshot ) );
    } );
    tasks.set_function( "next", [weak, task_snapshot](
                            sol::this_state state, const std::string & handler_id,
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
                std::tie( task.due_turn, task.id ) <
                std::tie( next->due_turn, next->id ) ) {
                next = &task;
            }
        }
        sol::state_view lua_state( state );
        if( next == nullptr ) {
            return sol::make_object( lua_state, sol::nil );
        }
        const persistent_task snapshot = *next;
        return sol::make_object(
                   lua_state, task_snapshot( *owner, snapshot ) );
    } );
    tasks.set_function( "list", [weak, task_snapshot](
                            sol::this_state state,
                            const sol::optional<std::string> &handler_id,
                            const sol::optional<std::string> &scope,
    const sol::optional<std::int64_t> &requested_limit ) {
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
            return std::tie( lhs->due_turn, lhs->id ) <
                   std::tie( rhs->due_turn, rhs->id );
        } );
        const std::size_t returned = std::min(
                                         matches.size(),
                                         static_cast<std::size_t>( limit ) );
        // Copy only the selected page, before allocations can invalidate any
        // pointer into owner->tasks. Remaining matches are never dereferenced.
        std::vector<persistent_task> snapshots;
        snapshots.reserve( returned );
        for( std::size_t index = 0; index < returned; ++index ) {
            snapshots.push_back( *matches[index] );
        }
        sol::state_view lua_state( state );
        sol::table entries = lua_state.create_table(
                                 static_cast<int>( returned ), 0 );
        for( std::size_t index = 0; index < returned; ++index ) {
            entries[index + 1] =
                task_snapshot( *owner, snapshots[index] );
        }
        sol::table result = lua_state.create_table();
        result["items"] = std::move( entries );
        result["total"] = matches.size();
        result["returned"] = returned;
        result["limit"] = limit;
        result["truncated"] = returned < matches.size();
        return result;
    } );
    ccb["tasks"] = std::move( tasks );

}
} // namespace cata::lua_platform

#endif // CATA_ENABLE_LUA_PLATFORM
