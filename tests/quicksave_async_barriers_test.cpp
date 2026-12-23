#include <atomic>
#include <filesystem>
#include <mutex>
#include <string>
#include <system_error>
#include <vector>

#include "cata_catch.h"
#include "domains/character/char_movement_ops.h"
#include "domains/character/char_progression_social_ops.h"
#include "domains/character/character.h"
#include "domains/creatures/creature_tracker.h"
#include "domains/game/game_internal.h"
#include "domains/game/game_io_internal.h"
#include "domains/game/sim_world.h"
#include "domains/game/world_ops.h"
#include "domains/game/worldfactory.h"
#include "domains/map/clzones.h"
#include "domains/map/current_map.h"
#include "domains/map/map.h"
#include "domains/map/map_helpers.h"
#include "domains/map/map_vision_ops.h"
#include "domains/map/mapbuffer.h"
#include "domains/npc/faction.h"
#include "domains/savegame/async_save_writer.h"
#include "domains/systems/calendar.h"
#include "domains/systems/cata_scope_helpers.h"
#include "domains/systems/coordinates.h"
#include "domains/systems/overmapbuffer.h"
#include "domains/systems/path_info.h"
#include "domains/systems/rng.h"
#include "domains/systems/type_id.h"
#include "domains/worldgen/overmap.h"
#include "domains/worldgen/overmap_structures.h"
#include "domains/worldgen/plant_climate.h"
#include "domains/worldgen/weather.h"
#include "game.h"
#include "legacy_frontends/avatar.h"
#include "legacy_frontends/legacy_world_globals.h"
#include "map_helpers_tests.h"
#include "overmap_test_helpers.h"
#include "player_helpers.h"
#include "session/async_save_writer_test_hooks.h"
#include "session/multiplayer/mp_gamestate.h"
#include "session/multiplayer/mp_queue.h"
#include "sim/world/world_runtime.h"

namespace
{

namespace ds = ccb::domains::savegame;

const ter_str_id ter_t_wall( "t_wall" );

struct isolated_barrier_world {
    std::filesystem::path root;
    std::string old_savedir;
    WORLD *old_world = nullptr;
    std::string old_last_world;
    std::string old_last_character;
    std::string world_name;
    WORLD *world = nullptr;
    time_point old_turn = calendar::turn;
    bool old_eternal_season = calendar::eternal_season( &g->runtime() );
    time_duration old_season_length = calendar::season_length( &g->runtime() );
    time_point old_start_cat = calendar::start_of_cataclysm_for( &g->runtime() );
    time_point old_start_game = calendar::start_of_game_for( &g->runtime() );
    season_type old_initial_season = calendar::initial_season_for( &g->runtime() );
    unsigned int old_seed = g->get_seed();
    bool old_na = g->sim_world().north_america_world;
    std::optional<point_abs_ms> old_climate_origin = get_weather().climate_origin;
    std::optional<units::temperature> old_forced_temp = get_weather().forced_temperature;
    overmap_global_state old_om_state = overmap_buffer.global_state;
    restore_on_out_of_scope<time_point> restore_turn{ calendar::turn };
    restore_on_out_of_scope<cata_default_random_engine> restore_rng{ rng_get_engine() };
    restore_on_out_of_scope<quit_status> restore_quit{ g->sim_world().uquit };
    restore_on_out_of_scope<bool> restore_new_game{ g->sim_world().new_game };
    restore_on_out_of_scope<bool> restore_should_draw{ g->should_draw };

    explicit isolated_barrier_world( const std::string &prefix )
        : old_savedir( PATH_INFO::savedir() )
        , old_world( world_generator->current_world )
        , old_last_world( world_generator->last_world_name )
        , old_last_character( world_generator->last_character_name )
        , world_name( prefix ) {
        REQUIRE( world_generator != nullptr );
        REQUIRE( old_world != nullptr );
        const std::filesystem::path temp_base = std::filesystem::temp_directory_path();
        std::error_code ec;
        for( int i = 0; i < 1000; ++i ) {
            const std::filesystem::path candidate =
                temp_base / std::filesystem::u8path( "ccb-" + prefix + "-" + std::to_string( i ) );
            if( std::filesystem::create_directory( candidate, ec ) ) {
                root = candidate;
                break;
            }
            ec.clear();
        }
        REQUIRE_FALSE( root.empty() );
        cata_mp::mp_on_world_exit();
        PATH_INFO::set_savedir( root.generic_u8string() + "/" );
        world = world_generator->make_new_world( world_name, old_world->active_mod_order );
        REQUIRE( world != nullptr );
        world_generator->set_active_world( world );

        clear_overmaps();
        clear_avatar();
        clear_map_without_vision();
        clear_npcs();
        get_creature_tracker().clear();
        g->sim_world().uquit = QUIT_NO;
        g->sim_world().new_game = false;
        g->should_draw = true;
    }

    ~isolated_barrier_world() {
        ( void )ds::flush_async_saves( &g->runtime() );
        cata_mp::mp_on_world_exit();
        cata_mp::get_mp_queue().clear();
        ccb::domains::character::clear_turn_tasks( get_avatar() );
        world_generator->set_active_world( old_world );
        if( !world_name.empty() && world_generator->has_world( world_name ) ) {
            world_generator->remove_world( world_name );
        }
        PATH_INFO::set_savedir( old_savedir );
        world_generator->last_world_name = old_last_world;
        world_generator->last_character_name = old_last_character;

        calendar::turn = old_turn;
        g->reset_game_state();
        calendar::set_eternal_season( g->runtime(), old_eternal_season );
        calendar::set_season_length( g->runtime(), to_days<int>( old_season_length ) );
        calendar::set_start_of_cataclysm( g->runtime(), old_start_cat );
        calendar::set_start_of_game( g->runtime(), old_start_game );
        calendar::set_initial_season( g->runtime(), old_initial_season );
        g->set_seed( old_seed );
        g->sim_world().north_america_world = old_na;
        overmap_buffer.clear();
        MAPBUFFER.clear();
        overmap_buffer.global_state = old_om_state;
        overmap_buffer.init_region_layout();
        get_map() = map();
        get_map().bind_world( &g->runtime() );
        overmap_special_batch empty_specials( point_abs_om{} );
        overmap_buffer.create_custom_overmap( point_abs_om{}, empty_specials );
        get_map().load( tripoint_abs_sm::zero, false );
        g->sim_world().faction_manager_ptr->create_if_needed();
        get_avatar() = avatar();
        get_avatar().bind_world( &g->runtime() );
        ccb::legacy_frontends::create_avatar( get_avatar(), character_type::NOW );
        ccb::domains::character::setID( get_avatar(), g->assign_npc_id(), false );
        clear_avatar();
        ccb::domains::character::ensure_player_id( get_avatar() );
        g->bind_local_player_control();
        clear_map_without_vision();
        g->reset_light_level();
        get_weather().climate_origin = old_climate_origin;
        get_weather().forced_temperature = old_forced_temp;
        get_weather().weather_id = WEATHER_CLEAR;
        get_weather().weather_override = WEATHER_NULL;
        get_weather().clear_temp_cache();
        get_weather().update_solar_location();
        get_weather().update_weather();
        clear_plant_climate_cache( &g->runtime() );
        ccb::domains::maps::build_map_cache( get_map(), 0, false );
        ccb::domains::character::recalc_sight_limits( get_avatar() );
        clear_npcs();
        get_creature_tracker().clear();
        get_zone_manager().clear();
        std::error_code ec;
        std::filesystem::remove_all( root, ec );
    }
};

} // namespace

TEST_CASE( "manual_quicksave_persists_zero_move_changes",
           "[save][async_save][quicksave]" )
{
    isolated_barrier_world env( "quicksave_zero_move" );
    avatar &you = get_avatar();
    ccb::domains::character::set_save_id( you, "zero_move_char" );
    you.set_str_base( 10 );
    g->sim_world().moves_since_last_save = 3;

    ccb::domains::game::quicksave( g->runtime(), false );
    REQUIRE( ds::flush_async_saves( &g->runtime() ) );
    ccb::internal::game_io_split::poll_async_save_completion( g->runtime() );
    REQUIRE( g->sim_world().moves_since_last_save == 0 );
    const std::uint64_t gen_before = ds::get_save_generation_state( &g->runtime() ).current_generation;

    // Mutate non-move state (overmap note + avatar stat) while keeping moves_since_last_save == 0.
    const tripoint_abs_omt note_pos( 2, 3, 0 );
    overmap_buffer.add_note( note_pos, "0-move note" );
    you.set_str_base( 16 );
    REQUIRE( g->sim_world().moves_since_last_save == 0 );

    ccb::domains::game::quicksave( g->runtime(), false );
    const ds::save_generation_state after_queue = ds::get_save_generation_state( &g->runtime() );
    CHECK( after_queue.current_generation > gen_before );
    REQUIRE( ds::flush_async_saves( &g->runtime() ) );
    ccb::internal::game_io_split::poll_async_save_completion( g->runtime() );

    // Mutate away in memory and restore from disk via quickload.
    overmap_buffer.delete_note( note_pos );
    you.set_str_base( 8 );
    // quickload() intentionally skips reloading when moves_since_last_save == 0.
    g->sim_world().moves_since_last_save = 1;
    REQUIRE( capture_debugmsg_during( [&]() {
        ccb::domains::game::quickload( g->runtime() );
    } ).empty() );

    CHECK( get_avatar().get_str_base() == 16 );
    CHECK( overmap_buffer.has_note( note_pos ) );
    CHECK( overmap_buffer.note( note_pos ) == "0-move note" );
}

TEST_CASE( "overlapping_async_quicksaves_preserve_master_commit_barrier",
           "[save][async_save][quicksave]" )
{
    isolated_barrier_world env( "quicksave_overlap_barrier" );
    avatar &you = get_avatar();
    ccb::domains::character::set_save_id( you, "overlap_char" );
    you.set_str_base( 10 );
    g->sim_world().moves_since_last_save = 1;

    ds::async_save_writer *const writer = ds::get_async_save_writer_or_null( g->runtime() );
    REQUIRE( writer != nullptr );

    std::mutex log_mu;
    std::vector<std::filesystem::path> renamed_targets;
    ccb::session::set_async_save_before_rename_hook_for_test(
        *writer, [&]( const std::filesystem::path &, const std::filesystem::path & target ) {
            std::lock_guard<std::mutex> lock( log_mu );
            renamed_targets.push_back( target );
        } );
    ccb::session::pause_async_save_writer_for_test( *writer );
    on_out_of_scope cleanup_hooks( [writer]() {
        ccb::session::set_async_save_before_rename_hook_for_test( *writer, {} );
        ccb::session::resume_async_save_writer_for_test( *writer );
    } );

    // Enqueue Gen 1 while worker is paused.
    you.set_str_base( 14 );
    g->sim_world().moves_since_last_save = 3;
    ccb::domains::game::quicksave( g->runtime(), false );
    const std::uint64_t gen1 = ds::get_save_generation_state( &g->runtime() ).current_generation;
    REQUIRE( gen1 >= 1 );

    // Mutate state and enqueue Gen 2 while Gen 1 is still paused in the queue.
    you.set_str_base( 19 );
    const tripoint_bub_ms wall_pos( 62, 62, 0 );
    get_map().ter_set( wall_pos, ter_t_wall );
    g->sim_world().moves_since_last_save = 7;
    ccb::domains::game::quicksave( g->runtime(), false );
    const ds::save_generation_state queued_state = ds::get_save_generation_state( &g->runtime() );
    const std::uint64_t gen2 = queued_state.current_generation;
    REQUIRE( gen2 > gen1 );
    CHECK( writer->committed_generation() < gen1 );
    CHECK( queued_state.pending_async_saves.size() == 2 );

    // Resume and verify master.gsav is NOT renamed ahead of Gen 2 payload files.
    ccb::session::resume_async_save_writer_for_test( *writer );
    REQUIRE( ds::flush_async_saves( &g->runtime() ) );
    ccb::internal::game_io_split::poll_async_save_completion( g->runtime() );

    CHECK( writer->committed_generation() >= gen2 );
    const ds::save_generation_state done_state = ds::get_save_generation_state( &g->runtime() );
    CHECK( done_state.pending_async_saves.empty() );
    CHECK( g->sim_world().moves_since_last_save == 0 );

    {
        std::lock_guard<std::mutex> lock( log_mu );
        std::size_t last_master_idx = renamed_targets.size();
        std::size_t last_payload_idx = 0;
        bool saw_payload = false;
        for( std::size_t i = 0; i < renamed_targets.size(); ++i ) {
            const std::string fname = renamed_targets[i].filename().u8string();
            if( fname == "master.gsav" ) {
                last_master_idx = i;
            } else if( fname.find( ".sav" ) != std::string::npos ||
                       fname.find( ".seen" ) != std::string::npos ||
                       fname.find( ".map" ) != std::string::npos ||
                       fname.find( ".zzip" ) != std::string::npos ||
                       fname.find( ".pt" ) != std::string::npos ) {
                last_payload_idx = i;
                saw_payload = true;
            }
        }
        REQUIRE( last_master_idx < renamed_targets.size() );
        REQUIRE( saw_payload );
        CHECK( last_master_idx > last_payload_idx );
    }

    // Corrupt in-memory state and confirm quickload restores Gen 2.
    you.set_str_base( 7 );
    g->sim_world().moves_since_last_save = 1;
    REQUIRE( capture_debugmsg_during( [&]() {
        ccb::domains::game::quickload( g->runtime() );
    } ).empty() );
    CHECK( get_avatar().get_str_base() == 19 );
}

TEST_CASE( "failed_async_write_never_advances_committed_generation",
           "[save][async_save][quicksave]" )
{
    isolated_barrier_world env( "quicksave_fail_no_commit" );
    avatar &you = get_avatar();
    ccb::domains::character::set_save_id( you, "fail_commit_char" );
    g->sim_world().moves_since_last_save = 2;

    ccb::domains::game::quicksave( g->runtime(), false );
    REQUIRE( ds::flush_async_saves( &g->runtime() ) );
    ccb::internal::game_io_split::poll_async_save_completion( g->runtime() );

    ds::async_save_writer *const writer = ds::get_async_save_writer_or_null( g->runtime() );
    REQUIRE( writer != nullptr );
    const std::uint64_t gen_before = writer->committed_generation();
    REQUIRE( gen_before >= 1 );

    std::atomic<bool> fail_payload{ true };
    ccb::session::set_async_save_failure_injector_for_test(
        *writer, [&]( const std::filesystem::path & target ) -> std::string {
            const std::string fname = target.filename().u8string();
            if( fail_payload.load() && fname.find( ".sav" ) != std::string::npos ) {
                return "injected save payload failure";
            }
            return std::string();
        } );
    on_out_of_scope clear_injector( [writer]() {
        ccb::session::set_async_save_failure_injector_for_test( *writer, {} );
    } );

    g->sim_world().moves_since_last_save = 5;
    ccb::domains::game::quicksave( g->runtime(), false );
    CHECK_FALSE( ds::flush_async_saves( &g->runtime() ) );
    ccb::internal::game_io_split::poll_async_save_completion( g->runtime() );

    CHECK( writer->committed_generation() == gen_before );
    CHECK( g->sim_world().moves_since_last_save > 0 );

    fail_payload.store( false );
    ccb::domains::game::quicksave( g->runtime(), false );
    REQUIRE( ds::flush_async_saves( &g->runtime() ) );
    ccb::internal::game_io_split::poll_async_save_completion( g->runtime() );
    CHECK( writer->committed_generation() > gen_before );
    CHECK( g->sim_world().moves_since_last_save == 0 );
}

TEST_CASE( "pending_overmap_reload_reads_memory_payload_not_stale_disk",
           "[save][async_save][overmap]" )
{
    isolated_barrier_world env( "pending_om_reload" );
    ds::async_save_writer *const writer = ds::get_async_save_writer_or_null( g->runtime() );
    REQUIRE( writer != nullptr );

    const point_abs_om om_pos{ 2, 3 };
    const tripoint_om_omt road_pt( 5, 6, 0 );
    overmap_special_batch batch( om_pos );
    overmap_buffer.create_custom_overmap( om_pos, batch );
    overmap &created = overmap_buffer.get( om_pos );
    created.ter_set( road_pt, oter_id( "road_ew" ) );
    created.radios.emplace_back( point_om_sm( 4, 4 ), 10, "Disk Tower",
                                 radio_type::MESSAGE_BROADCAST, &g->runtime() );
    overmap_buffer.save( true );
    REQUIRE( ds::flush_async_saves( &g->runtime() ) );

    ccb::session::pause_async_save_writer_for_test( *writer );
    on_out_of_scope resume_guard( [writer]() {
        ccb::session::resume_async_save_writer_for_test( *writer );
    } );

    overmap &live = overmap_buffer.get( om_pos );
    live.ter_set( road_pt, oter_id( "road_ns" ) );
    live.radios.emplace_back( point_om_sm( 9, 9 ), 18, "Pending Beacon",
                              radio_type::MESSAGE_BROADCAST, &g->runtime() );
    live.set_seen( road_pt, om_vision_level::full );
    overmap_buffer.save( true );

    // Open a fresh overmap instance directly while write is STILL paused in memory queue
    // (overmap_buffer.clear() flushes pending async saves and would block on the paused writer).
    auto reloaded = std::make_unique<overmap>( overmap_buffer, om_pos );
    overmap_special_batch reload_batch( om_pos );
    overmap_test_helper::open( *reloaded, reload_batch );
    CHECK( reloaded->ter( road_pt ) == oter_id( "road_ns" ) );
    REQUIRE( reloaded->radios.size() == 2 );
    CHECK( reloaded->radios[0].message == "Disk Tower" );
    CHECK( reloaded->radios[1].message == "Pending Beacon" );
    CHECK( reloaded->seen( road_pt ) == om_vision_level::full );
    CHECK_FALSE( reloaded->save_cache().clean_loaded_ter_on_disk );
    CHECK_FALSE( reloaded->save_cache().clean_loaded_view_on_disk );

    ccb::session::resume_async_save_writer_for_test( *writer );
    REQUIRE( ds::flush_async_saves( &g->runtime() ) );
    overmap_buffer.clear();
    overmap_buffer.init_region_layout();
    overmap &disk_reloaded = overmap_buffer.get( om_pos );
    CHECK( disk_reloaded.ter( road_pt ) == oter_id( "road_ns" ) );
    REQUIRE( disk_reloaded.radios.size() == 2 );
    CHECK( disk_reloaded.save_cache().clean_loaded_ter_on_disk );
    CHECK( disk_reloaded.save_cache().clean_loaded_view_on_disk );
}
