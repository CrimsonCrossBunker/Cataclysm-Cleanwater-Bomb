#include "session/thread_pool.h"

#include <functional>
#include <mutex>
#include <thread>
#include <unordered_map>

namespace
{
struct worker_thread_registry {
    std::mutex mutex;
    std::unordered_map<std::thread::id, bool> worker_threads;
};

worker_thread_registry &pool_worker_registry()
{
    static worker_thread_registry registry;
    return registry;
}

struct worker_thread_guard {
    std::thread::id tid;
    explicit worker_thread_guard( std::thread::id id ) : tid( id ) {
        worker_thread_registry &reg = pool_worker_registry();
        std::lock_guard<std::mutex> lock( reg.mutex );
        reg.worker_threads[tid] = true;
    }
    ~worker_thread_guard() {
        worker_thread_registry &reg = pool_worker_registry();
        std::lock_guard<std::mutex> lock( reg.mutex );
        reg.worker_threads.erase( tid );
    }
    worker_thread_guard( const worker_thread_guard & ) = delete;
    worker_thread_guard &operator=( const worker_thread_guard & ) = delete;
};
} // namespace

bool is_pool_worker_thread()
{
    worker_thread_registry &reg = pool_worker_registry();
    std::lock_guard<std::mutex> lock( reg.mutex );
    const auto it = reg.worker_threads.find( std::this_thread::get_id() );
    return it != reg.worker_threads.end() && it->second;
}

cata_thread_pool::cata_thread_pool( unsigned int num_workers, std::size_t queue_limit,
                                    void ( *worker_init )() ) :
    queue_limit_( queue_limit ), worker_init_( worker_init )
{
    workers_.reserve( num_workers );
    try {
        for( unsigned int i = 0; i < num_workers; ++i ) {
            workers_.emplace_back( [this]() {
                worker_loop();
            } );
        }
    } catch( ... ) {
        // A later thread creation may fail after earlier workers started. Stop
        // and join them before unwinding their joinable std::thread objects.
        {
            std::scoped_lock lock( mutex_ );
            stop_ = true;
        }
        cv_.notify_all();
        for( std::thread &worker : workers_ ) {
            worker.join();
        }
        throw;
    }
}

cata_thread_pool::~cata_thread_pool()
{
    {
        std::scoped_lock lock( mutex_ );
        stop_ = true;
    }
    cv_.notify_all();
    for( std::thread &worker : workers_ ) {
        worker.join();
    }
}

void cata_thread_pool::worker_loop()
{
    const worker_thread_guard worker_guard( std::this_thread::get_id() );
    if( worker_init_ ) {
        worker_init_();
    }

    while( true ) {
        std::function<void()> task;
        {
            std::unique_lock<std::mutex> lock( mutex_ );
            cv_.wait( lock, [this]() {
                return stop_ || !queue_.empty();
            } );
            if( stop_ && queue_.empty() ) {
                return;
            }
            task = std::move( queue_.front() );
            queue_.pop_front();
        }
        task();
    }
}

void cata_thread_pool::submit( std::function<void()> task )
{
    // Nested dispatch is synchronous: a worker must never wait for another
    // task in a saturated pool. Saturation also applies backpressure on owners
    // without retaining an unbounded number of captured values in the queue.
    if( num_workers() != 0 && !is_pool_worker_thread() ) {
        std::unique_lock<std::mutex> lock( mutex_ );
        if( queue_.size() < queue_limit_ ) {
            queue_.push_back( std::move( task ) );
            lock.unlock();
            cv_.notify_one();
            return;
        }
    }
    task();
}
