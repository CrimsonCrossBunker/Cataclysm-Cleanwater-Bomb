#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <stdexcept>
#include <string>
#include <thread>
#include <vector>

#include "session/render_snapshot_channel.h"
#include "session/sim_thread_bridge.h"
#include "session/sim_thread_runner.h"
#include "sim/session/sim_ui_marshal_port.h"

namespace
{

#define REQUIRE( cond ) \
    do { \
        if( !( cond ) ) { \
            std::fprintf( stderr, "FAILED at %s:%d: %s\n", __FILE__, __LINE__, #cond ); \
            std::exit( 1 ); \
        } \
    } while( false )

struct TestRenderPayload {
    std::uint64_t turn = 0;
    std::uint64_t checksum = 0;
    std::vector<int> tiles;
};

void test_sync_and_async_marshaling_order()
{
    const std::thread::id ui_tid = std::this_thread::get_id();
    std::vector<int> observed;
    int sync_runs = 0;
    bool caught_ui_exception = false;

    const ccb::session::SimThreadStats stats = ccb::session::run_with_sim_thread(
    [&]() {
        REQUIRE( ccb::sim::session::on_sim_thread() );
        for( int i = 0; i < 40; ++i ) {
            ccb::sim::session::post_async_to_ui_thread( [ &, i]() {
                REQUIRE( std::this_thread::get_id() == ui_tid );
                REQUIRE( !ccb::sim::session::on_sim_thread() );
                observed.push_back( i * 2 );
            } );
            const int ret = ccb::sim::session::marshal_to_ui_if_on_sim( [ &, i]() {
                REQUIRE( std::this_thread::get_id() == ui_tid );
                REQUIRE( !ccb::sim::session::on_sim_thread() );
                observed.push_back( i * 2 + 1 );
                ++sync_runs;
                return i + 100;
            } );
            REQUIRE( ret == i + 100 );
        }
        try {
            ccb::sim::session::invoke_sync_on_ui_thread( []() {
                throw std::runtime_error( "expected_ui_error" );
            } );
        } catch( const std::runtime_error &err ) {
            caught_ui_exception = ( std::string( err.what() ) == "expected_ui_error" );
        }
    },
    [&]( bool & rendered ) {
        REQUIRE( std::this_thread::get_id() == ui_tid );
        rendered = true;
    },
    std::chrono::microseconds( 4000 ) );

    REQUIRE( !ccb::sim::session::on_sim_thread() );
    REQUIRE( sync_runs == 40 );
    REQUIRE( caught_ui_exception );
    REQUIRE( stats.sync_ui_calls == 41 );
    REQUIRE( stats.async_ui_tasks == 40 );
    REQUIRE( stats.ui_sync_call_total_us >= stats.ui_sync_call_max_us );
    REQUIRE( observed.size() == 80 );
    for( int i = 0; i < 80; ++i ) {
        REQUIRE( observed[static_cast<std::size_t>( i )] == i );
    }
}

void test_cold_overmap_stall_keeps_ui_60fps_lock_free()
{
    const std::thread::id ui_tid = std::this_thread::get_id();
    ccb::session::TripleBufferChannel<TestRenderPayload> channel;

    // Publish initial frame before sim thread starts.
    {
        TestRenderPayload &init = channel.writer_buffer();
        init.turn = 1;
        init.tiles.assign( 256, 1 );
        init.checksum = 256;
        channel.publish();
    }

    std::vector<double> render_work_ms;
    std::uint64_t last_seen_turn = 0;
    std::atomic<int> sim_turns_completed{ 0 };

    const ccb::session::SimThreadStats stats = ccb::session::run_with_sim_thread(
    [&]() {
        for( std::uint64_t t = 2; t <= 6; ++t ) {
            // Simulate two heavy cold overmap generations (>220 ms each).
            if( t == 3 || t == 5 ) {
                std::this_thread::sleep_for( std::chrono::milliseconds( 220 ) );
            } else {
                std::this_thread::sleep_for( std::chrono::milliseconds( 15 ) );
            }
            TestRenderPayload &dst = channel.writer_buffer();
            dst.turn = t;
            dst.tiles.assign( 256, static_cast<int>( t ) );
            dst.checksum = 256ULL * t;
            channel.publish();
            ccb::sim::session::request_viewport_invalidation_from_sim();
            sim_turns_completed.fetch_add( 1, std::memory_order_release );
        }
    },
    [&]( bool & rendered ) {
        REQUIRE( std::this_thread::get_id() == ui_tid );
        const auto t0 = std::chrono::steady_clock::now();
        channel.acquire_latest();
        const TestRenderPayload &snap = channel.reader_buffer();
        std::uint64_t sum = 0;
        for( const int v : snap.tiles ) {
            sum += static_cast<std::uint64_t>( v );
        }
        REQUIRE( sum == snap.checksum );
        REQUIRE( snap.turn >= last_seen_turn );
        last_seen_turn = snap.turn;
        const auto t1 = std::chrono::steady_clock::now();
        const double work = std::chrono::duration<double, std::milli>( t1 - t0 ).count();
        render_work_ms.push_back( work );
        rendered = true;
    },
    std::chrono::microseconds( 8000 ) );

    REQUIRE( sim_turns_completed.load( std::memory_order_acquire ) == 5 );
    REQUIRE( stats.sync_ui_calls == 0 );
    REQUIRE( stats.ui_frames_while_sim_busy >= 30 );
    REQUIRE( !render_work_ms.empty() );

    std::sort( render_work_ms.begin(), render_work_ms.end() );
    const double p95 = render_work_ms[static_cast<std::size_t>(
                                          0.95 * static_cast<double>( render_work_ms.size() - 1 ) )];
    REQUIRE( p95 < 10.0 );
}

void test_async_ring_overflow_drops_nothing_and_exception_propagates()
{
    std::atomic<int> executed{ 0 };
    bool caught_sim_exc = false;
    try {
        ccb::session::run_with_sim_thread(
        [&]() {
            for( int i = 0; i < 400; ++i ) {
                ccb::sim::session::post_async_to_ui_thread( [&]() {
                    executed.fetch_add( 1, std::memory_order_relaxed );
                } );
            }
            throw std::runtime_error( "sim_boom" );
        },
        []( bool & rendered ) {
            rendered = false;
        },
        std::chrono::microseconds( 2000 ) );
    } catch( const std::runtime_error &err ) {
        caught_sim_exc = ( std::string( err.what() ) == "sim_boom" );
    }
    REQUIRE( caught_sim_exc );
    REQUIRE( executed.load( std::memory_order_acquire ) == 400 );
}

void test_lock_free_cancel_and_key_interrupt_signals()
{
    std::atomic<bool> sim_observed_cancel{ false };
    std::atomic<bool> sim_observed_interrupt{ false };
    std::atomic<int> ui_ticks{ 0 };

    const ccb::session::SimThreadStats stats = ccb::session::run_with_sim_thread(
    [&]() {
        const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds( 2 );
        while( std::chrono::steady_clock::now() < deadline &&
               ( !sim_observed_cancel.load( std::memory_order_relaxed ) ||
                 !sim_observed_interrupt.load( std::memory_order_relaxed ) ) ) {
            if( ccb::sim::session::consume_cancel_from_sim() ) {
                sim_observed_cancel.store( true, std::memory_order_release );
            }
            if( ccb::sim::session::peek_key_interrupt_from_sim() &&
                ccb::sim::session::consume_key_interrupt_from_sim() ) {
                sim_observed_interrupt.store( true, std::memory_order_release );
            }
            std::this_thread::sleep_for( std::chrono::milliseconds( 1 ) );
        }
        // Also exercise a real measured sync UI call to verify non-zero timing telemetry.
        ccb::sim::session::invoke_sync_on_ui_thread( []() {
            std::this_thread::sleep_for( std::chrono::milliseconds( 2 ) );
        } );
    },
    [&]( bool & rendered ) {
        const int tick = ui_ticks.fetch_add( 1, std::memory_order_relaxed );
        if( tick == 1 ) {
            ccb::sim::session::signal_cancel_from_ui();
            ccb::sim::session::signal_key_interrupt_from_ui();
        }
        rendered = true;
    },
    std::chrono::microseconds( 3000 ) );

    REQUIRE( sim_observed_cancel.load( std::memory_order_acquire ) );
    REQUIRE( sim_observed_interrupt.load( std::memory_order_acquire ) );
    REQUIRE( stats.sync_ui_calls == 1 );
    REQUIRE( stats.ui_sync_call_total_us >= 1000 );
    REQUIRE( stats.ui_sync_call_max_us >= 1000 );
}

void test_lock_free_ui_to_sim_gameplay_input_queue()
{
    constexpr int kSteps = 40;
    std::atomic<int> pumped{ 0 };
    std::atomic<int> consumed{ 0 };

    const ccb::session::SimThreadStats stats = ccb::session::run_with_sim_thread(
    [&]() {
        ccb::sim::session::set_top_level_input_state( true, false );
        for( int i = 0; i < kSteps; ++i ) {
            ccb::sim::session::QueuedGameplayInput item;
            const bool got = ccb::sim::session::wait_for_gameplay_input_from_sim(
                                 item, std::chrono::milliseconds( 2000 ) );
            REQUIRE( got );
            REQUIRE( item.action == "RIGHT" );
            REQUIRE( !item.requires_ui_sync );
            REQUIRE( !item.sequence.empty() && item.sequence[0] == i );
            std::this_thread::sleep_for( std::chrono::milliseconds( 2 ) );
            consumed.fetch_add( 1, std::memory_order_release );
        }
        ccb::sim::session::set_top_level_input_state( false, false );
    },
    []( bool & rendered ) {
        rendered = true;
    },
    std::chrono::microseconds( 8000 ),
    [&]() {
        if( !ccb::sim::session::is_top_level_input_ready() ) {
            return;
        }
        const int cur = pumped.load( std::memory_order_relaxed );
        if( cur < kSteps ) {
            ccb::sim::session::QueuedGameplayInput ev;
            ev.event_type = 3;
            ev.sequence.push_back( cur );
            ev.action = "RIGHT";
            ev.requires_ui_sync = false;
            if( ccb::sim::session::push_gameplay_input_from_ui( std::move( ev ) ) ) {
                pumped.fetch_add( 1, std::memory_order_release );
            }
        }
    } );

    REQUIRE( consumed.load( std::memory_order_acquire ) == kSteps );
    REQUIRE( stats.sync_ui_calls == 0 );
    REQUIRE( stats.top_level_inputs_queued == static_cast<std::uint64_t>( kSteps ) );
    REQUIRE( stats.ui_frames_total >= 5 );
}

void test_snapshot_refresh_wakes_sleeping_sim_input_wait()
{
    std::atomic<bool> wake_observed{ false };
    std::atomic<bool> second_consume{ true };
    std::atomic<bool> input_remained_ready{ false };
    std::atomic<int> ui_ticks{ 0 };
    std::chrono::steady_clock::time_point wait_start{};
    std::atomic<std::int64_t> wait_ms{ 9999 };

    ( void )ccb::session::run_with_sim_thread(
    [&]() {
        ccb::sim::session::set_top_level_input_state( true, false );
        ccb::sim::session::QueuedGameplayInput item;
        wait_start = std::chrono::steady_clock::now();
        const bool got = ccb::sim::session::wait_for_gameplay_input_from_sim(
                             item, std::chrono::milliseconds( 2000 ) );
        wait_ms.store(
            std::chrono::duration_cast<std::chrono::milliseconds>(
                std::chrono::steady_clock::now() - wait_start ).count(),
            std::memory_order_release );
        REQUIRE( !got );
        wake_observed.store( ccb::sim::session::consume_snapshot_refresh_from_sim(),
                             std::memory_order_release );
        second_consume.store( ccb::sim::session::consume_snapshot_refresh_from_sim(),
                              std::memory_order_release );
        input_remained_ready.store( ccb::sim::session::is_top_level_input_ready(),
                                    std::memory_order_release );
        ccb::sim::session::set_top_level_input_state( false, false );
    },
    [&]( bool & rendered ) {
        const int tick = ui_ticks.fetch_add( 1, std::memory_order_relaxed );
        if( tick == 2 ) {
            ccb::sim::session::request_snapshot_refresh_from_ui();
        }
        rendered = true;
    },
    std::chrono::microseconds( 4000 ) );

    REQUIRE( wake_observed.load( std::memory_order_acquire ) );
    REQUIRE( !second_consume.load( std::memory_order_acquire ) );
    REQUIRE( input_remained_ready.load( std::memory_order_acquire ) );
    REQUIRE( wait_ms.load( std::memory_order_acquire ) < 500 );
}

} // namespace

int main()
{
    test_sync_and_async_marshaling_order();
    test_cold_overmap_stall_keeps_ui_60fps_lock_free();
    test_async_ring_overflow_drops_nothing_and_exception_propagates();
    test_lock_free_cancel_and_key_interrupt_signals();
    test_lock_free_ui_to_sim_gameplay_input_queue();
    test_snapshot_refresh_wakes_sleeping_sim_input_wait();
    std::printf( "sim_thread_bridge_test: all assertions passed\n" );
    return 0;
}
