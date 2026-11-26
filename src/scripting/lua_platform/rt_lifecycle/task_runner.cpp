#include "lua_platform_runtime_internal.h"

#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM

#include "lua_platform_values.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <filesystem>
#include <limits>
#include <map>
#include <optional>
#include <ostream>
#include <set>
#include <sstream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <tuple>
#include <utility>
#include <vector>

#include "calendar.h"
#include "cata_path.h"
#include "cata_scope_helpers.h"
#include "character_action_guard.h"
#include "safe_reference.h"
#include "creature_tracker.h"
#include "debug.h"
#include "effect.h"
#include "filesystem.h"
#include "flexbuffer_json.h"
#include "json.h"
#include "json_loader.h"
#include "lua_platform_dialogue.h"
#include "lua_platform_bindings_coords.h"
#include "lua_platform_character_tasks.h"
#include "lua_platform_hordes.h"
#include "lua_platform_overmap.h"
#include "lua_platform_trade.h"
#include "lua_platform_world.h"
#include "messages.h"
#include "monster.h"
#include "path_info.h"
#include "translations.h"
#include "vehicle.h"
#include "worldfactory.h"
#include <cata_utility.h>
#include <character_id.h>
#include <enums.h>
#include <item_location.h>
#include <item_uid.h>
#include <lua_platform_handle.h>
#include <lua_platform_runtime.h>
#include <lua_platform_state.h>
#include <math_parser_diag_value.h>
#include <memory_fast.h>
#include <monster_uid.h>
#include <vehicle_uid.h>
#include <cctype>
#include <cstddef>
#include <exception>
#include <functional>
#include <iterator>
#include <memory>
#include <system_error>
#include <unordered_map>
#include "lua_platform_sol.h"
#include "scripting/lua_platform/rt_lifecycle/rt_lifecycle_internal.h"

namespace cata::lua_platform
{
using namespace rt_lifecycle_detail;

using detail::callback_scope;
using detail::dispatch_lifecycle;
using detail::migrate_task_payload;
using detail::persistent_item_hint;
using detail::persistent_task_item_hint;
using detail::platform_creature_handle;
using detail::platform_event_character;
using detail::platform_item_handle;
using detail::platform_vehicle_handle;
using detail::report_callback_error;

void runtime_process_tasks()
{
    const std::int64_t now = to_turn<std::int64_t>( calendar::turn );
    for( const std::shared_ptr<runtime> &owner : detail::active_runtime_values() ) {
        if( !owner || !owner->world_is_ready ) {
            continue;
        }
        std::set<std::uint64_t> retired_task_ids;
        for( persistent_task &task : owner->tasks ) {
            if( task.owner_mod_id.empty() ) {
                task.owner_mod_id = owner->mod_id;
            }
            if( task.owner_mod_id != owner->mod_id ) {
                DebugLog( D_ERROR, D_MAIN ) << "Discarding Lua-first task " << task.id
                                            << " because its owner Mod does not match runtime '"
                                            << owner->mod_id << "'";
                retired_task_ids.insert( task.id );
                continue;
            }
            const int actor_identity_count =
                static_cast<int>( task.actor_character_id.has_value() ) +
                static_cast<int>( task.actor_item_uid.has_value() ) +
                static_cast<int>( task.actor_monster_uid.has_value() ) +
                static_cast<int>( task.actor_vehicle_uid.has_value() );
            if( actor_identity_count > 1 ) {
                DebugLog( D_ERROR, D_MAIN ) << "Discarding Lua-first task " << task.id
                                            << " because it has multiple actor identities";
                retired_task_ids.insert( task.id );
                continue;
            }
            const auto handler = owner->handlers.find( task.handler_id );
            if( handler == owner->handlers.end() ) {
                DebugLog( D_WARNING, D_MAIN ) << "Discarding Lua-first task " << task.id
                                              << " for missing handler '" << owner->mod_id
                                              << ':' << task.handler_id << "'";
                retired_task_ids.insert( task.id );
                continue;
            }
            if( handler->second.payload_version == task.payload_version ) {
                continue;
            }
            std::string migration_error;
            if( !migrate_task_payload( *owner, task, migration_error ) ) {
                DebugLog( D_WARNING, D_MAIN ) << "Discarding Lua-first task " << task.id
                                              << " with unmigrated payload for '"
                                              << owner->mod_id << ':' << task.handler_id
                                              << "': " << migration_error;
                retired_task_ids.insert( task.id );
            }
        }
        if( !retired_task_ids.empty() ) {
            owner->tasks.erase( std::remove_if(
                                    owner->tasks.begin(), owner->tasks.end(),
            [&retired_task_ids]( const persistent_task & task ) {
                return retired_task_ids.count( task.id ) != 0;
            } ), owner->tasks.end() );
            ::add_msg( m_warning, n_gettext(
                           "Lua Mod '%s' discarded %zu persistent task.  See debug.log for details.",
                           "Lua Mod '%s' discarded %zu persistent tasks.  See debug.log for details.",
                           retired_task_ids.size() ), owner->mod_id, retired_task_ids.size() );
        }
        // Snapshot this pass, but keep unstarted tasks cancellable and visible
        // to queries until immediately before their own dispatch.
        std::vector<persistent_task> due;
        for( const persistent_task &task : owner->tasks ) {
            const auto handler = owner->handlers.find( task.handler_id );
            if( task.due_turn <= now && handler != owner->handlers.end() &&
                handler->second.payload_version == task.payload_version ) {
                due.push_back( task );
            }
        }
        std::sort( due.begin(), due.end(), []( const persistent_task & lhs,
        const persistent_task & rhs ) {
            return std::tie( lhs.due_turn, lhs.id ) < std::tie( rhs.due_turn, rhs.id );
        } );
        for( const persistent_task &task : due ) {
            const auto pending = std::find_if( owner->tasks.begin(), owner->tasks.end(),
            [&task]( const persistent_task & candidate ) {
                return candidate.id == task.id;
            } );
            if( pending == owner->tasks.end() ) {
                continue; // A preceding callback cancelled this task.
            }
            owner->tasks.erase( pending );
            const auto handler = owner->handlers.find( task.handler_id );
            if( handler == owner->handlers.end() ) {
                DebugLog( D_ERROR, D_MAIN ) << "Discarding Lua-first task " << task.id
                                            << " for missing handler '" << owner->mod_id
                                            << ":" << task.handler_id << "'";
                continue;
            }
            if( handler->second.payload_version != task.payload_version ) {
                // Invalid tasks are retired before due selection.  Keep this
                // guard for corrupted in-memory input copied into the due list.
                DebugLog( D_ERROR, D_MAIN ) << "Discarding Lua-first task " << task.id
                                            << " because payload version "
                                            << task.payload_version << " does not match handler version "
                                            << handler->second.payload_version;
                continue;
            }
            const auto state_id = task.state_character_id ? task.state_character_id :
                                  task.actor_character_id;
            Character *state_actor = state_id ? platform_event_character( *state_id ) : nullptr;
            if( state_id && !state_actor ) {
                // An unloaded player is not the host. Keep its work pending.
                if( now <= std::numeric_limits<std::int64_t>::max() - persistent_participant_task_retry_turns ) {
                    persistent_task retry = task;
                    retry.due_turn = now + persistent_participant_task_retry_turns;
                    owner->tasks.push_back( std::move( retry ) );
                }
                continue;
            }
            callback_scope task_scope( *owner );
            if( state_actor ) {
                owner->callback_character = platform_creature_handle( *owner, *state_actor );
            } else {
                // A world task does not inherit an incidental caller's actor.
                owner->callback_character.reset();
            }
            std::optional<cata::lua_platform::game_handle> actor_handle;
            if( task.actor_character_id ) {
                Character *actor_character = platform_event_character(
                                                 *task.actor_character_id );
                if( actor_character == nullptr ) {
                    DebugLog( D_WARNING, D_MAIN )
                            << "Discarding Lua-first task " << task.id
                            << " because Character "
                            << task.actor_character_id->get_value()
                            << " is no longer available";
                    continue;
                }
                actor_handle = platform_creature_handle( *owner, *actor_character );
            } else if( task.actor_item_uid ) {
                item_location actor_item = find_item_by_uid(
                                               *task.actor_item_uid,
                                               persistent_task_item_hint( task ) );
                if( !actor_item ) {
                    if( now > std::numeric_limits<std::int64_t>::max() -
                        persistent_item_task_retry_turns ) {
                        DebugLog( D_ERROR, D_MAIN )
                                << "Stopping Lua-first Item task " << task.id
                                << " because its retry due turn would overflow";
                    } else {
                        persistent_task retry = task;
                        retry.due_turn = now + persistent_item_task_retry_turns;
                        retry.actor_item_pending = true;
                        owner->tasks.push_back( std::move( retry ) );
                    }
                    continue;
                }
                const cata::lua_platform::game_handle_locator stored_hint =
                    task.actor_item_hint.value_or(
                        cata::lua_platform::game_handle_locator{} );
                actor_handle = platform_item_handle( *owner, actor_item, stored_hint );
            } else if( task.actor_monster_uid ) {
                const shared_ptr_fast<monster> actor_monster =
                    get_creature_tracker().find_by_uid( *task.actor_monster_uid );
                if( !actor_monster ) {
                    if( now > std::numeric_limits<std::int64_t>::max() -
                        persistent_monster_task_retry_turns ) {
                        DebugLog( D_ERROR, D_MAIN )
                                << "Stopping Lua-first Monster task " << task.id
                                << " because its retry due turn would overflow";
                    } else {
                        persistent_task retry = task;
                        retry.due_turn = now + persistent_monster_task_retry_turns;
                        retry.actor_monster_pending = true;
                        owner->tasks.push_back( std::move( retry ) );
                    }
                    continue;
                }
                actor_handle = platform_creature_handle( *owner, *actor_monster );
            } else if( task.actor_vehicle_uid ) {
                vehicle *actor_vehicle = vehicle::find_vehicle_by_uid(
                                             get_map(), *task.actor_vehicle_uid );
                if( actor_vehicle == nullptr ) {
                    if( now > std::numeric_limits<std::int64_t>::max() -
                        persistent_vehicle_task_retry_turns ) {
                        DebugLog( D_ERROR, D_MAIN )
                                << "Stopping Lua-first Vehicle task " << task.id
                                << " because its retry due turn would overflow";
                    } else {
                        persistent_task retry = task;
                        retry.due_turn = now + persistent_vehicle_task_retry_turns;
                        retry.actor_vehicle_pending = true;
                        owner->tasks.push_back( std::move( retry ) );
                    }
                    continue;
                }
                actor_handle = platform_vehicle_handle( *owner, *actor_vehicle );
            }
            persistent_task dispatch_task = task;
            if( actor_handle ) {
                if( dispatch_task.actor_item_uid ) {
                    dispatch_task.actor_item_pending = false;
                    dispatch_task.actor_item_hint = actor_handle->locator();
                } else if( dispatch_task.actor_monster_uid ) {
                    dispatch_task.actor_monster_pending = false;
                    dispatch_task.actor_monster_hint = actor_handle->locator();
                } else if( dispatch_task.actor_vehicle_uid ) {
                    dispatch_task.actor_vehicle_pending = false;
                    dispatch_task.actor_vehicle_hint = actor_handle->locator();
                }
            }
            sol::table participant_handles = owner->lua->create_table();
            bool participant_missing = false;
            for( persistent_task_participant &participant : dispatch_task.participants ) {
                std::optional<cata::lua_platform::game_handle> participant_handle;
                switch( participant.kind ) {
                    case persistent_task_participant_kind::character: {
                        if( participant.stable_id <= 0 ||
                            participant.stable_id > std::numeric_limits<int>::max() ) {
                            participant_missing = true;
                            participant.pending = true;
                            break;
                        }
                        Character *value = platform_event_character(
                                               character_id( static_cast<int>(
                                                       participant.stable_id ) ) );
                        if( value != nullptr ) {
                            participant_handle = platform_creature_handle( *owner, *value );
                        }
                        break;
                    }
                    case persistent_task_participant_kind::item: {
                        item_location value = find_item_by_uid(
                                                  participant.stable_id,
                                                  persistent_item_hint( participant.hint ) );
                        if( value ) {
                            participant_handle = platform_item_handle(
                                                     *owner, value, participant.hint );
                        }
                        break;
                    }
                    case persistent_task_participant_kind::monster: {
                        const shared_ptr_fast<monster> value =
                            get_creature_tracker().find_by_uid( participant.stable_id );
                        if( value ) {
                            participant_handle = platform_creature_handle( *owner, *value );
                        }
                        break;
                    }
                    case persistent_task_participant_kind::vehicle: {
                        vehicle *value = vehicle::find_vehicle_by_uid(
                                             get_map(), participant.stable_id );
                        if( value != nullptr ) {
                            participant_handle = platform_vehicle_handle( *owner, *value );
                        }
                        break;
                    }
                }
                if( !participant_handle ) {
                    participant.pending = true;
                    participant_missing = true;
                    continue;
                }
                participant.pending = false;
                participant.hint = participant_handle->locator();
                participant_handles[participant.role] = *participant_handle;
            }
            if( participant_missing ) {
                if( now > std::numeric_limits<std::int64_t>::max() -
                    persistent_participant_task_retry_turns ) {
                    DebugLog( D_ERROR, D_MAIN )
                            << "Stopping Lua-first participant task " << task.id
                            << " because its retry due turn would overflow";
                } else {
                    dispatch_task.due_turn =
                        now + persistent_participant_task_retry_turns;
                    owner->tasks.push_back( std::move( dispatch_task ) );
                }
                continue;
            }
            std::optional<std::int64_t> next_due_turn;
            if( task.interval_turns > 0 ) {
                if( now > std::numeric_limits<std::int64_t>::max() -
                    task.interval_turns ) {
                    DebugLog( D_ERROR, D_MAIN )
                            << "Stopping Lua-first recurring task " << task.id
                            << " because its next due turn would overflow";
                } else {
                    persistent_task next = dispatch_task;
                    next.due_turn = now + task.interval_turns;
                    next.actor_item_pending = false;
                    if( task.actor_item_uid && actor_handle ) {
                        next.actor_item_hint = actor_handle->locator();
                    }
                    next.actor_monster_pending = false;
                    if( task.actor_monster_uid && actor_handle ) {
                        next.actor_monster_hint = actor_handle->locator();
                    }
                    next.actor_vehicle_pending = false;
                    if( task.actor_vehicle_uid && actor_handle ) {
                        next.actor_vehicle_hint = actor_handle->locator();
                    }
                    next_due_turn = next.due_turn;
                    owner->tasks.push_back( std::move( next ) );
                }
            }
            sol::table payload = owner->lua->create_table();
            payload["id"] = static_cast<std::int64_t>( task.id );
            payload["due_turn"] = task.due_turn;
            payload["overdue_turns"] = nonnegative_turn_difference( now, task.due_turn );
            payload["recurring"] = task.interval_turns > 0;
            payload["interval_turns"] = task.interval_turns;
            if( next_due_turn ) {
                payload["next_due_turn"] = *next_due_turn;
            } else {
                payload["next_due_turn"] = sol::nil;
            }
            payload["owner"] = task.owner;
            payload["owner_mod_id"] = task.owner_mod_id;
            payload["participants"] = std::move( participant_handles );
            if( actor_handle ) {
                payload["actor"] = *actor_handle;
                if( task.actor_character_id ) {
                    payload["actor_kind"] = "character";
                    payload["actor_character_id"] =
                        task.actor_character_id->get_value();
                    payload["actor_item_uid"] = sol::nil;
                    payload["actor_monster_uid"] = sol::nil;
                    payload["actor_vehicle_uid"] = sol::nil;
                } else if( task.actor_item_uid ) {
                    payload["actor_kind"] = "item";
                    payload["actor_character_id"] = sol::nil;
                    payload["actor_item_uid"] = *task.actor_item_uid;
                    payload["actor_monster_uid"] = sol::nil;
                    payload["actor_vehicle_uid"] = sol::nil;
                } else if( task.actor_monster_uid ) {
                    payload["actor_kind"] = "monster";
                    payload["actor_character_id"] = sol::nil;
                    payload["actor_item_uid"] = sol::nil;
                    payload["actor_monster_uid"] = *task.actor_monster_uid;
                    payload["actor_vehicle_uid"] = sol::nil;
                } else {
                    payload["actor_kind"] = "vehicle";
                    payload["actor_character_id"] = sol::nil;
                    payload["actor_item_uid"] = sol::nil;
                    payload["actor_monster_uid"] = sol::nil;
                    payload["actor_vehicle_uid"] = *task.actor_vehicle_uid;
                }
            } else {
                payload["actor"] = sol::nil;
                payload["actor_kind"] = sol::nil;
                payload["actor_character_id"] = sol::nil;
                payload["actor_item_uid"] = sol::nil;
                payload["actor_monster_uid"] = sol::nil;
                payload["actor_vehicle_uid"] = sol::nil;
            }
            payload["payload_version"] = task.payload_version;
            payload["payload"] = persistent_table( *owner->lua, task.payload );
            sol::protected_function callback = handler->second.callback;
            const sol::protected_function_result result = callback( payload );
            if( !result.valid() ) {
                report_callback_error( *owner, task.handler_id, result,
                                       "task " + std::to_string( task.id ) +
                                       ", scope=" + task.owner +
                                       ", due_turn=" + std::to_string( task.due_turn ) );
            } else if( next_due_turn && result.return_count() > 0 &&
                       result.get_type() == sol::type::boolean &&
                       !result.get<bool>() ) {
                owner->tasks.erase( std::remove_if(
                                        owner->tasks.begin(), owner->tasks.end(),
                [&task]( const persistent_task & candidate ) {
                    return candidate.id == task.id;
                } ), owner->tasks.end() );
            }
        }
    }
}

} // namespace cata::lua_platform

#endif // CATA_ENABLE_LUA_PLATFORM
