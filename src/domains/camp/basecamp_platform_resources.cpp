#include "domains/camp/camp_internal.h"

#include <algorithm>
#include <cstdint>
#include <limits>
#include <string>
#include <string_view>
#include <vector>

#include "faction.h"
#include "npc.h"

namespace ccb::internal::camp_split
{

namespace
{

bool validate_resource_work_against_resources(
    const std::vector<basecamp_resource> &resources,
    const basecamp_platform_resource_work &work, std::string &error )
{
    for( const basecamp_platform_resource_change &change : work.resource_inputs ) {
        const auto found = std::find_if( resources.begin(), resources.end(),
        [&change]( const basecamp_resource & resource ) {
            return resource.fake_id == change.resource_id;
        } );
        if( found == resources.end() ) {
            error = "resource_work refers to an unknown camp resource";
            return false;
        }
    }
    for( const basecamp_platform_resource_change &change : work.resource_outputs ) {
        const auto found = std::find_if( resources.begin(), resources.end(),
        [&change]( const basecamp_resource & resource ) {
            return resource.fake_id == change.resource_id;
        } );
        if( found == resources.end() ) {
            error = "resource_work output refers to an unknown camp resource";
            return false;
        }
    }
    return true;
}

bool validate_resource_work_against_camp(
    const basecamp &camp, const basecamp_platform_resource_work &work,
    std::string &error )
{
    std::vector<basecamp_resource> resources;
    if( !camp.platform_resource_snapshot( resources, error ) ) {
        return false;
    }
    return validate_resource_work_against_resources( resources, work, error );
}


bool apply_platform_resource_consumption(
    std::vector<basecamp_resource> &resources,
    const std::vector<basecamp_platform_resource_change> &changes,
    std::string &error )
{
    std::vector<basecamp_resource> normalized;
    if( !basecamp::platform_normalize_resources( resources, normalized, error ) ) {
        return false;
    }
    for( const basecamp_platform_resource_change &change : changes ) {
        const auto found = std::find_if( normalized.begin(), normalized.end(),
        [&change]( const basecamp_resource & resource ) {
            return resource.fake_id == change.resource_id;
        } );
        if( found == normalized.end() ) {
            error = "resource_work reservation refers to an unknown resource";
            return false;
        }
        if( static_cast<std::uint64_t>( change.delta ) >
            static_cast<std::uint64_t>( std::numeric_limits<int>::max() ) -
            static_cast<std::uint64_t>( found->consumed ) ) {
            error = "resource_work consumption bookkeeping would overflow";
            return false;
        }
    }
    for( const basecamp_platform_resource_change &change : changes ) {
        std::uint64_t remaining = static_cast<std::uint64_t>( change.delta );
        for( basecamp_resource &resource : resources ) {
            if( resource.fake_id != change.resource_id || remaining == 0 ) {
                continue;
            }
            const std::uint64_t room = static_cast<std::uint64_t>(
                                           std::numeric_limits<int>::max() - resource.consumed );
            const std::uint64_t applied = std::min( remaining, room );
            resource.consumed += static_cast<int>( applied );
            remaining -= applied;
        }
        if( remaining != 0 ) {
            error = "resource_work consumption bookkeeping would overflow";
            return false;
        }
    }
    return true;
}


} // namespace

bool validate_resource_work_parameters( const std::string_view parameters,
                                        std::string &error )
{
    if( parameters != basecamp_platform_resource_work_parameter_schema ) {
        error = "resource_work requires parameter schema '" +
                std::string( basecamp_platform_resource_work_parameter_schema ) + "'";
        return false;
    }
    return true;
}


bool dispatch_resource_work_task(
    const basecamp_platform_task_operation operation,
    basecamp_platform_task_execution_context &context, std::string &error )
{
    if( context.task == nullptr ) {
        error = "resource_work executor requires a task context";
        return false;
    }
    if( !validate_resource_work_parameters(
            context.task->parameters, error ) ) {
        return false;
    }
    if( !context.task->resource_work ) {
        error = "resource_work task is missing its typed descriptor";
        return false;
    }
    const basecamp_platform_resource_work &work = *context.task->resource_work;
    if( !validate_basecamp_platform_resource_work( work, error ) ) {
        return false;
    }
    if( context.camp == nullptr ||
        ( context.staged_resources != nullptr &&
          !validate_resource_work_against_resources(
              *context.staged_resources, work, error ) ) ||
        ( context.staged_resources == nullptr &&
          !validate_resource_work_against_camp( *context.camp, work, error ) ) ) {
        return false;
    }

    const std::int64_t food_input = work.food_input_kcal.value_or( 0 );
    const std::int64_t food_output = work.food_output_kcal.value_or( 0 );
    const auto ledger_matches_work = [&]() {
        return resource_change_sets_equal( context.task->reserved_resources,
                                           work.resource_inputs ) &&
               context.task->reserved_food_kcal == food_input;
    };

    switch( operation ) {
        case basecamp_platform_task_operation::preflight:
            if( context.task->state != basecamp_platform_task_state::pending ||
                context.task->started_at != calendar::before_time_starts ||
                context.task->due_at != calendar::before_time_starts ||
                context.task->finished_at ||
                !context.task->reserved_resources.empty() ||
                context.task->reserved_food_kcal != 0 ) {
                error = "resource_work task has invalid initial state";
                return false;
            }
            return true;
        case basecamp_platform_task_operation::resolve:
            if( context.task->state == basecamp_platform_task_state::running &&
                !ledger_matches_work() ) {
                error = "resource_work reservation ledger does not match its descriptor";
                return false;
            }
            if( context.task->state != basecamp_platform_task_state::running &&
                ( !context.task->reserved_resources.empty() ||
                  context.task->reserved_food_kcal != 0 ) ) {
                error = "terminal or pending resource_work task retains a reservation";
                return false;
            }
            return true;
        case basecamp_platform_task_operation::start: {
            if( !context.worker || context.staged_assigned == nullptr ||
                context.staged_tasks == nullptr || context.staged_resources == nullptr ) {
                error = "resource_work start requires camp, worker, and staging context";
                return false;
            }
            if( context.task->state != basecamp_platform_task_state::pending ||
                context.now == calendar::before_time_starts ||
                context.duration != time_duration::from_turns( work.duration_turns ) ) {
                error = "resource_work start time or duration does not match its descriptor";
                return false;
            }
            if( !context.worker->getID().is_valid() || context.worker->is_dead() ||
                context.worker->get_faction() == nullptr ||
                context.worker->get_faction()->id != context.camp->get_owner() ) {
                error = "resource_work worker is not a live member of the camp owner";
                return false;
            }
            if( context.task->worker != context.worker->getID() ||
                context.task->worker_identity_generation !=
                context.worker->platform_identity_generation() ) {
                error = "resource_work worker identity does not match the task";
                return false;
            }
            if( context.worker->assigned_camp ||
                context.camp->has_exact_worker( *context.worker ) ) {
                error = "resource_work worker is already assigned";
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
                error = "resource_work worker already has another active task";
                return false;
            }
            if( !apply_platform_resource_availability(
                    *context.staged_resources, work.resource_inputs, false, error ) ) {
                return false;
            }
            if( food_input != 0 ) {
                faction *owner = platform_task_owner( *context.camp, error );
                if( owner == nullptr ||
                    !validate_platform_food_delta( *owner, -food_input, error ) ) {
                    return false;
                }
            }
            context.task->reserved_resources = work.resource_inputs;
            context.task->reserved_food_kcal = food_input;
            context.task->state = basecamp_platform_task_state::running;
            context.task->started_at = context.now;
            context.task->due_at = context.now + context.duration;
            context.task->finished_at.reset();
            context.task->reservation_discarded = false;
            context.task->awaiting_reconciliation = false;
            context.staged_assigned->push_back( context.worker );
            context.staged_food_delta_kcal = -food_input;
            context.commit_worker_assignment = true;
            return true;
        }
        case basecamp_platform_task_operation::cancel:
        case basecamp_platform_task_operation::complete: {
            if( !context.worker || context.staged_assigned == nullptr ||
                context.staged_resources == nullptr ) {
                error = "resource_work finish requires camp, worker, and staging context";
                return false;
            }
            if( !context.worker->getID().is_valid() || context.worker->is_dead() ||
                context.worker->get_faction() == nullptr ||
                context.worker->get_faction()->id != context.camp->get_owner() ) {
                error = "resource_work worker is not live for this operation";
                return false;
            }
            const bool running = context.task->state == basecamp_platform_task_state::running;
            if( context.complete ) {
                if( !running || context.now == calendar::before_time_starts ||
                    context.now < context.task->due_at ) {
                    error = "resource_work task is not due for completion";
                    return false;
                }
                if( !ledger_matches_work() ) {
                    error = "resource_work reservation ledger is inconsistent";
                    return false;
                }
            } else if( !platform_task_is_active( *context.task ) ) {
                error = "resource_work task is not active";
                return false;
            }

            if( running ) {
                if( !context.worker->assigned_camp ||
                    *context.worker->assigned_camp != context.camp->camp_omt_pos() ) {
                    error = "resource_work worker reservation is missing";
                    return false;
                }
                const auto assigned = std::find_if(
                                          context.staged_assigned->begin(),
                context.staged_assigned->end(), [&context]( const npc_ptr & candidate ) {
                    return candidate && candidate.get() == context.worker.get();
                } );
                if( assigned == context.staged_assigned->end() ) {
                    error = "resource_work reservation is not owned by this camp";
                    return false;
                }
            } else if( context.complete ) {
                error = "resource_work completion requires a running task";
                return false;
            }
            if( running && !ledger_matches_work() ) {
                error = "resource_work reservation ledger is inconsistent";
                return false;
            }

            std::vector<basecamp_platform_resource_change> outstanding_resources;
            std::int64_t outstanding_food_kcal = 0;
            if( !context.camp->platform_reservation_liability(
                    outstanding_resources, outstanding_food_kcal,
                    error, context.task->task_id ) ) {
                return false;
            }
            context.staged_food_liability_kcal = outstanding_food_kcal;

            if( context.complete ) {
                if( !apply_platform_resource_consumption(
                        *context.staged_resources, context.task->reserved_resources, error ) ||
                    !apply_platform_resource_availability(
                        *context.staged_resources, work.resource_outputs, true, error,
                        &outstanding_resources ) ) {
                    return false;
                }
                if( food_output != 0 ) {
                    faction *owner = platform_task_owner( *context.camp, error );
                    if( owner == nullptr ||
                        !validate_platform_food_delta( *owner, food_output, error,
                                                       outstanding_food_kcal ) ) {
                        return false;
                    }
                }
                context.staged_food_delta_kcal = food_output;
            } else if( running ) {
                if( !apply_platform_resource_availability(
                        *context.staged_resources, context.task->reserved_resources,
                        true, error, &outstanding_resources ) ) {
                    return false;
                }
                if( context.task->reserved_food_kcal != 0 ) {
                    faction *owner = platform_task_owner( *context.camp, error );
                    if( owner == nullptr ||
                        !validate_platform_food_delta(
                            *owner, context.task->reserved_food_kcal, error,
                            outstanding_food_kcal ) ) {
                        return false;
                    }
                }
                context.staged_food_delta_kcal = context.task->reserved_food_kcal;
            }

            if( running ) {
                const auto assigned = std::find_if(
                                          context.staged_assigned->begin(),
                context.staged_assigned->end(), [&context]( const npc_ptr & candidate ) {
                    return candidate && candidate.get() == context.worker.get();
                } );
                if( assigned != context.staged_assigned->end() ) {
                    context.staged_assigned->erase( assigned );
                }
                context.commit_worker_release = true;
            }
            context.task->reserved_resources.clear();
            context.task->reserved_food_kcal = 0;
            if( context.task->identity_generation ==
                std::numeric_limits<std::uint64_t>::max() ) {
                error = "resource_work task generation cannot be retired";
                return false;
            }
            ++context.task->identity_generation;
            context.task->state = context.complete ?
                                  basecamp_platform_task_state::completed :
                                  basecamp_platform_task_state::cancelled;
            context.task->finished_at = context.now;
            context.task->reservation_discarded = false;
            context.task->awaiting_reconciliation = false;
            return true;
        }
    }
    error = "unknown resource_work operation";
    return false;
}


} // namespace ccb::internal::camp_split

using namespace ccb::internal::camp_split;

bool basecamp::platform_resource_snapshot(
    std::vector<basecamp_resource> &result, std::string &error ) const
{
    return platform_normalize_resources( resources, result, error );
}

bool basecamp::platform_normalize_resources(
    const std::vector<basecamp_resource> &input,
    std::vector<basecamp_resource> &result, std::string &error )
{
    result.clear();
    for( const basecamp_resource &resource : input ) {
        if( resource.fake_id.is_null() || !resource.fake_id.is_valid() ) {
            error = "resource has an invalid fake id";
            result.clear();
            return false;
        }
        if( resource.available < 0 || resource.consumed < 0 ) {
            error = "resource has a negative native quantity";
            result.clear();
            return false;
        }
        const auto existing = std::find_if( result.begin(), result.end(),
        [&resource]( const basecamp_resource & candidate ) {
            return candidate.fake_id == resource.fake_id;
        } );
        if( existing == result.end() ) {
            result.push_back( resource );
            continue;
        }
        // A fake id is a safe public key only when all static resource
        // semantics agree.  Native use_charges() consumes equal fake ids as
        // one additive pool, so equal ammo semantics may be aggregated.
        if( existing->ammo_id != resource.ammo_id ) {
            error = "duplicate fake id has conflicting ammo semantics";
            result.clear();
            return false;
        }
        if( existing->available > std::numeric_limits<int>::max() - resource.available ||
            existing->consumed > std::numeric_limits<int>::max() - resource.consumed ) {
            error = "equivalent duplicate resource quantities overflow the public value";
            result.clear();
            return false;
        }
        existing->available += resource.available;
        existing->consumed += resource.consumed;
    }
    error.clear();
    return true;
}

bool basecamp::platform_adjust_resources(
    const std::vector<basecamp_platform_resource_change> &changes,
    std::string &error )
{
    if( changes.empty() ) {
        error = "at least one resource change is required";
        return false;
    }

    std::vector<basecamp_resource> normalized;
    if( !platform_resource_snapshot( normalized, error ) ) {
        return false;
    }
    std::vector<basecamp_platform_resource_change> outstanding_resources;
    std::int64_t outstanding_food_kcal = 0;
    if( !platform_reservation_liability(
            outstanding_resources, outstanding_food_kcal, error ) ) {
        return false;
    }
    static_cast<void>( outstanding_food_kcal );

    for( std::size_t index = 0; index < changes.size(); ++index ) {
        const basecamp_platform_resource_change &change = changes[index];
        if( change.delta == 0 ) {
            error = "resource delta must not be zero";
            return false;
        }
        for( std::size_t prior = 0; prior < index; ++prior ) {
            if( changes[prior].resource_id == change.resource_id ) {
                error = "resource ids must be unique within one adjustment";
                return false;
            }
        }

        const auto resource = std::find_if( normalized.begin(), normalized.end(),
        [&change]( const basecamp_resource & candidate ) {
            return candidate.fake_id == change.resource_id;
        } );
        if( resource == normalized.end() ) {
            error = "resource id is not provided by this camp";
            return false;
        }

        const std::uint64_t amount = change.delta < 0 ?
                                     static_cast<std::uint64_t>( -( change.delta + 1 ) ) + 1U :
                                     static_cast<std::uint64_t>( change.delta );
        const std::uint64_t available = static_cast<std::uint64_t>( resource->available );
        // The normalized public value remains an int even when equivalent
        // native entries are aggregated.  Do not create a state that the
        // next snapshot could no longer represent.
        if( change.delta < 0 && amount > available ) {
            error = "resource quantity is insufficient";
            return false;
        }
        const auto liability = std::find_if( outstanding_resources.begin(),
                                             outstanding_resources.end(), [&change](
        const basecamp_platform_resource_change & candidate ) {
            return candidate.resource_id == change.resource_id;
        } );
        const std::uint64_t reserved = liability == outstanding_resources.end() ? 0 :
                                       static_cast<std::uint64_t>( liability->delta );
        if( reserved > static_cast<std::uint64_t>( std::numeric_limits<int>::max() ) -
            available ||
            ( change.delta > 0 && amount > static_cast<std::uint64_t>(
                  std::numeric_limits<int>::max() ) - available - reserved ) ) {
            error = "resource quantity exceeds the native capacity";
            return false;
        }
        if( change.delta < 0 && amount > static_cast<std::uint64_t>(
                std::numeric_limits<int>::max() - resource->consumed ) ) {
            error = "resource consumption bookkeeping would overflow";
            return false;
        }
        if( change.delta < 0 ) {
            std::uint64_t remaining = amount;
            for( const basecamp_resource &candidate : resources ) {
                if( candidate.fake_id != change.resource_id ) {
                    continue;
                }
                const std::uint64_t applied = std::min( remaining,
                                                        static_cast<std::uint64_t>( candidate.available ) );
                if( applied > static_cast<std::uint64_t>(
                        std::numeric_limits<int>::max() - candidate.consumed ) ) {
                    error = "resource consumption bookkeeping would overflow";
                    return false;
                }
                remaining -= applied;
            }
        }
    }

    // Every change has passed the complete preflight above.  Only now mutate
    // the native entries, so a rejected batch cannot partially consume stock.
    for( const basecamp_platform_resource_change &change : changes ) {
        std::uint64_t remaining = change.delta < 0 ?
                                  static_cast<std::uint64_t>( -( change.delta + 1 ) ) + 1U :
                                  static_cast<std::uint64_t>( change.delta );
        for( basecamp_resource &resource : resources ) {
            if( resource.fake_id != change.resource_id || remaining == 0 ) {
                continue;
            }
            if( change.delta > 0 ) {
                const std::uint64_t room = static_cast<std::uint64_t>(
                                               std::numeric_limits<int>::max() - resource.available );
                const std::uint64_t applied = std::min( remaining, room );
                resource.available += static_cast<int>( applied );
                remaining -= applied;
            } else {
                const std::uint64_t applied = std::min( remaining,
                                                        static_cast<std::uint64_t>( resource.available ) );
                resource.available -= static_cast<int>( applied );
                resource.consumed += static_cast<int>( applied );
                remaining -= applied;
            }
        }
    }
    return true;
}

bool basecamp::platform_reservation_liability(
    std::vector<basecamp_platform_resource_change> &resources,
    std::int64_t &food_kcal, std::string &error,
    const std::uint64_t excluded_task_id ) const
{
    resources.clear();
    food_kcal = 0;
    std::vector<basecamp_resource> normalized;
    if( !platform_resource_snapshot( normalized, error ) ) {
        return false;
    }

    for( const basecamp_platform_task &task : platform_tasks ) {
        if( task.task_id == excluded_task_id || !platform_task_is_active( task ) ) {
            continue;
        }
        if( task.kind != basecamp_platform_resource_work_kind ) {
            if( !task.reserved_resources.empty() || task.reserved_food_kcal != 0 ) {
                error = "non-resource Platform task retains a reservation";
                return false;
            }
            continue;
        }
        if( task.parameters != basecamp_platform_resource_work_parameter_schema ) {
            error = "resource_work task has an invalid parameter schema";
            return false;
        }
        if( !task.resource_work ) {
            error = "resource_work task is missing its descriptor";
            return false;
        }
        if( !validate_basecamp_platform_resource_work( *task.resource_work, error ) ) {
            return false;
        }
        if( task.state == basecamp_platform_task_state::pending ) {
            if( !task.reserved_resources.empty() || task.reserved_food_kcal != 0 ) {
                error = "pending resource_work task retains a reservation";
                return false;
            }
            continue;
        }
        if( task.reservation_discarded ||
            !resource_change_sets_equal( task.reserved_resources,
                                         task.resource_work->resource_inputs ) ||
            task.reserved_food_kcal != task.resource_work->food_input_kcal.value_or( 0 ) ) {
            error = "resource_work reservation ledger is inconsistent";
            return false;
        }
        for( const basecamp_platform_resource_change &change : task.reserved_resources ) {
            const auto native = std::find_if( normalized.begin(), normalized.end(),
            [&change]( const basecamp_resource & resource ) {
                return resource.fake_id == change.resource_id;
            } );
            if( native == normalized.end() ) {
                error = "resource_work reservation refers to an unknown camp resource";
                return false;
            }
            const auto existing = std::find_if( resources.begin(), resources.end(),
            [&change]( const basecamp_platform_resource_change & candidate ) {
                return candidate.resource_id == change.resource_id;
            } );
            if( existing == resources.end() ) {
                resources.push_back( change );
            } else if( existing->delta > std::numeric_limits<std::int64_t>::max() -
                       change.delta ) {
                error = "resource_work reservation liability overflows";
                resources.clear();
                return false;
            } else {
                existing->delta += change.delta;
            }
        }
        if( task.reserved_food_kcal >
            maximum_platform_resource_work_amount - food_kcal ) {
            error = "resource_work food reservation liability exceeds capacity";
            resources.clear();
            return false;
        }
        food_kcal += task.reserved_food_kcal;
    }

    for( const basecamp_platform_resource_change &change : resources ) {
        if( change.delta > std::numeric_limits<int>::max() ) {
            error = "resource_work reservation liability exceeds resource capacity";
            resources.clear();
            return false;
        }
    }
    error.clear();
    return true;
}

