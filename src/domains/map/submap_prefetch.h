#pragma once
#ifndef CATA_SRC_SUBMAP_PREFETCH_H
#define CATA_SRC_SUBMAP_PREFETCH_H

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <memory>
#include <optional>

#include "domains/systems/coordinates.h"
#include "domains/map/point.h"

class byte_budget;

// Background submap quad I/O prefetcher.
//
// Worker thread does ONLY disk read + zzip decompression, producing the raw
// JSON bytes of an OMT quad ".map" file. It never touches any game global:
// all paths/flags are resolved on the main thread and captured in the request.
// The main thread later parses+deserializes those bytes (see
// mapbuffer::unserialize_submaps), the only thread-safe place to build submaps.
//
// Reads are served nearest-the-player first (priority), and buffered results are
// bounded by both locality and explicit count/byte admission. Requests, take,
// pause and clear belong to the owner; the worker only publishes owned bytes.
class submap_prefetcher
{
    public:
        // A self-contained unit of work. All fields resolved on the main thread.
        struct request_t {
            tripoint_abs_omt om;
            // Compressed world: zzip archive + dictionary + entry name.
            std::filesystem::path zzip_path;
            std::filesystem::path dict_path;
            std::filesystem::path entry_name;
            // Uncompressed world: direct .map path.
            std::filesystem::path quad_path;
            bool compressed = false;
        };

        struct data {
            std::shared_ptr<const char[]> bytes;
            std::size_t size = 0;
        };
        struct status {
            std::size_t queued;
            std::size_t pending;
            std::size_t ready;
            std::size_t budget_bytes;
            std::size_t publication_failures;
        };

        submap_prefetcher();
        // The budget must outlive the prefetcher AND every handed-off buffer.
        // The default shares 32 MiB across all prefetch owners and ZSTD contexts.
        explicit submap_prefetcher( byte_budget &budget, std::size_t max_entries );
        status inspect() const;
        ~submap_prefetcher();

        submap_prefetcher( const submap_prefetcher & ) = delete;
        submap_prefetcher &operator=( const submap_prefetcher & ) = delete;

        // Enqueue a quad for background reading. `priority` is the quad's distance
        // (in submaps) from the player; the worker always serves the smallest
        // priority first, so the edges we are about to cross are read before the
        // far frontier. Deduplicated against queued / in-flight / completed work.
        bool request( const request_t &req, int priority );

        // If the quad's bytes are ready, transfer immutable ownership; the entry
        // is removed. nullopt if not ready / not requested / read failed.
        std::optional<data> take( const tripoint_abs_omt &om );

        // Drop every queued/completed/in-flight quad whose horizontal (Chebyshev)
        // distance from `center` exceeds `max_dist` OMTs. Called on each shift
        // to release the stale frontier when turning or doubling back. Count and
        // byte admission additionally bound large prefetch distances.
        void evict_beyond( const tripoint_abs_omt &center, int max_dist );

        // Drop all work. Call before world teardown/save so the main thread never
        // consumes bytes for a world that is changing.
        void clear();

        // Pause/resume the worker around main-thread writes to the same zzip
        // archives (mapbuffer::save). pause() blocks until the worker has parked
        // and released every cached archive handle, so the save path is the sole
        // writer. Buffered bytes are invalidated before writes can begin.
        // Reentrant via a counter; resume when it returns to zero. Use the
        // scoped guard below rather than calling these directly.
        void pause();
        void resume();

        // Block prefetch reads ONLY for `archive_or_quad_path` while an async writer
        // owns writes to that path; other segments continue prefetching. Returns a
        // thread-safe callback that unblocks `archive_or_quad_path` (safe even after
        // this submap_prefetcher has been destroyed).
        std::function<void()> block_archive_path( const std::filesystem::path &path );
        void unblock_archive_path( const std::filesystem::path &path );
        bool is_archive_blocked( const std::filesystem::path &path ) const;

    private:
        struct impl;
        std::shared_ptr<impl> impl_;
};

// Scoped pause: blocks the prefetch worker (and forces it to release its cached
// archive handles) for the lifetime of this object. Use around main-thread writes
// to the map archives so the worker is never reading an archive the save path is
// rewriting. Exception-safe: resumes on scope exit even if the guarded code throws.
class scoped_prefetch_pause
{
    public:
        explicit scoped_prefetch_pause( submap_prefetcher &owner ) : owner_( owner ) {
            owner_.pause();
        }
        ~scoped_prefetch_pause() {
            owner_.resume();
        }
        scoped_prefetch_pause( const scoped_prefetch_pause & ) = delete;
        scoped_prefetch_pause &operator=( const scoped_prefetch_pause & ) = delete;
    private:
        submap_prefetcher &owner_;
};

#endif // CATA_SRC_SUBMAP_PREFETCH_H
