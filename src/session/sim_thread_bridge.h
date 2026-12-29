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
        bool on_sim_owner_thread() const noexcept override;
        bool is_in_sim_ui_sync_call() const noexcept override;
        void set_loading_progress( bool active, int completed, int total,
                                   std::string_view label ) noexcept override;
        ccb::sim::session::LoadingProgressSnapshot read_loading_progress() const noexcept override;
        void set_activity_progress(
            const ccb::sim::session::ActivityProgressSnapshot &snap ) noexcept override;
        ccb::sim::session::ActivityProgressSnapshot read_activity_progress() const noexcept override;
        bool is_activity_progress_active() const noexcept override;
        void begin_modal_ui_session() noexcept override;
        void end_modal_ui_session() noexcept override;
        bool is_modal_ui_session_active() const noexcept override;
        void invoke_sync_on_ui_thread( std::function<void()> fn ) override;
        void post_async_to_ui_thread( std::function<void()> fn ) override;
        void request_viewport_invalidation() noexcept override;
        void request_snapshot_refresh_from_ui() noexcept override;
        bool consume_snapshot_refresh_from_sim() noexcept override;
        void signal_cancel_from_ui() noexcept override;
        void request_quit_from_ui() noexcept override;
        void abort_ui_loop_from_ui() noexcept;
        bool consume_cancel_from_sim() noexcept override;
        void signal_key_interrupt_from_ui() noexcept override;
        bool consume_key_interrupt_from_sim() noexcept override;
        bool peek_key_interrupt_from_sim() const noexcept override;
        void clear_cancel_and_interrupt_from_ui() noexcept override;
        void set_top_level_input_state( bool ready, bool driving ) noexcept override;
        bool is_top_level_input_ready() const noexcept override;
        bool is_top_level_driving_mode() const noexcept override;
        void pause_top_level_input_from_ui() noexcept override;
        bool push_gameplay_input_from_ui( ccb::sim::session::QueuedGameplayInput input ) noexcept override;
        bool try_pop_gameplay_input_from_sim(
            ccb::sim::session::QueuedGameplayInput &out ) noexcept override;
        bool wait_for_gameplay_input_from_sim(
            ccb::sim::session::QueuedGameplayInput &out,
            std::chrono::milliseconds timeout ) override;
        bool gameplay_input_queue_empty() const noexcept override;
        bool has_queued_hot_gameplay_input() const noexcept override;

        // UI-thread non-blocking operations (zero mutex locks on render path)
        bool has_pending_sync_ui_request() const noexcept;
        bool try_service_sync_ui_request();
        std::size_t drain_async_ui_tasks();
        std::uint64_t viewport_invalidation_seq() const noexcept;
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
        std::uint64_t ui_sync_call_total_us() const noexcept;
        std::uint64_t ui_sync_call_max_us() const noexcept;
        std::uint64_t async_ui_tasks() const noexcept;
        std::uint64_t top_level_inputs_queued() const noexcept;

    private:
        void notify_ui_waiter_if_sleeping() noexcept;
        void notify_sim_input_waiter_if_sleeping() noexcept;
        bool pop_gameplay_input_internal( ccb::sim::session::QueuedGameplayInput &out ) noexcept;

        std::thread::id sim_thread_id_{};
        std::atomic<bool> sim_thread_bound_{ false };
        std::atomic<bool> sim_busy_{ false };
        std::atomic<bool> sim_finished_{ false };

        // Sync UI safe-point rendezvous (only touched when sync_pending_ == true)
        std::atomic<bool> sync_pending_{ false };
        std::atomic<bool> sync_done_{ false };
        std::atomic<std::uint64_t> sync_ui_thread_token_{ 0 };
        std::atomic<int> modal_ui_session_depth_{ 0 };

        // Lock-free-when-inactive loading progress state (render path skips mutex when false)
        std::atomic<bool> loading_active_{ false };
        mutable std::mutex loading_mtx_;
        int loading_completed_ = 0;
        int loading_total_ = 0;
        std::string loading_label_;

        // Lock-free-when-inactive activity fast-forward HUD state
        std::atomic<bool> activity_progress_active_{ false };
        mutable std::mutex activity_progress_mtx_;
        ccb::sim::session::ActivityProgressSnapshot activity_progress_;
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

        // Lock-free UI -> sim cancel / key-interrupt / quit flags
        std::atomic<bool> cancel_requested_{ false };
        std::atomic<bool> snapshot_refresh_requested_{ false };
        std::atomic<bool> key_interrupt_requested_{ false };
        std::atomic<bool> quit_requested_{ false };
        std::atomic<bool> ui_aborted_{ false };

        // Wait-free UI -> sim top-level gameplay input ring + Dekker-safe idle CV wakeup
        std::atomic<bool> top_level_input_ready_{ false };
        std::atomic<bool> top_level_driving_mode_{ false };
        SpscEventRing<ccb::sim::session::QueuedGameplayInput, 64> gameplay_input_ring_;
        std::atomic<std::int64_t> queued_hot_inputs_{ 0 };
        std::atomic<std::uint64_t> mouse_move_epoch_{ 0 };
        std::uint64_t last_mouse_move_epoch_ = 0;
        bool has_last_mouse_move_ = false;
        int last_mouse_move_x_ = 0;
        int last_mouse_move_y_ = 0;
        std::atomic<bool> sim_input_wake_flag_{ false };
        std::atomic<bool> sim_input_sleeping_{ false };
        std::mutex sim_input_mtx_;
        std::condition_variable sim_input_cv_;

        // Telemetry counters
        std::atomic<std::uint64_t> ui_frames_total_{ 0 };
        std::atomic<std::uint64_t> ui_frames_while_sim_busy_{ 0 };
        std::atomic<std::uint64_t> sync_ui_calls_{ 0 };
        std::atomic<std::uint64_t> ui_sync_call_total_us_{ 0 };
        std::atomic<std::uint64_t> ui_sync_call_max_us_{ 0 };
        std::atomic<std::uint64_t> async_ui_tasks_{ 0 };
        std::atomic<std::uint64_t> top_level_inputs_queued_{ 0 };
};

} // namespace ccb::session

#endif // CATA_SRC_SESSION_SIM_THREAD_BRIDGE_H
