#if defined(TILES)

#include <atomic>
#include <cmath>
#include <cstdint>
#include <string>
#include <thread>
#include <vector>

#include "cata_catch.h"
#include "domains/systems/cached_options.h"
#include "domains/systems/cata_scope_helpers.h"
#include "domains/systems/options.h"
#include "legacy_frontends/input/input.h"
#include "legacy_frontends/legacy_world_globals.h"
#include "legacy_frontends/sdl/frame_clock.h"
#include "legacy_frontends/sdl/sdltiles_android_async.h"
#include "legacy_frontends/sdl/smooth_camera.h"
#include "legacy_frontends/sdl/smooth_entities.h"
#include "options_helpers.h"
#include "session/sim_thread_bridge.h"

TEST_CASE( "smooth_camera_first_frame_starts_gliding_without_stall",
           "[android_smooth][smooth_camera]" )
{
    restore_on_out_of_scope restore_test_mode( test_mode );
    test_mode = false;
    override_option opt_anim( "ANIMATIONS", "true" );
    override_option opt_cam( "SMOOTH_CAMERA", "true" );
    override_option opt_ent( "SMOOTH_ENTITIES", "true" );
    override_option opt_time( "SMOOTH_CAMERA_TIME", "55" );

    reset_smooth_terrain_camera();
    reset_smooth_entities();
    ccb::frame_clock::instance().reset_for_test();
    on_out_of_scope cleanup( []() {
        reset_smooth_terrain_camera();
        reset_smooth_entities();
        ccb::frame_clock::instance().reset_for_test();
    } );

    constexpr int tw = 32;
    constexpr int th = 32;
    constexpr std::uint64_t avatar_id = 1001ULL;

    ccb::frame_clock::frame_pacing_config cfg;
    cfg.limit_mode = "auto";
    cfg.display_refresh_hz = 120.0;
    cfg.vsync_enabled = true;
    ccb::frame_clock::instance().configure_pacing( cfg );

    // Anchor at tile (10, 10) first.
    ccb::frame_clock::instance().begin_frame( 1000000 );
    const point pan_init = advance_smooth_terrain_pan_exact(
                               tripoint_abs_ms( 10, 10, 0 ), 0.0, 0.0, tw, th, false );
    smooth_entities_begin_frame( smooth_terrain_last_frame_info(), tw, th, false );
    const point ent_init = smooth_creature_offset_px_snapshot(
                               avatar_id, tripoint_abs_ms( 10, 10, 0 ),
                               tripoint_abs_ms( 10, 10, 0 ), true );
    ccb::frame_clock::instance().end_frame_scope();
    CHECK( pan_init == point::zero );
    CHECK( ent_init == point::zero );

    // Move 1 tile east -> frame 1 must immediately advance instead of stalling at 0% (full 32px lag).
    ccb::frame_clock::instance().begin_frame( 1008333 );
    const point pan1 = advance_smooth_terrain_pan_exact(
                           tripoint_abs_ms( 11, 10, 0 ), 0.0, 0.0, tw, th, false );
    const smooth_camera_frame_info info1 = smooth_terrain_last_frame_info();
    smooth_entities_begin_frame( info1, tw, th, false );
    const point ent1 = smooth_creature_offset_px_snapshot(
                           avatar_id, tripoint_abs_ms( 10, 10, 0 ),
                           tripoint_abs_ms( 11, 10, 0 ), true );
    ccb::frame_clock::instance().end_frame_scope();

    CHECK( info1.pan_active );
    CHECK( info1.dt_ms >= 8 );
    CHECK( info1.dt_ms <= 9 );
    CHECK( pan1.x > 0 );
    CHECK( pan1.x < tw );
    CHECK( ent1 == -info1.motion_pan_px );

    // Subsequent frame advances monotonically toward zero.
    ccb::frame_clock::instance().begin_frame( 1016666 );
    const point pan2 = advance_smooth_terrain_pan_exact(
                           tripoint_abs_ms( 11, 10, 0 ), 0.0, 0.0, tw, th, false );
    ccb::frame_clock::instance().end_frame_scope();
    CHECK( pan2.x < pan1.x );
    CHECK( pan2.x >= 0 );
}

TEST_CASE( "smooth_zoom_first_frame_starts_advancing_without_stall",
           "[android_smooth][smooth_camera]" )
{
    restore_on_out_of_scope restore_test_mode( test_mode );
    test_mode = false;
    override_option opt_anim( "ANIMATIONS", "true" );
    override_option opt_zoom( "SMOOTH_ZOOM", "true" );
    override_option opt_time( "SMOOTH_ZOOM_TIME", "75" );

    reset_smooth_terrain_camera();
    ccb::frame_clock::instance().reset_for_test();
    on_out_of_scope cleanup( []() {
        reset_smooth_terrain_camera();
        ccb::frame_clock::instance().reset_for_test();
    } );

    ccb::frame_clock::frame_pacing_config cfg;
    cfg.limit_mode = "auto";
    cfg.display_refresh_hz = 60.0;
    cfg.vsync_enabled = true;
    ccb::frame_clock::instance().configure_pacing( cfg );

    smooth_terrain_zoom_set_target( 16, /*snap=*/true );
    smooth_terrain_zoom_set_target( 32, /*snap=*/false );
    ccb::frame_clock::instance().begin_frame( 2000000 );
    const smooth_zoom_step step = advance_smooth_terrain_zoom( 32, 32, 1 );
    ccb::frame_clock::instance().end_frame_scope();
    CHECK( step.animating );
    CHECK( step.scale > 16.0 );
    CHECK( step.scale < 32.0 );
}

TEST_CASE( "resolve_display_buffer_scale_mode_avoids_android_non_integer_shimmer",
           "[android_smooth][scaling]" )
{
    using sdltiles_shared::resolve_display_buffer_scale_mode;

    CHECK( resolve_display_buffer_scale_mode( "none", 1280, 576, 2400, 1080, false ) ==
           SDL_SCALEMODE_NEAREST );
    CHECK( resolve_display_buffer_scale_mode( "none", 1280, 576, 2400, 1080, true ) ==
           SDL_SCALEMODE_LINEAR );
    CHECK( resolve_display_buffer_scale_mode( "none", 1280, 576, 2560, 1152, true ) ==
           SDL_SCALEMODE_NEAREST );
    CHECK( resolve_display_buffer_scale_mode( "nearest", 1280, 576, 2400, 1080, true ) ==
           SDL_SCALEMODE_NEAREST );
    CHECK( resolve_display_buffer_scale_mode( "linear", 1280, 576, 2560, 1152, true ) ==
           SDL_SCALEMODE_LINEAR );
    CHECK( resolve_display_buffer_scale_mode( "linear", 1280, 576, 2560, 1152, false ) ==
           SDL_SCALEMODE_LINEAR );
}

TEST_CASE( "android_named_action_routing_hot_vs_sync",
           "[android_smooth][sim_thread]" )
{
    bool hot = false;
    const auto move_n = sdltiles_shared::build_queued_named_gameplay_action( "UP", hot );
    CHECK( hot );
    CHECK_FALSE( move_n.requires_ui_sync );
    CHECK( move_n.action == "UP" );

    const auto move_ne = sdltiles_shared::build_queued_named_gameplay_action( "RIGHTUP", hot );
    CHECK( hot );
    CHECK_FALSE( move_ne.requires_ui_sync );

    const auto wait_act = sdltiles_shared::build_queued_named_gameplay_action( "pause", hot );
    CHECK( hot );
    CHECK_FALSE( wait_act.requires_ui_sync );

    const auto inv_act = sdltiles_shared::build_queued_named_gameplay_action( "INVENTORY", hot );
    CHECK_FALSE( hot );
    CHECK( inv_act.requires_ui_sync );

    const auto menu_act = sdltiles_shared::build_queued_named_gameplay_action( "MAIN_MENU", hot );
    CHECK_FALSE( hot );
    CHECK( menu_act.requires_ui_sync );
}

TEST_CASE( "android_top_level_state_store_and_sim_bridge_concurrent_tsan",
           "[android_smooth][sim_thread]" )
{
    auto &store = sdltiles_shared::android_top_level_state();
    store.reset();
    on_out_of_scope cleanup( [&store]() {
        store.reset();
    } );

    ccb::session::SimThreadBridge bridge;
    bridge.set_top_level_input_state( true, false );
    std::atomic<bool> stop{ false };
    std::atomic<int> consumed_inputs{ 0 };
    std::atomic<int> snapshots_read{ 0 };

    std::thread sim_worker( [&]() {
        for( int i = 0; i < 400; ++i ) {
            std::vector<input_event> list;
            list.emplace_back( '0' + ( i % 10 ), input_event_t::keyboard_char );
            store.publish_shortcuts( ( i % 2 == 0 ) ? "DEFAULTMODE" : "DEFAULTMODE____SHORTCUTS",
                                     std::move( list ), i );
            store.set_avatar_busy_for_tap_interrupt( ( i % 3 ) == 0 );
            store.set_zoom_level( 16 + ( i % 5 ) * 2 );
            ( void )store.take_shortcut_mutations();
            ccb::sim::session::QueuedGameplayInput q;
            while( bridge.try_pop_gameplay_input_from_sim( q ) ) {
                consumed_inputs.fetch_add( 1, std::memory_order_relaxed );
            }
        }
        stop.store( true, std::memory_order_release );
    } );

    int pushed_inputs = 0;
    while( !stop.load( std::memory_order_acquire ) ) {
        const auto snap = store.snapshot_shortcuts();
        ( void )snap;
        ( void )store.avatar_busy_for_tap_interrupt();
        ( void )store.zoom_level();
        snapshots_read.fetch_add( 1, std::memory_order_relaxed );
        if( pushed_inputs < 64 ) {
            store.queue_shortcut_mutation( {
                sdltiles_shared::android_shortcut_mutation::kind::move_to_front,
                "DEFAULTMODE",
                input_event( 'm', input_event_t::keyboard_char ),
                pushed_inputs
            } );
            bool hot = false;
            auto item = sdltiles_shared::build_queued_named_gameplay_action( "RIGHTUP", hot );
            if( bridge.push_gameplay_input_from_ui( std::move( item ) ) ) {
                ++pushed_inputs;
            }
        }
    }
    sim_worker.join();
    ccb::sim::session::QueuedGameplayInput leftover;
    while( bridge.try_pop_gameplay_input_from_sim( leftover ) ) {
        consumed_inputs.fetch_add( 1, std::memory_order_relaxed );
    }
    CHECK( snapshots_read.load() > 0 );
    CHECK( consumed_inputs.load() == pushed_inputs );
}

#endif // TILES
