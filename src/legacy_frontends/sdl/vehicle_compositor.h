#pragma once
#ifndef CATA_SRC_LEGACY_FRONTENDS_SDL_VEHICLE_COMPOSITOR_H
#define CATA_SRC_LEGACY_FRONTENDS_SDL_VEHICLE_COMPOSITOR_H

#if defined(TILES)

#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

#include "domains/map/cuboid_rectangle.h"
#include "domains/map/point.h"
#include "domains/systems/coordinates.h"
#include "domains/vehicles/vehicle_render_plan.h"
#include "legacy_frontends/sdl/sdl_wrappers.h"
#include "legacy_frontends/sdl/smooth_lighting.h"
#include "session/render_snapshot_types.h"

class tileset;
enum class lit_level : uint8_t;
struct render_world_snapshot;

struct vehicle_compositor_cell_vis {
    bool visible = false;
    bool memorized = false;
    lit_level ll = static_cast<lit_level>( 0 );
};

struct vehicle_compositor_view_params {
    point o;
    point op;
    int tile_width = 0;
    int tile_height = 0;
    int screentile_width = 0;
    int screentile_height = 0;
    int z_shift_px = 0;
    int cur_zlevel = 0;
    bool isometric = false;
    bool smooth_lighting_active = false;
    bool nv_goggles_activated = false;
    smooth_lighting::lightmap_extent lit_extent;
    // Optional world-space tile bounds (bubble coordinates) for viewport culling.
    std::optional<half_open_rectangle<point>> view_world_bounds;
    // Optional per-row tile filter: when non-null, only these world tiles are emitted
    // (used to interleave RT_Floor ahead of in-vehicle field_or_item on each row).
    const std::vector<tripoint_bub_ms> *row_tile_filter = nullptr;
    // Per-z visibility map populated from the snapshot's draw points cache.
    const std::unordered_map<point_bub_ms, vehicle_compositor_cell_vis> *cell_vis_map = nullptr;
};

struct vehicle_composite_key {
    std::uint64_t stable_id = 0;
    int deck = 0;
    std::uint64_t render_revision = 0;
    int dir4 = -1; // -1 for v2 top-down (360-deg zero rebake); 0..3 for v1 legacy 2.5D
    int px_per_tile = 64;

    bool operator==( const vehicle_composite_key &rhs ) const noexcept {
        return stable_id == rhs.stable_id &&
               deck == rhs.deck &&
               render_revision == rhs.render_revision &&
               dir4 == rhs.dir4 &&
               px_per_tile == rhs.px_per_tile;
    }
};

struct vehicle_composite_key_hash {
    std::size_t operator()( const vehicle_composite_key &k ) const noexcept {
        std::size_t h = std::hash<std::uint64_t> {}( k.stable_id );
        auto mix = [&h]( std::size_t v ) {
            h ^= v + 0x9e3779b97f4a7c15ULL + ( h << 6 ) + ( h >> 2 );
        };
        mix( std::hash<int> {}( k.deck ) );
        mix( std::hash<std::uint64_t> {}( k.render_revision ) );
        mix( std::hash<int> {}( k.dir4 ) );
        mix( std::hash<int> {}( k.px_per_tile ) );
        return h;
    }
};

struct vehicle_composite_slot {
    vehicle_composite_key key;
    std::uint64_t last_used_frame = 0;
    int grid_scale = 8;
    int origin_mount_x = 0;
    int origin_mount_y = 0;
    int canvas_w = 0;
    int canvas_h = 0;
    float px_per_subtile = 8.0f;
    bool uses_v1_dir4 = false;

    SDL_Texture_Ptr tex_floor;
    SDL_Texture_Ptr tex_hull_interior;
    SDL_Texture_Ptr tex_canopy;
    SDL_Texture_Ptr tex_canopy_cutaway;
    SDL_Texture_Ptr tex_emissive;

    // Part indices from vehicle_render_plan::items excluded from static baking
    // (open doors, turrets, animated emergency lights, etc.).
    std::vector<int> dynamic_item_indices;
    std::unordered_set<int> dynamic_part_set;
};

class vehicle_compositor
{
    public:
        static constexpr std::size_t max_cache_entries = 64;

        vehicle_compositor() = default;
        ~vehicle_compositor();

        vehicle_compositor( const vehicle_compositor & ) = delete;
        vehicle_compositor &operator=( const vehicle_compositor & ) = delete;

        // Pre-pass executed strictly BEFORE begin_smooth_lighting() with no active
        // variant_pass shader state. Lazily bakes dirty vehicles into offscreen
        // three-layer sandwich render targets. Returns false if the compositor
        // cannot safely run this frame (e.g., renderer recovery pending); per-vehicle
        // failures silently omit only that vehicle so it degrades cleanly to Stage 1.
        bool prepare_frame_vehicles(
            const SDL_Renderer_Ptr &renderer,
            const tileset &ts,
            const render_world_snapshot &snap,
            int zoom_tile_px,
            bool force_v1_dir4 = false );

        // Submits one baked bucket (floor_pass / hull_interior / canopy) or the static
        // emissive layer via world-space tile-clipped SDL_RenderGeometry.
        // Skips HIDDEN tiles (0 FoW spoiler), writes smooth_lighting lit_coords into
        // SDL_Vertex::color when smooth lighting is active, and supports both Ortho
        // and Isometric projections.
        bool draw_vehicle_bucket(
            const SDL_Renderer_Ptr &renderer,
            const render_world_snapshot &snap,
            const ccb::session::RenderVehicleEntry &veh_entry,
            int deck,
            ccb::domains::vehicles::render_plan::composite_bucket bucket,
            bool emissive_pass,
            const vehicle_compositor_view_params &view ) const;

        bool has_cached_vehicle( std::uint64_t stable_id, int deck ) const;
        bool is_dynamic_part( std::uint64_t stable_id, int deck, int part_index ) const;
        bool has_any_cached_for_z( const render_world_snapshot &snap, int zlevel ) const;

        // Releases all cached render targets on a live renderer. If quarantine is
        // supplied, failed/unsafe handles are routed into it.
        void release_all( gpu_handle_graveyard *quarantine = nullptr );
        // Releases C++ ownership without calling SDL_DestroyTexture (for device_lost
        // when the originating renderer has already been torn down).
        void abandon_all();

        std::size_t cache_size() const {
            return slots_.size();
        }

    private:
        struct veh_deck_id {
            std::uint64_t stable_id = 0;
            int deck = 0;
            bool operator==( const veh_deck_id &rhs ) const noexcept {
                return stable_id == rhs.stable_id && deck == rhs.deck;
            }
        };
        struct veh_deck_id_hash {
            std::size_t operator()( const veh_deck_id &id ) const noexcept {
                return std::hash<std::uint64_t> {}( id.stable_id ) ^
                       ( std::hash<int> {}( id.deck ) * 0x9e3779b97f4a7c15ULL );
            }
        };

        void sync_device_generations( const tileset &ts );
        void evict_lru_if_needed();
        void erase_stale_deck_slots(
            std::uint64_t stable_id, int deck, std::uint64_t active_revision );
        void quarantine_slot( vehicle_composite_slot &slot );
        const vehicle_composite_slot *find_active_slot(
            std::uint64_t stable_id, int deck ) const;
        bool bake_vehicle_deck(
            const SDL_Renderer_Ptr &renderer,
            const tileset &ts,
            const ccb::session::RenderVehicleEntry &veh_entry,
            const ccb::domains::vehicles::render_plan::vehicle_render_plan &plan,
            int deck,
            int bake_px_per_tile,
            bool force_v1_dir4 );
        bool build_canopy_cutaway_texture(
            const SDL_Renderer_Ptr &renderer,
            const ccb::domains::vehicles::render_plan::vehicle_render_plan &plan,
            vehicle_composite_slot &slot );

        using slot_map_t = std::unordered_map <
                           vehicle_composite_key, vehicle_composite_slot,
                           vehicle_composite_key_hash >;
        slot_map_t slots_;
        // Points each (stable_id, deck) to the key active in the current frame.
        std::unordered_map<veh_deck_id, vehicle_composite_key, veh_deck_id_hash> active_keys_;
        gpu_handle_graveyard quarantine_;

        std::uint64_t frame_counter_ = 0;
        bool bound_gens_valid_ = false;
        std::uint64_t bound_renderer_instance_gen_ = 0;
        std::uint64_t bound_gpu_textures_gen_ = 0;
        std::uint64_t bound_resource_gen_ = 0;
        const tileset *bound_tileset_ptr_ = nullptr;
};

#endif // TILES
#endif // CATA_SRC_LEGACY_FRONTENDS_SDL_VEHICLE_COMPOSITOR_H
