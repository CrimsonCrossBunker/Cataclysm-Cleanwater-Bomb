#include "domains/camp/camp_internal.h"

#include <algorithm>
#include <exception>
#include <functional>
#include <limits>
#include <list>
#include <set>
#include <string>
#include <string_view>
#include <vector>

#include "domains/items/itype.h"
#include "domains/npc/npc.h"
#include "domains/crafting/recipe.h"
#include "domains/crafting/requirements.h"
#include "domains/crafting/temp_crafting_inventory.h"
#include "domains/systems/cata_utility.h"
#include "domains/items/item_crafting_ops.h"
#include "domains/items/item_pockets_ops.h"

using namespace ccb::internal::camp_split;

namespace
{

temp_crafting_inventory make_detached_recipe_inventory(
    const std::vector<detached_recipe_item> &values )
{
    temp_crafting_inventory result;
    for( const detached_recipe_item &entry : values ) {
        if( !entry.value.is_null() ) {
            result.add_item_copy( entry.value );
        }
    }
    return result;
}

bool consume_detached_recipe_items(
    std::vector<detached_recipe_item> &values,
    const itype_id &type, const int quantity,
    const std::function<bool( const item & )> &filter,
    const bool in_tools, item_components *consumed,
    std::string &error )
{
    int remaining = quantity;
    for( auto entry = values.begin(); entry != values.end() && remaining > 0; ) {
        if( entry->metadata.tool != in_tools || entry->value.is_null() ) {
            ++entry;
            continue;
        }
        const bool root_matches = entry->value.typeId() == type && filter( entry->value );
        if( root_matches && !ccb::domains::items::is_container_empty( entry->value ) ) {
            error = "recipe_work cannot consume a non-empty escrow container";
            return false;
        }
        const int before = remaining;
        std::list<item> consumed_values;
        bool remove_root = false;
        if( item::count_by_charges( type ) ) {
            remove_root = entry->value.use_charges(
                              type, remaining, consumed_values,
                              tripoint_bub_ms::zero, filter, nullptr, in_tools );
        } else {
            remove_root = entry->value.use_amount(
                              type, remaining, consumed_values, filter );
        }
        if( consumed != nullptr && !in_tools ) {
            for( item &value : consumed_values ) {
                consumed->add( value );
            }
        }
        if( remove_root && root_matches ) {
            entry = values.erase( entry );
        } else {
            ++entry;
        }
        if( before == remaining && !remove_root ) {
            continue;
        }
    }
    if( remaining != 0 ) {
        error = "recipe_work detached escrow could not satisfy the selected requirement";
        return false;
    }
    return true;
}

bool consume_detached_requirement_data(
    const requirement_data &requirements,
    const std::function<bool( const item & )> &component_filter,
    const int batch, const std::string_view label,
    std::vector<detached_recipe_item> &values,
    item_components &consumed, std::string &error )
{
    const temp_crafting_inventory all_items = make_detached_recipe_inventory( values );
    if( !requirements.can_make_with_inventory( nullptr, all_items, component_filter, batch ) ) {
        error = std::string( label ) + " does not satisfy authoritative requirements";
        return false;
    }
    for( const std::vector<item_comp> &alternatives : requirements.get_components() ) {
        const temp_crafting_inventory component_items = make_detached_recipe_inventory( values );
        const item_comp *choice = nullptr;
        for( const item_comp &candidate : alternatives ) {
            if( candidate.requirement ) {
                continue;
            }
            if( candidate.has( nullptr, component_items, component_filter, batch ) ) {
                choice = &candidate;
                break;
            }
        }
        if( choice == nullptr ) {
            error = std::string( label ) +
                    " selected component alternative is not available in escrow";
            return false;
        }
        const std::int64_t requested = choice->count < 0 ?
                                       -static_cast<std::int64_t>( choice->count ) :
                                       static_cast<std::int64_t>( choice->count );
        if( requested <= 0 || requested > std::numeric_limits<int>::max() / batch ) {
            error = std::string( label ) + " component quantity is outside its safe bound";
            return false;
        }
        const std::int64_t total = requested * batch;
        if( !consume_detached_recipe_items(
                values, choice->type, static_cast<int>( total ),
                component_filter, false, &consumed, error ) ) {
            return false;
        }
    }

    for( const std::vector<tool_comp> &alternatives : requirements.get_tools() ) {
        const temp_crafting_inventory tool_items = make_detached_recipe_inventory( values );
        const tool_comp *choice = nullptr;
        for( const tool_comp &candidate : alternatives ) {
            if( candidate.has( nullptr, tool_items, return_true<item>, batch ) ) {
                choice = &candidate;
                break;
            }
        }
        if( choice == nullptr ) {
            error = std::string( label ) +
                    " selected tool alternative is not available in escrow";
            return false;
        }
        if( !choice->by_charges() ) {
            continue;
        }
        const itype *tool_type = item::find_type( choice->type );
        if( tool_type == nullptr ) {
            error = std::string( label ) + " selected an unknown tool type";
            return false;
        }
        const std::int64_t factor = tool_type->charge_factor();
        const std::int64_t total = static_cast<std::int64_t>( choice->count ) *
                                   batch * factor;
        if( factor <= 0 || total <= 0 || total > std::numeric_limits<int>::max() ) {
            error = std::string( label ) +
                    " tool charge requirement is outside its safe bound";
            return false;
        }
        if( !consume_detached_recipe_items(
                values, choice->type, static_cast<int>( total ),
                return_true<item>, true, nullptr, error ) ) {
            return false;
        }
    }
    return true;
}

bool select_and_consume_detached_recipe_requirements(
    const recipe &making, const basecamp_platform_recipe_work &work,
    Character &worker, std::vector<detached_recipe_item> &values,
    item_components &consumed, std::string &error )
{
    const std::function<bool( const item & )> component_filter =
        making.get_component_filter();
    const temp_crafting_inventory all_items = make_detached_recipe_inventory( values );
    const requirement_data *selected = making.deduped_requirements().select_alternative(
                                           worker, all_items, component_filter, work.batch );
    if( selected == nullptr ) {
        error = "recipe_work authoritative requirement selection was cancelled or unavailable";
        return false;
    }
    return consume_detached_requirement_data( *selected, component_filter, work.batch,
            "recipe_work escrow", values, consumed, error );
}


} // namespace

bool basecamp::platform_complete_recipe_task(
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
        task_it->kind != basecamp_platform_recipe_work_kind ) {
        error = "recipe_work task token is stale";
        return false;
    }
    if( task_it->recipe_commit_marker != 0 ) {
        error = "recipe_work task has already committed its settlement";
        return false;
    }
    std::vector<npc_ptr> staged_assigned = assigned_npcs;
    std::vector<basecamp_platform_task> staged_tasks = platform_tasks;
    auto staged_it = std::find_if( staged_tasks.begin(), staged_tasks.end(),
    [task_id]( const basecamp_platform_task & candidate ) {
        return candidate.task_id == task_id;
    } );
    if( staged_it == staged_tasks.end() ) {
        error = "task disappeared during recipe completion preflight";
        return false;
    }
    basecamp_platform_task_execution_context context;
    context.camp = this;
    context.task = &*staged_it;
    context.worker = worker;
    context.staged_tasks = &staged_tasks;
    context.staged_assigned = &staged_assigned;
    context.recipe_original_escrow = &original_escrow;
    context.recipe_escrow = &remaining_escrow;
    context.recipe_completion = true;
    context.now = now;
    context.complete = true;
    if( !dispatch_basecamp_platform_task(
            staged_it->kind, basecamp_platform_task_operation::complete,
            context, error ) ) {
        return false;
    }
    if( context.commit_worker_release && context.worker ) {
        context.worker->assigned_camp.reset();
    }
    assigned_npcs.swap( staged_assigned );
    platform_tasks.swap( staged_tasks );
    error.clear();
    return true;
}

bool basecamp::platform_claim_recipe_escrow(
    const std::uint64_t task_id, const std::uint64_t task_generation,
    const time_point now, const bool completed,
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
    if( task_it->identity_generation != task_generation ||
        ( task_it->kind != basecamp_platform_recipe_work_kind &&
          task_it->kind != basecamp_platform_upgrade_work_kind ) ) {
        error = "Item escrow token is stale";
        return false;
    }
    if( ( task_it->state == basecamp_platform_task_state::refund_pending ) == completed ||
        ( task_it->state == basecamp_platform_task_state::completed_unclaimed ) != completed ) {
        error = "recipe_work escrow claim does not match its terminal state";
        return false;
    }
    if( task_it->recipe_recovery_required ) {
        // A structurally invalid save record may still own valid serialized
        // Items.  Recovery is intentionally refund-only: it never executes a
        // recipe and therefore cannot create outputs from an untrusted
        // descriptor.
        if( completed || task_it->state != basecamp_platform_task_state::refund_pending ||
            task_it->recipe_escrow.empty() ||
            !recipe_escrow_equal( task_it->recipe_escrow, escrow ) ) {
            error = "Item escrow recovery requires the exact refund escrow";
            return false;
        }
        if( task_it->identity_generation == std::numeric_limits<std::uint64_t>::max() ) {
            error = "Item escrow task generation cannot be retired";
            return false;
        }
        std::vector<basecamp_platform_task> staged_tasks = platform_tasks;
        auto staged_it = std::find_if( staged_tasks.begin(), staged_tasks.end(),
        [task_id]( const basecamp_platform_task & candidate ) {
            return candidate.task_id == task_id;
        } );
        if( staged_it == staged_tasks.end() ) {
            error = "task disappeared during Item escrow recovery claim";
            return false;
        }
        staged_it->recipe_escrow.clear();
        staged_it->recipe_recovery_required = false;
        staged_it->recipe_commit_marker = 0;
        staged_it->upgrade_commit_marker = 0;
        staged_it->upgrade_applying_marker = 0;
        staged_it->state = basecamp_platform_task_state::cancelled;
        staged_it->finished_at = now;
        staged_it->awaiting_reconciliation = false;
        ++staged_it->identity_generation;
        platform_tasks.swap( staged_tasks );
        error.clear();
        return true;
    }
    std::vector<basecamp_platform_task> staged_tasks = platform_tasks;
    auto staged_it = std::find_if( staged_tasks.begin(), staged_tasks.end(),
    [task_id]( const basecamp_platform_task & candidate ) {
        return candidate.task_id == task_id;
    } );
    if( staged_it == staged_tasks.end() ) {
        error = "task disappeared during Item escrow claim";
        return false;
    }
    basecamp_platform_task_execution_context context;
    context.camp = this;
    context.task = &*staged_it;
    context.staged_tasks = &staged_tasks;
    context.recipe_escrow = &escrow;
    context.recipe_claim = true;
    context.complete = completed;
    context.now = now;
    if( !dispatch_basecamp_platform_task(
            staged_it->kind, basecamp_platform_task_operation::complete,
            context, error ) ) {
        return false;
    }
    platform_tasks.swap( staged_tasks );
    error.clear();
    return true;
}

bool basecamp::platform_prepare_recipe_refund(
    const std::uint64_t task_id, const std::uint64_t task_generation,
    const npc_ptr &worker,
    std::vector<basecamp_platform_recipe_escrow_item> &escrow,
    std::string &error ) const
{
    const auto task_it = std::find_if( platform_tasks.begin(), platform_tasks.end(),
    [task_id]( const basecamp_platform_task & candidate ) {
        return candidate.task_id == task_id;
    } );
    if( task_it == platform_tasks.end() ) {
        error = "task was not found";
        return false;
    }
    if( task_it->identity_generation != task_generation ||
        ( task_it->kind != basecamp_platform_recipe_work_kind &&
          task_it->kind != basecamp_platform_upgrade_work_kind ) ||
        ( task_it->kind == basecamp_platform_recipe_work_kind &&
          !task_it->recipe_work && !task_it->recipe_recovery_required ) ||
        ( task_it->kind == basecamp_platform_upgrade_work_kind &&
          !task_it->upgrade_work && !task_it->recipe_recovery_required ) ) {
        error = "Item escrow refund token is stale";
        return false;
    }
    if( task_it->state == basecamp_platform_task_state::running ) {
        if( !worker || worker->is_dead() || worker->getID() != task_it->worker ||
            worker->platform_identity_generation() != task_it->worker_identity_generation ) {
            error = "Item escrow refund requires the exact live worker";
            return false;
        }
    } else if( task_it->state != basecamp_platform_task_state::refund_pending &&
               task_it->state != basecamp_platform_task_state::completed_unclaimed ) {
        error = "Item escrow task has no recoverable escrow";
        return false;
    }
    if( !task_it->recipe_recovery_required ) {
        if( task_it->kind == basecamp_platform_recipe_work_kind &&
            !recipe_escrow_shape_matches_work( *task_it->recipe_work,
                                               task_it->recipe_escrow, error ) ) {
            return false;
        }
        if( task_it->kind == basecamp_platform_upgrade_work_kind &&
            !upgrade_escrow_shape_matches_work( *task_it->upgrade_work,
                                                task_it->recipe_escrow, error ) ) {
            return false;
        }
    }
    escrow = task_it->recipe_escrow;
    error.clear();
    return true;
}

static std::vector<item> create_bound_recipe_results(
    const recipe &making, const int batch, item_components *const used, const time_point now,
    ccb::sim::WorldRuntime *const camp_world, const npc *const worker )
{
    std::vector<item> items = making.create_results( batch, used, now );
    ccb::sim::WorldRuntime *const rt =
        camp_world != nullptr ? camp_world : ( worker != nullptr ? worker->world() : nullptr );
    if( rt != nullptr ) {
        for( item &it : items ) {
            ccb::domains::items::bind_item_world( it, rt );
        }
    }
    return items;
}

bool basecamp::platform_prepare_recipe_completion(
    const std::uint64_t task_id, const std::uint64_t task_generation,
    const npc_ptr &worker, const time_point now,
    std::vector<basecamp_platform_recipe_escrow_item> &remaining_escrow,
    std::string &error ) const
{
    remaining_escrow.clear();
    const auto task_it = std::find_if( platform_tasks.begin(), platform_tasks.end(),
    [task_id]( const basecamp_platform_task & candidate ) {
        return candidate.task_id == task_id;
    } );
    if( task_it == platform_tasks.end() ) {
        error = "task was not found";
        return false;
    }
    if( task_it->identity_generation != task_generation ||
        task_it->kind != basecamp_platform_recipe_work_kind ||
        task_it->state != basecamp_platform_task_state::running ||
        !task_it->recipe_work || !worker || worker->is_dead() ||
        worker->getID() != task_it->worker ||
        worker->platform_identity_generation() != task_it->worker_identity_generation ) {
        error = "recipe_work completion requires the exact live worker and task generation";
        return false;
    }
    if( now == calendar::before_time_starts || now < task_it->due_at ) {
        error = "recipe_work task is not due for completion";
        return false;
    }
    if( !recipe_escrow_matches_work( *task_it->recipe_work,
                                     task_it->recipe_escrow, worker.get(), error ) ) {
        return false;
    }

    const recipe &making = ::recipe_id( task_it->recipe_work->recipe_id ).obj();
    std::vector<detached_recipe_item> detached;
    detached.reserve( task_it->recipe_escrow.size() );
    for( const basecamp_platform_recipe_escrow_item &entry : task_it->recipe_escrow ) {
        detached_recipe_item value;
        value.metadata = entry;
        std::string item_error;
        if( !deserialize_platform_recipe_item( entry.serialized_item,
                                               value.value, item_error ) ) {
            error = item_error;
            return false;
        }
        if( value.value.uid().get_value() != entry.stable_uid ||
            ( value.value.count_by_charges() ? value.value.charges : 1 ) != entry.charges ) {
            error = "recipe_work completion escrow has inconsistent Item identity or charges";
            return false;
        }
        detached.push_back( std::move( value ) );
    }

    item_components consumed_components;
    if( !select_and_consume_detached_recipe_requirements(
            making, *task_it->recipe_work, *worker, detached,
            consumed_components, error ) ) {
        return false;
    }

    // The recipe result helper receives the exact detached component values,
    // preserving the engine's food/uncraft component inheritance semantics.
    const std::vector<item> result_items = create_bound_recipe_results(
            making, task_it->recipe_work->batch, &consumed_components, now,
            world(), worker.get() );
    if( result_items.empty() || result_items.size() > maximum_platform_recipe_escrow_items ) {
        error = "recipe_work authoritative recipe result is empty or unbounded";
        return false;
    }

    if( detached.size() > maximum_platform_recipe_escrow_items - result_items.size() ) {
        error = "recipe_work completion escrow exceeds its bounded item count";
        return false;
    }
    remaining_escrow.reserve( detached.size() + result_items.size() );
    std::set<std::int64_t> result_uids;
    for( const detached_recipe_item &entry : detached ) {
        if( entry.value.is_null() ) {
            continue;
        }
        basecamp_platform_recipe_escrow_item remaining = entry.metadata;
        remaining.charges = entry.value.count_by_charges() ? entry.value.charges : 1;
        if( !result_uids.insert( remaining.stable_uid ).second ) {
            error = "recipe_work completion retained a duplicate Item UID";
            remaining_escrow.clear();
            return false;
        }
        if( !serialize_platform_recipe_item( entry.value,
                                             remaining.serialized_item, error ) ) {
            remaining_escrow.clear();
            return false;
        }
        remaining_escrow.push_back( std::move( remaining ) );
    }

    for( const item &value : result_items ) {
        basecamp_platform_recipe_escrow_item output;
        output.stable_uid = value.uid().get_value();
        output.identity_generation = 1;
        output.charges = value.count_by_charges() ? value.charges : 1;
        output.tool = false;
        output.source_holder = task_it->recipe_work->destination_holder;
        if( output.stable_uid <= 0 || !result_uids.insert( output.stable_uid ).second ||
            !serialize_platform_recipe_item( value, output.serialized_item, error ) ) {
            remaining_escrow.clear();
            return false;
        }
        remaining_escrow.push_back( std::move( output ) );
    }
    error.clear();
    return true;
}

bool basecamp::platform_prepare_upgrade_completion(
    const std::uint64_t task_id, const std::uint64_t task_generation,
    const npc_ptr &worker, const time_point now,
    std::vector<basecamp_platform_recipe_escrow_item> &remaining_escrow,
    std::string &error ) const
{
    remaining_escrow.clear();
    const auto task_it = std::find_if( platform_tasks.begin(), platform_tasks.end(),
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
        !task_it->upgrade_work || !worker || worker->is_dead() ||
        worker->getID() != task_it->worker ||
        worker->platform_identity_generation() != task_it->worker_identity_generation ) {
        error = "upgrade_work completion requires the exact live worker and task generation";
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

    const basecamp_platform_upgrade_work &work = *task_it->upgrade_work;
    const recipe &upgrade = ::recipe_id( work.upgrade_id ).obj();
    const auto requirement_it = upgrade.blueprint_build_reqs().reqs_by_parameters.find(
                                    work.mapgen_args );
    if( requirement_it == upgrade.blueprint_build_reqs().reqs_by_parameters.end() ) {
        error = "upgrade_work has no authoritative blueprint requirements";
        return false;
    }

    std::vector<detached_recipe_item> detached;
    try {
        detached.reserve( task_it->recipe_escrow.size() );
    } catch( const std::exception &exception ) {
        error = std::string( "upgrade_work could not prepare detached escrow: " ) +
                exception.what();
        return false;
    }
    for( const basecamp_platform_recipe_escrow_item &entry : task_it->recipe_escrow ) {
        detached_recipe_item value;
        value.metadata = entry;
        std::string item_error;
        if( !deserialize_platform_recipe_item( entry.serialized_item,
                                               value.value, item_error ) ) {
            error = item_error;
            return false;
        }
        if( value.value.uid().get_value() != entry.stable_uid ||
            ( value.value.count_by_charges() ? value.value.charges : 1 ) != entry.charges ) {
            error = "upgrade_work completion escrow has inconsistent Item identity or charges";
            return false;
        }
        detached.push_back( std::move( value ) );
    }

    item_components consumed_components;
    if( !consume_detached_requirement_data(
            requirement_it->second.consolidated_reqs, upgrade.get_component_filter(), 1,
            "upgrade_work escrow", detached, consumed_components, error ) ) {
        return false;
    }

    try {
        remaining_escrow.reserve( detached.size() );
    } catch( const std::exception &exception ) {
        error = std::string( "upgrade_work could not reserve completion escrow: " ) +
                exception.what();
        remaining_escrow.clear();
        return false;
    }
    std::set<std::int64_t> remaining_uids;
    for( const detached_recipe_item &entry : detached ) {
        if( entry.value.is_null() ) {
            continue;
        }
        basecamp_platform_recipe_escrow_item retained = entry.metadata;
        retained.charges = entry.value.count_by_charges() ? entry.value.charges : 1;
        if( retained.stable_uid <= 0 || !remaining_uids.insert( retained.stable_uid ).second ||
            !serialize_platform_recipe_item( entry.value, retained.serialized_item, error ) ) {
            remaining_escrow.clear();
            if( error.empty() ) {
                error = "upgrade_work completion retained an invalid Item identity";
            }
            return false;
        }
        remaining_escrow.push_back( std::move( retained ) );
    }
    error.clear();
    return true;
}


bool basecamp::platform_mark_recipe_refund_pending(
    const std::uint64_t task_id, const std::uint64_t task_generation,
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
        ( task_it->kind != basecamp_platform_recipe_work_kind &&
          task_it->kind != basecamp_platform_upgrade_work_kind ) ||
        task_it->state != basecamp_platform_task_state::running ||
        task_it->recipe_escrow.empty() ) {
        error = "Item escrow refund state cannot be retained for this task";
        return false;
    }
    if( task_it->identity_generation == std::numeric_limits<std::uint64_t>::max() ) {
        error = "Item escrow task generation cannot be retired";
        return false;
    }
    std::vector<npc_ptr> staged_assigned = assigned_npcs;
    for( auto assigned = staged_assigned.begin(); assigned != staged_assigned.end(); ) {
        if( *assigned && ( *assigned )->getID() == task_it->worker &&
            ( *assigned )->platform_identity_generation() ==
            task_it->worker_identity_generation ) {
            if( ( *assigned )->assigned_camp &&
                *( *assigned )->assigned_camp == omt_pos ) {
                ( *assigned )->assigned_camp.reset();
            }
            assigned = staged_assigned.erase( assigned );
        } else {
            ++assigned;
        }
    }
    assigned_npcs.swap( staged_assigned );
    ++task_it->identity_generation;
    task_it->recipe_commit_marker = 0;
    task_it->upgrade_commit_marker = 0;
    task_it->upgrade_applying_marker = 0;
    task_it->state = basecamp_platform_task_state::refund_pending;
    task_it->finished_at.reset();
    error.clear();
    return true;
}

