#include "scripting/lua_platform/lua_platform_runtime_internal.h"

#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM

#include "scripting/lua_platform/lua_platform_values.h"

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
#include "domains/character/character.h"
#include "domains/character/character_action_guard.h"
#include "domains/systems/safe_reference.h"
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
#include "scripting/lua_platform/hook_registry.h"
#include "scripting/lua_platform/lua_error_reporter.h"
#include "scripting/lua_platform/lua_platform_handle.h"
#include "scripting/lua_platform/rt_lifecycle/task_migration.h"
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
#include "scripting/lua_platform/rt_lifecycle/rt_lifecycle_internal.h"
#include "sim/world/world_runtime.h"
#include "sim/world/world_sim_ops.h"

namespace cata::lua_platform
{
using namespace rt_lifecycle_detail;

namespace
{
struct pending_character_ready {
    std::weak_ptr<runtime> owner;
    safe_reference<Creature> actor;
    character_id id;
    bool new_character;
};

std::vector<pending_character_ready> pending_character_ready_events;

} // namespace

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

static void dispatch_character_lifecycle( runtime &owner, const std::string &event,
        Character &actor, std::optional<bool> new_character = std::nullopt )
{
    sol::table payload = owner.lua->create_table();
    sol::table actors = owner.lua->create_table();
    actors["character"] = platform_creature_handle( owner, actor );
    payload["actors"] = std::move( actors );
    if( new_character.has_value() ) {
        payload["new_character"] = *new_character;
    }
    dispatch_lifecycle( owner, event, payload );
}

void notify_character_ready( Character &actor, bool new_character )
{
    const character_action_guard lifetime( actor );
    for( const std::shared_ptr<runtime> &owner : detail::active_runtime_values() ) {
        if( !owner || owner->subscriptions.count( "character_ready" ) == 0 ) {
            continue;
        }
        if( owner->world_is_ready ) {
            dispatch_character_lifecycle( *owner, "character_ready", actor, new_character );
            if( !lifetime ) {
                owner->char_recurring_schedule_cache.erase( &actor );
                return;
            }
        } else {
            pending_character_ready_events.push_back(
            { owner, actor.get_safe_reference(), actor.getID(), new_character } );
        }
    }
}

void notify_character_conditions_changed( Character &actor )
{
    if( actor.get_all_body_parts( get_body_part_flags::only_main ).empty() ) {
        return;
    }
    const character_action_guard lifetime( actor );
    for( const std::shared_ptr<runtime> &owner : detail::active_runtime_values() ) {
        if( !owner || !owner->world_is_ready ) {
            continue;
        }
        rt_lifecycle_detail::reactivate_character_recurring_hooks( *owner, actor, lifetime );
        if( !lifetime ) {
            return;
        }
        if( owner->subscriptions.count( "character_conditions_changed" ) == 0 ) {
            continue;
        }
        dispatch_character_lifecycle( *owner, "character_conditions_changed", actor );
        if( !lifetime ) {
            return;
        }
    }
}

void notify_avatar_death( const Character &actor )
{
    // A final death notification carries values, never a usable dead Creature handle.
    const int character_id = actor.getID().get_value();
    const tripoint_abs_ms actor_pos = actor.pos_abs();
    const script_tripoint_coord position = script_tripoint_coord::from_native(
            coords::origin::abs, coords::scale::map_square, actor_pos.raw() );
    const std::string dimension =
        actor.world() != nullptr && actor.world()->sim_ops() != nullptr ?
        actor.world()->sim_ops()->dimension_prefix_str() : std::string();
    std::map<std::string, int> whole_body_effects;
    for( const effect &entry : actor.get_effects() ) {
        if( entry.get_bp() == bodypart_str_id::NULL_ID() ) {
            whole_body_effects.emplace( entry.get_id().str(), entry.get_intensity() );
        }
    }
    const std::vector<std::shared_ptr<runtime>> owners = detail::active_runtime_values();
    for( const std::shared_ptr<runtime> &owner : owners ) {
        if( !owner || !owner->world_is_ready || owner->subscriptions.count( "avatar_death" ) == 0 ) {
            continue;
        }
        sol::table payload = owner->lua->create_table();
        payload["character_id"] = character_id;
        payload["position"] = position;
        payload["dimension"] = dimension;
        sol::table effects = owner->lua->create_table();
        for( const auto &[id, intensity] : whole_body_effects ) {
            effects[id] = intensity;
        }
        payload["whole_body_effects"] = std::move( effects );
        dispatch_lifecycle( *owner, "avatar_death", payload );
    }
}

void runtime_world_load_started()
{
    detail::stop_runtime_event_bridge();
    pending_character_ready_events.clear();
    for( const std::shared_ptr<runtime> &owner : detail::active_runtime_values() ) {
        if( owner ) {
            owner->world_is_ready = false;
        }
    }
}

void runtime_world_ready( bool new_game, ccb::sim::WorldRuntime *world,
                          const std::function<void()> &finish_native_load )
{
    cata::lua_platform::reset_map_tile_tokens();
    cata::lua_platform::reset_overmap_tile_tokens();
    cata::lua_platform::reset_horde_tokens();
    cata::lua_platform::retire_trade_quote_registry();
    if( detail::active_runtime_values().empty() ) {
        if( finish_native_load ) {
            finish_native_load();
        }
        return;
    }
    const std::size_t previous_world_generation = detail::runtime_world_generation_storage();
    if( detail::runtime_world_generation_storage() != std::numeric_limits<std::size_t>::max() ) {
        ++detail::runtime_world_generation_storage();
    }
    cata::lua_platform::dialogue::retire_sessions_for_world(
        previous_world_generation );
    for( const std::shared_ptr<runtime> &owner : detail::active_runtime_values() ) {
        if( owner && world != nullptr ) {
            owner->world_runtime = world;
            if( owner->game_handle_owner ) {
                owner->game_handle_owner->set_world_runtime( world );
            }
        }
    }
    std::string character_error;
    const cata_path character_path = character_state_path( world );
    if( world != nullptr && !character_path.empty() ) {
        load_scope( character_path, "character", world, character_error );
    } else {
        clear_scope( "character" );
    }
    std::string world_error;
    if( const std::optional<cata_path> path = world_state_path( world ) ) {
        load_scope( *path, "world", world, world_error );
    } else {
        clear_scope( "world" );
    }
    for( const std::shared_ptr<runtime> &owner : detail::active_runtime_values() ) {
        if( owner ) {
            if( owner->world_runtime != nullptr && owner->world_runtime->primary_avatar() != nullptr ) {
                owner->world_runtime->u().identity().lua_character_state.migrate_legacy(
                    owner->mod_id, std::move( owner->character_state ) );
            }
            owner->character_state.clear();
            owner->world_is_ready = true;
        }
    }
    detail::freeze_and_dispatch_hooks( world );
    if( finish_native_load ) {
        finish_native_load();
    }
    detail::start_runtime_event_bridge( world );
    const auto pending = std::exchange( pending_character_ready_events, {} );
    for( const pending_character_ready &entry : pending ) {
        const std::shared_ptr<runtime> owner = entry.owner.lock();
        Creature *creature = entry.actor.get();
        Character *actor = creature ? creature->as_character() : nullptr;
        if( owner && owner->world_is_ready && actor && actor->getID() == entry.id &&
            !actor->is_dead_state() ) {
            dispatch_character_lifecycle( *owner, "character_ready", *actor, entry.new_character );
        }
    }
    const ccb::sim::WorldRuntime *warn_world = nullptr;
    for( const std::shared_ptr<runtime> &owner : detail::active_runtime_values() ) {
        if( !owner ) {
            continue;
        }
        if( warn_world == nullptr && owner->world_runtime != nullptr ) {
            warn_world = owner->world_runtime;
        }
        sol::table payload = owner->lua->create_table();
        payload["new_game"] = new_game;
        dispatch_lifecycle( *owner, "world_ready", payload );
    }
    if( !character_error.empty() ) {
        ccb::sim::messages::push( warn_world,  m_warning,
                                  "Lua-first character state was not loaded: " + character_error );
    }
    if( !world_error.empty() ) {
        ccb::sim::messages::push( warn_world,  m_warning,
                                  "Lua-first world state was not loaded: " + world_error );
    }
    runtime_process_tasks();
    for( const std::shared_ptr<runtime> &owner : detail::active_runtime_values() ) {
        if( !owner || !owner->lua || owner->callback_depth != 0 ) {
            continue;
        }
        lua_State *const lua = owner->lua->lua_state();
        lua_gc( lua, LUA_GCCOLLECT );
        lua_gc( lua, LUA_GCINC, 150, 200, 11 );
        owner->gc_inc_configured = true;
    }
}

void resume_world_ready_for_tests( ccb::sim::WorldRuntime *const world )
{
    const std::vector<std::shared_ptr<runtime>> &runtimes = detail::active_runtime_values();
    if( runtimes.empty() ) {
        return;
    }
    ccb::sim::WorldRuntime *target_world = world;
    for( const std::shared_ptr<runtime> &owner : runtimes ) {
        if( !owner ) {
            continue;
        }
        if( target_world == nullptr && owner->world_runtime != nullptr ) {
            target_world = owner->world_runtime;
        }
        owner->world_is_ready = true;
        if( owner->lua && !owner->gc_inc_configured ) {
            lua_gc( owner->lua->lua_state(), LUA_GCINC, 150, 200, 11 );
            owner->gc_inc_configured = true;
        }
    }
    if( target_world != nullptr ) {
        detail::start_runtime_event_bridge( target_world );
    }
    detail::freeze_and_dispatch_hooks( target_world );
}

void runtime_before_save()
{
    cata::lua_platform::retire_trade_quote_registry();
    for( const std::shared_ptr<runtime> &owner : detail::active_runtime_values() ) {
        if( owner && owner->world_is_ready ) {
            dispatch_lifecycle( *owner, "before_save" );
        }
    }
}

bool runtime_save( ccb::sim::WorldRuntime *world, std::string &error )
{
    cata::lua_platform::retire_trade_quote_registry();
    if( detail::active_runtime_values().empty() ) {
        error.clear();
        return true;
    }
    if( world == nullptr ) {
        for( const std::shared_ptr<runtime> &owner : detail::active_runtime_values() ) {
            if( owner && owner->world_runtime != nullptr ) {
                world = owner->world_runtime;
                break;
            }
        }
    }
    try {
        const cata_path character_path = character_state_path( world );
        if( world != nullptr && !character_path.empty() ) {
            write_scope( character_path, "character", world );
        }
        if( const std::optional<cata_path> path = world_state_path( world ) ) {
            write_scope( *path, "world", world );
        }
        error.clear();
        return true;
    } catch( const std::exception &exception ) {
        error = exception.what();
        return false;
    }
}

void runtime_after_save( bool success, std::string_view error )
{
    for( const std::shared_ptr<runtime> &owner : detail::active_runtime_values() ) {
        if( !owner || !owner->world_is_ready ) {
            continue;
        }
        sol::table payload = owner->lua->create_table();
        payload["success"] = success;
        payload["error"] = std::string( error );
        dispatch_lifecycle( *owner, "after_save", payload );
    }
}

void invoke_character_task( Character &actor, time_point due, const std::string &mod,
                            const std::string &handler, const global_variables::impl_t &context )
{
    const std::shared_ptr<runtime> owner = detail::find_active_runtime( mod );
    if( !owner || !owner->world_is_ready ) {
        return;
    }
    const auto callback = owner->handlers.find( handler );
    if( callback == owner->handlers.end() ) {
        detail::report_lua_error( *owner, handler, "character_task",
                                  "Missing Lua-first Character turn task handler" );
        return;
    }
    sol::table payload = owner->lua->create_table();
    payload["character"] = platform_creature_handle( *owner, actor );
    payload["due_turn"] = to_turn<std::int64_t>( due );
    sol::table data = owner->lua->create_table();
    for( const auto &[key, value] : context ) {
        if( key.compare( 0, character_task_data_prefix.size(), character_task_data_prefix ) == 0 ) {
            const JsonValue serialized = json_loader::from_string( value.str() );
            data[key.substr( character_task_data_prefix.size() )] = script_persistent_value_to_lua(
                        *owner->lua, detail::read_persistent_value( serialized.get_object() ) );
        }
    }
    payload["data"] = std::move( data );
    const sol::protected_function callable = callback->second.callback;
    callback_scope scope( *owner, &actor );
    const sol::protected_function_result result =
        detail::call_protected_with_traceback( callable, payload );
    if( !result.valid() ) {
        report_callback_error( *owner, handler, result, "character_task" );
    }
}

namespace
{

rt_lifecycle_detail::recurring_step_result process_legacy_character_recurring(
    runtime &owner, const runtime::character_recurring_registration &registration,
    Character &character, const character_action_guard &lifetime,
    const std::int64_t now )
{
    const std::optional<std::int64_t> due =
        rt_lifecycle_detail::read_character_recurring_due( character, registration.due_variable );
    const bool first_schedule = !due.has_value();
    if( due && *due > now ) {
        return rt_lifecycle_detail::recurring_step_result{ true, *due };
    }
    if( owner.callback_depth >= 16 ) {
        return rt_lifecycle_detail::recurring_step_result{ false, 0 };
    }
    const std::string failure_key = registration.due_variable + ':' +
                                    std::to_string( character.getID().get_value() );
    sol::table payload = owner.lua->create_table();
    payload["character"] = platform_creature_handle( owner, character );
    payload["first_schedule"] = first_schedule;
    if( due ) {
        payload["due_turn"] = *due;
        payload["overdue_turns"] = nonnegative_turn_difference( now, *due );
    } else {
        payload["due_turn"] = sol::nil;
        payload["overdue_turns"] = 0;
    }
    if( !first_schedule ) {
        const auto effect = owner.handlers.find( registration.effect_handler );
        if( effect == owner.handlers.end() ) {
            return rt_lifecycle_detail::recurring_step_result{ false, 0 };
        }
        sol::protected_function callback = effect->second.callback;
        callback_scope scope( owner, &character );
        const sol::protected_function_result result =
            detail::call_protected_with_traceback( callback, payload );
        if( !result.valid() ) {
            report_callback_error( owner, registration.effect_handler, result, "character_recurring" );
        }
    }
    if( !lifetime ) {
        return rt_lifecycle_detail::recurring_step_result{ false, 0 };
    }
    const auto interval = owner.handlers.find( registration.interval_handler );
    if( interval == owner.handlers.end() ) {
        return rt_lifecycle_detail::recurring_step_result{ false, 0 };
    }
    sol::protected_function interval_callback = interval->second.callback;
    callback_scope scope( owner, &character );
    const sol::protected_function_result interval_result =
        detail::call_protected_with_traceback( interval_callback, payload );
    if( !lifetime ) {
        return rt_lifecycle_detail::recurring_step_result{ false, 0 };
    }
    std::optional<std::int64_t> interval_turns;
    if( interval_result.valid() && interval_result.return_count() == 1 &&
        interval_result.get_type() == sol::type::number ) {
        const double raw = interval_result.get<double>();
        if( std::isfinite( raw ) && raw >= 1.0 &&
            raw <= static_cast<double>( maximum_character_recurrence_turns ) &&
            std::trunc( raw ) == raw ) {
            interval_turns = static_cast<std::int64_t>( raw );
        }
    } else if( !interval_result.valid() ) {
        report_callback_error( owner, registration.interval_handler, interval_result,
                               "character_recurring_interval" );
    }
    if( !interval_turns ) {
        if( owner.reported_character_recurring_failures.insert( failure_key ).second ) {
            detail::report_lua_error(
                owner, registration.interval_handler, "character_recurring_interval",
                "must return one integral interval from 1 through " +
                std::to_string( maximum_character_recurrence_turns ) );
        }
        character.set_value(
            registration.due_variable,
            static_cast<double>(
                now > std::numeric_limits<std::int64_t>::max() -
                maximum_character_recurrence_turns ?
                std::numeric_limits<std::int64_t>::max() :
                now + maximum_character_recurrence_turns ) );
        return rt_lifecycle_detail::recurring_step_result{ false, 0 };
    }
    owner.reported_character_recurring_failures.erase( failure_key );
    if( now > std::numeric_limits<std::int64_t>::max() - *interval_turns ) {
        character.set_value(
            registration.due_variable,
            static_cast<double>( std::numeric_limits<std::int64_t>::max() ) );
    } else {
        character.set_value( registration.due_variable, static_cast<double>( now + *interval_turns ) );
    }
    return rt_lifecycle_detail::recurring_step_result{ false, 0 };
}

} // namespace

void detail::freeze_and_dispatch_hooks( ccb::sim::WorldRuntime *const world )
{
    const std::vector<std::shared_ptr<runtime>> &runtimes = detail::active_runtime_values();
    if( runtimes.empty() ) {
        return;
    }
    const std::shared_ptr<HookRegistry> registry =
        ensure_session_hook_registry( runtimes, world );
    if( registry->is_frozen() ) {
        return;
    }
    registry->freeze( runtimes );
    for( const std::shared_ptr<runtime> &owner : runtimes ) {
        if( owner && owner->world_is_ready &&
            owner->subscriptions.count( "hooks_frozen" ) != 0 ) {
            sol::table snapshot = registry->build_frozen_snapshot( *owner );
            dispatch_lifecycle( *owner, "hooks_frozen", snapshot );
        }
    }
}

void runtime_process_character_recurring( Character &character )
{
    const character_action_guard lifetime( character );
    if( !lifetime ) {
        return;
    }
    const std::int64_t now = to_turn<std::int64_t>( calendar::now( character.world() ) );
    const bool is_avatar = character.script_actor_kind() == "avatar";
    const character_id actor_id = character.getID();
    for( const std::shared_ptr<runtime> &owner : detail::active_runtime_values() ) {
        if( !owner || !owner->world_is_ready || owner->character_recurring_handlers.empty() ) {
            continue;
        }
        const std::uint64_t val_rev = character.values_revision();
        const std::uint64_t script_rev = character.identity().lua_character_state.revision();
        const auto cached = owner->char_recurring_schedule_cache.find( &character );
        if( cached != owner->char_recurring_schedule_cache.end() &&
            cached->second.id == actor_id &&
            cached->second.is_avatar == is_avatar &&
            cached->second.handler_count == owner->character_recurring_handlers.size() &&
            cached->second.values_revision == val_rev &&
            cached->second.script_state_revision == script_rev &&
            now >= cached->second.cached_at_turn &&
            now < cached->second.next_due_turn ) {
            continue;
        }
        bool cacheable = true;
        std::int64_t min_next_due = std::numeric_limits<std::int64_t>::max();
        for( std::size_t idx = 0; idx < owner->character_recurring_handlers.size(); ++idx ) {
            const rt_lifecycle_detail::recurring_step_result step =
                !owner->character_recurring_handlers[idx].hook_id.empty()
                ? rt_lifecycle_detail::process_hook_character_recurring(
                    *owner, idx, character, lifetime, now )
                : process_legacy_character_recurring(
                    *owner, owner->character_recurring_handlers[idx], character, lifetime, now );
            if( !lifetime ) {
                owner->char_recurring_schedule_cache.erase( &character );
                return;
            }
            cacheable &= step.cacheable;
            min_next_due = std::min( min_next_due, step.next_due );
        }
        if( cacheable && min_next_due > now ) {
            owner->char_recurring_schedule_cache[&character] = runtime::char_recurring_schedule_entry{
                actor_id,
                is_avatar,
                owner->character_recurring_handlers.size(),
                character.values_revision(),
                character.identity().lua_character_state.revision(),
                now,
                min_next_due
            };
        } else {
            owner->char_recurring_schedule_cache.erase( &character );
        }
    }
}


namespace
{
std::vector<lua_turn_task> extract_due_turn_tasks( std::vector<lua_turn_task> &queue,
        const time_point now )
{
    std::vector<lua_turn_task> due_tasks;
    std::vector<lua_turn_task> remaining;
    remaining.reserve( queue.size() );
    for( lua_turn_task &entry : queue ) {
        if( entry.due <= now ) {
            due_tasks.push_back( std::move( entry ) );
        } else {
            remaining.push_back( std::move( entry ) );
        }
    }
    queue = std::move( remaining );
    std::stable_sort( due_tasks.begin(), due_tasks.end(),
    []( const lua_turn_task & lhs, const lua_turn_task & rhs ) {
        return lhs.due < rhs.due;
    } );
    return due_tasks;
}

bool has_turn_task_entry( const std::vector<lua_turn_task> &queue, std::string_view mod,
                          std::string_view handler )
{
    return std::any_of( queue.begin(), queue.end(), [&]( const lua_turn_task & entry ) {
        return entry.mod == mod && entry.handler == handler;
    } );
}

bool process_turn_task_queue( std::vector<lua_turn_task> &queue, Character &actor,
                              const time_point now )
{
    const std::vector<lua_turn_task> due_tasks = extract_due_turn_tasks( queue, now );
    for( const lua_turn_task &task : due_tasks ) {
        if( !task.mod.empty() && !task.handler.empty() ) {
            const character_action_guard lifetime( actor );
            invoke_character_task( actor, task.due, task.mod, task.handler, task.data );
            if( !lifetime ) {
                return false;
            }
        }
    }
    return true;
}

} // namespace

void queue_character_task( Character &actor, time_point due, std::string_view mod,
                           std::string_view handler, const global_variables::impl_t &data )
{
    global_variables::impl_t prefixed_data;
    for( const auto &[key, value] : data ) {
        prefixed_data.emplace( std::string( character_task_data_prefix ) + key, value );
    }
    actor.identity().lua_turn_tasks.push_back( lua_turn_task{
        due, std::string( mod ), std::string( handler ), std::move( prefixed_data )
    } );
}

bool has_character_turn_task( const Character &actor, std::string_view mod,
                              std::string_view handler )
{
    return has_turn_task_entry( actor.identity().lua_turn_tasks, mod, handler );
}

bool has_avatar_turn_task( ccb::sim::WorldRuntime *world, std::string_view mod,
                           std::string_view handler )
{
    const auto *const tasks =
        world != nullptr && world->sim_ops() != nullptr ?
        world->sim_ops()->avatar_turn_tasks() : nullptr;
    return tasks != nullptr && has_turn_task_entry( *tasks, mod, handler );
}

void queue_avatar_turn_task( ccb::sim::WorldRuntime *world, time_point due,
                             std::string_view mod, std::string_view handler )
{
    auto *const tasks =
        world != nullptr && world->sim_ops() != nullptr ?
        world->sim_ops()->avatar_turn_tasks() : nullptr;
    if( tasks == nullptr ) {
        return;
    }
    tasks->push_back( lua_turn_task{
        due, std::string( mod ), std::string( handler ), {}
    } );
}

void ensure_avatar_turn_task( ccb::sim::WorldRuntime *world, time_point due,
                              std::string_view mod, std::string_view handler )
{
    if( !has_avatar_turn_task( world, mod, handler ) ) {
        queue_avatar_turn_task( world, due, mod, handler );
    }
}

void process_character_turn_tasks( Character &actor )
{
    const time_point now = calendar::now( actor.world() );
    const bool actor_alive = process_turn_task_queue( actor.identity().lua_turn_tasks, actor, now );
    ccb::sim::WorldRuntime *const world = actor.world();
    auto *const tasks =
        world != nullptr && world->sim_ops() != nullptr ?
        world->sim_ops()->avatar_turn_tasks() : nullptr;
    if( actor_alive && actor.script_actor_kind() == "avatar" && tasks != nullptr ) {
        process_turn_task_queue( *tasks, actor, now );
    }
}

void runtime_forget_character_recurring_cache( const Character &character )
{
    for( const std::shared_ptr<runtime> &owner : detail::active_runtime_values() ) {
        if( owner ) {
            owner->char_recurring_schedule_cache.erase( &character );
        }
    }
}

void clear_character_turn_tasks( Character &actor )
{
    actor.identity().lua_turn_tasks.clear();
    runtime_forget_character_recurring_cache( actor );
    ccb::sim::WorldRuntime *const world = actor.world();
    auto *const tasks =
        world != nullptr && world->sim_ops() != nullptr ?
        world->sim_ops()->avatar_turn_tasks() : nullptr;
    if( tasks != nullptr ) {
        tasks->clear();
    }
}

} // namespace cata::lua_platform

#endif // CATA_ENABLE_LUA_PLATFORM
