#include "session/async_save_internal.h"

#include <algorithm>
#include <utility>

#include "domains/systems/cata_assert.h"

namespace ccb::session::async_save_detail
{

using ccb::domains::savegame::normalize_save_path_key;
using ccb::domains::savegame::pending_lookup_status;
using ccb::domains::savegame::save_writer_status;
using ccb::domains::savegame::zzip_entry_op;

async_save_writer_impl::async_save_writer_impl( const std::size_t max_pending_bytes ) :
    max_pending_bytes_( max_pending_bytes ) {}

async_save_writer_impl::~async_save_writer_impl() noexcept
{
    shutdown();
}

void async_save_writer_impl::ensure_worker_started_locked()
{
    if( worker_started_ ) {
        return;
    }
    stopping_ = false;
    worker_idle_ = true;
    worker_ = std::thread( [this]() {
        worker_loop();
    } );
    worker_id_ = worker_.get_id();
    worker_started_ = true;
}

void async_save_writer_impl::wait_for_backpressure_locked( std::unique_lock<std::mutex> &lock,
        const std::size_t incoming_bytes )
{
    if( max_pending_bytes_ == 0 || incoming_bytes == 0 ) {
        return;
    }
    while( !stopping_ &&
           ( !queue_.empty() || in_flight_ops_ > 0 ) &&
           ( pending_bytes_ + incoming_bytes > max_pending_bytes_ ) ) {
        space_cv_.wait( lock );
    }
}

std::uint64_t async_save_writer_impl::record_pending_entry_locked(
    const std::string &pkey, const std::string &ekey,
    std::shared_ptr<const std::string> payload, const bool remove )
{
    const std::uint64_t gen = ++next_generation_;
    pending_entries_[pkey][ekey] =
        pending_entry_state{ gen, std::move( payload ), remove, false };
    return gen;
}

void async_save_writer_impl::supersede_failed_entry_locked(
    const std::string &pkey, const std::string &ekey )
{
    const auto it = failed_tasks_.find( pkey );
    if( it == failed_tasks_.end() ) {
        return;
    }
    queued_task &ft = it->second;
    if( !is_archive_batch_kind( ft.kind ) ) {
        failed_tasks_.erase( it );
        return;
    }
    const auto eidx = ft.zzip_entry_index.find( ekey );
    if( eidx != ft.zzip_entry_index.end() ) {
        ft.zzip_ops[eidx->second].entry_key.clear();
        ft.zzip_ops[eidx->second].payload.reset();
        ft.zzip_ops[eidx->second].bytes = 0;
        ft.zzip_entry_index.erase( eidx );
        if( ft.zzip_entry_index.empty() ) {
            failed_tasks_.erase( it );
        }
    }
}

void async_save_writer_impl::park_failed_task_locked( queued_task work )
{
    const std::string pkey = work.path_key;
    work.retry_count = 0;
    if( !is_archive_batch_kind( work.kind ) ) {
        failed_tasks_[pkey] = std::move( work );
        return;
    }
    auto &dst = failed_tasks_[pkey];
    if( dst.path_key.empty() || dst.kind != work.kind ) {
        dst = std::move( work );
        return;
    }
    for( zzip_queued_entry &op : work.zzip_ops ) {
        if( op.entry_key.empty() ) {
            continue;
        }
        const auto idx_it = dst.zzip_entry_index.find( op.entry_key );
        if( idx_it != dst.zzip_entry_index.end() ) {
            dst.zzip_ops[idx_it->second] = std::move( op );
        } else {
            const std::size_t idx = dst.zzip_ops.size();
            const std::string k = op.entry_key;
            dst.zzip_ops.push_back( std::move( op ) );
            dst.zzip_entry_index.emplace( k, idx );
        }
    }
}

void async_save_writer_impl::requeue_failed_for_path_locked( const std::string &pkey )
{
    const auto it = failed_tasks_.find( pkey );
    if( it == failed_tasks_.end() || stopping_ ) {
        return;
    }
    queued_task task = std::move( it->second );
    failed_tasks_.erase( it );
    if( is_archive_batch_kind( task.kind ) ) {
        std::vector<zzip_queued_entry> compacted;
        task.zzip_entry_index.clear();
        for( zzip_queued_entry &op : task.zzip_ops ) {
            if( !op.entry_key.empty() ) {
                task.zzip_entry_index.emplace( op.entry_key, compacted.size() );
                pending_bytes_ += op.bytes;
                compacted.push_back( std::move( op ) );
            }
        }
        if( compacted.empty() ) {
            return;
        }
        task.zzip_ops = std::move( compacted );
    } else {
        pending_bytes_ += task.file_bytes;
    }
    task.retry_count = kMaxAutoRetries; // Single explicit retry pass on flush.
    ensure_worker_started_locked();
    queue_.push_back( std::move( task ) );
    ++path_states_[pkey].queued;
    cv_.notify_one();
}

void async_save_writer_impl::requeue_all_failed_locked()
{
    if( failed_tasks_.empty() || stopping_ ) {
        return;
    }
    std::vector<std::string> keys;
    keys.reserve( failed_tasks_.size() );
    for( const auto &[pkey, _] : failed_tasks_ ) {
        keys.push_back( pkey );
    }
    for( const std::string &pkey : keys ) {
        requeue_failed_for_path_locked( pkey );
    }
}

queued_task *async_save_writer_impl::move_queued_task_to_back_locked(
    const std::string &pkey, const bool archive_match, const queued_task::kind_t archive_kind )
{
    for( auto it = queue_.rbegin(); it != queue_.rend(); ++it ) {
        if( it->path_key != pkey ) {
            continue;
        }
        const bool kind_ok = archive_match
                             ? ( it->kind == archive_kind )
                             : ( it->kind == queued_task::kind_t::file_write ||
                                 it->kind == queued_task::kind_t::file_delete );
        if( !kind_ok ) {
            return nullptr;
        }
        auto fwd = std::prev( it.base() );
        if( std::next( fwd ) != queue_.end() ) {
            queued_task moved = std::move( *fwd );
            queue_.erase( fwd );
            queue_.push_back( std::move( moved ) );
        }
        return &queue_.back();
    }
    return nullptr;
}

bool async_save_writer_impl::enqueue_file_write( const std::filesystem::path &path,
        std::shared_ptr<const std::string> payload, const bool atomic,
        std::function<void()> on_path_drained )
{
    return enqueue_plain( path, std::move( payload ), false, atomic, std::move( on_path_drained ) );
}

bool async_save_writer_impl::enqueue_file_delete( const std::filesystem::path &path,
        std::function<void()> on_path_drained )
{
    return enqueue_plain( path, {}, true, false, std::move( on_path_drained ) );
}

bool async_save_writer_impl::enqueue_plain( const std::filesystem::path &path,
        std::shared_ptr<const std::string> payload, const bool is_delete, const bool atomic,
        std::function<void()> on_path_drained )
{
    const std::string pkey = normalize_save_path_key( path );
    if( pkey.empty() ) {
        return false;
    }
    if( !is_delete && !payload ) {
        payload = std::make_shared<const std::string>();
    }
    const std::size_t incoming_bytes = ( !is_delete && payload ) ? payload->size() : 0;

    std::unique_lock<std::mutex> lock( mutex_ );
    cata_assert( !worker_started_ || std::this_thread::get_id() != worker_id_ );
    if( stopping_ ) {
        return false;
    }
    wait_for_backpressure_locked( lock, incoming_bytes );
    if( stopping_ ) {
        return false;
    }
    ensure_worker_started_locked();

    record_pending_entry_locked( pkey, std::string(), payload, is_delete );
    supersede_failed_entry_locked( pkey, std::string() );

    if( queued_task *const existing =
            move_queued_task_to_back_locked( pkey, false, queued_task::kind_t::file_write ) ) {
        pending_bytes_ -= std::min( pending_bytes_, existing->file_bytes );
        existing->kind = is_delete ? queued_task::kind_t::file_delete
                         : queued_task::kind_t::file_write;
        existing->file_payload = std::move( payload );
        existing->file_bytes = incoming_bytes;
        existing->atomic = atomic;
        if( on_path_drained ) {
            existing->on_drained.push_back( std::move( on_path_drained ) );
        }
        pending_bytes_ += incoming_bytes;
        ++coalesced_ops_;
        cv_.notify_one();
        return true;
    }

    queued_task task;
    task.kind = is_delete ? queued_task::kind_t::file_delete : queued_task::kind_t::file_write;
    task.target_path = path;
    task.path_key = pkey;
    task.file_payload = std::move( payload );
    task.file_bytes = incoming_bytes;
    task.atomic = atomic;
    if( on_path_drained ) {
        task.on_drained.push_back( std::move( on_path_drained ) );
    }
    queue_.push_back( std::move( task ) );
    pending_bytes_ += incoming_bytes;
    ++path_states_[pkey].queued;
    cv_.notify_one();
    return true;
}

bool async_save_writer_impl::enqueue_zzip_batch( const std::filesystem::path &zzip_path,
        const std::filesystem::path &dict_path, std::vector<zzip_entry_op> ops,
        const double compact_bloat_factor, std::function<void()> on_path_drained )
{
    return enqueue_archive_batch( queued_task::kind_t::zzip_batch, zzip_path, dict_path,
                                  std::move( ops ), compact_bloat_factor,
                                  std::move( on_path_drained ) );
}

bool async_save_writer_impl::enqueue_zzip_stack_batch( const std::filesystem::path &stack_dir,
        const std::filesystem::path &dict_path, std::vector<zzip_entry_op> ops,
        const double compact_bloat_factor, std::function<void()> on_path_drained )
{
    return enqueue_archive_batch( queued_task::kind_t::zzip_stack_batch, stack_dir, dict_path,
                                  std::move( ops ), compact_bloat_factor,
                                  std::move( on_path_drained ) );
}

bool async_save_writer_impl::enqueue_archive_batch( const queued_task::kind_t kind,
        const std::filesystem::path &zzip_path,
        const std::filesystem::path &dict_path, std::vector<zzip_entry_op> ops,
        const double compact_bloat_factor, std::function<void()> on_path_drained )
{
    const std::string pkey = normalize_save_path_key( zzip_path );
    if( pkey.empty() ) {
        return false;
    }
    if( ops.empty() ) {
        if( on_path_drained ) {
            on_path_drained();
        }
        return true;
    }

    std::size_t incoming_bytes = 0;
    for( zzip_entry_op &op : ops ) {
        if( !op.remove ) {
            if( !op.payload ) {
                op.payload = std::make_shared<const std::string>();
            }
            incoming_bytes += op.payload->size();
        }
    }

    std::unique_lock<std::mutex> lock( mutex_ );
    cata_assert( !worker_started_ || std::this_thread::get_id() != worker_id_ );
    if( stopping_ ) {
        return false;
    }
    wait_for_backpressure_locked( lock, incoming_bytes );
    if( stopping_ ) {
        return false;
    }
    ensure_worker_started_locked();

    queued_task *existing = move_queued_task_to_back_locked( pkey, true, kind );
    const bool can_coalesce = existing != nullptr;
    queued_task local_task;
    queued_task &target = can_coalesce ? *existing : local_task;
    if( on_path_drained ) {
        target.on_drained.push_back( std::move( on_path_drained ) );
    }
    if( !can_coalesce ) {
        target.kind = kind;
        target.target_path = zzip_path;
        target.path_key = pkey;
        target.dict_path = dict_path;
        target.compact_bloat_factor = compact_bloat_factor;
    } else {
        if( !dict_path.empty() ) {
            target.dict_path = dict_path;
        }
        if( compact_bloat_factor >= 0.0 ) {
            target.compact_bloat_factor = target.compact_bloat_factor < 0.0
                                          ? compact_bloat_factor
                                          : std::min( target.compact_bloat_factor, compact_bloat_factor );
        }
    }

    for( zzip_entry_op &op : ops ) {
        const std::string ekey = normalize_entry_key( op.entry_name );
        const std::size_t entry_bytes = ( !op.remove && op.payload ) ? op.payload->size() : 0;
        record_pending_entry_locked( pkey, ekey, op.payload, op.remove );
        supersede_failed_entry_locked( pkey, ekey );

        const auto idx_it = target.zzip_entry_index.find( ekey );
        if( idx_it != target.zzip_entry_index.end() ) {
            zzip_queued_entry &slot = target.zzip_ops[idx_it->second];
            pending_bytes_ -= std::min( pending_bytes_, slot.bytes );
            slot.entry_name = std::move( op.entry_name );
            slot.payload = std::move( op.payload );
            slot.bytes = entry_bytes;
            slot.remove = op.remove;
            slot.remove_only_if_exists = op.remove_only_if_exists;
            pending_bytes_ += entry_bytes;
            ++coalesced_ops_;
        } else {
            const std::size_t idx = target.zzip_ops.size();
            target.zzip_ops.push_back( zzip_queued_entry{
                std::move( op.entry_name ), ekey, std::move( op.payload ), entry_bytes,
                op.remove, op.remove_only_if_exists } );
            target.zzip_entry_index.emplace( ekey, idx );
            pending_bytes_ += entry_bytes;
        }
    }

    if( !can_coalesce ) {
        queue_.push_back( std::move( local_task ) );
        ++path_states_[pkey].queued;
    }
    cv_.notify_one();
    return true;
}

pending_lookup_status async_save_writer_impl::lookup_pending( const std::filesystem::path &path,
        const std::filesystem::path &entry_name, std::shared_ptr<const std::string> &out ) const
{
    const std::string pkey = normalize_save_path_key( path );
    const std::string ekey = normalize_entry_key( entry_name );
    std::scoped_lock<std::mutex> lock( mutex_ );
    const auto pit = pending_entries_.find( pkey );
    if( pit == pending_entries_.end() ) {
        return pending_lookup_status::not_pending;
    }
    const auto eit = pit->second.find( ekey );
    if( eit == pit->second.end() ) {
        return pending_lookup_status::not_pending;
    }
    if( eit->second.remove ) {
        out.reset();
        return pending_lookup_status::pending_delete;
    }
    out = eit->second.payload;
    return pending_lookup_status::payload_ready;
}

bool async_save_writer_impl::has_pending_path( const std::filesystem::path &path ) const
{
    const std::string pkey = normalize_save_path_key( path );
    std::scoped_lock<std::mutex> lock( mutex_ );
    const auto it = path_states_.find( pkey );
    if( it != path_states_.end() && ( it->second.queued > 0 || it->second.in_flight > 0 ) ) {
        return true;
    }
    const auto fit = failed_entries_.find( pkey );
    return fit != failed_entries_.end() && !fit->second.empty();
}

bool async_save_writer_impl::flush_path( const std::filesystem::path &path )
{
    const std::string pkey = normalize_save_path_key( path );
    std::unique_lock<std::mutex> lock( mutex_ );
    cata_assert( !worker_started_ || std::this_thread::get_id() != worker_id_ );
    requeue_failed_for_path_locked( pkey );
    drained_cv_.wait( lock, [this, &pkey]() {
        const auto it = path_states_.find( pkey );
        return it == path_states_.end() ||
               ( it->second.queued == 0 && it->second.in_flight == 0 );
    } );
    const bool has_failed = failed_entries_.count( pkey ) > 0 && !failed_entries_[pkey].empty();
    const bool has_err = path_errors_.count( pkey ) > 0;
    return !has_failed && !has_err;
}

bool async_save_writer_impl::flush()
{
    std::unique_lock<std::mutex> lock( mutex_ );
    cata_assert( !worker_started_ || std::this_thread::get_id() != worker_id_ );
    requeue_all_failed_locked();
    drained_cv_.wait( lock, [this]() {
        return queue_.empty() && in_flight_ops_ == 0;
    } );
    const bool ok = failed_entries_.empty() && path_errors_.empty() && !unacked_failure_;
    if( ok ) {
        error_latched_ = false;
    }
    return ok;
}

bool async_save_writer_impl::flush_for_terminate(
    const std::chrono::milliseconds timeout ) noexcept
{
    try {
        std::unique_lock<std::mutex> lock( mutex_, std::try_to_lock );
        if( !lock.owns_lock() ) {
            return false;
        }
        if( !worker_started_ || std::this_thread::get_id() == worker_id_ ) {
            return false;
        }
        if( test_pause_count_ > 0 ) {
            test_pause_count_ = 0;
            cv_.notify_all();
        }
        return drained_cv_.wait_for( lock, timeout, [this]() {
            return queue_.empty() && in_flight_ops_ == 0;
        } );
    } catch( ... ) {
        return false;
    }
}

void async_save_writer_impl::note_generation_committed(
    const std::uint64_t generation ) noexcept
{
    std::uint64_t prev = committed_generation_.load( std::memory_order_relaxed );
    while( prev < generation &&
           !committed_generation_.compare_exchange_weak(
               prev, generation, std::memory_order_release, std::memory_order_relaxed ) ) {
    }
}

std::uint64_t async_save_writer_impl::committed_generation() const noexcept
{
    return committed_generation_.load( std::memory_order_acquire );
}

void async_save_writer_impl::reset_committed_generation() noexcept
{
    committed_generation_.store( 0, std::memory_order_release );
}

bool async_save_writer_impl::has_error() const
{
    std::scoped_lock<std::mutex> lock( mutex_ );
    return error_latched_ || !failed_entries_.empty();
}

bool async_save_writer_impl::has_failed_entries() const
{
    std::scoped_lock<std::mutex> lock( mutex_ );
    return !failed_entries_.empty();
}

std::string async_save_writer_impl::take_last_error()
{
    std::scoped_lock<std::mutex> lock( mutex_ );
    error_latched_ = !failed_entries_.empty();
    if( failed_entries_.empty() ) {
        unacked_failure_ = false;
        path_errors_.clear();
    }
    return std::exchange( last_error_, std::string() );
}

void async_save_writer_impl::retry_failed()
{
    std::scoped_lock<std::mutex> lock( mutex_ );
    requeue_all_failed_locked();
}

save_writer_status async_save_writer_impl::inspect() const
{
    std::scoped_lock<std::mutex> lock( mutex_ );
    std::size_t failed_cnt = 0;
    for( const auto &[pkey, entries] : failed_entries_ ) {
        failed_cnt += entries.size();
    }
    return { queue_.size(), in_flight_ops_, pending_bytes_,
             completed_batches_, coalesced_ops_, failed_ops_,
             failed_cnt, worker_started_ };
}

} // namespace ccb::session::async_save_detail
