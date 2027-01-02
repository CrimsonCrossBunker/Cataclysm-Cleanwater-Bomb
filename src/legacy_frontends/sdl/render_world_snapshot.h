#pragma once
#ifndef CATA_SRC_LEGACY_FRONTENDS_SDL_RENDER_WORLD_SNAPSHOT_H
#define CATA_SRC_LEGACY_FRONTENDS_SDL_RENDER_WORLD_SNAPSHOT_H

#if defined(TILES)

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <map>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <tuple>
#include <unordered_map>
#include <unordered_set>
#include <vector>

#include "domains/creatures/creature.h"
#include "domains/creatures/creature_render_view.h"
#include "domains/map/cuboid_rectangle.h"
#include "domains/map/lightmap.h"
#include "domains/map/map_memory.h"
#include "domains/map/map_scale_constants.h"
#include "domains/map/point.h"
#include "domains/systems/coordinates.h"
#include "domains/systems/type_id.h"
#include "legacy_frontends/sdl/cata_tiles_types.h"
#include "legacy_frontends/sdl/dynamic_tile_view.h"
#include "legacy_frontends/sdl/smooth_lighting.h"
#include "legacy_frontends/sdl/tile_layer_view.h"
#include "legacy_frontends/sdl/view_snapshot.h"
#include "session/render_snapshot_channel.h"
#include "session/render_snapshot_types.h"

class Character;
class Creature;
using avatar = Character;
class map;
class tileset;
class vehicle;

using render_frame_header = ccb::session::RenderFrameHeader;
using render_hud_summary = ccb::session::RenderHudSummary;
using render_vehicle_entry = ccb::session::RenderVehicleEntry;

std::uint64_t render_creature_stable_id( const Creature &cr ) noexcept;

struct render_creature_entry {
    std::uint64_t stable_id = 0;
    unsigned int sprite_seed = 0;
    int npc_id = 0;
    tripoint_bub_ms bub_pos;
    tripoint_abs_ms abs_pos;
    tripoint_abs_ms prev_abs_pos;
    bool is_avatar = false;
    std::uint64_t passenger_vehicle_id = 0;
    bool near_subtile_vehicle = false;
    bool inside_subtile_vehicle = false;
    bool has_subtile_offset = false;
    float subtile_sort_y = 0.0f;
    double subtile_dx = 0.0;
    double subtile_dy = 0.0;
    double prev_subtile_dx = 0.0;
    double prev_subtile_dy = 0.0;
    std::optional<creature_render_view> visible_view;
    std::optional<creature_render_view> invisible_view;
};

struct render_above_shadow {
    bool has_shadow = false;
    std::string disposition;
};

struct render_colored_light_cell {
    std::array<float, 3> rgb{ 0.0f, 0.0f, 0.0f };
    float scalar_light = 0.0f;
};

struct render_light_z_slice {
    int z = 0;
    smooth_lighting::layer_inputs inputs;
    bool has_colored_lights = false;
    bool encoded = false;
    smooth_lighting::lightmap_fill_settings encoded_settings;
    std::shared_ptr<const std::vector<smooth_lighting::lightmap_texel>> texels;
    std::shared_ptr<const std::unordered_map<point_bub_ms, render_colored_light_cell>> colored_cells;
};

struct render_tile_override_views {
    std::optional<tile_layer_view> terrain;
    std::optional<tile_layer_view> furniture;
    std::optional<tile_layer_view> trap;
    bool has_graffiti_override = false;
    std::string graffiti_text;
    int graffiti_rotation = 0;
};

struct render_dynamic_tile_extras {
    std::vector<field_render_view> fields;
    std::optional<dynamic_tile_context> tile_ctx;
    std::vector<item_layer_view> item_layers;
    std::string zone_mark;
};

struct tripoint_bub_ms_less {
    bool operator()( const tripoint_bub_ms &a, const tripoint_bub_ms &b ) const noexcept {
        if( a.z() != b.z() ) {
            return a.z() < b.z();
        }
        if( a.y() != b.y() ) {
            return a.y() < b.y();
        }
        return a.x() < b.x();
    }
};

template<typename Value>
const Value *find_sorted_flat_entry(
    const std::vector<std::pair<tripoint_bub_ms, Value>> &entries,
    const tripoint_bub_ms &p ) noexcept
{
    const auto it = std::lower_bound(
                        entries.begin(), entries.end(), p,
    []( const std::pair<tripoint_bub_ms, Value> &entry, const tripoint_bub_ms & key ) {
        return tripoint_bub_ms_less{}( entry.first, key );
    } );
    return ( it != entries.end() && it->first == p ) ? &it->second : nullptr;
}

struct render_world_snapshot {
    render_frame_header header;
    // Per-slot mutable working copy of view_snapshot (only touched by writer while in
    // writer slot and by reader while in reader slot; never shared concurrently).
    view_snapshot draw_points_cache;
    std::uint64_t synced_draw_cache_generation = 0;
    std::shared_ptr<const draw_points_cache_t> upper_wall_points;
    std::shared_ptr<const std::multimap<point, formatted_text>> overlay_strings;
    std::shared_ptr<const color_block_overlay_container> color_blocks;
    std::vector<half_open_rectangle<point>> z_any_tile_range;
    half_open_rectangle<point> light_fill_area;
    std::shared_ptr<const std::map<tripoint_bub_ms, bool>> graffiti_override;
    std::shared_ptr<const std::map<tripoint_bub_ms, trap_id>> trap_override;
    std::shared_ptr<const std::map<tripoint_bub_ms, field_type_id>> field_override;
    std::shared_ptr<const std::map<tripoint_bub_ms, std::tuple<itype_id, mtype_id, bool>>>
    item_override;
    std::shared_ptr<const std::map<tripoint_bub_ms,
        std::tuple<vpart_id, int, units::angle, bool, point_rel_ms>>> vpart_override;
    std::shared_ptr<const std::map<tripoint_bub_ms,
        std::tuple<mtype_id, int, bool, Creature::Attitude>>> monster_override;
    std::unordered_map<tripoint_bub_ms, render_creature_entry> creatures;
    std::unordered_map<std::uint64_t, tripoint_bub_ms> creature_by_id;
    std::unordered_set<tripoint_bub_ms> creature_positions;
    std::unordered_set<point_bub_ms> creature_columns;
    std::vector<std::pair<tripoint_bub_ms, render_above_shadow>> above_shadows;
    std::unordered_map<std::uint64_t, render_vehicle_entry> vehicles;
    std::array<render_light_z_slice, OVERMAP_LAYERS> light_layers;
    std::vector<std::pair<tripoint_bub_ms, render_dynamic_tile_extras>> dynamic_extras;
    std::vector<std::pair<tripoint_bub_ms, render_tile_override_views>> override_views;
    std::shared_ptr<const std::unordered_map<tripoint_bub_ms, memorized_tile>> memory_tiles;
    std::vector<tripoint_bub_ms> footstep_markers;
    std::vector<tripoint_bub_ms> vehicle_guidance_points;
    std::shared_ptr<const ccb::session::RenderWeatherSnapshot> weather_overlay;
    std::shared_ptr<const ccb::session::RenderMinimapSnapshot> minimap;
    std::shared_ptr<const ccb::session::RenderSidebarSnapshot> sidebar;
    render_hud_summary hud;

    const render_light_z_slice &light_layer( const int z ) const noexcept {
        return light_layers[z + OVERMAP_DEPTH];
    }
    render_light_z_slice &light_layer( const int z ) noexcept {
        return light_layers[z + OVERMAP_DEPTH];
    }
    const memorized_tile *find_memory_tile( const tripoint_bub_ms &p ) const noexcept {
        if( !memory_tiles ) {
            return nullptr;
        }
        const auto it = memory_tiles->find( p );
        return it != memory_tiles->end() ? &it->second : nullptr;
    }
    const render_creature_entry *find_creature( const tripoint_bub_ms &p ) const noexcept {
        const auto it = creatures.find( p );
        return it != creatures.end() ? &it->second : nullptr;
    }
    std::optional<tripoint_bub_ms> find_creature_pos_by_id(
        const std::uint64_t stable_id ) const noexcept {
        if( stable_id == 0 ) {
            return std::nullopt;
        }
        const auto it = creature_by_id.find( stable_id );
        return it != creature_by_id.end() ? std::optional<tripoint_bub_ms>( it->second ) : std::nullopt;
    }
    const render_vehicle_entry *find_vehicle( const std::uint64_t id ) const noexcept {
        if( id == 0 ) {
            return nullptr;
        }
        const auto it = vehicles.find( id );
        return it != vehicles.end() ? &it->second : nullptr;
    }
    const render_above_shadow *find_above_shadow( const tripoint_bub_ms &p ) const noexcept {
        return find_sorted_flat_entry( above_shadows, p );
    }
    const render_dynamic_tile_extras *find_dynamic_extras( const tripoint_bub_ms &p ) const noexcept {
        return find_sorted_flat_entry( dynamic_extras, p );
    }
    const render_tile_override_views *find_override_views( const tripoint_bub_ms &p ) const noexcept {
        return find_sorted_flat_entry( override_views, p );
    }
    const std::map<tripoint_bub_ms, bool> &graffiti_overrides() const noexcept {
        static const std::map<tripoint_bub_ms, bool> empty;
        return graffiti_override ? *graffiti_override : empty;
    }
    const std::map<tripoint_bub_ms, trap_id> &trap_overrides() const noexcept {
        static const std::map<tripoint_bub_ms, trap_id> empty;
        return trap_override ? *trap_override : empty;
    }
    const std::map<tripoint_bub_ms, field_type_id> &field_overrides() const noexcept {
        static const std::map<tripoint_bub_ms, field_type_id> empty;
        return field_override ? *field_override : empty;
    }
    const std::map<tripoint_bub_ms, std::tuple<itype_id, mtype_id, bool>>
    &item_overrides() const noexcept {
        static const std::map<tripoint_bub_ms, std::tuple<itype_id, mtype_id, bool>> empty;
        return item_override ? *item_override : empty;
    }
    const std::map<tripoint_bub_ms, std::tuple<vpart_id, int, units::angle, bool, point_rel_ms>>
    &vpart_overrides() const noexcept {
        static const std::map<tripoint_bub_ms,
               std::tuple<vpart_id, int, units::angle, bool, point_rel_ms>> empty;
        return vpart_override ? *vpart_override : empty;
    }
    const std::map<tripoint_bub_ms, std::tuple<mtype_id, int, bool, Creature::Attitude>>
    &monster_overrides() const noexcept {
        static const std::map<tripoint_bub_ms,
               std::tuple<mtype_id, int, bool, Creature::Attitude>> empty;
        return monster_override ? *monster_override : empty;
    }
};

struct render_snapshot_capture_request {
    tripoint_bub_ms center;
    int draw_min_z = 0;
    int min_row = 0;
    int max_row = 0;
    int zoom = 16;
    point captured_o;
    point min_visible;
    point max_visible;
    point screen_min;
    point screen_max;
    int viewport_width = 0;
    int viewport_height = 0;
    int captured_tile_w = 0;
    int captured_tile_h = 0;
    bool captured_iso = false;
    std::vector<half_open_rectangle<point>> z_any_tile_range;
    half_open_rectangle<point> light_display_area;
    half_open_rectangle<point> light_fill_area;
    bool smooth_lighting_requested = false;
    bool smooth_filtered = false;
    bool tint_overlay_enabled = false;
    bool do_draw_shadow = false;
    bool line_active = false;
    tripoint_bub_ms line_pos;
    bool capture_minimap = false;
    int minimap_brightness = 100;
    int minimap_grid_w = 0;
    int minimap_grid_h = 0;
    std::shared_ptr<const tileset> tileset_ptr;
    std::shared_ptr<const draw_points_cache_t> upper_wall_points;
    std::shared_ptr<const std::multimap<point, formatted_text>> overlay_strings;
    std::shared_ptr<const color_block_overlay_container> color_blocks;
    std::shared_ptr<const ccb::session::RenderWeatherSnapshot> weather_overlay;
    std::shared_ptr<const ccb::session::RenderSidebarSnapshot> sidebar;
    std::shared_ptr<const std::map<tripoint_bub_ms, ter_id>> terrain_override;
    std::shared_ptr<const std::map<tripoint_bub_ms, furn_id>> furniture_override;
    std::shared_ptr<const std::map<tripoint_bub_ms, bool>> graffiti_override;
    std::shared_ptr<const std::map<tripoint_bub_ms, trap_id>> trap_override;
    std::shared_ptr<const std::map<tripoint_bub_ms, field_type_id>> field_override;
    std::shared_ptr<const std::map<tripoint_bub_ms, std::tuple<itype_id, mtype_id, bool>>>
    item_override;
    std::shared_ptr<const std::map<tripoint_bub_ms,
        std::tuple<vpart_id, int, units::angle, bool, point_rel_ms>>> vpart_override;
    std::shared_ptr<const std::map<tripoint_bub_ms,
        std::tuple<mtype_id, int, bool, Creature::Attitude>>> monster_override;
};

struct render_world_snapshot_producer {
    struct fringe_vpart_ref {
        const vehicle *veh = nullptr;
        tripoint_rel_ms world_rel;
    };

    ccb::session::TripleBufferChannel<render_world_snapshot> channel;
    mutable std::mutex vfx_mutex;
    ccb::session::SpscEventRing<ccb::session::RenderVfxEvent, 256> vfx_ring;
    std::unordered_map<std::uint64_t, tripoint_abs_ms> prev_creature_abs;
    std::unordered_map<std::uint64_t, std::pair<double, double>> prev_creature_subtile;
    std::unordered_map<std::uint64_t, std::pair<double, double>> prev_vehicle_exact;
    std::unordered_map<std::uint64_t, tripoint_abs_ms> prev_vehicle_abs;
    std::unordered_map<std::uint64_t, double> prev_vehicle_face_deg;
    std::unordered_map<std::uint64_t, tripoint_abs_ms> scratch_creature_abs;
    std::unordered_map<std::uint64_t, std::pair<double, double>> scratch_creature_subtile;
    std::unordered_map<std::uint64_t, std::pair<double, double>> scratch_vehicle_exact;
    std::unordered_map<std::uint64_t, tripoint_abs_ms> scratch_vehicle_abs;
    std::unordered_map<std::uint64_t, double> scratch_vehicle_face_deg;
    std::unordered_map<tripoint_bub_ms, fringe_vpart_ref> scratch_fringe_vparts;
    std::unordered_map<tripoint_abs_omt, snow_cover> scratch_snow_cache;
    std::array<smooth_lighting::layer_inputs, OVERMAP_LAYERS> cached_light_inputs;
    std::array<std::optional<smooth_lighting::lightmap_fill_settings>, OVERMAP_LAYERS>
    cached_light_settings;
    std::array<std::shared_ptr<const std::vector<smooth_lighting::lightmap_texel>>, OVERMAP_LAYERS>
            cached_light_texels;
    std::array<std::uint64_t, OVERMAP_LAYERS> cached_color_light_gen{};
    std::array<std::shared_ptr<const std::unordered_map<point_bub_ms, render_colored_light_cell>>,
        OVERMAP_LAYERS> cached_colored_cells;
    std::uint64_t cached_memory_gen = 0;
    std::shared_ptr<const std::unordered_map<tripoint_bub_ms, memorized_tile>> cached_memory_tiles;
    std::uint64_t cached_minimap_key = 0;
    std::shared_ptr<const ccb::session::RenderMinimapSnapshot> cached_minimap;
    std::shared_ptr<const ccb::session::RenderSidebarSnapshot> cached_sidebar;
    std::uint64_t next_snapshot_gen = 1;

    void reset() {
        channel.reset();
        {
            std::lock_guard<std::mutex> lock( vfx_mutex );
            vfx_ring.clear_consumer();
        }
        prev_creature_abs.clear();
        prev_creature_subtile.clear();
        prev_vehicle_abs.clear();
        prev_vehicle_exact.clear();
        prev_vehicle_face_deg.clear();
        scratch_creature_abs.clear();
        scratch_creature_subtile.clear();
        scratch_vehicle_abs.clear();
        scratch_vehicle_exact.clear();
        scratch_vehicle_face_deg.clear();
        scratch_fringe_vparts.clear();
        scratch_snow_cache.clear();
        cached_light_settings = {};
        cached_light_texels = {};
        cached_color_light_gen = {};
        cached_colored_cells = {};
        cached_memory_gen = 0;
        cached_memory_tiles.reset();
        cached_minimap_key = 0;
        cached_minimap.reset();
        cached_sidebar.reset();
    }
};

void capture_and_publish_render_world_snapshot(
    render_world_snapshot_producer &producer,
    map &here,
    avatar &you,
    const view_snapshot &draw_cache,
    const render_snapshot_capture_request &req );

#endif // TILES
#endif // CATA_SRC_LEGACY_FRONTENDS_SDL_RENDER_WORLD_SNAPSHOT_H
