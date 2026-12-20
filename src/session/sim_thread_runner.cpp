#include "session/sim_thread_runner.h"

#include <atomic>
#include <cctype>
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

SimThreadStats run_with_sim_thread(
    std::function<void()> sim_entry,
    std::function<void( bool &rendered )> ui_render_tick,
    const std::chrono::microseconds target_frame_period )
{
    SimThreadBridge bridge;
    ccb::sim::session::ScopedSimUiMarshaler marshal_guard( &bridge );

    std::exception_ptr sim_exception;
    std::atomic<bool> sim_ready{ false };
    std::thread sim_thread( [&]() {
        bridge.bind_sim_thread_current();
        sim_ready.store( true, std::memory_order_release );
        bridge.mark_sim_busy( true );
        try {
            if( sim_entry ) {
                sim_entry();
            }
        } catch( ... ) {
            sim_exception = std::current_exception();
        }
        bridge.mark_sim_finished();
    } );

    while( !sim_ready.load( std::memory_order_acquire ) ) {
        std::this_thread::yield();
    }

    const std::chrono::microseconds clamped_period =
        target_frame_period.count() > 0 ? target_frame_period : std::chrono::microseconds( 16667 );
    std::uint64_t seen_invalidation_seq = 0;
    auto next_frame_due = std::chrono::steady_clock::now();

    while( !bridge.is_sim_finished() ) {
        bridge.drain_async_ui_tasks();
        if( bridge.try_service_sync_ui_request() ) {
            // A sync UI callback (such as get_player_input or a modal menu) may have
            // rendered directly on the UI thread; reset the next async frame cadence.
            next_frame_due = std::chrono::steady_clock::now() + clamped_period;
            continue;
        }

        const auto now = std::chrono::steady_clock::now();
        const bool invalidated = bridge.consume_viewport_invalidation( seen_invalidation_seq );
        if( invalidated || now >= next_frame_due ) {
            bool rendered = false;
            if( ui_render_tick ) {
                ui_render_tick( rendered );
            }
            if( rendered ) {
                bridge.record_ui_frame_rendered();
            }
            next_frame_due = std::chrono::steady_clock::now() + clamped_period;
            continue;
        }

        bridge.wait_for_ui_work_until( next_frame_due );
    }

    if( sim_thread.joinable() ) {
        sim_thread.join();
    }
    bridge.drain_async_ui_tasks();

    const SimThreadStats stats{
        bridge.ui_frames_total(),
        bridge.ui_frames_while_sim_busy(),
        bridge.sync_ui_calls(),
        bridge.async_ui_tasks(),
        bridge.render_sim_mutex_waits()
    };

    if( sim_exception ) {
        std::rethrow_exception( sim_exception );
    }
    return stats;
}

} // namespace ccb::session
