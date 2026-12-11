#include "domains/camp/camp_internal.h"

#include <algorithm>
#include <atomic>
#include <exception>
#include <limits>
#include <string>
#include <string_view>
#include <vector>

#include "domains/npc/faction.h"
#include "domains/npc/npc.h"

namespace ccb::internal::camp_split
{

namespace
{
std::atomic<std::uint64_t> next_platform_task_id { 1 };
} // namespace

std::uint64_t allocate_platform_task_id()
{
    const std::uint64_t result = next_platform_task_id.fetch_add(
                                     1, std::memory_order_relaxed );
    if( result == 0 || result == std::numeric_limits<std::uint64_t>::max() ) {
        std::terminate();
    }
    return result;
}

void reserve_platform_task_id_impl( const std::uint64_t id )
{
    if( id == 0 ) {
        return;
    }
    if( id == std::numeric_limits<std::uint64_t>::max() ) {
        std::terminate();
    }
    std::uint64_t next = next_platform_task_id.load( std::memory_order_relaxed );
    while( next <= id && !next_platform_task_id.compare_exchange_weak(
               next, id + 1, std::memory_order_relaxed ) ) {
    }
}


bool validate_empty_platform_task_parameters( const std::string_view parameters,
        std::string &error )
{
    if( !parameters.empty() ) {
        error = "Platform camp task kind '" +
                std::string( basecamp_platform_worker_reservation_kind ) +
                "' requires an empty parameter string";
        return false;
    }
    return true;
}


bool dispatch_worker_reservation_task(
    const basecamp_platform_task_operation operation,
    basecamp_platform_task_execution_context &context, std::string &error )
{
    if( context.task == nullptr ) {
        error = "worker reservation executor requires a task context";
        return false;
    }
    if( !validate_empty_platform_task_parameters( context.task->parameters, error ) ) {
        return false;
    }

    switch( operation ) {
        case basecamp_platform_task_operation::preflight:
            if( context.task->state != basecamp_platform_task_state::pending ||
                context.task->started_at != calendar::before_time_starts ||
                context.task->due_at != calendar::before_time_starts ||
                context.task->finished_at ) {
                error = "worker reservation task has invalid initial state";
                return false;
            }
            return true;
        case basecamp_platform_task_operation::resolve:
            return true;
        case basecamp_platform_task_operation::start:
            if( context.camp == nullptr || !context.worker ||
                context.staged_assigned == nullptr || context.staged_tasks == nullptr ) {
                error = "worker reservation start requires camp, worker, and staging context";
                return false;
            }
            if( !context.worker->getID().is_valid() || context.worker->is_dead() ) {
                error = "worker is not live";
                return false;
            }
            if( context.duration < 0_turns ||
                context.duration > time_duration::from_turns( 1000000 ) ||
                context.now == calendar::before_time_starts ) {
                error = "task duration or start time is outside its bound";
                return false;
            }
            if( context.task->state != basecamp_platform_task_state::pending ) {
                error = "task is not pending";
                return false;
            }
            if( context.task->worker != context.worker->getID() ||
                context.task->worker_identity_generation !=
                context.worker->platform_identity_generation() ) {
                error = "worker identity does not match the task";
                return false;
            }
            if( context.worker->get_faction() == nullptr ||
                context.worker->get_faction()->id != context.camp->get_owner() ) {
                error = "worker does not belong to the camp owner";
                return false;
            }
            if( context.worker->assigned_camp ||
                context.camp->has_exact_worker( *context.worker ) ) {
                error = "worker is already assigned";
                return false;
            }
            if( std::any_of( context.staged_tasks->begin(), context.staged_tasks->end(),
            [&context]( const basecamp_platform_task & candidate ) {
            const bool active = candidate.task_id != context.task->task_id &&
                                ( candidate.state == basecamp_platform_task_state::pending ||
                                  candidate.state == basecamp_platform_task_state::running );
                return active && candidate.worker == context.worker->getID() &&
                       candidate.worker_identity_generation ==
                       context.worker->platform_identity_generation();
            } ) ) {
                error = "worker already has another active Platform camp task";
                return false;
            }
            context.staged_assigned->push_back( context.worker );
            context.task->state = basecamp_platform_task_state::running;
            context.task->started_at = context.now;
            context.task->due_at = context.now + context.duration;
            context.task->finished_at.reset();
            context.task->awaiting_reconciliation = false;
            context.worker->assigned_camp = context.camp->camp_omt_pos();
            return true;
        case basecamp_platform_task_operation::cancel:
        case basecamp_platform_task_operation::complete: {
            if( context.camp == nullptr || !context.worker ||
                context.staged_assigned == nullptr ) {
                error = "worker reservation finish requires camp, worker, and staging context";
                return false;
            }
            if( !context.worker->getID().is_valid() || context.worker->is_dead() ) {
                error = "worker is not live";
                return false;
            }
            if( context.task->worker != context.worker->getID() ||
                context.task->worker_identity_generation !=
                context.worker->platform_identity_generation() ) {
                error = "worker identity does not match the task";
                return false;
            }
            const bool task_active = context.task->state ==
                                     basecamp_platform_task_state::pending ||
                                     context.task->state ==
                                     basecamp_platform_task_state::running;
            if( context.complete ) {
                if( context.task->state != basecamp_platform_task_state::running ) {
                    error = "only a running task can complete";
                    return false;
                }
                if( context.now == calendar::before_time_starts ||
                    context.now < context.task->due_at ) {
                    error = "task is not due";
                    return false;
                }
            } else if( !task_active ) {
                error = "task is not active";
                return false;
            }

            if( context.task->state == basecamp_platform_task_state::running ) {
                if( !context.worker->assigned_camp ||
                    *context.worker->assigned_camp != context.camp->camp_omt_pos() ) {
                    error = "task reservation is missing";
                    return false;
                }
                const auto worker_it = std::find_if(
                                           context.staged_assigned->begin(), context.staged_assigned->end(),
                [&context]( const npc_ptr & candidate ) {
                    return candidate && candidate.get() == context.worker.get();
                } );
                if( worker_it == context.staged_assigned->end() ) {
                    error = "task worker reservation is not owned by this camp";
                    return false;
                }
                context.staged_assigned->erase( worker_it );
                context.worker->assigned_camp.reset();
            } else if( context.worker->assigned_camp ||
                       context.camp->has_exact_worker( *context.worker ) ) {
                error = "pending task worker reservation was changed externally";
                return false;
            }
            if( context.task->identity_generation ==
                std::numeric_limits<std::uint64_t>::max() ) {
                error = "task generation cannot be retired";
                return false;
            }
            ++context.task->identity_generation;
            context.task->state = context.complete ?
                                  basecamp_platform_task_state::completed :
                                  basecamp_platform_task_state::cancelled;
            context.task->finished_at = context.now;
            context.task->awaiting_reconciliation = false;
            return true;
        }
    }
    error = "unknown worker reservation operation";
    return false;
}


} // namespace ccb::internal::camp_split

using namespace ccb::internal::camp_split;

bool basecamp::platform_create_task( basecamp_platform_task &task, std::string &error )
{
    constexpr std::size_t maximum_platform_tasks = 256;
    if( !is_valid() ) {
        error = "camp is not live";
        return false;
    }
    if( task.camp_id == 0 ) {
        task.camp_id = platform_id_;
    }
    if( task.camp_id != platform_id_ ) {
        error = "task belongs to a different camp";
        return false;
    }
    if( task.task_id == 0 ) {
        task.task_id = allocate_platform_task_id();
    }
    if( task.identity_generation != 1 ) {
        error = "new task must start at identity generation 1";
        return false;
    }
    if( task.owner_faction.is_null() || !task.manager.is_valid() ||
        !task.worker.is_valid() || task.worker_identity_generation == 0 ) {
        error = "task requires valid owner, manager, and worker identities";
        return false;
    }
    if( task.owner_faction != owner ) {
        error = "task owner does not match the camp owner";
        return false;
    }
    if( task.kind == basecamp_platform_resource_work_kind ) {
        if( !task.resource_work ) {
            error = "resource_work task requires a typed descriptor";
            return false;
        }
        if( task.parameters.empty() ) {
            task.parameters = std::string( basecamp_platform_resource_work_parameter_schema );
        }
        if( !task.reserved_resources.empty() || task.reserved_food_kcal != 0 ) {
            error = "new resource_work task cannot retain a reservation";
            return false;
        }
    } else if( task.kind == basecamp_platform_recipe_work_kind ) {
        if( !task.recipe_work ) {
            error = "recipe_work task requires a typed descriptor";
            return false;
        }
        if( task.parameters.empty() ) {
            task.parameters = std::string( basecamp_platform_recipe_work_parameter_schema );
        }
        if( !task.recipe_escrow.empty() ) {
            error = "new recipe_work task cannot retain an escrow or refund state";
            return false;
        }
    } else if( task.kind == basecamp_platform_upgrade_work_kind ) {
        if( !task.upgrade_work ) {
            error = "upgrade_work task requires a typed descriptor";
            return false;
        }
        if( task.parameters.empty() ) {
            task.parameters = std::string( basecamp_platform_upgrade_work_parameter_schema );
        }
        if( !task.recipe_escrow.empty() ) {
            error = "new upgrade_work task cannot retain an escrow or refund state";
            return false;
        }
    } else if( task.resource_work || task.recipe_work ||
               task.upgrade_work ||
               !task.reserved_resources.empty() || task.reserved_food_kcal != 0 ||
               !task.recipe_escrow.empty() ) {
        error = "the task kind does not permit a resource or recipe descriptor";
        return false;
    }
    if( platform_tasks.size() >= maximum_platform_tasks ) {
        error = "camp task capacity is exhausted";
        return false;
    }
    if( std::any_of( platform_tasks.begin(), platform_tasks.end(),
    [&task]( const basecamp_platform_task & existing ) {
    return existing.task_id == task.task_id;
} ) ) {
        error = "task id is already in use";
        return false;
    }
    if( std::any_of( platform_tasks.begin(), platform_tasks.end(),
    [&task]( const basecamp_platform_task & existing ) {
    const bool active = existing.state == basecamp_platform_task_state::pending ||
                        existing.state == basecamp_platform_task_state::running;
    return active && existing.worker == task.worker &&
           existing.worker_identity_generation == task.worker_identity_generation;
} ) ) {
        error = "worker already has an active Platform camp task";
        return false;
    }
    if( task.kind == basecamp_platform_upgrade_work_kind ) {
        if( !task.upgrade_work ||
            !platform_validate_upgrade_target( *task.upgrade_work, error ) ) {
            return false;
        }
        if( std::any_of( platform_tasks.begin(), platform_tasks.end(),
        [&task]( const basecamp_platform_task & existing ) {
        if( existing.kind != basecamp_platform_upgrade_work_kind ||
                !existing.upgrade_work || !task.upgrade_work ||
                !platform_task_is_active( existing ) ) {
                return false;
            }
            return existing.upgrade_work->upgrade_id == task.upgrade_work->upgrade_id &&
                   existing.upgrade_work->target_kind == task.upgrade_work->target_kind &&
                   existing.upgrade_work->target_position == task.upgrade_work->target_position;
        } ) ) {
            error = "the exact upgrade target already has an active upgrade_work task";
            return false;
        }
    }

    basecamp_platform_task_execution_context context;
    context.camp = this;
    context.task = &task;
    if( !dispatch_basecamp_platform_task(
            task.kind, basecamp_platform_task_operation::preflight, context, error ) ) {
        return false;
    }

    task.awaiting_reconciliation = false;
    reserve_platform_task_id( task.task_id );
    std::vector<basecamp_platform_task> staged = platform_tasks;
    staged.push_back( task );
    std::sort( staged.begin(), staged.end(), []( const basecamp_platform_task & lhs,
    const basecamp_platform_task & rhs ) {
        return lhs.task_id < rhs.task_id;
    } );
    platform_tasks.swap( staged );
    error.clear();
    return true;
}

bool basecamp::platform_start_task( const std::uint64_t task_id,
                                    const std::uint64_t task_generation,
                                    const npc_ptr &worker, const time_point now,
                                    const time_duration duration, std::string &error )
{
    auto task_it = std::find_if( platform_tasks.begin(), platform_tasks.end(),
    [task_id]( const basecamp_platform_task & candidate ) {
        return candidate.task_id == task_id;
    } );
    if( task_it == platform_tasks.end() ) {
        error = "task was not found";
        return false;
    }
    if( task_it->identity_generation != task_generation ) {
        error = "task token refers to a retired generation";
        return false;
    }
    std::vector<npc_ptr> staged_assigned = assigned_npcs;
    std::vector<basecamp_platform_task> staged_tasks = platform_tasks;
    std::vector<basecamp_resource> staged_resources = resources;
    auto staged_it = std::find_if( staged_tasks.begin(), staged_tasks.end(),
    [task_id]( const basecamp_platform_task & candidate ) {
        return candidate.task_id == task_id;
    } );
    if( staged_it == staged_tasks.end() ) {
        error = "task disappeared during preflight";
        return false;
    }
    basecamp_platform_task_execution_context context;
    context.camp = this;
    context.task = &*staged_it;
    context.worker = worker;
    context.staged_tasks = &staged_tasks;
    context.staged_assigned = &staged_assigned;
    context.staged_resources = &staged_resources;
    context.now = now;
    context.duration = duration;
    if( !dispatch_basecamp_platform_task(
            staged_it->kind, basecamp_platform_task_operation::start, context, error ) ) {
        return false;
    }
    if( context.staged_food_delta_kcal != 0 ) {
        faction *owner_faction = platform_task_owner( *this, error );
        if( owner_faction == nullptr ||
            !apply_platform_food_delta( *owner_faction,
                                        context.staged_food_delta_kcal, error ) ) {
            return false;
        }
    }
    if( context.commit_worker_assignment && context.worker ) {
        context.worker->assigned_camp = omt_pos;
    }
    resources.swap( staged_resources );
    assigned_npcs.swap( staged_assigned );
    platform_tasks.swap( staged_tasks );
    error.clear();
    return true;
}

bool basecamp::platform_start_task(
    const std::uint64_t task_id, const std::uint64_t task_generation,
    const npc_ptr &worker, const time_point now, const time_duration duration,
    const std::vector<basecamp_platform_recipe_escrow_item> &escrow,
    std::string &error )
{
    auto task_it = std::find_if( platform_tasks.begin(), platform_tasks.end(),
    [task_id]( const basecamp_platform_task & candidate ) {
        return candidate.task_id == task_id;
    } );
    if( task_it == platform_tasks.end() ) {
        error = "task was not found";
        return false;
    }
    if( task_it->identity_generation != task_generation ) {
        error = "task token refers to a retired generation";
        return false;
    }
    if( task_it->kind != basecamp_platform_recipe_work_kind &&
        task_it->kind != basecamp_platform_upgrade_work_kind ) {
        error = "Item escrow start requires a recipe_work or upgrade_work task";
        return false;
    }
    std::vector<npc_ptr> staged_assigned = assigned_npcs;
    std::vector<basecamp_platform_task> staged_tasks = platform_tasks;
    std::vector<basecamp_resource> staged_resources = resources;
    auto staged_it = std::find_if( staged_tasks.begin(), staged_tasks.end(),
    [task_id]( const basecamp_platform_task & candidate ) {
        return candidate.task_id == task_id;
    } );
    if( staged_it == staged_tasks.end() ) {
        error = "task disappeared during recipe start preflight";
        return false;
    }
    basecamp_platform_task_execution_context context;
    context.camp = this;
    context.task = &*staged_it;
    context.worker = worker;
    context.staged_tasks = &staged_tasks;
    context.staged_assigned = &staged_assigned;
    context.staged_resources = &staged_resources;
    context.recipe_escrow = &escrow;
    context.now = now;
    context.duration = duration;
    if( !dispatch_basecamp_platform_task(
            staged_it->kind, basecamp_platform_task_operation::start,
            context, error ) ) {
        return false;
    }
    if( context.commit_worker_assignment && context.worker ) {
        context.worker->assigned_camp = omt_pos;
    }
    assigned_npcs.swap( staged_assigned );
    platform_tasks.swap( staged_tasks );
    error.clear();
    return true;
}

bool basecamp::platform_finish_task( const std::uint64_t task_id,
                                     const std::uint64_t task_generation,
                                     const npc_ptr &worker, const time_point now,
                                     const bool complete, std::string &error )
{
    auto task_it = std::find_if( platform_tasks.begin(), platform_tasks.end(),
    [task_id]( const basecamp_platform_task & candidate ) {
        return candidate.task_id == task_id;
    } );
    if( task_it == platform_tasks.end() ) {
        error = "task was not found";
        return false;
    }
    if( task_it->identity_generation != task_generation ) {
        error = "task token refers to a retired generation";
        return false;
    }
    std::vector<npc_ptr> staged_assigned = assigned_npcs;
    std::vector<basecamp_platform_task> staged_tasks = platform_tasks;
    std::vector<basecamp_resource> staged_resources = resources;
    auto staged_it = std::find_if( staged_tasks.begin(), staged_tasks.end(),
    [task_id]( const basecamp_platform_task & candidate ) {
        return candidate.task_id == task_id;
    } );
    if( staged_it == staged_tasks.end() ) {
        error = "task disappeared during preflight";
        return false;
    }
    basecamp_platform_task_execution_context context;
    context.camp = this;
    context.task = &*staged_it;
    context.worker = worker;
    context.staged_tasks = &staged_tasks;
    context.staged_assigned = &staged_assigned;
    context.staged_resources = &staged_resources;
    context.now = now;
    context.complete = complete;
    const basecamp_platform_task_operation operation = complete ?
        basecamp_platform_task_operation::complete :
        basecamp_platform_task_operation::cancel;
    if( !dispatch_basecamp_platform_task( staged_it->kind, operation, context, error ) ) {
        return false;
    }
    if( context.staged_food_delta_kcal != 0 ) {
        faction *owner_faction = platform_task_owner( *this, error );
        if( owner_faction == nullptr ||
            !apply_platform_food_delta( *owner_faction,
                                        context.staged_food_delta_kcal, error ) ) {
            return false;
        }
    }
    if( context.commit_worker_release && context.worker ) {
        context.worker->assigned_camp.reset();
    }
    resources.swap( staged_resources );
    assigned_npcs.swap( staged_assigned );
    platform_tasks.swap( staged_tasks );
    error.clear();
    return true;
}

bool basecamp::platform_finish_task(
    const std::uint64_t task_id, const std::uint64_t task_generation,
    const npc_ptr &worker, const time_point now, const bool complete,
    const std::vector<basecamp_platform_recipe_escrow_item> &escrow,
    std::string &error )
{
    auto task_it = std::find_if( platform_tasks.begin(), platform_tasks.end(),
    [task_id]( const basecamp_platform_task & candidate ) {
        return candidate.task_id == task_id;
    } );
    if( task_it == platform_tasks.end() ) {
        error = "task was not found";
        return false;
    }
    if( task_it->identity_generation != task_generation ) {
        error = "task token refers to a retired generation";
        return false;
    }
    if( task_it->kind != basecamp_platform_recipe_work_kind &&
        task_it->kind != basecamp_platform_upgrade_work_kind ) {
        error = "Item escrow finish requires a recipe_work or upgrade_work task";
        return false;
    }
    if( complete ) {
        const std::vector<basecamp_platform_recipe_escrow_item> original_escrow =
            task_it->recipe_escrow;
        if( task_it->kind == basecamp_platform_upgrade_work_kind ) {
            return platform_complete_upgrade_task(
                       task_id, task_generation, worker, now, original_escrow, escrow,
                       error );
        }
        return platform_complete_recipe_task(
                   task_id, task_generation, worker, now, original_escrow, escrow,
                   error );
    }
    if( task_it->state != basecamp_platform_task_state::running ||
        task_it->recipe_escrow.empty() || !worker || worker->is_dead() ||
        worker->getID() != task_it->worker ||
        worker->platform_identity_generation() != task_it->worker_identity_generation ) {
        error = "Item escrow refund requires the exact live worker and running escrow";
        return false;
    }
    if( !recipe_escrow_equal( task_it->recipe_escrow, escrow ) ) {
        error = "Item escrow refund changed before cancellation";
        return false;
    }
    return platform_mark_recipe_refund_pending( task_id, task_generation, error );
}

