#pragma once
#ifndef CATA_SRC_SESSION_RENDER_SNAPSHOT_TYPES_H
#define CATA_SRC_SESSION_RENDER_SNAPSHOT_TYPES_H

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "domains/character/character_id.h"
#include "domains/map/map_scale_constants.h"
#include "domains/map/map_types.h"
#include "domains/map/point.h"
#include "domains/systems/calendar.h"
#include "domains/systems/coordinates.h"

namespace ccb::session
{

struct Rgba8 {
    std::uint8_t r = 0;
    std::uint8_t g = 0;
    std::uint8_t b = 0;
    std::uint8_t a = 255;

    bool operator==( const Rgba8 &rhs ) const noexcept {
        return r == rhs.r && g == rhs.g && b == rhs.b && a == rhs.a;
    }
    bool operator!=( const Rgba8 &rhs ) const noexcept {
        return !( *this == rhs );
    }
};

struct RenderFrameHeader {
    std::uint64_t snapshot_generation = 0;
    std::uint64_t sim_step = 0;
    int turn_ticks = 0;
    season_type season = SPRING;
    season_type foliage_season = SPRING;
    tripoint_abs_ms abs_ms_origin;
    int map_tile_width = MAPSIZE_X;
    int map_tile_height = MAPSIZE_Y;
    int min_z = -OVERMAP_DEPTH;
    int max_z = OVERMAP_HEIGHT;
    int z_origin = 0;
    int observer_z_range = 0;
    tripoint_bub_ms observer_pos;
    tripoint_abs_ms observer_abs_pos;
    character_id observer_id;
    std::size_t player_name_hash = 0;
    std::uint64_t player_vehicle_id = 0;
    int zoom = 16;
    bool underwater_view = false;
    bool nv_goggles_activated = false;
    bool controlling_vehicle = false;
    bool in_vehicle = false;
    bool zones_manager_open = false;
    bool line_pos_seen = false;
    tripoint_rel_ms view_offset;
    tripoint_bub_ms ter_view_p;
    std::optional<tripoint_rel_ms> veh_dir_indicator;
    visibility_variables vis_vars;
    std::uint64_t seen_generation = 0;
    std::uint64_t aim_generation = 0;
    bool aim_cone_active = false;
    tripoint_bub_ms center;
    int draw_min_z = 0;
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

    tripoint_abs_ms abs_pos( const tripoint_bub_ms &p ) const noexcept {
        return tripoint_abs_ms( abs_ms_origin.x() + p.x(), abs_ms_origin.y() + p.y(), p.z() );
    }

    tripoint_bub_ms bub_pos( const tripoint_abs_ms &p ) const noexcept {
        return tripoint_bub_ms( p.x() - abs_ms_origin.x(), p.y() - abs_ms_origin.y(), p.z() );
    }

    bool in_bubble( const tripoint_bub_ms &p ) const noexcept {
        return p.x() >= 0 && p.x() < map_tile_width &&
               p.y() >= 0 && p.y() < map_tile_height &&
               p.z() >= min_z && p.z() <= max_z;
    }
};

struct RenderViewportGeometry {
    int dest_x = 0;
    int dest_y = 0;
    int width = 0;
    int height = 0;
    int tile_w = 0;
    int tile_h = 0;
    int draw_scale = 16;
    int minimap_brightness = 100;
    bool iso = false;
    bool pixel_minimap_enabled = false;
};

struct RenderHudSummary {
    int turn = 0;
    int hp_cur = 0;
    int hp_max = 0;
    int stamina = 0;
    int stamina_max = 0;
    int focus = 0;
    int moves = 0;
    bool in_vehicle = false;
    std::string weather_id;
};

struct RenderVehicleEntry {
    std::uint64_t stable_id = 0;
    tripoint_abs_ms abs_pos;
    tripoint_abs_ms prev_abs_pos;
    bool is_player_vehicle = false;
};

struct RenderMinimapTile {
    std::uint16_t grid_x = 0;
    std::uint16_t grid_y = 0;
    Rgba8 color;
};

struct RenderMinimapBeacon {
    std::uint16_t grid_x = 0;
    std::uint16_t grid_y = 0;
    Rgba8 base_color;
    bool hostile_pulse = false;
};

struct RenderMinimapSnapshot {
    tripoint_bub_ms center;
    int grid_width = 0;
    int grid_height = 0;
    std::uint64_t cache_key = 0;
    std::vector<RenderMinimapTile> tiles;
    std::vector<RenderMinimapBeacon> beacons;
};

struct RenderSidebarCell {
    std::string ch;
    std::uint8_t fg = 0;
    std::uint8_t bg = 0;
};

struct RenderSidebarLine {
    std::vector<RenderSidebarCell> cells;
};

struct RenderSidebarWindowSnapshot {
    int pos_x = 0;
    int pos_y = 0;
    int width = 0;
    int height = 0;
    bool is_pixel_minimap = false;
    std::vector<RenderSidebarLine> lines;
};

struct RenderSidebarSnapshot {
    std::uint64_t generation = 0;
    int term_x = 0;
    int term_y = 0;
    std::vector<RenderSidebarWindowSnapshot> windows;
};

enum class RenderVfxKind : std::uint8_t {
    creature_hit = 0,
    creature_move,
    creature_attack,
    explosion_light,
    bullet_anim,
    sct_text,
    highlight,
    screen_shake,
    async_anim_tile,
    void_async_anim,
};

struct RenderVfxEvent {
    RenderVfxKind kind = RenderVfxKind::creature_hit;
    std::uint64_t creature_stable_id = 0;
    tripoint_abs_ms abs_pos;
    tripoint_bub_ms bub_pos;
    point delta;
    float fparam0 = 0.0f;
    float fparam1 = 0.0f;
    float fparam2 = 0.0f;
    float fparam3 = 0.0f;
    int iparam0 = 0;
    bool flag0 = false;
    bool flag1 = false;
    Rgba8 color;
    std::string text;
    tripoint_bub_ms target_pos;
    std::vector<std::pair<tripoint_bub_ms, float>> radial_tiles;
    std::vector<tripoint_bub_ms> points;
    std::vector<std::string> sprites;
    std::vector<int> rotations;
};

/**
 * Lock-free fixed-capacity SPSC ring buffer for simulation->render VFX events.
 * Single producer (sim thread) pushes; single consumer (render thread) drains.
 */
template<typename T, std::size_t CapacityPow2 = 256>
class SpscEventRing
{
        static_assert( ( CapacityPow2 & ( CapacityPow2 - 1 ) ) == 0 && CapacityPow2 >= 2,
                       "CapacityPow2 must be a power of two >= 2" );

    public:
        bool try_push( T item ) noexcept( std::is_nothrow_move_assignable_v<T> ) {
            const std::size_t head = head_.load( std::memory_order_relaxed );
            const std::size_t next = ( head + 1U ) & kMask;
            if( next == tail_.load( std::memory_order_acquire ) ) {
                return false;
            }
            ring_[head] = std::move( item );
            head_.store( next, std::memory_order_release );
            return true;
        }

        template<typename Fn>
        std::size_t drain( Fn &&fn ) {
            std::size_t count = 0;
            std::size_t tail = tail_.load( std::memory_order_relaxed );
            const std::size_t head = head_.load( std::memory_order_acquire );
            while( tail != head ) {
                T item = std::move( ring_[tail] );
                tail = ( tail + 1U ) & kMask;
                tail_.store( tail, std::memory_order_release );
                fn( std::move( item ) );
                ++count;
            }
            return count;
        }

        void clear_consumer() noexcept {
            tail_.store( head_.load( std::memory_order_acquire ), std::memory_order_release );
        }

        bool empty() const noexcept {
            return head_.load( std::memory_order_acquire ) ==
                   tail_.load( std::memory_order_acquire );
        }

    private:
        static constexpr std::size_t kMask = CapacityPow2 - 1U;
        T ring_[CapacityPow2]{};
        alignas( 64 ) std::atomic<std::size_t> head_{ 0 };
        alignas( 64 ) std::atomic<std::size_t> tail_{ 0 };
};

} // namespace ccb::session

#endif // CATA_SRC_SESSION_RENDER_SNAPSHOT_TYPES_H
