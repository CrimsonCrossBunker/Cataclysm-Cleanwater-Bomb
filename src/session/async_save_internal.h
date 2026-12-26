#pragma once
#ifndef CATA_SRC_SESSION_ASYNC_SAVE_INTERNAL_H
#define CATA_SRC_SESSION_ASYNC_SAVE_INTERNAL_H

#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <filesystem>
#include <functional>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

#include "sim/session/save_writer_port.h"

class zzip_rw_context;

namespace ccb::session::async_save_detail
{

constexpr int kMaxAutoRetries = 2;
constexpr int kRetryBaseDelayMs = 15;

struct zzip_queued_entry {
    std::filesystem::path entry_name;
    std::string entry_key;
    std::shared_ptr<const std::string> payload;
    std::size_t bytes = 0;
    bool remove = false;
    bool remove_only_if_exists = false;
};

struct queued_task {
    enum class kind_t {
        file_write,
        file_delete,
        zzip_batch,
        zzip_stack_batch,
    };

    kind_t kind = kind_t::file_write;
    std::filesystem::path target_path;
    std::string path_key;
    std::filesystem::path dict_path;
    double compact_bloat_factor = ccb::domains::savegame::kDefaultZzipCompactBloatFactor;
    std::shared_ptr<const std::string> file_payload;
    std::size_t file_bytes = 0;
    bool atomic = true;
    int retry_count = 0;
    std::vector<zzip_queued_entry> zzip_ops;
    std::unordered_map<std::string, std::size_t> zzip_entry_index;
    std::vector<std::function<void()>> on_drained;
};

struct io_test_hooks {
    // Return non-empty error message to simulate an I/O failure for `target_path`.
    std::function<std::string( const std::filesystem::path &target_path )> inject_failure;
    // Invoked on the worker thread right before atomic rename onto `target_path`.
    std::function<void( const std::filesystem::path &tmp_path,
                        const std::filesystem::path &target_path )> before_rename;
};

std::string normalize_entry_key( const std::filesystem::path &entry_name );
std::filesystem::path make_tmp_path( const std::filesystem::path &target );

bool write_raw_file_atomic( const std::filesystem::path &target,
                            const std::string &bytes,
                            bool atomic,
                            const io_test_hooks &hooks,
                            std::string &error_out );

bool delete_raw_file( const std::filesystem::path &target,
                      const io_test_hooks &hooks,
                      std::string &error_out );

inline bool is_archive_batch_kind( const queued_task::kind_t kind ) noexcept
{
    return kind == queued_task::kind_t::zzip_batch ||
           kind == queued_task::kind_t::zzip_stack_batch;
}

bool execute_zzip_batch_atomic( const queued_task &work,
                                zzip_rw_context &rw_ctx,
                                const io_test_hooks &hooks,
                                std::string &error_out );

bool execute_zzip_stack_batch( const queued_task &work,
                               zzip_rw_context &rw_ctx,
                               const io_test_hooks &hooks,
                               std::string &error_out );

class async_save_writer_impl final : public ccb::domains::savegame::ISaveWriterPort
{
    public:
        explicit async_save_writer_impl( std::size_t max_pending_bytes );
        ~async_save_writer_impl() noexcept override;

        bool enqueue_file_write( const std::filesystem::path &path,
                                 std::shared_ptr<const std::string> payload,
                                 bool atomic,
                                 std::function<void()> on_path_drained ) override;

        bool enqueue_file_delete( const std::filesystem::path &path,
                                  std::function<void()> on_path_drained ) override;

        bool enqueue_zzip_batch( const std::filesystem::path &zzip_path,
                                 const std::filesystem::path &dict_path,
                                 std::vector<ccb::domains::savegame::zzip_entry_op> ops,
                                 double compact_bloat_factor,
                                 std::function<void()> on_path_drained ) override;

        bool enqueue_zzip_stack_batch( const std::filesystem::path &stack_dir,
                                       const std::filesystem::path &dict_path,
                                       std::vector<ccb::domains::savegame::zzip_entry_op> ops,
                                       double compact_bloat_factor,
                                       std::function<void()> on_path_drained ) override;

        ccb::domains::savegame::pending_lookup_status lookup_pending(
            const std::filesystem::path &path,
            const std::filesystem::path &entry_name,
            std::shared_ptr<const std::string> &out ) const override;

        bool has_pending_path( const std::filesystem::path &path ) const override;
        bool flush_path( const std::filesystem::path &path ) override;
        bool flush() override;
        bool flush_for_terminate( std::chrono::milliseconds timeout ) noexcept override;
        void note_generation_committed( std::uint64_t generation ) noexcept override;
        std::uint64_t committed_generation() const noexcept override;
        void reset_committed_generation() noexcept override;
        bool has_error() const override;
        bool has_failed_entries() const override;
        std::string take_last_error() override;
        void retry_failed() override;
        ccb::domains::savegame::save_writer_status inspect() const override;

        void pause_for_test();
        void resume_for_test();
        void set_failure_injector(
            std::function<std::string( const std::filesystem::path & )> injector );
        void set_before_rename_hook(
            std::function<void( const std::filesystem::path &, const std::filesystem::path & )> hook );

    private:
        struct pending_entry_state {
            std::uint64_t generation = 0;
            std::shared_ptr<const std::string> payload;
            bool remove = false;
            bool failed = false;
        };

        struct path_activity {
            std::size_t queued = 0;
            std::size_t in_flight = 0;
            std::vector<std::function<void()>> on_drained;
        };

        void ensure_worker_started_locked();
        void wait_for_backpressure_locked( std::unique_lock<std::mutex> &lock,
                                           std::size_t incoming_bytes );
        std::uint64_t record_pending_entry_locked( const std::string &pkey,
                const std::string &ekey,
                std::shared_ptr<const std::string> payload,
                bool remove );
        void supersede_failed_entry_locked( const std::string &pkey, const std::string &ekey );
        void park_failed_task_locked( queued_task work );
        void requeue_failed_for_path_locked( const std::string &pkey );
        void requeue_all_failed_locked();
        queued_task *move_queued_task_to_back_locked( const std::string &pkey, bool archive_match,
                queued_task::kind_t archive_kind );
        bool enqueue_plain( const std::filesystem::path &path,
                            std::shared_ptr<const std::string> payload,
                            bool is_delete,
                            bool atomic,
                            std::function<void()> on_path_drained );
        bool enqueue_archive_batch( queued_task::kind_t kind,
                                    const std::filesystem::path &archive_path,
                                    const std::filesystem::path &dict_path,
                                    std::vector<ccb::domains::savegame::zzip_entry_op> ops,
                                    double compact_bloat_factor,
                                    std::function<void()> on_path_drained );
        void shutdown() noexcept;
        void pop_next_task_locked( queued_task &work,
                                   std::vector<std::pair<std::string, std::uint64_t>> &batch_gens,
                                   std::size_t &work_bytes,
                                   io_test_hooks &hooks_copy );
        static bool execute_queued_task( const queued_task &work, zzip_rw_context &rw_ctx,
                                         const io_test_hooks &hooks, std::string &error_msg );
        void record_succeeded_batch_locked(
            const std::string &pkey,
            const std::vector<std::pair<std::string, std::uint64_t>> &batch_gens );
        void record_failed_batch_locked(
            queued_task &work, const std::string &pkey,
            const std::vector<std::pair<std::string, std::uint64_t>> &batch_gens,
            const std::string &error_msg );
        void complete_task_and_notify(
            queued_task &work,
            const std::vector<std::pair<std::string, std::uint64_t>> &batch_gens,
            std::size_t work_bytes, bool ok, const std::string &error_msg ) noexcept;
        void worker_loop() noexcept;

        const std::size_t max_pending_bytes_;
        mutable std::mutex mutex_;
        std::condition_variable cv_;
        std::condition_variable drained_cv_;
        std::condition_variable space_cv_;
        std::condition_variable worker_idle_cv_;
        std::deque<queued_task> queue_;
        std::unordered_map<std::string, std::unordered_map<std::string, pending_entry_state>>
                pending_entries_;
        std::unordered_map<std::string, queued_task> failed_tasks_;
        std::unordered_map<std::string, std::unordered_set<std::string>> failed_entries_;
        std::unordered_map<std::string, path_activity> path_states_;
        std::unordered_map<std::string, std::string> path_errors_;
        io_test_hooks hooks_;
        std::size_t in_flight_ops_ = 0;
        std::size_t pending_bytes_ = 0;
        std::size_t completed_batches_ = 0;
        std::size_t coalesced_ops_ = 0;
        std::size_t failed_ops_ = 0;
        std::uint64_t next_generation_ = 0;
        int test_pause_count_ = 0;
        bool worker_started_ = false;
        bool worker_idle_ = true;
        bool stopping_ = false;
        bool error_latched_ = false;
        bool unacked_failure_ = false;
        std::string last_error_;
        std::atomic<std::uint64_t> committed_generation_{ 0 };
        std::thread::id worker_id_;
        std::thread worker_;
};

} // namespace ccb::session::async_save_detail

#endif // CATA_SRC_SESSION_ASYNC_SAVE_INTERNAL_H
