#include "domains/camp/camp_internal.h"

#include <algorithm>
#include <limits>
#include <string>
#include <string_view>
#include <vector>

#include "faction.h"
#include "npc.h"

namespace ccb::internal::camp_split
{

bool validate_recipe_work_parameters( const std::string_view parameters,
                                      std::string &error )
{
    if( parameters != basecamp_platform_recipe_work_parameter_schema ) {
        error = "recipe_work requires parameter schema '" +
                std::string( basecamp_platform_recipe_work_parameter_schema ) + "'";
        return false;
    }
    return true;
}

bool validate_upgrade_work_parameters( const std::string_view parameters,
                                       std::string &error )
{
    if( parameters != basecamp_platform_upgrade_work_parameter_schema ) {
        error = "upgrade_work requires parameter schema '" +
                std::string( basecamp_platform_upgrade_work_parameter_schema ) + "'";
        return false;
    }
    return true;
}


bool dispatch_upgrade_work_task(
    const basecamp_platform_task_operation operation,
    basecamp_platform_task_execution_context &context, std::string &error )
{
    if( context.task == nullptr ) {
        error = "upgrade_work executor requires a task context";
        return false;
    }
    const bool isolated_recovery =
        operation == basecamp_platform_task_operation::resolve &&
        context.task->recipe_recovery_required &&
        context.task->state == basecamp_platform_task_state::refund_pending &&
        !context.task->recipe_escrow.empty();
    if( !validate_upgrade_work_parameters( context.task->parameters, error ) ) {
        return false;
    }
    if( !isolated_recovery && !context.task->upgrade_work ) {
        error = "upgrade_work executor requires a typed task descriptor";
        return false;
    }
    if( !isolated_recovery &&
        !validate_basecamp_platform_upgrade_work( *context.task->upgrade_work, error ) ) {
        return false;
    }
    if( isolated_recovery ) {
        return operation == basecamp_platform_task_operation::resolve;
    }

    basecamp_platform_upgrade_work &work = *context.task->upgrade_work;
    switch( operation ) {
        case basecamp_platform_task_operation::preflight:
            if( context.upgrade_completion && context.upgrade_prepare_only ) {
                if( context.camp == nullptr || context.worker == nullptr ||
                    context.recipe_original_escrow == nullptr ||
                    context.recipe_escrow == nullptr ||
                    context.task->state != basecamp_platform_task_state::running ||
                    context.task->upgrade_commit_marker != 0 ||
                    context.task->upgrade_applying_marker != 0 ||
                    context.now == calendar::before_time_starts ||
                    context.now < context.task->due_at ||
                    !recipe_escrow_equal( context.task->recipe_escrow,
                                          *context.recipe_original_escrow ) ||
                    context.worker->is_dead() ||
                    context.worker->getID() != context.task->worker ||
                    context.worker->platform_identity_generation() !=
                    context.task->worker_identity_generation ) {
                    error = "upgrade_work completion preflight has a stale task, worker, or escrow";
                    return false;
                }
                if( !context.camp->platform_validate_upgrade_target( work, error ) ||
                    !upgrade_escrow_matches_work( work, context.task->recipe_escrow,
                                                  context.worker.get(), error ) ) {
                    return false;
                }
                if( !context.recipe_escrow->empty() &&
                    !upgrade_escrow_shape_matches_work( work, *context.recipe_escrow,
                                                        error ) ) {
                    return false;
                }
                if( context.task->identity_generation ==
                    std::numeric_limits<std::uint64_t>::max() ) {
                    error = "upgrade_work task generation cannot be retired";
                    return false;
                }
                // This copy is part of the pre-mapgen staged transaction.  No
                // item vector or allocation is needed after mapgen succeeds.
                context.task->recipe_escrow = *context.recipe_escrow;
                context.task->upgrade_applying_marker = context.task->identity_generation;
                return true;
            }
            if( context.task->state != basecamp_platform_task_state::pending ||
                context.task->started_at != calendar::before_time_starts ||
                context.task->due_at != calendar::before_time_starts ||
                context.task->finished_at || !context.task->recipe_escrow.empty() ||
                context.task->upgrade_commit_marker != 0 ||
                context.task->upgrade_applying_marker != 0 ) {
                error = "upgrade_work task has invalid initial state";
                return false;
            }
            return true;
        case basecamp_platform_task_operation::resolve:
            if( context.task->upgrade_applying_marker != 0 ) {
                error = "upgrade_work task requires authoritative applying-marker recovery";
                return false;
            }
            if( ( context.task->state == basecamp_platform_task_state::running &&
                  context.task->upgrade_commit_marker != 0 ) ||
                ( context.task->state == basecamp_platform_task_state::refund_pending &&
                  context.task->upgrade_commit_marker != 0 ) ||
                ( context.task->state == basecamp_platform_task_state::completed_unclaimed &&
                  context.task->upgrade_commit_marker == 0 ) ) {
                error = "upgrade_work task has an invalid settlement commit marker";
                return false;
            }
            if( context.task->state == basecamp_platform_task_state::running ||
                context.task->state == basecamp_platform_task_state::refund_pending ||
                context.task->state == basecamp_platform_task_state::completed_unclaimed ) {
                if( context.task->recipe_escrow.empty() ||
                    !upgrade_escrow_shape_matches_work( work,
                                                        context.task->recipe_escrow, error ) ) {
                    return false;
                }
            } else if( !context.task->recipe_escrow.empty() ) {
                error = "non-running upgrade_work task retains an escrow";
                return false;
            }
            return true;
        case basecamp_platform_task_operation::start: {
            if( context.camp == nullptr || context.worker == nullptr ||
                context.staged_tasks == nullptr || context.staged_assigned == nullptr ||
                context.recipe_escrow == nullptr ) {
                error = "upgrade_work start requires camp, worker, and escrow staging context";
                return false;
            }
            if( context.task->state != basecamp_platform_task_state::pending ||
                context.now == calendar::before_time_starts ||
                context.duration != time_duration::from_turns( work.duration_turns ) ) {
                error = "upgrade_work start time or duration does not match its descriptor";
                return false;
            }
            if( !context.worker->getID().is_valid() || context.worker->is_dead() ||
                context.worker->get_faction() == nullptr ||
                context.worker->get_faction()->id != context.camp->get_owner() ||
                context.task->worker != context.worker->getID() ||
                context.task->worker_identity_generation !=
                context.worker->platform_identity_generation() ) {
                error = "upgrade_work worker identity or owner is not live";
                return false;
            }
            if( context.worker->assigned_camp || context.camp->has_exact_worker( *context.worker ) ) {
                error = "upgrade_work worker is already assigned";
                return false;
            }
            if( std::any_of( context.staged_tasks->begin(), context.staged_tasks->end(),
            [&context]( const basecamp_platform_task & candidate ) {
            return candidate.task_id != context.task->task_id &&
                   platform_task_is_active( candidate ) &&
                       candidate.worker == context.worker->getID() &&
                       candidate.worker_identity_generation ==
                       context.worker->platform_identity_generation();
            } ) ) {
                error = "upgrade_work worker already has another active task";
                return false;
            }
            if( !context.camp->platform_validate_upgrade_target( work, error ) ||
                !upgrade_escrow_matches_work( work, *context.recipe_escrow,
                                              context.worker.get(), error ) ) {
                return false;
            }
            context.task->recipe_escrow = *context.recipe_escrow;
            context.task->state = basecamp_platform_task_state::running;
            context.task->started_at = context.now;
            context.task->due_at = context.now + context.duration;
            context.task->finished_at.reset();
            context.task->upgrade_commit_marker = 0;
            context.task->upgrade_applying_marker = 0;
            context.task->awaiting_reconciliation = false;
            context.staged_assigned->push_back( context.worker );
            context.commit_worker_assignment = true;
            return true;
        }
        case basecamp_platform_task_operation::cancel: {
            if( context.recipe_claim ) {
                if( ( context.task->state != basecamp_platform_task_state::refund_pending &&
                      context.task->state != basecamp_platform_task_state::completed_unclaimed ) ||
                    context.recipe_escrow == nullptr ||
                    !recipe_escrow_equal( context.task->recipe_escrow,
                                          *context.recipe_escrow ) ||
                    ( context.task->state == basecamp_platform_task_state::refund_pending &&
                      context.task->upgrade_commit_marker != 0 ) ||
                    ( context.task->state == basecamp_platform_task_state::completed_unclaimed &&
                      context.task->upgrade_commit_marker == 0 ) ) {
                    error = "upgrade_work escrow claim does not match the persisted task";
                    return false;
                }
                if( context.task->identity_generation ==
                    std::numeric_limits<std::uint64_t>::max() ) {
                    error = "upgrade_work task generation cannot be retired";
                    return false;
                }
                ++context.task->identity_generation;
                context.task->recipe_escrow.clear();
                context.task->upgrade_commit_marker = 0;
                context.task->upgrade_applying_marker = 0;
                context.task->state = context.complete ?
                                      basecamp_platform_task_state::completed :
                                      basecamp_platform_task_state::cancelled;
                context.task->finished_at = context.now;
                context.task->awaiting_reconciliation = false;
                return true;
            }
            if( context.camp == nullptr || context.worker == nullptr ||
                context.staged_assigned == nullptr || context.task->state !=
                basecamp_platform_task_state::running ||
                context.task->recipe_escrow.empty() || context.worker->is_dead() ||
                context.worker->getID() != context.task->worker ||
                context.worker->platform_identity_generation() !=
                context.task->worker_identity_generation ) {
                error = "upgrade_work cancel requires the exact live worker and running escrow";
                return false;
            }
            const auto assigned = std::find_if( context.staged_assigned->begin(),
            context.staged_assigned->end(), [&context]( const npc_ptr & candidate ) {
                return candidate && candidate.get() == context.worker.get();
            } );
            if( assigned == context.staged_assigned->end() ) {
                error = "upgrade_work worker reservation is not owned by this camp";
                return false;
            }
            if( context.task->identity_generation ==
                std::numeric_limits<std::uint64_t>::max() ) {
                error = "upgrade_work task generation cannot be retired";
                return false;
            }
            context.staged_assigned->erase( assigned );
            context.commit_worker_release = true;
            ++context.task->identity_generation;
            context.task->upgrade_commit_marker = 0;
            context.task->upgrade_applying_marker = 0;
            context.task->state = basecamp_platform_task_state::refund_pending;
            context.task->finished_at.reset();
            context.task->awaiting_reconciliation = false;
            return true;
        }
        case basecamp_platform_task_operation::complete:
            if( context.recipe_claim ) {
                // Claiming a completed escrow is a terminal no-fail operation;
                // the item transfer was preflighted by the Lua holder layer.
                if( context.task->identity_generation ==
                    std::numeric_limits<std::uint64_t>::max() ) {
                    error = "upgrade_work task generation cannot be retired";
                    return false;
                }
                ++context.task->identity_generation;
                context.task->recipe_escrow.clear();
                context.task->upgrade_commit_marker = 0;
                context.task->upgrade_applying_marker = 0;
                context.task->state = context.complete ?
                                      basecamp_platform_task_state::completed :
                                      basecamp_platform_task_state::cancelled;
                context.task->finished_at = context.now;
                context.task->awaiting_reconciliation = false;
                return true;
            }
            if( !context.upgrade_completion || context.upgrade_prepare_only ) {
                error = "upgrade_work completion requires the transactional upgrade path";
                return false;
            }
            if( context.upgrade_commit_ready ) {
                // All fallible work, including the vector copy, was completed
                // before mapgen.  This branch only publishes already-staged
                // scalar state and removes the known worker reservation.
                context.task->upgrade_commit_marker = context.task->identity_generation;
                context.task->upgrade_applying_marker = 0;
                context.task->state = context.task->recipe_escrow.empty() ?
                                      basecamp_platform_task_state::completed :
                                      basecamp_platform_task_state::completed_unclaimed;
                context.task->finished_at = context.now;
                if( context.staged_assigned != nullptr && context.worker != nullptr ) {
                    const auto assigned = std::find_if(
                                              context.staged_assigned->begin(), context.staged_assigned->end(),
                    [&context]( const npc_ptr & candidate ) {
                        return candidate && candidate.get() == context.worker.get();
                    } );
                    if( assigned != context.staged_assigned->end() ) {
                        context.staged_assigned->erase( assigned );
                    }
                    context.commit_worker_release = true;
                }
                ++context.task->identity_generation;
                context.task->awaiting_reconciliation = false;
                return true;
            }
            error = "upgrade_work completion commit was not armed by its transaction";
            return false;
    }
    error = "unknown upgrade_work operation";
    return false;
}

bool dispatch_recipe_work_task(
    const basecamp_platform_task_operation operation,
    basecamp_platform_task_execution_context &context, std::string &error )
{
    if( context.task == nullptr || !context.task->recipe_work ) {
        error = "recipe_work executor requires a typed task descriptor";
        return false;
    }
    const bool isolated_recovery =
        operation == basecamp_platform_task_operation::resolve &&
        context.task->recipe_recovery_required &&
        context.task->state == basecamp_platform_task_state::refund_pending &&
        !context.task->recipe_escrow.empty();
    if( !validate_recipe_work_parameters( context.task->parameters, error ) ||
        ( !isolated_recovery &&
          !validate_basecamp_platform_recipe_work( *context.task->recipe_work, error ) ) ) {
        return false;
    }
    basecamp_platform_recipe_work &work = *context.task->recipe_work;
    switch( operation ) {
        case basecamp_platform_task_operation::preflight:
            if( context.task->state != basecamp_platform_task_state::pending ||
                context.task->started_at != calendar::before_time_starts ||
                context.task->due_at != calendar::before_time_starts ||
                context.task->finished_at || !context.task->recipe_escrow.empty() ||
                context.task->recipe_commit_marker != 0 ) {
                error = "recipe_work task has invalid initial state";
                return false;
            }
            return true;
        case basecamp_platform_task_operation::resolve:
            if( isolated_recovery ) {
                return true;
            }
            if( ( context.task->state == basecamp_platform_task_state::running &&
                  context.task->recipe_commit_marker != 0 ) ||
                ( context.task->state == basecamp_platform_task_state::refund_pending &&
                  context.task->recipe_commit_marker != 0 ) ||
                ( context.task->state == basecamp_platform_task_state::completed_unclaimed &&
                  context.task->recipe_commit_marker == 0 ) ) {
                error = "recipe_work task has an invalid settlement commit marker";
                return false;
            }
            if( context.task->state == basecamp_platform_task_state::running ||
                context.task->state == basecamp_platform_task_state::refund_pending ||
                context.task->state == basecamp_platform_task_state::completed_unclaimed ) {
                if( context.task->recipe_escrow.empty() ||
                    !recipe_escrow_shape_matches_work( work,
                                                       context.task->recipe_escrow, error ) ) {
                    return false;
                }
            } else if( !context.task->recipe_escrow.empty() ) {
                error = "non-running recipe_work task retains an escrow";
                return false;
            }
            return true;
        case basecamp_platform_task_operation::start: {
            if( context.camp == nullptr || !context.worker ||
                context.staged_tasks == nullptr || context.staged_assigned == nullptr ||
                context.recipe_escrow == nullptr ) {
                error = "recipe_work start requires camp, worker, and escrow staging context";
                return false;
            }
            if( context.task->state != basecamp_platform_task_state::pending ||
                context.now == calendar::before_time_starts ||
                context.duration != time_duration::from_turns( work.duration_turns ) ) {
                error = "recipe_work start time or duration does not match its descriptor";
                return false;
            }
            if( context.task->worker != context.worker->getID() ||
                context.task->worker_identity_generation !=
                context.worker->platform_identity_generation() ||
                !context.worker->getID().is_valid() || context.worker->is_dead() ||
                context.worker->get_faction() == nullptr ||
                context.worker->get_faction()->id != context.camp->get_owner() ) {
                error = "recipe_work worker identity or owner is not live";
                return false;
            }
            if( context.worker->assigned_camp || context.camp->has_exact_worker( *context.worker ) ) {
                error = "recipe_work worker is already assigned";
                return false;
            }
            if( std::any_of( context.staged_tasks->begin(), context.staged_tasks->end(),
            [&context]( const basecamp_platform_task & candidate ) {
            const bool active = candidate.task_id != context.task->task_id &&
                                platform_task_is_active( candidate );
                return active && candidate.worker == context.worker->getID() &&
                       candidate.worker_identity_generation ==
                       context.worker->platform_identity_generation();
            } ) ) {
                error = "recipe_work worker already has another active task";
                return false;
            }
            if( !recipe_escrow_matches_work( work, *context.recipe_escrow,
                                             context.worker.get(), error ) ) {
                return false;
            }
            context.task->recipe_escrow = *context.recipe_escrow;
            context.task->state = basecamp_platform_task_state::running;
            context.task->started_at = context.now;
            context.task->due_at = context.now + context.duration;
            context.task->finished_at.reset();
            context.task->awaiting_reconciliation = false;
            context.staged_assigned->push_back( context.worker );
            context.commit_worker_assignment = true;
            return true;
        }
        case basecamp_platform_task_operation::cancel:
        case basecamp_platform_task_operation::complete: {
            if( context.camp == nullptr || context.staged_tasks == nullptr ||
                context.recipe_escrow == nullptr ) {
                error = "recipe_work finish requires camp, task, and escrow context";
                return false;
            }
            if( context.recipe_claim ) {
                if( ( context.task->state != basecamp_platform_task_state::refund_pending &&
                      context.task->state != basecamp_platform_task_state::completed_unclaimed ) ||
                    !recipe_escrow_equal( context.task->recipe_escrow,
                                          *context.recipe_escrow ) ) {
                    error = "recipe_work escrow claim does not match the persisted task";
                    return false;
                }
                if( ( context.task->state == basecamp_platform_task_state::refund_pending &&
                      context.task->recipe_commit_marker != 0 ) ||
                    ( context.task->state == basecamp_platform_task_state::completed_unclaimed &&
                      context.task->recipe_commit_marker == 0 ) ) {
                    error = "recipe_work escrow claim has an invalid commit marker";
                    return false;
                }
                if( context.task->identity_generation ==
                    std::numeric_limits<std::uint64_t>::max() ) {
                    error = "recipe_work task generation cannot be retired";
                    return false;
                }
                ++context.task->identity_generation;
                context.task->recipe_escrow.clear();
                context.task->state = context.complete ?
                                      basecamp_platform_task_state::completed :
                                      basecamp_platform_task_state::cancelled;
                if( !context.complete ) {
                    context.task->recipe_commit_marker = 0;
                }
                context.task->finished_at = context.now;
                context.task->awaiting_reconciliation = false;
                return true;
            }
            if( context.worker == nullptr || context.staged_assigned == nullptr ) {
                error = "recipe_work finish requires an exact live worker";
                return false;
            }
            if( context.task->state != basecamp_platform_task_state::running ) {
                error = "recipe_work task is not running";
                return false;
            }
            if( context.worker->getID() != context.task->worker ||
                context.worker->platform_identity_generation() !=
                context.task->worker_identity_generation || context.worker->is_dead() ) {
                error = "recipe_work worker is stale for finish";
                return false;
            }
            const auto assigned = std::find_if(
                                      context.staged_assigned->begin(),
            context.staged_assigned->end(), [&context]( const npc_ptr & candidate ) {
                return candidate && candidate.get() == context.worker.get();
            } );
            if( assigned == context.staged_assigned->end() ) {
                error = "recipe_work worker reservation is not owned by this camp";
                return false;
            }
            if( context.complete ) {
                if( !context.recipe_completion || context.recipe_original_escrow == nullptr ||
                    context.now < context.task->due_at ||
                    context.task->recipe_commit_marker != 0 ||
                    !recipe_escrow_equal( context.task->recipe_escrow,
                                          *context.recipe_original_escrow ) ||
                    context.recipe_escrow->empty() ||
                    !recipe_escrow_shape_matches_work( *context.task->recipe_work,
                                                       *context.recipe_escrow, error ) ) {
                    if( error.empty() ) {
                        error = "recipe_work completion escrow is not fully preflighted";
                    }
                    return false;
                }
                context.task->recipe_escrow = *context.recipe_escrow;
                context.task->recipe_commit_marker = context.task->identity_generation;
                context.task->state = basecamp_platform_task_state::completed_unclaimed;
            } else {
                if( !recipe_escrow_equal( context.task->recipe_escrow,
                                          *context.recipe_escrow ) ) {
                    error = "recipe_work refund escrow changed before finish";
                    return false;
                }
                context.task->recipe_escrow.clear();
                context.task->recipe_commit_marker = 0;
                context.task->state = basecamp_platform_task_state::cancelled;
            }
            context.staged_assigned->erase( assigned );
            context.commit_worker_release = true;
            if( context.task->identity_generation ==
                std::numeric_limits<std::uint64_t>::max() ) {
                error = "recipe_work task generation cannot be retired";
                return false;
            }
            ++context.task->identity_generation;
            context.task->finished_at = context.now;
            context.task->awaiting_reconciliation = false;
            return true;
        }
    }
    error = "unknown recipe_work operation";
    return false;
}


} // namespace ccb::internal::camp_split
