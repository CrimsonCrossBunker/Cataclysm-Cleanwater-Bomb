#if defined(TILES)

#include <chrono>
#include <cstdio>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

#include "cata_catch.h"
#include "legacy_frontends/sdl/frame_profiler.h"

namespace
{

void record_synthetic_frame( ccb::frame_profiler::frame_profiler &prof,
                             const int64_t frame_start_us,
                             const int64_t work_us,
                             const int64_t present_us,
                             const double idle_sleep_ms = 0.0 )
{
    if( idle_sleep_ms > 0.0 ) {
        prof.record_idle_sleep_ms( idle_sleep_ms );
    }
    prof.begin_scope( ccb::frame_profiler::frame_phase::draw_terrain, frame_start_us );
    prof.end_scope( ccb::frame_profiler::frame_phase::draw_terrain, frame_start_us + work_us );
    prof.begin_scope( ccb::frame_profiler::frame_phase::present, frame_start_us + work_us );
    prof.end_scope( ccb::frame_profiler::frame_phase::present,
                    frame_start_us + work_us + present_us );
    prof.end_frame( frame_start_us + work_us + present_us );
}

} // namespace

TEST_CASE( "frame_profiler_scope_deduction_and_stale_epoch_guard", "[frame_profiler]" )
{
    ccb::frame_profiler::frame_profiler prof;
    prof.disable_csv();

    // draw_entities deducts from parent draw_terrain.
    prof.begin_scope( ccb::frame_profiler::frame_phase::draw_terrain, 1000000 );
    prof.begin_scope( ccb::frame_profiler::frame_phase::draw_entities, 1002000 );
    // Re-entrant same phase must be ignored cleanly.
    prof.begin_scope( ccb::frame_profiler::frame_phase::draw_entities, 1003000 );
    prof.end_scope( ccb::frame_profiler::frame_phase::draw_entities, 1004000 );
    prof.end_scope( ccb::frame_profiler::frame_phase::draw_entities, 1005000 );
    prof.end_scope( ccb::frame_profiler::frame_phase::draw_terrain, 1010000 );

    // draw_lightmap_fill does NOT deduct from draw_lighting and must not double-count work_ms.
    prof.begin_scope( ccb::frame_profiler::frame_phase::draw_lighting, 1010000 );
    prof.begin_scope( ccb::frame_profiler::frame_phase::draw_lightmap_fill, 1011000 );
    prof.end_scope( ccb::frame_profiler::frame_phase::draw_lightmap_fill, 1017000 );
    prof.end_scope( ccb::frame_profiler::frame_phase::draw_lighting, 1018000 );
    prof.note_lightmap_fill( 3 );
    prof.note_draw_cache_rebuild();

    // Leave an unclosed stale scope across end_frame; closing it next frame must be ignored.
    prof.begin_scope( ccb::frame_profiler::frame_phase::input_poll, 1019000 );
    prof.end_frame( 1020000 );

    const ccb::frame_profiler::frame_record *first = prof.latest_frame();
    REQUIRE( first != nullptr );
    CHECK( first->phase_ms( ccb::frame_profiler::frame_phase::draw_entities ) == Approx( 3.0 ) );
    CHECK( first->phase_ms( ccb::frame_profiler::frame_phase::draw_terrain ) == Approx( 7.0 ) );
    CHECK( first->phase_ms( ccb::frame_profiler::frame_phase::draw_lightmap_fill ) == Approx( 6.0 ) );
    CHECK( first->phase_ms( ccb::frame_profiler::frame_phase::draw_lighting ) == Approx( 8.0 ) );
    CHECK( first->work_ms == Approx( 18.0 ) );
    CHECK( first->lightmap_filled_layers == 3 );
    CHECK( first->draw_cache_rebuilt );
    CHECK( first->dominant == ccb::frame_profiler::frame_phase::draw_lightmap_fill );

    // Close stale scope from previous frame epoch, then finish frame 2 cleanly.
    prof.end_scope( ccb::frame_profiler::frame_phase::input_poll, 1030000 );
    prof.end_frame( 1031000 );
    const ccb::frame_profiler::frame_record *second = prof.latest_frame();
    REQUIRE( second != nullptr );
    CHECK( second->phase_ms( ccb::frame_profiler::frame_phase::input_poll ) == Approx( 0.0 ) );
}

TEST_CASE( "frame_profiler_dominant_attribution_summary_and_idle_gaps", "[frame_profiler]" )
{
    using ccb::frame_profiler::frame_phase;
    using ccb::frame_profiler::frame_record;

    frame_record save_heavy;
    save_heavy.phases_ms[static_cast<std::size_t>( frame_phase::sim_turn )] = 120.0;
    save_heavy.phases_ms[static_cast<std::size_t>( frame_phase::save_io )] = 85.0;
    save_heavy.work_ms = 125.0;
    save_heavy.frame_ms = 126.0;
    CHECK( ccb::frame_profiler::compute_dominant_phase( save_heavy ) == frame_phase::save_io );

    frame_record shift_heavy;
    shift_heavy.phases_ms[static_cast<std::size_t>( frame_phase::sim_turn )] = 100.0;
    shift_heavy.phases_ms[static_cast<std::size_t>( frame_phase::map_shift_gen )] = 65.0;
    shift_heavy.work_ms = 105.0;
    shift_heavy.frame_ms = 106.0;
    CHECK( ccb::frame_profiler::compute_dominant_phase( shift_heavy ) == frame_phase::map_shift_gen );

    frame_record vsync_heavy;
    vsync_heavy.phases_ms[static_cast<std::size_t>( frame_phase::draw_terrain )] = 2.0;
    vsync_heavy.phases_ms[static_cast<std::size_t>( frame_phase::present )] = 14.0;
    vsync_heavy.work_ms = 2.0;
    vsync_heavy.frame_ms = 16.0;
    CHECK( ccb::frame_profiler::compute_dominant_phase( vsync_heavy ) == frame_phase::present );

    ccb::frame_profiler::frame_profiler prof;
    prof.disable_csv();
    record_synthetic_frame( prof, 1000000, 5000, 5000 );
    record_synthetic_frame( prof, 1020000, 40000, 2000 );
    record_synthetic_frame( prof, 1500000, 110000, 5000, 400.0 );
    record_synthetic_frame( prof, 1635000, 8000, 4000 );

    const auto summary = prof.compute_summary();
    CHECK( summary.frame_count == 4u );
    CHECK( summary.gt33_count == 2 );
    CHECK( summary.gt50_count == 1 );
    CHECK( summary.gt100_count == 1 );
    CHECK( summary.max_ms == Approx( 115.0 ) );
    CHECK( summary.active_interval_count == 2u );

    const auto spikes = prof.recent_spikes();
    REQUIRE( spikes.size() == 2u );
    CHECK( spikes[0].frame_ms == Approx( 42.0 ) );
    CHECK( spikes[1].frame_ms == Approx( 115.0 ) );
}

TEST_CASE( "frame_profiler_csv_export_writes_expected_header_and_rows", "[frame_profiler]" )
{
    const auto stamp = std::chrono::steady_clock::now().time_since_epoch().count();
    const std::string csv_path =
        "/tmp/ccb_frame_profiler_test_" + std::to_string( stamp ) + ".csv";
    std::remove( csv_path.c_str() );

    ccb::frame_profiler::frame_profiler prof;
    REQUIRE( prof.enable_csv( csv_path ) );
    CHECK( prof.csv_enabled() );

    record_synthetic_frame( prof, 2000000, 8000, 4000 );
    record_synthetic_frame( prof, 2016000, 12000, 4000 );
    prof.flush_csv();

    std::ifstream in( csv_path );
    REQUIRE( in.good() );
    std::vector<std::string> lines;
    for( std::string line; std::getline( in, line ); ) {
        if( !line.empty() ) {
            lines.push_back( line );
        }
    }
    in.close();
    std::remove( csv_path.c_str() );

    REQUIRE( lines.size() == 3u );
    CHECK( lines[0] ==
           "frame_idx,timestamp_ms,interval_ms,frame_ms,work_ms,idle_sleep_ms,idle_gap,"
           "input_poll_ms,sim_turn_ms,save_io_ms,map_shift_gen_ms,draw_cache_rebuild_ms,"
           "draw_terrain_ms,draw_entities_ms,draw_lightmap_fill_ms,draw_lighting_ms,"
           "draw_sidebar_ui_ms,present_ms,lightmap_filled_layers,draw_cache_rebuilt,"
           "dominant_phase" );
}

TEST_CASE( "frame_profiler_overflow_depth_and_enabled_gate", "[frame_profiler]" )
{
    ccb::frame_profiler::frame_profiler prof;
    CHECK_FALSE( prof.enabled() );
    prof.set_overlay_enabled( true );
    CHECK( prof.enabled() );
    prof.set_overlay_enabled( false );
    CHECK_FALSE( prof.enabled() );

    // Nest more than kMaxScopeDepth (16) scopes; inner overflow must not pop outer scopes.
    prof.begin_scope( ccb::frame_profiler::frame_phase::draw_terrain, 1000 );
    for( int i = 0; i < 20; ++i ) {
        prof.begin_scope( ccb::frame_profiler::frame_phase::draw_entities, 1000 + i * 10 );
    }
    for( int i = 0; i < 20; ++i ) {
        prof.end_scope( ccb::frame_profiler::frame_phase::draw_entities, 2000 + i * 10 );
    }
    prof.end_scope( ccb::frame_profiler::frame_phase::draw_terrain, 5000 );
    prof.end_frame( 5000 );
    const ccb::frame_profiler::frame_record *rec = prof.latest_frame();
    REQUIRE( rec != nullptr );
    CHECK( rec->phase_ms( ccb::frame_profiler::frame_phase::draw_terrain ) > 0.0 );
}

#endif // TILES
