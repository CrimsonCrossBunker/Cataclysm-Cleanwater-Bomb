#pragma once

#include <stddef.h>
#include <algorithm>
#include <atomic>
#include <condition_variable>
#include <deque>
#include <exception>
#include <functional>
#include <future>
#include <memory>
#include <mutex>

/** Simple C++17-compatible latch (replaces std::latch from C++20). */
class simple_latch
{
    public:
        explicit simple_latch( int count ) : count_( count ) {}

        void count_down() {
            std::unique_lock<std::mutex> lock( mutex_ );
            if( --count_ <= 0 ) {
                cv_.notify_all();
            }
        }

        void wait() {
            std::unique_lock<std::mutex> lock( mutex_ );
            cv_.wait( lock, [this] { return count_ <= 0; } );
        }

    private:
        std::mutex mutex_;
        std::condition_variable cv_;
        int count_ = 0;
};
#include <mutex>
#include <thread>
#include <tuple>
#include <type_traits>
#include <utility>
#include <vector>

#include "domains/systems/string_id_utils.h"

/**
 * Persistent thread pool for parallelizing game work.
 *
 * Workers are sized to hardware_concurrency() - 1 so the main thread
 * retains one core for the SDL event loop and game logic.
 *
 * Constraints (must not be violated by submitted work):
 *  - No worker thread may call any Lua API (Lua 5.3 is not reentrant).
 *  - No worker thread may call any SDL rendering API (SDL renderer is single-threaded).
 *
 * Threading boundaries for game systems:
 *
 *   cache_reference<T> — reference_map is guarded by reference_map_mutex_ (std::mutex).
 *     Construction and destruction of cache_reference objects is safe from worker threads.
 *
 *   safe_reference<T>  — records_by_pointer / records_by_id are NOT mutex-protected.
 *     next_id is std::atomic (safe for concurrent serialize() calls from save workers).
 *     Direct safe_reference operations other than serialize() must run on the main thread only.
 *     cata_arena serializes its own mark_destroyed()/mark_deallocated() calls.
 *
 *   cata_arena<T>      — pending_deletion is mutex-protected.
 *     mark_for_destruction() can overlap cleanup(), which drains outside the lock.
 *
 * In practice:
 *   • Submaps must not be destroyed on worker threads.  Use mapbuffer::drain_pending_submap_destroy()
 *     on the main thread after joining all preload_omt() futures.
 *   • Submap deserialisation IS safe from workers because
 *     active_item_cache constructs cache_reference objects, which are now mutex-guarded.
 *   • save_omt() serialisation IS safe from workers: safe_reference::serialize() only
 *     writes to next_id (atomic) and to per-item records that are never shared across omts.
 *   • overmapbuffer::add_extra() and add_note() ARE safe from generation workers:
 *     both acquire extras_mutex_ (a per-overmapbuffer std::mutex) after get_om_global() returns.
 *   • Auto-note discovery (auto_note_settings) and Lua spawn hooks in place_npc() are
 *     main-thread-only and are skipped on worker threads via is_pool_worker_thread().
 */
class cata_thread_pool
{
    public:
        explicit cata_thread_pool( unsigned int num_workers, std::size_t queue_limit = 64,
                                   void ( *worker_init )() = nullptr );
        ~cata_thread_pool();

        cata_thread_pool( const cata_thread_pool & ) = delete;
        cata_thread_pool &operator=( const cata_thread_pool & ) = delete;

        unsigned int num_workers() const {
            return static_cast<unsigned int>( workers_.size() );
        }

        size_t queue_size() const {
            std::scoped_lock lk( mutex_ );
            return queue_.size();
        }

        /** Queue work up to the bound; execute inline when full, nested or serial.
         * Raw callables must contain their exceptions. Accepted tasks are drained
         * at teardown; callers must drain their own tasks before freeing inputs.
         */
        void submit( std::function<void()> task );

        /**
         * Enqueue a callable that returns a value and get a future for its result.
         *
         * std::packaged_task is move-only, so it is wrapped in a shared_ptr to satisfy
         * the copyability requirement of std::function<void()>.
         *
         * Usage:
         *   std::future<int> f = pool.submit_returning( []() { return 42; } );
         *   int result = f.get();
         */
        template<typename F, typename... Args>
        auto submit_returning( F &&f, Args &&...args )
        -> std::future<std::invoke_result_t<std::decay_t<F>, std::decay_t<Args>...>> {
            using R = std::invoke_result_t<std::decay_t<F>, std::decay_t<Args>...>;
            std::shared_ptr<std::packaged_task<R()>> task;
            if constexpr( sizeof...( Args ) == 0 ) {
                task = std::make_shared<std::packaged_task<R()>>( std::forward<F>( f ) );
            } else {
                auto args_tup = std::make_tuple( std::forward<Args>( args )... );
                auto bound = [fn = std::forward<F>( f ), tup = std::move( args_tup )]() mutable {
                    return std::apply( std::move( fn ), std::move( tup ) );
                };
                task = std::make_shared<std::packaged_task<R()>>( std::move( bound ) );
            }
            std::future<R> fut = task->get_future();
            if( num_workers() == 0 ) {
                // Single-core fallback: execute synchronously on the calling thread
                // to avoid enqueuing work that would never be processed by a worker.
                ( *task )();
            } else {
                submit( [task]() {
                    ( *task )();
                } );
            }
            return fut;
        }

    private:
        void worker_loop();

        std::vector<std::thread> workers_;
        std::deque<std::function<void()>> queue_;
        mutable std::mutex mutex_;
        std::condition_variable cv_;
        bool stop_ = false;
        const std::size_t queue_limit_;
        void ( *const worker_init_ )();
};

/** Shared bounded executor for owner-captured, deterministic compute domains. */
std::shared_ptr<cata_thread_pool> get_compute_pool();

/** Legacy generic entry point; disabled option returns a zero-worker executor. */
cata_thread_pool &get_thread_pool();

/**
 * Returns true when the calling thread is a pool worker thread.
 *
 * Use this to guard main-thread-only APIs (Lua, SDL) that must not be called
 * from worker threads.  Tracked per worker thread in worker_loop().
 */
bool is_pool_worker_thread();

/**
 * Submit a range of work items and block until all complete.
 *
 * Divides [begin, end) into up to num_workers sub-ranges and dispatches each
 * to a worker thread, then blocks until all workers have returned.
 *
 * Falls through to a direct serial loop when:
 *   - n <= 1 (trivial range, avoid dispatch overhead), or
 *   - num_workers == 0 (single-core machine).
 *
 * F must be callable as  void F(int index)
 */
template<typename F>
void parallel_for( int begin, int end, F &&f )
{
    const int n = end - begin;
    if( n <= 0 ) {
        return;
    }

    // Nested dispatch must not wait for workers already occupied by its callers.
    if( n == 1 || is_pool_worker_thread() ) {
        for( int i = begin; i < end; ++i ) {
            f( i );
        }
        return;
    }

    // Nested work stays serial before touching the facade, whose first call
    // reads owner-thread game options and may initialize the shared executor.
    cata_thread_pool *const pool = is_pool_worker_thread() ? nullptr : &get_thread_pool();
    const int nw = pool ? static_cast<int>( pool->num_workers() ) : 0;

    if( nw == 0 ) {
        for( int i = begin; i < end; ++i ) {
            f( i );
        }
        return;
    }

    const int chunks = std::min( n, nw );
    ccb::systems::scoped_parallel_string_id_lookup parallel_lookup_guard;
    simple_latch latch( chunks );
    std::exception_ptr first_ex;
    std::mutex         ex_mutex;

    int submitted = 0;
    try {
        for( ; submitted < chunks; ++submitted ) {
            const int c = submitted;
            const int chunk_begin = begin + ( n * c / chunks );
            const int chunk_end   = begin + ( n * ( c + 1 ) / chunks );
            pool->submit( [&latch, &f, &first_ex, &ex_mutex, chunk_begin, chunk_end]() {
                try {
                    for( int i = chunk_begin; i < chunk_end; ++i ) {
                        f( i );
                    }
                } catch( ... ) {
                    std::scoped_lock lock( ex_mutex );
                    if( !first_ex ) {
                        first_ex = std::current_exception();
                    }
                }
                latch.count_down();
            } );
        }
    } catch( ... ) {
        // Accepted tasks still borrow this stack; drain them before unwinding.
        for( int c = submitted; c < chunks; ++c ) {
            latch.count_down();
        }
        latch.wait();
        throw;
    }

    latch.wait();
    if( first_ex ) {
        std::rethrow_exception( first_ex );
    }
}

/**
 * Execute an integer range in parallel across the shared compute pool and
 * calling thread, independent of the legacy MULTITHREADING_ENABLED option.
 * Falls back to direct serial execution on single-core devices or nested calls.
 */
template<typename F>
void parallel_for_compute( int begin, int end, F &&f )
{
    const int n = end - begin;
    if( n <= 0 ) {
        return;
    }
    if( n == 1 || is_pool_worker_thread() ) {
        for( int i = begin; i < end; ++i ) {
            f( i );
        }
        return;
    }

    const std::shared_ptr<cata_thread_pool> pool = get_compute_pool();
    const int nw = pool ? static_cast<int>( pool->num_workers() ) : 0;
    if( nw <= 0 ) {
        for( int i = begin; i < end; ++i ) {
            f( i );
        }
        return;
    }

    const int chunks = std::min( n, nw + 1 );
    ccb::systems::scoped_parallel_string_id_lookup parallel_lookup_guard;
    simple_latch latch( chunks - 1 );
    std::exception_ptr first_ex;
    std::mutex ex_mutex;

    int submitted = 1;
    try {
        for( ; submitted < chunks; ++submitted ) {
            const int c = submitted;
            const int chunk_begin = begin + ( n * c / chunks );
            const int chunk_end = begin + ( n * ( c + 1 ) / chunks );
            pool->submit( [&latch, &f, &first_ex, &ex_mutex, chunk_begin, chunk_end]() {
                try {
                    for( int i = chunk_begin; i < chunk_end; ++i ) {
                        f( i );
                    }
                } catch( ... ) {
                    std::scoped_lock lock( ex_mutex );
                    if( !first_ex ) {
                        first_ex = std::current_exception();
                    }
                }
                latch.count_down();
            } );
        }
    } catch( ... ) {
        for( int c = submitted; c < chunks; ++c ) {
            latch.count_down();
        }
        latch.wait();
        throw;
    }

    const int main_end = begin + ( n / chunks );
    try {
        for( int i = begin; i < main_end; ++i ) {
            f( i );
        }
    } catch( ... ) {
        std::scoped_lock lock( ex_mutex );
        if( !first_ex ) {
            first_ex = std::current_exception();
        }
    }

    latch.wait();
    if( first_ex ) {
        std::rethrow_exception( first_ex );
    }
}

/**
 * Execute an integer range in parallel across the shared compute pool and
 * calling thread using atomic dynamic work-stealing for skewed workloads.
 * Falls back to direct serial execution on single-core devices or nested calls.
 */
template<typename F>
void parallel_for_compute_dynamic( int begin, int end, F &&f )
{
    const int n = end - begin;
    if( n <= 0 ) {
        return;
    }
    if( n == 1 || is_pool_worker_thread() ) {
        for( int i = begin; i < end; ++i ) {
            f( i );
        }
        return;
    }

    const std::shared_ptr<cata_thread_pool> pool = get_compute_pool();
    const int nw = pool ? static_cast<int>( pool->num_workers() ) : 0;
    if( nw <= 0 ) {
        for( int i = begin; i < end; ++i ) {
            f( i );
        }
        return;
    }

    const int participants = std::min( n, nw + 1 );
    ccb::systems::scoped_parallel_string_id_lookup parallel_lookup_guard;
    std::atomic<int> next_idx{ begin };
    simple_latch latch( participants - 1 );
    std::exception_ptr first_ex;
    std::mutex ex_mutex;

    auto run_worker = [&]() {
        while( true ) {
            const int i = next_idx.fetch_add( 1, std::memory_order_relaxed );
            if( i >= end ) {
                break;
            }
            try {
                f( i );
            } catch( ... ) {
                std::scoped_lock lock( ex_mutex );
                if( !first_ex ) {
                    first_ex = std::current_exception();
                }
            }
        }
    };

    int submitted = 1;
    try {
        for( ; submitted < participants; ++submitted ) {
            pool->submit( [&latch, &run_worker]() {
                run_worker();
                latch.count_down();
            } );
        }
    } catch( ... ) {
        for( int c = submitted; c < participants; ++c ) {
            latch.count_down();
        }
        latch.wait();
        throw;
    }

    run_worker();
    latch.wait();
    if( first_ex ) {
        std::rethrow_exception( first_ex );
    }
}

/**
 * Like parallel_for, but dispatches one task per chunk_size indices rather
 * than dividing the range evenly by number of workers.  Useful when the
 * natural work unit has a known, fixed size.
 *
 * Falls through to a serial loop when nw == 0 or num_chunks <= 1.
 *
 * F must be callable as  void F(int index)
 */
template<typename F>
void parallel_for_chunked( int begin, int end, int chunk_size, F &&f )
{
    if( end <= begin || chunk_size <= 0 ) {
        return;
    }
    if( is_pool_worker_thread() ) {
        for( int i = begin; i < end; ++i ) {
            f( i );
        }
        return;
    }

    // Do not initialize owner-thread game configuration from a nested worker.
    cata_thread_pool *const pool = is_pool_worker_thread() ? nullptr : &get_thread_pool();
    const int nw = pool ? static_cast<int>( pool->num_workers() ) : 0;

    const int n = end - begin;
    const int num_chunks = ( n + chunk_size - 1 ) / chunk_size;

    if( nw == 0 || num_chunks <= 1 ) {
        for( int i = begin; i < end; ++i ) {
            f( i );
        }
        return;
    }

    simple_latch latch( num_chunks );
    ccb::systems::scoped_parallel_string_id_lookup parallel_lookup_guard;
    std::exception_ptr first_ex;
    std::mutex         ex_mutex;

    int submitted = 0;
    try {
        for( ; submitted < num_chunks; ++submitted ) {
            const int c = submitted;
            const int chunk_begin = begin + c * chunk_size;
            const int chunk_end   = std::min( chunk_begin + chunk_size, end );
            pool->submit( [&latch, &f, &first_ex, &ex_mutex, chunk_begin, chunk_end]() {
                try {
                    for( int i = chunk_begin; i < chunk_end; ++i ) {
                        f( i );
                    }
                } catch( ... ) {
                    std::scoped_lock lock( ex_mutex );
                    if( !first_ex ) {
                        first_ex = std::current_exception();
                    }
                }
                latch.count_down();
            } );
        }
    } catch( ... ) {
        // Accepted tasks still borrow this stack; drain them before unwinding.
        for( int c = submitted; c < num_chunks; ++c ) {
            latch.count_down();
        }
        latch.wait();
        throw;
    }

    latch.wait();
    if( first_ex ) {
        std::rethrow_exception( first_ex );
    }
}
