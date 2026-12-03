#include "domains/camp/camp_internal.h"

#include <algorithm>
#include <string>
#include <unordered_set>
#include <utility>
#include <vector>

#include "avatar.h"
#include "character.h"
#include "faction.h"
#include "game.h"
#include "domains/game/sim_world.h"
#include "npc.h"
#include "sim/world/world_runtime.h"

using namespace ccb::internal::camp_split;

namespace
{

struct reconcile_state {
    bool all_valid = true;
    time_point now = calendar::turn_zero;
    std::vector<character_id> active_worker_ids;
    std::vector<std::pair<character_id, std::uint64_t>> released_workers;
    std::vector<npc_ptr> workers_to_bind;
    std::vector<basecamp_platform_task> staged_tasks;
    std::vector<npc_ptr> staged_assigned;
    std::vector<basecamp_resource> staged_resources;
    std::int64_t food_refund_kcal = 0;
    bool can_refund_invalid = true;
    std::unordered_set<std::uint64_t> retired_resource_tasks;
};

basecamp_platform_actor_lookup_result lookup_reconcile_actor(
    const basecamp_platform_actor_lookup &lookup, const character_id id )
{
    if( lookup ) {
        return lookup( id );
    }
    return basecamp_platform_actor_lookup_result{};
}

void retire_invalid_reconcile_task(
    basecamp &camp, reconcile_state &st, basecamp_platform_task &task,
    const std::string &reason, std::string &error )
{
    st.all_valid = false;
    error = "CampTask " + std::to_string( task.task_id ) + " archived: " + reason;
    if( task.state == basecamp_platform_task_state::running ) {
        st.released_workers.emplace_back( task.worker, task.worker_identity_generation );
    }
    if( task.kind == basecamp_platform_resource_work_kind &&
        ( task.state == basecamp_platform_task_state::running ||
          !task.reserved_resources.empty() || task.reserved_food_kcal != 0 ) ) {
        st.retired_resource_tasks.insert( task.task_id );
        if( task.state == basecamp_platform_task_state::running ) {
            if( st.can_refund_invalid && !stage_platform_task_refund(
                    camp, task, st.staged_resources, st.food_refund_kcal, error ) ) {
                st.can_refund_invalid = false;
            }
        }
    }
    retire_platform_task_record( task, st.now );
    task.awaiting_reconciliation = false;
}

bool reconcile_task_manager(
    basecamp &camp, const faction_id &owner, const basecamp_platform_actor_lookup &lookup,
    reconcile_state &st, basecamp_platform_task &task, bool rebind_actor_generations,
    std::string &error )
{
    Character *manager = nullptr;
    npc_ptr manager_npc;
    avatar *pc = camp.world() != nullptr ? &camp.world()->u() :
                 ( g != nullptr ? &g->runtime().u() : nullptr );
    if( pc != nullptr && pc->getID() == task.manager ) {
        manager = pc;
    } else {
        const basecamp_platform_actor_lookup_result manager_lookup =
            lookup_reconcile_actor( lookup, task.manager );
        if( manager_lookup.status == basecamp_platform_actor_lookup_status::ambiguous ) {
            retire_invalid_reconcile_task( camp, st, task,
                                           "manager stable id has conflicting live instances", error );
            return false;
        }
        if( manager_lookup.status ==
            basecamp_platform_actor_lookup_status::authoritative_not_found ) {
            retire_invalid_reconcile_task( camp, st, task,
                                           "manager stable id is absent after authoritative world load",
                                           error );
            return false;
        }
        if( manager_lookup.status == basecamp_platform_actor_lookup_status::unknown ) {
            task.awaiting_reconciliation = true;
            return false;
        }
        manager_npc = manager_lookup.actor;
        if( !manager_npc ) {
            retire_invalid_reconcile_task( camp, st, task,
                                           "manager lookup returned no live actor", error );
            return false;
        }
        manager = manager_npc.get();
    }
    if( manager == nullptr ) {
        task.awaiting_reconciliation = true;
        return false;
    }
    if( !manager->can_manage_basecamp() ) {
        retire_invalid_reconcile_task( camp, st, task,
                                       "manager has an unsupported Character subtype", error );
        return false;
    }
    if( owner.is_null() || g == nullptr ||
        g->sim_world().faction_manager_ptr->get( owner, false ) == nullptr ) {
        task.awaiting_reconciliation = true;
        return false;
    }
    if( manager->get_faction() == nullptr || !camp.allowed_access_by( *manager ) ) {
        retire_invalid_reconcile_task( camp, st, task,
                                       "manager identity or authorization is not live", error );
        return false;
    }
    const std::uint64_t manager_generation = !manager_npc ? 0 :
        manager_npc->platform_identity_generation();
    if( manager_generation != task.manager_identity_generation ) {
        if( rebind_actor_generations ) {
            task.manager_identity_generation = manager_generation;
        } else {
            retire_invalid_reconcile_task( camp, st, task,
                                           "manager identity generation is stale", error );
            return false;
        }
    }
    return true;
}

void reconcile_task_worker(
    basecamp &camp, const faction_id &owner, const tripoint_abs_omt &omt_pos,
    const basecamp_platform_actor_lookup &lookup, reconcile_state &st,
    basecamp_platform_task &task, bool rebind_actor_generations, std::string &error )
{
    const basecamp_platform_actor_lookup_result worker_lookup =
        lookup_reconcile_actor( lookup, task.worker );
    if( worker_lookup.status == basecamp_platform_actor_lookup_status::ambiguous ) {
        retire_invalid_reconcile_task( camp, st, task,
                                       "worker stable id has conflicting live instances", error );
        return;
    }
    if( worker_lookup.status == basecamp_platform_actor_lookup_status::authoritative_not_found ) {
        retire_invalid_reconcile_task( camp, st, task,
                                       "worker stable id is absent after authoritative world load",
                                       error );
        return;
    }
    if( worker_lookup.status == basecamp_platform_actor_lookup_status::unknown ) {
        task.awaiting_reconciliation = true;
        return;
    }
    npc_ptr worker = worker_lookup.actor;
    if( !worker ) {
        retire_invalid_reconcile_task( camp, st, task,
                                       "worker lookup returned no live actor", error );
        return;
    }
    if( worker->is_dead() || worker->get_faction() == nullptr ||
        worker->get_faction()->id != owner ) {
        retire_invalid_reconcile_task( camp, st, task,
                                       "worker identity, life, or owner is not live", error );
        return;
    }
    if( worker->platform_identity_generation() != task.worker_identity_generation ) {
        if( rebind_actor_generations ) {
            task.worker_identity_generation = worker->platform_identity_generation();
        } else {
            retire_invalid_reconcile_task( camp, st, task,
                                           "worker identity generation is stale", error );
            return;
        }
    }
    if( std::find( st.active_worker_ids.begin(), st.active_worker_ids.end(), task.worker ) !=
        st.active_worker_ids.end() ) {
        retire_invalid_reconcile_task( camp, st, task,
                                       "worker has duplicate active Platform task records", error );
        return;
    }
    st.active_worker_ids.push_back( task.worker );
    const std::pair<character_id, std::uint64_t> worker_identity =
    { task.worker, task.worker_identity_generation };
    auto assigned_by_identity = std::find_if( st.staged_assigned.begin(), st.staged_assigned.end(),
    [&worker_identity]( const npc_ptr & candidate ) {
        return candidate && candidate->getID() == worker_identity.first &&
               candidate->platform_identity_generation() == worker_identity.second;
    } );
    if( task.state == basecamp_platform_task_state::pending ) {
        if( worker->assigned_camp || assigned_by_identity != st.staged_assigned.end() ) {
            retire_invalid_reconcile_task( camp, st, task,
                                           "pending task has an unexpected worker reservation", error );
        }
        task.awaiting_reconciliation = false;
        return;
    }
    if( worker->assigned_camp && *worker->assigned_camp != omt_pos ) {
        retire_invalid_reconcile_task( camp, st, task,
                                       "worker is reserved by a different camp", error );
        return;
    }
    if( assigned_by_identity != st.staged_assigned.end() &&
        assigned_by_identity->get() != worker.get() ) {
        retire_invalid_reconcile_task( camp, st, task,
                                       "worker reservation points at a replaced NPC instance", error );
        return;
    }
    st.workers_to_bind.push_back( worker );
    if( assigned_by_identity == st.staged_assigned.end() ) {
        st.staged_assigned.push_back( worker );
    }
    task.awaiting_reconciliation = false;
}

void apply_reconcile_worker_changes( const tripoint_abs_omt &omt_pos, reconcile_state &st )
{
    for( const std::pair<character_id, std::uint64_t> &identity : st.released_workers ) {
        const bool rebound = std::any_of( st.workers_to_bind.begin(), st.workers_to_bind.end(),
        [&identity]( const npc_ptr & candidate ) {
            return candidate && candidate->getID() == identity.first &&
                   candidate->platform_identity_generation() == identity.second;
        } );
        if( rebound ) {
            continue;
        }
        for( auto it = st.staged_assigned.begin(); it != st.staged_assigned.end(); ) {
            if( *it && ( *it )->getID() == identity.first &&
                ( *it )->platform_identity_generation() == identity.second ) {
                if( ( *it )->assigned_camp && *( *it )->assigned_camp == omt_pos ) {
                    ( *it )->assigned_camp.reset();
                }
                it = st.staged_assigned.erase( it );
            } else {
                ++it;
            }
        }
    }
    for( const npc_ptr &worker : st.workers_to_bind ) {
        if( worker && !worker->assigned_camp ) {
            worker->assigned_camp = omt_pos;
        }
    }
}

} // namespace

bool basecamp::platform_reconcile_task_reservations(
    const basecamp_platform_actor_lookup &lookup, std::string &error )
{
    reconcile_state st;
    st.now = calendar::now( world() );
    st.staged_tasks = platform_tasks;
    st.staged_assigned = assigned_npcs;
    st.staged_resources = resources;

    std::sort( st.staged_tasks.begin(), st.staged_tasks.end(),
    []( const basecamp_platform_task & lhs, const basecamp_platform_task & rhs ) {
        return lhs.task_id < rhs.task_id;
    } );

    for( basecamp_platform_task &task : st.staged_tasks ) {
        if( !platform_task_is_active( task ) ) {
            continue;
        }
        const bool rebind_actor_generations = task.awaiting_reconciliation;
        basecamp_platform_task_execution_context executor_context;
        executor_context.camp = this;
        executor_context.task = &task;
        if( !dispatch_basecamp_platform_task(
                task.kind, basecamp_platform_task_operation::resolve,
                executor_context, error ) ) {
            retire_invalid_reconcile_task( *this, st, task, error, error );
            continue;
        }
        if( task.camp_id != platform_id_ || task.owner_faction != owner ) {
            retire_invalid_reconcile_task( *this, st, task,
                                           "camp or owner identity no longer matches", error );
            continue;
        }
        if( !reconcile_task_manager( *this, owner, lookup, st, task, rebind_actor_generations,
                                     error ) ) {
            continue;
        }
        reconcile_task_worker( *this, owner, omt_pos, lookup, st, task, rebind_actor_generations,
                               error );
    }

    apply_reconcile_worker_changes( omt_pos, st );
    if( st.can_refund_invalid && st.food_refund_kcal != 0 ) {
        faction *owner_faction = platform_task_owner( *this, error );
        if( owner_faction == nullptr ||
            !apply_platform_food_delta( *owner_faction, st.food_refund_kcal, error ) ) {
            st.can_refund_invalid = false;
        }
    }
    if( st.can_refund_invalid ) {
        resources.swap( st.staged_resources );
    }
    for( basecamp_platform_task &task : st.staged_tasks ) {
        if( st.retired_resource_tasks.count( task.task_id ) == 0 ) {
            continue;
        }
        task.reserved_resources.clear();
        task.reserved_food_kcal = 0;
        task.reservation_discarded = !st.can_refund_invalid;
    }
    assigned_npcs.swap( st.staged_assigned );
    platform_tasks.swap( st.staged_tasks );
    if( st.all_valid ) {
        error.clear();
    }
    return st.all_valid;
}

