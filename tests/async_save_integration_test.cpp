#include <bitset>
#include <chrono>
#include <climits>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <limits>
#include <memory>
#include <optional>
#include <sstream>
#include <string>
#include <system_error>
#include <vector>

#include "cata_catch.h"
#include "domains/character/char_movement_ops.h"
#include "domains/character/char_progression_social_ops.h"
#include "domains/character/character.h"
#include "domains/character/player_session_state.h"
#include "domains/creatures/creature_tracker.h"
#include "domains/creatures/monster.h"
#include "domains/npc/npc.h"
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
#include "domains/map/map_scale_constants.h"
#include "domains/map/map_storage_context.h"
#include "domains/map/map_vision_ops.h"
#include "domains/map/map_world_ops.h"
#include "domains/map/mapbuffer.h"
#include "domains/map/submap.h"
#include "domains/npc/faction.h"
#include "domains/savegame/async_save_writer.h"
#include "domains/systems/calendar.h"
#include "domains/systems/cata_path.h"
#include "domains/systems/cata_scope_helpers.h"
#include "domains/systems/coordinates.h"
#include "domains/systems/filesystem.h"
#include "domains/systems/json.h"
#include "domains/systems/json_loader.h"
#include "domains/systems/json_out_tuples.h"
#include "domains/systems/overmapbuffer.h"
#include "domains/systems/path_info.h"
#include "domains/systems/rng.h"
#include "domains/systems/type_id.h"
#include "domains/worldgen/overmap.h"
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

const dimension_id dim_default( "default" );
const ter_str_id ter_t_soil( "t_soil" );
const ter_str_id ter_t_floor( "t_floor" );
const ter_str_id ter_t_wall( "t_wall" );

struct async_storage_fixture {
    std::filesystem::path root;
    async_storage_fixture() {
        const std::filesystem::path base = std::filesystem::temp_directory_path();
        std::error_code ec;
        for( int i = 0; i < 1000; ++i ) {
            const std::filesystem::path candidate =
                base / std::filesystem::u8path( "ccb-async-map-test-" + std::to_string( i ) );
            if( std::filesystem::create_directory( candidate, ec ) ) {
                root = candidate;
                break;
            }
            ec.clear();
        }
        REQUIRE_FALSE( root.empty() );
    }
    ~async_storage_fixture() {
        std::error_code ec;
        std::filesystem::remove_all( root, ec );
    }
    map_storage_context context( const std::string &world_name, bool compressed ) const {
        const std::filesystem::path dir = root / world_name;
        std::filesystem::create_directories( dir );
        std::ofstream dictionary( dir / "maps.dict", std::ios::binary );
        dictionary << std::string( 512, world_name.front() );
        REQUIRE( dictionary.good() );
        return map_storage_context( world_id( std::string( 32, world_name.front() ) ),
                                    dim_default,
                                    cata_path( cata_path::root_path::unknown, dir ), compressed );
    }
};

class async_residency_map : public map
{
    public:
        explicit async_residency_map( const tripoint_abs_sm &origin ) {
            if( g != nullptr ) {
                bind_world( &g->runtime() );
            }
            set_abs_sub( origin );
        }
};

void insert_nonuniform_quad( mapbuffer &buffer, const tripoint_abs_sm &base,
                             const ter_str_id &fill, const ter_str_id &corner )
{
    for( int x = 0; x < 2; ++x ) {
        for( int y = 0; y < 2; ++y ) {
            auto sm = std::make_unique<submap>();
            sm->set_all_ter( fill, true );
            sm->set_ter( point_sm_ms::zero, corner );
            REQUIRE_FALSE( sm->is_uniform() );
            REQUIRE( buffer.add_submap( base + point_rel_sm( x, y ), sm ) );
        }
    }
}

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
        for( int i = 0; i < 100; ++i ) {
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
        ( void )ccb::domains::savegame::flush_async_saves( &g->runtime() );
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

TEST_CASE( "mapbuffer_async_save_and_trim_read_through", "[save][async_save][zzip]" )
{
    async_storage_fixture fixture;
    std::shared_ptr<ccb::domains::savegame::async_save_writer> writer =
        ccb::session::make_async_save_writer();
    const map_storage_context ctx = fixture.context( "async_trim_world", true );
    auto uniform_lookup = []( const tripoint_abs_omt & ) {
        return oter_id( "solid_earth" );
    };
    mapbuffer mb( ctx, uniform_lookup );
    mb.set_async_save_writer_for_test( writer.get() );

    const tripoint_abs_sm resident_origin( 0, 0, 0 );
    const tripoint_abs_sm distant_a( 40, 40, 0 );
    const tripoint_abs_sm distant_b( 44, 44, 0 );
    async_residency_map resident( resident_origin );
    insert_nonuniform_quad( mb, resident_origin, ter_t_floor, ter_t_wall );
    insert_nonuniform_quad( mb, distant_a, ter_t_floor, ter_t_wall );
    insert_nonuniform_quad( mb, distant_b, ter_t_wall, ter_t_floor );
    REQUIRE( mb.submap_count() == 12 );

    ccb::session::pause_async_save_writer_for_test( *writer );
    const std::size_t trimmed = mb.trim( { resident }, 32 );
    CHECK( trimmed == 8 );
    CHECK( mb.submap_count() == 4 );

    // Even while the background writer is paused, walk-back reads must hit pending RAM state.
    REQUIRE( mb.submap_exists_approx( distant_a ) );
    submap *reloaded_a = mb.lookup_submap( distant_a );
    REQUIRE( reloaded_a != nullptr );
    CHECK( reloaded_a->get_ter( point_sm_ms::zero ) == ter_t_wall );
    CHECK( reloaded_a->get_ter( point_sm_ms( 1, 1 ) ) == ter_t_floor );

    ccb::session::resume_async_save_writer_for_test( *writer );
    REQUIRE( writer->flush() );

    // Reverting a quad to uniform must mark pending_delete while paused and delete from archive on flush.
    for( int dx = 0; dx < 2; ++dx ) {
        for( int dy = 0; dy < 2; ++dy ) {
            submap *sm = mb.lookup_submap( distant_a + point_rel_sm( dx, dy ) );
            REQUIRE( sm != nullptr );
            sm->make_uniform( ter_t_soil );
            sm->reverted = true;
            REQUIRE( sm->is_uniform() );
        }
    }
    ccb::session::pause_async_save_writer_for_test( *writer );
    CHECK( mb.trim( { resident }, 32 ) == 4 );
    CHECK_FALSE( mb.submap_exists_approx( distant_a ) );
    ccb::session::resume_async_save_writer_for_test( *writer );
    REQUIRE( writer->flush() );
    CHECK_FALSE( mb.submap_exists_approx( distant_a ) );

    // Verify durable reload from disk via a clean mapbuffer instance.
    mapbuffer fresh( ctx, uniform_lookup );
    REQUIRE( fresh.submap_exists_approx( distant_b ) );
    submap *from_disk_b = fresh.lookup_submap( distant_b );
    REQUIRE( from_disk_b != nullptr );
    CHECK( from_disk_b->get_ter( point_sm_ms::zero ) == ter_t_floor );
    CHECK( from_disk_b->get_ter( point_sm_ms( 1, 1 ) ) == ter_t_wall );
}

TEST_CASE( "automatic_quicksave_runs_async_and_reloads_cleanly", "[save][async_save][quicksave]" )
{
    isolated_quicksave_world env( "async_quicksave_roundtrip" );
    avatar &you = get_avatar();
    const std::string save_id = "async_quick_char";
    ccb::domains::character::set_save_id( you, save_id );
    you.identity().name = "Async Quicksaver";
    you.set_str_base( 13 );
    g->sim_world().moves_since_last_save = 5;

    REQUIRE( capture_debugmsg_during( [&]() {
        ccb::domains::game::quicksave( g->runtime(), true );
    } ).empty() );
    REQUIRE( ccb::domains::savegame::flush_async_saves( &g->runtime() ) );
    ccb::internal::game_io_split::poll_async_save_completion( g->runtime() );
    CHECK( g->sim_world().moves_since_last_save == 0 );
    const ccb::domains::savegame::save_generation_state gen_after_save =
        ccb::domains::savegame::get_save_generation_state( &g->runtime() );
    CHECK( gen_after_save.current_generation >= 1 );
    CHECK( gen_after_save.pending_async_gen == 0 );

    // Mutate memory state, then verify reload restores the asynchronously persisted save.
    you.set_str_base( 7 );
    REQUIRE( capture_debugmsg_during( [&]() {
        REQUIRE( g->reload_active_save( save_t::from_save_id( save_id ) ) );
    } ).empty() );
    CHECK( get_avatar().identity().name == "Async Quicksaver" );
    CHECK( get_avatar().get_str_base() == 13 );
    const ccb::domains::savegame::save_generation_state gen_after_load =
        ccb::domains::savegame::get_save_generation_state( &g->runtime() );
    CHECK( gen_after_load.loaded_master_generation == gen_after_save.current_generation );
    CHECK( gen_after_load.loaded_player_generation == gen_after_save.current_generation );
    CHECK( gen_after_load.loaded_dimension_generation == gen_after_save.current_generation );

    overmap &om = g->runtime().overmaps()->get( point_abs_om{} );
    std::ostringstream om_stream;
    om.serialize( om_stream );
    std::string om_string;
    om.serialize_to_string( om_string );
    CHECK( om_string == om_stream.str() );

    std::ostringstream view_stream;
    om.serialize_view( view_stream );
    std::string view_string;
    om.serialize_view_to_string( view_string );
    CHECK( view_string == view_stream.str() );
}

TEST_CASE( "json_out_direct_string_matches_ostringstream_parity", "[json][async_save]" )
{
    auto emit_sample = []( JsonOut & jsout ) {
        jsout.start_object();
        jsout.member( "empty", "" );
        jsout.member( "escapes", "q\"bs\\ctrl\x01\x1f/\b\f\n\r\tutf8:\xE4\xB8\xAD\xE6\x96\x87" );
        jsout.member( "key\"with\\esc", std::string( 280, 'x' ) );
        jsout.member( "ints" );
        jsout.start_array();
        jsout.write( 0 );
        jsout.write( -1 );
        jsout.write( INT_MIN );
        jsout.write( INT_MAX );
        jsout.write( INT64_MIN );
        jsout.write( INT64_MAX );
        jsout.write( UINT64_MAX );
        jsout.end_array();
        jsout.member( "flags" );
        jsout.start_array();
        jsout.write( true );
        jsout.write( false );
        jsout.write( 'A' );
        jsout.write( static_cast<signed char>( -5 ) );
        jsout.write( static_cast<unsigned char>( 250 ) );
        jsout.end_array();
        jsout.member( "floats" );
        jsout.start_array();
        jsout.write( 0.0 );
        jsout.write( 1.5 );
        jsout.write( -123.456789 );
        jsout.write_general_double( 1e-7 );
        jsout.end_array();
        jsout.null_member( "nothing" );
        jsout.member( "bits", std::bitset<12>( "101011001110" ) );
        jsout.member( "tuples" );
        jsout.start_array();
        jsout.write_point_array( -12, 345 );
        jsout.write_tripoint_array( 1, -2, 3 );
        jsout.write_string_int_pair( "road\"esc\\x", 42 );
        jsout.write_string_int_pair( "road_ew", 7 );
        jsout.write_tripoint_int_pair( 7, 8, -9, 99 );
        json_write_tagged_tripoint_object( jsout, "p", 10, -20, 3 );
        json_write_tripoint_and_three_ints( jsout, 1, 2, -3, 4, 5, 6 );
        jsout.write_raw_value( "{\"raw\":true}" );
        jsout.end_array();
        jsout.end_object();
    };

    for( const bool pretty : {
             false, true
         } ) {
        std::ostringstream ss;
        JsonOut stream_out( ss, pretty );
        emit_sample( stream_out );

        std::string direct;
        JsonOut direct_out( direct, pretty );
        emit_sample( direct_out );

        CHECK( direct == ss.str() );
        CHECK( direct_out.tell() == stream_out.tell() );
        // Verify direct string is strictly valid parseable JSON.
        JsonValue parsed = json_loader::from_string( direct );
        CHECK( parsed.test_object() );
    }
}

TEST_CASE( "overmap_rich_roundtrip_and_non_tautological_parity",
           "[save][async_save][overmap][json]" )
{
    isolated_quicksave_world env( "overmap_rich_roundtrip" );
    const point_abs_om om_pos{ 2, 1 };
    overmap_special_batch batch( om_pos );
    overmap_buffer.create_custom_overmap( om_pos, batch );
    overmap &om = overmap_buffer.get( om_pos );

    // Populate diverse overmap structures: custom terrain, map_data (non-symmetric x/y),
    // horde with live monster_data + type-only horde, NPC with custom state, vehicles,
    // scent traces, radios, and special placements.
    om.ter_set( tripoint_om_omt( 3, 7, 0 ), oter_id( "road_ew" ) );
    om.ter_set( tripoint_om_omt( 9, 2, 0 ), oter_id( "house_01_north" ) );
    std::bitset<24 * 24> custom_passable;
    custom_passable.set();
    custom_passable.reset( 5 * 24 + 3 );
    om.set_passable( project_combine( om_pos, tripoint_om_omt( 3, 7, 0 ) ), custom_passable );
    om.set_passable( project_combine( om_pos, tripoint_om_omt( 9, 2, 0 ) ), custom_passable );

    const tripoint_abs_ms horde_pos =
        project_to<coords::ms>( project_combine( om_pos, tripoint_om_omt( 4, 4, 0 ) ) );
    om.spawn_monster( horde_pos, mtype_id( "mon_zombie" ) );
    std::vector<monster> live_mons;
    live_mons.emplace_back( get_map(), mtype_id( "mon_zombie" ), tripoint_bub_ms::zero );
    om.spawn_monsters( project_to<coords::sm>( tripoint_om_omt( 5, 5, 0 ) ), live_mons );

    shared_ptr_fast<npc> test_npc = make_shared_fast<npc>();
    test_npc->bind_world( &g->runtime() );
    test_npc->identity().name = "Esc\"Quote\\NPC\tUTF8\xE4\xB8\xAD";
    test_npc->set_pos_abs_only( horde_pos );
    test_npc->set_value( "long_key_" + std::string( 250, 'k' ), "val\"with\\esc\nline2" );
    test_npc->set_value( "dbl_diag_val", 3.14159 );
    om.insert_npc( test_npc );

    om.vehicles[42] = om_vehicle{ tripoint_om_omt( 4, 5, 0 ), "Humvee \"Alpha\"\\1" };
    om.set_scent( project_combine( om_pos, tripoint_om_omt( 3, 7, 0 ) ),
                  scent_trace( calendar::turn, 321 ) );
    om.radios.emplace_back( point_om_sm( 10, 12 ), 15, "Radio \"Live\"\nLine",
                            radio_type::MESSAGE_BROADCAST, &g->runtime() );

    std::string serialized_v1;
    om.serialize_to_string( serialized_v1 );

    // Strip header comment line and strictly parse full JSON body.
    const std::size_t nl = serialized_v1.find( '\n' );
    REQUIRE( nl != std::string::npos );
    const std::string json_body = serialized_v1.substr( nl + 1 );
    JsonValue parsed = json_loader::from_string( json_body );
    REQUIRE( parsed.test_object() );
    JsonObject jo = parsed.get_object();
    jo.allow_omitted_members();
    CHECK( jo.has_array( "layers" ) );
    CHECK( jo.has_array( "map_data" ) );
    CHECK( jo.has_array( "horde_map" ) );
    CHECK( jo.has_array( "npcs" ) );
    CHECK( jo.get_array( "npcs" ).size() == 1 );
    // Verify map_data ordering is y-outer, x-inner: (9, 2, 0) appears BEFORE (3, 7, 0).
    JsonArray md = jo.get_array( "map_data" );
    REQUIRE( md.size() >= 4 );
    const JsonArray first_pt = md.get_array( 0 );
    const JsonArray second_pt = md.get_array( 2 );
    CHECK( first_pt.get_int( 0 ) == 9 );
    CHECK( first_pt.get_int( 1 ) == 2 );
    CHECK( second_pt.get_int( 0 ) == 3 );
    CHECK( second_pt.get_int( 1 ) == 7 );

    // Persist asynchronously, clear buffer, reload from disk, and verify full fidelity.
    overmap_buffer.save( true );
    REQUIRE( ccb::domains::savegame::flush_async_saves( &g->runtime() ) );
    overmap_buffer.clear();
    overmap_buffer.init_region_layout();

    overmap &reloaded = overmap_buffer.get( om_pos );
    CHECK( reloaded.ter( tripoint_om_omt( 3, 7, 0 ) ) == oter_id( "road_ew" ) );
    CHECK( reloaded.ter( tripoint_om_omt( 9, 2, 0 ) ) == oter_id( "house_01_north" ) );
    REQUIRE( reloaded.get_npcs().size() == 1 );
    CHECK( reloaded.get_npcs().front()->identity().name == "Esc\"Quote\\NPC\tUTF8\xE4\xB8\xAD" );
    CHECK( reloaded.vehicles.count( 42 ) == 1 );
    CHECK( reloaded.vehicles.at( 42 ).name == "Humvee \"Alpha\"\\1" );
    REQUIRE( reloaded.radios.size() == 1 );
    CHECK( reloaded.radios.front().message == "Radio \"Live\"\nLine" );

    // Re-serializing the reloaded overmap must produce valid identical-schema JSON.
    std::string serialized_v2;
    reloaded.serialize_to_string( serialized_v2 );
    const std::size_t nl2 = serialized_v2.find( '\n' );
    REQUIRE( nl2 != std::string::npos );
    JsonValue parsed_v2 = json_loader::from_string( serialized_v2.substr( nl2 + 1 ) );
    REQUIRE( parsed_v2.test_object() );
}

TEST_CASE( "overmapbuffer_parallel_async_save_persists_all_overmaps",
           "[save][async_save][overmap]" )
{
    isolated_quicksave_world env( "async_parallel_overmap_save" );
    const std::vector<point_abs_om> coords = {
        point_abs_om{ 0, 0 },
        point_abs_om{ 1, 0 },
        point_abs_om{ 0, 1 },
    };
    overmap_special_batch empty_specials( point_abs_om{} );
    for( const point_abs_om &om_pos : coords ) {
        overmap_special_batch batch( om_pos );
        overmap_buffer.create_custom_overmap( om_pos, batch );
        overmap &om = overmap_buffer.get( om_pos );
        om.ter_set( tripoint_om_omt( 5, 5, 0 ), oter_id( "road_ew" ) );
        om.add_extra( tripoint_om_omt( 6, 6, 0 ), map_extra_id( "mx_crater" ) );
    }

    REQUIRE( capture_debugmsg_during( [&]() {
        overmap_buffer.save( true );
        REQUIRE( ccb::domains::savegame::flush_async_saves( &g->runtime() ) );
    } ).empty() );

    const cata_path overmaps_dir =
        PATH_INFO::current_dimension_save_path( &g->runtime() ) / zzip_overmap_directory;
    for( const point_abs_om &om_pos : coords ) {
        const cata_path zzip_path =
            overmaps_dir / overmapbuffer::terrain_filename( om_pos ) + zzip_suffix;
        CHECK( file_exist( zzip_path ) );
        CHECK( file_exist( overmapbuffer::player_filename( &g->runtime(), om_pos ) ) );
    }

    overmap_buffer.clear();
    overmap_buffer.init_region_layout();
    for( const point_abs_om &om_pos : coords ) {
        overmap &reloaded = overmap_buffer.get( om_pos );
        CHECK( reloaded.ter( tripoint_om_omt( 5, 5, 0 ) ) == oter_id( "road_ew" ) );
        CHECK( reloaded.has_extra( tripoint_om_omt( 6, 6, 0 ) ) );
        std::string fast_str;
        reloaded.serialize_to_string( fast_str );
        std::ostringstream stream_out;
        reloaded.serialize( stream_out );
        CHECK( fast_str == stream_out.str() );
    }
}
