#pragma once
#ifndef CATA_SRC_MAPBUFFER_H
#define CATA_SRC_MAPBUFFER_H

#include <array>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <list>
#include <map>
#include <memory>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

#include "domains/systems/coordinates.h"
#include "core/world_services_fwd.h"
#include "sim/world/opaque_sync.h"
#include "domains/map/submap_prefetch.h"
#include "domains/systems/type_id.h"

class JsonArray;
class cata_path;
class map;
class map_storage_context;
struct parsed_flexbuffer;
class submap;
namespace ccb::sim
{
class WorldRuntime;
} // namespace ccb::sim
namespace ccb::domains::savegame
{
class ISaveWriterPort;
using async_save_writer = ISaveWriterPort;
} // namespace ccb::domains::savegame

/**
 * Store, buffer, save and load the entire world map.
 */
class mapbuffer
{
    public:
        // Compatibility adapter for the single active world. Its namespace is
        // captured on first use, including memory-only insertion, until clear().
        mapbuffer();
        using uniform_terrain_lookup = std::function<oter_id( const tripoint_abs_omt & )>;
        // Explicit owners never consult the active world for storage. The optional
        // resolver belongs to the same world and is called only on the owner thread.
        explicit mapbuffer( map_storage_context storage, uniform_terrain_lookup uniform = {} );
        ~mapbuffer();

        void bind_world( ccb::sim::WorldRuntime *w ) noexcept {
            world_.bind( w );
        }
        ccb::sim::WorldRuntime *world() const noexcept {
            return world_.get();
        }

        std::size_t submap_count() const;

        /** Store all submaps in this instance into savefiles.
         * @param delete_after_save If true, the saved submaps are removed
         * from the mapbuffer (and deleted).
         **/
        // Evict successfully saved quads outside every supplied resident map.
        // An empty list retains all quads unless delete_after_save is set.
        void save( bool delete_after_save = false,
                   const std::vector<std::reference_wrapper<const map>> &resident_maps = {} );
        // Enqueue dirty quads to the world's background async_save_writer without
        // blocking on archive compression or displaying a modal status popup.
        void save_async( bool delete_after_save = false,
                         const std::vector<std::reference_wrapper<const map>> &resident_maps = {} );
        void set_async_save_writer_for_test(
            ccb::domains::savegame::async_save_writer *writer ) noexcept {
            async_writer_override_ = writer;
        }

        // Call between simulation phases with every live map supplied.
        // Saves before releasing distant quads; retains a resident-map halo.
        std::size_t trim( const std::vector<std::reference_wrapper<const map>> &resident_maps,
                          std::size_t max_quads = 32 );

        /** Delete all buffered submaps. **/
        void clear();
        std::size_t last_skipped_clean_revision() const noexcept {
            return last_skipped_clean_revision_;
        }
        std::size_t drain_retired_submaps( std::size_t max_count = 0 );

        /** Delete all buffered submaps except those inside the reality bubble.
         *
         * This exists for the sake of the tests to reduce their memory
         * consumption; it's probably not sane to use in general gameplay.
         */
        void clear_outside_reality_bubble();

        /** Add a new submap to the buffer.
         *
         * @param p The absolute world position in submap coordinates.
         * Same as the ones in @ref lookup_submap.
         * @param sm The submap. If the submap has been added, the unique_ptr
         * is released (set to NULL).
         * @return true if the submap has been stored here. False if there
         * is already a submap with the specified coordinates. The submap
         * is not stored and the given unique_ptr retains ownsership.
         */
        bool add_submap( const tripoint_abs_sm &p, std::unique_ptr<submap> &sm );
        // Old overload that we should stop using, but it's complicated
        bool add_submap( const tripoint_abs_sm &p, submap *sm );
        bool materialize_deferred_submap_in_place(
            const tripoint_abs_sm &p, std::unique_ptr<submap> &fresh );

        /** Get a submap stored in this buffer.
         *
         * @param p The absolute world position in submap coordinates.
         * Same as the ones in @ref add_submap.
         * @return NULL if the submap is not in the mapbuffer
         * and could not be loaded. The mapbuffer takes care of the returned
         * submap object, don't delete it on your own.
         */
        submap *lookup_submap( const tripoint_abs_sm &p );
        // Read saved terrain without asking the overmap to reconstruct missing uniform tiles.
        const submap *lookup_saved_submap( const tripoint_abs_sm &p );
        // Return a resident submap without disk I/O, parsing, or map generation.
        // The pointer is borrowed and must only be used while the buffer is stable.
        submap *get_submap_if_loaded( const tripoint_abs_sm &p );
        // Changes when resident content is added, removed, or cleared. Consumers
        // can use this to invalidate negative lookup caches after mapgen or eviction.
        uint64_t content_revision() const;
        // Release a submap just read by a renderer without saving its unchanged data.
        // Fails when the resident map still references it.
        bool evict_unmodified_submap( const tripoint_abs_sm &p, const map &resident );
        // Persist and release a generated OMT column that no resident map references.
        bool save_and_evict_omt_column( const tripoint_abs_omt &p, const map &resident );
        // Directory holding the given OMT's map data. Renderers use it to keep
        // their own files next to the data they describe.
        cata_path find_dirname( const tripoint_abs_omt &om_addr );
        // Cheaper version of the above for when you only care about whether the
        // submap exists or not.
        bool submap_exists( const tripoint_abs_sm &p );

        // Cheaper version of the above for when you don't mind some false results
        bool submap_exists_approx( const tripoint_abs_sm &p );

        // Queue a background read+decompress of the quad containing the given OMT,
        // so a later lookup_submap can skip the synchronous disk I/O. No-op if the
        // submap is already in memory. `priority` is the quad's submap-distance from
        // the player: the worker serves the smallest first, so near edges are read
        // before the far frontier. Only the (thread-safe) read happens on the
        // worker; parsing still occurs on the main thread in unserialize_submaps.
        void prefetch_quad( const tripoint_abs_omt &om_addr, int priority );

        // Forward to the background prefetcher: drop buffered/queued quads farther
        // than `max_dist` submaps from `center`, bounding memory by locality.
        void prefetch_evict_beyond( const tripoint_abs_omt &center, int max_dist );
        submap_prefetcher::status prefetch_status() const;

        // Read, decompress, and parse all missing submap quads intersecting the
        // target map window in parallel before map::load runs its owner-thread attach loop.
        void preload_quads_batch( const tripoint_abs_sm &origin_sm, int mapsize,
                                  int zmin, int zmax );
        void clear_preparsed_quads() noexcept;

        // Uniform generation must insert into the buffer whose file was read.
        bool generate_uniform( const tripoint_abs_sm &p, const ter_str_id &terrain );
        bool generate_uniform_known_missing( const tripoint_abs_sm &p, const ter_str_id &terrain );
        bool generate_uniform_omt( const tripoint_abs_sm &p, const oter_id &terrain );

    private:
        using submap_map_t = std::map<tripoint_abs_sm, std::unique_ptr<submap>>;

    public:
        // Internal serialization and telemetry buffers defined in mapbuffer_internal.h.
        struct prepared_quad_write;
        struct quad_batch_stats;
        struct saved_submap_stamp {
            std::uint64_t geometry_identity = 0;
            std::uint64_t dirty_revision = 0;
            std::int64_t last_touched_turn = 0;
            std::size_t cosmetics_size = 0;
            bool player_adjusted_map = false;
            bool reverted = false;
            bool present = false;
        };
        struct saved_quad_signature {
            std::filesystem::path target_path;
            bool compressed = false;
            std::uint64_t hash = 0;
            std::size_t size = 0;
            std::size_t failed_ops = 0;
            std::array<saved_submap_stamp, 4> clean_slots{};
            bool clean_eligible = false;
        };
        inline submap_map_t::iterator begin() {
            return submaps.begin();
        }
        inline submap_map_t::iterator end() {
            return submaps.end();
        }

    private:
        // There's a very good reason this is private,
        // if not handled carefully, this can erase in-use submaps and crash the game.
        void remove_submap( const tripoint_abs_sm &addr );
        void remove_submaps_batch( const std::vector<tripoint_abs_sm> &addrs,
                                   bool defer_destroy = false );
        enum class pending_submap_check { not_pending, exists, missing };
        pending_submap_check check_pending_async_submap_exists(
            const cata_path &dirname, const std::string &file_name,
            bool compressed, bool &bypass_listing_cache );
        bool try_read_submap_quad( const tripoint_abs_omt &om_addr );
        void restore_missing_uniform_submaps( const tripoint_abs_omt &om_addr );
        submap *lookup_submap( const tripoint_abs_sm &p, bool restore_uniform );
        submap *unserialize_submaps( const tripoint_abs_sm &p, bool restore_uniform = true );
        bool submap_file_exists( const tripoint_abs_sm &p );
        const map_storage_context &storage();
        bool add_uniform_submap( const tripoint_abs_sm &p, const ter_str_id &terrain );

        /** Guards all accesses to submaps that may overlap with background
         *  worker threads. OpaqueRecursiveMutex allows mapgen code (running under
         *  a held lock) to call lookup_submap/add_submap without deadlocking. */
        mutable ccb::sim::OpaqueRecursiveMutex submaps_mutex_;

        void deserialize( const JsonArray &ja );
        void save_quad(
            const cata_path &dirname, const cata_path &filename,
            const tripoint_abs_omt &om_addr, std::list<tripoint_abs_sm> &submaps_to_delete,
            bool delete_after_save );
        ccb::domains::savegame::async_save_writer *find_async_writer() const;
        ccb::domains::savegame::async_save_writer *ensure_async_writer() const;
        void flush_async_writes_before_teardown() noexcept;
        std::optional<prepared_quad_write> prepare_quad_write(
            const cata_path &dirname, const cata_path &filename,
            const tripoint_abs_omt &om_addr, std::list<tripoint_abs_sm> &submaps_to_delete,
            bool delete_after_save );
        void prepare_quad_writes_batch(
            bool delete_after_save,
            const std::vector<std::reference_wrapper<const map>> &resident_maps,
            std::vector<tripoint_abs_sm> &submaps_to_delete,
            std::vector<prepared_quad_write> &prepared,
            quad_batch_stats *stats = nullptr,
            const ccb::domains::savegame::async_save_writer *writer_for_clean_skip = nullptr );
        bool dispatch_prepared_quads_async(
            ccb::domains::savegame::async_save_writer &writer,
            std::vector<prepared_quad_write> &prepared,
            quad_batch_stats *stats = nullptr );
        void save_internal( bool delete_after_save,
                            const std::vector<std::reference_wrapper<const map>> &resident_maps,
                            bool flush_and_throw, bool show_progress_popup );
        // Per-zzip listing cache: maps a maps zzip archive's absolute path to the
        // set of entry filenames (e.g. "12.34.-10.map") it contains. Lets the hot
        // existence-check path (submap_exists / unserialize_submaps) answer "is this
        // quad on disk?" without re-opening (mmap + footer parse) the same archive
        // once per submap. Only the surface z-level quad of a column is ever saved
        // for uniform deep terrain, so a walked-back column probes ~84 quads that
        // are absent from the archive; without this each probe paid a fresh
        // zzip::load. Populated lazily from zzip::get_entries(); we deliberately do
        // NOT keep the zzip handle (mmap) open, so a save that rewrites the archive
        // (compact_to + rename) is never blocked on Windows. Invalidated wholesale
        // around save() and on clear(), the only places that mutate these archives.
        struct preparsed_quad_entry {
            std::shared_ptr<const parsed_flexbuffer> parsed;
            bool deserialized = false;
        };
        std::unordered_map<std::string, std::unordered_set<std::string>> zzip_listing_cache;
        std::unordered_map<tripoint_abs_omt, preparsed_quad_entry>
        preparsed_quads_; // NOLINT(cata-serialize)
        // Return the entry-name set for the archive at zzip_path, loading it once and
        // caching it. An absent archive has an empty listing; nullptr means it failed to open.
        const std::unordered_set<std::string> *zzip_listing( const cata_path &zzip_path );
        submap_map_t submaps; // NOLINT(cata-serialize)
        std::vector<std::unique_ptr<submap>> retired_submaps_; // NOLINT(cata-serialize)
        std::unordered_map<tripoint_abs_omt, saved_quad_signature>
        saved_quad_hashes_; // NOLINT(cata-serialize)
        std::size_t last_skipped_clean_revision_ = 0; // NOLINT(cata-serialize)
        uint64_t content_revision_ = 0; // NOLINT(cata-serialize)
        const bool active_world_adapter_; // NOLINT(cata-serialize)
        std::unique_ptr<const map_storage_context> storage_;
        uniform_terrain_lookup uniform_terrain_;
        // Destroy/join the worker before releasing its owner's context and maps.
        submap_prefetcher prefetcher_;
        ccb::domains::savegame::async_save_writer *async_writer_override_ =
            nullptr; // NOLINT(cata-serialize)
        ccb::sim::WorldBinding world_; // NOLINT(cata-serialize)
};

#endif // CATA_SRC_MAPBUFFER_H
