#if defined(TILES)

#include <atomic>
#include <cmath>
#include <cstdint>
#include <memory>
#include <string>
#include <thread>
#include <vector>

#include "avatar.h"
#include "cata_catch.h"
#include "domains/map/map.h"
#include "domains/map/map_helpers.h"
#include "domains/map/map_vehicle_ops.h"
#include "domains/systems/cached_options.h"
#include "domains/systems/cata_scope_helpers.h"
#include "domains/systems/coordinates.h"
#include "domains/systems/enums.h"
#include "domains/systems/options.h"
#include "domains/systems/type_id.h"
#include "domains/systems/units.h"
#include "domains/vehicles/vehicle.h"
#include "domains/vehicles/vehicle_topology_ops.h"
#include "legacy_frontends/input/input.h"
#include "legacy_frontends/input/input_context.h"
#include "legacy_frontends/legacy_world_globals.h"
#include "legacy_frontends/sdl/android_key_parse.h"
#include "legacy_frontends/sdl/frame_clock.h"
#include "legacy_frontends/sdl/render_world_snapshot.h"
#include "legacy_frontends/sdl/render_world_snapshot_tiles.h"
#include "legacy_frontends/sdl/sdltiles_android_async.h"
#include "legacy_frontends/sdl/smooth_camera.h"
#include "legacy_frontends/sdl/smooth_entities.h"
#include "legacy_frontends/sdl/view_snapshot.h"
#include "map_helpers_tests.h"
#include "options_helpers.h"
#include "player_helpers.h"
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

TEST_CASE( "resolve_display_buffer_scale_mode_keeps_crisp_nearest_by_default",
           "[android_smooth][scaling]" )
{
    using sdltiles_shared::resolve_display_buffer_scale_mode;

    CHECK( resolve_display_buffer_scale_mode( "none", 1280, 576, 2400, 1080, false ) ==
           SDL_SCALEMODE_NEAREST );
    CHECK( resolve_display_buffer_scale_mode( "none", 1280, 576, 2400, 1080, true ) ==
           SDL_SCALEMODE_NEAREST );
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

TEST_CASE( "projected_vehicle_ladder_captured_on_empty_lower_z",
           "[android_smooth][snapshot][vehicle][ladder]" )
{
    clear_map_without_vision();
    clear_avatar();
    build_test_map( ter_id( "t_pavement" ) );
    map &here = get_map();
    REQUIRE( here.supports_zlevels() );

    const tripoint_bub_ms top( 60, 60, 1 );
    const tripoint_bub_ms below( 60, 60, 0 );
    here.ter_set( top, ter_id( "t_open_air" ) );
    here.furn_set( top, furn_id( "f_null" ) );
    here.furn_set( below, furn_id( "f_null" ) );

    vehicle *const veh = here.add_vehicle(
                             vproto_id( "test_turret_rig" ), top, 0_degrees,
                             0, veh_spawn_status::PRISTINE, false, true );
    REQUIRE( veh != nullptr );
    veh->is_flying = true;
    REQUIRE( ccb::domains::vehicles::topology::install_part(
                 *veh, here, point_rel_ms::zero, vpart_id( "aisle" ) ) >= 0 );
    REQUIRE( ccb::domains::vehicles::topology::install_part(
                 *veh, here, point_rel_ms::zero, vpart_id( "ladder_3" ) ) >= 0 );
    veh->refresh();
    ccb::domains::maps::add_vehicle_to_cache( here, veh );
    on_out_of_scope cleanup( [&here, veh]() {
        here.destroy_vehicle( veh );
    } );

    REQUIRE( here.access_cache( 0 ).vehicle_list.empty() );
    REQUIRE( here.cached_veh_ladders.count( below ) == 1U );
    const bool ladders_on_z0 =
        ccb::legacy_frontends::sdl_snapshot::has_vehicle_ladders_on_z( here, 0 );
    CHECK( ladders_on_z0 );
    CHECK( ccb::legacy_frontends::sdl_snapshot::has_vehicle_ladders_on_z( here, -1 ) );
    CHECK_FALSE( ccb::legacy_frontends::sdl_snapshot::has_vehicle_ladders_on_z( here, 2 ) );
    CHECK_FALSE( ccb::legacy_frontends::sdl_snapshot::has_vehicle_ladders_on_z( here, -3 ) );

    const tile_render_info::sprite var{ lit_level::LOW, {} };
    const tile_render_info tri( tile_render_info::tile_view_data( below ),
                                tile_render_info::tile_render_scratch{}, var );
    const render_snapshot_capture_request req;
    render_world_snapshot snap;
    ccb::legacy_frontends::sdl_snapshot::capture_tile_override_layers(
        here, get_avatar(), tri, var, req, false, false, ladders_on_z0, snap );

    REQUIRE( snap.override_views.size() == 1U );
    CHECK( snap.override_views[0].first == below );
    REQUIRE( snap.override_views[0].second.furniture.has_value() );
    CHECK( snap.override_views[0].second.furniture->id == "f_rope_up" );
}

TEST_CASE( "stationary_vehicle_walk_keeps_vehicle_locked_to_world_and_avatar_centered",
           "[android_smooth][smooth_camera][vehicle]" )
{
    restore_on_out_of_scope restore_test_mode( test_mode );
    test_mode = false;
    override_option opt_anim( "ANIMATIONS", "true" );
    override_option opt_cam( "SMOOTH_CAMERA", "true" );
    override_option opt_ent( "SMOOTH_ENTITIES", "true" );
    override_option opt_time( "SMOOTH_CAMERA_TIME", "55" );

    clear_map_without_vision();
    clear_avatar();
    build_test_map( ter_id( "t_pavement" ) );
    reset_smooth_terrain_camera();
    reset_smooth_entities();
    ccb::frame_clock::instance().reset_for_test();
    on_out_of_scope cleanup( []() {
        reset_smooth_terrain_camera();
        reset_smooth_entities();
        ccb::frame_clock::instance().reset_for_test();
    } );

    map &here = get_map();
    avatar &you = get_avatar();
    const tripoint_bub_ms tile0( 60, 60, 0 );
    const tripoint_bub_ms tile1( 61, 60, 0 );
    vehicle *const veh = here.add_vehicle(
                             vproto_id( "test_turret_rig" ), tile0, 0_degrees,
                             0, veh_spawn_status::PRISTINE, false, true );
    REQUIRE( veh != nullptr );
    REQUIRE( ccb::domains::vehicles::topology::install_part(
                 *veh, here, point_rel_ms::zero, vpart_id( "aisle" ) ) >= 0 );
    REQUIRE( ccb::domains::vehicles::topology::install_part(
                 *veh, here, point_rel_ms::east, vpart_id( "aisle" ) ) >= 0 );
    veh->refresh();
    ccb::domains::maps::add_vehicle_to_cache( here, veh );
    on_out_of_scope destroy_veh( [&here, veh]() {
        here.destroy_vehicle( veh );
    } );
    REQUIRE( here.veh_at( tile1 ) );

    auto producer = std::make_unique<render_world_snapshot_producer>();
    const view_snapshot empty_cache;
    render_snapshot_capture_request req;
    req.draw_min_z = 0;
    req.min_row = 0;
    req.max_row = 0;

    constexpr int tw = 32;
    constexpr int th = 32;
    ccb::frame_clock::frame_pacing_config cfg;
    cfg.limit_mode = "auto";
    cfg.display_refresh_hz = 120.0;
    cfg.vsync_enabled = true;
    ccb::frame_clock::instance().configure_pacing( cfg );

    you.setpos( here, tile0 );
    ccb::domains::maps::board_vehicle( here, tile0, &you );
    req.center = tile0;
    capture_and_publish_render_world_snapshot( *producer, here, you, empty_cache, req );
    producer->channel.acquire_latest();
    const render_world_snapshot &snap1 = producer->channel.reader_buffer();
    REQUIRE( snap1.header.player_vehicle_id != 0 );

    const tripoint_abs_ms abs0 = here.get_abs( tile0 );
    const tripoint_abs_ms abs1 = here.get_abs( tile1 );
    ccb::frame_clock::instance().begin_frame( 1000000 );
    ( void )advance_smooth_terrain_pan_exact( abs0, 0.0, 0.0, tw, th, false );
    smooth_entities_begin_frame( smooth_terrain_last_frame_info(), tw, th, false );
    const render_vehicle_entry *const v1 = snap1.find_vehicle( snap1.header.player_vehicle_id );
    REQUIRE( v1 != nullptr );
    CHECK( smooth_vehicle_offset_px_exact(
               v1->stable_id, v1->prev_exact_x, v1->prev_exact_y,
               v1->exact_x, v1->exact_y, v1->abs_pos.z(),
               v1->is_player_vehicle ) == point::zero );
    CHECK( ccb::legacy_frontends::sdl_snapshot::resolve_continuous_critter_offset(
               snap1, tile0 ) == point::zero );
    ccb::frame_clock::instance().end_frame_scope();

    ccb::domains::maps::unboard_vehicle( here, tile0 );
    you.setpos( here, tile1 );
    ccb::domains::maps::board_vehicle( here, tile1, &you );
    req.center = tile1;
    capture_and_publish_render_world_snapshot( *producer, here, you, empty_cache, req );
    producer->channel.acquire_latest();
    const render_world_snapshot &snap2 = producer->channel.reader_buffer();
    const render_vehicle_entry *const v2 = snap2.find_vehicle( snap2.header.player_vehicle_id );
    REQUIRE( v2 != nullptr );
    CHECK( v2->exact_x == Approx( v2->prev_exact_x ) );
    CHECK( v2->exact_y == Approx( v2->prev_exact_y ) );

    ccb::frame_clock::instance().begin_frame( 1008333 );
    ( void )advance_smooth_terrain_pan_exact( abs1, 0.0, 0.0, tw, th, false );
    const smooth_camera_frame_info info1 = smooth_terrain_last_frame_info();
    smooth_entities_begin_frame( info1, tw, th, false );
    REQUIRE( info1.pan_active );
    CHECK( smooth_vehicle_offset_px_exact(
               v2->stable_id, v2->prev_exact_x, v2->prev_exact_y,
               v2->exact_x, v2->exact_y, v2->abs_pos.z(),
               v2->is_player_vehicle ) == point::zero );
    CHECK( ccb::legacy_frontends::sdl_snapshot::resolve_continuous_critter_offset(
               snap2, tile1 ) == -info1.motion_pan_px );
    ccb::frame_clock::instance().end_frame_scope();

    // Moving vehicle: passenger still locks to vehicle offset instead of lagging behind.
    reset_smooth_terrain_camera();
    reset_smooth_entities();
    ccb::frame_clock::instance().reset_for_test();
    ccb::frame_clock::instance().configure_pacing( cfg );

    render_world_snapshot moving_snap;
    constexpr std::uint64_t mv_id = 0xCAFEBABEULL;
    render_vehicle_entry mv_veh;
    mv_veh.stable_id = mv_id;
    mv_veh.abs_pos = tripoint_abs_ms( 11, 10, 0 );
    mv_veh.prev_abs_pos = tripoint_abs_ms( 10, 10, 0 );
    mv_veh.exact_x = 11.0;
    mv_veh.exact_y = 10.0;
    mv_veh.prev_exact_x = 10.0;
    mv_veh.prev_exact_y = 10.0;
    mv_veh.is_player_vehicle = true;
    mv_veh.is_subtile = false;
    moving_snap.vehicles.emplace( mv_id, std::move( mv_veh ) );
    render_creature_entry rider;
    rider.stable_id = 2002ULL;
    rider.bub_pos = tripoint_bub_ms( 11, 10, 0 );
    rider.abs_pos = tripoint_abs_ms( 11, 10, 0 );
    rider.prev_abs_pos = tripoint_abs_ms( 10, 10, 0 );
    rider.is_avatar = true;
    rider.passenger_vehicle_id = mv_id;
    moving_snap.creatures.emplace( rider.bub_pos, rider );

    ccb::frame_clock::instance().begin_frame( 2000000 );
    ( void )advance_smooth_terrain_pan_exact(
        tripoint_abs_ms( 10, 10, 0 ), 0.0, 0.0, tw, th, false );
    smooth_entities_begin_frame( smooth_terrain_last_frame_info(), tw, th, false );
    ( void )smooth_vehicle_offset_px_exact( mv_id, 10.0, 10.0, 10.0, 10.0, 0, true );
    ccb::frame_clock::instance().end_frame_scope();

    ccb::frame_clock::instance().begin_frame( 2008333 );
    ( void )advance_smooth_terrain_pan_exact(
        tripoint_abs_ms( 11, 10, 0 ), 0.0, 0.0, tw, th, false );
    const smooth_camera_frame_info info_mv = smooth_terrain_last_frame_info();
    smooth_entities_begin_frame( info_mv, tw, th, false );
    REQUIRE( info_mv.pan_active );
    CHECK( ccb::legacy_frontends::sdl_snapshot::resolve_continuous_critter_offset(
               moving_snap, rider.bub_pos ) == -info_mv.motion_pan_px );
    ccb::frame_clock::instance().end_frame_scope();
}

TEST_CASE( "smooth_camera_snaps_stale_glide_after_modal_pause",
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
    ccb::frame_clock::frame_pacing_config cfg;
    cfg.limit_mode = "auto";
    cfg.display_refresh_hz = 120.0;
    cfg.vsync_enabled = true;
    ccb::frame_clock::instance().configure_pacing( cfg );

    ccb::frame_clock::instance().begin_frame( 1000000 );
    ( void )advance_smooth_terrain_pan_exact(
        tripoint_abs_ms( 10, 10, 0 ), 0.0, 0.0, tw, th, false );
    ccb::frame_clock::instance().end_frame_scope();

    ccb::frame_clock::instance().begin_frame( 1008000 );
    const point pan1 = advance_smooth_terrain_pan_exact(
                           tripoint_abs_ms( 11, 10, 0 ), 0.0, 0.0, tw, th, false );
    const smooth_camera_frame_info info1 = smooth_terrain_last_frame_info();
    ccb::frame_clock::instance().end_frame_scope();
    REQUIRE( info1.pan_active );
    CHECK( pan1.x > 0 );

    ccb::frame_clock::instance().begin_frame( 1016000 );
    const point pan2 = advance_smooth_terrain_pan_exact(
                           tripoint_abs_ms( 11, 10, 0 ), 0.0, 0.0, tw, th, false );
    const smooth_camera_frame_info info2 = smooth_terrain_last_frame_info();
    ccb::frame_clock::instance().end_frame_scope();
    REQUIRE( info2.pan_active );
    CHECK( pan2.x > 0 );

    // Pause > 350ms (e.g. modal prompt) must snap stale glide instead of kicking on resume.
    ccb::frame_clock::instance().begin_frame( 1516000 );
    const point pan3 = advance_smooth_terrain_pan_exact(
                           tripoint_abs_ms( 11, 10, 0 ), 0.0, 0.0, tw, th, false );
    const smooth_camera_frame_info info3 = smooth_terrain_last_frame_info();
    ccb::frame_clock::instance().end_frame_scope();
    CHECK( pan3 == point::zero );
    CHECK_FALSE( info3.pan_active );
    CHECK( info3.motion_pan_px == point::zero );

    // Next step glides fresh immediately.
    ccb::frame_clock::instance().begin_frame( 1524000 );
    const point pan4 = advance_smooth_terrain_pan_exact(
                           tripoint_abs_ms( 12, 10, 0 ), 0.0, 0.0, tw, th, false );
    const smooth_camera_frame_info info4 = smooth_terrain_last_frame_info();
    ccb::frame_clock::instance().end_frame_scope();
    CHECK( info4.pan_active );
    CHECK( pan4.x > 0 );
}

TEST_CASE( "recovery_redraw_completion_and_deferred_prewarm_policies",
           "[android_smooth][renderer_recovery]" )
{
    using sdltiles_shared::should_complete_recovery_redraw_after_published_frame;
    using sdltiles_shared::should_schedule_recovery_prewarm;

    CHECK_FALSE( should_complete_recovery_redraw_after_published_frame( false, 0 ) );
    CHECK_FALSE( should_complete_recovery_redraw_after_published_frame( false, 1 ) );
    CHECK( should_complete_recovery_redraw_after_published_frame( true, 0 ) );
    CHECK( should_complete_recovery_redraw_after_published_frame( true, 1 ) );
    CHECK_FALSE( should_complete_recovery_redraw_after_published_frame( true, 2 ) );

    CHECK_FALSE( should_schedule_recovery_prewarm( 0, 0 ) );
    CHECK_FALSE( should_schedule_recovery_prewarm( 4, 4 ) );
    CHECK( should_schedule_recovery_prewarm( 4, 5 ) );
}

TEST_CASE( "android_extra_button_and_gesture_key_parse_function_keys", "[android_smooth]" )
{
    using namespace sdltiles_shared;
    for( int n = 1; n <= 12; ++n ) {
        CHECK( parse_android_function_key( "F" + std::to_string( n ) ) == KEY_F( n ) );
        CHECK( parse_android_function_key( "f" + std::to_string( n ) ) == KEY_F( n ) );
    }
    const char *bad_inputs[] = {
        "", "F", "F0", "F01", "F08", "F13", "F8 ", " F8", "FF", "tab"
    };
    for( const char *bad : bad_inputs ) {
        CAPTURE( bad );
        CHECK_FALSE( parse_android_function_key( bad ).has_value() );
    }
    CHECK_FALSE( parse_android_extra_button_event( "" ).has_value() );

    const auto f8 = parse_android_extra_button_event( "F8" );
    const auto f9 = parse_android_extra_button_event( "f9" );
    REQUIRE( ( f8.has_value() && f9.has_value() ) );
    CHECK( f8->type == input_event_t::keyboard_char );
    CHECK( f8->sequence == std::vector<int> { KEY_F( 8 ) } );
    CHECK( f8->text.empty() );
    CHECK( f9->type == input_event_t::keyboard_char );
    CHECK( f9->sequence == std::vector<int> { KEY_F( 9 ) } );
    CHECK( f9->text.empty() );

    const std::string samples[] = { "a", " ", "中" };
    for( const std::string &sample : samples ) {
        CAPTURE( sample );
        const auto ev = parse_android_extra_button_event( sample );
        REQUIRE( ev.has_value() );
        CHECK( ev->type == input_event_t::keyboard_char );
        CHECK( ev->sequence == std::vector<int> { static_cast<int>( UTF8_getch( sample ) ) } );
        CHECK( ev->text == sample );
    }
    CHECK( parse_android_key_code( "" ) == -1 );
    CHECK( parse_android_key_code( "F5" ) == KEY_F( 5 ) );
    CHECK( parse_android_key_code( "f12" ) == KEY_F( 12 ) );
    CHECK( parse_android_key_code( "." ) == '.' );
    CHECK( parse_android_key_code( "K" ) == 'K' );

    input_context ctxt( "DEFAULTMODE" );
    ctxt.register_action( "tidy_containers" );
    ctxt.register_action( "tidy_containers_rules" );
    ctxt.register_action( "select_default_ammo" );
    ctxt.register_action( "coop_session" );
    const auto f3 = parse_android_extra_button_event( "F3" );
    const auto f10 = parse_android_extra_button_event( "F10" );
    REQUIRE( ( f3.has_value() && f10.has_value() ) );
    CHECK( ctxt.input_to_action( *f8 ) == "tidy_containers" );
    CHECK( ctxt.input_to_action( *f9 ) == "tidy_containers_rules" );
    CHECK( ctxt.input_to_action( *f3 ) == "select_default_ammo" );
    CHECK( ctxt.input_to_action( *f10 ) == "coop_session" );
}

#endif // TILES
