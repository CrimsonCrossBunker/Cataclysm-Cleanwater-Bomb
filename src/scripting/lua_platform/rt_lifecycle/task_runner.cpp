#include "scripting/lua_platform/lua_platform_runtime_internal.h"

#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM

#include "scripting/lua_platform/lua_platform_values.h"
#include "scripting/lua_platform/rt_lifecycle/task_migration.h"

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

#include "domains/systems/calendar.h"
#include "domains/systems/cata_path.h"
#include "domains/systems/cata_scope_helpers.h"
#include "domains/character/character_action_guard.h"
#include "domains/systems/safe_reference.h"
#include "sim/world/world_runtime.h"
#include "domains/creatures/creature_tracker.h"
#include "domains/systems/debug.h"
#include "domains/character/effect.h"
#include "domains/systems/filesystem.h"
#include "domains/systems/flexbuffer_json.h"
#include "domains/systems/json.h"
#include "domains/systems/json_loader.h"
#include "scripting/lua_platform/lua_platform_dialogue.h"
#include "scripting/lua_platform/lua_platform_bindings_coords.h"
#include "scripting/lua_platform/lua_platform_character_tasks.h"
#include "scripting/lua_platform/lua_platform_hordes.h"
#include "scripting/lua_platform/lua_platform_overmap.h"
#include "scripting/lua_platform/lua_platform_trade.h"
#include "scripting/lua_platform/lua_platform_world.h"
#include "domains/systems/messages.h"
#include "domains/creatures/monster.h"
#include "domains/systems/path_info.h"
#include "domains/systems/translations.h"
#include "domains/vehicles/vehicle.h"
#include "domains/game/worldfactory.h"
#include "domains/systems/cata_utility.h"
#include "domains/character/character_id.h"
#include "domains/systems/enums.h"
#include "domains/items/item_location.h"
#include "domains/items/item_uid.h"
#include "scripting/lua_platform/lua_error_reporter.h"
#include "scripting/lua_platform/lua_platform_handle.h"
#include "scripting/lua_platform/lua_platform_runtime.h"
#include "scripting/lua_platform/lua_platform_state.h"
#include "domains/systems/math_parser_diag_value.h"
#include "domains/systems/memory_fast.h"
#include "domains/creatures/monster_uid.h"
#include "domains/vehicles/vehicle_uid.h"
#include <cctype>
#include <cstddef>
#include <exception>
#include <functional>
#include <iterator>
#include <memory>
#include <system_error>
#include <unordered_map>
#include "scripting/lua_platform/lua_platform_sol.h"
#include "sim/world/world_runtime.h"
#include "scripting/lua_platform/rt_lifecycle/rt_lifecycle_internal.h"
#include "domains/character/character.h"
#include "domains/creatures/creature.h"
#include "domains/npc/npc.h"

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

namespace
{

void retire_invalid_tasks( runtime &owner )
{
    std::set<std::pair<std::string, std::uint64_t>> retired_task_keys;
    for( persistent_task &task : owner.tasks ) {
        if( task.owner_mod_id.empty() ) {
            task.owner_mod_id = owner.mod_id;
        }
        if( task.owner_mod_id != owner.mod_id ) {
            detail::report_lua_error( owner, task.handler_id, "task_retire",
                                      "Discarding task " + std::to_string( task.id ) +
                                      " because owner Mod '" + task.owner_mod_id +
                                      "' does not match runtime '" + owner.mod_id + "'" );
            retired_task_keys.emplace( task.owner, task.id );
            continue;
        }
        const int actor_identity_count =
            static_cast<int>( task.actor_character_id.has_value() ) +
            static_cast<int>( task.actor_item_uid.has_value() ) +
            static_cast<int>( task.actor_monster_uid.has_value() ) +
            static_cast<int>( task.actor_vehicle_uid.has_value() );
        if( actor_identity_count > 1 ) {
            detail::report_lua_error( owner, task.handler_id, "task_retire",
                                      "Discarding task " + std::to_string( task.id ) +
                                      " because it has multiple actor identities" );
            retired_task_keys.emplace( task.owner, task.id );
            continue;
        }
        const auto handler = owner.handlers.find( task.handler_id );
        if( handler == owner.handlers.end() ) {
            DebugLog( D_WARNING, D_MAIN ) << "Discarding Lua-first task " << task.id
                                          << " for missing handler '" << owner.mod_id
                                          << ':' << task.handler_id << "'";
            retired_task_keys.emplace( task.owner, task.id );
            continue;
        }
        if( handler->second.payload_version == task.payload_version ) {
            continue;
        }
        std::string migration_error;
        if( !migrate_task_payload( owner, task, migration_error ) ) {
            DebugLog( D_WARNING, D_MAIN ) << "Discarding Lua-first task " << task.id
                                          << " with unmigrated payload for '"
                                          << owner.mod_id << ':' << task.handler_id
                                          << "': " << migration_error;
            retired_task_keys.emplace( task.owner, task.id );
        }
    }
    if( !retired_task_keys.empty() ) {
        owner.tasks.erase( std::remove_if(
                               owner.tasks.begin(), owner.tasks.end(),
        [&retired_task_keys]( const persistent_task & task ) {
            return retired_task_keys.count( { task.owner, task.id } ) != 0;
        } ), owner.tasks.end() );
        ccb::sim::messages::push(
            owner.world_runtime, m_warning, n_gettext(
                "Lua Mod '%s' discarded %zu persistent task.  See debug.log for details.",
                "Lua Mod '%s' discarded %zu persistent tasks.  See debug.log for details.",
                retired_task_keys.size() ), owner.mod_id, retired_task_keys.size() );
    }
}

bool resolve_task_actor( runtime &owner, const persistent_task &task, const std::int64_t now,
                         std::optional<game_handle> &actor_handle )
{
    if( task.actor_character_id ) {
        Character *actor_character = platform_event_character(
                                         owner.world_runtime, *task.actor_character_id );
        if( actor_character == nullptr ) {
            DebugLog( D_WARNING, D_MAIN )
                    << "Discarding Lua-first task " << task.id
                    << " because Character " << task.actor_character_id->get_value()
                    << " is no longer available";
            return false;
        }
        actor_handle = platform_creature_handle( owner, *actor_character );
    } else if( task.actor_item_uid ) {
        item_location actor_item = find_item_by_uid(
                                       owner.world_runtime, *task.actor_item_uid,
                                       persistent_task_item_hint( task ) );
        if( !actor_item ) {
            if( now > std::numeric_limits<std::int64_t>::max() -
                persistent_item_task_retry_turns ) {
                detail::report_lua_error( owner, task.handler_id, "task",
                                          "Stopping Item task " + std::to_string( task.id ) +
                                          " because its retry due turn would overflow" );
            } else {
                persistent_task retry = task;
                retry.due_turn = now + persistent_item_task_retry_turns;
                retry.actor_item_pending = true;
                owner.tasks.push_back( std::move( retry ) );
            }
            return false;
        }
        const game_handle_locator stored_hint =
            task.actor_item_hint.value_or( game_handle_locator{} );
        actor_handle = platform_item_handle( owner, actor_item, stored_hint );
    } else if( task.actor_monster_uid ) {
        const shared_ptr_fast<monster> actor_monster =
            ( owner.world_runtime != nullptr && owner.world_runtime->creatures() != nullptr )
            ? owner.world_runtime->creatures()->find_by_uid( *task.actor_monster_uid )
            : shared_ptr_fast<monster> {};
        if( !actor_monster ) {
            if( now > std::numeric_limits<std::int64_t>::max() -
                persistent_monster_task_retry_turns ) {
                detail::report_lua_error( owner, task.handler_id, "task",
                                          "Stopping Monster task " + std::to_string( task.id ) +
                                          " because its retry due turn would overflow" );
            } else {
                persistent_task retry = task;
                retry.due_turn = now + persistent_monster_task_retry_turns;
                retry.actor_monster_pending = true;
                owner.tasks.push_back( std::move( retry ) );
            }
            return false;
        }
        actor_handle = platform_creature_handle( owner, *actor_monster );
    } else if( task.actor_vehicle_uid ) {
        vehicle *actor_vehicle =
            ( owner.world_runtime != nullptr &&
              owner.world_runtime->active_map_context() != nullptr )
            ? vehicle::find_vehicle_by_uid(
                owner.world_runtime->current_map(), *task.actor_vehicle_uid )
            : nullptr;
        if( actor_vehicle == nullptr ) {
            if( now > std::numeric_limits<std::int64_t>::max() -
                persistent_vehicle_task_retry_turns ) {
                detail::report_lua_error( owner, task.handler_id, "task",
                                          "Stopping Vehicle task " + std::to_string( task.id ) +
                                          " because its retry due turn would overflow" );
            } else {
                persistent_task retry = task;
                retry.due_turn = now + persistent_vehicle_task_retry_turns;
                retry.actor_vehicle_pending = true;
                owner.tasks.push_back( std::move( retry ) );
            }
            return false;
        }
        actor_handle = platform_vehicle_handle( owner, *actor_vehicle );
    }
    return true;
}

bool resolve_task_participants( runtime &owner, persistent_task &dispatch_task,
                                const std::int64_t now, sol::table &participant_handles )
{
    bool participant_missing = false;
    for( persistent_task_participant &participant : dispatch_task.participants ) {
        std::optional<game_handle> participant_handle;
        switch( participant.kind ) {
            case persistent_task_participant_kind::character: {
                if( participant.stable_id <= 0 ||
                    participant.stable_id > std::numeric_limits<int>::max() ) {
                    participant_missing = true;
                    participant.pending = true;
                    break;
                }
                Character *value = platform_event_character(
                                       owner.world_runtime,
                                       character_id( static_cast<int>( participant.stable_id ) ) );
                if( value != nullptr ) {
                    participant_handle = platform_creature_handle( owner, *value );
                }
                break;
            }
            case persistent_task_participant_kind::item: {
                item_location value = find_item_by_uid(
                                          owner.world_runtime,
                                          participant.stable_id,
                                          persistent_item_hint( participant.hint ) );
                if( value ) {
                    participant_handle = platform_item_handle( owner, value, participant.hint );
                }
                break;
            }
            case persistent_task_participant_kind::monster: {
                const shared_ptr_fast<monster> value =
                    ( owner.world_runtime != nullptr && owner.world_runtime->creatures() != nullptr )
                    ? owner.world_runtime->creatures()->find_by_uid( participant.stable_id )
                    : shared_ptr_fast<monster> {};
                if( value ) {
                    participant_handle = platform_creature_handle( owner, *value );
                }
                break;
            }
            case persistent_task_participant_kind::vehicle: {
                vehicle *value =
                    ( owner.world_runtime != nullptr &&
                      owner.world_runtime->active_map_context() != nullptr )
                    ? vehicle::find_vehicle_by_uid(
                        owner.world_runtime->current_map(), participant.stable_id )
                    : nullptr;
                if( value != nullptr ) {
                    participant_handle = platform_vehicle_handle( owner, *value );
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
            detail::report_lua_error( owner, dispatch_task.handler_id, "task",
                                      "Stopping participant task " + std::to_string( dispatch_task.id ) +
                                      " because its retry due turn would overflow" );
        } else {
            dispatch_task.due_turn = now + persistent_participant_task_retry_turns;
            owner.tasks.push_back( std::move( dispatch_task ) );
        }
        return false;
    }
    return true;
}

std::optional<std::int64_t> schedule_recurring_next_turn(
    runtime &owner, const persistent_task &task, const persistent_task &dispatch_task,
    const std::optional<game_handle> &actor_handle, const std::int64_t now )
{
    if( task.interval_turns <= 0 ) {
        return std::nullopt;
    }
    if( now > std::numeric_limits<std::int64_t>::max() - task.interval_turns ) {
        detail::report_lua_error( owner, task.handler_id, "task",
                                  "Stopping recurring task " + std::to_string( task.id ) +
                                  " because its next due turn would overflow" );
        return std::nullopt;
    }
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
    const std::int64_t next_due = next.due_turn;
    owner.tasks.push_back( std::move( next ) );
    return next_due;
}

sol::table build_task_dispatch_payload(
    runtime &owner, const persistent_task &task, const std::int64_t now,
    const std::optional<std::int64_t> &next_due_turn, sol::table participant_handles,
    const std::optional<game_handle> &actor_handle )
{
    sol::table payload = owner.lua->create_table();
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
    payload["actor"] = sol::nil;
    payload["actor_kind"] = sol::nil;
    payload["actor_character_id"] = sol::nil;
    payload["actor_item_uid"] = sol::nil;
    payload["actor_monster_uid"] = sol::nil;
    payload["actor_vehicle_uid"] = sol::nil;
    if( actor_handle ) {
        payload["actor"] = *actor_handle;
        if( task.actor_character_id ) {
            payload["actor_kind"] = "character";
            payload["actor_character_id"] = task.actor_character_id->get_value();
        } else if( task.actor_item_uid ) {
            payload["actor_kind"] = "item";
            payload["actor_item_uid"] = *task.actor_item_uid;
        } else if( task.actor_monster_uid ) {
            payload["actor_kind"] = "monster";
            payload["actor_monster_uid"] = *task.actor_monster_uid;
        } else {
            payload["actor_kind"] = "vehicle";
            payload["actor_vehicle_uid"] = *task.actor_vehicle_uid;
        }
    }
    payload["payload_version"] = task.payload_version;
    payload["payload"] = persistent_table( *owner.lua, task.payload );
    return payload;
}

void dispatch_due_task( runtime &owner, const persistent_task &task, const std::int64_t now )
{
    const auto pending = std::find_if( owner.tasks.begin(), owner.tasks.end(),
    [&task]( const persistent_task & candidate ) {
        return candidate.id == task.id && candidate.owner == task.owner;
    } );
    if( pending == owner.tasks.end() ) {
        return; // A preceding callback cancelled this task.
    }
    owner.tasks.erase( pending );
    const auto handler = owner.handlers.find( task.handler_id );
    if( handler == owner.handlers.end() ) {
        detail::report_lua_error( owner, task.handler_id, "task",
                                  "Discarding task " + std::to_string( task.id ) +
                                  " for missing handler" );
        return;
    }
    if( handler->second.payload_version != task.payload_version ) {
        detail::report_lua_error( owner, task.handler_id, "task",
                                  "Discarding task " + std::to_string( task.id ) +
                                  " because payload version " + std::to_string( task.payload_version ) +
                                  " does not match handler version " +
                                  std::to_string( handler->second.payload_version ) );
        return;
    }
    const auto state_id = task.state_character_id ? task.state_character_id :
                          task.actor_character_id;
    Character *state_actor = state_id ?
                             platform_event_character( owner.world_runtime, *state_id ) : nullptr;
    if( state_id && !state_actor ) {
        // An unloaded player is not the host. Keep its work pending.
        if( now <= std::numeric_limits<std::int64_t>::max() -
            persistent_participant_task_retry_turns ) {
            persistent_task retry = task;
            retry.due_turn = now + persistent_participant_task_retry_turns;
            owner.tasks.push_back( std::move( retry ) );
        }
        return;
    }
    callback_scope task_scope( owner );
    if( state_actor ) {
        owner.callback_character = platform_creature_handle( owner, *state_actor );
    } else {
        // A world task does not inherit an incidental caller's actor.
        owner.callback_character.reset();
    }
    std::optional<game_handle> actor_handle;
    if( !resolve_task_actor( owner, task, now, actor_handle ) ) {
        return;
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
    sol::table participant_handles = owner.lua->create_table();
    if( !resolve_task_participants( owner, dispatch_task, now, participant_handles ) ) {
        return;
    }
    const std::optional<std::int64_t> next_due_turn =
        schedule_recurring_next_turn( owner, task, dispatch_task, actor_handle, now );
    if( task.handler_id == "__ccb_hook_task" ) {
        rt_lifecycle_detail::dispatch_persistent_hook_task(
            owner, task, actor_handle, participant_handles );
        return;
    }
    sol::table payload = build_task_dispatch_payload(
                             owner, task, now, next_due_turn,
                             std::move( participant_handles ), actor_handle );
    sol::protected_function callback = handler->second.callback;
    const sol::protected_function_result result =
        detail::call_protected_with_traceback( callback, payload );
    if( !result.valid() ) {
        report_callback_error( owner, task.handler_id, result,
                               "task " + std::to_string( task.id ) +
                               ", scope=" + task.owner +
                               ", due_turn=" + std::to_string( task.due_turn ) );
    } else if( next_due_turn && result.return_count() > 0 &&
               result.get_type() == sol::type::boolean && !result.get<bool>() ) {
        owner.tasks.erase( std::remove_if(
                               owner.tasks.begin(), owner.tasks.end(),
        [&task]( const persistent_task & candidate ) {
            return candidate.id == task.id && candidate.owner == task.owner;
        } ), owner.tasks.end() );
    }
}

} // namespace

void runtime_process_tasks()
{
    rt_lifecycle_detail::migrate_registered_task_handlers( detail::active_runtime_values() );
    for( const std::shared_ptr<runtime> &owner : detail::active_runtime_values() ) {
        if( !owner || !owner->world_is_ready ) {
            continue;
        }
        const std::int64_t now = to_turn<std::int64_t>( calendar::now( owner->world_runtime ) );
        retire_invalid_tasks( *owner );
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
            dispatch_due_task( *owner, task, now );
        }
    }
}

void runtime_step_incremental_gc()
{
    constexpr int step_kb = 8;
    for( const std::shared_ptr<runtime> &owner : detail::active_runtime_values() ) {
        if( !owner || !owner->world_is_ready || !owner->lua || owner->callback_depth != 0 ) {
            continue;
        }
        lua_State *const lua = owner->lua->lua_state();
        if( !owner->gc_inc_configured ) {
            lua_gc( lua, LUA_GCINC, 150, 200, 11 );
            owner->gc_inc_configured = true;
            owner->gc_cycle_pending = true;
        }
        const std::size_t cur_bytes =
            static_cast<std::size_t>( lua_gc( lua, LUA_GCCOUNT, 0 ) ) * 1024U +
            static_cast<std::size_t>( lua_gc( lua, LUA_GCCOUNTB, 0 ) );
        if( cur_bytes <= owner->last_gc_mem_bytes && !owner->gc_cycle_pending ) {
            continue;
        }
        owner->gc_cycle_pending = ( lua_gc( lua, LUA_GCSTEP, step_kb ) == 0 );
        owner->last_gc_mem_bytes =
            static_cast<std::size_t>( lua_gc( lua, LUA_GCCOUNT, 0 ) ) * 1024U +
            static_cast<std::size_t>( lua_gc( lua, LUA_GCCOUNTB, 0 ) );
    }
}

} // namespace cata::lua_platform

#endif // CATA_ENABLE_LUA_PLATFORM
