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
                ccb::sim::session::post_async_to_ui_thread( [&, i]() {
                    REQUIRE( std::this_thread::get_id() == ui_tid );
                    REQUIRE( !ccb::sim::session::on_sim_thread() );
                    observed.push_back( i * 2 );
                } );
                const int ret = ccb::sim::session::marshal_to_ui_if_on_sim( [&, i]() {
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
        [&]( bool &rendered ) {
            REQUIRE( std::this_thread::get_id() == ui_tid );
            rendered = true;
        },
        std::chrono::microseconds( 4000 ) );

    REQUIRE( !ccb::sim::session::on_sim_thread() );
    REQUIRE( sync_runs == 40 );
    REQUIRE( caught_ui_exception );
    REQUIRE( stats.sync_ui_calls == 41 );
    REQUIRE( stats.async_ui_tasks == 40 );
    REQUIRE( stats.render_sim_mutex_waits == 0 );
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
        [&]( bool &rendered ) {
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
    REQUIRE( stats.render_sim_mutex_waits == 0 );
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
            []( bool &rendered ) {
                rendered = false;
            },
            std::chrono::microseconds( 2000 ) );
    } catch( const std::runtime_error &err ) {
        caught_sim_exc = ( std::string( err.what() ) == "sim_boom" );
    }
    REQUIRE( caught_sim_exc );
    REQUIRE( executed.load( std::memory_order_acquire ) == 400 );
}

} // namespace

int main()
{
    test_sync_and_async_marshaling_order();
    test_cold_overmap_stall_keeps_ui_60fps_lock_free();
    test_async_ring_overflow_drops_nothing_and_exception_propagates();
    std::printf( "sim_thread_bridge_test: all assertions passed\n" );
    return 0;
}
