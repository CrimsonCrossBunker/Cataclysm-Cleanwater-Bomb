#include "sim/items/inventory_transaction.h"

#include <algorithm>
#include <cmath>
#include <utility>

namespace ccb::sim::items
{

InventoryTransaction::~InventoryTransaction()
{
    if( state_ != TransactionState::Committed && state_ != TransactionState::RolledBack ) {
        rollback_internal();
    }
}

void InventoryTransaction::add_precheck( std::string label, std::function<bool()> check )
{
    prechecks_.push_back( PrecheckEntry{ std::move( label ), std::move( check ) } );
}

void InventoryTransaction::add_reservation( ReservationEntry entry,
        std::function<bool()> reserve_fn,
        std::function<void()> release_fn )
{
    reservations_.push_back( ReservationStep{
        std::move( entry ), std::move( reserve_fn ), std::move( release_fn )
    } );
}

void InventoryTransaction::add_commit_step( std::string label,
        std::function<bool()> apply_fn,
        std::function<void()> undo_fn )
{
    commit_steps_.push_back( CommitStep{
        std::move( label ), std::move( apply_fn ), std::move( undo_fn )
    } );
}

TransactionResult InventoryTransaction::precheck()
{
    TransactionResult res;
    if( state_ == TransactionState::Committed || state_ == TransactionState::RolledBack ) {
        res.state = state_;
        res.failure_reason = "transaction already finalized";
        return res;
    }
    for( const PrecheckEntry &p : prechecks_ ) {
        if( p.check && !p.check() ) {
            state_ = TransactionState::Failed;
            res.ok = false;
            res.state = state_;
            res.failure_reason = p.label;
            return res;
        }
    }
    state_ = TransactionState::Prechecked;
    res.ok = true;
    res.state = state_;
    return res;
}

TransactionResult InventoryTransaction::reserve()
{
    if( state_ == TransactionState::Idle ) {
        TransactionResult pre = precheck();
        if( !pre.ok ) {
            return pre;
        }
    }
    TransactionResult res;
    if( state_ != TransactionState::Prechecked && state_ != TransactionState::Reserved ) {
        res.state = state_;
        res.failure_reason = "invalid state for reserve";
        return res;
    }
    if( state_ == TransactionState::Reserved ) {
        res.ok = true;
        res.state = state_;
        res.reserved_count = acquired_reservations_.size();
        return res;
    }

    for( size_t i = 0; i < reservations_.size(); ++i ) {
        const ReservationStep &step = reservations_[i];
        if( step.reserve_fn && !step.reserve_fn() ) {
            const size_t rolled = rollback_internal();
            res.ok = false;
            res.state = state_;
            res.failure_reason = step.entry.tag;
            res.rolled_back_steps = rolled;
            return res;
        }
        acquired_reservations_.push_back( i );
    }

    state_ = TransactionState::Reserved;
    res.ok = true;
    res.state = state_;
    res.reserved_count = acquired_reservations_.size();
    return res;
}

TransactionResult InventoryTransaction::commit()
{
    if( state_ == TransactionState::Idle || state_ == TransactionState::Prechecked ) {
        TransactionResult r = reserve();
        if( !r.ok ) {
            return r;
        }
    }
    TransactionResult res;
    if( state_ != TransactionState::Reserved ) {
        res.state = state_;
        res.failure_reason = "invalid state for commit";
        return res;
    }

    for( size_t i = 0; i < commit_steps_.size(); ++i ) {
        const CommitStep &step = commit_steps_[i];
        if( step.apply_fn && !step.apply_fn() ) {
            const size_t rolled = rollback_internal();
            res.ok = false;
            res.state = state_;
            res.failure_reason = step.label;
            res.rolled_back_steps = rolled;
            return res;
        }
        applied_steps_.push_back( i );
    }

    state_ = TransactionState::Committed;
    res.ok = true;
    res.state = state_;
    res.reserved_count = acquired_reservations_.size();
    res.committed_steps = applied_steps_.size();
    return res;
}

void InventoryTransaction::rollback()
{
    if( state_ == TransactionState::Committed || state_ == TransactionState::RolledBack ) {
        return;
    }
    rollback_internal();
}

size_t InventoryTransaction::rollback_internal()
{
    size_t rolled = 0;
    for( auto it = applied_steps_.rbegin(); it != applied_steps_.rend(); ++it ) {
        if( commit_steps_[*it].undo_fn ) {
            commit_steps_[*it].undo_fn();
            ++rolled;
        }
    }
    applied_steps_.clear();

    for( auto it = acquired_reservations_.rbegin(); it != acquired_reservations_.rend(); ++it ) {
        if( reservations_[*it].release_fn ) {
            reservations_[*it].release_fn();
            ++rolled;
        }
    }
    acquired_reservations_.clear();
    state_ = TransactionState::RolledBack;
    return rolled;
}

CraftProgressDelta compute_craft_turn_progress(
    const int old_counter,
    const int spent_moves,
    const double base_total_moves,
    const double cur_total_moves,
    const double total_practice_ticks )
{
    CraftProgressDelta out;
    const int safe_old = std::max( 0, old_counter );
    const double safe_base = std::max( 1.0, base_total_moves );
    const double safe_cur = std::max( 1.0, cur_total_moves );
    out.delta_moves = static_cast<double>( spent_moves ) * safe_base / safe_cur;
    const double current_progress =
        static_cast<double>( safe_old ) * safe_base / 10000000.0 + out.delta_moves;
    const double raw_next_counter =
        std::round( current_progress / safe_base * 10000000.0 );
    out.next_counter = static_cast<int>(
                           std::clamp( raw_next_counter, 0.0, 10000000.0 ) );
    if( total_practice_ticks > 0.0 ) {
        const int ticks_per_practice = static_cast<int>( 10000000.0 / total_practice_ticks );
        if( ticks_per_practice > 0 ) {
            out.practice_ticks =
                out.next_counter / ticks_per_practice - safe_old / ticks_per_practice;
        }
    }
    out.five_percent_steps = out.next_counter / 500000 - safe_old / 500000;
    out.reached_completion = out.next_counter >= 10000000;
    return out;
}

int apply_butchery_unusable_deduction(
    int monster_weight_remaining,
    const int monster_weight_grams,
    const bool is_field_dress,
    const bool is_skin,
    const bool flag_field_dressed,
    const bool flag_quartered,
    const bool flag_skinned )
{
    if( is_field_dress ) {
        monster_weight_remaining -= monster_weight_grams * 3 / 4;
        return monster_weight_remaining;
    }
    if( is_skin ) {
        monster_weight_remaining -= monster_weight_grams * 0.85;
        return monster_weight_remaining;
    }
    if( flag_field_dressed && !flag_quartered ) {
        monster_weight_remaining -= monster_weight_grams / 4;
    } else if( flag_quartered ) {
        monster_weight_remaining -= ( monster_weight_grams - ( monster_weight_grams * 3 / 4 / 4 ) );
    }
    if( flag_skinned ) {
        monster_weight_remaining -= monster_weight_grams * 0.15;
    }
    return monster_weight_remaining;
}

} // namespace ccb::sim::items
