#pragma once
#ifndef CATA_SRC_LEGACY_FRONTENDS_SDL_FRAME_PROFILER_H
#define CATA_SRC_LEGACY_FRONTENDS_SDL_FRAME_PROFILER_H

#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <thread>
#include <vector>

namespace ccb::frame_profiler
{

enum class frame_phase : uint8_t {
    input_poll = 0,
    sim_turn,
    save_io,
    map_shift_gen,
    draw_cache_rebuild,
    draw_terrain,
    draw_entities,
    draw_lightmap_fill,
    draw_lighting,
    draw_sidebar_ui,
    present,
    count
};

constexpr std::size_t kPhaseCount = static_cast<std::size_t>( frame_phase::count );
constexpr std::size_t kWindowSize = 600;
constexpr std::size_t kMaxSpikes = 8;
constexpr double kIdleGapThresholdMs = 250.0;

const char *phase_name( frame_phase p ) noexcept;
const char *phase_short_name( frame_phase p ) noexcept;

struct frame_record {
    uint64_t frame_idx = 0;
    int64_t timestamp_ms = 0;
    double interval_ms = 0.0;
    double frame_ms = 0.0;
    double work_ms = 0.0;
    double idle_sleep_ms = 0.0;
    bool idle_gap = false;
    std::array<double, kPhaseCount> phases_ms{};
    double out_of_turn_map_shift_gen_ms = 0.0;
    int lightmap_filled_layers = 0;
    bool draw_cache_rebuilt = false;
    frame_phase dominant = frame_phase::draw_terrain;

    double phase_ms( const frame_phase p ) const noexcept {
        return phases_ms[static_cast<std::size_t>( p )];
    }
};

struct spike_record {
    uint64_t frame_idx = 0;
    double frame_ms = 0.0;
    frame_phase dominant = frame_phase::sim_turn;
};

struct frame_summary_stats {
    std::size_t frame_count = 0;
    std::size_t active_interval_count = 0;
    double fps = 0.0;
    double avg_ms = 0.0;
    double p95_ms = 0.0;
    double p99_ms = 0.0;
    double max_ms = 0.0;
    double jitter_ms = 0.0;
    int gt33_count = 0;
    int gt50_count = 0;
    int gt100_count = 0;
    int lightmap_fill_frames = 0;
    int draw_cache_rebuild_frames = 0;
    std::array<double, kPhaseCount> phase_avg_ms{};
};

frame_phase compute_dominant_phase( const frame_record &rec ) noexcept;

class frame_profiler
{
    public:
        frame_profiler();
        ~frame_profiler();

        frame_profiler( const frame_profiler & ) = delete;
        frame_profiler &operator=( const frame_profiler & ) = delete;

        void init_from_env();
        bool enable_csv( const std::string &path );
        void disable_csv();
        void flush_csv();
        bool csv_enabled() const noexcept {
            return csv_enabled_.load( std::memory_order_relaxed );
        }
        void set_overlay_enabled( bool enabled ) noexcept {
            overlay_enabled_.store( enabled, std::memory_order_relaxed );
        }
        bool overlay_enabled() const noexcept {
            return overlay_enabled_.load( std::memory_order_relaxed );
        }
        bool enabled() const noexcept {
            return csv_enabled_.load( std::memory_order_relaxed ) ||
                   overlay_enabled_.load( std::memory_order_relaxed );
        }

        void pin_owner_thread_current() noexcept;
        void unpin_owner_thread() noexcept;

        void begin_scope( frame_phase p, int64_t now_us, bool out_of_turn = false ) noexcept;
        void end_scope( frame_phase p, int64_t now_us ) noexcept;

        void add_phase_ms( frame_phase p, double ms, bool out_of_turn = false ) noexcept;
        void record_idle_sleep_ms( double ms ) noexcept;
        void note_lightmap_fill( int layers ) noexcept;
        void note_draw_cache_rebuild() noexcept;

        void end_frame( int64_t now_us );
        void reset_for_test();

        frame_summary_stats compute_summary( std::size_t max_frames = kWindowSize ) const;
        std::vector<frame_record> recent_frames( std::size_t max_frames ) const;
        std::vector<spike_record> recent_spikes( std::size_t max_spikes = kMaxSpikes ) const;
        const frame_record *latest_frame() const noexcept;

    private:
        struct scope_entry {
            frame_phase phase = frame_phase::input_poll;
            int64_t start_us = 0;
            int64_t child_deduct_us = 0;
            uint64_t frame_epoch = 0;
            bool out_of_turn = false;
            bool reentrant = false;
        };

        void append_csv_row( const frame_record &rec );
        void maybe_log_periodic_summary( int64_t now_us );

        static constexpr std::size_t kMaxScopeDepth = 16;
        std::array<scope_entry, kMaxScopeDepth> scope_stack_{};
        std::size_t scope_depth_ = 0;
        std::size_t scope_overflow_depth_ = 0;
        std::thread::id owner_thread_{};
        std::atomic<bool> owner_pinned_{ false };
        uint64_t frame_epoch_ = 1;

        std::array<std::atomic<int64_t>, kPhaseCount> bg_phase_us_{};
        std::atomic<int64_t> bg_out_of_turn_shift_us_{ 0 };
        std::atomic<int> bg_lightmap_layers_{ 0 };
        std::atomic<bool> bg_cache_rebuilt_{ false };

        bool is_bg_thread() const noexcept;

        frame_record current_{};
        uint64_t next_frame_idx_ = 1;
        bool has_prev_end_ = false;
        int64_t prev_end_us_ = 0;

        std::array<frame_record, kWindowSize> history_{};
        std::size_t history_head_ = 0;
        std::size_t history_count_ = 0;

        std::array<spike_record, kMaxSpikes> spikes_{};
        std::size_t spikes_head_ = 0;
        std::size_t spikes_count_ = 0;

        std::atomic<bool> csv_enabled_{ false };
        std::atomic<bool> overlay_enabled_{ false };
        bool csv_header_written_ = false;
        std::string csv_path_;
        std::string csv_buffer_;
        std::size_t csv_buffered_rows_ = 0;

        int64_t last_summary_log_us_ = 0;
        std::size_t frames_since_log_ = 0;
};

frame_profiler &profiler();

class scoped_phase
{
    public:
        explicit scoped_phase( frame_phase p, bool out_of_turn = false ) noexcept;
        ~scoped_phase();

        scoped_phase( const scoped_phase & ) = delete;
        scoped_phase &operator=( const scoped_phase & ) = delete;

    private:
        frame_phase phase_;
        bool active_ = false;
};

} // namespace ccb::frame_profiler

#endif // CATA_SRC_LEGACY_FRONTENDS_SDL_FRAME_PROFILER_H
