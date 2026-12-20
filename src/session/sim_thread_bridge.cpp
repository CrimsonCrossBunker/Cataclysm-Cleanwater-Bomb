#include "session/sim_thread_bridge.h"

#include <utility>

namespace ccb::session
{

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

void SimThreadBridge::notify_ui_waiter_if_sleeping() noexcept
{
    ui_wake_flag_.store( true, std::memory_order_seq_cst );
    if( ui_sleeping_.load( std::memory_order_seq_cst ) ) {
        std::lock_guard<std::mutex> lock( ui_wake_mtx_ );
        ui_wake_cv_.notify_one();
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
    const bool was_busy = sim_busy_.exchange( false, std::memory_order_relaxed );
    sync_fn_ = &fn;
    sync_exception_ = nullptr;
    sync_done_.store( false, std::memory_order_relaxed );
    sync_pending_.store( true, std::memory_order_seq_cst );
    notify_ui_waiter_if_sleeping();

    {
        std::unique_lock<std::mutex> lock( sync_wait_mtx_ );
        sync_wait_cv_.wait( lock, [this]() {
            return sync_done_.load( std::memory_order_acquire );
        } );
    }

    sync_fn_ = nullptr;
    std::exception_ptr captured = std::move( sync_exception_ );
    sync_exception_ = nullptr;
    sim_busy_.store( was_busy, std::memory_order_relaxed );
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

    std::exception_ptr captured;
    if( sync_fn_ != nullptr && *sync_fn_ ) {
        try {
            ( *sync_fn_ )();
        } catch( ... ) {
            captured = std::current_exception();
        }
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
    const std::size_t drained = async_ring_.drain( []( std::function<void()> && task ) {
        if( task ) {
            task();
        }
    } );
    if( drained > 0 ) {
        async_ui_tasks_.fetch_add( drained, std::memory_order_relaxed );
    }
    return drained;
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

std::uint64_t SimThreadBridge::async_ui_tasks() const noexcept
{
    return async_ui_tasks_.load( std::memory_order_relaxed );
}

std::uint64_t SimThreadBridge::render_sim_mutex_waits() const noexcept
{
    return render_sim_mutex_waits_.load( std::memory_order_relaxed );
}

} // namespace ccb::session
