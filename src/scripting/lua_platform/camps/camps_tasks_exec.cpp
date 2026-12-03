#include "scripting/lua_platform/camps/camps_internal.h"

#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM

namespace cata::lua_platform::camps_service_detail
{

static sol::table resolve_recipe_escrow(
    sol::this_state lua, const game_handle &camp_handle,
    const game_handle &manager_handle, const game_handle &worker_handle,
    const camp_task_token &token, const sol::optional<sol::table> &destination_holder,
    const bool require_destination, const game_handle_runtime &runtime,
    const std::size_t world_generation )
{
    sol::state_view state( lua );
    if( !destination_holder ) {
        if( require_destination ) {
            return make_game_error_result( state, {
                "invalid_destination",
                "recipe_work escrow resolution requires an explicit destination holder"
            } );
        }
        return get_platform_task( lua, camp_handle, manager_handle, worker_handle,
                                  token, runtime, world_generation );
    }

    resolved_platform_task resolved;
    if( const std::optional<game_handle_error> error = resolve_platform_task(
            token, camp_handle, manager_handle, worker_handle, runtime,
            world_generation, resolved ) ) {
        return make_game_error_result( state, *error );
    }
    const bool item_escrow_task =
        resolved.task.recipe_work || resolved.task.upgrade_work ||
        resolved.task.recipe_recovery_required;
    if( !item_escrow_task ||
        ( resolved.task.state != basecamp_platform_task_state::refund_pending &&
          resolved.task.state != basecamp_platform_task_state::completed_unclaimed ) ||
        resolved.task.recipe_escrow.empty() ) {
        return make_game_error_result( state, {
            "task_rejected",
            "Only refund_pending or completed_unclaimed item-escrow tasks retain recoverable escrow"
        } );
    }

    const std::vector<basecamp_platform_recipe_escrow_item> escrow =
        resolved.task.recipe_escrow;
    platform_recipe_item_transaction transaction;
    if( const std::optional<game_handle_error> error = restore_platform_recipe_items(
            escrow, *destination_holder, runtime, world_generation, transaction ) ) {
        return make_game_error_result( state, *error );
    }

    const bool completed =
        resolved.task.state == basecamp_platform_task_state::completed_unclaimed;
    std::string rejection;
    const time_point now = calendar::now( resolved.camp->world() );
    if( !resolved.camp->platform_claim_recipe_escrow(
            token.task_id(), token.identity_generation(), now,
            completed, escrow, rejection ) ) {
        const bool rolled_back = transaction.rollback_now();
        if( !rolled_back ) {
            return make_game_error_result( state, {
                "rollback_failed",
                "recipe_work escrow claim failed and destination rollback failed"
            } );
        }
        return make_game_error_result( state, task_rejection( rejection ) );
    }
    transaction.commit();

    const std::vector<basecamp_platform_task> tasks =
        resolved.camp->platform_task_snapshot();
    const auto task_it = std::find_if( tasks.begin(), tasks.end(),
    [&token]( const basecamp_platform_task & candidate ) {
        return candidate.task_id == token.task_id();
    } );
    if( task_it == tasks.end() ) {
        return make_game_error_result( state, {
            "not_found", "Claimed recipe_work task was not retained"
        } );
    }
    return make_game_value_result( state, sol::make_object( state,
            snapshot_platform_task( state, *task_it,
                                    camp_handle, manager_handle, worker_handle,
                                    runtime, world_generation,
                                    current_platform_task_token(
                                        *task_it, camp_handle, manager_handle,
                                        worker_handle, runtime, world_generation ) ) ) );
}

static sol::table start_platform_task(
    sol::this_state lua, const game_handle &camp_handle,
    const game_handle &manager_handle, const game_handle &worker_handle,
    const camp_task_token &token,
    const sol::optional<sol::object> &requested_items_or_duration,
    const sol::optional<std::int64_t> &requested_duration_turns,
    const game_handle_runtime &runtime, const std::size_t world_generation )
{
    sol::state_view state( lua );
    const sol::object requested_arg = requested_items_or_duration ?
                                      *requested_items_or_duration : sol::object();
    resolved_platform_task resolved;
    if( const std::optional<game_handle_error> error = resolve_platform_task(
            token, camp_handle, manager_handle, worker_handle, runtime,
            world_generation, resolved ) ) {
        return make_game_error_result( state, *error );
    }
    std::int64_t duration_turns = 0;
    if( resolved.task.recipe_work || resolved.task.upgrade_work ) {
        if( !requested_arg.is<sol::table>() ) {
            return make_game_error_result( state, {
                "invalid_parameters",
                "item-escrow task start requires explicit typed Item requests"
            } );
        }
        const std::int64_t descriptor_duration = resolved.task.recipe_work ?
            resolved.task.recipe_work->duration_turns :
            resolved.task.upgrade_work->duration_turns;
        if( requested_duration_turns && *requested_duration_turns != descriptor_duration ) {
            return make_game_error_result( state, {
                "invalid_duration",
                "item-escrow task start duration must match its typed descriptor"
            } );
        }
        duration_turns = descriptor_duration;
    } else if( resolved.task.resource_work ) {
        if( requested_arg.valid() &&
            requested_arg.get_type() != sol::type::nil ) {
            if( !requested_arg.is<lua_Integer>() ) {
                return make_game_error_result( state, {
                    "invalid_duration", "Platform task start expected a duration integer"
                } );
            }
            const std::int64_t inline_duration = static_cast<std::int64_t>(
                    requested_arg.as<lua_Integer>() );
            if( requested_duration_turns && *requested_duration_turns != inline_duration ) {
                return make_game_error_result( state, {
                    "invalid_duration", "Platform task received two different durations"
                } );
            }
            duration_turns = inline_duration;
        } else {
            duration_turns = resolved.task.resource_work->duration_turns;
        }
        if( requested_duration_turns &&
            *requested_duration_turns != duration_turns ) {
            return make_game_error_result( state, {
                "invalid_duration",
                "resource_work start duration must match its typed descriptor"
            } );
        }
    } else {
        if( requested_arg.valid() &&
            requested_arg.get_type() != sol::type::nil ) {
            if( !requested_arg.is<lua_Integer>() ) {
                return make_game_error_result( state, {
                    "invalid_duration", "Platform task start expected a duration integer"
                } );
            }
            duration_turns = static_cast<std::int64_t>(
                                 requested_arg.as<lua_Integer>() );
        } else if( requested_duration_turns ) {
            duration_turns = *requested_duration_turns;
        } else {
            duration_turns = -1;
        }
        if( duration_turns < 0 || duration_turns > maximum_task_duration_turns ) {
            return make_game_error_result( state, {
                "invalid_duration", "CampTask duration must be within 0..1000000 turns"
            } );
        }
    }
    if( resolved.task.state != basecamp_platform_task_state::pending ) {
        return make_game_error_result( state, {
            "task_rejected", "Only a pending CampTask can start"
        } );
    }
    std::string rejection;
    const time_point now = calendar::now( resolved.camp->world() );
    if( resolved.task.recipe_work || resolved.task.upgrade_work ) {
        const std::vector<platform_recipe_item_request> requests =
            read_recipe_item_requests( requested_arg );
        platform_recipe_item_transaction transaction;
        std::vector<basecamp_platform_recipe_escrow_item> escrow;
        if( const std::optional<game_handle_error> error = stage_platform_recipe_items(
                requests, runtime, world_generation, escrow, transaction ) ) {
            return make_game_error_result( state, *error );
        }
        for( const basecamp_platform_recipe_escrow_item &entry : escrow ) {
            const std::vector<basecamp_platform_recipe_holder> &source_holders =
                resolved.task.recipe_work ? resolved.task.recipe_work->source_holders :
                resolved.task.upgrade_work->source_holders;
            const bool declared_holder = std::any_of(
                                             source_holders.begin(), source_holders.end(), [&entry](
            const basecamp_platform_recipe_holder & holder ) {
                return recipe_holder_equals( entry.source_holder, holder );
            } );
            if( !declared_holder ) {
                const bool restored = transaction.rollback_now();
                return make_game_error_result( state, {
                    restored ? "wrong_holder" : "rollback_failed",
                    restored ? "item-escrow request used an undeclared source holder" :
                    "item-escrow source rollback failed after holder validation"
                } );
            }
        }
        if( !resolved.camp->platform_start_task(
                token.task_id(), token.identity_generation(), resolved.worker,
                now, time_duration::from_turns( duration_turns ), escrow,
                rejection ) ) {
            const bool restored = transaction.rollback_now();
            if( !restored ) {
                return make_game_error_result( state, {
                    "rollback_failed", "item-escrow start failed and Item escrow rollback failed"
                } );
            }
            return make_game_error_result( state, task_rejection( rejection ) );
        }
        transaction.commit();
    } else if( !resolved.camp->platform_start_task(
                   token.task_id(), token.identity_generation(), resolved.worker,
                   now, time_duration::from_turns( duration_turns ), rejection ) ) {
        return make_game_error_result( state, task_rejection( rejection ) );
    }
    const std::vector<basecamp_platform_task> tasks =
        resolved.camp->platform_task_snapshot();
    const auto task_it = std::find_if( tasks.begin(), tasks.end(),
    [&token]( const basecamp_platform_task & candidate ) {
        return candidate.task_id == token.task_id();
    } );
    if( task_it == tasks.end() ) {
        return make_game_error_result( state, {
            "not_found", "Started CampTask was not retained"
        } );
    }
    const camp_task_token current = make_camp_task_token(
                                        *task_it, camp_handle, manager_handle,
                                        worker_handle, runtime, world_generation );
    return make_game_value_result( state, sol::make_object( state,
            snapshot_platform_task( state, *task_it,
                                    camp_handle, manager_handle, worker_handle,
                                    runtime, world_generation, current ) ) );
}

static sol::table finish_platform_task(
    sol::this_state lua, const game_handle &camp_handle,
    const game_handle &manager_handle, const game_handle &worker_handle,
    const camp_task_token &token, const bool complete,
    const game_handle_runtime &runtime, const std::size_t world_generation )
{
    sol::state_view state( lua );
    resolved_platform_task resolved;
    if( const std::optional<game_handle_error> error = resolve_platform_task(
            token, camp_handle, manager_handle, worker_handle, runtime,
            world_generation, resolved ) ) {
        return make_game_error_result( state, *error );
    }
    std::string rejection;
    const time_point now = calendar::now( resolved.camp->world() );
    if( resolved.task.recipe_work || resolved.task.upgrade_work ) {
        if( !resolved.worker ) {
            return make_game_error_result( state, {
                "stale_identity", "item-escrow finish requires the exact live worker"
            } );
        }
        if( !complete ) {
            if( resolved.task.state != basecamp_platform_task_state::running ) {
                return make_game_error_result( state, {
                    "task_rejected", "item-escrow cancel requires a running task"
                } );
            }
            if( !resolved.camp->platform_mark_recipe_refund_pending(
                    token.task_id(), token.identity_generation(), rejection ) ) {
                return make_game_error_result( state, task_rejection( rejection ) );
            }
        } else {
            if( resolved.task.state != basecamp_platform_task_state::running ) {
                return make_game_error_result( state, {
                    "task_rejected", "item-escrow complete requires a running task"
                } );
            }
            const std::vector<basecamp_platform_recipe_escrow_item> original_escrow =
                resolved.task.recipe_escrow;
            std::vector<basecamp_platform_recipe_escrow_item> remaining_escrow;
            if( resolved.task.recipe_work ) {
                if( !resolved.camp->platform_prepare_recipe_completion(
                        token.task_id(), token.identity_generation(), resolved.worker,
                        now, remaining_escrow, rejection ) ) {
                    return make_game_error_result( state, task_rejection( rejection ) );
                }
                if( !resolved.camp->platform_complete_recipe_task(
                        token.task_id(), token.identity_generation(), resolved.worker,
                        now, original_escrow, remaining_escrow, rejection ) ) {
                    return make_game_error_result( state, task_rejection( rejection ) );
                }
            } else {
                if( !resolved.camp->platform_prepare_upgrade_completion(
                        token.task_id(), token.identity_generation(), resolved.worker,
                        now, remaining_escrow, rejection ) ) {
                    return make_game_error_result( state, task_rejection( rejection ) );
                }
                if( !resolved.camp->platform_complete_upgrade_task(
                        token.task_id(), token.identity_generation(), resolved.worker,
                        now, original_escrow, remaining_escrow, rejection ) ) {
                    return make_game_error_result( state, task_rejection( rejection ) );
                }
            }
        }

        const std::vector<basecamp_platform_task> tasks =
            resolved.camp->platform_task_snapshot();
        const auto task_it = std::find_if( tasks.begin(), tasks.end(),
        [&token]( const basecamp_platform_task & candidate ) {
            return candidate.task_id == token.task_id();
        } );
        if( task_it == tasks.end() ) {
            return make_game_error_result( state, {
                "not_found", "Finished recipe_work task was not retained"
            } );
        }
        return make_game_value_result( state, sol::make_object( state,
                snapshot_platform_task( state, *task_it,
                                        camp_handle, manager_handle, worker_handle,
                                        runtime, world_generation,
                                        current_platform_task_token(
                                            *task_it, camp_handle, manager_handle,
                                            worker_handle, runtime,
                                            world_generation ) ) ) );
    }
    if( !resolved.camp->platform_finish_task(
            token.task_id(), token.identity_generation(), resolved.worker,
            now, complete, rejection ) ) {
        return make_game_error_result( state, task_rejection( rejection ) );
    }
    const std::vector<basecamp_platform_task> tasks =
        resolved.camp->platform_task_snapshot();
    const auto task_it = std::find_if( tasks.begin(), tasks.end(),
    [&token]( const basecamp_platform_task & candidate ) {
        return candidate.task_id == token.task_id();
    } );
    if( task_it == tasks.end() ) {
        return make_game_error_result( state, {
            "not_found", "Finished CampTask was not retained"
        } );
    }
    return make_game_value_result( state, sol::make_object( state,
            snapshot_platform_task( state, *task_it,
                                    camp_handle, manager_handle, worker_handle,
                                    runtime, world_generation, std::nullopt ) ) );
}

void register_camp_task_services(
    sol::state_view lua,
    sol::table &camps,
    const std::function<game_handle_runtime()> &current_runtime_generation,
    const std::function<std::size_t()> &current_world_generation,
    const std::function<void()> &require_read,
    const std::function<void()> &require_write )
{
    struct camp_task_api_callbacks {
        std::function<game_handle_runtime()> runtime_generation;
        std::function<std::size_t()> world_generation;
        std::function<void()> read;
        std::function<void()> write;
    };
    const auto task_callbacks = std::make_shared<const camp_task_api_callbacks>(
    camp_task_api_callbacks{
        current_runtime_generation,
        current_world_generation,
        require_read,
        require_write
    } );

    sol::table tasks = lua.create_table();
    tasks.set_function( "create",
                        [task_callbacks](
                            sol::this_state state, const game_handle & camp, const game_handle & manager,
                            const game_handle & worker, const std::string & kind,
    const sol::optional<sol::table> &descriptor ) {
        task_callbacks->write();
        return create_platform_task(
                   state, camp, manager, worker, kind, descriptor,
                   task_callbacks->runtime_generation(),
                   task_callbacks->world_generation() );
    } );
    tasks.set_function( "page",
                        [task_callbacks](
                            sol::this_state state, const game_handle & camp, const game_handle & manager,
    const game_handle & worker, const sol::optional<sol::table> &options ) {
        task_callbacks->read();
        return page_platform_tasks(
                   state, camp, manager, worker, options,
                   task_callbacks->runtime_generation(),
                   task_callbacks->world_generation() );
    } );
    tasks.set_function( "get",
                        [task_callbacks](
                            sol::this_state state, const game_handle & camp, const game_handle & manager,
    const game_handle & worker, const camp_task_token & token ) {
        task_callbacks->read();
        return get_platform_task(
                   state, camp, manager, worker, token,
                   task_callbacks->runtime_generation(),
                   task_callbacks->world_generation() );
    } );
    tasks.set_function( "resolve",
                        [task_callbacks](
                            sol::this_state state, const game_handle & camp, const game_handle & manager,
                            const game_handle & worker, const camp_task_token & token,
    const sol::optional<sol::table> &destination_holder ) {
        if( destination_holder ) {
            task_callbacks->write();
        } else {
            task_callbacks->read();
        }
        return resolve_recipe_escrow(
                   state, camp, manager, worker, token, destination_holder, false,
                   task_callbacks->runtime_generation(),
                   task_callbacks->world_generation() );
    } );
    tasks.set_function( "claim",
                        [task_callbacks](
                            sol::this_state state, const game_handle & camp, const game_handle & manager,
                            const game_handle & worker, const camp_task_token & token,
    const sol::optional<sol::table> &destination_holder ) {
        task_callbacks->write();
        return resolve_recipe_escrow(
                   state, camp, manager, worker, token, destination_holder, true,
                   task_callbacks->runtime_generation(),
                   task_callbacks->world_generation() );
    } );
    tasks.set_function( "retry",
                        [task_callbacks](
                            sol::this_state state, const game_handle & camp, const game_handle & manager,
                            const game_handle & worker, const camp_task_token & token,
    const sol::optional<sol::table> &destination_holder ) {
        task_callbacks->write();
        return resolve_recipe_escrow(
                   state, camp, manager, worker, token, destination_holder, true,
                   task_callbacks->runtime_generation(),
                   task_callbacks->world_generation() );
    } );
    tasks.set_function( "start",
                        [task_callbacks](
                            sol::this_state state, const game_handle & camp, const game_handle & manager,
                            const game_handle & worker, const camp_task_token & token,
                            const sol::optional<sol::object> &requested_items_or_duration,
    const sol::optional<std::int64_t> &duration_turns ) {
        task_callbacks->write();
        return start_platform_task(
                   state, camp, manager, worker, token,
                   requested_items_or_duration, duration_turns,
                   task_callbacks->runtime_generation(),
                   task_callbacks->world_generation() );
    } );
    tasks.set_function( "cancel",
                        [task_callbacks](
                            sol::this_state state, const game_handle & camp, const game_handle & manager,
    const game_handle & worker, const camp_task_token & token ) {
        task_callbacks->write();
        return finish_platform_task(
                   state, camp, manager, worker, token, false,
                   task_callbacks->runtime_generation(),
                   task_callbacks->world_generation() );
    } );
    tasks.set_function( "recall",
                        [task_callbacks](
                            sol::this_state state, const game_handle & camp, const game_handle & manager,
    const game_handle & worker, const camp_task_token & token ) {
        task_callbacks->write();
        return finish_platform_task(
                   state, camp, manager, worker, token, false,
                   task_callbacks->runtime_generation(),
                   task_callbacks->world_generation() );
    } );
    tasks.set_function( "complete",
                        [task_callbacks](
                            sol::this_state state, const game_handle & camp, const game_handle & manager,
    const game_handle & worker, const camp_task_token & token ) {
        task_callbacks->write();
        return finish_platform_task(
                   state, camp, manager, worker, token, true,
                   task_callbacks->runtime_generation(),
                   task_callbacks->world_generation() );
    } );
    camps["tasks"] = std::move( tasks );
}

} // namespace cata::lua_platform::camps_service_detail

#endif // CATA_ENABLE_LUA_PLATFORM
