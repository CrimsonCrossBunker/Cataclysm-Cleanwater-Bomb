#pragma once
#ifndef CATA_SRC_LEGACY_FRONTENDS_SDL_FRAME_CLOCK_H
#define CATA_SRC_LEGACY_FRONTENDS_SDL_FRAME_CLOCK_H

#include <atomic>
#include <cstdint>
#include <string>
#include <string_view>

class options_manager;

namespace ccb::frame_clock
{

struct vec2d {
    double x = 0.0;
    double y = 0.0;
};

template<typename T>
constexpr double lerp_scalar( const T prev, const T cur, const double alpha ) noexcept
{
    const double t = alpha <= 0.0 ? 0.0 : ( alpha >= 1.0 ? 1.0 : alpha );
    const double p = static_cast<double>( prev );
    return p + ( static_cast<double>( cur ) - p ) * t;
}

inline vec2d lerp_vec2d( const vec2d &prev, const vec2d &cur, const double alpha ) noexcept
{
    return vec2d{ lerp_scalar( prev.x, cur.x, alpha ), lerp_scalar( prev.y, cur.y, alpha ) };
}

struct frame_clock_snapshot {
    uint64_t frame_index = 0;
    int64_t now_us = 0;
    int64_t now_ms = 0;
    int64_t raw_dt_us = 0;
    int64_t dt_ms = 0;
    int64_t effect_dt_ms = 0;
    uint64_t sim_step = 0;
    double sim_alpha = 1.0;
};

struct frame_pacing_config {
    std::string limit_mode = "auto";
    double display_refresh_hz = 60.0;
    bool vsync_enabled = true;
};

struct frame_pacing_target {
    int target_fps = 60;
    double target_hz = 60.0;
    int64_t frame_period_us = 16667;
    int64_t present_gate_us = 8333;
    uint32_t present_interval_ms = 17;
};

frame_pacing_target resolve_frame_pacing( const frame_pacing_config &cfg );

class frame_clock_state
{
    public:
        void begin_frame( int64_t now_us );
        void end_frame_scope() noexcept;

        bool in_frame_scope() const noexcept {
            return frame_scope_depth_ > 0;
        }
        frame_clock_snapshot snapshot() const noexcept {
            frame_clock_snapshot out = snapshot_;
            out.sim_step = sim_step_atomic_.load( std::memory_order_acquire );
            return out;
        }
        uint64_t sim_step() const noexcept {
            return sim_step_atomic_.load( std::memory_order_acquire );
        }
        int64_t atomic_frame_period_us() const noexcept {
            return frame_period_us_atomic_.load( std::memory_order_acquire );
        }
        double atomic_display_refresh_hz() const noexcept {
            return display_refresh_hz_atomic_.load( std::memory_order_acquire );
        }

        void advance_sim_step() noexcept;
        void set_sim_alpha( double alpha ) noexcept;

        void configure_pacing( const frame_pacing_config &cfg );
        void set_limit_mode( std::string_view mode );
        void set_display_refresh_hz( double hz );
        void set_vsync_enabled( bool enabled );

        const frame_pacing_config &pacing_config() const noexcept {
            return config_;
        }
        const frame_pacing_target &pacing_target() const noexcept {
            return pacing_;
        }

        bool present_due( int64_t now_us ) const noexcept;
        uint32_t ms_until_present_due( int64_t now_us ) const noexcept;
        void record_present( int64_t now_us, int64_t present_duration_us = 0 ) noexcept;

        int next_frame_wait_ms( int64_t now_us ) noexcept;
        void reset_anim_pacing() noexcept;
        void reset_for_test() noexcept;

    private:
        std::atomic<uint64_t> sim_step_atomic_{ 0 };
        std::atomic<int64_t> frame_period_us_atomic_{ 16667 };
        std::atomic<double> display_refresh_hz_atomic_{ 60.0 };
        frame_clock_snapshot snapshot_;
        frame_pacing_config config_;
        frame_pacing_target pacing_ = resolve_frame_pacing( config_ );
        int frame_scope_depth_ = 0;
        bool has_prev_frame_ = false;
        int64_t prev_frame_us_ = 0;
        int64_t last_frame_start_us_ = 0;
        bool has_presented_ = false;
        int64_t last_present_us_ = 0;
        int64_t next_anim_deadline_us_ = 0;
        bool has_anim_deadline_ = false;
};

frame_clock_state &instance();

int64_t monotonic_now_us();
int64_t monotonic_now_ms();

struct scoped_frame_tick {
    scoped_frame_tick();
    ~scoped_frame_tick();
    scoped_frame_tick( const scoped_frame_tick & ) = delete;
    scoped_frame_tick &operator=( const scoped_frame_tick & ) = delete;
};

frame_clock_snapshot current();
uint64_t current_sim_step() noexcept;
int64_t now_ms();

void sync_from_options();
void sync_from_options( const options_manager &opts );
void set_display_refresh_hz( double hz );
void set_vsync_enabled( bool enabled );

bool present_due();
uint32_t ms_until_present_due();
void record_present( int64_t now_us, int64_t present_duration_us = 0 );

int next_frame_wait_ms();
int64_t target_frame_period_ms();
double display_refresh_hz() noexcept;
uint32_t present_interval_ms();
void advance_sim_step();

} // namespace ccb::frame_clock

#endif // CATA_SRC_LEGACY_FRONTENDS_SDL_FRAME_CLOCK_H
