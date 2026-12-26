#pragma once
#ifndef CATA_SRC_SESSION_SIM_THREAD_RUNNER_H
#define CATA_SRC_SESSION_SIM_THREAD_RUNNER_H

#include <chrono>
#include <cstdint>
#include <functional>

namespace ccb::session
{

struct SimThreadStats {
    std::uint64_t ui_frames_total = 0;
    std::uint64_t ui_frames_while_sim_busy = 0;
    std::uint64_t sync_ui_calls = 0;
    std::uint64_t ui_sync_call_total_us = 0;
    std::uint64_t ui_sync_call_max_us = 0;
    std::uint64_t async_ui_tasks = 0;
    std::uint64_t top_level_inputs_queued = 0;
    double ui_frame_jitter_ms = 0.0;
};

/**
 * Returns true if the dedicated simulation thread should be enabled for the current session.
 * Respects CCB_SIM_THREAD=0|1 override; defaults to true on desktop TILES builds and false
 * on headless, curses, Android, and Emscripten builds.
 */
bool sim_thread_enabled_from_env() noexcept;

/**
 * Spawns sim_entry on a dedicated simulation thread while keeping the calling (main/UI) thread
 * running a lock-free continuous render & event-service loop until sim_entry completes.
 *
 * ui_render_tick(bool &rendered) is invoked on the UI thread on a drift-free fixed cadence
 * (target_frame_period) without holding any simulation lock.
 * ui_input_pump() (optional) is invoked between render ticks to forward top-level gameplay inputs
 * into the lock-free UI -> Sim queue without disturbing the render cadence.
 */
SimThreadStats run_with_sim_thread(
    std::function<void()> sim_entry,
    std::function<void( bool &rendered )> ui_render_tick,
    std::chrono::microseconds target_frame_period = std::chrono::microseconds( 16667 ),
    std::function<void()> ui_input_pump = {} );

} // namespace ccb::session

#endif // CATA_SRC_SESSION_SIM_THREAD_RUNNER_H
