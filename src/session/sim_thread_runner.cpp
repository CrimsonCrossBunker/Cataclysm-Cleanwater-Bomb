#include "session/sim_thread_runner.h"

#include <algorithm>
#include <atomic>
#include <cctype>
#include <cmath>
#include <cstdlib>
#include <exception>
#include <string>
#include <thread>
#include <utility>

#include "session/sim_thread_bridge.h"

namespace ccb::session
{

bool sim_thread_enabled_from_env() noexcept
{
    if( const char *const raw = std::getenv( "CCB_SIM_THREAD" ) ) {
        std::string val( raw );
        for( char &ch : val ) {
            ch = static_cast<char>( std::tolower( static_cast<unsigned char>( ch ) ) );
        }
        if( val == "0" || val == "false" || val == "off" || val == "no" ) {
            return false;
        }
        if( val == "1" || val == "true" || val == "on" || val == "yes" ) {
            return true;
        }
    }
#if defined(TILES) && !defined(__ANDROID__) && !defined(EMSCRIPTEN)
    return true;
#else
    return false;
#endif
}

namespace
{
struct FrameJitterTracker {
    bool has_prev_render = false;
    std::chrono::steady_clock::time_point prev_render_tp{};
    bool has_prev_interval = false;
    double prev_interval_ms = 0.0;
    double jitter_abs_sum_ms = 0.0;
    std::uint64_t jitter_samples = 0;

    void reset() noexcept {
        has_prev_render = false;
        has_prev_interval = false;
    }

    void record_render( const std::chrono::steady_clock::time_point after_render ) noexcept {
        if( has_prev_render ) {
            const double interval_ms = std::chrono::duration<double, std::milli>(
                                           after_render - prev_render_tp ).count();
            if( interval_ms > 0.0 && interval_ms < 250.0 ) {
                if( has_prev_interval ) {
                    jitter_abs_sum_ms += std::abs( interval_ms - prev_interval_ms );
                    ++jitter_samples;
                }
                prev_interval_ms = interval_ms;
                has_prev_interval = true;
            } else {
                has_prev_interval = false;
            }
        }
        prev_render_tp = after_render;
        has_prev_render = true;
    }

    double mean_jitter_ms() const noexcept {
        return jitter_samples > 0 ? jitter_abs_sum_ms / static_cast<double>( jitter_samples ) : 0.0;
    }
};
void run_ui_pump_loop(
    SimThreadBridge &bridge,
    const std::function<void( bool &rendered )> &ui_render_tick,
    const std::chrono::microseconds clamped_period,
    const std::function<void()> &ui_input_pump,
    FrameJitterTracker &jitter )
{
    const std::chrono::microseconds input_poll_slice =
        std::min( clamped_period, std::chrono::microseconds( 4000 ) );
    auto next_frame_due = std::chrono::steady_clock::now();
    while( !bridge.is_sim_finished() ) {
        bridge.drain_async_ui_tasks();
        if( bridge.try_service_sync_ui_request() ) {
            const auto after_sync = std::chrono::steady_clock::now();
            if( after_sync >= next_frame_due + clamped_period ) {
                next_frame_due = after_sync + clamped_period;
                jitter.reset();
            }
            continue;
        }
        if( ui_input_pump ) {
            ui_input_pump();
        }
        const auto now = std::chrono::steady_clock::now();
        if( now >= next_frame_due ) {
            bool rendered = false;
            if( ui_render_tick ) {
                ui_render_tick( rendered );
            }
            const auto after_render = std::chrono::steady_clock::now();
            if( rendered ) {
                bridge.record_ui_frame_rendered();
                jitter.record_render( after_render );
            }
            next_frame_due += clamped_period;
            if( after_render > next_frame_due + clamped_period ) {
                next_frame_due = after_render + clamped_period;
            }
            continue;
        }
        auto wait_until = next_frame_due;
        if( ui_input_pump && bridge.is_top_level_input_ready() ) {
            const auto poll_deadline = now + input_poll_slice;
            if( poll_deadline < wait_until ) {
                wait_until = poll_deadline;
            }
        }
        bridge.wait_for_ui_work_until( wait_until );
    }
}
} // namespace

SimThreadStats run_with_sim_thread(
    std::function<void()> sim_entry,
    std::function<void( bool &rendered )> ui_render_tick,
    const std::chrono::microseconds target_frame_period,
    std::function<void()> ui_input_pump )
{
    SimThreadBridge bridge;
    ccb::sim::session::ScopedSimUiMarshaler marshal_guard( &bridge );

    std::exception_ptr sim_exception;
    std::exception_ptr ui_exception;
    std::atomic<bool> sim_quit_requested{ false };
    std::atomic<bool> sim_ready{ false };
    std::thread sim_thread( [&]() {
        bridge.bind_sim_thread_current();
        sim_ready.store( true, std::memory_order_release );
        bridge.mark_sim_busy( true );
        try {
            if( sim_entry ) {
                sim_entry();
            }
        } catch( const ccb::sim::session::ProcessQuitRequested & ) {
            sim_quit_requested.store( true, std::memory_order_release );
        } catch( ... ) {
            sim_exception = std::current_exception();
        }
        bridge.mark_sim_finished();
    } );
    struct SimThreadJoinGuard {
        SimThreadBridge &bridge;
        std::thread &thread;
        ~SimThreadJoinGuard() noexcept {
            if( !bridge.is_sim_finished() ) {
                bridge.abort_ui_loop_from_ui();
            }
            if( thread.joinable() ) {
                thread.join();
            }
        }
    } join_guard{ bridge, sim_thread };

    while( !sim_ready.load( std::memory_order_acquire ) ) {
        std::this_thread::yield();
    }

    const std::chrono::microseconds clamped_period =
        target_frame_period.count() > 0 ? target_frame_period : std::chrono::microseconds( 16667 );
    FrameJitterTracker jitter;
    try {
        run_ui_pump_loop( bridge, ui_render_tick, clamped_period, ui_input_pump, jitter );
    } catch( ... ) {
        ui_exception = std::current_exception();
        bridge.abort_ui_loop_from_ui();
    }

    if( sim_thread.joinable() ) {
        sim_thread.join();
    }
    bridge.drain_async_ui_tasks();

    const SimThreadStats stats{
        bridge.ui_frames_total(),
        bridge.ui_frames_while_sim_busy(),
        bridge.sync_ui_calls(),
        bridge.ui_sync_call_total_us(),
        bridge.ui_sync_call_max_us(),
        bridge.async_ui_tasks(),
        bridge.top_level_inputs_queued(),
        jitter.mean_jitter_ms()
    };

    if( ui_exception ) {
        std::rethrow_exception( ui_exception );
    }
    if( sim_exception ) {
        std::rethrow_exception( sim_exception );
    }
    if( sim_quit_requested.load( std::memory_order_acquire ) ) {
        throw ccb::sim::session::ProcessQuitRequested{};
    }
    return stats;
}

} // namespace ccb::session
