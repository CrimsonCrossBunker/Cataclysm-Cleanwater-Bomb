#include "legacy_frontends/sdl/frame_profiler.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <sstream>

#include "domains/systems/cached_options.h"
#include "domains/systems/cata_assert.h"
#include "domains/systems/debug.h"
#include "legacy_frontends/sdl/frame_clock.h"

namespace ccb::frame_profiler
{

namespace
{

constexpr std::size_t kCsvFlushRows = 120;
constexpr int64_t kSummaryIntervalUs = 10000000;

std::size_t phase_idx( const frame_phase p ) noexcept
{
    const std::size_t idx = static_cast<std::size_t>( p );
    return idx < kPhaseCount ? idx : 0;
}

double percentile_sorted( const std::vector<double> &sorted, const double frac ) noexcept
{
    if( sorted.empty() ) {
        return 0.0;
    }
    const double raw = frac * static_cast<double>( sorted.size() - 1 );
    const std::size_t lo = static_cast<std::size_t>( std::floor( raw ) );
    const std::size_t hi = std::min( lo + 1, sorted.size() - 1 );
    const double t = raw - static_cast<double>( lo );
    return sorted[lo] + ( sorted[hi] - sorted[lo] ) * t;
}

void write_csv_header( std::string &buf )
{
    buf += "frame_idx,timestamp_ms,interval_ms,frame_ms,work_ms,idle_sleep_ms,idle_gap,"
           "input_poll_ms,sim_turn_ms,save_io_ms,map_shift_gen_ms,draw_cache_rebuild_ms,"
           "draw_terrain_ms,draw_entities_ms,draw_lightmap_fill_ms,draw_lighting_ms,"
           "draw_sidebar_ui_ms,present_ms,lightmap_filled_layers,draw_cache_rebuilt,"
           "dominant_phase\n";
}

} // namespace

const char *phase_name( const frame_phase p ) noexcept
{
    switch( p ) {
        case frame_phase::input_poll:
            return "input_poll";
        case frame_phase::sim_turn:
            return "sim_turn";
        case frame_phase::save_io:
            return "save_io";
        case frame_phase::map_shift_gen:
            return "map_shift_gen";
        case frame_phase::draw_cache_rebuild:
            return "draw_cache_rebuild";
        case frame_phase::draw_terrain:
            return "draw_terrain";
        case frame_phase::draw_entities:
            return "draw_entities";
        case frame_phase::draw_lightmap_fill:
            return "draw_lightmap_fill";
        case frame_phase::draw_lighting:
            return "draw_lighting";
        case frame_phase::draw_sidebar_ui:
            return "draw_sidebar_ui";
        case frame_phase::present:
            return "present";
        case frame_phase::count:
            break;
    }
    return "unknown";
}

const char *phase_short_name( const frame_phase p ) noexcept
{
    switch( p ) {
        case frame_phase::input_poll:
            return "in";
        case frame_phase::sim_turn:
            return "sim";
        case frame_phase::save_io:
            return "io";
        case frame_phase::map_shift_gen:
            return "shf";
        case frame_phase::draw_cache_rebuild:
            return "cac";
        case frame_phase::draw_terrain:
            return "ter";
        case frame_phase::draw_entities:
            return "ent";
        case frame_phase::draw_lightmap_fill:
            return "lfl";
        case frame_phase::draw_lighting:
            return "lgt";
        case frame_phase::draw_sidebar_ui:
            return "ui";
        case frame_phase::present:
            return "pre";
        case frame_phase::count:
            break;
    }
    return "?";
}

frame_phase compute_dominant_phase( const frame_record &rec ) noexcept
{
    struct candidate {
        frame_phase reported;
        double weight_ms;
    };

    const double sim_ms = rec.phase_ms( frame_phase::sim_turn );
    const double save_io_ms = rec.phase_ms( frame_phase::save_io );
    const double map_shift_ms = rec.phase_ms( frame_phase::map_shift_gen );
    const double in_turn_shift_ms = std::max( 0.0, map_shift_ms - rec.out_of_turn_map_shift_gen_ms );

    frame_phase sim_rep = frame_phase::sim_turn;
    if( sim_ms > 0.0 ) {
        const bool save_prom = save_io_ms > 0.0 && save_io_ms >= 0.40 * sim_ms;
        const bool shift_prom = in_turn_shift_ms > 0.0 && in_turn_shift_ms >= 0.40 * sim_ms;
        if( save_prom && shift_prom ) {
            sim_rep = save_io_ms >= in_turn_shift_ms ? frame_phase::save_io : frame_phase::map_shift_gen;
        } else if( save_prom ) {
            sim_rep = frame_phase::save_io;
        } else if( shift_prom ) {
            sim_rep = frame_phase::map_shift_gen;
        }
    }

    const double light_ms = rec.phase_ms( frame_phase::draw_lighting );
    const double lfill_ms = rec.phase_ms( frame_phase::draw_lightmap_fill );
    const frame_phase light_rep = ( light_ms > 0.0 && lfill_ms > 0.0 && lfill_ms >= 0.40 * light_ms )
                                  ? frame_phase::draw_lightmap_fill
                                  : frame_phase::draw_lighting;

    const std::array<candidate, 8> work_candidates = {{
            { frame_phase::input_poll, rec.phase_ms( frame_phase::input_poll ) },
            { sim_rep, sim_ms },
            { frame_phase::map_shift_gen, rec.out_of_turn_map_shift_gen_ms },
            { frame_phase::draw_cache_rebuild, rec.phase_ms( frame_phase::draw_cache_rebuild ) },
            { frame_phase::draw_terrain, rec.phase_ms( frame_phase::draw_terrain ) },
            { frame_phase::draw_entities, rec.phase_ms( frame_phase::draw_entities ) },
            { light_rep, light_ms },
            { frame_phase::draw_sidebar_ui, rec.phase_ms( frame_phase::draw_sidebar_ui ) },
        }
    };

    candidate best = work_candidates[0];
    for( std::size_t i = 1; i < work_candidates.size(); ++i ) {
        if( work_candidates[i].weight_ms > best.weight_ms ) {
            best = work_candidates[i];
        }
    }

    const double present_ms = rec.phase_ms( frame_phase::present );
    if( ( present_ms > 0.70 * rec.frame_ms && rec.work_ms < 16.0 ) || best.weight_ms <= 0.0 ) {
        if( present_ms > 0.0 ) {
            return frame_phase::present;
        }
    }
    return best.reported;
}

frame_profiler::frame_profiler()
{
    init_from_env();
}

frame_profiler::~frame_profiler()
{
    flush_csv();
}

void frame_profiler::init_from_env()
{
    if( test_mode ) {
        return;
    }
    const char *const raw = std::getenv( "CCB_FRAME_PROFILE" );
    if( raw != nullptr && raw[0] != '\0' ) {
        enable_csv( raw );
    }
}

bool frame_profiler::enable_csv( const std::string &path )
{
    if( path.empty() ) {
        return false;
    }
    flush_csv();
    csv_path_ = path;
    csv_enabled_.store( true, std::memory_order_release );
    csv_header_written_ = false;
    csv_buffer_.clear();
    csv_buffered_rows_ = 0;
    std::ofstream trunc_out( csv_path_, std::ios::binary | std::ios::trunc );
    if( !trunc_out.good() ) {
        csv_enabled_.store( false, std::memory_order_release );
        csv_path_.clear();
        return false;
    }
    write_csv_header( csv_buffer_ );
    csv_header_written_ = true;
    return true;
}

void frame_profiler::disable_csv()
{
    flush_csv();
    csv_enabled_.store( false, std::memory_order_release );
    csv_header_written_ = false;
    csv_path_.clear();
    csv_buffer_.clear();
    csv_buffered_rows_ = 0;
}

void frame_profiler::flush_csv()
{
    if( !csv_enabled_.load( std::memory_order_acquire ) || csv_buffer_.empty() || csv_path_.empty() ) {
        return;
    }
    std::ofstream out( csv_path_, std::ios::binary | std::ios::app );
    if( out.good() ) {
        out.write( csv_buffer_.data(), static_cast<std::streamsize>( csv_buffer_.size() ) );
        out.flush();
    }
    csv_buffer_.clear();
    csv_buffered_rows_ = 0;
}

void frame_profiler::pin_owner_thread_current() noexcept
{
    owner_thread_ = std::this_thread::get_id();
    owner_pinned_.store( true, std::memory_order_release );
}

void frame_profiler::unpin_owner_thread() noexcept
{
    owner_pinned_.store( false, std::memory_order_release );
}

bool frame_profiler::is_bg_thread() const noexcept
{
    return owner_pinned_.load( std::memory_order_acquire ) &&
           std::this_thread::get_id() != owner_thread_;
}

namespace
{
struct bg_thread_scope_state {
    static constexpr std::size_t kMaxDepth = 16;
    struct entry {
        frame_phase phase = frame_phase::input_poll;
        int64_t start_us = 0;
        int64_t child_deduct_us = 0;
        bool out_of_turn = false;
        bool reentrant = false;
    };
    std::array<entry, kMaxDepth> stack{};
    std::size_t depth = 0;
    std::size_t overflow_depth = 0;
};

thread_local bg_thread_scope_state tls_bg_scopes;
} // namespace

void frame_profiler::begin_scope( const frame_phase p, const int64_t now_us,
                                  const bool out_of_turn ) noexcept
{
    if( is_bg_thread() ) {
        if( tls_bg_scopes.depth >= bg_thread_scope_state::kMaxDepth ) {
            ++tls_bg_scopes.overflow_depth;
            return;
        }
        bool reentrant = false;
        for( std::size_t i = 0; i < tls_bg_scopes.depth; ++i ) {
            if( tls_bg_scopes.stack[i].phase == p ) {
                reentrant = true;
                break;
            }
        }
        tls_bg_scopes.stack[tls_bg_scopes.depth++] = bg_thread_scope_state::entry{
            p, now_us, 0, out_of_turn, reentrant
        };
        return;
    }
    const std::thread::id tid = std::this_thread::get_id();
    if( owner_thread_ == std::thread::id{} ) {
        owner_thread_ = tid;
    } else {
        cata_assert( owner_thread_ == tid );
    }
    if( scope_depth_ >= kMaxScopeDepth ) {
        ++scope_overflow_depth_;
        return;
    }
    bool reentrant = false;
    for( std::size_t i = 0; i < scope_depth_; ++i ) {
        if( scope_stack_[i].phase == p && scope_stack_[i].frame_epoch == frame_epoch_ ) {
            reentrant = true;
            break;
        }
    }
    scope_stack_[scope_depth_++] = scope_entry{
        p, now_us, 0, frame_epoch_, out_of_turn, reentrant
    };
}

void frame_profiler::end_scope( const frame_phase p, const int64_t now_us ) noexcept
{
    if( is_bg_thread() ) {
        if( tls_bg_scopes.overflow_depth > 0 ) {
            --tls_bg_scopes.overflow_depth;
            return;
        }
        if( tls_bg_scopes.depth == 0 ) {
            return;
        }
        const bg_thread_scope_state::entry entry = tls_bg_scopes.stack[--tls_bg_scopes.depth];
        if( entry.reentrant || entry.phase != p ) {
            return;
        }
        const int64_t total_us = std::max<int64_t>( 0, now_us - entry.start_us );
        const int64_t net_us = std::max<int64_t>( 0, total_us - entry.child_deduct_us );
        if( net_us > 0 ) {
            bg_phase_us_[phase_idx( p )].fetch_add( net_us, std::memory_order_relaxed );
            if( entry.out_of_turn && p == frame_phase::map_shift_gen ) {
                bg_out_of_turn_shift_us_.fetch_add( net_us, std::memory_order_relaxed );
            }
        }
        if( tls_bg_scopes.depth > 0 ) {
            bg_thread_scope_state::entry &parent = tls_bg_scopes.stack[tls_bg_scopes.depth - 1];
            const bool nested_lfill_in_lighting =
                ( p == frame_phase::draw_lightmap_fill && parent.phase == frame_phase::draw_lighting );
            const bool nested_sim_sub =
                ( parent.phase == frame_phase::sim_turn &&
                  ( p == frame_phase::save_io || p == frame_phase::map_shift_gen ) );
            if( !nested_lfill_in_lighting && !nested_sim_sub ) {
                parent.child_deduct_us += total_us;
            }
        }
        return;
    }
    if( owner_thread_ != std::thread::id{} ) {
        cata_assert( owner_thread_ == std::this_thread::get_id() );
    }
    if( scope_overflow_depth_ > 0 ) {
        --scope_overflow_depth_;
        return;
    }
    if( scope_depth_ == 0 ) {
        return;
    }
    const scope_entry entry = scope_stack_[--scope_depth_];
    if( entry.reentrant || entry.phase != p || entry.frame_epoch != frame_epoch_ ) {
        return;
    }
    const int64_t total_us = std::max<int64_t>( 0, now_us - entry.start_us );
    const int64_t net_us = std::max<int64_t>( 0, total_us - entry.child_deduct_us );
    const double ms = static_cast<double>( net_us ) / 1000.0;
    add_phase_ms( p, ms, entry.out_of_turn );

    if( scope_depth_ > 0 ) {
        scope_entry &parent = scope_stack_[scope_depth_ - 1];
        if( parent.frame_epoch == frame_epoch_ ) {
            const bool nested_lfill_in_lighting =
                ( p == frame_phase::draw_lightmap_fill && parent.phase == frame_phase::draw_lighting );
            if( !nested_lfill_in_lighting ) {
                parent.child_deduct_us += total_us;
            }
        }
    }
}

void frame_profiler::add_phase_ms( const frame_phase p, const double ms,
                                   const bool out_of_turn ) noexcept
{
    if( ms <= 0.0 || !std::isfinite( ms ) ) {
        return;
    }
    if( is_bg_thread() ) {
        const int64_t us = static_cast<int64_t>( ms * 1000.0 );
        if( us > 0 ) {
            bg_phase_us_[phase_idx( p )].fetch_add( us, std::memory_order_relaxed );
            if( out_of_turn && p == frame_phase::map_shift_gen ) {
                bg_out_of_turn_shift_us_.fetch_add( us, std::memory_order_relaxed );
            }
        }
        return;
    }
    current_.phases_ms[phase_idx( p )] += ms;
    if( out_of_turn && p == frame_phase::map_shift_gen ) {
        current_.out_of_turn_map_shift_gen_ms += ms;
    }
}

void frame_profiler::record_idle_sleep_ms( const double ms ) noexcept
{
    if( is_bg_thread() ) {
        return;
    }
    if( ms > 0.0 && std::isfinite( ms ) ) {
        current_.idle_sleep_ms += ms;
    }
}

void frame_profiler::note_lightmap_fill( const int layers ) noexcept
{
    if( layers <= 0 ) {
        return;
    }
    if( is_bg_thread() ) {
        bg_lightmap_layers_.fetch_add( layers, std::memory_order_relaxed );
        return;
    }
    current_.lightmap_filled_layers += layers;
}

void frame_profiler::note_draw_cache_rebuild() noexcept
{
    if( is_bg_thread() ) {
        bg_cache_rebuilt_.store( true, std::memory_order_relaxed );
        return;
    }
    current_.draw_cache_rebuilt = true;
}

void frame_profiler::end_frame( const int64_t now_us )
{
    frame_record rec = current_;
    rec.frame_idx = next_frame_idx_++;
    rec.timestamp_ms = now_us / 1000;
    rec.idle_gap = rec.idle_sleep_ms >= kIdleGapThresholdMs;
    if( has_prev_end_ && now_us >= prev_end_us_ ) {
        rec.interval_ms = static_cast<double>( now_us - prev_end_us_ ) / 1000.0;
    } else {
        rec.interval_ms = 0.0;
    }
    prev_end_us_ = now_us;
    has_prev_end_ = true;

    rec.work_ms =
        rec.phase_ms( frame_phase::input_poll ) +
        rec.phase_ms( frame_phase::sim_turn ) +
        rec.out_of_turn_map_shift_gen_ms +
        rec.phase_ms( frame_phase::draw_cache_rebuild ) +
        rec.phase_ms( frame_phase::draw_terrain ) +
        rec.phase_ms( frame_phase::draw_entities ) +
        rec.phase_ms( frame_phase::draw_lighting ) +
        rec.phase_ms( frame_phase::draw_sidebar_ui );
    rec.frame_ms = rec.work_ms + rec.phase_ms( frame_phase::present );
    rec.dominant = compute_dominant_phase( rec );

    // Drain background sim-thread phase telemetry into CSV phase columns without
    // polluting main/render-thread work_ms or frame_ms.
    for( std::size_t i = 0; i < kPhaseCount; ++i ) {
        const int64_t bg_us = bg_phase_us_[i].exchange( 0, std::memory_order_relaxed );
        if( bg_us > 0 ) {
            rec.phases_ms[i] += static_cast<double>( bg_us ) / 1000.0;
        }
    }
    const int64_t bg_oot = bg_out_of_turn_shift_us_.exchange( 0, std::memory_order_relaxed );
    if( bg_oot > 0 ) {
        rec.out_of_turn_map_shift_gen_ms += static_cast<double>( bg_oot ) / 1000.0;
    }
    rec.lightmap_filled_layers += bg_lightmap_layers_.exchange( 0, std::memory_order_relaxed );
    if( bg_cache_rebuilt_.exchange( false, std::memory_order_relaxed ) ) {
        rec.draw_cache_rebuilt = true;
    }

    history_[history_head_] = rec;
    history_head_ = ( history_head_ + 1 ) % kWindowSize;
    if( history_count_ < kWindowSize ) {
        ++history_count_;
    }

    if( rec.frame_ms > 33.0 ) {
        spikes_[spikes_head_] = spike_record{ rec.frame_idx, rec.frame_ms, rec.dominant };
        spikes_head_ = ( spikes_head_ + 1 ) % kMaxSpikes;
        if( spikes_count_ < kMaxSpikes ) {
            ++spikes_count_;
        }
    }

    if( csv_enabled_.load( std::memory_order_relaxed ) ) {
        append_csv_row( rec );
    }

    ++frames_since_log_;
    maybe_log_periodic_summary( now_us );

    current_ = frame_record{};
    ++frame_epoch_;
}

void frame_profiler::append_csv_row( const frame_record &rec )
{
    if( !csv_header_written_ ) {
        write_csv_header( csv_buffer_ );
        csv_header_written_ = true;
    }
    char line[512];
    const int n = std::snprintf(
                      line, sizeof( line ),
                      "%llu,%lld,%.3f,%.3f,%.3f,%.3f,%d,%.3f,%.3f,%.3f,%.3f,%.3f,%.3f,%.3f,%.3f,%.3f,%.3f,%.3f,%d,%d,%s\n",
                      static_cast<unsigned long long>( rec.frame_idx ),
                      static_cast<long long>( rec.timestamp_ms ),
                      rec.interval_ms, rec.frame_ms, rec.work_ms, rec.idle_sleep_ms,
                      rec.idle_gap ? 1 : 0,
                      rec.phase_ms( frame_phase::input_poll ),
                      rec.phase_ms( frame_phase::sim_turn ),
                      rec.phase_ms( frame_phase::save_io ),
                      rec.phase_ms( frame_phase::map_shift_gen ),
                      rec.phase_ms( frame_phase::draw_cache_rebuild ),
                      rec.phase_ms( frame_phase::draw_terrain ),
                      rec.phase_ms( frame_phase::draw_entities ),
                      rec.phase_ms( frame_phase::draw_lightmap_fill ),
                      rec.phase_ms( frame_phase::draw_lighting ),
                      rec.phase_ms( frame_phase::draw_sidebar_ui ),
                      rec.phase_ms( frame_phase::present ),
                      rec.lightmap_filled_layers,
                      rec.draw_cache_rebuilt ? 1 : 0,
                      phase_name( rec.dominant ) );
    if( n > 0 ) {
        csv_buffer_.append( line, static_cast<std::size_t>( std::min<int>( n, sizeof( line ) - 1 ) ) );
        ++csv_buffered_rows_;
        if( csv_buffered_rows_ >= kCsvFlushRows ) {
            flush_csv();
        }
    }
}

void frame_profiler::maybe_log_periodic_summary( const int64_t now_us )
{
    if( test_mode || !enabled() ) {
        return;
    }
    if( last_summary_log_us_ == 0 ) {
        last_summary_log_us_ = now_us;
        return;
    }
    if( frames_since_log_ == 0 || ( now_us - last_summary_log_us_ ) < kSummaryIntervalUs ) {
        return;
    }
    const frame_summary_stats st = compute_summary( std::min( frames_since_log_, kWindowSize ) );
    last_summary_log_us_ = now_us;
    frames_since_log_ = 0;

    std::ostringstream oss;
    oss.setf( std::ios::fixed );
    oss.precision( 2 );
    oss << "frame_profiler[10s]: n=" << st.frame_count
        << " fps=" << st.fps
        << " avg=" << st.avg_ms << "ms"
        << " p95=" << st.p95_ms << "ms"
        << " p99=" << st.p99_ms << "ms"
        << " max=" << st.max_ms << "ms"
        << " jitter=" << st.jitter_ms << "ms"
        << " >33=" << st.gt33_count
        << " >50=" << st.gt50_count
        << " >100=" << st.gt100_count
        << " lfill=" << st.lightmap_fill_frames << "/" << st.frame_count
        << " cache=" << st.draw_cache_rebuild_frames
        << " phases(in=" << st.phase_avg_ms[phase_idx( frame_phase::input_poll )]
        << ",sim=" << st.phase_avg_ms[phase_idx( frame_phase::sim_turn )]
        << ",io=" << st.phase_avg_ms[phase_idx( frame_phase::save_io )]
        << ",shf=" << st.phase_avg_ms[phase_idx( frame_phase::map_shift_gen )]
        << ",cac=" << st.phase_avg_ms[phase_idx( frame_phase::draw_cache_rebuild )]
        << ",ter=" << st.phase_avg_ms[phase_idx( frame_phase::draw_terrain )]
        << ",ent=" << st.phase_avg_ms[phase_idx( frame_phase::draw_entities )]
        << ",lfl=" << st.phase_avg_ms[phase_idx( frame_phase::draw_lightmap_fill )]
        << ",lgt=" << st.phase_avg_ms[phase_idx( frame_phase::draw_lighting )]
        << ",ui=" << st.phase_avg_ms[phase_idx( frame_phase::draw_sidebar_ui )]
        << ",pre=" << st.phase_avg_ms[phase_idx( frame_phase::present )] << ")";
    DebugLog( D_INFO, D_MAIN ) << oss.str();
}

void frame_profiler::reset_for_test()
{
    disable_csv();
    overlay_enabled_.store( false, std::memory_order_relaxed );
    scope_depth_ = 0;
    scope_overflow_depth_ = 0;
    owner_thread_ = std::thread::id{};
    owner_pinned_.store( false, std::memory_order_release );
    for( std::atomic<int64_t> &v : bg_phase_us_ ) {
        v.store( 0, std::memory_order_relaxed );
    }
    bg_out_of_turn_shift_us_.store( 0, std::memory_order_relaxed );
    bg_lightmap_layers_.store( 0, std::memory_order_relaxed );
    bg_cache_rebuilt_.store( false, std::memory_order_relaxed );
    frame_epoch_ = 1;
    current_ = frame_record{};
    next_frame_idx_ = 1;
    has_prev_end_ = false;
    prev_end_us_ = 0;
    history_head_ = 0;
    history_count_ = 0;
    spikes_head_ = 0;
    spikes_count_ = 0;
    last_summary_log_us_ = 0;
    frames_since_log_ = 0;
}

std::vector<frame_record> frame_profiler::recent_frames( const std::size_t max_frames ) const
{
    const std::size_t count = std::min( max_frames, history_count_ );
    std::vector<frame_record> out;
    out.reserve( count );
    const std::size_t start = ( history_head_ + kWindowSize - count ) % kWindowSize;
    for( std::size_t i = 0; i < count; ++i ) {
        out.push_back( history_[( start + i ) % kWindowSize] );
    }
    return out;
}

std::vector<spike_record> frame_profiler::recent_spikes( const std::size_t max_spikes ) const
{
    const std::size_t count = std::min( max_spikes, spikes_count_ );
    std::vector<spike_record> out;
    out.reserve( count );
    const std::size_t start = ( spikes_head_ + kMaxSpikes - count ) % kMaxSpikes;
    for( std::size_t i = 0; i < count; ++i ) {
        out.push_back( spikes_[( start + i ) % kMaxSpikes] );
    }
    return out;
}

const frame_record *frame_profiler::latest_frame() const noexcept
{
    if( history_count_ == 0 ) {
        return nullptr;
    }
    const std::size_t idx = ( history_head_ + kWindowSize - 1 ) % kWindowSize;
    return &history_[idx];
}

frame_summary_stats frame_profiler::compute_summary( const std::size_t max_frames ) const
{
    frame_summary_stats st;
    const std::vector<frame_record> frames = recent_frames( max_frames );
    if( frames.empty() ) {
        return st;
    }
    st.frame_count = frames.size();

    std::vector<double> sorted_ms;
    sorted_ms.reserve( frames.size() );
    double sum_ms = 0.0;
    double interval_sum = 0.0;
    double jitter_sum = 0.0;
    std::size_t jitter_count = 0;
    bool have_prev_active = false;
    double prev_active_interval = 0.0;

    for( const frame_record &rec : frames ) {
        sorted_ms.push_back( rec.frame_ms );
        sum_ms += rec.frame_ms;
        if( rec.frame_ms > st.max_ms ) {
            st.max_ms = rec.frame_ms;
        }
        if( rec.frame_ms > 33.0 ) {
            ++st.gt33_count;
        }
        if( rec.frame_ms > 50.0 ) {
            ++st.gt50_count;
        }
        if( rec.frame_ms > 100.0 ) {
            ++st.gt100_count;
        }
        if( rec.lightmap_filled_layers > 0 ) {
            ++st.lightmap_fill_frames;
        }
        if( rec.draw_cache_rebuilt ) {
            ++st.draw_cache_rebuild_frames;
        }
        for( std::size_t i = 0; i < kPhaseCount; ++i ) {
            st.phase_avg_ms[i] += rec.phases_ms[i];
        }
        if( !rec.idle_gap && rec.interval_ms > 0.0 ) {
            interval_sum += rec.interval_ms;
            ++st.active_interval_count;
            if( have_prev_active ) {
                jitter_sum += std::abs( rec.interval_ms - prev_active_interval );
                ++jitter_count;
            }
            prev_active_interval = rec.interval_ms;
            have_prev_active = true;
        } else if( rec.idle_gap ) {
            have_prev_active = false;
        }
    }

    std::sort( sorted_ms.begin(), sorted_ms.end() );
    const double inv_n = 1.0 / static_cast<double>( frames.size() );
    st.avg_ms = sum_ms * inv_n;
    st.p95_ms = percentile_sorted( sorted_ms, 0.95 );
    st.p99_ms = percentile_sorted( sorted_ms, 0.99 );
    for( std::size_t i = 0; i < kPhaseCount; ++i ) {
        st.phase_avg_ms[i] *= inv_n;
    }
    if( st.active_interval_count > 0 && interval_sum > 0.0 ) {
        st.fps = 1000.0 * static_cast<double>( st.active_interval_count ) / interval_sum;
    } else if( st.avg_ms > 0.0 ) {
        st.fps = 1000.0 / st.avg_ms;
    }
    if( jitter_count > 0 ) {
        st.jitter_ms = jitter_sum / static_cast<double>( jitter_count );
    }
    return st;
}

frame_profiler &profiler()
{
    static frame_profiler instance;
    return instance;
}

scoped_phase::scoped_phase( const frame_phase p, const bool out_of_turn ) noexcept
    : phase_( p )
    , active_( profiler().enabled() )
{
    if( active_ ) {
        profiler().begin_scope( phase_, ccb::frame_clock::monotonic_now_us(), out_of_turn );
    }
}

scoped_phase::~scoped_phase()
{
    if( active_ ) {
        profiler().end_scope( phase_, ccb::frame_clock::monotonic_now_us() );
    }
}

} // namespace ccb::frame_profiler
