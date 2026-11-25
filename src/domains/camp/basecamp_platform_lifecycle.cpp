#include "domains/camp/camp_internal.h"

#include <algorithm>
#include <exception>
#include <limits>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include "mapgen_functions.h"
#include "npc.h"
#include "recipe.h"
#include "ret_val.h"

using namespace ccb::internal::camp_split;

bool basecamp::platform_complete_upgrade_task(
    const std::uint64_t task_id, const std::uint64_t task_generation,
    const npc_ptr &worker, const time_point now,
    const std::vector<basecamp_platform_recipe_escrow_item> &original_escrow,
    const std::vector<basecamp_platform_recipe_escrow_item> &remaining_escrow,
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
    if( task_it->identity_generation != task_generation ||
        task_it->kind != basecamp_platform_upgrade_work_kind ||
        task_it->state != basecamp_platform_task_state::running ||
        !task_it->upgrade_work || task_it->upgrade_commit_marker != 0 ||
        task_it->upgrade_applying_marker != 0 || !worker || worker->is_dead() ||
        worker->getID() != task_it->worker ||
        worker->platform_identity_generation() != task_it->worker_identity_generation ) {
        error = "upgrade_work task token or worker is stale";
        return false;
    }
    if( !recipe_escrow_equal( task_it->recipe_escrow, original_escrow ) ) {
        error = "upgrade_work escrow changed before completion";
        return false;
    }
    if( now == calendar::before_time_starts || now < task_it->due_at ) {
        error = "upgrade_work task is not due for completion";
        return false;
    }
    if( !platform_validate_upgrade_target( *task_it->upgrade_work, error ) ||
        !upgrade_escrow_matches_work( *task_it->upgrade_work,
                                      task_it->recipe_escrow, worker.get(), error ) ) {
        return false;
    }
    if( remaining_escrow.size() > maximum_platform_recipe_escrow_items ||
        ( !remaining_escrow.empty() &&
          !upgrade_escrow_shape_matches_work( *task_it->upgrade_work,
                  remaining_escrow, error ) ) ) {
        if( error.empty() ) {
            error = "upgrade_work completion escrow is outside its bound";
        }
        return false;
    }

    const basecamp_platform_upgrade_work &work = *task_it->upgrade_work;
    const recipe &upgrade = ::recipe_id( work.upgrade_id ).obj();
    point_rel_omt direction = base_camps::base_dir;
    if( work.target_kind == basecamp_platform_upgrade_target_kind::expansion ) {
        const auto expansion_it = platform_expansions_.find( work.target_expansion_id );
        if( expansion_it == platform_expansions_.end() ||
            expansion_it->second.identity_generation != work.target_expansion_generation ) {
            error = "upgrade_work target expansion token is stale";
            return false;
        }
        direction = expansion_it->second.direction;
    }
    auto legacy_it = expansions.find( direction );
    if( legacy_it == expansions.end() || legacy_it->second.pos != work.target_position ) {
        error = "upgrade_work target metadata is no longer present";
        return false;
    }
    bool mirror_horizontal = false;
    bool mirror_vertical = false;
    int rotation = 0;
    if( !basecamp_upgrade_orientation_flags( upgrade.ident(), direction,
            mirror_horizontal, mirror_vertical, rotation,
            "upgrade_work has invalid orientation", "" ) ) {
        error = "upgrade_work blueprint orientation is ambiguous";
        return false;
    }
    if( task_it->identity_generation == std::numeric_limits<std::uint64_t>::max() ) {
        error = "upgrade_work task generation cannot be retired";
        return false;
    }
    if( work.target_kind == basecamp_platform_upgrade_target_kind::camp_core &&
        platform_core_upgrade_generation_ == std::numeric_limits<std::uint64_t>::max() ) {
        error = "upgrade_work core generation cannot be retired";
        return false;
    }
    if( work.target_kind == basecamp_platform_upgrade_target_kind::expansion ) {
        const auto expansion_it = platform_expansions_.find( work.target_expansion_id );
        if( expansion_it == platform_expansions_.end() ||
            expansion_it->second.identity_generation == std::numeric_limits<std::uint64_t>::max() ) {
            error = "upgrade_work expansion generation cannot be retired";
            return false;
        }
    }
    const auto &blueprint_provides = upgrade.blueprint_provides();
    for( const auto &[provide_id, amount] : blueprint_provides ) {
        const auto provided = legacy_it->second.provides.find( provide_id );
        const int current = provided == legacy_it->second.provides.end() ? 0 : provided->second;
        if( amount < 0 || current > std::numeric_limits<int>::max() - amount ) {
            error = "upgrade_work provides metadata would overflow";
            return false;
        }
    }

    // All allocating and fallible preparation is completed on detached copies
    // before the mapgen transaction begins.  The post-mapgen path consists
    // only of swaps and scalar assignments.
    std::vector<npc_ptr> staged_assigned;
    std::vector<basecamp_platform_task> staged_tasks;
    std::map<point_rel_omt, expansion_data> staged_expansions;
    std::map<std::uint64_t, basecamp_platform_expansion> staged_platform_expansions;
    std::vector<basecamp_resource> staged_resources;
    std::set<itype_id> staged_fuel_types;
    std::uint64_t staged_core_upgrade_generation = platform_core_upgrade_generation_;
    if( work.target_kind == basecamp_platform_upgrade_target_kind::camp_core ) {
        ++staged_core_upgrade_generation;
    }
    try {
        staged_assigned = assigned_npcs;
        staged_tasks = platform_tasks;
        staged_expansions = expansions;
        staged_platform_expansions = platform_expansions_;
        staged_resources = resources;
        staged_fuel_types = fuel_types;
        staged_resources.reserve( resources.size() + upgrade.blueprint_resources().size() );
        for( const itype_id &resource_id : upgrade.blueprint_resources() ) {
            basecamp_resource resource;
            resource.fake_id = resource_id;
            const item resource_item( resource.fake_id, calendar::turn_zero );
            resource.ammo_id = resource_item.ammo_default();
            staged_resources.push_back( resource );
            staged_fuel_types.insert( resource.ammo_id );
        }
    } catch( const std::exception &exception ) {
        error = std::string( "upgrade_work could not stage completion metadata: " ) +
                exception.what();
        return false;
    }

    auto staged_task_it = std::find_if( staged_tasks.begin(), staged_tasks.end(),
    [task_id]( const basecamp_platform_task & candidate ) {
        return candidate.task_id == task_id;
    } );
    if( staged_task_it == staged_tasks.end() ) {
        error = "upgrade_work task disappeared during completion staging";
        return false;
    }
    auto staged_legacy_it = staged_expansions.find( direction );
    if( staged_legacy_it == staged_expansions.end() ) {
        error = "upgrade_work target disappeared during completion staging";
        return false;
    }
    expansion_data staged_target = staged_legacy_it->second;
    for( const auto &[provide_id, amount] : blueprint_provides ) {
        staged_target.provides[provide_id] += amount;
        const auto in_progress = staged_target.in_progress.find( provide_id );
        if( in_progress != staged_target.in_progress.end() ) {
            if( in_progress->second <= amount ) {
                staged_target.in_progress.erase( in_progress );
            } else {
                in_progress->second -= amount;
            }
        }
    }
    staged_legacy_it->second = staged_target;
    if( work.target_kind == basecamp_platform_upgrade_target_kind::expansion ) {
        auto staged_expansion_it = staged_platform_expansions.find( work.target_expansion_id );
        if( staged_expansion_it == staged_platform_expansions.end() ) {
            error = "upgrade_work target expansion disappeared during completion staging";
            return false;
        }
        ++staged_expansion_it->second.identity_generation;
        staged_expansion_it->second.work_in_progress = false;
    }

    basecamp_platform_task_execution_context staged_task_context{};
    staged_task_context.camp = this;
    staged_task_context.task = &*staged_task_it;
    staged_task_context.worker = worker;
    staged_task_context.staged_tasks = &staged_tasks;
    staged_task_context.staged_assigned = &staged_assigned;
    staged_task_context.recipe_original_escrow = &original_escrow;
    staged_task_context.recipe_escrow = &remaining_escrow;
    staged_task_context.upgrade_completion = true;
    staged_task_context.upgrade_prepare_only = true;
    staged_task_context.now = now;
    staged_task_context.complete = true;
    if( !dispatch_basecamp_platform_task(
            staged_task_it->kind, basecamp_platform_task_operation::preflight,
            staged_task_context, error ) ) {
        return false;
    }

    // The registry-owned terminal transition is applied to the detached task
    // before mapgen.  Its marker/state/worker edits are therefore discarded
    // together with the staged copies if the transactional map update fails;
    // nothing fallible remains in the task commit after mapgen succeeds.
    staged_task_context.upgrade_prepare_only = false;
    staged_task_context.upgrade_commit_ready = true;
    if( !dispatch_basecamp_platform_task(
            staged_task_it->kind, basecamp_platform_task_operation::complete,
            staged_task_context, error ) ) {
        return false;
    }

    const std::optional<oter_id> expected_terrain = oter_id( work.target_terrain );
    const std::optional<oter_id> terrain_publication =
        oter_str_id( work.upgrade_id ).is_valid() ?
        std::optional<oter_id>( oter_id( work.upgrade_id ) ) : std::nullopt;
    const ret_val<void> mapgen_result = run_mapgen_update_func_transactional(
                                            upgrade.get_blueprint(), work.target_position,
                                            work.mapgen_args, nullptr, true,
                                            mirror_horizontal, mirror_vertical, rotation,
                                            expected_terrain, terrain_publication );
    if( !mapgen_result.success() ) {
        error = "upgrade_work mapgen update failed: " + mapgen_result.str();
        return false;
    }

    resources.swap( staged_resources );
    fuel_types.swap( staged_fuel_types );
    platform_core_upgrade_generation_ = staged_core_upgrade_generation;
    expansions.swap( staged_expansions );
    platform_expansions_.swap( staged_platform_expansions );
    assigned_npcs.swap( staged_assigned );
    platform_tasks.swap( staged_tasks );
    error.clear();
    return true;
}


void basecamp::platform_release_worker_reservation( npc &worker )
{
    const character_id worker_id = worker.getID();
    const std::uint64_t worker_generation = worker.platform_identity_generation();
    bool has_running_task = false;
    for( basecamp_platform_task &task : platform_tasks ) {
        if( !platform_task_is_active( task ) || task.worker != worker_id ||
            task.worker_identity_generation != worker_generation ) {
            continue;
        }
        task.awaiting_reconciliation = true;
        has_running_task = has_running_task ||
                           task.state == basecamp_platform_task_state::running;
    }
    if( !has_running_task ) {
        return;
    }

    std::vector<npc_ptr> staged;
    staged.reserve( assigned_npcs.size() );
    for( const npc_ptr &candidate : assigned_npcs ) {
        if( candidate && candidate.get() == &worker &&
            candidate->getID() == worker_id &&
            candidate->platform_identity_generation() == worker_generation ) {
            continue;
        }
        staged.push_back( candidate );
    }
    if( worker.assigned_camp && *worker.assigned_camp == omt_pos ) {
        worker.assigned_camp.reset();
    }
    assigned_npcs.swap( staged );
}

void basecamp::platform_retire_tasks_for_worker( npc &worker )
{
    const character_id worker_id = worker.getID();
    const std::uint64_t worker_generation = worker.platform_identity_generation();
    bool released_reservation = false;
    bool retired_task = false;
    const time_point now = calendar::turn;

    std::vector<basecamp_resource> staged_resources = resources;
    std::int64_t food_refund_kcal = 0;
    bool can_refund = true;
    std::string refund_error;
    for( basecamp_platform_task &task : platform_tasks ) {
        if( !platform_task_is_active( task ) || task.worker != worker_id ||
            task.worker_identity_generation != worker_generation ) {
            continue;
        }
        released_reservation = released_reservation ||
                               task.state == basecamp_platform_task_state::running;
        retired_task = true;
        if( ( task.kind == basecamp_platform_recipe_work_kind ||
              task.kind == basecamp_platform_upgrade_work_kind ) &&
            !task.recipe_escrow.empty() ) {
            // Death/replacement has no safe destination holder.  Release only
            // the live worker reservation and retain every owned item for an
            // explicit later refund; do not turn the escrow into a discarded
            // terminal record.
            if( task.identity_generation < std::numeric_limits<std::uint64_t>::max() ) {
                ++task.identity_generation;
            }
            task.recipe_commit_marker = 0;
            task.upgrade_commit_marker = 0;
            task.upgrade_applying_marker = 0;
            task.state = basecamp_platform_task_state::refund_pending;
            task.finished_at.reset();
            task.awaiting_reconciliation = false;
            continue;
        }
        if( can_refund && !stage_platform_task_refund(
                *this, task, staged_resources, food_refund_kcal, refund_error ) ) {
            can_refund = false;
        }
    }
    if( can_refund && food_refund_kcal != 0 ) {
        faction *owner_faction = platform_task_owner( *this, refund_error );
        if( owner_faction == nullptr ||
            !validate_platform_food_delta( *owner_faction, food_refund_kcal,
                                           refund_error ) ) {
            can_refund = false;
        }
    }
    if( can_refund && food_refund_kcal != 0 ) {
        faction *owner_faction = platform_task_owner( *this, refund_error );
        if( owner_faction == nullptr ||
            !apply_platform_food_delta( *owner_faction, food_refund_kcal, refund_error ) ) {
            can_refund = false;
        }
    }
    if( can_refund ) {
        resources.swap( staged_resources );
    }

    for( basecamp_platform_task &task : platform_tasks ) {
        if( !platform_task_is_active( task ) || task.worker != worker_id ||
            task.worker_identity_generation != worker_generation ) {
            continue;
        }
        if( task.kind == basecamp_platform_resource_work_kind &&
            task.state == basecamp_platform_task_state::running ) {
            task.reservation_discarded = !can_refund;
        }
        task.reserved_resources.clear();
        task.reserved_food_kcal = 0;
        retire_platform_task_record( task, now );
        task.awaiting_reconciliation = false;
    }
    if( !retired_task || !released_reservation ) {
        return;
    }

    if( worker.assigned_camp && *worker.assigned_camp == omt_pos ) {
        worker.assigned_camp.reset();
    }
    std::vector<npc_ptr> staged;
    staged.reserve( assigned_npcs.size() );
    for( const npc_ptr &candidate : assigned_npcs ) {
        if( candidate && candidate->getID() == worker_id &&
            candidate->platform_identity_generation() == worker_generation ) {
            if( candidate->assigned_camp && *candidate->assigned_camp == omt_pos ) {
                candidate->assigned_camp.reset();
            }
            continue;
        }
        staged.push_back( candidate );
    }
    assigned_npcs.swap( staged );
}

bool basecamp::platform_retire_tasks_for_camp( const bool owner_change )
{
    const auto has_item_escrow = []( const basecamp_platform_task & task ) {
        return ( task.kind == basecamp_platform_recipe_work_kind ||
                 task.kind == basecamp_platform_upgrade_work_kind ) &&
               !task.recipe_escrow.empty();
    };
    const auto is_item_escrow_state = []( const basecamp_platform_task & task ) {
        return task.state == basecamp_platform_task_state::pending ||
               task.state == basecamp_platform_task_state::running ||
               task.state == basecamp_platform_task_state::completed_unclaimed;
    };

    // A camp-removal boundary has no explicit holder context with which to
    // prove a safe refund.  Owner takeover is different: it preserves the
    // item escrow as refund_pending and publishes the new owner only after
    // all live reservations have been released.
    for( const basecamp_platform_task &task : platform_tasks ) {
        if( !owner_change && has_item_escrow( task ) ) {
            return false;
        }
        if( owner_change && has_item_escrow( task ) && is_item_escrow_state( task ) &&
            task.identity_generation == std::numeric_limits<std::uint64_t>::max() ) {
            return false;
        }
    }
    const time_point now = calendar::turn;
    std::vector<std::pair<character_id, std::uint64_t>> released_workers;
    std::vector<basecamp_resource> staged_resources = resources;
    std::int64_t food_refund_kcal = 0;
    bool can_refund = true;
    std::string refund_error;
    for( basecamp_platform_task &task : platform_tasks ) {
        if( owner_change && has_item_escrow( task ) && is_item_escrow_state( task ) ) {
            if( task.state == basecamp_platform_task_state::running ) {
                released_workers.emplace_back( task.worker, task.worker_identity_generation );
            }
            ++task.identity_generation;
            task.recipe_commit_marker = 0;
            task.upgrade_commit_marker = 0;
            task.upgrade_applying_marker = 0;
            task.state = basecamp_platform_task_state::refund_pending;
            task.finished_at.reset();
            task.awaiting_reconciliation = false;
            continue;
        }
        if( !platform_task_is_active( task ) ) {
            continue;
        }
        if( task.state == basecamp_platform_task_state::running ) {
            released_workers.emplace_back( task.worker, task.worker_identity_generation );
        }
        if( can_refund && !stage_platform_task_refund(
                *this, task, staged_resources, food_refund_kcal, refund_error ) ) {
            can_refund = false;
        }
    }
    if( can_refund && food_refund_kcal != 0 ) {
        faction *owner_faction = platform_task_owner( *this, refund_error );
        if( owner_faction == nullptr ||
            !validate_platform_food_delta( *owner_faction, food_refund_kcal,
                                           refund_error ) ) {
            can_refund = false;
        }
    }
    if( can_refund && food_refund_kcal != 0 ) {
        faction *owner_faction = platform_task_owner( *this, refund_error );
        if( owner_faction == nullptr ||
            !apply_platform_food_delta( *owner_faction, food_refund_kcal, refund_error ) ) {
            can_refund = false;
        }
    }
    if( can_refund ) {
        resources.swap( staged_resources );
    }

    for( basecamp_platform_task &task : platform_tasks ) {
        if( !platform_task_is_active( task ) ) {
            continue;
        }
        if( task.kind == basecamp_platform_resource_work_kind &&
            task.state == basecamp_platform_task_state::running ) {
            task.reservation_discarded = !can_refund;
        }
        task.reserved_resources.clear();
        task.reserved_food_kcal = 0;
        task.upgrade_commit_marker = 0;
        task.upgrade_applying_marker = 0;
        retire_platform_task_record( task, now );
        task.awaiting_reconciliation = false;
    }
    if( released_workers.empty() ) {
        return true;
    }

    std::vector<npc_ptr> staged;
    staged.reserve( assigned_npcs.size() );
    for( const npc_ptr &candidate : assigned_npcs ) {
        const bool is_platform_reservation = candidate &&
                                             std::any_of( released_workers.begin(),
                                                 released_workers.end(),
        [&candidate]( const std::pair<character_id, std::uint64_t> &identity ) {
            return candidate->getID() == identity.first &&
                   candidate->platform_identity_generation() == identity.second;
        } );
        if( is_platform_reservation ) {
            if( candidate->assigned_camp && *candidate->assigned_camp == omt_pos ) {
                candidate->assigned_camp.reset();
            }
            continue;
        }
        staged.push_back( candidate );
    }
    assigned_npcs.swap( staged );
    return true;
}


bool basecamp::platform_transition_owner(
    faction_id new_owner, const std::function<void()> &before_publish )
{
    if( owner == new_owner ) {
        return true;
    }
    // Task/reservation/escrow preflight and transition are deliberately kept
    // separate from expansion identity retirement.  This is the one owner
    // boundary used by both ordinary assignment and takeover flows.
    if( !platform_retire_tasks_for_camp( true ) ) {
        return false;
    }
    platform_retire_expansion_identities();
    if( before_publish ) {
        before_publish();
    }
    owner = new_owner;
    for( basecamp_platform_task &task : platform_tasks ) {
        task.owner_faction = owner;
    }
    return true;
}

