#include <atomic>
#include <chrono>
#include <cstddef>
#include <filesystem>
#include <fstream>
#include <memory>
#include <optional>
#include <sstream>
#include <string>
#include <system_error>
#include <utility>
#include <vector>

#include "cata_catch.h"
#include "domains/character/char_movement_ops.h"
#include "domains/character/char_progression_social_ops.h"
#include "domains/character/character.h"
#include "domains/character/player_session_state.h"
#include "domains/creatures/creature_tracker.h"
#include "domains/game/game_internal.h"
#include "domains/game/game_io_internal.h"
#include "domains/game/sim_world.h"
#include "domains/game/world_identity.h"
#include "domains/game/world_ops.h"
#include "domains/game/worldfactory.h"
#include "domains/map/clzones.h"
#include "domains/map/current_map.h"
#include "domains/map/map.h"
#include "domains/map/map_helpers.h"
#include "domains/map/map_storage_context.h"
#include "domains/map/map_vision_ops.h"
#include "domains/map/map_world_ops.h"
#include "domains/map/mapbuffer.h"
#include "domains/map/submap.h"
#include "domains/npc/faction.h"
#include "domains/savegame/async_save_writer.h"
#include "domains/savegame/save_snapshot.h"
#include "domains/savegame/savegame.h"
#include "domains/systems/calendar.h"
#include "domains/systems/cata_path.h"
#include "domains/systems/cata_scope_helpers.h"
#include "domains/systems/coordinates.h"
#include "domains/systems/debug.h"
#include "item.h"
#include "domains/systems/json.h"
#include "domains/systems/json_loader.h"
#include "domains/systems/overmapbuffer.h"
#include "domains/systems/path_info.h"
#include "domains/systems/rng.h"
#include "domains/systems/type_id.h"
#include "domains/systems/zzip.h"
#include "domains/vehicles/vehicle.h"
#include "domains/worldgen/overmap.h"
#include "domains/worldgen/overmap_structures.h"
#include "domains/worldgen/plant_climate.h"
#include "domains/worldgen/weather.h"
#include "game.h"
#include "legacy_frontends/avatar.h"
#include "legacy_frontends/legacy_world_globals.h"
#include "map_helpers_tests.h"
#include "options_helpers.h"
#include "player_helpers.h"
#include "session/async_save_writer_test_hooks.h"
#include "session/multiplayer/mp_gamestate.h"
#include "session/multiplayer/mp_queue.h"
#include "sim/world/world_runtime.h"

namespace
{

namespace ds = ccb::domains::savegame;

const dimension_id dim_default( "default" );
const furn_str_id furn_f_rubble( "f_rubble" );
const itype_id itype_rock( "rock" );
const ter_str_id ter_t_floor( "t_floor" );
const ter_str_id ter_t_soil( "t_soil" );
const ter_str_id ter_t_wall( "t_wall" );
const trap_str_id trap_tr_beartrap( "tr_beartrap" );

struct isolated_quicksave_world {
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

    explicit isolated_quicksave_world( const std::string &prefix )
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

    ~isolated_quicksave_world() {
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

struct mapbuffer_temp_storage {
    std::filesystem::path root;
    mapbuffer_temp_storage() {
        const std::filesystem::path base = std::filesystem::temp_directory_path();
        std::error_code ec;
        for( int i = 0; i < 1000; ++i ) {
            const std::filesystem::path candidate =
                base / std::filesystem::u8path( "ccb-mb-parallel-test-" + std::to_string( i ) );
            if( std::filesystem::create_directory( candidate, ec ) ) {
                root = candidate;
                break;
            }
            ec.clear();
        }
        REQUIRE_FALSE( root.empty() );
    }
    ~mapbuffer_temp_storage() {
        std::error_code ec;
        std::filesystem::remove_all( root, ec );
    }
    map_storage_context context( const std::string &world_name ) const {
        const std::filesystem::path dir = root / world_name;
        std::filesystem::create_directories( dir );
        std::ofstream dictionary( dir / "maps.dict", std::ios::binary );
        dictionary << std::string( 512, world_name.front() );
        REQUIRE( dictionary.good() );
        return map_storage_context( world_id( std::string( 32, 'a' ) ),
                                    dim_default,
                                    cata_path( cata_path::root_path::unknown, dir ), true );
    }
};

} // namespace

TEST_CASE( "manual_quicksave_runs_async_and_quickload_flushes_cleanly",
           "[save][async_save][quicksave]" )
{
    isolated_quicksave_world env( "manual_quicksave_async" );
    avatar &you = get_avatar();
    const std::string save_id = "manual_async_char";
    ccb::domains::character::set_save_id( you, save_id );
    you.identity().name = "Manual Quicksaver";
    you.set_str_base( 13 );
    g->sim_world().moves_since_last_save = 5;

    ds::async_save_writer *const writer = ds::get_async_save_writer_or_null( g->runtime() );
    REQUIRE( writer != nullptr );
    ccb::session::pause_async_save_writer_for_test( *writer );
    on_out_of_scope resume_guard( [writer]() {
        ccb::session::resume_async_save_writer_for_test( *writer );
    } );

    REQUIRE( capture_debugmsg_during( [&]() {
        ccb::domains::game::quicksave( g->runtime(), false );
    } ).empty() );

    const ds::save_generation_state gen_queued = ds::get_save_generation_state( &g->runtime() );
    CHECK( gen_queued.pending_async_gen >= 1 );
    CHECK( gen_queued.pending_manual_quicksave );
    CHECK( writer->inspect().queued_ops > 0 );
    CHECK( g->sim_world().moves_since_last_save == 5 );

    // Rapid duplicate automatic autosave on the same move count must not enqueue a second generation.
    const std::uint64_t gen_before_dup = gen_queued.current_generation;
    ccb::domains::game::quicksave( g->runtime(), true );
    CHECK( ds::get_save_generation_state( &g->runtime() ).current_generation == gen_before_dup );

    ccb::session::resume_async_save_writer_for_test( *writer );

    // Mutate state and simulate one additional move so quickload performs a full disk restore.
    you.set_str_base( 7 );
    g->sim_world().moves_since_last_save += 1;
    REQUIRE( capture_debugmsg_during( [&]() {
        ccb::domains::game::quickload( g->runtime() );
    } ).empty() );

    CHECK( get_avatar().identity().name == "Manual Quicksaver" );
    CHECK( get_avatar().get_str_base() == 13 );
    const ds::save_generation_state gen_after = ds::get_save_generation_state( &g->runtime() );
    CHECK( gen_after.pending_async_gen == 0 );
    CHECK_FALSE( gen_after.pending_manual_quicksave );
}

TEST_CASE( "manual_quicksave_defers_dimension_rollback_discard_until_commit",
           "[save][async_save][quicksave][dimension]" )
{
    isolated_quicksave_world env( "manual_quicksave_rollback_defer" );
    avatar &you = get_avatar();
    ccb::domains::character::set_save_id( you, "rollback_defer_char" );
    g->sim_world().moves_since_last_save = 2;

    REQUIRE( capture_debugmsg_during( [&]() {
        ccb::domains::game::quicksave( g->runtime(), false );
    } ).empty() );
    REQUIRE( ds::flush_async_saves( &g->runtime() ) );
    ccb::internal::game_io_split::poll_async_save_completion( g->runtime() );

    const cata_path world_dir = env.world->folder_path();
    REQUIRE( save_snapshot::make_dimension_rollback( world_dir, "rollback_defer_char", 1 ) );
    REQUIRE( save_snapshot::dimension_rollback_exists( world_dir ) );

    ds::async_save_writer *const writer = ds::get_async_save_writer_or_null( g->runtime() );
    REQUIRE( writer != nullptr );
    ccb::session::pause_async_save_writer_for_test( *writer );
    on_out_of_scope resume_guard( [writer]() {
        ccb::session::resume_async_save_writer_for_test( *writer );
    } );

    g->sim_world().moves_since_last_save = 3;
    ccb::domains::game::quicksave( g->runtime(), false );
    CHECK( save_snapshot::dimension_rollback_exists( world_dir ) );
    CHECK( ds::get_save_generation_state( &g->runtime() ).pending_discard_dimension_rollback );

    ccb::session::resume_async_save_writer_for_test( *writer );
    REQUIRE( ds::flush_async_saves( &g->runtime() ) );
    ccb::internal::game_io_split::poll_async_save_completion( g->runtime() );

    CHECK_FALSE( save_snapshot::dimension_rollback_exists( world_dir ) );
    CHECK( g->sim_world().moves_since_last_save == 0 );
    CHECK_FALSE( ds::get_save_generation_state( &g->runtime() ).pending_discard_dimension_rollback );
}

TEST_CASE( "manual_quicksave_failure_preserves_dimension_rollback_and_moves",
           "[save][async_save][quicksave][dimension]" )
{
    isolated_quicksave_world env( "manual_quicksave_fail_rollback" );
    avatar &you = get_avatar();
    ccb::domains::character::set_save_id( you, "rollback_fail_char" );
    g->sim_world().moves_since_last_save = 2;

    ccb::domains::game::quicksave( g->runtime(), false );
    REQUIRE( ds::flush_async_saves( &g->runtime() ) );
    ccb::internal::game_io_split::poll_async_save_completion( g->runtime() );

    const cata_path world_dir = env.world->folder_path();
    REQUIRE( save_snapshot::make_dimension_rollback( world_dir, "rollback_fail_char", 1 ) );
    REQUIRE( save_snapshot::dimension_rollback_exists( world_dir ) );

    ds::async_save_writer *const writer = ds::get_async_save_writer_or_null( g->runtime() );
    REQUIRE( writer != nullptr );
    std::atomic<bool> fail_master{ true };
    ccb::session::set_async_save_failure_injector_for_test(
    *writer, [&]( const std::filesystem::path & target ) -> std::string {
        if( fail_master.load() && target.filename() == "master.gsav" )
        {
            return "injected master failure";
        }
        return std::string();
    } );
    on_out_of_scope clear_injector( [writer]() {
        ccb::session::set_async_save_failure_injector_for_test( *writer, {} );
    } );

    g->sim_world().moves_since_last_save = 4;
    ccb::domains::game::quicksave( g->runtime(), false );
    CHECK_FALSE( ds::flush_async_saves( &g->runtime() ) );
    ccb::internal::game_io_split::poll_async_save_completion( g->runtime() );

    CHECK( save_snapshot::dimension_rollback_exists( world_dir ) );
    CHECK( g->sim_world().moves_since_last_save == 4 );
    const ds::save_generation_state gen_failed = ds::get_save_generation_state( &g->runtime() );
    CHECK( gen_failed.pending_async_gen == 0 );
    CHECK_FALSE( gen_failed.pending_manual_quicksave );
    CHECK_FALSE( gen_failed.pending_discard_dimension_rollback );

    fail_master.store( false );
    ccb::domains::game::quicksave( g->runtime(), false );
    REQUIRE( ds::flush_async_saves( &g->runtime() ) );
    ccb::internal::game_io_split::poll_async_save_completion( g->runtime() );
    CHECK_FALSE( save_snapshot::dimension_rollback_exists( world_dir ) );
    CHECK( g->sim_world().moves_since_last_save == 0 );
}

TEST_CASE( "unmodified_loaded_overmap_skips_recompression_and_hash_skip_reloads_byte_identical",
           "[save][async_save][overmap]" )
{
    isolated_quicksave_world env( "loaded_overmap_skip" );
    ds::async_save_writer *const writer = ds::get_async_save_writer_or_null( g->runtime() );
    REQUIRE( writer != nullptr );

    const point_abs_om om_pos{ 1, 2 };
    overmap_special_batch batch( om_pos );
    overmap_buffer.create_custom_overmap( om_pos, batch );
    overmap &created = overmap_buffer.get( om_pos );
    created.ter_set( tripoint_om_omt( 5, 6, 0 ), oter_id( "road_ew" ) );
    created.radios.emplace_back( point_om_sm( 8, 9 ), 12, "Test Tower",
                                 radio_type::MESSAGE_BROADCAST, &g->runtime() );
    std::string expected_ter;
    created.serialize_to_string( expected_ter );

    overmap_buffer.save( true );
    REQUIRE( ds::flush_async_saves( &g->runtime() ) );

    overmap_buffer.clear();
    overmap_buffer.init_region_layout();
    overmap &loaded = overmap_buffer.get( om_pos );
    REQUIRE( loaded.save_cache().clean_loaded_ter_on_disk );
    REQUIRE_FALSE( loaded.save_cache().has_saved_ter_hash );

    const std::size_t batches_after_load = writer->inspect().completed_batches;
    overmap_buffer.save( true );
    REQUIRE( ds::flush_async_saves( &g->runtime() ) );
    CHECK( writer->inspect().completed_batches == batches_after_load );
    CHECK( loaded.save_cache().clean_loaded_ter_on_disk );

    // View-only mutation writes .seen without re-serializing or re-compressing .map terrain.
    loaded.set_seen( tripoint_om_omt( 5, 6, 0 ), om_vision_level::full );
    CHECK_FALSE( loaded.save_cache().clean_loaded_view_on_disk );
    CHECK( loaded.save_cache().clean_loaded_ter_on_disk );
    overmap_buffer.save( true );
    REQUIRE( ds::flush_async_saves( &g->runtime() ) );
    CHECK( writer->inspect().completed_batches == batches_after_load + 1 );
    CHECK( loaded.save_cache().clean_loaded_ter_on_disk );
    CHECK_FALSE( loaded.save_cache().has_saved_ter_hash );

    // Uncached dynamic field mutation invalidates the dynamic digest and persists byte-identical output.
    loaded.vehicles[99] = om_vehicle{ tripoint_om_omt( 3, 4, 0 ), "Scout Van" };
    loaded.vehicles.erase( 99 );
    loaded.radios.emplace_back( point_om_sm( 14, 15 ), 20, "Dynamic Beacon",
                                radio_type::MESSAGE_BROADCAST, &g->runtime() );
    loaded.serialize_to_string( expected_ter );
    overmap_buffer.save( true );
    REQUIRE( ds::flush_async_saves( &g->runtime() ) );

    const std::string ter_name = overmapbuffer::terrain_filename( om_pos );
    std::string persisted_ter;
    if( env.world->has_compression_enabled() ) {
        const std::filesystem::path ter_rel = std::filesystem::u8path( ter_name );
        const std::filesystem::path zzip_path =
            ( PATH_INFO::current_dimension_save_path( &g->runtime() ) /
              zzip_overmap_directory / ter_rel + zzip_suffix ).get_unrelative_path();
        const std::filesystem::path dict_path =
            ( PATH_INFO::world_base_save_path( &g->runtime() ) /
              "overmaps.dict" ).get_unrelative_path();
        std::optional<zzip> z = zzip::load( zzip_path, dict_path );
        REQUIRE( z.has_value() );
        const std::size_t entry_size = z->get_file_size( ter_rel );
        REQUIRE( entry_size > 0 );
        persisted_ter.resize( entry_size );
        REQUIRE( z->get_file_to( ter_rel,
                                 reinterpret_cast<std::byte *>( persisted_ter.data() ),
                                 persisted_ter.size() ) == entry_size );
    } else {
        const std::filesystem::path ter_path =
            ( PATH_INFO::current_dimension_save_path( &g->runtime() ) /
              ter_name ).get_unrelative_path();
        std::ifstream in( ter_path, std::ios::binary );
        REQUIRE( in.is_open() );
        persisted_ter.assign( std::istreambuf_iterator<char>( in ),
                              std::istreambuf_iterator<char>() );
    }
    CHECK( persisted_ter == expected_ter );

    overmap_buffer.clear();
    overmap_buffer.init_region_layout();
    overmap &reloaded = overmap_buffer.get( om_pos );
    CHECK( reloaded.ter( tripoint_om_omt( 5, 6, 0 ) ) == oter_id( "road_ew" ) );
    CHECK( reloaded.seen( tripoint_om_omt( 5, 6, 0 ) ) == om_vision_level::full );
    REQUIRE( reloaded.radios.size() == 2 );
    CHECK( reloaded.radios[0].message == "Test Tower" );
    CHECK( reloaded.radios[1].message == "Dynamic Beacon" );
    CHECK( reloaded.vehicles.empty() );
    CHECK( reloaded.save_cache().clean_loaded_ter_on_disk );
}

TEST_CASE( "mapbuffer_parallel_save_and_quad_hash_skip_parity", "[save][async_save][mapbuffer]" )
{
    mapbuffer_temp_storage fixture;
    std::shared_ptr<ds::async_save_writer> writer = ccb::session::make_async_save_writer();
    const map_storage_context ctx = fixture.context( "mb_parallel_world" );
    auto uniform_lookup = []( const tripoint_abs_omt & ) {
        return oter_id( "solid_earth" );
    };
    mapbuffer mb( ctx, uniform_lookup );
    mb.set_async_save_writer_for_test( writer.get() );

    // Create 12 distinct non-uniform quads so parallel_jobs >= 8 runs across workers
    // and quad 0 tests the serial vehicle-bearing quad path.
    for( int q = 0; q < 12; ++q ) {
        const tripoint_abs_sm base( q * 2, 0, 0 );
        for( int dx = 0; dx < 2; ++dx ) {
            for( int dy = 0; dy < 2; ++dy ) {
                auto sm = std::make_unique<submap>();
                sm->set_all_ter( ( q % 2 == 0 ) ? ter_t_floor : ter_t_wall, true );
                sm->set_ter( point_sm_ms( 1, 2 ), ( q % 2 == 0 ) ? ter_t_wall : ter_t_floor );
                sm->set_furn( point_sm_ms( 2, 3 ), furn_f_rubble );
                sm->set_trap( point_sm_ms( 3, 4 ), trap_tr_beartrap );
                sm->set_radiation( point_sm_ms( 4, 5 ), 25 + q );
                sm->get_items( point_sm_ms( 5, 6 ) ).insert(
                    item( itype_rock, calendar::turn_zero ) );
                if( q == 0 && dx == 0 && dy == 0 ) {
                    vehicle proto( vproto_id( "test_shopping_cart" ) );
                    proto.sm_pos = base;
                    proto.pos = point_sm_ms( 2, 2 );
                    std::ostringstream vsave;
                    JsonOut vout( vsave );
                    proto.serialize( vout );
                    auto veh = std::make_unique<vehicle>( vproto_id() );
                    veh->deserialize( json_loader::from_string( vsave.str() ).get_object() );
                    veh->sm_pos = base;
                    sm->vehicles.push_back( std::move( veh ) );
                }
                REQUIRE( mb.add_submap( base + point_rel_sm( dx, dy ), sm ) );
            }
        }
    }

    mb.save_async( false );
    REQUIRE( writer->flush() );
    const std::size_t batches_initial = writer->inspect().completed_batches;
    REQUIRE( batches_initial > 0 );

    // Unmodified second save must skip every quad via XXH64 hash dedup.
    mb.save_async( false );
    REQUIRE( writer->flush() );
    CHECK( writer->inspect().completed_batches == batches_initial );

    // Mutate only quad 5; hash skip must re-write only that archive batch.
    submap *sm5 = mb.lookup_submap( tripoint_abs_sm( 10, 0, 0 ) );
    REQUIRE( sm5 != nullptr );
    sm5->set_ter( point_sm_ms( 6, 6 ), ter_t_soil );
    mb.save_async( false );
    REQUIRE( writer->flush() );
    CHECK( writer->inspect().completed_batches > batches_initial );

    mapbuffer fresh( ctx, uniform_lookup );
    for( int q = 0; q < 12; ++q ) {
        const tripoint_abs_sm base( q * 2, 0, 0 );
        const submap *loaded = fresh.lookup_submap( base );
        REQUIRE( loaded != nullptr );
        CHECK( loaded->get_ter( point_sm_ms( 1, 2 ) ) ==
               ( ( q % 2 == 0 ) ? ter_t_wall : ter_t_floor ) );
        CHECK( loaded->get_furn( point_sm_ms( 2, 3 ) ) == furn_f_rubble );
        CHECK( loaded->get_trap( point_sm_ms( 3, 4 ) ) == trap_tr_beartrap );
        CHECK( loaded->get_radiation( point_sm_ms( 4, 5 ) ) == 25 + q );
        CHECK( loaded->get_items( point_sm_ms( 5, 6 ) ).size() == 1 );
        if( q == 0 ) {
            CHECK( loaded->vehicles.size() == 1 );
        }
        if( q == 5 ) {
            CHECK( loaded->get_ter( point_sm_ms( 6, 6 ) ) == ter_t_soil );
        }
    }

    mb.save_async( true );
    REQUIRE( writer->flush() );
    CHECK( mb.submap_count() == 0 );
    CHECK( mb.drain_retired_submaps( 4 ) == 4 );
    CHECK( mb.drain_retired_submaps( 0 ) > 0 );
    CHECK( mb.drain_retired_submaps( 0 ) == 0 );
}
