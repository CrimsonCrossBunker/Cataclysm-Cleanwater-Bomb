#include "domains/map/submap_prefetch.h"

#include <algorithm>
#include <atomic>
#include <condition_variable>
#include <cstddef>
#include <cstdlib>
#include <fstream>
#include <limits>
#include <map>
#include <memory>
#include <mutex>
#include <new>
#include <string>
#include <thread>
#include <unordered_map>
#include <unordered_set>
#include <utility>

#include "domains/systems/cata_assert.h"

#include "core/compute_budget.h"
#include "domains/savegame/async_save_writer.h"
#include "domains/systems/filesystem.h"
#include "domains/systems/zzip.h"

namespace
{
byte_budget &prefetch_budget()
{
    static byte_budget budget( 32U * 1024U * 1024U );
    return budget;
}

struct payload_deleter {
    byte_budget *budget;
    std::size_t bytes;
    void operator()( char *p ) const noexcept {
        delete[] p;
        budget->release( bytes );
    }
};

std::shared_ptr<char[]> allocate_payload( byte_budget &budget, std::size_t size )
{
    if( size == 0 || size == std::numeric_limits<std::size_t>::max() ||
        !budget.acquire( size + 1 ) ) {
        return {};
    }
    char *bytes;
    try {
        bytes = new char[size + 1];
    } catch( ... ) {
        budget.release( size + 1 );
        throw;
    }
    bytes[size] = '\0';
    // shared_ptr invokes the deleter if allocating its control block fails.
    return std::shared_ptr<char[]>( bytes, payload_deleter{ &budget, size + 1 },
                                    compute_allocator<char>( budget ) );
}
} // namespace

struct submap_prefetcher::impl : std::enable_shared_from_this<submap_prefetcher::impl> {
    struct queued_request {
        request_t request;
        std::uint64_t ticket;
    };
    struct pending_entry {
        std::uint64_t ticket = 0;
        std::string target_key;
    };
    struct ready_data {
        data result;
        int priority;
        std::string target_key;
    };
    using queue_type = std::multimap<int, queued_request, std::less<int>,
          compute_allocator<std::pair<const int, queued_request>>>;
    using pending_type = std::map<tripoint_abs_omt, pending_entry, std::less<tripoint_abs_omt>,
          compute_allocator<std::pair<const tripoint_abs_omt, pending_entry>>>;
    using ready_type = std::map<tripoint_abs_omt, ready_data, std::less<tripoint_abs_omt>,
          compute_allocator<std::pair<const tripoint_abs_omt, ready_data>>>;

    static std::string normalize_path_key( const std::filesystem::path &path ) {
        return ccb::domains::savegame::normalize_save_path_key( path );
    }

    static std::string request_target_key( const request_t &req ) {
        return normalize_path_key( req.compressed ? req.zzip_path : req.quad_path );
    }

    explicit impl( byte_budget &budget, std::size_t max_entries ) :
        owner_thread_( std::this_thread::get_id() ), budget_( budget ), max_entries_( max_entries ),
        queue_( queue_type::allocator_type( budget ) ),
        pending_( pending_type::allocator_type( budget ) ),
        completed_( ready_type::allocator_type( budget ) ) {}

    ~impl() {
        // Delegate to stop_worker() rather than re-implementing teardown: it flips
        // running_/started_ under mutex_ (so the worker can't miss the wakeup and
        // hang join()) and is idempotent, so this is safe whether or not clear()
        // already stopped the worker during world teardown.
        stop_worker();
    }

    void assert_owner() const {
        cata_assert( owner_thread_ == std::this_thread::get_id() );
    }

    status inspect() const {
        std::scoped_lock lock( mutex_ );
        return { queue_.size(), pending_.size(), completed_.size(), budget_.used(), publication_failures_ };
    }

    // Distance from a quad's OMT to a center OMT, ignoring z (frontier is a
    // horizontal ring; the z column for one OMT is read as a unit anyway).
    static int quad_dist( const tripoint_abs_omt &a, const tripoint_abs_omt &center ) {
        // Horizontal Chebyshev distance: the frontier is a ring around the player and
        // each OMT's z-column is fetched as a unit, so z is irrelevant to priority.
        return std::max( std::abs( a.x() - center.x() ), std::abs( a.y() - center.y() ) );
    }

    bool make_room( int priority ) {
        if( max_entries_ == 0 ) {
            return false;
        }
        if( pending_.size() + completed_.size() < max_entries_ ) {
            return true;
        }
        auto ready = completed_.end();
        int worst = priority;
        for( auto it = completed_.begin(); it != completed_.end(); ++it ) {
            if( it->second.priority > worst ) {
                ready = it;
                worst = it->second.priority;
            }
        }
        if( !queue_.empty() && queue_.rbegin()->first > worst ) {
            const auto queued = std::prev( queue_.end() );
            pending_.erase( queued->second.request.om );
            queue_.erase( queued );
            return true;
        }
        if( ready != completed_.end() ) {
            completed_.erase( ready );
            return true;
        }
        // Do not evict equal/nearer work, or an in-flight read just for admission.
        return false;
    }

    bool request( const request_t &req, int priority ) {
        assert_owner();
        if( !running_ ) {
            // Join a worker that failed closed before allowing lazy restart.
            stop_worker();
        }
        {
            std::scoped_lock lock( mutex_ );
            const std::string key = request_target_key( req );
            if( blocked_paths_.count( key ) != 0 ) {
                return false;
            }
            if( pending_.count( req.om ) || completed_.count( req.om ) ) {
                return true;
            }
            if( !make_room( priority ) || next_ticket_ == std::numeric_limits<std::uint64_t>::max() ) {
                return false;
            }
            auto queued = queue_.end();
            try {
                const std::uint64_t ticket = ++next_ticket_;
                queued = queue_.emplace( priority, queued_request{ req, ticket } );
                pending_.emplace( req.om, pending_entry{ ticket, key } );
                if( !started_ ) {
                    running_ = true;
                    worker_parked_ = false;
                    worker_ = std::thread( [this]() {
                        worker_loop();
                    } );
                    started_ = true;
                }
            } catch( ... ) {
                if( queued != queue_.end() ) {
                    queue_.erase( queued );
                }
                pending_.erase( req.om );
                if( !started_ ) {
                    running_ = false;
                }
                return false;
            }
        }
        cv_.notify_one();
        return true;
    }

    std::optional<data> take( const tripoint_abs_omt &om ) {
        assert_owner();
        std::scoped_lock lock( mutex_ );
        const auto it = completed_.find( om );
        if( it == completed_.end() ) {
            return std::nullopt;
        }
        data result = std::move( it->second.result );
        completed_.erase( it );
        return result;
    }

    void evict_beyond( const tripoint_abs_omt &center, int max_dist ) {
        assert_owner();
        std::scoped_lock<std::mutex> lock( mutex_ );
        // Queued: drop entries that have drifted out of range (e.g. player turned).
        for( auto it = queue_.begin(); it != queue_.end(); ) {
            if( quad_dist( it->second.request.om, center ) > max_dist ) {
                pending_.erase( it->second.request.om );
                it = queue_.erase( it );
            } else {
                ++it;
            }
        }
        // Completed-but-unconsumed: free bytes for quads the player walked away from.
        for( auto it = completed_.begin(); it != completed_.end(); ) {
            if( quad_dist( it->first, center ) > max_dist ) {
                it = completed_.erase( it );
            } else {
                ++it;
            }
        }
        // In-flight: a quad popped off queue_ for reading is gone from queue_ but still
        // in pending_ (the worker erases pending_ only on completion). The queue_ loop
        // above already removed out-of-range *queued* OMTs from pending_, so any
        // remaining out-of-range pending_ entry is in-flight. Erase it here: when the
        // worker finishes that read, its ticket no longer matches. A newly issued
        // request for the same OMT cannot be completed by this cancelled read.
        for( auto it = pending_.begin(); it != pending_.end(); ) {
            if( quad_dist( it->first, center ) > max_dist ) {
                it = pending_.erase( it );
            } else {
                ++it;
            }
        }
    }

    void pause() {
        assert_owner();
        std::unique_lock<std::mutex> lock( mutex_ );
        paused_++;
        cv_.notify_all();
        // If the worker was never started it holds no handle — nothing to wait for.
        if( !started_ ) {
            return;
        }
        // Block until the worker is parked at a wait with no archive handle open. Only
        // worker_parked_ guarantees that: an empty queue is NOT sufficient, because the
        // worker can have popped the last item and be mid-read (handle open) with the
        // queue already empty.
        parked_cv_.wait( lock, [this]() {
            return !running_ || worker_parked_;
        } );
        // Otherwise a pre-save read could later resurrect old map bytes after the
        // owner has written a new archive. Queued path requests may read after resume.
        completed_.clear();
    }

    void resume() {
        assert_owner();
        std::scoped_lock<std::mutex> lock( mutex_ );
        if( paused_ > 0 ) {
            paused_--;
        }
        cv_.notify_all();
    }

    std::function<void()> block_archive_path( const std::filesystem::path &path ) {
        assert_owner();
        const std::string key = normalize_path_key( path );
        {
            std::unique_lock<std::mutex> lock( mutex_ );
            ++blocked_paths_[key];
            for( auto it = queue_.begin(); it != queue_.end(); ) {
                if( request_target_key( it->second.request ) == key ) {
                    pending_.erase( it->second.request.om );
                    it = queue_.erase( it );
                } else {
                    ++it;
                }
            }
            for( auto it = completed_.begin(); it != completed_.end(); ) {
                if( it->second.target_key == key ) {
                    it = completed_.erase( it );
                } else {
                    ++it;
                }
            }
            for( auto it = pending_.begin(); it != pending_.end(); ) {
                if( it->second.target_key == key ) {
                    it = pending_.erase( it );
                } else {
                    ++it;
                }
            }
            const bool needs_release = started_ && running_ && !worker_parked_ &&
                                       ( active_read_key_ == key || open_archive_keys_.count( key ) != 0 );
            if( needs_release ) {
                ++release_waiters_;
                cv_.notify_all();
                parked_cv_.wait( lock, [this, &key]() {
                    return !running_ || worker_parked_ ||
                           ( active_read_key_ != key && open_archive_keys_.count( key ) == 0 );
                } );
                if( release_waiters_ > 0 ) {
                    --release_waiters_;
                }
                cv_.notify_all();
            }
        }
        std::weak_ptr<impl> weak_self = weak_from_this();
        auto fired = std::make_shared<std::atomic<bool>>( false );
        return [weak_self, path, fired]() {
            if( fired->exchange( true ) ) {
                return;
            }
            if( std::shared_ptr<impl> locked = weak_self.lock() ) {
                locked->unblock_archive_path( path );
            }
        };
    }

    void unblock_archive_path( const std::filesystem::path &path ) {
        const std::string key = normalize_path_key( path );
        std::scoped_lock<std::mutex> lock( mutex_ );
        const auto it = blocked_paths_.find( key );
        if( it == blocked_paths_.end() ) {
            return;
        }
        if( --( it->second ) <= 0 ) {
            blocked_paths_.erase( it );
        }
        cv_.notify_all();
    }

    bool is_archive_blocked( const std::filesystem::path &path ) const {
        const std::string key = normalize_path_key( path );
        std::scoped_lock<std::mutex> lock( mutex_ );
        return blocked_paths_.count( key ) != 0;
    }

    void clear() {
        assert_owner();
        // Stop the worker before dropping the queues. clear() runs at every world
        // teardown / shutdown (cleanup_at_end, world switch, main menu), so joining
        // here guarantees the worker is not running during later static destruction —
        // it would otherwise touch other translation units' globals (mmap_file, zstd)
        // whose destruction order relative to a global mapbuffer is unspecified.
        // The worker lazily restarts on the next request(), so this is also safe for
        // mid-session world switches.
        stop_worker();
        std::scoped_lock<std::mutex> lock( mutex_ );
        queue_.clear();
        pending_.clear();
        completed_.clear();
    }

    // Stop and join the worker thread (idempotent). Leaves the prefetcher in a
    // state where the next request() lazily restarts it.
    void stop_worker() {
        std::thread to_join;
        {
            std::scoped_lock<std::mutex> lock( mutex_ );
            if( !started_ ) {
                return;
            }
            running_ = false;
            started_ = false;
            // Hand the thread out of the locked region: the worker may need mutex_ to
            // wake from its wait, so we must not hold it across join().
            to_join = std::move( worker_ );
        }
        cv_.notify_all();
        parked_cv_.notify_all();
        if( to_join.joinable() ) {
            to_join.join();
        }
    }

    void worker_loop() {
        try {
            using archive_map = std::map<std::filesystem::path, zzip, std::less<std::filesystem::path>,
                  compute_allocator<std::pair<const std::filesystem::path, zzip>>>;
            archive_map archives{ archive_map::allocator_type( budget_ ) };
            std::unique_ptr<void, decltype( &zzip::destroy_private_dctx )> dctx(
                nullptr, zzip::destroy_private_dctx );
            std::filesystem::path dictionary;
            while( running_ ) {
                queued_request work;
                int priority = 0;
                std::string work_key;
                {
                    std::unique_lock lock( mutex_ );
                    // Release only blocked archive handles without parking the worker
                    // when unrelated work remains queued.
                    if( !open_archive_keys_.empty() && !blocked_paths_.empty() ) {
                        bool released_any = false;
                        for( auto it = archives.begin(); it != archives.end(); ) {
                            const std::string arch_key = normalize_path_key( it->first );
                            if( blocked_paths_.count( arch_key ) != 0 ) {
                                open_archive_keys_.erase( arch_key );
                                it = archives.erase( it );
                                released_any = true;
                            } else {
                                ++it;
                            }
                        }
                        if( released_any ) {
                            parked_cv_.notify_all();
                        }
                    }
                    if( paused_ > 0 || queue_.empty() ) {
                        archives.clear();
                        open_archive_keys_.clear();
                        active_read_key_.clear();
                        if( paused_ > 0 ) {
                            dctx.reset();
                            dictionary.clear();
                        }
                        worker_parked_ = true;
                        parked_cv_.notify_all();
                        cv_.wait( lock, [this]() {
                            return !running_ || ( paused_ == 0 && !queue_.empty() );
                        } );
                        worker_parked_ = false;
                        if( !running_ ) {
                            return;
                        }
                    }
                    auto it = queue_.begin();
                    priority = it->first;
                    work = std::move( it->second );
                    queue_.erase( it );
                    work_key = request_target_key( work.request );
                    if( blocked_paths_.count( work_key ) != 0 ) {
                        const auto pend_it = pending_.find( work.request.om );
                        if( pend_it != pending_.end() && pend_it->second.ticket == work.ticket ) {
                            pending_.erase( pend_it );
                        }
                        continue;
                    }
                    active_read_key_ = work_key;
                }

                const request_t &req = work.request;
                data result;
                std::string opened_archive_key;
                std::string evicted_archive_key;
                try {
                    if( req.compressed ) {
                        auto archive = archives.find( req.zzip_path );
                        if( archive == archives.end() && file_exist( req.zzip_path ) ) {
                            // Retain at most two mapped segments, never a whole route.
                            if( archives.size() == 2 ) {
                                evicted_archive_key = normalize_path_key( archives.begin()->first );
                                archives.erase( archives.begin() );
                            }
                            auto opened = zzip::load_readonly_unshared( req.zzip_path );
                            if( opened ) {
                                archive = archives.emplace( req.zzip_path, std::move( *opened ) ).first;
                                opened_archive_key = work_key;
                            }
                        }
                        if( archive != archives.end() ) {
                            const std::size_t size = archive->second.get_file_size( req.entry_name );
                            if( !dctx || dictionary != req.dict_path ) {
                                dctx.reset();
                                dictionary.clear();
                                auto path = req.dict_path;
                                dctx.reset( zzip::create_private_dctx( path, &budget_ ) );
                                dictionary = std::move( path );
                            }
                            auto bytes = dctx ? allocate_payload( budget_, size ) : nullptr;
                            if( bytes ) {
                                const std::size_t actual = archive->second.get_file_to_with_dctx(
                                                               req.entry_name, reinterpret_cast<std::byte *>( bytes.get() ),
                                                               size, dctx.get() );
                                if( actual > 0 ) {
                                    bytes[actual] = '\0';
                                    result = { std::move( bytes ), actual };
                                }
                            }
                        }
                    } else {
                        std::ifstream input( req.quad_path, std::ios::binary | std::ios::ate );
                        const auto end = input.tellg();
                        if( input && end > 0 && static_cast<std::uintmax_t>( end ) < budget_.limit() ) {
                            const auto size = static_cast<std::size_t>( end );
                            auto bytes = allocate_payload( budget_, size );
                            if( bytes ) {
                                input.seekg( 0 );
                                input.read( bytes.get(), static_cast<std::streamsize>( size ) );
                                // Changed/truncated files are misses, never partial successful reads.
                                if( input && input.peek() == std::char_traits<char>::eof() ) {
                                    result = { std::move( bytes ), size };
                                }
                            }
                        }
                    }
                } catch( ... ) {
                    // I/O, decompression and all allocations remain speculative.
                    result = {};
                }
                {
                    std::scoped_lock lock( mutex_ );
                    if( !evicted_archive_key.empty() ) {
                        open_archive_keys_.erase( evicted_archive_key );
                    }
                    if( !opened_archive_key.empty() ) {
                        if( blocked_paths_.count( opened_archive_key ) != 0 ) {
                            archives.erase( req.zzip_path );
                        } else {
                            open_archive_keys_.insert( opened_archive_key );
                        }
                    }
                    // If this path was blocked while we were reading it, release its handle now.
                    if( blocked_paths_.count( work_key ) != 0 ) {
                        if( req.compressed ) {
                            archives.erase( req.zzip_path );
                            open_archive_keys_.erase( work_key );
                        }
                    }
                    active_read_key_.clear();
                    if( release_waiters_ > 0 ) {
                        parked_cv_.notify_all();
                    }
                    const auto pending = pending_.find( req.om );
                    const bool not_blocked = blocked_paths_.count( work_key ) == 0;
                    if( pending != pending_.end() && pending->second.ticket == work.ticket ) {
                        pending_.erase( pending );
                        if( result.bytes && running_ && not_blocked ) {
                            try {
                                completed_.emplace( req.om, ready_data{ std::move( result ), priority, work_key } );
                            } catch( ... ) {
                                // Publishing itself can allocate. A miss uses the
                                // synchronous owner path, without terminating a worker.
                                ++publication_failures_;
                            }
                        }
                    }
                }
            }
        } catch( ... ) {
            // RAII releases mappings, private ZSTD state and any in-flight bytes.
            // Wake a waiting save and allow the owner to join/restart on next request.
            std::scoped_lock lock( mutex_ );
            queue_.clear();
            pending_.clear();
            completed_.clear();
            open_archive_keys_.clear();
            active_read_key_.clear();
            running_ = false;
            worker_parked_ = true;
            parked_cv_.notify_all();
        }
    }

    const std::thread::id owner_thread_;
    byte_budget &budget_;
    const std::size_t max_entries_;
    std::uint64_t next_ticket_ = 0;
    std::size_t publication_failures_ = 0;
    std::thread worker_;
    mutable std::mutex mutex_;
    std::condition_variable cv_;
    // Priority queue: key = distance-from-player, smallest served first.
    queue_type queue_;
    // OMTs that are queued or actively being read (dedup + eviction tracking).
    pending_type pending_;
    ready_type completed_;
    std::atomic<bool> running_{ false };
    bool started_ = false;
    // Number of active pause() holders; worker parks before each new read
    // while > 0 so mapbuffer::save can write the archives unopposed.
    int paused_ = 0;
    int release_waiters_ = 0;
    std::unordered_map<std::string, int> blocked_paths_;
    std::unordered_set<std::string> open_archive_keys_;
    std::string active_read_key_;
    // Set by the worker whenever it is blocked at a wait with NO archive handle
    // held (either idle-empty-queue or paused). pause() waits for this so it
    // only returns once no handle can be open. Cleared the instant the worker
    // wakes to do work.
    std::condition_variable parked_cv_;
    bool worker_parked_ = false;
};

submap_prefetcher::submap_prefetcher() : submap_prefetcher( prefetch_budget(), 128 ) {}

submap_prefetcher::submap_prefetcher( byte_budget &budget, std::size_t max_entries ) :
    impl_( std::make_shared<impl>( budget, max_entries ) ) {}

submap_prefetcher::~submap_prefetcher()
{
    if( impl_ ) {
        impl_->clear();
    }
}

submap_prefetcher::status submap_prefetcher::inspect() const
{
    return impl_->inspect();
}

bool submap_prefetcher::request( const request_t &req, int priority )
{
    return impl_->request( req, priority );
}

std::optional<submap_prefetcher::data> submap_prefetcher::take( const tripoint_abs_omt &om )
{
    return impl_->take( om );
}

void submap_prefetcher::evict_beyond( const tripoint_abs_omt &center, int max_dist )
{
    impl_->evict_beyond( center, max_dist );
}

void submap_prefetcher::pause()
{
    impl_->pause();
}

void submap_prefetcher::resume()
{
    impl_->resume();
}

void submap_prefetcher::clear()
{
    impl_->clear();
}

std::function<void()> submap_prefetcher::block_archive_path( const std::filesystem::path &path )
{
    return impl_->block_archive_path( path );
}

void submap_prefetcher::unblock_archive_path( const std::filesystem::path &path )
{
    impl_->unblock_archive_path( path );
}

bool submap_prefetcher::is_archive_blocked( const std::filesystem::path &path ) const
{
    return impl_->is_archive_blocked( path );
}
