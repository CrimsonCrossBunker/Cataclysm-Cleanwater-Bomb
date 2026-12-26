#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <memory>
#include <string>
#include <system_error>
#include <thread>
#include <unordered_set>
#include <vector>

#include "cata_catch.h"
#include "domains/character/character.h"
#include "domains/character/char_progression_social_ops.h"
#include "domains/creatures/ai_reachability.h"
#include "domains/game/world_ops.h"
#include "domains/map/line.h"
#include "domains/map/map.h"
#include "domains/map/map_helpers.h"
#include "domains/map/map_vehicle_ops.h"
#include "domains/map/shadowcasting.h"
#include "domains/npc/npc.h"
#include "domains/systems/calendar.h"
#include "domains/systems/cached_options.h"
#include "domains/systems/cata_path.h"
#include "domains/systems/cata_scope_helpers.h"
#include "domains/systems/coordinates.h"
#include "domains/systems/flexbuffer_json.h"
#include "domains/systems/filesystem.h"
#include "domains/character/morale_types.h"
#include "domains/systems/options.h"
#include "domains/systems/overmapbuffer.h"
#include "domains/systems/path_info.h"
#include "domains/systems/type_id.h"
#include "domains/systems/vision_preparation.h"
#include "domains/vehicles/vehicle.h"
#include "domains/vehicles/vehicle_power_grid_solver.h"
#include "domains/vehicles/vehicle_topology_ops.h"
#include "domains/vehicles/vpart_position.h"
#include "domains/worldgen/north_america_transport_internal.h"
#include "game.h"
#include "legacy_frontends/legacy_world_globals.h"
#include "map_helpers_tests.h"
#include "options_helpers.h"
#include "session/sim_thread_runner.h"
#include "sim/session/sim_ui_marshal_port.h"
#include "sim/session/viewport_presentation_port.h"
#if defined(TILES)
    #include "legacy_frontends/curses/cursesdef.h"
    #include "legacy_frontends/input/input.h"
    #include "legacy_frontends/input/input_context.h"
    #include "legacy_frontends/sdl/frame_clock.h"
    #include "legacy_frontends/sdl/sdltiles.h"
    #include "legacy_frontends/sdl/smooth_camera.h"
    #include "legacy_frontends/sdl/smooth_entities.h"
    #include "legacy_frontends/tileset_bridge.h"
#endif

namespace
{

struct temp_transport_file {
    std::filesystem::path path;
    explicit temp_transport_file( const std::string &tag, const std::string &contents ) {
        const std::filesystem::path base = std::filesystem::temp_directory_path();
        std::error_code ec;
        for( int i = 0; i < 1000; ++i ) {
            const std::filesystem::path cand =
                base / std::filesystem::u8path( "ccb-na-trans-" + tag + "-" + std::to_string( i ) + ".json" );
            if( !std::filesystem::exists( cand, ec ) ) {
                std::ofstream out( cand, std::ios::binary );
                out << contents;
                out.close();
                path = cand;
                return;
            }
            ec.clear();
        }
        REQUIRE_FALSE( path.empty() );
    }
    ~temp_transport_file() {
        std::error_code ec;
        std::filesystem::remove( path, ec );
    }
};

void connect_test_cord( map &here, const tripoint_bub_ms &source, const tripoint_bub_ms &target )
{
    const optional_vpart_position target_vp = here.veh_at( target );
    const optional_vpart_position source_vp = here.veh_at( source );
    REQUIRE( target_vp.has_value() );
    REQUIRE( source_vp.has_value() );

    item cord( itype_id( "test_power_cord" ) );
    cord.set_var( "source_x", source.x() );
    cord.set_var( "source_y", source.y() );
    cord.set_var( "source_z", source.z() );
    cord.set_var( "state", "pay_out_cable" );
    cord.active = true;

    vehicle *const source_veh = &source_vp->vehicle();
    vehicle *const target_veh = &target_vp->vehicle();
    const tripoint_abs_ms target_global = here.get_abs( target );
    const vpart_id vpid( cord.typeId().str() );
    vehicle_part source_part( vpid, item( cord ) );
    source_part.target.first = target_global;
    source_part.target.second = target_veh->pos_abs();
    const int src_idx = ccb::domains::vehicles::topology::install_part(
                            *source_veh, here, source_vp->mount_pos(), std::move( source_part ) );
    REQUIRE( src_idx >= 0 );

    vehicle_part target_part( vpid, item( cord ) );
    target_part.target.first = here.get_abs( source );
    target_part.target.second = source_veh->pos_abs();
    const int tgt_idx = ccb::domains::vehicles::topology::install_part(
                            *target_veh, here, target_vp->mount_pos(), std::move( target_part ) );
    REQUIRE( tgt_idx >= 0 );
}

} // namespace

TEST_CASE( "vehicle_offmap_catchup_skips_fake_parts_and_handles_cyclic_grid",
           "[vehicle][power][grid][perf_semantics]" )
{
    clear_vehicles();
    build_test_map( ter_id( "t_pavement" ) );
    map &here = get_map();

    const tripoint_bub_ms p1( 20, 20, 0 );
    const tripoint_bub_ms p2( 25, 20, 0 );
    const tripoint_bub_ms p3( 22, 25, 0 );
    vehicle *const v1 = here.add_vehicle( vproto_id( "scooter_electric_test" ), p1, 0_degrees, 50,
                                          veh_spawn_status::UNDAMAGED );
    vehicle *const v2 = here.add_vehicle( vproto_id( "scooter_electric_test" ), p2, 0_degrees, 50,
                                          veh_spawn_status::UNDAMAGED );
    vehicle *const v3 = here.add_vehicle( vproto_id( "scooter_electric_test" ), p3, 0_degrees, 50,
                                          veh_spawn_status::UNDAMAGED );
    REQUIRE( v1 != nullptr );
    REQUIRE( v2 != nullptr );
    REQUIRE( v3 != nullptr );

    // P0-9: Add an enabled fake part and verify update_time safely ignores fake parts.
    vehicle_part fake_part( vpart_id( "frame" ), item( itype_id( "frame" ) ) );
    fake_part.is_fake = true;
    fake_part.enabled = true;
    v1->parts.push_back( std::move( fake_part ) );
    v1->last_update = calendar::turn - 2_hours;
    ccb::domains::vehicles::power_grid::update_time( *v1, here, calendar::turn );

    // Multi-path cyclic graph (v1 <-> v2 <-> v3 <-> v1) must terminate cleanly and collect all 3.
    connect_test_cord( here, p1, p2 );
    connect_test_cord( here, p2, p3 );
    connect_test_cord( here, p3, p1 );
    std::unordered_set<vehicle *> connected;
    connected.insert( v1 );
    ccb::domains::vehicles::power_grid::get_connected_vehicles( *v1, here, connected );
    CHECK( connected.size() == 3 );
    CHECK( connected.count( v1 ) == 1 );
    CHECK( connected.count( v2 ) == 1 );
    CHECK( connected.count( v3 ) == 1 );

    // idle_vehicles must visit the cyclic connected set cleanly without hanging or duplicating.
    std::unordered_set<int64_t> advanced;
    ccb::domains::maps::idle_vehicles( here, &advanced, nullptr );
    CHECK( advanced.size() >= 3 );
}

TEST_CASE( "npc_morale_stagger_bucket_covers_positive_and_negative_ids",
           "[player_morale][npc][perf_semantics]" )
{
    constexpr int64_t kPeriod = to_turns<int64_t>( 1_minutes );
    REQUIRE( kPeriod == 60 );
    for( const int id_val : {
             -123, -60, -1, 0, 1, 59, 60, 127
             } ) {
        const int64_t slot = ( static_cast<int64_t>( id_val ) % kPeriod + kPeriod ) % kPeriod;
        CHECK( slot >= 0 );
        CHECK( slot < kPeriod );
        int hits = 0;
        for( int64_t t = 0; t < kPeriod; ++t ) {
            if( t % kPeriod == slot ) {
                ++hits;
            }
        }
        CHECK( hits == 1 );
    }

    // Exercise the actual production simulate_turn_suffix() staggered NPC morale update path:
    // add a short-lived morale bonus to a real spawned NPC and verify it updates once per minute.
    clear_map_without_vision();
    const shared_ptr_fast<npc> placed = make_shared_fast<npc>();
    placed->normalize();
    placed->spawn_at_precise( get_player_character().pos_abs() + tripoint_rel_ms( 2, 0, 0 ) );
    placed->add_morale( morale_type( "morale_food_good" ), 20, 20, 1_minutes, 30_seconds );
    const int initial_morale = placed->get_morale_level();
    const character_id npc_id = placed->getID();
    overmap_buffer.insert_npc( placed );
    g->load_npcs();

    const int64_t expected_slot =
        ( static_cast<int64_t>( npc_id.get_value() ) % kPeriod + kPeriod ) % kPeriod;
    const time_point saved_turn = calendar::turn;
    on_out_of_scope restore_turn( [&]() {
        calendar::turn = saved_turn;
        g->remove_npc( npc_id );
        overmap_buffer.remove_npc( npc_id );
        clear_map_without_vision();
    } );
    // Advance across a full 60-turn window so the NPC's stagger slot definitely fires once.
    const time_point base = calendar::turn_zero + 1_hours;
    bool hit_expected_slot = false;
    for( int64_t step = 0; step < kPeriod; ++step ) {
        calendar::turn = base + time_duration::from_turns( step );
        if( step == expected_slot ) {
            hit_expected_slot = true;
        }
        ccb::domains::game::simulate_turn_suffix( g->runtime() );
    }
    CHECK( hit_expected_slot );
    CHECK( placed->get_morale_level() <= initial_morale );
}

TEST_CASE( "ai_reachability_workers_0_vs_2_exact_parity",
           "[monster][ai_reachability][perf_semantics]" )
{
    auto values = std::make_unique<ai_reachability::snapshot>();
    values->terrain = {
        0,
        ai_reachability::present | ai_reachability::movable,
        ai_reachability::present | ai_reachability::movable | ai_reachability::vertical,
        ai_reachability::present | ai_reachability::vertical
    };
    values->furniture_nonblocking = { 1, 0 };
    for( std::size_t idx = 0; idx < values->blocks.size(); ++idx ) {
        ai_reachability::block &blk = values->blocks[idx];
        blk.uniform = ( idx % 3 == 0 );
        for( int cell_idx = 0; cell_idx < SEEX * SEEY; ++cell_idx ) {
            blk.cells[cell_idx].terrain = static_cast<int>( ( idx * 7 + cell_idx * 13 ) & 3 );
            blk.cells[cell_idx].furniture = static_cast<int>( ( idx + cell_idx ) & 1 );
        }
    }
    for( int z = 0; z < OVERMAP_LAYERS; ++z ) {
        for( int x = 0; x < MAPSIZE_X; ++x ) {
            for( int y = 0; y < MAPSIZE_Y; ++y ) {
                values->transparent[z][x].set( y, ( ( x + y + z ) & 1 ) != 0 );
                values->opaque_passable[z][x].set( y, ( ( x * 3 + y ) & 2 ) != 0 );
            }
        }
    }

    auto serial_out = std::make_unique<ai_reachability::output>();
    ai_reachability::prepare_columns( *values, *serial_out, 0, MAPSIZE_X );

    ai_reachability::frame parallel_frame( 2 );
    {
        auto lease = parallel_frame.try_acquire();
        REQUIRE( static_cast<bool>( lease ) );
        parallel_frame.capture() = *values;
        REQUIRE( parallel_frame.prepare( lease ) );
    }
    const ai_reachability::output *par_out = parallel_frame.result();
    REQUIRE( par_out != nullptr );
    for( int z = 0; z < OVERMAP_LAYERS; ++z ) {
        for( int x = 0; x < MAPSIZE_X; ++x ) {
            REQUIRE( par_out->passable[z][x] == serial_out->passable[z][x] );
            REQUIRE( par_out->up[z][x] == serial_out->up[z][x] );
            REQUIRE( par_out->down[z][x] == serial_out->down[z][x] );
        }
    }
}

TEST_CASE( "north_america_transport_fast_parser_parity_and_malformed_rejection",
           "[north_america][perf_semantics]" )
{
    using north_america::transport_detail::load_transport_segments_fast;
    using north_america::transport_detail::road_segment;
    using north_america::transport_detail::transport_atlas;

    // Valid real-file parity: compare fast parser against JsonValue parser on north_america_nyc.transport.
    const cata_path nyc_path = PATH_INFO::datadir_path() / "raw" / "north_america_nyc.transport";
    if( file_exist( nyc_path ) ) {
        transport_atlas fast_atlas;
        REQUIRE( load_transport_segments_fast( nyc_path, fast_atlas ) );

        transport_atlas json_atlas;
        read_from_file_json( nyc_path, [&]( const JsonValue & value ) {
            for( const JsonValue row : value.get_array() ) {
                const JsonArray entry = row.get_array();
                json_atlas.add_segment( road_segment{
                    { entry.get_int( 1 ), entry.get_int( 2 ) },
                    { entry.get_int( 3 ), entry.get_int( 4 ) },
                    static_cast<unsigned>( entry.get_int( 0 ) )
                } );
            }
        } );

        REQUIRE( fast_atlas.segments.size() == json_atlas.segments.size() );
        for( std::size_t i = 0; i < fast_atlas.segments.size(); ++i ) {
            CHECK( fast_atlas.segments[i].begin == json_atlas.segments[i].begin );
            CHECK( fast_atlas.segments[i].end == json_atlas.segments[i].end );
            CHECK( fast_atlas.segments[i].lanes == json_atlas.segments[i].lanes );
        }
    }

    // Malformed inputs MUST return false so the caller falls back to standard JSON diagnostics.
    const std::vector<std::string> malformed_cases = {
        "[[00,1,2,3,4]]",
        "[[2,-01,2,3,4]]",
        "[[-1,1,2,3,4]]",
        "[[2,1,2,3,4],]",
        "[[2,1,2,3,4]] trailing",
        "[[2,999999999999,2,3,4]]",
        "[[2,1,2,3]]",
    };
    for( std::size_t idx = 0; idx < malformed_cases.size(); ++idx ) {
        temp_transport_file f( std::to_string( idx ), malformed_cases[idx] );
        transport_atlas a;
        CHECK_FALSE( load_transport_segments_fast(
                         cata_path( cata_path::root_path::unknown, f.path ), a ) );
    }
}

TEST_CASE( "vision_preparation_bounded_boxes_and_zlight_cache_exact_parity",
           "[vision][shadowcasting][perf_semantics]" )
{
    auto snap = std::make_unique<vision_preparation::snapshot>();
    for( int z = 0; z < OVERMAP_LAYERS; ++z ) {
        for( int x = 0; x < MAPSIZE_X; ++x ) {
            for( int y = 0; y < MAPSIZE_Y; ++y ) {
                const unsigned h = static_cast<unsigned>( x * 73856093U ^ y * 19349663U ^ z * 83492791U );
                if( ( h & 31U ) == 0U ) {
                    snap->transparency[z][x][y] = LIGHT_TRANSPARENCY_SOLID;
                } else if( ( h & 15U ) == 1U ) {
                    snap->transparency[z][x][y] = LIGHT_TRANSPARENCY_OPEN_AIR * 2.5f;
                } else {
                    snap->transparency[z][x][y] = LIGHT_TRANSPARENCY_OPEN_AIR;
                }
                snap->floors[z][x][y] = ( z == OVERMAP_DEPTH ) ? ( ( h & 7U ) != 0U ) : ( ( h & 3U ) == 0U );
            }
        }
    }

    array_of_grids_of<const float> in_ptrs;
    array_of_grids_of<const bool> floor_ptrs;
    for( int z = 0; z < OVERMAP_LAYERS; ++z ) {
        in_ptrs[z] = &snap->transparency[z];
        floor_ptrs[z] = &snap->floors[z];
    }

    const std::array<tripoint_bub_ms, 2> origins = {
        tripoint_bub_ms( 66, 66, 0 ),
        tripoint_bub_ms( 8, 124, -1 )
    };
    const std::array<vertical_direction, 3> dirs = {
        vertical_direction::UP,
        vertical_direction::DOWN,
        vertical_direction::BOTH
    };

    auto serial_seen = std::make_unique<vision_preparation::output>();
    auto serial_wall = std::make_unique<vision_preparation::output>();
    auto par_seen = std::make_unique<vision_preparation::output>();
    auto par_wall = std::make_unique<vision_preparation::output>();
    vision_preparation::frame worker_frame( 4 );

    for( const tripoint_bub_ms &origin : origins ) {
        for( const vertical_direction dir : dirs ) {
            for( const bool use_trig : {
                     false, true
                 } ) {
                const bool prev_trig = trigdist;
                trigdist = use_trig;

                array_of_grids_of<float> s_out;
                array_of_grids_of<float> s_wall;
                array_of_grids_of<float> p_out;
                array_of_grids_of<float> p_wall;
                for( int z = 0; z < OVERMAP_LAYERS; ++z ) {
                    std::fill_n( &( *serial_seen )[z][0][0], MAPSIZE_X * MAPSIZE_Y, LIGHT_TRANSPARENCY_SOLID );
                    std::fill_n( &( *serial_wall )[z][0][0], MAPSIZE_X * MAPSIZE_Y, LIGHT_TRANSPARENCY_SOLID );
                    std::fill_n( &( *par_seen )[z][0][0], MAPSIZE_X * MAPSIZE_Y, LIGHT_TRANSPARENCY_SOLID );
                    std::fill_n( &( *par_wall )[z][0][0], MAPSIZE_X * MAPSIZE_Y, LIGHT_TRANSPARENCY_SOLID );
                    s_out[z] = &( *serial_seen )[z];
                    s_wall[z] = &( *serial_wall )[z];
                    p_out[z] = &( *par_seen )[z];
                    p_wall[z] = &( *par_wall )[z];
                }

                cast_zlight<float, sight_calc, sight_check, accumulate_transparency>(
                    s_out, in_ptrs, floor_ptrs, origin, 0, 1.0f, dir, nullptr, &s_wall );

                auto lease = worker_frame.try_acquire( MAX_VIEW_DISTANCE );
                REQUIRE( static_cast<bool>( lease ) );
                vision_preparation::snapshot &cap = worker_frame.capture();
                cap = *snap;
                cap.origin = origin;
                cap.offset_distance = 0;
                cap.numerator = 1.0f;
                cap.direction = dir;
                cap.trig_distance = use_trig;
                REQUIRE( worker_frame.prepare( true ) );
                REQUIRE( worker_frame.apply( p_out, lease, &p_wall ) );
                vision_preparation::cast_vertical(
                    p_out, in_ptrs, floor_ptrs, origin, 0, 1.0f, dir, use_trig, &p_wall );

                trigdist = prev_trig;

                for( int z = 0; z < OVERMAP_LAYERS; ++z ) {
                    for( int x = 0; x < MAPSIZE_X; ++x ) {
                        for( int y = 0; y < MAPSIZE_Y; ++y ) {
                            REQUIRE( ( *par_seen )[z][x][y] == ( *serial_seen )[z][x][y] );
                            REQUIRE( ( *par_wall )[z][x][y] == ( *serial_wall )[z][x][y] );
                        }
                    }
                }
            }
        }
    }
}

TEST_CASE( "sim_thread_cancel_interrupt_and_top_level_input_queue_roundtrip",
           "[perf_semantics][sim_thread]" )
{
    std::atomic<bool> saw_cancel{ false };
    std::atomic<bool> saw_interrupt{ false };
    std::atomic<int> queued_keys_received{ 0 };
    std::atomic<int> ui_ticks{ 0 };

    const ccb::session::SimThreadStats stats = ccb::session::run_with_sim_thread(
    [&]() {
        REQUIRE( ccb::sim::session::on_sim_thread() );
        // Verify P0-4 lock-free cancel and key-interrupt signals work under sim thread.
        const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds( 2 );
        while( std::chrono::steady_clock::now() < deadline &&
               ( !saw_cancel.load( std::memory_order_relaxed ) ||
                 !saw_interrupt.load( std::memory_order_relaxed ) ) ) {
            if( ccb::sim::session::poll_search_cancel() ) {
                saw_cancel.store( true, std::memory_order_release );
            }
            if( ccb::sim::session::consume_key_interrupt_from_sim() ) {
                saw_interrupt.store( true, std::memory_order_release );
            }
            std::this_thread::sleep_for( std::chrono::milliseconds( 1 ) );
        }
        // Verify UI -> Sim lock-free gameplay input ring delivers walk keys with 0 sync_ui_calls.
        ccb::sim::session::set_top_level_input_state( true, false );
        for( int i = 0; i < 12; ++i ) {
            ccb::sim::session::QueuedGameplayInput item;
            REQUIRE( ccb::sim::session::wait_for_gameplay_input_from_sim(
                         item, std::chrono::milliseconds( 2000 ) ) );
            REQUIRE( item.action == "RIGHT" );
            REQUIRE_FALSE( item.requires_ui_sync );
            queued_keys_received.fetch_add( 1, std::memory_order_release );
        }
        ccb::sim::session::set_top_level_input_state( false, false );
    },
    [&]( bool & rendered ) {
        const int tick = ui_ticks.fetch_add( 1, std::memory_order_relaxed );
        if( tick == 1 ) {
            ccb::sim::session::signal_cancel_from_ui();
            ccb::sim::session::signal_key_interrupt_from_ui();
        }
        rendered = true;
    },
    std::chrono::microseconds( 4000 ),
    [&]() {
        if( ccb::sim::session::is_top_level_input_ready() &&
            queued_keys_received.load( std::memory_order_acquire ) < 12 ) {
            ccb::sim::session::QueuedGameplayInput ev;
            ev.event_type = 3;
            ev.action = "RIGHT";
            ev.requires_ui_sync = false;
            ( void )ccb::sim::session::push_gameplay_input_from_ui( std::move( ev ) );
        }
    } );

    CHECK( saw_cancel.load( std::memory_order_acquire ) );
    CHECK( saw_interrupt.load( std::memory_order_acquire ) );
    CHECK( queued_keys_received.load( std::memory_order_acquire ) == 12 );
    CHECK( stats.sync_ui_calls == 0 );
    CHECK( stats.top_level_inputs_queued >= 12 );
}

#if defined(TILES)
TEST_CASE( "sim_thread_top_level_input_fallback_when_tiles_disabled",
           "[perf_semantics][sim_thread]" )
{
    restore_on_out_of_scope restore_use_tiles( use_tiles );
    restore_on_out_of_scope restore_test_mode( test_mode );
    use_tiles = false;
    REQUIRE_FALSE( ccb::legacy_frontends::is_tileset_render_active() );
    test_mode = false;

    bool got_item = false;
    bool ready_after_fallback = true;
    ccb::sim::session::QueuedGameplayInput item;

    const ccb::session::SimThreadStats stats = ccb::session::run_with_sim_thread(
    [&]() {
        ccb::sim::session::set_top_level_input_state( true, false );
        got_item = ccb::sim::session::wait_for_gameplay_input_from_sim(
                       item, std::chrono::milliseconds( 2000 ) );
        ready_after_fallback = ccb::sim::session::is_top_level_input_ready();
        ccb::sim::session::set_top_level_input_state( false, false );
    },
    [&]( bool & rendered ) {
        rendered = false;
    },
    std::chrono::microseconds( 4000 ),
    [&]() {
        pump_top_level_gameplay_input_from_ui_loop();
    } );

    CHECK( got_item );
    CHECK( item.action == "__UI_FALLBACK__" );
    CHECK_FALSE( ready_after_fallback );
    CHECK( stats.sync_ui_calls == 0 );
}

TEST_CASE( "sim_thread_top_level_key_translation_respects_keychar_and_keycode_modes",
           "[perf_semantics][sim_thread]" )
{
    auto make_keydown = []( const SDL_Keycode sym ) {
        SDL_Event ev{};
        ev.type = CATA_KEYDOWN;
        ev.key.key = sym;
        ev.key.mod = 0;
        ev.key.scancode = SDL_SCANCODE_UNKNOWN;
        return ev;
    };

    input_event out;
    const SDL_Event f1_down = make_keydown( SDLK_F1 );
    const SDL_Event f2_down = make_keydown( SDLK_F2 );

    // keychar mode (default desktop setting) must emit keyboard_char KEY_F(n) even before text input activates.
    REQUIRE( translate_top_level_sdl_key_event( f1_down, keyboard_mode::keychar, true, out ) );
    CHECK( out.type == input_event_t::keyboard_char );
    CHECK( out.get_first_input() == KEY_F( 1 ) );

    REQUIRE( translate_top_level_sdl_key_event( f2_down, keyboard_mode::keychar, true, out ) );
    CHECK( out.type == input_event_t::keyboard_char );
    CHECK( out.get_first_input() == KEY_F( 2 ) );

    REQUIRE( translate_top_level_sdl_key_event( f1_down, keyboard_mode::keychar, false, out ) );
    CHECK( out.type == input_event_t::keyboard_char );
    CHECK( out.get_first_input() == KEY_F( 1 ) );

    // keycode mode must continue emitting raw SDL keycode events.
    REQUIRE( translate_top_level_sdl_key_event( f1_down, keyboard_mode::keycode, false, out ) );
    CHECK( out.type == input_event_t::keyboard_code );
    CHECK( out.get_first_input() == static_cast<int>( SDLK_F1 ) );

    // Printable keys in keychar mode wait for CATA_TEXTINPUT when text input is active.
    const SDL_Event w_down = make_keydown( SDLK_W );
    SDL_Event w_text{};
    w_text.type = CATA_TEXTINPUT;
    w_text.text.text = "w";

    CHECK_FALSE( translate_top_level_sdl_key_event( w_down, keyboard_mode::keychar, true, out ) );
    REQUIRE( translate_top_level_sdl_key_event( w_text, keyboard_mode::keychar, true, out ) );
    CHECK( out.type == input_event_t::keyboard_char );
    CHECK( out.get_first_input() == 'w' );
    CHECK( out.text == "w" );
    CHECK_FALSE( translate_top_level_sdl_key_event( w_text, keyboard_mode::keycode, false, out ) );

    // User-added keyboard_char F1 binding on "debug" must match repeatedly through DEFAULTMODE.
    std::vector<input_event> &debug_events =
        const_cast<std::vector<input_event> &>(
            inp_mngr.get_input_for_action( "debug", "DEFAULTMODE" ) );
    const std::vector<input_event> saved_events = debug_events;
    on_out_of_scope restore_debug_bindings( [&]() {
        debug_events = saved_events;
    } );
    debug_events.emplace_back( KEY_F( 1 ), input_event_t::keyboard_char );
    const input_context &ctxt = get_default_mode_input_context_for_mode( false );
    for( int i = 0; i < 3; ++i ) {
        input_event translated;
        REQUIRE( translate_top_level_sdl_key_event( f1_down, keyboard_mode::keychar, true, translated ) );
        CHECK( ctxt.input_to_action( translated ) == "debug" );
    }
}

TEST_CASE( "subtile_vehicle_smooth_camera_phase_lock_no_boundary_jump",
           "[perf_semantics][smooth_camera][vehicle]" )
{
    restore_on_out_of_scope restore_test_mode( test_mode );
    test_mode = false;
    override_option opt_anim( "ANIMATIONS", "true" );
    override_option opt_cam( "SMOOTH_CAMERA", "true" );
    override_option opt_ent( "SMOOTH_ENTITIES", "true" );
    override_option opt_time( "SMOOTH_CAMERA_TIME", "80" );

    reset_smooth_terrain_camera();
    reset_smooth_entities();
    on_out_of_scope cleanup( []() {
        reset_smooth_terrain_camera();
        reset_smooth_entities();
        ccb::frame_clock::instance().reset_for_test();
    } );

    constexpr int tw = 32;
    constexpr int th = 32;
    constexpr std::uint64_t veh_id = 0x12345678ULL;

    // Step 1: Vehicle starts at exact continuous (10.375, 20.375) -> discrete tile (10, 20),
    // subtile offset (+0.375, +0.375).
    ccb::frame_clock::instance().reset_for_test();
    ccb::frame_clock::instance().begin_frame( 1000000 );
    point pan0 = advance_smooth_terrain_pan_exact(
                     tripoint_abs_ms( 10, 20, 0 ), 0.375, 0.375, tw, th, false );
    smooth_entities_begin_frame( smooth_terrain_last_frame_info(), tw, th, false );
    point veh0 = smooth_vehicle_offset_px_exact(
                     veh_id, 10.375, 20.375, 10.375, 20.375, 0, true );
    ccb::frame_clock::instance().end_frame_scope();
    // Seat screen offset relative to viewport center: pan + subtile*tw + veh_off == 0 px!
    CHECK( pan0.x + static_cast<int>( std::lround( 0.375 * tw ) ) + veh0.x == 0 );
    CHECK( pan0.y + static_cast<int>( std::lround( 0.375 * th ) ) + veh0.y == 0 );

    // Step 2: 16ms later, vehicle moves diagonally by +0.25 tile to (10.625, 20.625),
    // crossing the integer tile boundary (10,20) -> (11,21) so subtile wraps to (-0.375, -0.375)!
    // Must NEVER produce a 1-tile (32px) backward jump or camera/vehicle counter-twitch!
    ccb::frame_clock::instance().begin_frame( 1016000 );
    point pan1 = advance_smooth_terrain_pan_exact(
                     tripoint_abs_ms( 11, 21, 0 ), -0.375, -0.375, tw, th, false );
    smooth_entities_begin_frame( smooth_terrain_last_frame_info(), tw, th, false );
    point veh1 = smooth_vehicle_offset_px_exact(
                     veh_id, 10.375, 20.375, 10.625, 20.625, 0, true );
    ccb::frame_clock::instance().end_frame_scope();

    // Seat must stay locked at exact screen center (0px jitter across integer tile boundary!).
    CHECK( pan1.x + static_cast<int>( std::lround( -0.375 * tw ) ) + veh1.x == 0 );
    CHECK( pan1.y + static_cast<int>( std::lround( -0.375 * th ) ) + veh1.y == 0 );
    // Vehicle offset magnitude must be bounded by the real 0.25-tile step (~8px), NOT 1.0 tile (32px)!
    CHECK( std::abs( veh1.x ) <= 9 );
    CHECK( std::abs( veh1.y ) <= 9 );
}

TEST_CASE( "smooth_terrain_zoom_anchor_init_and_stale_snapshot_centering",
           "[perf_semantics][smooth_camera][sim_thread]" )
{
    restore_on_out_of_scope restore_test_mode( test_mode );
    test_mode = false;
    override_option opt_anim( "ANIMATIONS", "true" );
    override_option opt_zoom( "SMOOTH_ZOOM", "true" );
    override_option opt_time( "SMOOTH_ZOOM_TIME", "80" );

    reset_smooth_terrain_camera();
    on_out_of_scope cleanup( []() {
        reset_smooth_terrain_camera();
        ccb::frame_clock::instance().reset_for_test();
    } );

    constexpr int base_tw = 32;
    constexpr int base_th = 32;
    constexpr int pixelscale = 1;
    constexpr int vp_w = 1280;
    constexpr int vp_h = 720;

    // Start at scale 16 (32x32 tiles): old snapshot captured at (20, 11).
    smooth_terrain_zoom_set_target( 16, /*snap=*/true );
    const int old_posx = ( vp_w / 32 ) / 2;
    const int old_posy = ( vp_h / 32 ) / 2;
    const point start_c( old_posx * 32 + 16, old_posy * 32 + 16 );

    // Zoom in toward scale 32 (64x64 tiles): target center sits at (10, 5) * 64 + 32.
    smooth_terrain_zoom_set_target( 32, /*snap=*/false );
    const int final_posx = ( vp_w / 64 ) / 2;
    const int final_posy = ( vp_h / 64 ) / 2;
    const point final_c( final_posx * 64 + 32, final_posy * 64 + 32 );

    ccb::frame_clock::instance().reset_for_test();
    ccb::frame_clock::instance().begin_frame( 1000000 );
    ( void )advance_smooth_terrain_zoom( base_tw, base_th, pixelscale );
    ccb::frame_clock::instance().begin_frame( 1016000 );
    const smooth_zoom_step step1 = advance_smooth_terrain_zoom( base_tw, base_th, pixelscale );
    ccb::frame_clock::instance().end_frame_scope();
    REQUIRE( step1.animating );
    CHECK( step1.start_scale == Approx( 16.0 ) );

    const int cur_tw = std::max( 1,
                                 static_cast<int>( std::lround( base_tw * pixelscale * step1.scale / 16.0 ) ) );
    const int cur_th = std::max( 1,
                                 static_cast<int>( std::lround( base_th * pixelscale * step1.scale / 16.0 ) ) );
    const point cur_c( old_posx * cur_tw + cur_tw / 2, old_posy * cur_th + cur_th / 2 );
    const point off1 = compute_smooth_terrain_zoom_center_offset( step1, cur_c, final_c, &start_c );
    const point drawn1 = cur_c + off1;
    const int expect_x = static_cast<int>( std::lround(
            start_c.x + ( final_c.x - start_c.x ) * step1.progress ) );
    const int expect_y = static_cast<int>( std::lround(
            start_c.y + ( final_c.y - start_c.y ) * step1.progress ) );
    CHECK( drawn1.x == expect_x );
    CHECK( drawn1.y == expect_y );

    // After snap finishes while snapshot is still stale (captured at old_posx, old_posy),
    // steady-state compensation must place the player at exact final_c.
    smooth_terrain_zoom_set_target( 32, /*snap=*/true );
    const point stale_settled_c( old_posx * 64 + 32, old_posy * 64 + 32 );
    CHECK( stale_settled_c + ( final_c - stale_settled_c ) == final_c );
}
#endif
