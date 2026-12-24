#pragma once
#ifndef CATA_SRC_SIM_SESSION_SAVE_WRITER_PORT_H
#define CATA_SRC_SIM_SESSION_SAVE_WRITER_PORT_H

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <filesystem>
#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace ccb::sim
{
class WorldRuntime;
} // namespace ccb::sim

namespace ccb::domains::savegame
{

constexpr std::size_t kDefaultMaxPendingSaveBytes = 128U * 1024U * 1024U;
constexpr double kDefaultZzipCompactBloatFactor = 2.0;

/**
 * Single entry update queued inside a compressed zzip archive batch.
 */
struct zzip_entry_op {
    std::filesystem::path entry_name;
    std::shared_ptr<const std::string> payload;
    bool remove = false;
    bool remove_only_if_exists = false;
};

/**
 * Result of checking the in-memory write-behind buffer for an uncommitted file or archive entry.
 */
enum class pending_lookup_status {
    not_pending,
    payload_ready,
    pending_delete,
};

struct save_writer_status {
    std::size_t queued_ops = 0;
    std::size_t in_flight_ops = 0;
    std::size_t pending_bytes = 0;
    std::size_t completed_batches = 0;
    std::size_t coalesced_ops = 0;
    std::size_t failed_ops = 0;
    std::size_t failed_entries = 0;
    bool worker_alive = false;
};

/**
 * Pure-L1 asynchronous write-behind save port owned per WorldRuntime (implemented in L2).
 *
 * Contract:
 * - Same target path executes strictly in FIFO order; redundant unpopped overwrites coalesce.
 * - Failed writes retain their entries in the read-through buffer (`lookup_pending`) until a
 *   subsequent write succeeds, so callers never silently lose uncommitted save data.
 * - Drain callbacks (`on_path_drained`) run on the worker thread and MUST NOT call back into
 *   any enqueue/flush method on the same writer (would deadlock).
 */
class ISaveWriterPort
{
    public:
        using status = save_writer_status;

        virtual ~ISaveWriterPort() noexcept = default;

        virtual bool enqueue_file_write( const std::filesystem::path &path,
                                         std::shared_ptr<const std::string> payload,
                                         bool atomic = true,
                                         std::function<void()> on_path_drained = {} ) = 0;

        virtual bool enqueue_file_delete( const std::filesystem::path &path,
                                          std::function<void()> on_path_drained = {} ) = 0;

        virtual bool enqueue_zzip_batch( const std::filesystem::path &zzip_path,
                                         const std::filesystem::path &dict_path,
                                         std::vector<zzip_entry_op> ops,
                                         double compact_bloat_factor = kDefaultZzipCompactBloatFactor,
                                         std::function<void()> on_path_drained = {} ) = 0;

        virtual bool enqueue_zzip_stack_batch( const std::filesystem::path &stack_dir,
                                               const std::filesystem::path &dict_path,
                                               std::vector<zzip_entry_op> ops,
                                               double compact_bloat_factor = 3.0,
                                               std::function<void()> on_path_drained = {} ) = 0;

        virtual pending_lookup_status lookup_pending( const std::filesystem::path &path,
                const std::filesystem::path &entry_name,
                std::shared_ptr<const std::string> &out ) const = 0;

        virtual bool has_pending_path( const std::filesystem::path &path ) const = 0;

        [[nodiscard]] virtual bool flush_path( const std::filesystem::path &path ) = 0;

        [[nodiscard]] virtual bool flush() = 0;

        virtual bool flush_for_terminate( std::chrono::milliseconds timeout ) noexcept = 0;

        virtual void note_generation_committed( std::uint64_t generation ) noexcept = 0;
        virtual std::uint64_t committed_generation() const noexcept = 0;
        virtual void reset_committed_generation() noexcept {}

        virtual bool has_error() const = 0;
        virtual bool has_failed_entries() const = 0;
        virtual std::string take_last_error() = 0;
        virtual void retry_failed() = 0;
        virtual status inspect() const = 0;
};

/**
 * L2 backend factory registered once by session startup; pure L0/L1 builds run cleanly without it.
 */
class ISaveWriterBackend
{
    public:
        virtual ~ISaveWriterBackend() noexcept = default;
        virtual std::shared_ptr<ISaveWriterPort> create_writer(
            std::size_t max_pending_bytes ) = 0;
        virtual void flush_all_for_terminate( std::chrono::milliseconds timeout ) noexcept = 0;
        virtual ISaveWriterPort *active_file_sink() const noexcept {
            return nullptr;
        }
        virtual ISaveWriterPort *swap_active_file_sink( ISaveWriterPort * ) noexcept {
            return nullptr;
        }
};

/** Canonical path key shared across save writer and submap prefetcher. */
std::string normalize_save_path_key( const std::filesystem::path &path );

void register_save_writer_backend( ISaveWriterBackend *backend ) noexcept;
ISaveWriterBackend *save_writer_backend() noexcept;

/** Return (and lazily initialize via the L2 backend) the per-world writer, or nullptr if unregistered. */
ISaveWriterPort *get_save_writer_or_null( ccb::sim::WorldRuntime &wr );

/** Return the per-world writer if already initialized, or nullptr. */
ISaveWriterPort *find_save_writer( ccb::sim::WorldRuntime *wr );

/** Flush pending background saves on `wr` if initialized; returns false on any unrecovered I/O error. */
[[nodiscard]] bool flush_async_saves( ccb::sim::WorldRuntime *wr );

/** Bounded, deadlock-safe terminate flush across all live writers (no-op if no L2 backend). */
void flush_all_async_saves_on_terminate(
    std::chrono::milliseconds timeout = std::chrono::milliseconds( 2000 ) ) noexcept;

/**
 * Thread-local RAII sink redirecting `write_to_file` auxiliary save payloads on the calling
 * thread into `ISaveWriterPort` while an asynchronous save pass is active.
 */
ISaveWriterPort *active_async_file_sink() noexcept;

class scoped_async_file_sink
{
    public:
        explicit scoped_async_file_sink( ISaveWriterPort *writer ) noexcept;
        ~scoped_async_file_sink() noexcept;
        scoped_async_file_sink( const scoped_async_file_sink & ) = delete;
        scoped_async_file_sink &operator=( const scoped_async_file_sink & ) = delete;
    private:
        ISaveWriterPort *previous_ = nullptr;
};

/** Per-world generational consistency & deferred async save completion tracking (sim-thread owned). */
struct pending_async_save_record {
    std::uint64_t generation = 0;
    int moves_snapshot = 0;
    bool platform_ok = true;
    bool manual_quicksave = false;
    bool discard_dimension_rollback = false;
    std::string platform_error;
};

struct save_generation_state {
    std::uint64_t current_generation = 0;
    std::uint64_t loaded_master_generation = 0;
    std::uint64_t loaded_player_generation = 0;
    std::uint64_t loaded_dimension_generation = 0;
    std::uint64_t pending_async_gen = 0;
    int pending_moves_snapshot = 0;
    int last_committed_moves_snapshot = 0;
    bool pending_platform_ok = true;
    bool pending_manual_quicksave = false;
    bool pending_discard_dimension_rollback = false;
    std::string pending_platform_error;
    std::deque<pending_async_save_record> pending_async_saves;
};

save_generation_state &get_save_generation_state( const ccb::sim::WorldRuntime *wr );
void reset_save_generation_state( const ccb::sim::WorldRuntime *wr );

/** True if `path` has a pending write in `wr`'s async save writer (or active sink). */
bool has_pending_async_save_path( const ccb::sim::WorldRuntime *wr,
                                  const std::filesystem::path &path );

} // namespace ccb::domains::savegame

#endif // CATA_SRC_SIM_SESSION_SAVE_WRITER_PORT_H
