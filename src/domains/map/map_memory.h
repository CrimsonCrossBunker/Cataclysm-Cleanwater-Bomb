#pragma once
#ifndef CATA_SRC_MAP_MEMORY_H
#define CATA_SRC_MAP_MEMORY_H

#include <array>
#include <atomic>
#include <cstdint>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "domains/systems/cata_path.h"
#include "domains/systems/coordinates.h"
#include "domains/map/map_scale_constants.h"
#include "domains/systems/mdarray.h"
#include "domains/systems/memory_fast.h"
#include "domains/map/point.h" // IWYU pragma: keep
#include "domains/systems/type_id.h"
#include "domains/vehicles/vehicle_part_sprite.h"

class zzip_stack;

class JsonArray;
class JsonOut;
class JsonValue;

namespace ccb::sim
{
class WorldRuntime;
} // namespace ccb::sim

class memorized_tile
{
    public:
        char32_t symbol = 0;

        const std::string &get_ter_id() const;
        const std::string &get_dec_id() const;
        void set_ter_id( std::string_view id );
        void set_dec_id( std::string_view id );
        const std::vector<vehicle_part_sprite> &get_vehicle_parts() const;
        void set_vehicle_parts( const std::vector<vehicle_part_sprite> &parts );

        int get_ter_rotation() const;
        void set_ter_rotation( int rotation );
        int get_dec_rotation() const;
        void set_dec_rotation( int rotation );

        int get_ter_subtile() const;
        void set_ter_subtile( int subtile );
        int get_dec_subtile() const;
        void set_dec_subtile( int subtile );

        bool operator==( const memorized_tile &rhs ) const;
        bool operator!=( const memorized_tile &rhs ) const {
            return !( *this == rhs );
        }
    private:
        friend struct mm_submap; // serialization needs access to private members
        ter_str_id ter_id;       // terrain tile id
        std::string dec_id;      // decoration tile id (furniture, vparts ...)
        std::shared_ptr<const std::vector<vehicle_part_sprite>> vehicle_parts;
        int8_t ter_rotation = 0;
        int8_t dec_rotation = 0;
        int8_t ter_subtile = 0;
        int8_t dec_subtile = 0;
};

/** Represent a submap-sized chunk of tile memory. */
struct mm_submap {
    public:
        static const memorized_tile default_tile;

        mm_submap() = default;
        explicit mm_submap( bool make_valid );

        // @returns true if mm_submap is empty; empty submaps are skipped during saving.
        bool is_empty() const;
        // @returns true if mm_submap is valid, i.e. not returned from an uninitialized region.
        bool is_valid() const;
        bool is_dirty() const {
            return dirty;
        }
        void mark_clean() {
            dirty = false;
        }
        void mark_dirty() {
            dirty = true;
            ++dirty_rev;
        }
        std::uint64_t dirty_revision() const noexcept {
            return dirty_rev;
        }
        void mark_clean_if_revision( const std::uint64_t rev ) noexcept {
            if( dirty_rev == rev ) {
                dirty = false;
            }
        }

        const memorized_tile &get_tile( const point_sm_ms &p ) const;
        void set_tile( const point_sm_ms &p, const memorized_tile &value );

        void serialize( JsonOut &jsout ) const;
        void deserialize( int version, const JsonArray &ja );

    private:
        // NOLINTNEXTLINE(cata-serialize)
        std::vector<memorized_tile> tiles; // holds either 0 or SEEX*SEEY elements
        // NOLINTNEXTLINE(cata-serialize)
        bool valid = true;
        // NOLINTNEXTLINE(cata-serialize)
        bool dirty = false;
        // NOLINTNEXTLINE(cata-serialize)
        std::uint64_t dirty_rev = 0;
};

/**
 * Represents a square of mm_submaps.
 * For faster save/load, submaps are collected into regions
 * and each region is saved in its own file.
 */
struct mm_region {
    cata::mdarray<shared_ptr_fast<mm_submap>, point, MM_REG_SIZE, MM_REG_SIZE> submaps;

    mm_region();

    bool is_empty() const;

    void serialize( JsonOut &jsout ) const;
    void deserialize( const JsonValue &ja );
};

/**
 * Manages map tiles memorized by the avatar.
 */
class map_memory
{
    private:
        /**
         * Helper class for converting global ms coord into
         * global sm coord + ms coord within the submap.
         */
        struct coord_pair {
            tripoint_abs_sm sm;
            point_sm_ms loc;

            explicit coord_pair( const tripoint_abs_ms &p );
        };

    public:
        map_memory();

        std::size_t submap_count() const {
            return submaps.size();
        }

        // A guest's memory uses its own uncompressed store. An empty directory
        // restores the normal character and dimension save path.
        void set_private_store( std::optional<cata_path> directory );
        bool has_private_store() const {
            return private_store.has_value();
        }

        // @returns true if map memory has been loaded
        bool is_valid() const;

        /** Load memorized submaps around given global map square pos. */
        void load( const tripoint_abs_ms &pos, const ccb::sim::WorldRuntime *world );

        /** Save memorized submaps to disk, drop ones far from given global map square pos. */
        bool save( const tripoint_abs_ms &pos, const ccb::sim::WorldRuntime *world );

        /** Clear out loaded map memory */
        void clear();
        /**
         * Prepares map memory for rendering and/or memorization of given region.
         * @param p1 top-left corner of the region, in global ms coords
         * @param p2 bottom-right corner of the region, in global ms coords
         * Both coords are inclusive and should be on the same Z level.
         * @return whether the region was re-cached
         */
        bool prepare_region( const tripoint_abs_ms &p1, const tripoint_abs_ms &p2,
                             const ccb::sim::WorldRuntime *world );

        /**
         * Returns memorized tile.
         * @param pos tile position, in global ms coords.
         */
        const memorized_tile &get_tile( const tripoint_abs_ms &pos ) const;

        /**
         * Conservative region query for render culling. Returns false only when
         * every prepared memory submap intersecting the region is empty.
         * Both corners are inclusive and must be on the same Z level.
         */
        bool has_memory_in_region( const tripoint_abs_ms &p1,
                                   const tripoint_abs_ms &p2 ) const;

        /**
         * Memorizes terrain at \p pos, overwriting old terrain values.
         * @param pos tile position, in global ms coords.
         */
        void set_tile_terrain( const tripoint_abs_ms &pos, std::string_view id,
                               int subtile, int rotation );

        /**
         * Memorizes decoraiton at \p pos, overwriting old decoration values.
         * @param pos tile position, in global ms coords.
         */
        void set_tile_decoration( const tripoint_abs_ms &pos, std::string_view id,
                                  int subtile, int rotation,
                                  const std::vector<vehicle_part_sprite> &parts = {} );

        /**
         * Memorizes symbol at \p pos, overwriting old symbol.
         * @param pos tile position, in global ms coords.
        */
        void set_tile_symbol( const tripoint_abs_ms &pos, char32_t symbol );

        /**
         * Clears memorized decorations and symbol.
         * @param pos tile position, in global ms coords.
         * @param prefix if non-empty only clears if decoration starts with this prefix
         */
        void clear_tile_decoration( const tripoint_abs_ms &pos, std::string_view prefix = "" );

    private:
        std::optional<cata_path> private_store;
        std::map<tripoint_abs_sm, shared_ptr_fast<mm_submap>> submaps;

        // Published only after a complete synchronous region preparation. Queries
        // never allocate, insert missing levels or fetch data from storage.
        using region_cache = std::array<std::vector<shared_ptr_fast<mm_submap>>, OVERMAP_LAYERS>;
        region_cache cached;
        int first_cached_z = -OVERMAP_DEPTH;
        mm_submap unavailable_submap{ false };
        tripoint_abs_sm cache_pos;
        point cache_size;

        /** Find, load or allocate a submap. @returns the submap. */
        shared_ptr_fast<mm_submap> fetch_submap( const tripoint_abs_sm &sm_pos,
                std::shared_ptr<zzip_stack> &reader, const ccb::sim::WorldRuntime *world );
        /** Preload and deserialize all unloaded regions intersecting [sm_min, sm_max] in parallel. */
        void preload_regions_batch( const tripoint_abs_sm &sm_min, const tripoint_abs_sm &sm_max,
                                    std::shared_ptr<zzip_stack> &reader,
                                    const ccb::sim::WorldRuntime *world );
        /** Find submap amongst the loaded submaps. @returns nullptr if failed. */
        shared_ptr_fast<mm_submap> find_submap( const tripoint_abs_sm &sm_pos );
        /** Load submap from disk. @returns nullptr if failed. */
        shared_ptr_fast<mm_submap> load_submap( const tripoint_abs_sm &sm_pos,
                                                std::shared_ptr<zzip_stack> &reader,
                                                const ccb::sim::WorldRuntime *world );
        /** Allocate empty submap. @returns the submap. */
        shared_ptr_fast<mm_submap> allocate_submap( const tripoint_abs_sm &sm_pos );

        mm_submap *cached_submap( const tripoint_abs_sm &sm_pos ) const;

        /** Get submap from within the cache */
        //@{
        const mm_submap &get_submap( const tripoint_abs_sm &sm_pos ) const;
        mm_submap &get_submap( const tripoint_abs_sm &sm_pos );
        //@}

    public:
        struct pending_async_mm_batch {
            std::shared_ptr<std::atomic<bool>> committed;
            std::vector<std::pair<shared_ptr_fast<mm_submap>, std::uint64_t>> submaps;
        };

    private:
        void clear_cache();
        void prune_clean_regions();
        std::vector<pending_async_mm_batch> pending_async_batches_; // NOLINT(cata-serialize)
};

#endif // CATA_SRC_MAP_MEMORY_H
