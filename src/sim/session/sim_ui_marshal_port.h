#pragma once
#ifndef CATA_SRC_SIM_SESSION_SIM_UI_MARSHAL_PORT_H
#define CATA_SRC_SIM_SESSION_SIM_UI_MARSHAL_PORT_H

#include <chrono>
#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>
#include <vector>

namespace ccb::sim::session
{

/** Non-std::exception unwind tag thrown on UI thread to join sim thread cleanly before quitting. */
struct ProcessQuitRequested {};

/**
 * Pure value payload for lock-free UI -> Sim top-level gameplay input forwarding.
 * Keeps L1 independent of frontend input/SDL headers while preserving full event fidelity.
 */
struct QueuedGameplayInput {
    int event_type = 0; // input_event_t cast to int
    std::uint8_t modifiers_mask = 0; // bit0=ctrl, bit1=alt, bit2=shift
    std::vector<int> sequence;
    int mouse_x = 0;
    int mouse_y = 0;
    std::string text;
    std::string action;
    bool requires_ui_sync = false;
    bool is_repeat = false;
};

struct LoadingProgressSnapshot {
    bool active = false;
    int completed = 0;
    int total = 0;
    std::string label;
};

struct ActivityProgressSnapshot {
    bool active = false;
    bool sleeping = false;
    bool has_progress_ratio = false;
    float progress_ratio = 0.0f;
    float speed_multiplier = 0.0f;
    std::string caption;
    std::string clock_text;
    std::string hint_text;
};

/**
 * Pure-L1 UI marshaling port implemented in L2 (SimThreadBridge).
 *
 * When simulation runs on a dedicated L2 simulation thread:
 * - on_sim_thread() returns true on the simulation thread and false on the UI/main thread.
 * - invoke_sync_on_ui_thread(fn) parks the simulation thread at a release/acquire safe point,
 *   executes fn on the UI thread (keeping the UI responsive at 60 Hz for interactive modals),
 *   and resumes the simulation thread once fn finishes.
 * - post_async_to_ui_thread(fn) queues a non-blocking fire-and-forget notification (e.g. UI
 *   invalidation or sound trigger) to run on the UI thread without parking simulation.
 *
 * When no marshaler is installed (single-threaded / headless / tests), all calls execute inline
 * with O(1) null-check overhead.
 */
class ISimUiMarshaler
{
    public:
        virtual ~ISimUiMarshaler() noexcept = default;

        virtual bool on_sim_thread() const noexcept = 0;
        virtual bool on_sim_owner_thread() const noexcept {
            return on_sim_thread();
        }
        virtual bool is_in_sim_ui_sync_call() const noexcept {
            return false;
        }
        virtual void set_loading_progress( bool, int, int, std::string_view ) noexcept {}
        virtual LoadingProgressSnapshot read_loading_progress() const noexcept {
            return {};
        }
        virtual void set_activity_progress( const ActivityProgressSnapshot & ) noexcept {}
        virtual ActivityProgressSnapshot read_activity_progress() const noexcept {
            return {};
        }
        virtual bool is_activity_progress_active() const noexcept {
            return false;
        }
        virtual void begin_modal_ui_session() noexcept {}
        virtual void end_modal_ui_session() noexcept {}
        virtual bool is_modal_ui_session_active() const noexcept {
            return false;
        }
        virtual void invoke_sync_on_ui_thread( std::function<void()> fn ) = 0;
        virtual void post_async_to_ui_thread( std::function<void()> fn ) = 0;
        virtual void request_viewport_invalidation() noexcept = 0;
        virtual void request_snapshot_refresh_from_ui() noexcept {}
        virtual bool consume_snapshot_refresh_from_sim() noexcept {
            return false;
        }
        virtual void signal_cancel_from_ui() noexcept = 0;
        virtual void request_quit_from_ui() noexcept {
            signal_cancel_from_ui();
        }
        virtual bool consume_cancel_from_sim() noexcept = 0;
        virtual void signal_key_interrupt_from_ui() noexcept = 0;
        virtual bool consume_key_interrupt_from_sim() noexcept = 0;
        virtual bool peek_key_interrupt_from_sim() const noexcept = 0;
        virtual void clear_cancel_and_interrupt_from_ui() noexcept = 0;
        virtual void set_top_level_input_state( bool ready, bool driving ) noexcept = 0;
        virtual bool is_top_level_input_ready() const noexcept = 0;
        virtual bool is_top_level_driving_mode() const noexcept = 0;
        virtual void pause_top_level_input_from_ui() noexcept = 0;
        virtual bool push_gameplay_input_from_ui( QueuedGameplayInput input ) noexcept = 0;
        virtual bool try_pop_gameplay_input_from_sim( QueuedGameplayInput &out ) noexcept = 0;
        virtual bool wait_for_gameplay_input_from_sim(
            QueuedGameplayInput &out, std::chrono::milliseconds timeout ) = 0;
        virtual bool gameplay_input_queue_empty() const noexcept = 0;
        virtual bool has_queued_hot_gameplay_input() const noexcept {
            return false;
        }
};

ISimUiMarshaler *current_sim_ui_marshaler() noexcept;
void set_sim_ui_marshaler( ISimUiMarshaler *marshaler ) noexcept;

bool on_sim_thread() noexcept;
bool on_sim_owner_thread() noexcept;
bool is_in_sim_ui_sync_call() noexcept;
void set_loading_progress( bool active, int completed, int total, std::string_view label ) noexcept;
void update_loading_progress_if_active( int completed, int total ) noexcept;
LoadingProgressSnapshot read_loading_progress() noexcept;
void set_activity_progress( const ActivityProgressSnapshot &snap ) noexcept;
void clear_activity_progress() noexcept;
ActivityProgressSnapshot read_activity_progress() noexcept;
bool is_activity_progress_active() noexcept;

class ScopedLoadingProgress
{
    public:
        explicit ScopedLoadingProgress( std::string_view label, int completed = 0,
                                        int total = 0 ) noexcept;
        ~ScopedLoadingProgress() noexcept;

        ScopedLoadingProgress( const ScopedLoadingProgress & ) = delete;
        ScopedLoadingProgress &operator=( const ScopedLoadingProgress & ) = delete;

        void update( int completed, int total ) noexcept;
        void update( int completed, int total, std::string_view label ) noexcept;

    private:
        bool active_ = false;
};

void begin_modal_ui_session() noexcept;
void end_modal_ui_session() noexcept;
bool is_modal_ui_session_active() noexcept;

class ScopedModalUiSession
{
    public:
        ScopedModalUiSession() noexcept;
        ~ScopedModalUiSession() noexcept;

        ScopedModalUiSession( const ScopedModalUiSession & ) = delete;
        ScopedModalUiSession &operator=( const ScopedModalUiSession & ) = delete;
};

void invoke_sync_on_ui_thread( std::function<void()> fn );
void post_async_to_ui_thread( std::function<void()> fn );
void request_viewport_invalidation_from_sim() noexcept;
void request_snapshot_refresh_from_ui() noexcept;
bool consume_snapshot_refresh_from_sim() noexcept;
bool has_active_sim_thread() noexcept;
void request_process_quit() noexcept;
bool is_process_quit_requested() noexcept;
void clear_process_quit_requested() noexcept;
void signal_cancel_from_ui() noexcept;
bool consume_cancel_from_sim() noexcept;
void signal_key_interrupt_from_ui() noexcept;
bool consume_key_interrupt_from_sim() noexcept;
bool peek_key_interrupt_from_sim() noexcept;
void clear_cancel_and_interrupt_from_ui() noexcept;
void set_top_level_input_state( bool ready, bool driving ) noexcept;
bool is_top_level_input_ready() noexcept;
bool is_top_level_driving_mode() noexcept;
void pause_top_level_input_from_ui() noexcept;
bool push_gameplay_input_from_ui( QueuedGameplayInput input ) noexcept;
bool try_pop_gameplay_input_from_sim( QueuedGameplayInput &out ) noexcept;
bool wait_for_gameplay_input_from_sim(
    QueuedGameplayInput &out, std::chrono::milliseconds timeout );
bool gameplay_input_queue_empty() noexcept;
bool has_queued_hot_gameplay_input() noexcept;

template<typename Fn>
auto marshal_to_ui_if_on_sim( Fn &&fn ) -> decltype( fn() )
{
    using ReturnT = decltype( fn() );
    if( !on_sim_thread() ) {
        return fn();
    }
    if constexpr( std::is_void_v<ReturnT> ) {
        invoke_sync_on_ui_thread( [&]() {
            fn();
        } );
        return;
    } else {
        std::optional<ReturnT> result;
        invoke_sync_on_ui_thread( [&]() {
            result.emplace( fn() );
        } );
        return std::move( *result );
    }
}

class ScopedSimUiMarshaler
{
    public:
        explicit ScopedSimUiMarshaler( ISimUiMarshaler *marshaler ) noexcept;
        ~ScopedSimUiMarshaler() noexcept;

        ScopedSimUiMarshaler( const ScopedSimUiMarshaler & ) = delete;
        ScopedSimUiMarshaler &operator=( const ScopedSimUiMarshaler & ) = delete;

    private:
        ISimUiMarshaler *previous_ = nullptr;
};

} // namespace ccb::sim::session

#endif // CATA_SRC_SIM_SESSION_SIM_UI_MARSHAL_PORT_H
