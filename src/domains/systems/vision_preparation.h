#pragma once
#ifndef CATA_SRC_VISION_PREPARATION_H
#define CATA_SRC_VISION_PREPARATION_H

#include <array>
#include <atomic>
#include <cstdint>
#include <memory>
#include <vector>

#include "domains/systems/coordinates.h"
#include "domains/map/shadowcasting.h"

#include "core/compute_budget.h"

namespace vision_preparation
{
using light_grid = cata::mdarray<float, point_bub_ms>;
using floor_grid = cata::mdarray<bool, point_bub_ms>;
using output = std::array<light_grid, OVERMAP_LAYERS>;

// Values captured by the map owner. No map/cache, avatar, registry, SDL or Lua
// pointers, and no gameplay RNG. Distance policy is captured with the grids.
struct snapshot {
    std::array<light_grid, OVERMAP_LAYERS> transparency;
    std::array<floor_grid, OVERMAP_LAYERS> floors;
    std::array<const light_grid *, OVERMAP_LAYERS> transparency_ptrs{};
    std::array<const floor_grid *, OVERMAP_LAYERS> floor_ptrs{};
    bool use_external_ptrs = false;
    tripoint_bub_ms origin;
    int offset_distance = 0;
    float numerator = 1.0f;
    vertical_direction direction = vertical_direction::BOTH;
    bool trig_distance = false;
};

// Internal pure kernels. Callers own all supplied grids. Each segment may
// overlap another on axes/diagonals: parallel callers MUST use private outputs.
void cast_horizontal( const array_of_grids_of<float> &out,
                      const array_of_grids_of<const float> &in,
                      const array_of_grids_of<const bool> &floors,
                      const snapshot &parameters, unsigned segment,
                      const array_of_grids_of<float> *floor_blocked_caches = nullptr,
                      std::uint32_t *touched_out_z_mask = nullptr,
                      std::uint32_t *touched_blocked_z_mask = nullptr );
void cast_vertical( const array_of_grids_of<float> &out,
                    const array_of_grids_of<const float> &in,
                    const array_of_grids_of<const bool> &floors,
                    const tripoint_bub_ms &origin, int offset_distance,
                    float numerator, vertical_direction direction, bool trig_distance,
                    const array_of_grids_of<float> *floor_blocked_caches = nullptr,
                    std::uint32_t *touched_out_z_mask = nullptr,
                    std::uint32_t *touched_blocked_z_mask = nullptr );

// Scheduling policy only: the owner measures the preceding horizontal cast.
// Cold/cheap casts stay serial; completed worker kernel costs refresh admission.
// The 2ms threshold covers measured capture/clear/merge overhead on Linux.
// Owners can disable admission for sessions that have not been validated.
bool should_prepare( int radius, double horizontal_cost_ms, unsigned workers = 4,
                     bool owner_allows_workers = true );

// One map owns reusable buffers and shares the bounded executor. No asynchronous result escapes:
// prepare joins every submitted task on success AND failure before returning.
class frame
{
    public:
        class lease
        {
            public:
                ~lease();
                lease( lease &&other ) noexcept;
                lease( const lease & ) = delete;
                lease &operator=( const lease & ) = delete;
                lease &operator=( lease && ) = delete;
                explicit operator bool() const noexcept;
            private:
                friend class frame;
                lease( frame *owner, std::uint64_t generation );
                frame *owner_;
                std::uint64_t generation_;
        };
        explicit frame( unsigned workers );
        ~frame();
        frame( const frame & ) = delete;
        frame &operator=( const frame & ) = delete;
        lease try_acquire( int radius );
        snapshot &capture();
        bool prepare( bool capture_floor_blocked = false );
        bool apply( const array_of_grids_of<float> &out, const lease &request,
                    const array_of_grids_of<float> *floor_blocked_out = nullptr,
                    std::uint32_t *out_touched_z_mask = nullptr,
                    std::uint32_t *out_touched_blocked_z_mask = nullptr );
        // Owner invalidation rejects completed stale results. Cancellation may
        // be requested from another thread; all tasks are still joined.
        void invalidate();
        void cancel() noexcept;
        unsigned worker_count() const;
        bool used_workers() const;
        double horizontal_cost_ms() const;
    private:
        struct chunk_box {
            int z_lo = 1;
            int z_hi = 0;
            int x_lo = 1;
            int x_hi = 0;
            int y_lo = 1;
            int y_hi = 0;
            bool empty() const noexcept {
                return z_lo > z_hi || x_lo > x_hi || y_lo > y_hi;
            }
        };
        void assert_owner() const;
        const std::uint64_t owner_thread_;
        compute_ptr<snapshot> snapshot_;
        std::vector<compute_ptr<output>, compute_allocator<compute_ptr<output>>> outputs_;
        std::vector<compute_ptr<output>, compute_allocator<compute_ptr<output>>> floor_blocked_outputs_;
        std::atomic<bool> cancelled_{ false };
        std::uint64_t generation_ = 0;
        std::uint64_t ready_generation_ = 0;
        // One distinct scalar per chunk, read by the owner only after joining.
        std::array<double, 4> horizontal_costs_ms_{};
        std::array<chunk_box, 4> chunk_boxes_{};
        std::array<std::uint32_t, 4> chunk_touched_out_z_{};
        std::array<std::uint32_t, 4> chunk_touched_blocked_z_{};
        unsigned prepared_chunks_ = 0;
        bool leased_ = false;
        bool used_workers_ = false;
        bool captured_floor_blocked_ = false;
        // prepare drains all accepted tasks before any owner buffer can change.
        std::shared_ptr<void> pool_;
        unsigned workers_ = 0;
};
} // namespace vision_preparation
#endif // CATA_SRC_VISION_PREPARATION_H
