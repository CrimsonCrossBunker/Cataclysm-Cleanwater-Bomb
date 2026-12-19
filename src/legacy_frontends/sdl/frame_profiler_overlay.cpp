#include "legacy_frontends/sdl/frame_profiler_overlay.h"

#if defined(TILES)

#include <algorithm>
#include <array>
#include <cstdio>
#include <vector>

#include "domains/map/point.h"
#include "domains/systems/cached_options.h"
#include "domains/systems/color.h"
#include "domains/systems/options.h"
#include "legacy_frontends/legacy_world_globals.h"
#include "legacy_frontends/sdl/frame_clock.h"
#include "legacy_frontends/sdl/frame_profiler.h"
#include "legacy_frontends/sdl/sdl_font.h"
#include "legacy_frontends/sdl/sdl_geometry.h"
#include "legacy_frontends/sdl/sdl_wrappers.h"
#include "legacy_frontends/sdl/sdltiles_internal.h"

namespace ccb::frame_profiler
{

namespace
{

struct phase_bar_bucket {
    frame_phase phase;
    SDL_Color color;
};

constexpr std::array<phase_bar_bucket, 8> kBarBuckets = {{
        { frame_phase::input_poll, SDL_Color{ 90, 180, 255, 230 } },
        { frame_phase::sim_turn, SDL_Color{ 255, 165, 60, 230 } },
        { frame_phase::draw_cache_rebuild, SDL_Color{ 220, 110, 255, 230 } },
        { frame_phase::draw_terrain, SDL_Color{ 80, 210, 120, 230 } },
        { frame_phase::draw_entities, SDL_Color{ 140, 235, 90, 230 } },
        { frame_phase::draw_lighting, SDL_Color{ 255, 230, 90, 230 } },
        { frame_phase::draw_sidebar_ui, SDL_Color{ 90, 225, 225, 230 } },
        { frame_phase::present, SDL_Color{ 165, 165, 180, 220 } },
    }
};

unsigned char color_pair_idx( const nc_color &c )
{
    return static_cast<unsigned char>( c.to_color_pair_index() );
}

SDL_Color spike_bar_color( const double ms )
{
    if( ms <= 16.7 ) {
        return SDL_Color{ 70, 210, 110, 220 };
    }
    if( ms <= 33.3 ) {
        return SDL_Color{ 240, 200, 60, 220 };
    }
    if( ms <= 50.0 ) {
        return SDL_Color{ 255, 130, 50, 230 };
    }
    return SDL_Color{ 245, 65, 65, 240 };
}

void draw_stacked_phase_bar( const int tx, const int y, const int inner_w, const int bar_h,
                             const frame_record *const latest )
{
    sdltiles_shared::geometry->rect(
        sdltiles_shared::renderer, SDL_Rect{ tx, y, inner_w, bar_h },
        SDL_Color{ 30, 36, 48, 220 } );
    constexpr double bar_scale_ms = 50.0;
    if( latest != nullptr ) {
        int cur_x = tx;
        for( const phase_bar_bucket &bucket : kBarBuckets ) {
            const double val_ms = latest->phase_ms( bucket.phase );
            if( val_ms <= 0.0 ) {
                continue;
            }
            int seg_w = static_cast<int>( ( val_ms / bar_scale_ms ) * inner_w );
            if( seg_w <= 0 && val_ms >= 0.25 ) {
                seg_w = 1;
            }
            seg_w = std::min( seg_w, ( tx + inner_w ) - cur_x );
            if( seg_w > 0 ) {
                sdltiles_shared::geometry->rect(
                    sdltiles_shared::renderer, SDL_Rect{ cur_x, y, seg_w, bar_h }, bucket.color );
                cur_x += seg_w;
            }
        }
    }
    const int tick16 = tx + static_cast<int>( ( 16.7 / bar_scale_ms ) * inner_w );
    const int tick33 = tx + static_cast<int>( ( 33.3 / bar_scale_ms ) * inner_w );
    sdltiles_shared::geometry->rect(
        sdltiles_shared::renderer, SDL_Rect{ tick16, y, 1, bar_h },
        SDL_Color{ 255, 255, 255, 170 } );
    sdltiles_shared::geometry->rect(
        sdltiles_shared::renderer, SDL_Rect{ tick33, y, 1, bar_h },
        SDL_Color{ 255, 120, 120, 170 } );
}

void draw_spike_timeline( const int tx, const int y, const int inner_w, const int graph_h,
                          const std::vector<frame_record> &history )
{
    sdltiles_shared::geometry->rect(
        sdltiles_shared::renderer, SDL_Rect{ tx, y, inner_w, graph_h },
        SDL_Color{ 22, 28, 38, 220 } );
    if( history.empty() ) {
        return;
    }
    const int cols = static_cast<int>( history.size() );
    const int step_w = std::max( 1, inner_w / std::max( 1, cols ) );
    const int start_x = tx + inner_w - cols * step_w;
    for( int i = 0; i < cols; ++i ) {
        const double ms = history[static_cast<std::size_t>( i )].frame_ms;
        const double frac = std::clamp( ms / 60.0, 0.0, 1.0 );
        const int h = std::max( 1, static_cast<int>( frac * graph_h ) );
        sdltiles_shared::geometry->rect(
            sdltiles_shared::renderer,
            SDL_Rect{ start_x + i * step_w, y + graph_h - h, std::max( 1, step_w - 1 ), h },
            spike_bar_color( ms ) );
    }
}

void draw_overlay_text_lines( const int tx, int &y, const int line_h,
                              const frame_summary_stats &st )
{
    const ccb::frame_clock::frame_pacing_config &pcfg =
        ccb::frame_clock::instance().pacing_config();
    const ccb::frame_clock::frame_pacing_target &ptgt =
        ccb::frame_clock::instance().pacing_target();
    const unsigned char col_txt = color_pair_idx( c_white );
    const unsigned char col_dim = color_pair_idx( c_light_gray );
    const unsigned char col_bad = color_pair_idx( c_light_red );

    char buf[160];
    std::snprintf( buf, sizeof( buf ),
                   "FPS:%5.1f avg:%5.2f p95:%5.2f p99:%5.2f max:%5.1f jit:%4.2f",
                   st.fps, st.avg_ms, st.p95_ms, st.p99_ms, st.max_ms, st.jitter_ms );
    sdltiles_shared::draw_string( *sdltiles_shared::font, sdltiles_shared::renderer, buf,
                                  point( tx, y ), col_txt );
    y += line_h;

    if( ptgt.target_fps > 0 ) {
        std::snprintf( buf, sizeof( buf ),
                       "Lim:%s(%dHz) >33:%d >50:%d >100:%d lfill:%d/%zu",
                       pcfg.limit_mode.c_str(), ptgt.target_fps,
                       st.gt33_count, st.gt50_count, st.gt100_count,
                       st.lightmap_fill_frames, st.frame_count );
    } else {
        std::snprintf( buf, sizeof( buf ),
                       "Lim:%s(unlim) >33:%d >50:%d >100:%d lfill:%d/%zu",
                       pcfg.limit_mode.c_str(),
                       st.gt33_count, st.gt50_count, st.gt100_count,
                       st.lightmap_fill_frames, st.frame_count );
    }
    sdltiles_shared::draw_string( *sdltiles_shared::font, sdltiles_shared::renderer, buf,
                                  point( tx, y ), st.gt100_count > 0 ? col_bad : col_dim );
    y += line_h;

    const auto pavg = [&]( const frame_phase p ) {
        return st.phase_avg_ms[static_cast<std::size_t>( p )];
    };
    std::snprintf( buf, sizeof( buf ),
                   "in:%.1f sim:%.1f io:%.1f ter:%.1f ent:%.1f lgt:%.1f ui:%.1f pre:%.1f",
                   pavg( frame_phase::input_poll ), pavg( frame_phase::sim_turn ),
                   pavg( frame_phase::save_io ), pavg( frame_phase::draw_terrain ),
                   pavg( frame_phase::draw_entities ), pavg( frame_phase::draw_lighting ),
                   pavg( frame_phase::draw_sidebar_ui ), pavg( frame_phase::present ) );
    sdltiles_shared::draw_string( *sdltiles_shared::font, sdltiles_shared::renderer, buf,
                                  point( tx, y ), col_dim );
    y += line_h;
}

} // namespace

void draw_perf_overlay()
{
    if( test_mode ) {
        return;
    }
    const options_manager &opts = get_options();
    if( !opts.has_option( "PERF_OVERLAY" ) || !opts.get_option<bool>( "PERF_OVERLAY" ) ) {
        return;
    }
    if( !sdltiles_shared::renderer || !sdltiles_shared::font || !sdltiles_shared::geometry ) {
        return;
    }

    int rw = 0;
    int rh = 0;
    GetRenderCoordinateSpaceSize( sdltiles_shared::renderer, &rw, &rh );
    if( rw <= 0 || rh <= 0 ) {
        return;
    }

    const frame_summary_stats st = profiler().compute_summary( 120 );
    const frame_record *const latest = profiler().latest_frame();
    const std::vector<frame_record> history = profiler().recent_frames( 90 );
    const std::vector<spike_record> spikes = profiler().recent_spikes( 3 );

    const int fw = std::max( 1, sdltiles_shared::font->width );
    const int fh = std::max( 1, sdltiles_shared::font->height );
    constexpr int pad = 8;
    const int line_h = fh + 2;
    constexpr int bar_h = 10;
    constexpr int graph_h = 26;
    const int panel_w = std::min( std::max( 120, rw - 16 ), std::max( 360, 54 * fw + pad * 2 ) );
    const int spike_lines = static_cast<int>( spikes.size() );
    const int panel_h = pad * 2 + line_h * 3 + bar_h + 6 + graph_h + 6 +
                        ( spike_lines > 0 ? spike_lines * line_h + 2 : 0 );
    const int x0 = std::max( 8, rw - panel_w - 8 );
    const int y0 = 8;

    SDL_BlendMode prev_blend = SDL_BLENDMODE_NONE;
    GetRenderDrawBlendMode( sdltiles_shared::renderer, prev_blend );
    SetRenderDrawBlendMode( sdltiles_shared::renderer, SDL_BLENDMODE_BLEND );

    sdltiles_shared::geometry->rect(
        sdltiles_shared::renderer, SDL_Rect{ x0, y0, panel_w, panel_h },
        SDL_Color{ 12, 16, 24, 200 } );
    SetRenderDrawColor( sdltiles_shared::renderer, 90, 120, 160, 180 );
    const SDL_Rect border{ x0, y0, panel_w, panel_h };
    RenderDrawRect( sdltiles_shared::renderer, &border );

    const int tx = x0 + pad;
    const int inner_w = std::max( 40, panel_w - pad * 2 );
    int y = y0 + pad;
    draw_overlay_text_lines( tx, y, line_h, st );
    draw_stacked_phase_bar( tx, y, inner_w, bar_h, latest );
    y += bar_h + 6;
    draw_spike_timeline( tx, y, inner_w, graph_h, history );
    y += graph_h + 6;

    const unsigned char col_warn = color_pair_idx( c_yellow );
    const unsigned char col_bad = color_pair_idx( c_light_red );
    char buf[128];
    for( auto it = spikes.rbegin(); it != spikes.rend(); ++it ) {
        std::snprintf( buf, sizeof( buf ), "Spike #%llu: %.1fms (%s)",
                       static_cast<unsigned long long>( it->frame_idx ),
                       it->frame_ms, phase_name( it->dominant ) );
        sdltiles_shared::draw_string( *sdltiles_shared::font, sdltiles_shared::renderer, buf,
                                      point( tx, y ), it->frame_ms > 100.0 ? col_bad : col_warn );
        y += line_h;
    }

    SetRenderDrawBlendMode( sdltiles_shared::renderer, prev_blend );
}

} // namespace ccb::frame_profiler

#else

namespace ccb::frame_profiler
{

void draw_perf_overlay()
{
}

} // namespace ccb::frame_profiler

#endif // TILES
