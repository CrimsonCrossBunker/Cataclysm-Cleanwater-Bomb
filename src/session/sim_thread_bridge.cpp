#include "session/sim_thread_bridge.h"

#include <cstdio>
#include <cstring>
#include <exception>
#include <type_traits>
#include <utility>

namespace ccb::session
{

namespace
{

std::uint64_t current_thread_token_u64() noexcept
{
    const std::thread::id id = std::this_thread::get_id();
    static_assert( sizeof( id ) <= sizeof( std::uint64_t ),
                   "std::thread::id exceeds 64-bit token" );
    static_assert( std::is_trivially_copyable_v<std::thread::id>,
                   "std::thread::id must be trivially copyable" );
    std::uint64_t bits = 0;
    std::memcpy( &bits, &id, sizeof( id ) );
    return bits != 0 ? bits : 1ULL;
}

} // namespace

void SimThreadBridge::bind_sim_thread_current() noexcept
{
    sim_thread_id_ = std::this_thread::get_id();
    sim_thread_bound_.store( true, std::memory_order_release );
}

bool SimThreadBridge::on_sim_thread() const noexcept
{
    return sim_thread_bound_.load( std::memory_order_acquire ) &&
           std::this_thread::get_id() == sim_thread_id_;
}

bool SimThreadBridge::on_sim_owner_thread() const noexcept
{
    if( on_sim_thread() ) {
        return true;
    }
    const std::uint64_t sync_tok = sync_ui_thread_token_.load( std::memory_order_acquire );
    return sync_tok != 0 && sync_tok == current_thread_token_u64();
}

bool SimThreadBridge::is_in_sim_ui_sync_call() const noexcept
{
    const std::uint64_t sync_tok = sync_ui_thread_token_.load( std::memory_order_acquire );
    return sync_tok != 0 && sync_tok == current_thread_token_u64();
}

void SimThreadBridge::set_loading_progress(
    const bool active, const int completed, const int total,
    const std::string_view label ) noexcept
{
    try {
        std::lock_guard<std::mutex> lock( loading_mtx_ );
        loading_completed_ = completed;
        loading_total_ = total;
        if( !active ) {
            loading_label_.clear();
            loading_active_.store( false, std::memory_order_release );
        } else {
            loading_label_.assign( label );
            loading_active_.store( true, std::memory_order_release );
        }
    } catch( ... ) {
        loading_active_.store( false, std::memory_order_release );
    }
    if( active ) {
        notify_ui_waiter_if_sleeping();
    }
}

ccb::sim::session::LoadingProgressSnapshot SimThreadBridge::read_loading_progress() const noexcept
{
    if( !loading_active_.load( std::memory_order_acquire ) ) {
        return {};
    }
    try {
        std::lock_guard<std::mutex> lock( loading_mtx_ );
        if( !loading_active_.load( std::memory_order_relaxed ) ) {
            return {};
        }
        return ccb::sim::session::LoadingProgressSnapshot{
            true, loading_completed_, loading_total_, loading_label_ };
    } catch( ... ) {
        return {};
    }
}

void SimThreadBridge::set_activity_progress(
    const ccb::sim::session::ActivityProgressSnapshot &snap ) noexcept
{
    try {
        std::lock_guard<std::mutex> lock( activity_progress_mtx_ );
        if( !snap.active ) {
            activity_progress_ = {};
            activity_progress_active_.store( false, std::memory_order_release );
        } else {
            activity_progress_ = snap;
            activity_progress_active_.store( true, std::memory_order_release );
        }
    } catch( ... ) {
        activity_progress_active_.store( false, std::memory_order_release );
    }
    if( snap.active ) {
        notify_ui_waiter_if_sleeping();
    }
}

ccb::sim::session::ActivityProgressSnapshot SimThreadBridge::read_activity_progress() const noexcept
{
    if( !activity_progress_active_.load( std::memory_order_acquire ) ) {
        return {};
    }
    try {
        std::lock_guard<std::mutex> lock( activity_progress_mtx_ );
        if( !activity_progress_active_.load( std::memory_order_relaxed ) ) {
            return {};
        }
        return activity_progress_;
    } catch( ... ) {
        return {};
    }
}

bool SimThreadBridge::is_activity_progress_active() const noexcept
{
    return activity_progress_active_.load( std::memory_order_acquire );
}

void SimThreadBridge::notify_ui_waiter_if_sleeping() noexcept
{
    ui_wake_flag_.store( true, std::memory_order_seq_cst );
    if( ui_sleeping_.load( std::memory_order_seq_cst ) ) {
        std::lock_guard<std::mutex> lock( ui_wake_mtx_ );
        ui_wake_cv_.notify_one();
    }
}

void SimThreadBridge::notify_sim_input_waiter_if_sleeping() noexcept
{
    sim_input_wake_flag_.store( true, std::memory_order_seq_cst );
    if( sim_input_sleeping_.load( std::memory_order_seq_cst ) ) {
        std::lock_guard<std::mutex> lock( sim_input_mtx_ );
        sim_input_cv_.notify_one();
    }
}

void SimThreadBridge::invoke_sync_on_ui_thread( std::function<void()> fn )
{
    if( !fn ) {
        return;
    }
    if( !on_sim_thread() ) {
        fn();
        return;
    }
    if( ui_aborted_.load( std::memory_order_acquire ) ) {
        throw ccb::sim::session::ProcessQuitRequested{};
    }
    top_level_input_ready_.store( false, std::memory_order_release );
    const bool was_busy = sim_busy_.exchange( false, std::memory_order_relaxed );
    sync_fn_ = &fn;
    sync_exception_ = nullptr;
    sync_done_.store( false, std::memory_order_relaxed );
    sync_pending_.store( true, std::memory_order_seq_cst );
    notify_ui_waiter_if_sleeping();

    {
        std::unique_lock<std::mutex> lock( sync_wait_mtx_ );
        sync_wait_cv_.wait( lock, [this]() {
            return sync_done_.load( std::memory_order_acquire ) ||
                   ui_aborted_.load( std::memory_order_acquire );
        } );
    }

    sync_fn_ = nullptr;
    std::exception_ptr captured = std::move( sync_exception_ );
    sync_exception_ = nullptr;
    sim_busy_.store( was_busy, std::memory_order_relaxed );
    if( ui_aborted_.load( std::memory_order_acquire ) ) {
        throw ccb::sim::session::ProcessQuitRequested{};
    }
    if( captured ) {
        std::rethrow_exception( captured );
    }
}

void SimThreadBridge::post_async_to_ui_thread( std::function<void()> fn )
{
    if( !fn ) {
        return;
    }
    if( !on_sim_thread() ) {
        fn();
        return;
    }
    if( !async_ring_.try_push( std::move( fn ) ) ) {
        // Ring temporarily full (e.g. massive burst of fast-forward audio cues):
        // drain synchronously at safe point so no callback is ever dropped.
        invoke_sync_on_ui_thread( [this, &fn]() {
            drain_async_ui_tasks();
            if( fn ) {
                fn();
                async_ui_tasks_.fetch_add( 1, std::memory_order_relaxed );
            }
        } );
        return;
    }
    notify_ui_waiter_if_sleeping();
}

void SimThreadBridge::request_viewport_invalidation() noexcept
{
    viewport_invalidation_seq_.fetch_add( 1, std::memory_order_release );
    notify_ui_waiter_if_sleeping();
}

void SimThreadBridge::begin_modal_ui_session() noexcept
{
    modal_ui_session_depth_.fetch_add( 1, std::memory_order_acq_rel );
}

void SimThreadBridge::end_modal_ui_session() noexcept
{
    const int prev = modal_ui_session_depth_.fetch_sub( 1, std::memory_order_acq_rel );
    if( prev <= 1 ) {
        if( prev < 1 ) {
            modal_ui_session_depth_.store( 0, std::memory_order_release );
        }
        notify_ui_waiter_if_sleeping();
    }
}

bool SimThreadBridge::is_modal_ui_session_active() const noexcept
{
    return modal_ui_session_depth_.load( std::memory_order_acquire ) > 0;
}

void SimThreadBridge::signal_cancel_from_ui() noexcept
{
    cancel_requested_.store( true, std::memory_order_release );
}

void SimThreadBridge::request_snapshot_refresh_from_ui() noexcept
{
    snapshot_refresh_requested_.store( true, std::memory_order_release );
    notify_sim_input_waiter_if_sleeping();
}

bool SimThreadBridge::consume_snapshot_refresh_from_sim() noexcept
{
    return snapshot_refresh_requested_.exchange( false, std::memory_order_acq_rel );
}

void SimThreadBridge::request_quit_from_ui() noexcept
{
    quit_requested_.store( true, std::memory_order_release );
    cancel_requested_.store( true, std::memory_order_release );
    notify_sim_input_waiter_if_sleeping();
}

void SimThreadBridge::abort_ui_loop_from_ui() noexcept
{
    ui_aborted_.store( true, std::memory_order_release );
    quit_requested_.store( true, std::memory_order_release );
    cancel_requested_.store( true, std::memory_order_release );
    sync_pending_.store( false, std::memory_order_release );
    {
        std::lock_guard<std::mutex> lock( sync_wait_mtx_ );
        sync_done_.store( true, std::memory_order_release );
    }
    sync_wait_cv_.notify_all();
    notify_sim_input_waiter_if_sleeping();
}

bool SimThreadBridge::consume_cancel_from_sim() noexcept
{
    return cancel_requested_.exchange( false, std::memory_order_acq_rel );
}

void SimThreadBridge::signal_key_interrupt_from_ui() noexcept
{
    key_interrupt_requested_.store( true, std::memory_order_release );
}

bool SimThreadBridge::consume_key_interrupt_from_sim() noexcept
{
    return key_interrupt_requested_.exchange( false, std::memory_order_acq_rel );
}

bool SimThreadBridge::peek_key_interrupt_from_sim() const noexcept
{
    return key_interrupt_requested_.load( std::memory_order_acquire );
}

void SimThreadBridge::clear_cancel_and_interrupt_from_ui() noexcept
{
    cancel_requested_.store( false, std::memory_order_release );
    key_interrupt_requested_.store( false, std::memory_order_release );
}

void SimThreadBridge::set_top_level_input_state( const bool ready, const bool driving ) noexcept
{
    mouse_move_epoch_.fetch_add( 1, std::memory_order_acq_rel );
    top_level_driving_mode_.store( driving, std::memory_order_release );
    const bool was_ready = top_level_input_ready_.exchange( ready, std::memory_order_release );
    if( ready && !was_ready ) {
        notify_ui_waiter_if_sleeping();
    }
}

bool SimThreadBridge::is_top_level_input_ready() const noexcept
{
    return top_level_input_ready_.load( std::memory_order_acquire );
}

bool SimThreadBridge::is_top_level_driving_mode() const noexcept
{
    return top_level_driving_mode_.load( std::memory_order_acquire );
}

void SimThreadBridge::pause_top_level_input_from_ui() noexcept
{
    mouse_move_epoch_.fetch_add( 1, std::memory_order_acq_rel );
    top_level_input_ready_.store( false, std::memory_order_release );
}

bool SimThreadBridge::pop_gameplay_input_internal(
    ccb::sim::session::QueuedGameplayInput &out ) noexcept
{
    if( !gameplay_input_ring_.try_pop( out ) ) {
        return false;
    }
    if( !out.requires_ui_sync ) {
        queued_hot_inputs_.fetch_sub( 1, std::memory_order_acq_rel );
    }
    return true;
}

bool SimThreadBridge::push_gameplay_input_from_ui(
    ccb::sim::session::QueuedGameplayInput input ) noexcept
{
    const std::uint64_t epoch = mouse_move_epoch_.load( std::memory_order_acquire );
    if( epoch != last_mouse_move_epoch_ ) {
        has_last_mouse_move_ = false;
        last_mouse_move_epoch_ = epoch;
    }
    if( input.action == "MOUSE_MOVE" ) {
        if( has_last_mouse_move_ && input.mouse_x == last_mouse_move_x_ &&
            input.mouse_y == last_mouse_move_y_ ) {
            return true;
        }
    }
    const bool is_hot = !input.requires_ui_sync;
    if( is_hot && input.is_repeat && has_queued_hot_gameplay_input() ) {
        return true; // Coalesce held repeats to prevent post-shift burst drain.
    }
    if( is_hot ) {
        queued_hot_inputs_.fetch_add( 1, std::memory_order_acq_rel );
    }
    const bool is_mouse_move = ( input.action == "MOUSE_MOVE" );
    const int move_x = input.mouse_x;
    const int move_y = input.mouse_y;
    if( !gameplay_input_ring_.try_push( std::move( input ) ) ) {
        if( is_hot ) {
            queued_hot_inputs_.fetch_sub( 1, std::memory_order_acq_rel );
        }
        return false;
    }
    if( is_mouse_move ) {
        has_last_mouse_move_ = true;
        last_mouse_move_x_ = move_x;
        last_mouse_move_y_ = move_y;
    } else {
        has_last_mouse_move_ = false;
    }
    top_level_inputs_queued_.fetch_add( 1, std::memory_order_relaxed );
    notify_sim_input_waiter_if_sleeping();
    return true;
}

bool SimThreadBridge::try_pop_gameplay_input_from_sim(
    ccb::sim::session::QueuedGameplayInput &out ) noexcept
{
    return pop_gameplay_input_internal( out );
}

bool SimThreadBridge::wait_for_gameplay_input_from_sim(
    ccb::sim::session::QueuedGameplayInput &out, const std::chrono::milliseconds timeout )
{
    if( pop_gameplay_input_internal( out ) ) {
        return true;
    }
    if( timeout.count() <= 0 ) {
        return false;
    }
    const bool was_busy = sim_busy_.exchange( false, std::memory_order_relaxed );
    const auto deadline = std::chrono::steady_clock::now() + timeout;
    bool got_input = false;
    while( true ) {
        if( pop_gameplay_input_internal( out ) ) {
            got_input = true;
            break;
        }
        if( std::chrono::steady_clock::now() >= deadline ||
            snapshot_refresh_requested_.load( std::memory_order_acquire ) ||
            sim_finished_.load( std::memory_order_acquire ) ||
            quit_requested_.load( std::memory_order_acquire ) ) {
            break;
        }
        sim_input_sleeping_.store( true, std::memory_order_seq_cst );
        if( sim_input_wake_flag_.exchange( false, std::memory_order_seq_cst ) ||
            snapshot_refresh_requested_.load( std::memory_order_seq_cst ) ||
            !gameplay_input_ring_.empty() ||
            sim_finished_.load( std::memory_order_seq_cst ) ||
            quit_requested_.load( std::memory_order_seq_cst ) ) {
            sim_input_sleeping_.store( false, std::memory_order_release );
            continue;
        }
        {
            std::unique_lock<std::mutex> lock( sim_input_mtx_ );
            sim_input_cv_.wait_until( lock, deadline, [this]() {
                return sim_input_wake_flag_.load( std::memory_order_acquire ) ||
                       snapshot_refresh_requested_.load( std::memory_order_acquire ) ||
                       !gameplay_input_ring_.empty() ||
                       sim_finished_.load( std::memory_order_acquire ) ||
                       quit_requested_.load( std::memory_order_acquire );
            } );
        }
        sim_input_sleeping_.store( false, std::memory_order_release );
        sim_input_wake_flag_.store( false, std::memory_order_relaxed );
    }
    sim_busy_.store( was_busy, std::memory_order_relaxed );
    return got_input;
}

bool SimThreadBridge::gameplay_input_queue_empty() const noexcept
{
    return gameplay_input_ring_.empty();
}

bool SimThreadBridge::has_queued_hot_gameplay_input() const noexcept
{
    return queued_hot_inputs_.load( std::memory_order_acquire ) > 0 &&
           !gameplay_input_ring_.empty();
}

bool SimThreadBridge::has_pending_sync_ui_request() const noexcept
{
    return sync_pending_.load( std::memory_order_acquire );
}

bool SimThreadBridge::try_service_sync_ui_request()
{
    if( !sync_pending_.load( std::memory_order_acquire ) ) {
        return false;
    }
    // Drain any async UI updates queued before this sync call so ordering matches
    // single-threaded execution (e.g., title/sound updates before a modal prompt).
    drain_async_ui_tasks();

    const auto sync_t0 = std::chrono::steady_clock::now();
    std::exception_ptr captured;
    sync_ui_thread_token_.store( current_thread_token_u64(), std::memory_order_release );
    if( sync_fn_ != nullptr && *sync_fn_ ) {
        try {
            ( *sync_fn_ )();
        } catch( ... ) {
            captured = std::current_exception();
        }
    }
    sync_ui_thread_token_.store( 0, std::memory_order_release );
    const std::uint64_t sync_us = static_cast<std::uint64_t>(
                                      std::chrono::duration_cast<std::chrono::microseconds>(
                                          std::chrono::steady_clock::now() - sync_t0 ).count() );
    ui_sync_call_total_us_.fetch_add( sync_us, std::memory_order_relaxed );
    std::uint64_t prev_max = ui_sync_call_max_us_.load( std::memory_order_relaxed );
    while( sync_us > prev_max &&
           !ui_sync_call_max_us_.compare_exchange_weak(
               prev_max, sync_us, std::memory_order_relaxed ) ) {
    }
    sync_exception_ = std::move( captured );
    sync_ui_calls_.fetch_add( 1, std::memory_order_relaxed );
    sync_pending_.store( false, std::memory_order_release );
    {
        std::lock_guard<std::mutex> lock( sync_wait_mtx_ );
        sync_done_.store( true, std::memory_order_release );
    }
    sync_wait_cv_.notify_one();
    return true;
}

std::size_t SimThreadBridge::drain_async_ui_tasks()
{
    const std::size_t drained = async_ring_.drain( []( std::function<void()> &&task ) {
        if( !task ) {
            return;
        }
        try {
            task();
        } catch( const ccb::sim::session::ProcessQuitRequested & ) {
            throw;
        } catch( const std::exception &err ) {
            std::fprintf( stderr, "Async UI task failed: %s\n", err.what() );
        } catch( ... ) {
            std::fprintf( stderr, "Async UI task failed with unknown exception\n" );
        }
    } );
    if( drained > 0 ) {
        async_ui_tasks_.fetch_add( drained, std::memory_order_relaxed );
    }
    return drained;
}

std::uint64_t SimThreadBridge::viewport_invalidation_seq() const noexcept
{
    return viewport_invalidation_seq_.load( std::memory_order_acquire );
}

bool SimThreadBridge::consume_viewport_invalidation( std::uint64_t &seen_seq ) const noexcept
{
    const std::uint64_t cur = viewport_invalidation_seq_.load( std::memory_order_acquire );
    if( cur != seen_seq ) {
        seen_seq = cur;
        return true;
    }
    return false;
}

bool SimThreadBridge::has_pending_ui_work() const noexcept
{
    return sync_pending_.load( std::memory_order_acquire ) ||
           ui_wake_flag_.load( std::memory_order_acquire ) ||
           sim_finished_.load( std::memory_order_acquire );
}

void SimThreadBridge::wait_for_ui_work_until( const std::chrono::steady_clock::time_point deadline )
{
    if( ui_wake_flag_.exchange( false, std::memory_order_acq_rel ) ||
        sync_pending_.load( std::memory_order_acquire ) ||
        sim_finished_.load( std::memory_order_acquire ) ) {
        return;
    }
    const auto now = std::chrono::steady_clock::now();
    if( now >= deadline ) {
        return;
    }
    ui_sleeping_.store( true, std::memory_order_seq_cst );
    if( ui_wake_flag_.exchange( false, std::memory_order_seq_cst ) ||
        sync_pending_.load( std::memory_order_seq_cst ) ||
        sim_finished_.load( std::memory_order_seq_cst ) ) {
        ui_sleeping_.store( false, std::memory_order_release );
        return;
    }
    {
        std::unique_lock<std::mutex> lock( ui_wake_mtx_ );
        ui_wake_cv_.wait_until( lock, deadline, [this]() {
            return ui_wake_flag_.load( std::memory_order_acquire ) ||
                   sync_pending_.load( std::memory_order_acquire ) ||
                   sim_finished_.load( std::memory_order_acquire );
        } );
    }
    ui_sleeping_.store( false, std::memory_order_release );
    ui_wake_flag_.store( false, std::memory_order_relaxed );
}

void SimThreadBridge::mark_sim_busy( const bool busy ) noexcept
{
    sim_busy_.store( busy, std::memory_order_relaxed );
}

bool SimThreadBridge::is_sim_busy() const noexcept
{
    return sim_busy_.load( std::memory_order_relaxed );
}

void SimThreadBridge::mark_sim_finished() noexcept
{
    sim_busy_.store( false, std::memory_order_relaxed );
    sim_finished_.store( true, std::memory_order_seq_cst );
    notify_ui_waiter_if_sleeping();
}

bool SimThreadBridge::is_sim_finished() const noexcept
{
    return sim_finished_.load( std::memory_order_acquire );
}

void SimThreadBridge::record_ui_frame_rendered() noexcept
{
    ui_frames_total_.fetch_add( 1, std::memory_order_relaxed );
    if( sim_busy_.load( std::memory_order_relaxed ) ) {
        ui_frames_while_sim_busy_.fetch_add( 1, std::memory_order_relaxed );
    }
}

std::uint64_t SimThreadBridge::ui_frames_total() const noexcept
{
    return ui_frames_total_.load( std::memory_order_relaxed );
}

std::uint64_t SimThreadBridge::ui_frames_while_sim_busy() const noexcept
{
    return ui_frames_while_sim_busy_.load( std::memory_order_relaxed );
}

std::uint64_t SimThreadBridge::sync_ui_calls() const noexcept
{
    return sync_ui_calls_.load( std::memory_order_relaxed );
}

std::uint64_t SimThreadBridge::ui_sync_call_total_us() const noexcept
{
    return ui_sync_call_total_us_.load( std::memory_order_relaxed );
}

std::uint64_t SimThreadBridge::ui_sync_call_max_us() const noexcept
{
    return ui_sync_call_max_us_.load( std::memory_order_relaxed );
}

std::uint64_t SimThreadBridge::async_ui_tasks() const noexcept
{
    return async_ui_tasks_.load( std::memory_order_relaxed );
}

std::uint64_t SimThreadBridge::top_level_inputs_queued() const noexcept
{
    return top_level_inputs_queued_.load( std::memory_order_relaxed );
}

} // namespace ccb::session
