#include "scripting/lua_platform/rt_lifecycle/task_migration.h"

#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <limits>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>

#include "domains/character/character.h"
#include "domains/character/character_action_guard.h"
#include "domains/systems/calendar.h"
#include "domains/systems/debug.h"
#include "domains/systems/math_parser_diag_value.h"
#include "scripting/lua_platform/hook_marshalling.h"
#include "scripting/lua_platform/hook_registry.h"
#include "scripting/lua_platform/lua_error_reporter.h"
#include "scripting/lua_platform/lua_platform_handle.h"
#include "scripting/lua_platform/lua_platform_runtime_internal.h"
#include "scripting/lua_platform/lua_platform_values.h"
#include "scripting/lua_platform/rt_lifecycle/rt_lifecycle_internal.h"

namespace cata::lua_platform::rt_lifecycle_detail
{

namespace
{

sol::table build_task_meta_table(
    sol::state &lua, const runtime &owner, const persistent_task &task )
{
    sol::table meta = lua.create_table();
    meta["owner"] = owner.mod_id;
    meta["handler_id"] = task.handler_id;
    meta["task_id"] = static_cast<std::int64_t>( task.id );
    meta["due_turn"] = task.due_turn;
    meta["interval_turns"] = task.interval_turns;
    meta["scope"] = task.owner;
    if( task.actor_character_id ) {
        meta["actor_character_id"] = task.actor_character_id->get_value();
    }
    if( task.actor_item_uid ) {
        meta["actor_item_uid"] = *task.actor_item_uid;
    }
    if( task.actor_monster_uid ) {
        meta["actor_monster_uid"] = *task.actor_monster_uid;
    }
    if( task.actor_vehicle_uid ) {
        meta["actor_vehicle_uid"] = *task.actor_vehicle_uid;
    }
    if( task.state_character_id ) {
        meta["state_character_id"] = task.state_character_id->get_value();
    }
    return meta;
}

sol::table persistent_payload_to_lua(
    sol::state &lua, const persistent_state &payload )
{
    sol::table table = lua.create_table();
    for( const auto &[key, value] : payload ) {
        table[key] = script_persistent_value_to_lua( lua, value );
    }
    return table;
}

std::uint64_t allocate_migrated_task_id( runtime &target, const std::string &scope )
{
    std::uint64_t &next_id = scope == "character" ?
                             target.next_character_task_id : target.next_world_task_id;
    std::uint64_t candidate = std::max<std::uint64_t>( next_id, 1 );
    auto id_in_use = [&target, &scope]( const std::uint64_t id ) {
        return std::any_of( target.tasks.begin(), target.tasks.end(),
        [&scope, id]( const persistent_task & t ) {
            return t.owner == scope && t.id == id;
        } );
    };
    while( id_in_use( candidate ) ) {
        ++candidate;
    }
    next_id = candidate + 1;
    return candidate;
}

struct TaskMigrationStep {
    bool keep = true;
    std::string target_owner_mod_id;
    persistent_task updated;
};

TaskMigrationStep evaluate_migration_rule(
    const runtime &owner, const persistent_task &task, const HookTaskMigrationRule &rule )
{
    TaskMigrationStep step;
    if( !rule.has_callback ) {
        DebugLog( D_INFO, D_MAIN )
                << "Retiring obsolete Lua-first task " << task.id
                << " ('" << owner.mod_id << ":" << task.handler_id << "')";
        step.keep = false;
        return step;
    }
    const std::shared_ptr<runtime> reg_rt = rule.registrar.lock();
    if( !reg_rt || !reg_rt->lua ) {
        return step;
    }
    sol::table old_payload = persistent_payload_to_lua( *reg_rt->lua, task.payload );
    sol::table meta = build_task_meta_table( *reg_rt->lua, owner, task );
    meta["payload"] = old_payload;

    const bool prev_migration_flag = reg_rt->task_migration_active;
    reg_rt->task_migration_active = true;
    struct MigrationFlagGuard {
        runtime &rt;
        bool prev;
        ~MigrationFlagGuard() {
            rt.task_migration_active = prev;
        }
    } flag_guard{ *reg_rt, prev_migration_flag };
    detail::callback_scope cb_scope( *reg_rt );

    const sol::protected_function_result res =
        detail::call_protected_with_traceback( rule.callback, meta, old_payload );
    if( !res.valid() ) {
        detail::report_callback_error( *reg_rt, task.handler_id, res, "migrate_task_handler" );
        return step;
    }
    if( res.return_count() == 0 || res.get_type() == sol::type::nil ||
        ( res.get_type() == sol::type::boolean && !res.get<bool>() ) ) {
        DebugLog( D_INFO, D_MAIN )
                << "Retiring obsolete Lua-first task " << task.id
                << " ('" << owner.mod_id << ":" << task.handler_id << "')";
        step.keep = false;
        return step;
    }
    if( res.get_type() != sol::type::table ) {
        detail::report_lua_error( owner, task.handler_id, "migrate_task_handler",
                                  "returned non-table value" );
        return step;
    }
    const sol::table out = res.get<sol::table>();
    if( out.raw_get<sol::optional<bool>>( "retire" ).value_or( false ) ) {
        DebugLog( D_INFO, D_MAIN )
                << "Retiring obsolete Lua-first task " << task.id
                << " ('" << owner.mod_id << ":" << task.handler_id << "')";
        step.keep = false;
        return step;
    }

    persistent_task migrated = task;
    const std::string target_owner =
        out.raw_get<sol::optional<std::string>>( "owner" ).value_or( owner.mod_id );
    const sol::optional<std::string> hook_id =
        out.raw_get<sol::optional<std::string>>( "hook_id" );
    const sol::optional<std::string> explicit_handler =
        out.raw_get<sol::optional<std::string>>( "handler_id" );

    if( hook_id ) {
        migrated.handler_id = explicit_handler.value_or( "__ccb_hook_task" );
        sol::table wrapped = reg_rt->lua->create_table();
        wrapped["hook_id"] = *hook_id;
        const sol::object args_obj = out.raw_get<sol::object>( "args" );
        if( args_obj.valid() && args_obj.get_type() == sol::type::table ) {
            wrapped["args"] = args_obj;
        } else {
            wrapped["args"] = reg_rt->lua->create_table();
        }
        migrated.payload_version = out.raw_get<sol::optional<int>>( "payload_version" ).value_or( 1 );
        migrated.payload = persistent_table_from_lua(
                               wrapped, "runtime.migrate_task_handler", true );
    } else if( explicit_handler ) {
        migrated.handler_id = *explicit_handler;
        migrated.payload_version = out.raw_get<sol::optional<int>>( "payload_version" ).value_or( 1 );
        const sol::optional<sol::table> raw_payload =
            out.raw_get<sol::optional<sol::table>>( "payload" );
        migrated.payload = persistent_table_from_lua(
                               raw_payload, "runtime.migrate_task_handler",
                               migrated.handler_id == "__ccb_hook_task" );
    } else {
        return step;
    }
    migrated.owner_mod_id = target_owner;
    step.target_owner_mod_id = target_owner;
    step.updated = std::move( migrated );
    return step;
}

bool is_persistent_value_truthy( const script_persistent_value &val )
{
    if( const auto *b = std::get_if<bool>( &val ) ) {
        return *b;
    }
    if( const auto *i = std::get_if<std::int64_t>( &val ) ) {
        return *i != 0;
    }
    if( const auto *d = std::get_if<double>( &val ) ) {
        return std::isfinite( *d ) && *d != 0.0;
    }
    if( const auto *s = std::get_if<std::string>( &val ) ) {
        return !s->empty() && *s != "0" && *s != "false";
    }
    return false;
}

bool is_deact_flag_set(
    const runtime &owner, const Character &character, const std::string &key )
{
    if( key.empty() ) {
        return false;
    }
    if( const script_persistent_state *mod_state =
            character.identity().lua_character_state.find_for_mod( owner.mod_id ) ) {
        const auto found = mod_state->find( key );
        if( found != mod_state->end() && is_persistent_value_truthy( found->second ) ) {
            return true;
        }
    }
    const diag_value *const stored = character.maybe_get_value( key );
    if( stored == nullptr ) {
        return false;
    }
    if( stored->is_dbl() ) {
        return stored->dbl() != 0.0;
    }
    if( stored->is_str() ) {
        const std::string &s = stored->str();
        return !s.empty() && s != "0" && s != "false";
    }
    return false;
}

bool clear_deact_flag(
    const runtime &owner, Character &character, const std::string &key )
{
    if( key.empty() ) {
        return false;
    }
    const bool was_set = is_deact_flag_set( owner, character, key );
    if( character.maybe_get_value( key ) != nullptr ) {
        character.remove_value( key );
    }
    if( const script_persistent_state *mod_state =
            character.identity().lua_character_state.find_for_mod( owner.mod_id ) ) {
        if( mod_state->find( key ) != mod_state->end() ) {
            character.identity().lua_character_state.for_mod( owner.mod_id ).erase( key );
        }
    }
    return was_set;
}

std::optional<std::int64_t> resolve_character_recurring_interval(
    runtime &owner, const runtime::character_recurring_registration &reg,
    Character &character, const game_handle &actor_handle )
{
    if( reg.fixed_interval ) {
        return reg.fixed_interval;
    }
    if( !reg.interval_fn.valid() || !owner.lua ) {
        return std::nullopt;
    }
    sol::table payload = owner.lua->create_table();
    payload["actor"] = actor_handle;
    detail::callback_scope scope( owner, &character );
    const sol::protected_function_result res =
        detail::call_protected_with_traceback( reg.interval_fn, payload );
    if( res.valid() && res.return_count() >= 1 && res.get_type() == sol::type::number ) {
        const double raw = res.get<double>();
        if( std::isfinite( raw ) && raw >= 1.0 &&
            raw <= static_cast<double>( maximum_character_recurrence_turns ) &&
            std::trunc( raw ) == raw ) {
            return static_cast<std::int64_t>( raw );
        }
    } else if( !res.valid() ) {
        detail::report_callback_error( owner, reg.hook_id, res, "hooks.every interval" );
    }
    return std::nullopt;
}

void write_character_recurring_due(
    Character &character, const std::string &due_variable,
    const std::int64_t now, const std::int64_t interval_turns )
{
    if( now > std::numeric_limits<std::int64_t>::max() - interval_turns ) {
        character.set_value(
            due_variable,
            static_cast<double>( std::numeric_limits<std::int64_t>::max() ) );
    } else {
        character.set_value( due_variable, static_cast<double>( now + interval_turns ) );
    }
}

} // namespace

void register_hook_task_handler( runtime &owner )
{
    if( owner.handlers.count( "__ccb_hook_task" ) != 0 || !owner.lua ) {
        return;
    }
    handler_definition def;
    def.payload_version = 1;
    sol::table holder = owner.lua->create_table();
    holder.set_function( "noop", []() {} );
    def.callback = holder["noop"];
    owner.handlers.emplace( "__ccb_hook_task", std::move( def ) );
}

void migrate_registered_task_handlers(
    const std::vector<std::shared_ptr<runtime>> &runtimes )
{
    std::shared_ptr<HookRegistry> registry;
    for( const std::shared_ptr<runtime> &rt : runtimes ) {
        if( rt && rt->hook_registry ) {
            registry = rt->hook_registry;
            break;
        }
    }
    if( !registry ) {
        return;
    }

    struct CrossModMove {
        std::string target_mod_id;
        persistent_task task;
    };
    std::vector<CrossModMove> moves;

    for( const std::shared_ptr<runtime> &owner : runtimes ) {
        if( !owner || owner->tasks.empty() ) {
            continue;
        }
        std::vector<persistent_task> retained;
        retained.reserve( owner->tasks.size() );
        for( persistent_task &task : owner->tasks ) {
            const HookTaskMigrationRule *const rule =
                registry->find_task_migration( owner->mod_id, task.handler_id );
            if( rule == nullptr ) {
                retained.push_back( std::move( task ) );
                continue;
            }
            try {
                TaskMigrationStep step = evaluate_migration_rule( *owner, task, *rule );
                if( !step.keep ) {
                    continue;
                }
                if( step.target_owner_mod_id.empty() ||
                    step.target_owner_mod_id == owner->mod_id ) {
                    retained.push_back( std::move( step.updated ) );
                } else {
                    moves.push_back( CrossModMove{
                        std::move( step.target_owner_mod_id ),
                        std::move( step.updated )
                    } );
                }
            } catch( const std::exception &err ) {
                detail::report_lua_error( *owner, task.handler_id, "migrate_task_handler",
                                          err.what() );
                retained.push_back( std::move( task ) );
            }
        }
        owner->tasks = std::move( retained );
    }

    for( CrossModMove &move : moves ) {
        const std::shared_ptr<runtime> target =
            detail::find_active_runtime( move.target_mod_id );
        if( !target ) {
            DebugLog( D_INFO, D_MAIN )
                    << "Dropping migrated task targeting inactive mod '"
                    << move.target_mod_id << "'";
            continue;
        }
        move.task.id = allocate_migrated_task_id( *target, move.task.owner );
        move.task.owner_mod_id = target->mod_id;
        target->tasks.push_back( std::move( move.task ) );
    }
}

static void bind_hook_handle_arg(
    HookTable &args_table, std::string_view key,
    const game_handle &handle, const runtime &owner )
{
    HookReboundHandle rebound{
        handle, owner.handle_runtime(), detail::runtime_world_generation_storage()
    };
    for( auto &[k, v] : args_table.entries ) {
        if( const auto *ks = std::get_if<std::string>( &k ); ks && *ks == key ) {
            v = HookValue( rebound );
            return;
        }
    }
    args_table.entries.emplace_back( std::string( key ), HookValue( rebound ) );
}

bool dispatch_persistent_hook_task(
    runtime &owner, const persistent_task &task,
    const std::optional<game_handle> &actor_handle,
    const sol::table &participant_handles )
{
    if( !owner.hook_registry || !owner.hook_registry->is_frozen() ) {
        detail::report_lua_error( owner, "__ccb_hook_task", "task",
                                  "Cannot dispatch task " + std::to_string( task.id ) +
                                  " before hooks_frozen" );
        return false;
    }
    const auto hook_it = task.payload.find( "hook_id" );
    if( hook_it == task.payload.end() || !std::holds_alternative<std::string>( hook_it->second ) ) {
        detail::report_lua_error( owner, "__ccb_hook_task", "task",
                                  "Task " + std::to_string( task.id ) +
                                  " is missing string payload.hook_id" );
        return false;
    }
    const std::string &hook_id = std::get<std::string>( hook_it->second );

    auto args_table = std::make_shared<HookTable>();
    const auto args_it = task.payload.find( "args" );
    if( args_it != task.payload.end() ) {
        const HookValue converted = hook_value_from_persistent( args_it->second );
        if( const auto *tbl = std::get_if<std::shared_ptr<const HookTable>>( &converted ) ) {
            if( *tbl ) {
                args_table->entries = ( *tbl )->entries;
            }
        }
    }
    if( participant_handles.valid() ) {
        for( const auto &[k, v] : participant_handles ) {
            if( k.get_type() == sol::type::string && v.is<game_handle>() ) {
                bind_hook_handle_arg( *args_table, k.as<std::string>(),
                                      v.as<const game_handle &>(), owner );
            }
        }
    }
    if( actor_handle ) {
        bind_hook_handle_arg( *args_table, "actor", *actor_handle, owner );
    }

    try {
        static_cast<void>( owner.hook_registry->dispatch_value_by_id(
                               hook_id, owner, HookValue( std::shared_ptr<const HookTable>( args_table ) ) ) );
        return true;
    } catch( const std::exception &err ) {
        detail::report_lua_error( owner, hook_id, "hook_task",
                                  "Task " + std::to_string( task.id ) + " failed: " + err.what() );
        return false;
    }
}

std::optional<std::int64_t> read_character_recurring_due(
    const Character &character, const std::string &due_variable )
{
    const diag_value *const stored = character.maybe_get_value( due_variable );
    if( stored == nullptr || !stored->is_dbl() ) {
        return std::nullopt;
    }
    const double raw = stored->dbl();
    const double upper_bound =
        -static_cast<double>( std::numeric_limits<std::int64_t>::min() );
    if( std::isfinite( raw ) && raw >= 0.0 && raw < upper_bound && std::trunc( raw ) == raw ) {
        return static_cast<std::int64_t>( raw );
    }
    return std::nullopt;
}

recurring_step_result process_hook_character_recurring(
    runtime &owner, const std::size_t reg_index,
    Character &character, const character_action_guard &lifetime,
    const std::int64_t now )
{
    const std::int64_t no_due = std::numeric_limits<std::int64_t>::max();
    if( reg_index >= owner.character_recurring_handlers.size() ) {
        return recurring_step_result{ false, 0 };
    }
    const runtime::character_recurring_registration &reg_ref =
        owner.character_recurring_handlers[reg_index];
    if( reg_ref.avatar_only && character.script_actor_kind() != "avatar" ) {
        return recurring_step_result{ true, no_due };
    }
    if( is_deact_flag_set( owner, character, reg_ref.deact_key ) ) {
        return recurring_step_result{ true, no_due };
    }
    const std::optional<std::int64_t> due =
        read_character_recurring_due( character, reg_ref.due_variable );
    const bool first_schedule = !due.has_value();
    if( due && *due > now ) {
        return recurring_step_result{ true, *due };
    }
    if( owner.callback_depth >= 16 || !owner.hook_registry || !owner.hook_registry->is_frozen() ) {
        return recurring_step_result{ false, 0 };
    }
    const runtime::character_recurring_registration reg = reg_ref;
    const game_handle actor_handle = detail::platform_creature_handle( owner, character );
    auto params_table = std::make_shared<HookTable>();
    params_table->entries.emplace_back(
        std::string( "actor" ),
    HookValue( HookReboundHandle{
        actor_handle, owner.handle_runtime(), detail::runtime_world_generation_storage()
    } ) );

    if( !first_schedule ) {
        try {
            static_cast<void>( owner.hook_registry->dispatch_value_by_id(
                                   reg.hook_id, owner,
                                   HookValue( std::shared_ptr<const HookTable>( params_table ) ) ) );
        } catch( const std::exception &err ) {
            detail::report_lua_error( owner, reg.hook_id, "recurring_hook", err.what() );
        }
    }
    if( !lifetime ) {
        return recurring_step_result{ false, 0 };
    }
    const std::optional<std::int64_t> interval_turns =
        resolve_character_recurring_interval( owner, reg, character, actor_handle );
    if( !lifetime ) {
        return recurring_step_result{ false, 0 };
    }
    write_character_recurring_due(
        character, reg.due_variable, now,
        interval_turns.value_or( maximum_character_recurrence_turns ) );
    return recurring_step_result{ false, 0 };
}

void reactivate_character_recurring_hooks(
    runtime &owner, Character &character,
    const character_action_guard &lifetime )
{
    if( !owner.world_is_ready || owner.character_recurring_handlers.empty() || !lifetime ) {
        return;
    }
    const std::int64_t now = to_turn<std::int64_t>( calendar::now( character.world() ) );
    for( std::size_t idx = 0; idx < owner.character_recurring_handlers.size(); ++idx ) {
        const runtime::character_recurring_registration &reg_ref =
            owner.character_recurring_handlers[idx];
        if( reg_ref.hook_id.empty() || reg_ref.deact_key.empty() ) {
            continue;
        }
        if( reg_ref.avatar_only && character.script_actor_kind() != "avatar" ) {
            continue;
        }
        if( !clear_deact_flag( owner, character, reg_ref.deact_key ) ) {
            continue;
        }
        owner.char_recurring_schedule_cache.erase( &character );
        const runtime::character_recurring_registration reg = reg_ref;
        if( reg.fixed_interval ) {
            write_character_recurring_due( character, reg.due_variable, now, *reg.fixed_interval );
            continue;
        }
        if( !reg.interval_fn.valid() || owner.callback_depth >= 16 || !owner.lua ) {
            character.remove_value( reg.due_variable );
            continue;
        }
        const game_handle actor_handle = detail::platform_creature_handle( owner, character );
        const std::optional<std::int64_t> interval_turns =
            resolve_character_recurring_interval( owner, reg, character, actor_handle );
        if( !lifetime ) {
            return;
        }
        write_character_recurring_due(
            character, reg.due_variable, now,
            interval_turns.value_or( maximum_character_recurrence_turns ) );
    }
}

} // namespace cata::lua_platform::rt_lifecycle_detail

#endif // CATA_ENABLE_LUA_PLATFORM
