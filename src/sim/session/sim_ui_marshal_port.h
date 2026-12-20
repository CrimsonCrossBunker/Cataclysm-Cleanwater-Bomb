#pragma once
#ifndef CATA_SRC_SIM_SESSION_SIM_UI_MARSHAL_PORT_H
#define CATA_SRC_SIM_SESSION_SIM_UI_MARSHAL_PORT_H

#include <functional>
#include <optional>
#include <type_traits>
#include <utility>

namespace ccb::sim::session
{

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
        virtual void invoke_sync_on_ui_thread( std::function<void()> fn ) = 0;
        virtual void post_async_to_ui_thread( std::function<void()> fn ) = 0;
        virtual void request_viewport_invalidation() noexcept = 0;
};

ISimUiMarshaler *current_sim_ui_marshaler() noexcept;
void set_sim_ui_marshaler( ISimUiMarshaler *marshaler ) noexcept;

bool on_sim_thread() noexcept;
void invoke_sync_on_ui_thread( std::function<void()> fn );
void post_async_to_ui_thread( std::function<void()> fn );
void request_viewport_invalidation_from_sim() noexcept;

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
