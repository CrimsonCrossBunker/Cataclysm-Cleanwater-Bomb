#include "sim/session/sim_ui_marshal_port.h"

#include <atomic>
#include <utility>

namespace ccb::sim::session
{

namespace
{

std::atomic<ISimUiMarshaler *> g_sim_ui_marshaler{ nullptr };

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

ScopedSimUiMarshaler::ScopedSimUiMarshaler( ISimUiMarshaler *const marshaler ) noexcept
    : previous_( g_sim_ui_marshaler.exchange( marshaler, std::memory_order_acq_rel ) )
{
}

ScopedSimUiMarshaler::~ScopedSimUiMarshaler() noexcept
{
    g_sim_ui_marshaler.store( previous_, std::memory_order_release );
}

} // namespace ccb::sim::session
