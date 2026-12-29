#include "sim/session/sim_ui_marshal_port.h"

#include <atomic>
#include <utility>

namespace ccb::sim::session
{

namespace
{

std::atomic<ISimUiMarshaler *> g_sim_ui_marshaler{ nullptr };
std::atomic<bool> g_process_quit_requested{ false };
std::atomic<bool> g_fallback_loading_active{ false };
int g_fallback_loading_completed = 0;
int g_fallback_loading_total = 0;
std::string g_fallback_loading_label;

} // namespace

ISimUiMarshaler *current_sim_ui_marshaler() noexcept
{
    return g_sim_ui_marshaler.load( std::memory_order_acquire );
}

void set_sim_ui_marshaler( ISimUiMarshaler *const marshaler ) noexcept
{
    g_sim_ui_marshaler.store( marshaler, std::memory_order_release );
}

bool on_sim_thread() noexcept
{
    ISimUiMarshaler *const m = current_sim_ui_marshaler();
    return m != nullptr && m->on_sim_thread();
}

bool on_sim_owner_thread() noexcept
{
    ISimUiMarshaler *const m = current_sim_ui_marshaler();
    return m != nullptr && m->on_sim_owner_thread();
}

bool is_in_sim_ui_sync_call() noexcept
{
    ISimUiMarshaler *const m = current_sim_ui_marshaler();
    return m != nullptr && m->is_in_sim_ui_sync_call();
}

void set_loading_progress( const bool active, const int completed, const int total,
                           const std::string_view label ) noexcept
{
    if( ISimUiMarshaler *const m = current_sim_ui_marshaler() ) {
        m->set_loading_progress( active, completed, total, label );
        return;
    }
    try {
        g_fallback_loading_active.store( false, std::memory_order_release );
        g_fallback_loading_completed = completed;
        g_fallback_loading_total = total;
        if( !active ) {
            g_fallback_loading_label.clear();
        } else {
            g_fallback_loading_label.assign( label );
            g_fallback_loading_active.store( true, std::memory_order_release );
        }
    } catch( ... ) {
        g_fallback_loading_active.store( false, std::memory_order_release );
    }
}

void update_loading_progress_if_active( const int completed, const int total ) noexcept
{
    const LoadingProgressSnapshot cur = read_loading_progress();
    if( !cur.active ) {
        return;
    }
    set_loading_progress( true, completed, total, cur.label );
}

LoadingProgressSnapshot read_loading_progress() noexcept
{
    if( ISimUiMarshaler *const m = current_sim_ui_marshaler() ) {
        return m->read_loading_progress();
    }
    if( !g_fallback_loading_active.load( std::memory_order_acquire ) ) {
        return {};
    }
    try {
        return LoadingProgressSnapshot{ true, g_fallback_loading_completed,
                                        g_fallback_loading_total, g_fallback_loading_label };
    } catch( ... ) {
        return {};
    }
}

void set_activity_progress( const ActivityProgressSnapshot &snap ) noexcept
{
    if( ISimUiMarshaler *const m = current_sim_ui_marshaler() ) {
        m->set_activity_progress( snap );
    }
}

void clear_activity_progress() noexcept
{
    if( ISimUiMarshaler *const m = current_sim_ui_marshaler() ) {
        m->set_activity_progress( ActivityProgressSnapshot{} );
    }
}

ActivityProgressSnapshot read_activity_progress() noexcept
{
    if( ISimUiMarshaler *const m = current_sim_ui_marshaler() ) {
        return m->read_activity_progress();
    }
    return {};
}

bool is_activity_progress_active() noexcept
{
    ISimUiMarshaler *const m = current_sim_ui_marshaler();
    return m != nullptr && m->is_activity_progress_active();
}

ScopedLoadingProgress::ScopedLoadingProgress(
    const std::string_view label, const int completed, const int total ) noexcept
    : active_( true )
{
    set_loading_progress( true, completed, total, label );
}

ScopedLoadingProgress::~ScopedLoadingProgress() noexcept
{
    if( active_ ) {
        set_loading_progress( false, 0, 0, {} );
    }
}

void ScopedLoadingProgress::update( const int completed, const int total ) noexcept
{
    update_loading_progress_if_active( completed, total );
}

void ScopedLoadingProgress::update( const int completed, const int total,
                                    const std::string_view label ) noexcept
{
    set_loading_progress( true, completed, total, label );
}

void begin_modal_ui_session() noexcept
{
    if( ISimUiMarshaler *const m = current_sim_ui_marshaler() ) {
        m->begin_modal_ui_session();
    }
}

void end_modal_ui_session() noexcept
{
    if( ISimUiMarshaler *const m = current_sim_ui_marshaler() ) {
        m->end_modal_ui_session();
    }
}

bool is_modal_ui_session_active() noexcept
{
    ISimUiMarshaler *const m = current_sim_ui_marshaler();
    return m != nullptr && m->is_modal_ui_session_active();
}

ScopedModalUiSession::ScopedModalUiSession() noexcept
{
    begin_modal_ui_session();
}

ScopedModalUiSession::~ScopedModalUiSession() noexcept
{
    end_modal_ui_session();
}

void invoke_sync_on_ui_thread( std::function<void()> fn )
{
    if( !fn ) {
        return;
    }
    ISimUiMarshaler *const m = current_sim_ui_marshaler();
    if( m != nullptr && m->on_sim_thread() ) {
        m->invoke_sync_on_ui_thread( std::move( fn ) );
        return;
    }
    fn();
}

void post_async_to_ui_thread( std::function<void()> fn )
{
    if( !fn ) {
        return;
    }
    ISimUiMarshaler *const m = current_sim_ui_marshaler();
    if( m != nullptr && m->on_sim_thread() ) {
        m->post_async_to_ui_thread( std::move( fn ) );
        return;
    }
    fn();
}

void request_viewport_invalidation_from_sim() noexcept
{
    ISimUiMarshaler *const m = current_sim_ui_marshaler();
    if( m != nullptr && m->on_sim_thread() ) {
        m->request_viewport_invalidation();
    }
}

bool has_active_sim_thread() noexcept
{
    return current_sim_ui_marshaler() != nullptr;
}

void request_process_quit() noexcept
{
    g_process_quit_requested.store( true, std::memory_order_release );
    if( ISimUiMarshaler *const m = current_sim_ui_marshaler() ) {
        m->request_quit_from_ui();
    }
}

bool is_process_quit_requested() noexcept
{
    return g_process_quit_requested.load( std::memory_order_acquire );
}

void clear_process_quit_requested() noexcept
{
    g_process_quit_requested.store( false, std::memory_order_release );
}

void signal_cancel_from_ui() noexcept
{
    if( ISimUiMarshaler *const m = current_sim_ui_marshaler() ) {
        m->signal_cancel_from_ui();
    }
}

bool consume_cancel_from_sim() noexcept
{
    ISimUiMarshaler *const m = current_sim_ui_marshaler();
    return m != nullptr && m->consume_cancel_from_sim();
}

void signal_key_interrupt_from_ui() noexcept
{
    if( ISimUiMarshaler *const m = current_sim_ui_marshaler() ) {
        m->signal_key_interrupt_from_ui();
    }
}

bool consume_key_interrupt_from_sim() noexcept
{
    ISimUiMarshaler *const m = current_sim_ui_marshaler();
    return m != nullptr && m->consume_key_interrupt_from_sim();
}

bool peek_key_interrupt_from_sim() noexcept
{
    ISimUiMarshaler *const m = current_sim_ui_marshaler();
    return m != nullptr && m->peek_key_interrupt_from_sim();
}

void clear_cancel_and_interrupt_from_ui() noexcept
{
    if( ISimUiMarshaler *const m = current_sim_ui_marshaler() ) {
        m->clear_cancel_and_interrupt_from_ui();
    }
}

void set_top_level_input_state( const bool ready, const bool driving ) noexcept
{
    if( ISimUiMarshaler *const m = current_sim_ui_marshaler() ) {
        m->set_top_level_input_state( ready, driving );
    }
}

bool is_top_level_input_ready() noexcept
{
    ISimUiMarshaler *const m = current_sim_ui_marshaler();
    return m != nullptr && m->is_top_level_input_ready();
}

bool is_top_level_driving_mode() noexcept
{
    ISimUiMarshaler *const m = current_sim_ui_marshaler();
    return m != nullptr && m->is_top_level_driving_mode();
}

void pause_top_level_input_from_ui() noexcept
{
    if( ISimUiMarshaler *const m = current_sim_ui_marshaler() ) {
        m->pause_top_level_input_from_ui();
    }
}

bool push_gameplay_input_from_ui( QueuedGameplayInput input ) noexcept
{
    ISimUiMarshaler *const m = current_sim_ui_marshaler();
    return m != nullptr && m->push_gameplay_input_from_ui( std::move( input ) );
}

bool try_pop_gameplay_input_from_sim( QueuedGameplayInput &out ) noexcept
{
    ISimUiMarshaler *const m = current_sim_ui_marshaler();
    return m != nullptr && m->try_pop_gameplay_input_from_sim( out );
}

bool wait_for_gameplay_input_from_sim(
    QueuedGameplayInput &out, const std::chrono::milliseconds timeout )
{
    ISimUiMarshaler *const m = current_sim_ui_marshaler();
    return m != nullptr && m->wait_for_gameplay_input_from_sim( out, timeout );
}

bool gameplay_input_queue_empty() noexcept
{
    ISimUiMarshaler *const m = current_sim_ui_marshaler();
    return m == nullptr || m->gameplay_input_queue_empty();
}

void request_snapshot_refresh_from_ui() noexcept
{
    if( ISimUiMarshaler *const m = current_sim_ui_marshaler() ) {
        m->request_snapshot_refresh_from_ui();
    }
}

bool consume_snapshot_refresh_from_sim() noexcept
{
    ISimUiMarshaler *const m = current_sim_ui_marshaler();
    return m != nullptr && m->consume_snapshot_refresh_from_sim();
}

bool has_queued_hot_gameplay_input() noexcept
{
    ISimUiMarshaler *const m = current_sim_ui_marshaler();
    return m != nullptr && m->has_queued_hot_gameplay_input();
}

ScopedSimUiMarshaler::ScopedSimUiMarshaler( ISimUiMarshaler *const marshaler ) noexcept
    : previous_( g_sim_ui_marshaler.exchange( marshaler, std::memory_order_acq_rel ) )
{
}

ScopedSimUiMarshaler::~ScopedSimUiMarshaler() noexcept
{
    g_sim_ui_marshaler.store( previous_, std::memory_order_release );
}

} // namespace ccb::sim::session
