#include "session/async_save_internal.h"
#include "session/async_save_writer_test_hooks.h"

#include <algorithm>
#include <array>
#include <exception>
#include <utility>

#include "domains/systems/zzip.h"

namespace ccb::session::async_save_detail
{
namespace
{

void invoke_callbacks( std::vector<std::function<void()>> &callbacks ) noexcept
{
    for( std::function<void()> &cb : callbacks ) {
        if( cb ) {
            try {
                cb();
            } catch( ... ) {
                // Drain notifications are best-effort cleanups (e.g. prefetch unblock).
            }
        }
    }
}

} // namespace

void async_save_writer_impl::pause_for_test()
{
    std::unique_lock<std::mutex> lock( mutex_ );
    ++test_pause_count_;
    cv_.notify_all();
    if( worker_started_ ) {
        worker_idle_cv_.wait( lock, [this]() {
            return !worker_started_ || worker_idle_;
        } );
    }
}

void async_save_writer_impl::resume_for_test()
{
    std::scoped_lock<std::mutex> lock( mutex_ );
    if( test_pause_count_ > 0 ) {
        --test_pause_count_;
    }
    cv_.notify_all();
}

void async_save_writer_impl::set_failure_injector(
    std::function<std::string( const std::filesystem::path & )> injector )
{
    std::scoped_lock<std::mutex> lock( mutex_ );
    hooks_.inject_failure = std::move( injector );
}

void async_save_writer_impl::set_before_rename_hook(
    std::function<void( const std::filesystem::path &, const std::filesystem::path & )> hook )
{
    std::scoped_lock<std::mutex> lock( mutex_ );
    hooks_.before_rename = std::move( hook );
}

void async_save_writer_impl::shutdown() noexcept
{
    std::thread to_join;
    std::vector<std::function<void()>> leftover_callbacks;
    {
        std::scoped_lock<std::mutex> lock( mutex_ );
        if( !worker_started_ ) {
            return;
        }
        stopping_ = true;
        test_pause_count_ = 0;
        cv_.notify_all();
        to_join = std::move( worker_ );
        worker_started_ = false;
        worker_id_ = std::thread::id();
    }
    if( to_join.joinable() ) {
        to_join.join();
    }
    {
        std::scoped_lock<std::mutex> lock( mutex_ );
        for( auto &[pkey, state] : path_states_ ) {
            for( std::function<void()> &cb : state.on_drained ) {
                leftover_callbacks.push_back( std::move( cb ) );
            }
        }
        path_states_.clear();
        pending_entries_.clear();
        failed_tasks_.clear();
        failed_entries_.clear();
        pending_bytes_ = 0;
        in_flight_ops_ = 0;
    }
    invoke_callbacks( leftover_callbacks );
}

void async_save_writer_impl::pop_next_task_locked(
    queued_task &work,
    std::vector<std::pair<std::string, std::uint64_t>> &batch_gens,
    std::size_t &work_bytes,
    io_test_hooks &hooks_copy )
{
    work = std::move( queue_.front() );
    queue_.pop_front();
    hooks_copy = hooks_;
    path_activity &pstate = path_states_[work.path_key];
    if( pstate.queued > 0 ) {
        --pstate.queued;
    }
    ++pstate.in_flight;
    ++in_flight_ops_;

    const auto pend_it = pending_entries_.find( work.path_key );
    if( !is_archive_batch_kind( work.kind ) ) {
        work_bytes = work.file_bytes;
        std::uint64_t gen = 0;
        if( pend_it != pending_entries_.end() ) {
            const auto eit = pend_it->second.find( std::string() );
            if( eit != pend_it->second.end() ) {
                gen = eit->second.generation;
            }
        }
        batch_gens.emplace_back( std::string(), gen );
        return;
    }
    batch_gens.reserve( work.zzip_ops.size() );
    for( const zzip_queued_entry &op : work.zzip_ops ) {
        work_bytes += op.bytes;
        std::uint64_t gen = 0;
        if( pend_it != pending_entries_.end() ) {
            const auto eit = pend_it->second.find( op.entry_key );
            if( eit != pend_it->second.end() ) {
                gen = eit->second.generation;
            }
        }
        batch_gens.emplace_back( op.entry_key, gen );
    }
}

bool async_save_writer_impl::execute_queued_task( const queued_task &work,
        zzip_rw_context &rw_ctx, const io_test_hooks &hooks, std::string &error_msg )
{
    try {
        if( work.kind == queued_task::kind_t::file_write ) {
            const std::string &bytes = work.file_payload ? *work.file_payload : std::string();
            return write_raw_file_atomic( work.target_path, bytes, work.atomic, hooks, error_msg );
        }
        if( work.kind == queued_task::kind_t::file_delete ) {
            return delete_raw_file( work.target_path, hooks, error_msg );
        }
        if( work.kind == queued_task::kind_t::zzip_stack_batch ) {
            return execute_zzip_stack_batch( work, rw_ctx, hooks, error_msg );
        }
        return execute_zzip_batch_atomic( work, rw_ctx, hooks, error_msg );
    } catch( const std::exception &err ) {
        error_msg = err.what();
    } catch( ... ) {
        error_msg = "Unknown exception while executing async save batch";
    }
    return false;
}

void async_save_writer_impl::record_succeeded_batch_locked(
    const std::string &pkey,
    const std::vector<std::pair<std::string, std::uint64_t>> &batch_gens )
{
    ++completed_batches_;
    const auto pend_it = pending_entries_.find( pkey );
    auto fail_it = failed_entries_.find( pkey );
    for( const auto &[ekey, expected_gen] : batch_gens ) {
        if( pend_it != pending_entries_.end() ) {
            const auto eit = pend_it->second.find( ekey );
            if( eit != pend_it->second.end() && eit->second.generation == expected_gen ) {
                pend_it->second.erase( eit );
            }
        }
        if( fail_it != failed_entries_.end() ) {
            fail_it->second.erase( ekey );
        }
        // Clear any stale parked retry entry so a subsequent flush() cannot
        // overwrite this newer successful write with an older failed payload.
        supersede_failed_entry_locked( pkey, ekey );
    }
    if( pend_it != pending_entries_.end() && pend_it->second.empty() ) {
        pending_entries_.erase( pend_it );
    }
    if( fail_it != failed_entries_.end() && fail_it->second.empty() ) {
        failed_entries_.erase( fail_it );
        path_errors_.erase( pkey );
    }
    if( failed_entries_.empty() && path_errors_.empty() ) {
        unacked_failure_ = false;
        error_latched_ = false;
    }
}

void async_save_writer_impl::record_failed_batch_locked(
    queued_task &work, const std::string &pkey,
    const std::vector<std::pair<std::string, std::uint64_t>> &batch_gens,
    const std::string &error_msg )
{
    ++failed_ops_;
    const auto pend_it = pending_entries_.find( pkey );
    if( pend_it == pending_entries_.end() ) {
        return;
    }
    std::unordered_set<std::string> current_failed_keys;
    for( const auto &[ekey, expected_gen] : batch_gens ) {
        const auto eit = pend_it->second.find( ekey );
        if( eit != pend_it->second.end() && eit->second.generation == expected_gen ) {
            eit->second.failed = true;
            current_failed_keys.insert( ekey );
        }
    }
    if( current_failed_keys.empty() ) {
        return;
    }
    last_error_ = error_msg;
    error_latched_ = true;
    unacked_failure_ = true;
    path_errors_[pkey] = error_msg;
    auto &fset = failed_entries_[pkey];
    for( const std::string &ekey : current_failed_keys ) {
        fset.insert( ekey );
    }
    if( is_archive_batch_kind( work.kind ) ) {
        // Drop superseded ops before parking so flush() only retries
        // entries that are still the latest generation.
        std::vector<zzip_queued_entry> live_ops;
        live_ops.reserve( current_failed_keys.size() );
        work.zzip_entry_index.clear();
        for( zzip_queued_entry &op : work.zzip_ops ) {
            if( current_failed_keys.count( op.entry_key ) > 0 ) {
                work.zzip_entry_index.emplace( op.entry_key, live_ops.size() );
                live_ops.push_back( std::move( op ) );
            }
        }
        work.zzip_ops = std::move( live_ops );
    }
    park_failed_task_locked( std::move( work ) );
}

void async_save_writer_impl::complete_task_and_notify(
    queued_task &work,
    const std::vector<std::pair<std::string, std::uint64_t>> &batch_gens,
    const std::size_t work_bytes, const bool ok, const std::string &error_msg ) noexcept
{
    std::vector<std::function<void()>> drained_callbacks;
    const std::string pkey = work.path_key;
    int retry_attempt = 0;
    try {
        bool will_retry = false;
        {
            std::scoped_lock<std::mutex> lock( mutex_ );
            pending_bytes_ -= std::min( pending_bytes_, work_bytes );
            if( ok ) {
                record_succeeded_batch_locked( pkey, batch_gens );
            } else if( !stopping_ && work.retry_count < kMaxAutoRetries ) {
                will_retry = true;
                retry_attempt = ++work.retry_count;
                pending_bytes_ += work_bytes;
                queue_.push_front( std::move( work ) );
                ++path_states_[pkey].queued;
            } else {
                record_failed_batch_locked( work, pkey, batch_gens, error_msg );
            }

            const auto pstate_it = path_states_.find( pkey );
            if( !will_retry && pstate_it != path_states_.end() &&
                pstate_it->second.queued == 0 && pstate_it->second.in_flight == 1 ) {
                drained_callbacks = std::move( pstate_it->second.on_drained );
            }
        }
        if( will_retry ) {
            std::unique_lock<std::mutex> lock( mutex_ );
            cv_.wait_for( lock, std::chrono::milliseconds( kRetryBaseDelayMs * retry_attempt ),
            [this]() {
                return stopping_;
            } );
        }
        invoke_callbacks( drained_callbacks );
        {
            std::scoped_lock<std::mutex> lock( mutex_ );
            if( in_flight_ops_ > 0 ) {
                --in_flight_ops_;
            }
            const auto pstate_it = path_states_.find( pkey );
            if( pstate_it != path_states_.end() ) {
                if( pstate_it->second.in_flight > 0 ) {
                    --pstate_it->second.in_flight;
                }
                if( pstate_it->second.queued == 0 && pstate_it->second.in_flight == 0 ) {
                    path_states_.erase( pstate_it );
                }
            }
            space_cv_.notify_all();
            drained_cv_.notify_all();
        }
    } catch( ... ) {
        std::scoped_lock<std::mutex> lock( mutex_ );
        if( in_flight_ops_ > 0 ) {
            --in_flight_ops_;
        }
        error_latched_ = true;
        unacked_failure_ = true;
        space_cv_.notify_all();
        drained_cv_.notify_all();
    }
}

void async_save_writer_impl::worker_loop() noexcept
{
    try {
        zzip_rw_context rw_ctx;
        while( true ) {
            queued_task work;
            std::vector<std::pair<std::string, std::uint64_t>> batch_gens;
            std::size_t work_bytes = 0;
            io_test_hooks hooks_copy;
            {
                std::unique_lock<std::mutex> lock( mutex_ );
                worker_idle_ = true;
                worker_idle_cv_.notify_all();
                cv_.wait( lock, [this]() {
                    return ( stopping_ && queue_.empty() ) ||
                           ( test_pause_count_ == 0 && !queue_.empty() );
                } );
                if( stopping_ && queue_.empty() ) {
                    return;
                }
                worker_idle_ = false;
                pop_next_task_locked( work, batch_gens, work_bytes, hooks_copy );
            }
            std::string error_msg;
            const bool ok = execute_queued_task( work, rw_ctx, hooks_copy, error_msg );
            complete_task_and_notify( work, batch_gens, work_bytes, ok, error_msg );
        }
    } catch( ... ) {
        std::scoped_lock<std::mutex> lock( mutex_ );
        error_latched_ = true;
        unacked_failure_ = true;
        drained_cv_.notify_all();
        space_cv_.notify_all();
    }
}

} // namespace ccb::session::async_save_detail

namespace ccb::session
{
namespace
{

using ccb::domains::savegame::ISaveWriterBackend;
using ccb::domains::savegame::ISaveWriterPort;
using ccb::session::async_save_detail::async_save_writer_impl;

class session_save_writer_backend final : public ISaveWriterBackend
{
    public:
        std::shared_ptr<ISaveWriterPort> create_writer(
            const std::size_t max_pending_bytes ) override {
            auto w = std::make_shared<async_save_writer_impl>( max_pending_bytes );
            std::scoped_lock<std::mutex> lock( registry_mutex_ );
            live_writers_.erase(
                std::remove_if( live_writers_.begin(), live_writers_.end(),
            []( const std::weak_ptr<async_save_writer_impl> &wp ) {
                return wp.expired();
            } ),
            live_writers_.end() );
            live_writers_.push_back( w );
            return w;
        }

        std::shared_ptr<async_save_writer_impl> find_live_impl(
            const ISaveWriterPort *const port ) noexcept {
            std::scoped_lock<std::mutex> lock( registry_mutex_ );
            for( const std::weak_ptr<async_save_writer_impl> &wp : live_writers_ ) {
                if( auto sp = wp.lock() ) {
                    if( static_cast<const ISaveWriterPort *>( sp.get() ) == port ) {
                        return sp;
                    }
                }
            }
            return nullptr;
        }

        void flush_all_for_terminate( const std::chrono::milliseconds timeout ) noexcept override {
            try {
                std::vector<std::shared_ptr<async_save_writer_impl>> active;
                {
                    std::unique_lock<std::mutex> lock( registry_mutex_, std::try_to_lock );
                    if( !lock.owns_lock() ) {
                        return;
                    }
                    for( const std::weak_ptr<async_save_writer_impl> &wp : live_writers_ ) {
                        if( auto sp = wp.lock() ) {
                            active.push_back( std::move( sp ) );
                        }
                    }
                }
                for( const std::shared_ptr<async_save_writer_impl> &w : active ) {
                    w->flush_for_terminate( timeout );
                }
            } catch( ... ) {
                // Terminate path must never throw.
            }
        }

        ISaveWriterPort *active_file_sink() const noexcept override {
            if( active_sink_count_.load( std::memory_order_acquire ) == 0 ) {
                return nullptr;
            }
            std::scoped_lock<std::mutex> lock( sink_mutex_ );
            const std::thread::id tid = std::this_thread::get_id();
            for( const sink_slot &slot : sink_slots_ ) {
                if( slot.sink != nullptr && slot.tid == tid ) {
                    return slot.sink;
                }
            }
            return nullptr;
        }

        ISaveWriterPort *swap_active_file_sink( ISaveWriterPort *const next ) noexcept override {
            std::scoped_lock<std::mutex> lock( sink_mutex_ );
            const std::thread::id tid = std::this_thread::get_id();
            for( sink_slot &slot : sink_slots_ ) {
                if( slot.sink != nullptr && slot.tid == tid ) {
                    ISaveWriterPort *const prev = slot.sink;
                    slot.sink = next;
                    if( next == nullptr ) {
                        slot.tid = std::thread::id{};
                        active_sink_count_.fetch_sub( 1, std::memory_order_release );
                    }
                    return prev;
                }
            }
            if( next != nullptr ) {
                for( sink_slot &slot : sink_slots_ ) {
                    if( slot.sink == nullptr ) {
                        slot.tid = tid;
                        slot.sink = next;
                        active_sink_count_.fetch_add( 1, std::memory_order_release );
                        break;
                    }
                }
            }
            return nullptr;
        }

    private:
        struct sink_slot {
            std::thread::id tid;
            ISaveWriterPort *sink = nullptr;
        };
        mutable std::mutex sink_mutex_;
        std::atomic<int> active_sink_count_{ 0 };
        std::array<sink_slot, 8> sink_slots_{};
        std::mutex registry_mutex_;
        std::vector<std::weak_ptr<async_save_writer_impl>> live_writers_;
};

session_save_writer_backend g_shared_backend;

session_save_writer_backend &shared_backend()
{
    return g_shared_backend;
}

struct auto_register_backend {
    auto_register_backend() noexcept {
        ccb::domains::savegame::register_save_writer_backend( &shared_backend() );
    }
};

const auto_register_backend g_register_save_writer_backend;

} // namespace

void ensure_async_save_writer_backend_registered() noexcept
{
    ccb::domains::savegame::register_save_writer_backend( &shared_backend() );
}

std::shared_ptr<ISaveWriterPort> make_async_save_writer( const std::size_t max_pending_bytes )
{
    return shared_backend().create_writer( max_pending_bytes );
}

void pause_async_save_writer_for_test( ISaveWriterPort &writer )
{
    if( std::shared_ptr<async_save_writer_impl> impl = shared_backend().find_live_impl( &writer ) ) {
        impl->pause_for_test();
    }
}

void resume_async_save_writer_for_test( ISaveWriterPort &writer )
{
    if( std::shared_ptr<async_save_writer_impl> impl = shared_backend().find_live_impl( &writer ) ) {
        impl->resume_for_test();
    }
}

void set_async_save_failure_injector_for_test(
    ISaveWriterPort &writer,
    std::function<std::string( const std::filesystem::path & )> injector )
{
    if( std::shared_ptr<async_save_writer_impl> impl = shared_backend().find_live_impl( &writer ) ) {
        impl->set_failure_injector( std::move( injector ) );
    }
}

void set_async_save_before_rename_hook_for_test(
    ISaveWriterPort &writer,
    std::function<void( const std::filesystem::path &, const std::filesystem::path & )> hook )
{
    if( std::shared_ptr<async_save_writer_impl> impl = shared_backend().find_live_impl( &writer ) ) {
        impl->set_before_rename_hook( std::move( hook ) );
    }
}

} // namespace ccb::session
