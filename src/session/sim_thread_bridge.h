#pragma once
#ifndef CATA_SRC_SESSION_SIM_THREAD_BRIDGE_H
#define CATA_SRC_SESSION_SIM_THREAD_BRIDGE_H

#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstddef>
#include <cstdint>
#include <exception>
#include <functional>
#include <mutex>
#include <thread>

#include "session/spsc_event_ring.h"
#include "sim/session/sim_ui_marshal_port.h"

namespace ccb::session
{

/**
 * Lock-free render-path bridge between the L2 simulation thread and the main UI/render thread.
 *
 * Design invariants:
 * - The UI/render hot path NEVER acquires a simulation mutex. Pending sync UI requests and
 *   async UI tasks are observed via acquire loads and a wait-free SPSC ring buffer.
 * - invoke_sync_on_ui_thread() parks the simulation thread at a release/acquire safe point
 *   before the UI thread touches live WorldRuntime/curses state.
 * - post_async_to_ui_thread() and request_viewport_invalidation() are non-blocking and lock-free
 *   whenever the UI thread is actively rendering.
 */
class SimThreadBridge final : public ccb::sim::session::ISimUiMarshaler
{
    public:
        SimThreadBridge() = default;
        ~SimThreadBridge() noexcept override = default;

        SimThreadBridge( const SimThreadBridge & ) = delete;
        SimThreadBridge &operator=( const SimThreadBridge & ) = delete;

        void bind_sim_thread_current() noexcept;

        // ISimUiMarshaler
        bool on_sim_thread() const noexcept override;
        void invoke_sync_on_ui_thread( std::function<void()> fn ) override;
        void post_async_to_ui_thread( std::function<void()> fn ) override;
        void request_viewport_invalidation() noexcept override;

        // UI-thread non-blocking operations (zero mutex locks on render path)
        bool has_pending_sync_ui_request() const noexcept;
        bool try_service_sync_ui_request();
        std::size_t drain_async_ui_tasks();
        bool consume_viewport_invalidation( std::uint64_t &seen_seq ) const noexcept;
        bool has_pending_ui_work() const noexcept;
        void wait_for_ui_work_until( std::chrono::steady_clock::time_point deadline );

        // Lifecycle & instrumentation
        void mark_sim_busy( bool busy ) noexcept;
        bool is_sim_busy() const noexcept;
        void mark_sim_finished() noexcept;
        bool is_sim_finished() const noexcept;

        void record_ui_frame_rendered() noexcept;
        std::uint64_t ui_frames_total() const noexcept;
        std::uint64_t ui_frames_while_sim_busy() const noexcept;
        std::uint64_t sync_ui_calls() const noexcept;
        std::uint64_t async_ui_tasks() const noexcept;
        std::uint64_t render_sim_mutex_waits() const noexcept;

    private:
        void notify_ui_waiter_if_sleeping() noexcept;

        std::thread::id sim_thread_id_{};
        std::atomic<bool> sim_thread_bound_{ false };
        std::atomic<bool> sim_busy_{ false };
        std::atomic<bool> sim_finished_{ false };

        // Sync UI safe-point rendezvous (only touched when sync_pending_ == true)
        std::atomic<bool> sync_pending_{ false };
        std::atomic<bool> sync_done_{ false };
        std::function<void()> *sync_fn_ = nullptr;
        std::exception_ptr sync_exception_;
        std::mutex sync_wait_mtx_;
        std::condition_variable sync_wait_cv_;

        // Wait-free async UI task queue (sim producer -> UI consumer)
        SpscEventRing<std::function<void()>, 256> async_ring_;
        std::atomic<std::uint64_t> viewport_invalidation_seq_{ 0 };

        // Dekker-safe idle-sleep wakeup between rendered frames (never locked during render)
        std::atomic<bool> ui_wake_flag_{ false };
        std::atomic<bool> ui_sleeping_{ false };
        std::mutex ui_wake_mtx_;
        std::condition_variable ui_wake_cv_;

        // Telemetry counters
        std::atomic<std::uint64_t> ui_frames_total_{ 0 };
        std::atomic<std::uint64_t> ui_frames_while_sim_busy_{ 0 };
        std::atomic<std::uint64_t> sync_ui_calls_{ 0 };
        std::atomic<std::uint64_t> async_ui_tasks_{ 0 };
        std::atomic<std::uint64_t> render_sim_mutex_waits_{ 0 };
};

} // namespace ccb::session

#endif // CATA_SRC_SESSION_SIM_THREAD_BRIDGE_H
