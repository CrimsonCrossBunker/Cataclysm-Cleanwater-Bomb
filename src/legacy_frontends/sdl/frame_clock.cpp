#include "legacy_frontends/sdl/frame_clock.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <limits>
#include <string>

#include "domains/systems/options.h"
#include "legacy_frontends/legacy_world_globals.h"

namespace ccb::frame_clock
{

namespace
{

double sanitize_refresh_hz( const double hz ) noexcept
{
    if( std::isfinite( hz ) && hz >= 24.0 && hz <= 360.0 ) {
        return hz;
    }
    return 60.0;
}

bool parse_positive_fps( const std::string_view mode, int &out_fps ) noexcept
{
    if( mode.empty() ) {
        return false;
    }
    int val = 0;
    for( const char ch : mode ) {
        if( ch < '0' || ch > '9' ) {
            return false;
        }
        if( val > 1000 ) {
            return false;
        }
        val = val * 10 + ( ch - '0' );
    }
    if( val <= 0 ) {
        return false;
    }
    out_fps = std::clamp( val, 15, 360 );
    return true;
}

} // namespace

frame_pacing_target resolve_frame_pacing( const frame_pacing_config &cfg )
{
    frame_pacing_target target;
    const double effective_display_hz = sanitize_refresh_hz( cfg.display_refresh_hz );
    if( cfg.limit_mode == "unlimited" ) {
        target.target_fps = 0;
        target.target_hz = 0.0;
        target.frame_period_us = 0;
        target.present_gate_us = 0;
        target.present_interval_ms = 0;
        return target;
    }

    double target_hz = effective_display_hz;
    int parsed_fps = 0;
    if( cfg.limit_mode != "auto" && parse_positive_fps( cfg.limit_mode, parsed_fps ) ) {
        target_hz = static_cast<double>( parsed_fps );
    }

    target.target_hz = target_hz;
    target.target_fps = std::clamp( static_cast<int>( std::lround( target_hz ) ), 15, 360 );
    target.frame_period_us = std::max<int64_t>(
                                 1, static_cast<int64_t>( std::llround( 1000000.0 / target_hz ) ) );
    target.present_interval_ms = static_cast<uint32_t>(
                                     std::max<int64_t>( 1, ( target.frame_period_us + 500 ) / 1000 ) );
    if( cfg.vsync_enabled && target_hz >= effective_display_hz - 1.0 ) {
        // Half-period gate prevents double-presenting inside one VBlank window while
        // avoiding dropped VSync deadlines when wakeups arrive 1-2ms early.
        target.present_gate_us = target.frame_period_us / 2;
    } else {
        target.present_gate_us = std::max<int64_t>( 0, target.frame_period_us - 1000 );
    }
    return target;
}

void frame_clock_state::begin_frame( const int64_t now_us )
{
    if( frame_scope_depth_++ != 0 ) {
        return;
    }
    ++snapshot_.frame_index;
    const int64_t clamped_now = has_prev_frame_ ? std::max( now_us, prev_frame_us_ ) : now_us;
    snapshot_.raw_dt_us = has_prev_frame_ ? ( clamped_now - prev_frame_us_ ) : 0;
    prev_frame_us_ = clamped_now;
    last_frame_start_us_ = clamped_now;
    has_prev_frame_ = true;
    snapshot_.now_us = clamped_now;
    snapshot_.now_ms = clamped_now / 1000;
    const int64_t raw_dt_ms = snapshot_.raw_dt_us / 1000;
    snapshot_.dt_ms = std::clamp<int64_t>( raw_dt_ms, 0, 50 );
    snapshot_.effect_dt_ms = std::clamp<int64_t>( raw_dt_ms, 0, 66 );
    snapshot_.sim_step = sim_step_atomic_.load( std::memory_order_acquire );
}

void frame_clock_state::end_frame_scope() noexcept
{
    if( frame_scope_depth_ > 0 ) {
        --frame_scope_depth_;
    }
}

void frame_clock_state::advance_sim_step() noexcept
{
    sim_step_atomic_.fetch_add( 1, std::memory_order_release );
}

void frame_clock_state::set_sim_alpha( const double alpha ) noexcept
{
    snapshot_.sim_alpha = std::clamp( alpha, 0.0, 1.0 );
}

void frame_clock_state::configure_pacing( const frame_pacing_config &cfg )
{
    config_ = cfg;
    pacing_ = resolve_frame_pacing( config_ );
    frame_period_us_atomic_.store( pacing_.frame_period_us, std::memory_order_release );
    display_refresh_hz_atomic_.store( config_.display_refresh_hz, std::memory_order_release );
    has_anim_deadline_ = false;
}

void frame_clock_state::set_limit_mode( const std::string_view mode )
{
    if( config_.limit_mode == mode ) {
        return;
    }
    config_.limit_mode.assign( mode.data(), mode.size() );
    pacing_ = resolve_frame_pacing( config_ );
    frame_period_us_atomic_.store( pacing_.frame_period_us, std::memory_order_release );
    has_anim_deadline_ = false;
}

void frame_clock_state::set_display_refresh_hz( const double hz )
{
    const double sanitized = sanitize_refresh_hz( hz );
    if( std::abs( config_.display_refresh_hz - sanitized ) < 0.05 ) {
        return;
    }
    config_.display_refresh_hz = sanitized;
    pacing_ = resolve_frame_pacing( config_ );
    frame_period_us_atomic_.store( pacing_.frame_period_us, std::memory_order_release );
    display_refresh_hz_atomic_.store( config_.display_refresh_hz, std::memory_order_release );
    has_anim_deadline_ = false;
}

void frame_clock_state::set_vsync_enabled( const bool enabled )
{
    if( config_.vsync_enabled == enabled ) {
        return;
    }
    config_.vsync_enabled = enabled;
    pacing_ = resolve_frame_pacing( config_ );
    frame_period_us_atomic_.store( pacing_.frame_period_us, std::memory_order_release );
    has_anim_deadline_ = false;
}

bool frame_clock_state::present_due( const int64_t now_us ) const noexcept
{
    if( pacing_.present_gate_us <= 0 || !has_presented_ ) {
        return true;
    }
    return ( now_us - last_present_us_ ) >= pacing_.present_gate_us;
}

uint32_t frame_clock_state::ms_until_present_due( const int64_t now_us ) const noexcept
{
    if( present_due( now_us ) ) {
        return 0;
    }
    const int64_t rem_us = ( last_present_us_ + pacing_.present_gate_us ) - now_us;
    return static_cast<uint32_t>( std::max<int64_t>( 1, ( rem_us + 999 ) / 1000 ) );
}

void frame_clock_state::record_present( const int64_t now_us,
                                        const int64_t present_duration_us ) noexcept
{
    last_present_us_ = now_us;
    has_presented_ = true;
    if( pacing_.frame_period_us <= 0 ) {
        has_anim_deadline_ = false;
        return;
    }
    if( config_.vsync_enabled && present_duration_us >= 2000 ) {
        // RenderPresent blocked until VBlank; wake slightly before the next VBlank
        // so CPU frame work finishes before swap without adding a full extra period.
        const int64_t work_us = has_prev_frame_ && last_frame_start_us_ > 0
                                ? std::max<int64_t>( 0, ( now_us - present_duration_us ) - last_frame_start_us_ )
                                : 1500;
        const int64_t lead_us = std::clamp<int64_t>( work_us, 1000, pacing_.frame_period_us / 3 );
        next_anim_deadline_us_ = now_us + pacing_.frame_period_us - lead_us;
    } else if( has_prev_frame_ && last_frame_start_us_ > 0 &&
               ( now_us - last_frame_start_us_ ) < pacing_.frame_period_us ) {
        next_anim_deadline_us_ = last_frame_start_us_ + pacing_.frame_period_us;
    } else {
        next_anim_deadline_us_ = now_us + pacing_.frame_period_us;
    }
    has_anim_deadline_ = true;
}

int frame_clock_state::next_frame_wait_ms( const int64_t now_us ) noexcept
{
    if( pacing_.frame_period_us <= 0 ) {
        return 1;
    }
    if( !has_anim_deadline_ || now_us >= next_anim_deadline_us_ + pacing_.frame_period_us ) {
        if( has_presented_ && now_us >= last_present_us_ &&
            ( now_us - last_present_us_ ) < pacing_.frame_period_us ) {
            next_anim_deadline_us_ = last_present_us_ + pacing_.frame_period_us;
        } else {
            next_anim_deadline_us_ = now_us + pacing_.frame_period_us;
        }
        has_anim_deadline_ = true;
    } else if( now_us >= next_anim_deadline_us_ ) {
        next_anim_deadline_us_ += pacing_.frame_period_us;
    }
    const int64_t rem_us = std::max<int64_t>( 0, next_anim_deadline_us_ - now_us );
    const int64_t rem_ms = std::clamp<int64_t>( ( rem_us + 500 ) / 1000, 1,
                           std::numeric_limits<int>::max() );
    return static_cast<int>( rem_ms );
}

void frame_clock_state::reset_anim_pacing() noexcept
{
    has_anim_deadline_ = false;
}

void frame_clock_state::reset_for_test() noexcept
{
    sim_step_atomic_.store( 0, std::memory_order_relaxed );
    snapshot_ = frame_clock_snapshot{};
    config_ = frame_pacing_config{};
    pacing_ = resolve_frame_pacing( config_ );
    frame_period_us_atomic_.store( pacing_.frame_period_us, std::memory_order_release );
    display_refresh_hz_atomic_.store( config_.display_refresh_hz, std::memory_order_release );
    frame_scope_depth_ = 0;
    has_prev_frame_ = false;
    prev_frame_us_ = 0;
    last_frame_start_us_ = 0;
    has_presented_ = false;
    last_present_us_ = 0;
    next_anim_deadline_us_ = 0;
    has_anim_deadline_ = false;
}

frame_clock_state &instance()
{
    static frame_clock_state state;
    return state;
}

int64_t monotonic_now_us()
{
    return std::chrono::duration_cast<std::chrono::microseconds>(
               std::chrono::steady_clock::now().time_since_epoch() ).count();
}

int64_t monotonic_now_ms()
{
    return monotonic_now_us() / 1000;
}

scoped_frame_tick::scoped_frame_tick()
{
    instance().begin_frame( monotonic_now_us() );
}

scoped_frame_tick::~scoped_frame_tick()
{
    instance().end_frame_scope();
}

frame_clock_snapshot current()
{
    return instance().snapshot();
}

uint64_t current_sim_step() noexcept
{
    return instance().sim_step();
}

int64_t now_ms()
{
    const frame_clock_state &st = instance();
    return st.in_frame_scope() ? st.snapshot().now_ms : monotonic_now_ms();
}

void sync_from_options( const options_manager &opts )
{
    if( opts.has_option( "FRAME_RATE_LIMIT" ) ) {
        instance().set_limit_mode( opts.get_option<std::string>( "FRAME_RATE_LIMIT" ) );
    }
}

void sync_from_options()
{
    sync_from_options( get_options() );
}

void set_display_refresh_hz( const double hz )
{
    instance().set_display_refresh_hz( hz );
}

void set_vsync_enabled( const bool enabled )
{
    instance().set_vsync_enabled( enabled );
}

bool present_due()
{
    return instance().present_due( monotonic_now_us() );
}

uint32_t ms_until_present_due()
{
    return instance().ms_until_present_due( monotonic_now_us() );
}

void record_present( const int64_t now_us, const int64_t present_duration_us )
{
    instance().record_present( now_us, present_duration_us );
}

int next_frame_wait_ms()
{
    return instance().next_frame_wait_ms( monotonic_now_us() );
}

int64_t target_frame_period_ms()
{
    const int64_t period_us = instance().atomic_frame_period_us();
    if( period_us <= 0 ) {
        return 0;
    }
    return std::max<int64_t>( 1, ( period_us + 500 ) / 1000 );
}

double display_refresh_hz() noexcept
{
    return instance().atomic_display_refresh_hz();
}

uint32_t present_interval_ms()
{
    return instance().pacing_target().present_interval_ms;
}

void advance_sim_step()
{
    instance().advance_sim_step();
}

} // namespace ccb::frame_clock
