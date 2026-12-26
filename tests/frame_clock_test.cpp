#if defined(TILES)

#include <cmath>
#include <cstdint>
#include <limits>
#include <string>

#include "cata_catch.h"
#include "domains/systems/options.h"
#include "legacy_frontends/legacy_world_globals.h"
#include "legacy_frontends/sdl/frame_clock.h"

TEST_CASE( "frame_clock_resolves_pacing_targets_across_modes", "[frame_clock]" )
{
    SECTION( "auto mode uses display refresh rate with fallback" ) {
        ccb::frame_clock::frame_pacing_config cfg;
        cfg.limit_mode = "auto";
        cfg.vsync_enabled = true;

        cfg.display_refresh_hz = 60.0;
        const auto t60 = ccb::frame_clock::resolve_frame_pacing( cfg );
        CHECK( t60.target_fps == 60 );
        CHECK( t60.frame_period_us == 16667 );
        CHECK( t60.present_gate_us == 8333 );
        CHECK( t60.present_interval_ms == 17u );

        cfg.display_refresh_hz = 120.0;
        const auto t120 = ccb::frame_clock::resolve_frame_pacing( cfg );
        CHECK( t120.target_fps == 120 );
        CHECK( t120.frame_period_us == 8333 );
        CHECK( t120.present_gate_us == 4166 );
        CHECK( t120.present_interval_ms == 8u );

        cfg.display_refresh_hz = 144.0;
        const auto t144 = ccb::frame_clock::resolve_frame_pacing( cfg );
        CHECK( t144.target_fps == 144 );
        CHECK( t144.frame_period_us == 6944 );

        cfg.display_refresh_hz = 0.0;
        const auto fallback_zero = ccb::frame_clock::resolve_frame_pacing( cfg );
        CHECK( fallback_zero.target_fps == 60 );
        CHECK( fallback_zero.frame_period_us == 16667 );

        cfg.display_refresh_hz = std::numeric_limits<double>::quiet_NaN();
        const auto fallback_nan = ccb::frame_clock::resolve_frame_pacing( cfg );
        CHECK( fallback_nan.target_fps == 60 );
    }

    SECTION( "explicit FPS limits and unlimited mode" ) {
        ccb::frame_clock::frame_pacing_config cfg;
        cfg.display_refresh_hz = 60.0;
        cfg.vsync_enabled = true;

        cfg.limit_mode = "30";
        const auto t30 = ccb::frame_clock::resolve_frame_pacing( cfg );
        CHECK( t30.target_fps == 30 );
        CHECK( t30.frame_period_us == 33333 );
        CHECK( t30.present_gate_us == 32333 );
        CHECK( t30.present_interval_ms == 33u );

        cfg.limit_mode = "60";
        cfg.vsync_enabled = false;
        const auto t60_novsync = ccb::frame_clock::resolve_frame_pacing( cfg );
        CHECK( t60_novsync.target_fps == 60 );
        CHECK( t60_novsync.present_gate_us == 15667 );

        cfg.limit_mode = "120";
        const auto t120 = ccb::frame_clock::resolve_frame_pacing( cfg );
        CHECK( t120.target_fps == 120 );
        CHECK( t120.frame_period_us == 8333 );

        cfg.limit_mode = "unlimited";
        const auto tunlim = ccb::frame_clock::resolve_frame_pacing( cfg );
        CHECK( tunlim.target_fps == 0 );
        CHECK( tunlim.target_hz == 0.0 );
        CHECK( tunlim.frame_period_us == 0 );
        CHECK( tunlim.present_gate_us == 0 );
        CHECK( tunlim.present_interval_ms == 0u );
    }
}

TEST_CASE( "frame_clock_lerp_and_sim_step_contract", "[frame_clock]" )
{
    CHECK( ccb::frame_clock::lerp_scalar( 10.0, 20.0, -0.5 ) == Approx( 10.0 ) );
    CHECK( ccb::frame_clock::lerp_scalar( 10.0, 20.0, 0.25 ) == Approx( 12.5 ) );
    CHECK( ccb::frame_clock::lerp_scalar( 10.0, 20.0, 1.5 ) == Approx( 20.0 ) );

    const ccb::frame_clock::vec2d p0{ -4.0, 12.0 };
    const ccb::frame_clock::vec2d p1{ 6.0, 2.0 };
    const ccb::frame_clock::vec2d mid = ccb::frame_clock::lerp_vec2d( p0, p1, 0.4 );
    CHECK( mid.x == Approx( 0.0 ) );
    CHECK( mid.y == Approx( 8.0 ) );

    ccb::frame_clock::frame_clock_state st;
    CHECK( st.snapshot().sim_step == 0u );
    CHECK( st.snapshot().sim_alpha == Approx( 1.0 ) );
    st.set_sim_alpha( 0.35 );
    CHECK( st.snapshot().sim_alpha == Approx( 0.35 ) );
    st.set_sim_alpha( 2.0 );
    CHECK( st.snapshot().sim_alpha == Approx( 1.0 ) );
    st.advance_sim_step();
    CHECK( st.snapshot().sim_step == 1u );
    CHECK( st.snapshot().sim_alpha == Approx( 1.0 ) );
}

TEST_CASE( "frame_clock_frame_scopes_clamping_and_pacing_waits", "[frame_clock]" )
{
    ccb::frame_clock::frame_clock_state st;

    st.begin_frame( 1000000 );
    CHECK( st.in_frame_scope() );
    CHECK( st.snapshot().frame_index == 1u );
    CHECK( st.snapshot().now_ms == 1000 );
    CHECK( st.snapshot().dt_ms == 0 );

    st.begin_frame( 1050000 );
    CHECK( st.snapshot().frame_index == 1u );
    CHECK( st.snapshot().now_ms == 1000 );
    st.end_frame_scope();
    CHECK( st.in_frame_scope() );
    st.end_frame_scope();
    CHECK_FALSE( st.in_frame_scope() );

    st.begin_frame( 1200000 );
    CHECK( st.snapshot().frame_index == 2u );
    CHECK( st.snapshot().dt_ms == 50 );
    CHECK( st.snapshot().effect_dt_ms == 66 );
    st.end_frame_scope();

    st.begin_frame( 1100000 );
    CHECK( st.snapshot().raw_dt_us == 0 );
    CHECK( st.snapshot().dt_ms == 0 );
    st.end_frame_scope();

    SECTION( "present gate enforces spacing when not due" ) {
        ccb::frame_clock::frame_pacing_config cfg;
        cfg.limit_mode = "60";
        cfg.display_refresh_hz = 60.0;
        cfg.vsync_enabled = false;
        st.configure_pacing( cfg );

        CHECK( st.present_due( 1000000 ) );
        CHECK( st.ms_until_present_due( 1000000 ) == 0u );

        st.record_present( 1000000, 100 );
        CHECK_FALSE( st.present_due( 1005000 ) );
        CHECK( st.ms_until_present_due( 1005000 ) == 11u );
        CHECK( st.present_due( 1015667 ) );
        CHECK( st.ms_until_present_due( 1015667 ) == 0u );
    }

    SECTION( "phase-locked anim wait avoids drift and clamps to >= 1ms" ) {
        ccb::frame_clock::frame_pacing_config cfg;
        cfg.limit_mode = "auto";
        cfg.display_refresh_hz = 60.0;
        cfg.vsync_enabled = true;
        st.configure_pacing( cfg );

        st.begin_frame( 2000000 );
        st.end_frame_scope();
        st.record_present( 2016667, 14667 );

        const int wait_after_present = st.next_frame_wait_ms( 2016667 );
        CHECK( wait_after_present >= 14 );
        CHECK( wait_after_present <= 16 );

        // Calling right before the deadline must never return < 1ms or overshoot twice.
        const int min_wait = st.next_frame_wait_ms( 2031300 );
        CHECK( min_wait >= 1 );

        cfg.limit_mode = "unlimited";
        st.configure_pacing( cfg );
        CHECK( st.next_frame_wait_ms( 2031300 ) == 1 );
    }
}

TEST_CASE( "performance_options_frame_rate_limit_and_perf_overlay_registered", "[frame_clock]" )
{
    const options_manager &opts = get_options();
    REQUIRE( opts.has_option( "FRAME_RATE_LIMIT" ) );
    REQUIRE( opts.has_option( "PERF_OVERLAY" ) );
    const options_manager::cOpt &fps_opt = opts.get_option( "FRAME_RATE_LIMIT" );
    CHECK( fps_opt.getValue( true ) == "auto" );
    CHECK( opts.get_option<bool>( "PERF_OVERLAY" ) == false );
}

#endif // TILES
