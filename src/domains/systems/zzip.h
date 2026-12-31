#pragma once
#ifndef CATA_SRC_ZZIP_H
#define CATA_SRC_ZZIP_H

#include <cstdint>

#include <cstddef>
#include <filesystem>
#include <memory>
#include <optional>
#include <string_view>
#include <unordered_set>
#include <vector>

#include "domains/systems/flexbuffer_json.h"

class mmap_file;
class byte_budget;
class zzip_rw_context;
struct std_fs_path_hash;
/**
 * A 'zstandard zip'. A basic implementation of an archive consisting of independently decompressable entries.
 * The archive is implemented as concatenated zstd frames with a flexbuffer footer describing the contents.
 * The first frame contains a length and checksum for the footer, to help detect corruption.
 * Limited metadata about each file is encoded as skippable zstd frames before each compressed frame.
 * The root of a flexbuffer is the end of the buffer, so putting it at the end of the file means we don't have
 * to store any metadata about where it is or how long it is.
 *
 * +-------------------+-------------------+
 * | footer len & hash | 12345, 0x12345678 |
 * +-------------------+-------------------+
 * |     file name     | `cows/steak.json` |
 * +-------------------+-------------------+
 * |  compressed hash  |   `0xDEADBEEF`    |
 * +-------------------+-------------------+
 * |  compressed file  | zstd binary data  |
 * +-------------------+-------------------+
 * |       <repeated file entries>         |
 * +-------------------+-------------------+
 * |    empty bytes    |                   |
 * +-------------------+-------------------+
 * | flexbuffer footer | flexbuffer data   |
 * +-------------------+-------------------+
 *
 * The zstd cli can decompress files consistenting of concatenated frames, so with some clever scripting
 * one can recover the content without needing to run the game or use the zzip api.
 *
 * zzips are append-only. When new entries are written or old entries replaced, the new data is appended after
 * the last compressed frame, and a new footer written to the end of the file. If a zzip is corrupted, data can
 * be recovered by linearly scanning the zzip and recovering each file entry from the filename, hash, and compressed
 * frame. The hash is used to verify the integrity of the compressed frame to check for truncation.
 */
class zzip
{
        zzip( std::shared_ptr<mmap_file> file, JsonObject footer );
        zzip( std::shared_ptr<const mmap_file> ro_file, JsonObject footer );

    public:
        ~zzip() noexcept;

        zzip( zzip && ) noexcept /* = default */;
        zzip &operator=( zzip && ) noexcept /* = default */;

        /**
         * Create a zzip at the given path, using the given dictionary to de/compress files in the zzip.
         * The same dictionary must be used every time the zzip is loaded.
         * A dictionary can either be arbitrary reference data or a dictionary created with the zstd cli.
         * See https://github.com/facebook/zstd/blob/dev/programs/README.md#dictionary-builder-in-command-line-interface
         * for more details.
         */
        static std::optional<zzip> load( std::filesystem::path const &path,
                                         std::filesystem::path const &dictionary = {} );

        /**
         * Loads a zzip from the given file, using the given dictionary to de/compress files in the zzip.
         * The same dictionary must be used every time the zzip is loaded.
         * A dictionary can either be arbitrary reference data or a dictionary created with the zstd cli.
         * See https://github.com/facebook/zstd/blob/dev/programs/README.md#dictionary-builder-in-command-line-interface
         * for more details.
         */
        static std::optional<zzip> load( std::shared_ptr<mmap_file> file,
                                         std::filesystem::path const &dictionary = {} );

        /**
         * Thread-safe variants of load() that store ZSTD compression and
         * decompression contexts inside the caller-owned `rw_ctx` rather than
         * the process-global cache. Safe to use on a dedicated background I/O thread.
         */
        static std::optional<zzip> load_with_context( std::filesystem::path const &path,
                std::filesystem::path const &dictionary,
                zzip_rw_context &rw_ctx );
        static std::optional<zzip> load_with_context( std::shared_ptr<mmap_file> file,
                std::filesystem::path const &dictionary,
                zzip_rw_context &rw_ctx );

        /**
         * Opens an archive for READ-ONLY access from a background (non-main) thread
         * WITHOUT touching the process-global ZSTD context cache, which is not
         * synchronized. The returned zzip's internal ZSTD context is null, so the
         * caller MUST decompress only via get_file_with_dctx / get_file_to_with_dctx
         * passing its own private DCtx — calling get_file / add_file on it will crash.
         * Returns nullopt if the archive is missing or its footer needs recovery
         * (recovery needs a compression context; the main thread handles that on its
         * own synchronous load path).
         */
        static std::optional<zzip> load_readonly_unshared( std::filesystem::path const &path );
        static std::optional<zzip> load_readonly( std::filesystem::path const &path,
                std::filesystem::path const &dictionary = {} );

        /**
         * Create / destroy a private ZSTD_DCtx with `dictionary` loaded, for use with
         * get_file_with_dctx on a background thread that must not share the global
         * context. Returns the ZSTD_DCtx as a void* (keeps zstd out of this header).
         * Pass the same dictionary path the archive was created with. destroy frees it.
         */
        // Optional budget includes all ZSTD allocations (context/dictionary/
        // scratch); it must outlive the context. Returns nullptr on failure.
        static void *create_private_dctx( std::filesystem::path const &dictionary,
                                          byte_budget *budget = nullptr );
        static void destroy_private_dctx( void *dctx );

        /**
         * Writes the given file contents under the given file path into the zzip.
         * Returns true on success, false on any error.
         *
         * This should really take a std::range<const std::byte> instead of a std::string_view, but
         * we can't until c++20.
         */
        bool add_file( std::filesystem::path const &zzip_relative_path, std::string_view content );

        /**
         * Directly copies compressed entries from one zzip to another, keeping the same path.
         * If `from` was not opened with the same dictionary, the copied files may not be readable.
         */
        bool copy_files( std::vector<std::filesystem::path> const &zzip_relative_paths,
                         zzip const &from, bool shrink_to_fit = false );

        /**
         * Returns true if the zzip contains the given path. Paths are checked through exact string
         * matches. Normalizing paths, and using generic u8 paths, is recommended.
         */
        bool has_file( std::filesystem::path const &zzip_relative_path ) const;

        /**
         * Returns the exact decompressed size of the given file, if it exists in the zzip.
         * Returns 0 otherwise.
         */
        size_t get_file_size( std::filesystem::path const &zzip_relative_path ) const;

        /**
         * Returns the end of the live content in the zzip, i.e. space usage excluding padding
         * and footer.
         */
        size_t get_content_size() const;

        /**
         * Returns the actual file size of the entire zzip including stale entries and metadata.
         */
        size_t get_zzip_size() const;

        /**
         * Returns the compressed file size of the entry including metadata.
         */
        size_t get_entry_size( std::filesystem::path const &zzip_relative_path ) const;

        /**
         * Returns a vector of filesystem paths of the contained entries.
         */
        std::vector<std::filesystem::path> get_entries() const;

        /**
         * Extracts the given file and returns it in a fresh std::vector<std::byte>.
         * Returns an empty vector if it does not exist.
         */
        std::vector<std::byte> get_file( std::filesystem::path const &zzip_relative_path ) const;

        /**
         * Extracts the given file into the given destination.
         * Returns 0 if the file does not exist.
         * Returns 0 if the destination does not have enough space for the file.
         * Returns the size of the decompressed file on success.
         */
        size_t get_file_to( std::filesystem::path const &zzip_relative_path,
                            std::byte *dest,
                            size_t dest_len ) const;

        /**
         * Thread-safe variants of get_file / get_file_to that decompress through a
         * caller-supplied ZSTD_DCtx instead of this zzip's shared (process-global)
         * context. The shared context is not safe for concurrent use, so a background
         * thread must pass its own private DCtx (with the same dictionary loaded as
         * was used to create the archive). `dctx` is a ZSTD_DCtx* (void* here to keep
         * zstd out of this header).
         */
        std::vector<std::byte> get_file_with_dctx( std::filesystem::path const &zzip_relative_path,
                void *dctx ) const;
        size_t get_file_to_with_dctx( std::filesystem::path const &zzip_relative_path,
                                      std::byte *dest, size_t dest_len, void *dctx ) const;

        /**
         * Removes the files from the zzip.
         * Under the hood, this just removes the file entry from the footer. The last
         * written version still exists in the archive. In the event of footer corruption,
         * the deleted files will be recovered on a scan of the file.
         */
        bool delete_files( std::unordered_set<std::filesystem::path, std_fs_path_hash> const
                           &zzip_relative_paths );

        /**
         * Writes a copy of the live/most recent contents of this zzip into the given file.
         * If bloat_factor passed, only writes the copy if the current file is larger than
         * optimal than the given ratio.
         * If bloat_factor is 0, forces a copy even with no expected savings.
         * Returns true on success, false on error.
         */
        bool compact_to( std::filesystem::path const &dest, double bloat_factor = 1.0 );

        /**
         * Writes a copy of the live/most recent contents of this zzip into the given file.
         * Returns true on success, false on error.
         */
        bool compact_to( std::shared_ptr<mmap_file> const &dest ) const;

        /**
         * Tri-state outcome for compaction requests so callers distinguish
         * "archive not bloated enough to compact" from genuine I/O failure.
         */
        enum class compact_status {
            not_needed,
            compacted,
            failed,
        };

        /**
         * Thread-safe variants of compact_to() using caller-owned `rw_ctx`.
         */
        compact_status compact_to_with_context_status( std::filesystem::path const &dest,
                double bloat_factor,
                zzip_rw_context &rw_ctx );
        bool compact_to_with_context( std::filesystem::path const &dest, double bloat_factor,
                                      zzip_rw_context &rw_ctx );
        bool compact_to_with_context( std::shared_ptr<mmap_file> const &dest,
                                      zzip_rw_context &rw_ctx ) const;

        /**
         * Removes all contents and resets to a default initialized empty zzip.
         * Returns true on success, false on error.
         */
        bool clear();

        /**
         * Create a zzip from a folder of existing files.
         * The files in the zzip are indexed based on their relative path inside the folder.
         * See zzip::load for documentation about dictionaries.
         */
        static std::optional<zzip> create_from_folder( std::filesystem::path const &path,
                std::filesystem::path const &folder,
                std::filesystem::path const &dictionary = {} );

        static std::optional<zzip> create_from_folder_with_files( std::filesystem::path const &path,
                std::filesystem::path const &folder,
                const std::vector<std::filesystem::path> &files,
                uint64_t total_file_size,
                std::filesystem::path const &dictionary = {} );
        /**
         * Extract the given zzip's contents into the given folder.
         * The files in the zzip are written into the folder under their relative paths.
         * See zzip::load for documentation about dictionaries.
         */
        static bool extract_to_folder( std::filesystem::path const &path,
                                       std::filesystem::path const &folder,
                                       std::filesystem::path const &dictionary = {} );
        bool extract_to_folder( std::filesystem::path const &folder );

        struct entry_range {
            size_t offset = 0;
            size_t len = 0;
        };

        class pooled_dctx
        {
            public:
                pooled_dctx() noexcept = default;
                pooled_dctx( void *dctx, std::shared_ptr<void> lease ) noexcept
                    : dctx_( dctx ), lease_( std::move( lease ) ) {}
                void *get() const noexcept {
                    return dctx_;
                }
                explicit operator bool() const noexcept {
                    return dctx_ != nullptr;
                }

            private:
                void *dctx_ = nullptr;
                std::shared_ptr<void> lease_;
        };

        static pooled_dctx checkout_dctx( std::filesystem::path const &dictionary = {} );

        /**
         * Allocation-free footer lookup returning {offset, len} for `entry_name`,
         * or std::nullopt if absent. Safe for concurrent read-only calls.
         */
        std::optional<entry_range> find_entry_range( std::string_view entry_name ) const noexcept;

        /**
         * Decompresses an entry directly into `out` in a single allocation without
         * intermediate std::vector<std::byte> copies or footer JsonObject bitsets.
         */
        bool extract_entry_range_to_string_with_dctx( entry_range range, std::string &out,
                void *dctx ) const;
        bool get_file_string_with_dctx( std::string_view entry_name, std::string &out,
                                        void *dctx ) const;
        bool get_file_string( std::string_view entry_name, std::string &out ) const;

        struct compressed_entry;
        struct context_cache;

        /**
         * Returns an unsorted vector describing the live entries and their positions in the file.
         * The internal layout of the entries is undefined.
         * Only really useful for tests.
         * { entry_path, offset, length }
         */
        struct entry_layout {
            std::filesystem::path path;
            size_t offset;
            size_t len;
        };
        std::vector<entry_layout> get_layout() const;

    private:
        static bool write_entry_to_zzip_with_resize(
            zzip &zip, const std::string &file_relative_path,
            const mmap_file &file, size_t content_end,
            uint64_t total_file_size, size_t input_consumed,
            size_t bytes_written, size_t kFixedSizeOverhead,
            size_t &compressed_size );
        JsonObject copy_footer() const;
        size_t ensure_capacity_for( size_t bytes );
        size_t write_file_at( std::string_view filename, std::string_view content, size_t offset,
                              std::optional<uint64_t> force_checksum = std::nullopt );

        bool update_footer( JsonObject const &original_footer, size_t content_end,
                            const std::vector<compressed_entry> &entries, bool shrink_to_fit = false );

        bool rewrite_footer( bool shrink_to_fit = false );

        std::shared_ptr<mmap_file> file_;
        std::shared_ptr<const mmap_file> ro_file_;
        JsonObject footer_;

        const mmap_file *active_file() const noexcept;
        void *file_base_plus( size_t offset ) const;
        const void *ro_file_base_plus( size_t offset ) const;
        size_t file_capacity_at( size_t offset ) const;

        struct context;
        std::unique_ptr<context> ctx_;

        static std::optional<zzip> load_internal( std::shared_ptr<mmap_file> file,
                std::filesystem::path const &dictionary_path, context_cache *cache );
};

/**
 * Caller-owned ZSTD compression/decompression context cache (keyed by dictionary path)
 * for zzip::load_with_context() and zzip::compact_to_with_context().
 */
class zzip_rw_context
{
    public:
        zzip_rw_context();
        ~zzip_rw_context() noexcept;

        zzip_rw_context( const zzip_rw_context & ) = delete;
        zzip_rw_context &operator=( const zzip_rw_context & ) = delete;
        zzip_rw_context( zzip_rw_context && ) noexcept;
        zzip_rw_context &operator=( zzip_rw_context && ) noexcept;

    private:
        friend class zzip;
        struct impl;
        std::unique_ptr<impl> impl_;
};

#endif // CATA_SRC_ZZIP_H
