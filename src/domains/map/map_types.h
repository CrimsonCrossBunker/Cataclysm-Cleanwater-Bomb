#pragma once
#ifndef CATA_SRC_DOMAINS_MAP_MAP_TYPES_H
#define CATA_SRC_DOMAINS_MAP_MAP_TYPES_H

#include <array>
#include <bitset>
#include <cstdint>
#include <list>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <utility>
#include <vector>

#include "domains/systems/colony.h"
#include "domains/systems/coordinates.h"
#include "domains/map/coords_fwd.h"
#include "domains/systems/game_constants.h"
#include "domains/map/field.h"
#include "domains/systems/lru_cache.h"
#include "domains/map/map_scale_constants.h"
#include "domains/map/map_viewpoint.h"
#include "domains/map/point.h"
#include "domains/systems/safe_reference.h"
#include "domains/systems/type_id.h"

class field;
class map;
class submap;
class vehicle;
struct level_cache;
struct MapOobScratch;
struct pathfinding_cache;

namespace vision_preparation
{
class frame;
} // namespace vision_preparation

struct wrapped_vehicle {
    tripoint_bub_ms pos;
    vehicle *v;
};

using VehicleList = std::vector<wrapped_vehicle>;

struct visibility_variables {
    // Is this struct initialized for current z-level
    bool variables_set = false;
    bool u_sight_impaired = false;
    bool u_is_boomered = false;
    bool visibility_cache_dirty = true;
    // Cached values for map visibility calculations
    int g_light_level = 0;
    int u_clairvoyance = 0;
    int u_unimpaired_range = 0;
    float vision_threshold = 0.0f;
    std::optional<field_type_id> clairvoyance_field;
    tripoint_bub_ms last_pos;
    // The observer may request a different level without moving.
    int last_zlev = 0;
    // Per-level results share the observer and invalidation lifetime above.
    std::bitset<OVERMAP_LAYERS> cached_levels;
};

struct bash_params {
    // Initial strength
    const std::map<damage_type_id, int> &strength;
    // Make a sound?
    bool silent = false;
    // Essentially infinite bash strength + some
    bool destroy = false;
    // Do we want to bash floor if no furn/wall exists?
    bool bash_floor = false;
    /**
     * Value from 0.0 to 1.0 that affects interpolation between str_min and str_max
     * At 0.0, the bash is against str_min of targeted objects
     * This is required for proper "piercing" bashing, so that one strong hit
     * can destroy a wall and a floor under it rather than only one at a time.
     */
    float roll = 0.0f;
    // Was anything hit?
    bool did_bash = false;
    // can we keep damaging this tile (if not destroyed)
    bool can_bash = false;
    // Was anything destroyed?
    bool success = false;
    // Did we bash furniture, terrain or vehicle
    bool bashed_solid = false;
    /*
     * Are we bashing this location from above?
     * Used in determining what sort of terrain the location will turn into,
     * since if we bashed from above and destroyed it, it probably shouldn't
     * have a roof either.
    */
    bool bashing_from_above = false;
    // Did the bash change terrain, furniture, items, fields or vehicle parts?
    bool did_damage = false;
};

/** Draw parameters used by map::drawsq() and similar methods. */
struct drawsq_params {
    private:
        tripoint_bub_ms view_center = tripoint_bub_ms::invalid;
        ter_str_id ter_override = ter_str_id::NULL_ID();
        furn_str_id furn_override = furn_str_id::NULL_ID();
        bool do_highlight = false;
        bool do_show_items = true;
        bool do_low_light = false;
        bool do_bright_light = false;
        bool do_memorize = false;
        bool do_output = true;

    public:
        drawsq_params() = default;

        /**
         * Highlight the tile. On TILES, draws an overlay; on CURSES, inverts color.
         * Default: false.
         */
        //@{
        constexpr drawsq_params &highlight( bool v ) {
            do_highlight = v;
            return *this;
        }
        constexpr bool highlight() const {
            return do_highlight;
        }
        //@}

        /**
         * Whether to draw items on the tile.
         * Default: true.
         */
        //@{
        constexpr drawsq_params &show_items( bool v ) {
            do_show_items = v;
            return *this;
        }
        constexpr bool show_items() const {
            return do_show_items;
        }
        //@}

        /**
         * Whether tile is low light, and should be drawn with muted color.
         * Default: false.
         */
        //@{
        constexpr drawsq_params &low_light( bool v ) {
            do_low_light = v;
            return *this;
        }
        constexpr bool low_light() const {
            return do_low_light;
        }
        //@}

        /**
         * Whether tile is in bright light. Affects NV overlay, and nothing else.
         * Default: false;
         */
        //@{
        constexpr drawsq_params &bright_light( bool v ) {
            do_bright_light = v;
            return *this;
        }
        constexpr bool bright_light() const {
            return do_bright_light;
        }
        //@}

        /**
         * Whether the tile should be memorized. Used only in map::draw().
         * Default: false.
         */
        //@{
        constexpr drawsq_params &memorize( bool v ) {
            do_memorize = v;
            return *this;
        }
        constexpr bool memorize() const {
            return do_memorize;
        }
        //@}

        /**
         * HACK: Whether the tile should be printed. Used only in map::draw()
         * as a hack for memorizing off-screen tiles.
         * Default: true.
         */
        //@{
        constexpr drawsq_params &output( bool v ) {
            do_output = v;
            return *this;
        }
        constexpr bool output() const {
            return do_output;
        }
        //@}

        /**
         * Set view center.
         * Default: uses player's current view center.
         */
        //@{
        constexpr drawsq_params &center( const tripoint_bub_ms &p ) {
            view_center = p;
            return *this;
        }
        constexpr drawsq_params &center_at_avatar() {
            view_center = tripoint_bub_ms::invalid;
            return *this;
        }
        constexpr tripoint_bub_ms center_or( const tripoint_bub_ms &fallback ) const {
            return view_center.is_invalid() ? fallback : view_center;
        }
        //@}

        /**
         * Set terrain or furniture override.
         * Default: no override.
         */
        //@{
        drawsq_params &terrain_override( const ter_str_id &id ) {
            ter_override = id;
            return *this;
        }
        drawsq_params &furniture_override( const furn_str_id &id ) {
            furn_override = id;
            return *this;
        }
        const ter_str_id &terrain_override() const;
        const furn_str_id &furniture_override() const;
        //@}
};

namespace ccb::domains::maps
{

struct MapOobScratch;

struct apparent_light_info {
    bool obstructed = false;
    bool abs_obstructed = false;
    float apparent_light = 0.0f;
};

struct MapIndexState {
    /**
     * This vector contains an entry for each trap type, it has therefore the same size
     * as the traplist vector. Each entry contains a list of all point on the map that
     * contain a trap of that type. The first entry however is always empty as it denotes the
     * tr_null trap.
     */
    std::vector<std::vector<tripoint_bub_ms>> traplocs;
    /**
     * Vector of tripoints containing active field-emitting furniture
     */
    std::vector<tripoint_bub_ms> field_furn_locs;
    /**
     * Vector of tripoints containing active field-emitting terrain
     */
    std::vector<tripoint_bub_ms> field_ter_locs;
    /**
     * Tracked active crop tiles.
     */
    std::set<tripoint_bub_ms> crop_locs;
    /**
     * Set of submaps that contain active items in absolute coordinates.
     */
    std::set<tripoint_abs_sm> submaps_with_active_items;
    std::set<tripoint_abs_sm> submaps_with_active_items_dirty;
};

struct MapCacheState {
    MapCacheState();
    ~MapCacheState();
    MapCacheState( const MapCacheState & ) = delete;
    MapCacheState &operator=( const MapCacheState & ) = delete;
    MapCacheState( MapCacheState && ) noexcept;
    MapCacheState &operator=( MapCacheState && ) noexcept;

    // Active Z window offset for 16+ layer vertical altitude scrolling.
    int vertical_origin = 0;

    /**
     * Holds free'd caches because we probably don't have to return the memory to the OS.
     */
    struct level_cache_free {
        void operator()( level_cache *cache ) const;
    };
    static std::unique_ptr<level_cache, level_cache_free> alloc_cache();

    cata::colony<item> &oob_items() const;
    field &oob_field() const;
    submap &oob_submap() const;
    level_cache &oob_cache() const;

    level_cache &cache_for_layer( int layer ) const {
        if( layer < 0 || layer >= OVERMAP_LAYERS ) {
            return oob_cache();
        }
        auto &cache = caches[layer];
        if( !cache ) {
            cache = alloc_cache();
        }
        return *cache;
    }
    level_cache *cache_lazy_for_layer( int layer ) const {
        return layer >= 0 && layer < OVERMAP_LAYERS ? caches[layer].get() : nullptr;
    }

    mutable std::unique_ptr<MapOobScratch> oob_scratch_;

    /**
     * Holds caches for visibility, light, transparency and vehicles
     */
    mutable std::array<std::unique_ptr<level_cache, level_cache_free>, OVERMAP_LAYERS> caches;
    mutable std::unique_ptr<level_cache, level_cache_free> null_cache;
    mutable std::array<std::unique_ptr<pathfinding_cache>, OVERMAP_LAYERS> pathfinding_caches;

    // Not serialized: loading, shifting or changing the coordinate context
    // retires pending owner receipts, including reloads at the same origin.
    struct context_lifetime {
        std::optional<safe_reference_anchor> anchor;
        context_lifetime() = default;
        context_lifetime( context_lifetime &&other ) noexcept {
            other.reset();
        }
        context_lifetime &operator=( context_lifetime &&other ) noexcept {
            reset();
            other.reset();
            return *this;
        }
        void reset() noexcept {
            anchor.reset();
        }
        safe_reference<map> reference_to( map *owner ) {
            if( !anchor ) {
                anchor.emplace();
            }
            return anchor->reference_to( owner );
        }
    };
    context_lifetime context_lifetime_;

    // Not serialized. A reset map context invalidates every old view handle.
    uint64_t draw_cache_revision_ = 0;
    // Invalidate saved route results whenever routing inputs become dirty.
    uint64_t pathfinding_cache_revision_ = 0;
    // Incremented whenever a z-level lightmap is dirtied or rebuilt.
    uint64_t lightmap_revision_ = 0;
    // Incremented whenever cached terrain/decoration map memory is invalidated or shifted.
    mutable uint64_t memory_dirty_revision_ = 1; // NOLINT(cata-serialize)
    void bump_memory_dirty_revision() const noexcept {
        ++memory_dirty_revision_;
    }
    // Owner-thread capture/merge; workers never retain map/cache references.
    std::unique_ptr<vision_preparation::frame> vision_preparation_;
    double vision_horizontal_cost_ms_ = 0.0;

    /**
     * Cache of coordinate pairs recently checked for visibility.
     */
    using lru_cache_t = lru_cache<point, char>;
    mutable lru_cache_t skew_vision_cache;
    mutable lru_cache_t skew_vision_wo_fields_cache;

    struct VehicleOverlayCacheEntry {
        const vehicle *veh = nullptr;
        std::uint64_t revision = 0;
        std::uint8_t min_smx = 0;
        std::uint8_t max_smx = 0;
        std::uint8_t min_smy = 0;
        std::uint8_t max_smy = 0;
        bool spans_above = false;
        bool operator==( const VehicleOverlayCacheEntry &rhs ) const noexcept {
            return veh == rhs.veh && revision == rhs.revision;
        }
    };

    struct MemoryUpdateKey {
        int observer_id = -1;
        tripoint_abs_ms abs_pos;
        uint64_t seen_gen = 0;
        uint64_t vis_gen = 0;
        uint64_t memory_dirty_rev = 0;
        int lowest_vis_z = 0;
        int highest_mem_z = 0;
        bool draw_tiles = false;
        bool cross_level_memory = false;
        bool show_map_memory = true;
        bool observe_explored_items = false;
        bool valid = false;
        bool operator==( const MemoryUpdateKey &rhs ) const noexcept {
            return valid && rhs.valid && observer_id == rhs.observer_id &&
                   abs_pos == rhs.abs_pos && seen_gen == rhs.seen_gen &&
                   vis_gen == rhs.vis_gen && memory_dirty_rev == rhs.memory_dirty_rev &&
                   lowest_vis_z == rhs.lowest_vis_z && highest_mem_z == rhs.highest_mem_z &&
                   draw_tiles == rhs.draw_tiles &&
                   cross_level_memory == rhs.cross_level_memory &&
                   show_map_memory == rhs.show_map_memory &&
                   observe_explored_items == rhs.observe_explored_items;
        }
    };

    // The observer belongs to this map's seen cache, not to the process.
    std::optional<std::pair<tripoint_abs_ms, int>> previous_visibility_observer;
    std::array<std::vector<VehicleOverlayCacheEntry>, OVERMAP_LAYERS>
    vehicle_overlay_versions_by_z_; // NOLINT(cata-serialize)
    MemoryUpdateKey last_memory_update_key_; // NOLINT(cata-serialize)
    std::optional<map_viewpoint> viewpoint_;

    struct char_light_state {
        float light;
        tripoint_bub_ms pos;
        bool operator==( const char_light_state &o ) const {
            return light == o.light && pos == o.pos;
        }
        bool operator!=( const char_light_state &o ) const {
            return !( *this == o );
        }
    };
    // Each map tracks its own light sources. Keep both buffers so unchanged
    // cache queries do not allocate another temporary snapshot every time.
    std::vector<char_light_state> cached_char_lights;
    std::vector<char_light_state> current_char_lights;

    visibility_variables visibility_variables_cache;
    uint64_t seen_cache_generation = 0;

    // Caches the highest zlevel above which all zlevels are uniform.
    // !value || value->first != map::abs_sub means cache is invalid.
    std::optional<std::pair<tripoint_abs_sm, int>> max_populated_zlev;

    int last_veh_substep_attempts = 0; // NOLINT(cata-serialize)
    int last_veh_substep_paces = 0; // NOLINT(cata-serialize)
    bool appliance_power_dirty = true; // NOLINT(cata-serialize)

    bool mapgen_in_progress = false;
    // This is set for maps loaded in bounds of the main map.
    bool _main_requires_cleanup = false;
    std::optional<bool> _main_cleanup_override;
    std::unordered_set<point_abs_omt> *active_load_restored_omts = nullptr; // NOLINT(cata-serialize)
    bool active_load_caches_dirtied = false; // NOLINT(cata-serialize)
};

} // namespace ccb::domains::maps

#endif // CATA_SRC_DOMAINS_MAP_MAP_TYPES_H
