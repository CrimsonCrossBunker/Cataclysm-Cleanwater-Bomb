#include "scripting/lua_platform/camps/camps_internal.h"
#include "domains/npc/npc.h"

#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM

namespace cata::lua_platform::camps_service_detail
{

game_handle_error task_rejection( const std::string &message )
{
    if( message.find( "unsupported" ) != std::string::npos ) {
        return { "unsupported_kind", message };
    }
    if( message.find( "not found" ) != std::string::npos ) {
        return { "not_found", message };
    }
    if( message.find( "retired" ) != std::string::npos ||
        message.find( "identity" ) != std::string::npos ) {
        return { "stale_task", message };
    }
    if( message.find( "not due" ) != std::string::npos ) {
        return { "not_due", message };
    }
    return { "task_rejected", message };
}

std::optional<game_handle_error> resolve_platform_task(
    const camp_task_token &token, const game_handle &camp_handle,
    const game_handle &manager_handle, const game_handle &worker_handle,
    const game_handle_runtime &runtime, const std::size_t world_generation,
    resolved_platform_task &resolved )
{
    if( !token.belongs_to( runtime ) ) {
        return game_handle_error{
            "stale_runtime", "CampTaskToken belongs to a different or inactive runtime"
        };
    }
    if( token.world_generation() != world_generation ) {
        return game_handle_error{
            "stale_world", "CampTaskToken belongs to a different world generation"
        };
    }
    if( !token.matches_context( camp_handle, manager_handle, worker_handle ) ) {
        return game_handle_error{
            "stale_task", "CampTaskToken is bound to different camp or actor handles"
        };
    }

    std::optional<game_handle_error> error;
    resolved.camp = resolve_camp( camp_handle, runtime, world_generation, error );
    if( resolved.camp == nullptr ) {
        return error;
    }
    resolved.manager = resolve_manager( *resolved.camp, manager_handle, runtime,
                                        world_generation, error );
    if( resolved.manager == nullptr ) {
        return error;
    }

    const std::vector<basecamp_platform_task> tasks =
        resolved.camp->platform_task_snapshot();
    const auto task_it = std::find_if( tasks.begin(), tasks.end(),
    [&token]( const basecamp_platform_task & candidate ) {
        return candidate.task_id == token.task_id();
    } );
    if( task_it == tasks.end() ) {
        return game_handle_error{
            "not_found", "The CampTask record no longer exists"
        };
    }
    if( task_it->identity_generation != token.identity_generation() ) {
        return game_handle_error{
            "stale_task", "CampTaskToken refers to a retired task generation"
        };
    }
    const bool recoverable_item_escrow =
        ( task_it->kind == basecamp_platform_recipe_work_kind ||
          task_it->kind == basecamp_platform_upgrade_work_kind ) &&
        ( task_it->state == basecamp_platform_task_state::refund_pending ||
          task_it->state == basecamp_platform_task_state::completed_unclaimed );
    if( task_it->camp_id != resolved.camp->platform_id() ||
        task_it->owner_faction != resolved.camp->get_owner() ||
        task_it->manager != resolved.manager->getID() ||
        task_it->manager_identity_generation != token.manager_identity_generation() ||
        task_it->worker.get_value() != token.worker_stable_id() ||
        task_it->worker_identity_generation != token.worker_identity_generation() ) {
        return game_handle_error{
            "stale_identity", "CampTask record ownership no longer matches its token"
        };
    }
    resolved.task = *task_it;
    if( task_it->awaiting_reconciliation ) {
        return game_handle_error{
            "awaiting_reconciliation",
            "The CampTask is waiting for its exact actor lifetime to load"
        };
    }
    if( !recoverable_item_escrow ) {
        resolved.worker = resolve_worker( *resolved.camp, worker_handle, runtime,
                                          world_generation, error );
        if( !resolved.worker ) {
            return error;
        }
        if( persistent_character_identity_generation( *resolved.manager ) !=
            token.manager_identity_generation() ||
            persistent_character_identity_generation( *resolved.worker ) !=
            token.worker_identity_generation() ) {
            return game_handle_error{
                "stale_identity", "CampTaskToken refers to a replaced actor"
            };
        }
    }
    const bool isolated_recipe_recovery =
        resolved.task.recipe_recovery_required &&
        ( resolved.task.kind == basecamp_platform_recipe_work_kind ||
          resolved.task.kind == basecamp_platform_upgrade_work_kind ) &&
        resolved.task.state == basecamp_platform_task_state::refund_pending &&
        !resolved.task.recipe_escrow.empty();
    std::string kind_error;
    if( !isolated_recipe_recovery && !validate_basecamp_platform_task_kind(
            task_it->kind, task_it->parameters,
            basecamp_platform_task_operation::resolve, kind_error ) ) {
        return game_handle_error{ "task_rejected", kind_error };
    }
    if( resolved.task.recipe_recovery_required && !isolated_recipe_recovery ) {
        return game_handle_error{
            "invalid_reservation",
            "An item escrow recovery record has no recoverable escrow"
        };
    }
    basecamp_platform_task_execution_context executor_context;
    executor_context.camp = resolved.camp;
    executor_context.task = &resolved.task;
    if( !isolated_recipe_recovery ) {
        if( !dispatch_basecamp_platform_task(
                resolved.task.kind, basecamp_platform_task_operation::resolve,
                executor_context, kind_error ) ) {
            return game_handle_error{ "task_rejected", kind_error };
        }
    }
    if( task_it->state == basecamp_platform_task_state::completed ||
        task_it->state == basecamp_platform_task_state::cancelled ) {
        return game_handle_error{
            "stale_task", "The CampTask has already been retired"
        };
    }
    if( task_it->state == basecamp_platform_task_state::running &&
        ( !resolved.worker->assigned_camp ||
          *resolved.worker->assigned_camp != resolved.camp->camp_omt_pos() ||
          !resolved.camp->has_exact_worker( *resolved.worker ) ) ) {
        return game_handle_error{
            "reservation_missing", "The CampTask worker reservation is no longer live"
        };
    }
    return std::nullopt;
}

std::optional<camp_task_token> current_platform_task_token(
    const basecamp_platform_task &task, const game_handle &camp_handle,
    const game_handle &manager_handle, const game_handle &worker_handle,
    const game_handle_runtime &runtime, const std::size_t world_generation )
{
    if( task.state != basecamp_platform_task_state::pending &&
        task.state != basecamp_platform_task_state::running &&
        task.state != basecamp_platform_task_state::refund_pending &&
        task.state != basecamp_platform_task_state::completed_unclaimed ) {
        return std::nullopt;
    }
    return make_camp_task_token( task, camp_handle, manager_handle, worker_handle,
                                 runtime, world_generation );
}

sol::table create_platform_task(
    sol::this_state lua, const game_handle &camp_handle,
    const game_handle &manager_handle, const game_handle &worker_handle,
    const std::string &kind, const sol::optional<sol::table> &requested_descriptor,
    const game_handle_runtime &runtime,
    const std::size_t world_generation )
{
    sol::state_view state( lua );
    if( kind.empty() || kind.size() > maximum_task_kind_bytes ) {
        return make_game_error_result( state, {
            "invalid_kind", "CampTask kind must contain 1..64 bytes"
        } );
    }
    std::string parameter_schema;
    std::optional<basecamp_platform_resource_work> resource_work;
    std::optional<basecamp_platform_recipe_work> recipe_work;
    std::optional<basecamp_platform_upgrade_work> upgrade_work;
    if( kind == basecamp_platform_resource_work_kind ) {
        if( !requested_descriptor ) {
            return make_game_error_result( state, {
                "invalid_parameters", "resource_work requires a typed descriptor"
            } );
        }
        resource_work = read_resource_work_descriptor( *requested_descriptor );
        parameter_schema = std::string( basecamp_platform_resource_work_parameter_schema );
    } else if( kind == basecamp_platform_recipe_work_kind ) {
        if( !requested_descriptor ) {
            return make_game_error_result( state, {
                "invalid_parameters", "recipe_work requires a typed descriptor"
            } );
        }
        recipe_work = read_recipe_work_descriptor(
                          *requested_descriptor, runtime, world_generation );
        parameter_schema = std::string( basecamp_platform_recipe_work_parameter_schema );
    } else if( kind == basecamp_platform_upgrade_work_kind ) {
        if( !requested_descriptor ) {
            return make_game_error_result( state, {
                "invalid_parameters", "upgrade_work requires a typed descriptor"
            } );
        }
        upgrade_work = read_upgrade_work_descriptor(
                           *requested_descriptor, runtime, world_generation );
        parameter_schema = std::string( basecamp_platform_upgrade_work_parameter_schema );
    } else if( requested_descriptor ) {
        return make_game_error_result( state, {
            "invalid_parameters", "this Platform task kind does not accept a descriptor"
        } );
    }
    std::string kind_error;
    if( !validate_basecamp_platform_task_kind(
            kind, parameter_schema, basecamp_platform_task_operation::preflight, kind_error ) ) {
        return make_game_error_result( state, {
            find_basecamp_platform_task_executor( kind ) == nullptr ?
            "unsupported_kind" : "invalid_parameters", kind_error
        } );
    }
    std::optional<game_handle_error> error;
    basecamp *camp = resolve_camp( camp_handle, runtime, world_generation, error );
    if( camp == nullptr ) {
        return make_game_error_result( state, *error );
    }
    Character *manager = resolve_manager( *camp, manager_handle, runtime,
                                          world_generation, error );
    if( manager == nullptr ) {
        return make_game_error_result( state, *error );
    }
    npc_ptr worker = resolve_worker( *camp, worker_handle, runtime,
                                     world_generation, error );
    if( !worker ) {
        return make_game_error_result( state, *error );
    }
    if( worker->assigned_camp || camp->has_exact_worker( *worker ) ) {
        return make_game_error_result( state, {
            "worker_busy", "The exact worker is already assigned to a camp"
        } );
    }
    if( upgrade_work ) {
        std::string target_error;
        if( !camp->platform_validate_upgrade_target( *upgrade_work, target_error ) ) {
            return make_game_error_result( state, {
                "invalid_target", target_error
            } );
        }
    }

    basecamp_platform_task task;
    task.camp_id = camp->platform_id();
    task.owner_faction = camp->get_owner();
    task.manager = manager->getID();
    task.worker = worker->getID();
    task.manager_identity_generation = persistent_character_identity_generation( *manager );
    task.worker_identity_generation = persistent_character_identity_generation( *worker );
    task.kind = kind;
    task.parameters = parameter_schema;
    task.resource_work = std::move( resource_work );
    task.recipe_work = std::move( recipe_work );
    task.upgrade_work = std::move( upgrade_work );
    std::string rejection;
    if( !camp->platform_create_task( task, rejection ) ) {
        return make_game_error_result( state, task_rejection( rejection ) );
    }
    const camp_task_token token = make_camp_task_token(
                                      task, camp_handle, manager_handle, worker_handle,
                                      runtime, world_generation );
    return make_game_value_result( state, sol::make_object( state,
                                   snapshot_platform_task( state, task, camp_handle,
                                           manager_handle, worker_handle, runtime,
                                           world_generation, token ) ) );
}

sol::table get_platform_task(
    sol::this_state lua, const game_handle &camp_handle,
    const game_handle &manager_handle, const game_handle &worker_handle,
    const camp_task_token &token, const game_handle_runtime &runtime,
    const std::size_t world_generation )
{
    sol::state_view state( lua );
    resolved_platform_task resolved;
    if( const std::optional<game_handle_error> error = resolve_platform_task(
                token, camp_handle, manager_handle, worker_handle, runtime,
                world_generation, resolved ) ) {
        return make_game_error_result( state, *error );
    }
    const camp_task_token current = make_camp_task_token(
                                        resolved.task, camp_handle, manager_handle,
                                        worker_handle, runtime, world_generation );
    return make_game_value_result( state, sol::make_object( state,
                                   snapshot_platform_task( state, resolved.task,
                                           camp_handle, manager_handle, worker_handle,
                                           runtime, world_generation, current ) ) );
}

sol::table page_platform_tasks(
    sol::this_state lua, const game_handle &camp_handle,
    const game_handle &manager_handle, const game_handle &worker_handle,
    const sol::optional<sol::table> &requested,
    const game_handle_runtime &runtime, const std::size_t world_generation )
{
    sol::state_view state( lua );
    const camp_page_options options = read_camp_page_options(
                                          requested, "services.camps.tasks.page",
                                          default_task_limit, maximum_task_limit );
    std::optional<game_handle_error> error;
    basecamp *camp = resolve_camp( camp_handle, runtime, world_generation, error );
    if( camp == nullptr ) {
        return make_game_error_result( state, *error );
    }
    Character *manager = resolve_manager( *camp, manager_handle, runtime,
                                          world_generation, error );
    if( manager == nullptr ) {
        return make_game_error_result( state, *error );
    }
    npc_ptr worker = resolve_worker( *camp, worker_handle, runtime,
                                     world_generation, error );
    const bool has_recovery_worker_reference =
        !worker && error &&
        ( error->code == "destroyed" || error->code == "dead" ||
          error->code == "stale_identity" ) &&
        worker_handle.kind() == game_handle_kind::creature &&
        worker_handle.subtype_name() == "npc" &&
        worker_handle.locator().stable_id > 0 &&
        worker_handle.identity_generation() > 0;
    if( !worker && !has_recovery_worker_reference ) {
        return make_game_error_result( state, *error );
    }
    const std::uint64_t manager_generation =
        persistent_character_identity_generation( *manager );
    const std::uint64_t worker_generation = worker ?
                                            persistent_character_identity_generation( *worker ) :
                                            worker_handle.identity_generation();
    const std::int64_t worker_stable_id = worker ? worker->getID().get_value() :
                                          worker_handle.locator().stable_id;
    std::vector<basecamp_platform_task> matching;
    for( const basecamp_platform_task &task : camp->platform_task_snapshot() ) {
        if( task.manager != manager->getID() ||
            task.worker.get_value() != worker_stable_id ) {
            continue;
        }
        const bool recoverable_item_escrow =
            ( task.kind == basecamp_platform_recipe_work_kind ||
              task.kind == basecamp_platform_upgrade_work_kind ) &&
            ( task.state == basecamp_platform_task_state::refund_pending ||
              task.state == basecamp_platform_task_state::completed_unclaimed );
        if( !worker && !recoverable_item_escrow ) {
            return make_game_error_result( state, *error );
        }
        if( task.awaiting_reconciliation ) {
            return make_game_error_result( state, {
                "awaiting_reconciliation",
                "A persisted CampTask is waiting for actor reconciliation"
            } );
        }
        basecamp_platform_task checked_task = task;
        basecamp_platform_task_execution_context executor_context;
        executor_context.camp = camp;
        executor_context.task = &checked_task;
        const bool isolated_item_recovery =
            checked_task.recipe_recovery_required &&
            ( checked_task.kind == basecamp_platform_recipe_work_kind ||
              checked_task.kind == basecamp_platform_upgrade_work_kind ) &&
            checked_task.state == basecamp_platform_task_state::refund_pending &&
            !checked_task.recipe_escrow.empty();
        std::string kind_error;
        if( !isolated_item_recovery && !validate_basecamp_platform_task_kind(
                task.kind, task.parameters, basecamp_platform_task_operation::resolve,
                kind_error ) ) {
            return make_game_error_result( state, {
                "task_rejected", kind_error
            } );
        }
        if( !isolated_item_recovery ) {
            if( !dispatch_basecamp_platform_task(
                    checked_task.kind, basecamp_platform_task_operation::resolve,
                    executor_context, kind_error ) ) {
                return make_game_error_result( state, {
                    "invalid_reservation", kind_error
                } );
            }
        }
        if( task.manager_identity_generation != manager_generation ||
            task.worker_identity_generation != worker_generation ) {
            return make_game_error_result( state, {
                "stale_identity", "A persisted CampTask refers to a replaced actor"
            } );
        }
        if( task.state == basecamp_platform_task_state::running && worker &&
            ( !worker->assigned_camp ||
              *worker->assigned_camp != camp->camp_omt_pos() ||
              !camp->has_exact_worker( *worker ) ) ) {
            return make_game_error_result( state, {
                "reservation_missing", "A running CampTask has no live worker reservation"
            } );
        }
        matching.push_back( task );
    }
    const std::size_t begin = std::min( options.offset, matching.size() );
    const std::size_t end = std::min(
                                matching.size(), begin + static_cast<std::size_t>( options.limit ) );
    sol::table entries = state.create_table();
    int returned = 0;
    for( std::size_t index = begin; index < end; ++index ) {
        const basecamp_platform_task &task = matching[index];
        std::optional<camp_task_token> token;
        if( task.state == basecamp_platform_task_state::pending ||
            task.state == basecamp_platform_task_state::running ||
            task.state == basecamp_platform_task_state::refund_pending ||
            task.state == basecamp_platform_task_state::completed_unclaimed ) {
            token = make_camp_task_token( task, camp_handle, manager_handle,
                                          worker_handle, runtime, world_generation );
        }
        entries[++returned] = snapshot_platform_task(
                                  state, task, camp_handle, manager_handle, worker_handle,
                                  runtime, world_generation, token );
    }
    sol::table value = state.create_table();
    value["camp"] = camp_handle;
    value["manager"] = manager_handle;
    value["worker"] = worker_handle;
    value["tasks"] = std::move( entries );
    value["total"] = static_cast<lua_Integer>( matching.size() );
    value["offset"] = static_cast<lua_Integer>( options.offset );
    value["limit"] = options.limit;
    value["returned"] = returned;
    value["complete"] = end == matching.size();
    value["truncated"] = end < matching.size();
    return make_game_value_result( state, sol::make_object( state, std::move( value ) ) );
}

} // namespace cata::lua_platform::camps_service_detail

#endif // CATA_ENABLE_LUA_PLATFORM
