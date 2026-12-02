#include "domains/camp/camp_internal.h"

#include <algorithm>
#include <string>
#include <unordered_set>
#include <utility>
#include <vector>

#include "avatar.h"
#include "faction.h"
#include "game.h"
#include "domains/game/sim_world.h"
#include "npc.h"

using namespace ccb::internal::camp_split;

bool basecamp::platform_reconcile_task_reservations(
    const basecamp_platform_actor_lookup &lookup, std::string &error )
{
    bool all_valid = true;
    const time_point now = calendar::turn;
    std::vector<character_id> active_worker_ids;
    std::vector<std::pair<character_id, std::uint64_t>> released_workers;
    std::vector<npc_ptr> workers_to_bind;
    std::vector<basecamp_platform_task> staged_tasks = platform_tasks;
    std::vector<npc_ptr> staged_assigned = assigned_npcs;
    std::vector<basecamp_resource> staged_resources = resources;
    std::int64_t food_refund_kcal = 0;
    bool can_refund_invalid = true;
    std::unordered_set<std::uint64_t> retired_resource_tasks;

    const auto lookup_actor = [&lookup]( const character_id id ) {
        if( lookup ) {
            return lookup( id );
        }
        return basecamp_platform_actor_lookup_result{};
    };

    auto retire_invalid = [&]( basecamp_platform_task & task, const std::string & reason ) {
        all_valid = false;
        error = "CampTask " + std::to_string( task.task_id ) + " archived: " + reason;
        if( task.state == basecamp_platform_task_state::running ) {
            released_workers.emplace_back( task.worker, task.worker_identity_generation );
        }
        if( task.kind == basecamp_platform_resource_work_kind &&
            ( task.state == basecamp_platform_task_state::running ||
              !task.reserved_resources.empty() || task.reserved_food_kcal != 0 ) ) {
            retired_resource_tasks.insert( task.task_id );
            if( task.state == basecamp_platform_task_state::running ) {
                if( can_refund_invalid && !stage_platform_task_refund(
                        *this, task, staged_resources, food_refund_kcal, error ) ) {
                    can_refund_invalid = false;
                }
            }
        }
        retire_platform_task_record( task, now );
        task.awaiting_reconciliation = false;
    };

    std::sort( staged_tasks.begin(), staged_tasks.end(),
    []( const basecamp_platform_task & lhs, const basecamp_platform_task & rhs ) {
        return lhs.task_id < rhs.task_id;
    } );

    for( basecamp_platform_task &task : staged_tasks ) {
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
            retire_invalid( task, error );
            continue;
        }
        if( task.camp_id != platform_id_ || task.owner_faction != owner ) {
            retire_invalid( task, "camp or owner identity no longer matches" );
            continue;
        }
        Character *manager = nullptr;
        npc_ptr manager_npc;
        if( g != nullptr && get_avatar().getID() == task.manager ) {
            manager = &get_avatar();
        } else {
            const basecamp_platform_actor_lookup_result manager_lookup =
                lookup_actor( task.manager );
            if( manager_lookup.status ==
                basecamp_platform_actor_lookup_status::ambiguous ) {
                retire_invalid( task, "manager stable id has conflicting live instances" );
                continue;
            }
            if( manager_lookup.status ==
                basecamp_platform_actor_lookup_status::authoritative_not_found ) {
                retire_invalid( task, "manager stable id is absent after authoritative world load" );
                continue;
            }
            if( manager_lookup.status == basecamp_platform_actor_lookup_status::unknown ) {
                task.awaiting_reconciliation = true;
                continue;
            }
            manager_npc = manager_lookup.actor;
            if( !manager_npc ) {
                retire_invalid( task, "manager lookup returned no live actor" );
                continue;
            }
            manager = manager_npc.get();
        }
        if( manager == nullptr ) {
            task.awaiting_reconciliation = true;
            continue;
        }
        const npc *const manager_as_npc = manager->as_npc();
        if( !manager->capabilities().requires_prompts && manager_as_npc == nullptr ) {
            retire_invalid( task, "manager has an unsupported Character subtype" );
            continue;
        }
        if( owner.is_null() || g == nullptr ||
            g->sim_world().faction_manager_ptr->get( owner, false ) == nullptr ) {
            task.awaiting_reconciliation = true;
            continue;
        }
        if( manager->get_faction() == nullptr || !allowed_access_by( *manager ) ) {
            retire_invalid( task, "manager identity or authorization is not live" );
            continue;
        }
        const std::uint64_t manager_generation = manager_as_npc == nullptr ? 0 :
            manager_as_npc->platform_identity_generation();
        if( manager_generation != task.manager_identity_generation ) {
            if( rebind_actor_generations ) {
                task.manager_identity_generation = manager_generation;
            } else {
                retire_invalid( task, "manager identity generation is stale" );
                continue;
            }
        }

        const basecamp_platform_actor_lookup_result worker_lookup = lookup_actor( task.worker );
        if( worker_lookup.status == basecamp_platform_actor_lookup_status::ambiguous ) {
            retire_invalid( task, "worker stable id has conflicting live instances" );
            continue;
        }
        if( worker_lookup.status ==
            basecamp_platform_actor_lookup_status::authoritative_not_found ) {
            retire_invalid( task, "worker stable id is absent after authoritative world load" );
            continue;
        }
        if( worker_lookup.status == basecamp_platform_actor_lookup_status::unknown ) {
            task.awaiting_reconciliation = true;
            continue;
        }
        npc_ptr worker = worker_lookup.actor;
        if( !worker ) {
            retire_invalid( task, "worker lookup returned no live actor" );
            continue;
        }
        if( !worker || worker->is_dead() || worker->get_faction() == nullptr ||
            worker->get_faction()->id != owner ) {
            retire_invalid( task, "worker identity, life, or owner is not live" );
            continue;
        }
        if( worker->platform_identity_generation() != task.worker_identity_generation ) {
            if( rebind_actor_generations ) {
                task.worker_identity_generation = worker->platform_identity_generation();
            } else {
                retire_invalid( task, "worker identity generation is stale" );
                continue;
            }
        }
        if( std::find( active_worker_ids.begin(), active_worker_ids.end(), task.worker ) !=
            active_worker_ids.end() ) {
            retire_invalid( task, "worker has duplicate active Platform task records" );
            continue;
        }
        active_worker_ids.push_back( task.worker );
        const std::pair<character_id, std::uint64_t> worker_identity =
        { task.worker, task.worker_identity_generation };

        auto assigned_by_identity = std::find_if( staged_assigned.begin(), staged_assigned.end(),
        [&worker_identity]( const npc_ptr & candidate ) {
            return candidate && candidate->getID() == worker_identity.first &&
                   candidate->platform_identity_generation() == worker_identity.second;
        } );
        if( task.state == basecamp_platform_task_state::pending ) {
            if( worker->assigned_camp || assigned_by_identity != staged_assigned.end() ) {
                retire_invalid( task, "pending task has an unexpected worker reservation" );
            }
            task.awaiting_reconciliation = false;
            continue;
        }
        if( worker->assigned_camp && *worker->assigned_camp != omt_pos ) {
            retire_invalid( task, "worker is reserved by a different camp" );
            continue;
        }
        if( assigned_by_identity != staged_assigned.end() &&
            assigned_by_identity->get() != worker.get() ) {
            retire_invalid( task, "worker reservation points at a replaced NPC instance" );
            continue;
        }
        workers_to_bind.push_back( worker );
        if( assigned_by_identity == staged_assigned.end() ) {
            staged_assigned.push_back( worker );
        }
        task.awaiting_reconciliation = false;
    }

    for( const std::pair<character_id, std::uint64_t> &identity : released_workers ) {
        const bool rebound = std::any_of( workers_to_bind.begin(), workers_to_bind.end(),
        [&identity]( const npc_ptr & candidate ) {
            return candidate && candidate->getID() == identity.first &&
                   candidate->platform_identity_generation() == identity.second;
        } );
        if( rebound ) {
            continue;
        }
        for( auto it = staged_assigned.begin(); it != staged_assigned.end(); ) {
            if( *it && ( *it )->getID() == identity.first &&
                ( *it )->platform_identity_generation() == identity.second ) {
                if( ( *it )->assigned_camp && *( *it )->assigned_camp == omt_pos ) {
                    ( *it )->assigned_camp.reset();
                }
                it = staged_assigned.erase( it );
            } else {
                ++it;
            }
        }
    }

    for( const npc_ptr &worker : workers_to_bind ) {
        if( worker && !worker->assigned_camp ) {
            worker->assigned_camp = omt_pos;
        }
    }
    if( can_refund_invalid && food_refund_kcal != 0 ) {
        faction *owner_faction = platform_task_owner( *this, error );
        if( owner_faction == nullptr ||
            !apply_platform_food_delta( *owner_faction, food_refund_kcal, error ) ) {
            can_refund_invalid = false;
        }
    }
    if( can_refund_invalid ) {
        resources.swap( staged_resources );
    }
    for( basecamp_platform_task &task : staged_tasks ) {
        if( retired_resource_tasks.count( task.task_id ) == 0 ) {
            continue;
        }
        task.reserved_resources.clear();
        task.reserved_food_kcal = 0;
        task.reservation_discarded = !can_refund_invalid;
    }
    assigned_npcs.swap( staged_assigned );
    platform_tasks.swap( staged_tasks );
    if( all_valid ) {
        error.clear();
    }
    return all_valid;
}

