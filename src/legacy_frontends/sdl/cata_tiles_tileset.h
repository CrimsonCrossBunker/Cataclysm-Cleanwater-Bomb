#pragma once
#ifndef CATA_SRC_LEGACY_FRONTENDS_SDL_CATA_TILES_TILESET_H
#define CATA_SRC_LEGACY_FRONTENDS_SDL_CATA_TILES_TILESET_H

#include <array>
#include <cstddef>
#include <cstdint>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <tuple>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

#include "domains/map/cuboid_rectangle.h"
#include "domains/map/point.h"
#include "domains/systems/calendar.h"
#include "domains/systems/color_grading_mask.h"
#include "domains/systems/hsv_color.h"
#include "legacy_frontends/sdl/atlas_bake_plan.h"
#include "legacy_frontends/sdl/cata_tiles_state_modifiers.h"
#include "legacy_frontends/sdl/cata_tiles_types.h"
#include "legacy_frontends/sdl/sdl_wrappers.h"

class tileset
{
    private:
        struct season_tile_value {
            tile_type *default_tile = nullptr;
            std::optional<tile_lookup_res> season_tile = std::nullopt;
        };

        std::string tileset_id;

        bool tile_isometric = false;
        // Unscaled default size of sprites. See cata_tiles::tile_(width|height)
        // for more detail.
        int tile_width = 0;
        int tile_height = 0;
        // The maximum extent of loaded sprites.
        half_open_rectangle<point> max_tile_extent;
        int zlevel_height = 0;

        float prevent_occlusion_min_dist = 0.0;
        float prevent_occlusion_max_dist = 0.0;

        // multiplier for pixel-doubling tilesets
        float tile_pixelscale = 1.0f;

        std::vector<texture> tile_values;
        std::vector<texture> shadow_tile_values;
        std::vector<texture> night_tile_values;
        std::vector<texture> overexposed_tile_values;
        std::vector<texture> memory_tile_values;
        std::vector<texture> silhouette_tile_values;

        // Source identity includes the sprite and its lighting variant.
        using tint_key = std::tuple<uintptr_t, std::optional<uint32_t>, float, float, std::string>;
        mutable std::map<tint_key, texture> tinted_tile_values;

        // CPU copies of vehicle sprites (vp_* / vp_subtile_* and mask_fg targets)
        // for zero-RenderReadPixels 4-channel material tinting and floor sampling.
        std::unordered_map<size_t, SDL_Surface_Ptr> vehicle_source_surfaces;
        RGBColor vehicle_floor_backdrop_color{ 52, 56, 62, 255 };
        using masked_tint_key = std::tuple<size_t, std::optional<size_t>, std::optional<uint32_t>,
                                           std::optional<uint32_t>, bool>;
        mutable std::map<masked_tint_key, texture> masked_tinted_tile_values;

        // State-based UV modifiers (index 0 = highest priority).
        std::vector<state_modifier_group> state_modifiers;
        std::vector<std::string> global_warp_whitelist;
        std::vector<std::string> global_warp_blacklist;
        // CPU copies of only the atlas sprites referenced by state-modifiers.
        std::unordered_map<int, SDL_Surface_Ptr> modifier_sprite_surfaces;
        struct warped_texture_entry {
            texture tex;
            point warp_offset;
        };
        mutable std::unordered_map<warped_tile_key, warped_texture_entry, warped_tile_key_hash>
        warped_tile_values;
        mutable std::map<std::pair<std::vector<bool>, std::string>, warp_surface_entry>
        warp_surface_cache;

        // Descriptors recorded during JSON parsing; replayed by upload_atlases.
        std::vector<atlas_replay_descriptor> atlas_descriptors;
        // Sprite index of the synthetic highlight overlay, or nullopt when
        // the tileset defines its own ITEM_HIGHLIGHT.
        std::optional<int> default_item_highlight_index;

        // Renderer-instance and device-texture epochs the textures were
        // uploaded against. A bundle whose epochs differ from the live ones
        // is stale and must be reuploaded before use.
        uint64_t renderer_instance_generation_at_upload = 0;
        uint64_t gpu_textures_generation_at_upload = 0;
        // Memory-map mode the atlases were uploaded with, retained so a
        // device-reset replay regenerates the memory tiles identically.
        std::string memory_map_mode_at_upload;
        // which variants the atlases were uploaded with, and filter fingerprint
        // they were uploaded under, so a stale bundle can be told from a valid
        // one
        atlas_bake_plan bake_plan_at_upload;
        uint64_t filter_fingerprint_at_upload = 0;

        std::unordered_set<std::string> duplicate_ids;

        std::unordered_map<std::string, tile_type> tile_ids;
        // caches both "default" and "_season_XXX" tile variants (to reduce the number of lookups)
        // either variant can be either a `nullptr` or a pointer/reference to the real value (stored inside `tile_ids`)
        std::array<std::unordered_map<std::string, season_tile_value>, season_type::NUM_SEASONS>
        tile_ids_by_season;

        static const texture *get_if_available( const size_t index,
                                                const decltype( shadow_tile_values ) &tiles ) {
            return index < tiles.size() ? & tiles[index] : nullptr;
        }

        friend class tileset_cache;
        friend struct renderer_recovery_test_support;

    public:

        std::unordered_map<std::string, std::vector<layer_context_sprites>> item_layer_data;
        std::unordered_map<std::string, std::vector<layer_context_sprites>> field_layer_data;

        void clear();

        bool is_isometric() const {
            return tile_isometric;
        }
        int get_tile_width() const {
            return tile_width;
        }
        int get_tile_height() const {
            return tile_height;
        }
        const half_open_rectangle<point> &get_max_tile_extent() const {
            return max_tile_extent;
        }
        int get_zlevel_height() const {
            return zlevel_height;
        }
        float get_tile_pixelscale() const {
            return tile_pixelscale;
        }
        float get_prevent_occlusion_min_dist() const {
            return prevent_occlusion_min_dist;
        }
        float get_prevent_occlusion_max_dist() const {
            return prevent_occlusion_max_dist;
        }
        const std::string &get_tileset_id() const {
            return tileset_id;
        }

        const texture *get_tile( const size_t index ) const {
            return get_if_available( index, tile_values );
        }
        const texture *get_night_tile( const size_t index ) const {
            return get_if_available( index, night_tile_values );
        }
        const texture *get_shadow_tile( const size_t index ) const {
            return get_if_available( index, shadow_tile_values );
        }
        const texture *get_overexposed_tile( const size_t index ) const {
            return get_if_available( index, overexposed_tile_values );
        }
        const texture *get_memory_tile( const size_t index ) const {
            return get_if_available( index, memory_tile_values );
        }
        const texture *get_silhouette_tile( const size_t index ) const {
            return get_if_available( index, silhouette_tile_values );
        }
        const texture *get_tinted_tile( const SDL_Renderer_Ptr &renderer, size_t index,
                                        const RGBColor &color, const texture *source ) const;
        const SDL_Surface *get_vehicle_source_surface( size_t index ) const;
        RGBColor get_vehicle_floor_backdrop_color() const {
            return vehicle_floor_backdrop_color;
        }
        void cache_vehicle_source_surface( size_t index, SDL_Surface_Ptr surf );
        void set_vehicle_floor_backdrop_color( RGBColor col ) {
            vehicle_floor_backdrop_color = col;
        }
        void clear_vehicle_caches() {
            vehicle_source_surfaces.clear();
            masked_tinted_tile_values.clear();
            vehicle_floor_backdrop_color = RGBColor{ 52, 56, 62, 255 };
        }
        const texture *get_masked_tinted_tile(
            const SDL_Renderer_Ptr &renderer, size_t base_index,
            std::optional<size_t> mask_index,
            const std::optional<RGBColor> &primary_tint,
            const std::optional<RGBColor> &secondary_tint,
            bool emissive_only ) const;
        const texture *get_color_graded_tile( const SDL_Renderer_Ptr &renderer, size_t index,
                                              const color_grading_mask &mask, const texture *source,
                                              const std::string &filter = "" ) const;
        warped_texture_result get_warped_tile( const SDL_Renderer_Ptr &renderer,
                                               const texture *source,
                                               const active_uv_warp &warp,
                                               const point &sprite_offset ) const;
        const std::vector<state_modifier_group> &get_state_modifiers() const {
            return state_modifiers;
        }
        const std::vector<std::string> &get_global_warp_whitelist() const {
            return global_warp_whitelist;
        }
        const std::vector<std::string> &get_global_warp_blacklist() const {
            return global_warp_blacklist;
        }
        const warp_surface_entry *get_or_build_warp_composite(
            const character_state_snapshot &snap,
            const std::vector<bool> &signature ) const;
        void trim_tinted_tiles() const {
            if( tinted_tile_values.size() > 4096 ) {
                tinted_tile_values.clear();
            }
            if( masked_tinted_tile_values.size() > 4096 ) {
                masked_tinted_tile_values.clear();
            }
            if( warped_tile_values.size() > 4096 ) {
                warped_tile_values.clear();
            }
            if( warp_surface_cache.size() > 256 ) {
                warp_surface_cache.clear();
            }
        }
        void clear_tinted_tiles() {
            tinted_tile_values.clear();
            masked_tinted_tile_values.clear();
            warped_tile_values.clear();
        }

        const std::unordered_set<std::string> &get_duplicate_ids() const {
            return duplicate_ids;
        }

        const std::vector<atlas_replay_descriptor> &get_atlas_descriptors() const {
            return atlas_descriptors;
        }
        void append_atlas_descriptor( atlas_replay_descriptor desc ) {
            atlas_descriptors.push_back( std::move( desc ) );
        }
        std::optional<int> get_default_item_highlight_index() const {
            return default_item_highlight_index;
        }
        void set_default_item_highlight_index( std::optional<int> idx ) {
            default_item_highlight_index = idx;
        }
        uint64_t get_renderer_instance_generation_at_upload() const {
            return renderer_instance_generation_at_upload;
        }
        uint64_t get_gpu_textures_generation_at_upload() const {
            return gpu_textures_generation_at_upload;
        }
        void set_upload_generations( uint64_t renderer_instance_gen, uint64_t gpu_textures_gen ) {
            renderer_instance_generation_at_upload = renderer_instance_gen;
            gpu_textures_generation_at_upload = gpu_textures_gen;
        }
        const std::string &get_memory_map_mode_at_upload() const {
            return memory_map_mode_at_upload;
        }
        void set_memory_map_mode_at_upload( const std::string &mode ) {
            memory_map_mode_at_upload = mode;
        }
        const atlas_bake_plan &get_bake_plan_at_upload() const {
            return bake_plan_at_upload;
        }
        void set_bake_plan_at_upload( const atlas_bake_plan &plan ) {
            bake_plan_at_upload = plan;
        }
        uint64_t get_filter_fingerprint_at_upload() const {
            return filter_fingerprint_at_upload;
        }
        void set_filter_fingerprint_at_upload( uint64_t fingerprint ) {
            filter_fingerprint_at_upload = fingerprint;
        }
        // Drop the per-variant atlas textures. Safe to call repeatedly; the
        // descriptors and metadata are retained for a later replay.
        void release_gpu_atlases() {
            tile_values.clear();
            shadow_tile_values.clear();
            night_tile_values.clear();
            overexposed_tile_values.clear();
            memory_tile_values.clear();
            silhouette_tile_values.clear();
            // The tinted-tile cache keys on the raw base-texture pointers we just
            // freed (see cata_tiles_color.cpp::get_tinted_tile). Leaving it populated
            // would let a replay-reallocated texture collide with a stale key and
            // return a dangling/wrong tinted sprite, so drop it alongside the atlases.
            tinted_tile_values.clear();
            masked_tinted_tile_values.clear();
            warped_tile_values.clear();
        }

        tile_type &create_tile_type( const std::string &id, tile_type &&new_tile_type );
        const tile_type *find_tile_type( const std::string &id ) const;

        /**
         * Looks up tile by id + season suffix AND just raw id
         * Example: if id == "t_tree_apple" and season == SPRING
         *    will first look up "t_tree_apple_season_spring"
         *    if not found, will look up "t_tree_apple"
         *    if still nothing is found, will return std::nullopt
         * @param id : "raw" tile id (without season suffix)
         * @param season : season suffix encoded as season_type enum
         * @return std::nullopt if no tile is found,
         *    std::optional with found id (e.g. "t_tree_apple_season_spring" or "t_tree_apple) and found tile.
         *
         * Note: this method is guaranteed to return pointers to the keys and values stored inside the
         * `tileset::tile_ids` collection. I.e. result of this method call is invalidated when
         *  the corresponding `tileset` is invalidated.
         */
        std::optional<tile_lookup_res> find_tile_type_by_season( const std::string &id,
                season_type season ) const;
};

// Hashes the options baked into tileset textures so changing any of them
// invalidates the cache key and forces a reupload. Always folds in
// SCALING_MODE; adds MEMORY_RGB_{DARK,BRIGHT}_{R,G,B} and MEMORY_GAMMA under
// the "color_pixel_custom" memory map mode.
uint64_t compute_tileset_filter_fingerprint( const std::string &memory_map_mode );

struct tileset_cache_key {
    std::string tileset_id;
    std::string memory_preset;
    uint64_t filter_fingerprint = 0;

    bool operator==( const tileset_cache_key &other ) const {
        return tileset_id == other.tileset_id
               && memory_preset == other.memory_preset
               && filter_fingerprint == other.filter_fingerprint;
    }
};

class tileset_cache
{
    public:
        // Look up or load a tileset bundle. current_renderer_instance_gen and
        // current_gpu_textures_gen are compared against the bundle's recorded
        // generations; a mismatch on either treats the cached entry as stale
        // and reloads. A fresh upload builds an isolated candidate, published only
        // on full success; on interrupt the candidate moves into *quarantine, the
        // live entry stays, and *out_interrupt reports the reason with a null return.
        std::shared_ptr<const tileset> load_tileset( const std::string &tileset_id,
                const SDL_Renderer_Ptr &renderer, bool precheck,
                bool force, bool pump_events, bool terrain,
                const std::string &memory_map_mode,
                uint64_t current_renderer_instance_gen,
                uint64_t current_gpu_textures_gen,
                const atlas_upload_poll &poll = {},
                atlas_replay_quarantine *quarantine = nullptr,
                atlas_upload_interrupt *out_interrupt = nullptr );

        // Drop the atlas textures on every live cached tileset. Called before
        // renderer destruction so the handles are freed against the live
        // renderer. Expired entries are pruned. Idempotent.
        void release_live_atlases();

        // Re-upload atlases over every live cached tileset against `renderer`
        // and the given generations, replaying each bundle's descriptors under
        // the applied atlas configuration and re-keying it in place. poll is
        // consulted between entries and chunks; on interrupt the upload stops,
        // candidates quarantine, and the reason returns.
        atlas_upload_interrupt replay_live_atlases( const SDL_Renderer_Ptr &renderer,
                uint64_t renderer_instance_gen, uint64_t gpu_textures_gen,
                const atlas_upload_poll &poll, atlas_replay_quarantine &quarantine );

        // True if any live uploaded bundle fails bundle_needs_repair against
        // applied mode and fingerprint and shader availability. Also visits
        // superseded entries: their holders still draw them.
        bool any_live_bundle_needs_repair( const std::string &applied_mode,
                                           uint64_t applied_fingerprint,
                                           bool shader_variants_available ) const;
    private:
        class loader;
        friend struct renderer_recovery_test_support;

        // return the latest live bundle at the key that no later publish superseded,
        // when its recorded generations match the current ones; null on a miss
        // or a stale entry. The single freshness predicate behind the fetch
        // path's cache hit.
        std::shared_ptr<tileset> find_fresh_cached( const tileset_cache_key &key,
                uint64_t current_renderer_instance_gen, uint64_t current_gpu_textures_gen ) const;

        // 1 tracked bundle
        // and the key it was published under.
        // superseded is set when a later publish used an equal key
        // and removes the entry from lookup only
        struct live_entry {
            tileset_cache_key key;
            std::weak_ptr<tileset> bundle;
            bool superseded = false;
        };

        // Track a newly published bundle. Always appends, and marks every older
        // entry with an equal key superseded: another context may still draw
        // that object, so release and replay keep reaching it, but lookup must
        // not hand it out again. Prunes expired entries first.
        void track_bundle( const tileset_cache_key &key, const std::shared_ptr<tileset> &bundle );
        // Remove entries with expired bundles. Never called mid-walk.
        void prune_expired();

        // every live published bundle, in publish order
        // the one collection behind lookup, release and replay
        // equal keys may repeat
        std::vector<live_entry> live_;
};

#endif // CATA_SRC_LEGACY_FRONTENDS_SDL_CATA_TILES_TILESET_H
