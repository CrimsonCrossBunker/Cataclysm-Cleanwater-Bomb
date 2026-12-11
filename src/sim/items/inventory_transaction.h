#pragma once
#ifndef CCB_SIM_ITEMS_INVENTORY_TRANSACTION_H
#define CCB_SIM_ITEMS_INVENTORY_TRANSACTION_H

#include <cstddef>
#include <cstdint>
#include <functional>
#include <string>
#include <vector>

namespace ccb::sim::items
{

enum class TransactionState {
    Idle,
    Prechecked,
    Reserved,
    Committed,
    RolledBack,
    Failed
};

struct ReservationEntry {
    std::string tag;
    int64_t resource_uid = 0;
    int quantity = 1;
};

struct TransactionResult {
    bool ok = false;
    TransactionState state = TransactionState::Idle;
    std::string failure_reason;
    size_t reserved_count = 0;
    size_t committed_steps = 0;
    size_t rolled_back_steps = 0;
};

/**
 * Pure L1 transactional coordinator for inventory/crafting/butchery mutations.
 * Lifecycle: Precheck -> Reserve -> Atomic Commit (or automatic RAII Rollback).
 */
class InventoryTransaction
{
    public:
        InventoryTransaction() = default;
        ~InventoryTransaction();

        InventoryTransaction( const InventoryTransaction & ) = delete;
        InventoryTransaction &operator=( const InventoryTransaction & ) = delete;
        InventoryTransaction( InventoryTransaction && ) = delete;
        InventoryTransaction &operator=( InventoryTransaction && ) = delete;

        void add_precheck( std::string label, std::function<bool()> check );
        void add_reservation( ReservationEntry entry,
                              std::function<bool()> reserve_fn,
                              std::function<void()> release_fn );
        void add_commit_step( std::string label,
                              std::function<bool()> apply_fn,
                              std::function<void()> undo_fn );

        TransactionResult precheck();
        TransactionResult reserve();
        TransactionResult commit();
        void rollback();

        TransactionState state() const {
            return state_;
        }
        size_t reserved_count() const {
            return acquired_reservations_.size();
        }
        size_t committed_step_count() const {
            return applied_steps_.size();
        }

    private:
        struct PrecheckEntry {
            std::string label;
            std::function<bool()> check;
        };

        struct ReservationStep {
            ReservationEntry entry;
            std::function<bool()> reserve_fn;
            std::function<void()> release_fn;
        };

        struct CommitStep {
            std::string label;
            std::function<bool()> apply_fn;
            std::function<void()> undo_fn;
        };

        size_t rollback_internal();

        TransactionState state_ = TransactionState::Idle;
        std::vector<PrecheckEntry> prechecks_;
        std::vector<ReservationStep> reservations_;
        std::vector<CommitStep> commit_steps_;
        std::vector<size_t> acquired_reservations_;
        std::vector<size_t> applied_steps_;
};

struct CraftProgressDelta {
    int next_counter = 0;
    double delta_moves = 0.0;
    int practice_ticks = 0;
    int five_percent_steps = 0;
    bool reached_completion = false;
};

/**
 * Pure L1 calculation of crafting turn progress, practice ticks, and 5% milestone steps.
 */
CraftProgressDelta compute_craft_turn_progress(
    int old_counter,
    int spent_moves,
    double base_total_moves,
    double cur_total_moves,
    double total_practice_ticks );

/**
 * Pure L1 calculation of remaining unusable carcass mass after butchery harvests.
 */
int apply_butchery_unusable_deduction(
    int monster_weight_remaining,
    int monster_weight_grams,
    bool is_field_dress,
    bool is_skin,
    bool flag_field_dressed,
    bool flag_quartered,
    bool flag_skinned );

} // namespace ccb::sim::items

#endif // CCB_SIM_ITEMS_INVENTORY_TRANSACTION_H
