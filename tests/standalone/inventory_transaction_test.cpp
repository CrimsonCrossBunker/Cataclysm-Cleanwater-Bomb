#include "sim/items/inventory_transaction.h"

#include <cassert>
#include <iostream>
#include <string>
#include <vector>

using ccb::sim::items::CraftProgressDelta;
using ccb::sim::items::InventoryTransaction;
using ccb::sim::items::ReservationEntry;
using ccb::sim::items::TransactionResult;
using ccb::sim::items::TransactionState;
using ccb::sim::items::apply_butchery_unusable_deduction;
using ccb::sim::items::compute_craft_turn_progress;

static void test_precheck_failure_halts_without_mutation()
{
    bool reserved = false;
    bool committed = false;
    InventoryTransaction tx;
    tx.add_precheck( "has_tool", []() {
        return true;
    } );
    tx.add_precheck( "has_charges", []() {
        return false;
    } );
    tx.add_reservation( { "tool", 42, 1 }, [&]() {
        reserved = true;
        return true;
    }, [&]() {
        reserved = false;
    } );
    tx.add_commit_step( "debit", [&]() {
        committed = true;
        return true;
    }, [&]() {
        committed = false;
    } );

    const TransactionResult res = tx.commit();
    assert( !res.ok );
    assert( res.state == TransactionState::Failed );
    assert( res.failure_reason == "has_charges" );
    assert( !reserved );
    assert( !committed );
}

static void test_reserve_failure_rolls_back_prior_reservations_in_reverse()
{
    std::vector<std::string> log;
    InventoryTransaction tx;
    tx.add_reservation( { "r1", 1, 1 }, [&]() {
        log.push_back( "acq:r1" );
        return true;
    }, [&]() {
        log.push_back( "rel:r1" );
    } );
    tx.add_reservation( { "r2", 2, 1 }, [&]() {
        log.push_back( "acq:r2" );
        return true;
    }, [&]() {
        log.push_back( "rel:r2" );
    } );
    tx.add_reservation( { "r3", 3, 1 }, [&]() {
        log.push_back( "fail:r3" );
        return false;
    }, [&]() {
        log.push_back( "rel:r3" );
    } );

    const TransactionResult res = tx.reserve();
    assert( !res.ok );
    assert( res.state == TransactionState::RolledBack );
    assert( res.failure_reason == "r3" );
    assert( res.rolled_back_steps == 2 );
    assert( log == ( std::vector<std::string> {
        "acq:r1", "acq:r2", "fail:r3", "rel:r2", "rel:r1"
    } ) );
}

static void test_commit_failure_rolls_back_steps_and_reservations()
{
    int counter = 100;
    int moves = 50;
    int charges = 10;
    std::vector<std::string> log;

    InventoryTransaction tx;
    tx.add_reservation( { "craft_turn", 7, 1 }, [&]() {
        log.push_back( "reserve" );
        return true;
    }, [&]() {
        counter = 100;
        moves = 50;
        log.push_back( "release" );
    } );
    tx.add_commit_step( "advance_progress", [&]() {
        counter = 200;
        moves = 0;
        log.push_back( "apply:progress" );
        return true;
    }, [&]() {
        log.push_back( "undo:progress" );
    } );
    tx.add_commit_step( "debit_charges", [&]() {
        charges -= 5;
        log.push_back( "apply:charges" );
        return true;
    }, [&]() {
        charges += 5;
        log.push_back( "undo:charges" );
    } );
    tx.add_commit_step( "debit_char_resources", [&]() {
        log.push_back( "fail:char_res" );
        return false;
    }, [&]() {
        log.push_back( "undo:char_res" );
    } );

    const TransactionResult res = tx.commit();
    assert( !res.ok );
    assert( res.state == TransactionState::RolledBack );
    assert( res.failure_reason == "debit_char_resources" );
    assert( counter == 100 );
    assert( moves == 50 );
    assert( charges == 10 );
    assert( log == ( std::vector<std::string> {
        "reserve", "apply:progress", "apply:charges", "fail:char_res",
        "undo:charges", "undo:progress", "release"
    } ) );
}

static void test_raii_rollback_on_interruption_and_clean_commit()
{
    int released = 0;
    {
        InventoryTransaction tx;
        tx.add_reservation( { "site_lock", 99, 1 }, []() {
            return true;
        }, [&]() {
            ++released;
        } );
        const TransactionResult r = tx.reserve();
        assert( r.ok );
        assert( tx.state() == TransactionState::Reserved );
        // Exit scope without commit: simulates mid-turn interruption.
    }
    assert( released == 1 );

    int committed = 0;
    {
        InventoryTransaction tx;
        tx.add_reservation( { "site_lock", 100, 1 }, []() {
            return true;
        }, [&]() {
            ++released;
        } );
        tx.add_commit_step( "write_output", [&]() {
            ++committed;
            return true;
        }, [&]() {
            --committed;
        } );
        const TransactionResult c = tx.commit();
        assert( c.ok );
        assert( c.state == TransactionState::Committed );
        assert( c.committed_steps == 1 );
        tx.rollback(); // No-op after commit.
    }
    assert( committed == 1 );
    assert( released == 1 );
}

static void test_pure_craft_progress_and_butchery_math()
{
    const CraftProgressDelta d = compute_craft_turn_progress(
                                     400000, 100, 1000.0, 1000.0, 10.0 );
    assert( d.next_counter == 1400000 );
    assert( d.five_percent_steps == 2 );
    assert( d.practice_ticks == 1 );
    assert( !d.reached_completion );

    const CraftProgressDelta done = compute_craft_turn_progress(
                                        9500000, 100, 1000.0, 1000.0, 10.0 );
    assert( done.next_counter == 10000000 );
    assert( done.reached_completion );

    // Zero-duration scripted recipes and large turn moves must saturate instead of overflowing int.
    const CraftProgressDelta zero_dur = compute_craft_turn_progress(
                                            0, 300, 0.0, 0.0, 0.0 );
    assert( zero_dur.next_counter == 10000000 );
    assert( zero_dur.reached_completion );

    const CraftProgressDelta fast_dur = compute_craft_turn_progress(
                                            0, 500, 1.0, 1.0, 0.0 );
    assert( fast_dur.next_counter == 10000000 );
    assert( fast_dur.reached_completion );

    // Previously overflowed negative counters recover cleanly on the next turn.
    const CraftProgressDelta recovered = compute_craft_turn_progress(
            -2147483648, 300, 0.0, 0.0, 0.0 );
    assert( recovered.next_counter == 10000000 );
    assert( recovered.five_percent_steps == 20 );
    assert( recovered.reached_completion );

    assert( apply_butchery_unusable_deduction( 1000, 1000, true, false, false, false, false ) == 250 );
    assert( apply_butchery_unusable_deduction( 1000, 1000, false, true, false, false, false ) == 150 );
    assert( apply_butchery_unusable_deduction( 1000, 1000, false, false, true, false, true ) == 600 );
}

static void test_container_item_stack_and_reservation_rollback()
{
    struct ContainerSlot {
        std::string name;
        int charges = 0;
        bool sealed = false;
    };
    struct ContainerState {
        std::vector<ContainerSlot> items;
        int free_volume_ml = 1000;
    };
    ContainerState backpack{
        { { "clean_water", 6, true }, { "rag", 2, false } },
        400
    };
    std::vector<std::string> reservations;

    const std::vector<ContainerSlot> orig_items = backpack.items;
    const int orig_free_vol = backpack.free_volume_ml;

    InventoryTransaction tx;
    tx.add_reservation( { "craft_pool", 11, 2 }, [&]() {
        reservations.push_back( "water:2@11" );
        return true;
    }, [&]() {
        reservations.pop_back();
    } );
    tx.add_commit_step( "extract_liquid_charges", [&]() {
        backpack.items[0].charges -= 2;
        backpack.items[0].sealed = false;
        backpack.free_volume_ml += 500;
        return true;
    }, [&]() {
        backpack.items[0] = orig_items[0];
        backpack.free_volume_ml = orig_free_vol;
    } );
    tx.add_commit_step( "remove_rag_from_pocket", [&]() {
        backpack.items.pop_back();
        return true;
    }, [&]() {
        backpack.items = orig_items;
    } );
    tx.add_commit_step( "overflow_destination_pocket", []() {
        return false;
    }, nullptr );

    const TransactionResult res = tx.commit();
    assert( !res.ok );
    assert( res.state == TransactionState::RolledBack );
    assert( res.failure_reason == "overflow_destination_pocket" );
    assert( backpack.items.size() == 2 );
    assert( backpack.items[0].name == "clean_water" && backpack.items[0].charges == 6 &&
            backpack.items[0].sealed );
    assert( backpack.items[1].name == "rag" && backpack.items[1].charges == 2 );
    assert( backpack.free_volume_ml == 400 );
    assert( reservations.empty() );
}

int main()
{
    test_precheck_failure_halts_without_mutation();
    test_reserve_failure_rolls_back_prior_reservations_in_reverse();
    test_commit_failure_rolls_back_steps_and_reservations();
    test_raii_rollback_on_interruption_and_clean_commit();
    test_pure_craft_progress_and_butchery_math();
    test_container_item_stack_and_reservation_rollback();
    std::cout << "inventory_transaction_test: all assertions passed.\n";
    return 0;
}
