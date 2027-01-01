#include <cmath>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <limits>
#include <sstream>
#include <string>
#include <string_view>
#include <system_error>
#include <vector>

#include <flatbuffers/flexbuffers.h>
#include <flatbuffers/idl.h>

#include "cata_catch.h"
#include "domains/character/char_movement_ops.h"
#include "domains/character/char_progression_social_ops.h"
#include "domains/character/character.h"
#include "domains/character/player_session_state.h"
#include "domains/creatures/creature_tracker.h"
#include "domains/game/init.h"
#include "domains/game/sim_world.h"
#include "domains/game/worldfactory.h"
#include "domains/map/clzones.h"
#include "domains/map/map.h"
#include "domains/map/map_helpers.h"
#include "domains/map/map_memory.h"
#include "domains/map/map_vision_ops.h"
#include "domains/map/mapbuffer.h"
#include "domains/map/point.h"
#include "domains/npc/faction.h"
#include "domains/npc/npc.h"
#include "domains/savegame/async_save_writer.h"
#include "domains/savegame/savegame.h"
#include "domains/savegame/savegame_stream_internal.h"
#include "domains/systems/calendar.h"
#include "domains/systems/cata_io.h"
#include "domains/systems/cata_scope_helpers.h"
#include "domains/systems/coordinates.h"
#include "domains/systems/fast_flexbuffer_parser.h"
#include "domains/systems/flexbuffer_cache.h"
#include "domains/systems/flexbuffer_json.h"
#include "domains/systems/json_loader.h"
#include "domains/systems/overmapbuffer.h"
#include "domains/systems/path_info.h"
#include "domains/systems/rng.h"
#include "domains/systems/type_id.h"
#include "domains/worldgen/overmap.h"
#include "domains/worldgen/plant_climate.h"
#include "domains/worldgen/weather.h"
#include "domains/worldgen/weather_type.h"
#include "game.h"
#include "item.h"
#include "legacy_frontends/avatar.h"
#include "legacy_frontends/legacy_world_globals.h"
#include "options_helpers.h"
#include "player_helpers.h"
#include "session/multiplayer/mp_gamestate.h"
#include "session/multiplayer/mp_queue.h"

#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM
    #include "scripting/lua_platform/lua_platform_loader.h"
#endif

namespace
{

struct archive_bloom_probe {
    itype_id item_type;
    int count = 0;
    int missing_with_default = 42;
    std::string label;
    bool flag = false;

    template<typename Archive>
    void io( Archive &ar ) {
        ar.io( "item_type", item_type, itype_id::NULL_ID() );
        ar.io( "count", count, 0 );
        ar.io( "missing_with_default", missing_with_default, 77 );
        ar.io( "_leading_underscore", label, std::string( "none" ) );
        ar.io( "9digit_flag", flag, false );
    }
};

struct isolated_fast_load_world {
    std::filesystem::path root;
    std::string old_savedir;
    std::string old_world_name;
    std::vector<mod_id> old_world_mods;
    std::string old_last_world;
    std::string old_last_character;
    std::string world_name;
    WORLD *world = nullptr;
    time_point old_turn = calendar::turn;
    overmap_global_state old_overmap_state = overmap_buffer.global_state;
    restore_on_out_of_scope<time_point> restore_turn{ calendar::turn };
    restore_on_out_of_scope<cata_default_random_engine> restore_rng{ rng_get_engine() };
    restore_on_out_of_scope<quit_status> restore_quit{ g->sim_world().uquit };
    restore_on_out_of_scope<bool> restore_new_game{ g->sim_world().new_game };
    restore_on_out_of_scope<bool> restore_should_draw{ g->should_draw };

    explicit isolated_fast_load_world( const std::string &prefix )
        : old_savedir( PATH_INFO::savedir() )
        , old_last_world( world_generator->last_world_name )
        , old_last_character( world_generator->last_character_name )
        , world_name( prefix ) {
        REQUIRE( world_generator != nullptr );
        REQUIRE( world_generator->current_world != nullptr );
        old_world_name = world_generator->current_world->world_name;
        old_world_mods = world_generator->current_world->active_mod_order;
        const std::filesystem::path temp_base = std::filesystem::temp_directory_path();
        std::error_code ec;
        for( int i = 0; i < 100; ++i ) {
            const std::filesystem::path candidate =
                temp_base / std::filesystem::u8path( "ccb-fastpath-" + std::to_string( i ) );
            if( std::filesystem::create_directory( candidate, ec ) ) {
                root = candidate;
                break;
            }
            ec.clear();
        }
        REQUIRE_FALSE( root.empty() );
        cata_mp::mp_on_world_exit();
        PATH_INFO::set_savedir( root.generic_u8string() + "/" );
        world = world_generator->make_new_world( world_name, old_world_mods );
        REQUIRE( world != nullptr );
        world->invalidate_compression_cache();
        world_generator->set_active_world( world );
        clear_overmaps();
        clear_avatar();
        clear_map_without_vision();
        clear_npcs();
        get_creature_tracker().clear();
        g->sim_world().uquit = QUIT_NO;
        g->sim_world().new_game = false;
        g->should_draw = false;
    }

    ~isolated_fast_load_world() {
        ( void )ccb::domains::savegame::flush_async_saves( &g->runtime() );
        cata_mp::mp_on_world_exit();
        cata_mp::get_mp_queue().clear();
        ccb::domains::character::clear_turn_tasks( get_avatar() );
#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM
        cata::lua_platform::restore_baseline_session_for_tests();
#endif
        if( !world_name.empty() && world_generator->has_world( world_name ) ) {
            world_generator->remove_world( world_name );
        }
        PATH_INFO::set_savedir( old_savedir );
        WORLD *restored_world =
            world_generator->has_world( old_world_name )
            ? world_generator->get_world( old_world_name )
            : world_generator->make_new_world( old_world_name, old_world_mods );
        world_generator->set_active_world( restored_world );
        world_generator->last_world_name = old_last_world;
        world_generator->last_character_name = old_last_character;
        calendar::turn = old_turn;
        g->reset_game_state();
        overmap_buffer.clear();
        MAPBUFFER.clear();
        overmap_buffer.global_state = old_overmap_state;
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

TEST_CASE( "fast_flexbuffer_parser_matches_flatbuffers_and_rejects_invalid_json",
           "[fast_flexbuffer]" )
{
    const std::string payload =
        R"({)"
        R"("empty_arr":[],)"
        R"("empty_obj":{},)"
        R"("ints":[0,-0,42,-999999,9223372036854775807,-9223372036854775808],)"
        R"("uint_max":18446744073709551615,)"
        R"("floats":[0.0,-0.25,3.14159265358979,1.25e-8,-6.022e23],)"
        R"("bools":[true,false,null],)"
        R"("escapes":"quote:\" slash:\\/ b:\b f:\f n:\n r:\r t:\t zh:\u4E2D\u6587 rocket:\uD83D\uDE80",)"
        R"("long_str":"abcdefghijklmnopqrstuvwxyz0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZ",)"
        R"("pooled":[{"k":"t_floor","n":1},{"k":"t_floor","n":2},{"k":"t_wall","n":3}])"
        R"(})";

    std::vector<std::uint8_t> fast_buf;
    REQUIRE( ccb::systems::try_parse_json_to_flexbuffer_fast(
                 payload.data(), payload.size(), fast_buf ) );

    flatbuffers::IDLOptions opts;
    opts.strict_json = true;
    opts.use_flexbuffers = true;
    opts.no_warnings = true;
    flatbuffers::Parser slow_parser{ opts };
    flexbuffers::Builder slow_fbb;
    REQUIRE( slow_parser.ParseFlexBuffer( payload.c_str(), nullptr, &slow_fbb ) );

    JsonValue fast_val = json_loader::from_flexbuffer( std::move( fast_buf ) );
    JsonValue slow_val = json_loader::from_flexbuffer( std::move( slow_fbb ).GetBuffer() );
    JsonObject fast_obj = fast_val.get_object();
    JsonObject slow_obj = slow_val.get_object();
    fast_obj.allow_omitted_members();
    slow_obj.allow_omitted_members();

    CHECK( fast_obj.get_array( "empty_arr" ).empty() );
    CHECK( fast_obj.get_object( "empty_obj" ).size() == 0 );
    CHECK( fast_obj.get_string( "escapes" ) == slow_obj.get_string( "escapes" ) );
    CHECK( fast_obj.get_string_view( "long_str" ) == slow_obj.get_string_view( "long_str" ) );

    JsonArray fast_ints = fast_obj.get_array( "ints" );
    JsonArray slow_ints = slow_obj.get_array( "ints" );
    REQUIRE( fast_ints.size() == slow_ints.size() );
    for( std::size_t i = 0; i < fast_ints.size(); ++i ) {
        std::int64_t fv = 0;
        std::int64_t sv = 0;
        REQUIRE( fast_ints.read( i, fv ) );
        REQUIRE( slow_ints.read( i, sv ) );
        CHECK( fv == sv );
    }

    std::uint64_t fast_u64 = 0;
    REQUIRE( fast_obj.read( "uint_max", fast_u64 ) );
    CHECK( fast_u64 == std::numeric_limits<std::uint64_t>::max() );

    JsonArray fast_floats = fast_obj.get_array( "floats" );
    JsonArray slow_floats = slow_obj.get_array( "floats" );
    REQUIRE( fast_floats.size() == slow_floats.size() );
    for( std::size_t i = 0; i < fast_floats.size(); ++i ) {
        CHECK( fast_floats.get_float( i ) == Approx( slow_floats.get_float( i ) ) );
    }

    JsonArray pooled = fast_obj.get_array( "pooled" );
    REQUIRE( pooled.size() == 3 );
    {
        JsonObject p0 = pooled.get_object( 0 );
        JsonObject p1 = pooled.get_object( 1 );
        JsonObject p2 = pooled.get_object( 2 );
        CHECK( p0.get_string_view( "k" ) == "t_floor" );
        CHECK( p0.get_int( "n" ) == 1 );
        CHECK( p1.get_string_view( "k" ) == "t_floor" );
        CHECK( p1.get_int( "n" ) == 2 );
        CHECK( p2.get_string_view( "k" ) == "t_wall" );
        CHECK( p2.get_int( "n" ) == 3 );
    }

    // Verify JsonObjectInputArchive bloom mask & zero-alloc string_id deserialization.
    JsonValue ar_jv = json_loader::from_string(
                          R"({"item_type":"wrench","count":7,"_leading_underscore":"ok","9digit_flag":true})" );
    JsonObject ar_jo = ar_jv.get_object();
    ar_jo.allow_omitted_members();
    io::JsonObjectInputArchive ar( ar_jo );
    archive_bloom_probe probe;
    probe.io( ar );
    CHECK( probe.item_type == itype_id( "wrench" ) );
    CHECK( probe.count == 7 );
    CHECK( probe.missing_with_default == 77 );
    CHECK( probe.label == "ok" );
    CHECK( probe.flag );

    // Verify malformed inputs, invalid UTF-8, and duplicate keys fall back cleanly and throw JsonError.
    CHECK_THROWS_AS( json_loader::from_string( R"({"a":1,})" ), JsonError );
    CHECK_THROWS_AS( json_loader::from_string( R"([1 2])" ), JsonError );
    CHECK_THROWS_AS( json_loader::from_string( R"({"a":"unterminated)" ), JsonError );
    CHECK_THROWS_AS( json_loader::from_string( R"({"a":"\uD800"})" ), JsonError );
    CHECK_THROWS_AS( json_loader::from_string( "\"\x80\"" ), JsonError );
    CHECK_THROWS_AS( json_loader::from_string( "\"\xFC\x80\"" ), JsonError );
    CHECK_THROWS_AS( json_loader::from_string( R"({"dup":1,"dup":2})" ), JsonError );
}

TEST_CASE( "parallel_save_load_and_same_modset_setup_roundtrip",
           "[fast_flexbuffer][save_roundtrip]" )
{
    {
        const restore_on_out_of_scope<int> ver_guard( savegame_loading_version );
        savegame_loading_version = 1;
        const std::string sample = "# version 39\n{\"ok\":true}";
        std::istringstream iss( sample );
        const std::size_t stream_off = savegame_detail::chkversion( iss );
        const int stream_ver = savegame_loading_version;
        savegame_loading_version = 1;
        const std::size_t buf_off = savegame_detail::chkversion_buffer( sample );
        CHECK( buf_off == stream_off );
        CHECK( savegame_loading_version == stream_ver );
    }

    const override_option comp_opt( "WORLD_COMPRESSION2", "true" );
    isolated_fast_load_world env( "fastpath_roundtrip" );
    const std::string save_id = "fastpath_tester";

    overmap &om = overmap_buffer.get( point_abs_om( 0, 0 ) );
    om.set_seen( tripoint_om_omt( 25, 25, 0 ), om_vision_level::full );
    om.add_note( tripoint_om_omt( 25, 25, 0 ), "FastPath Marker" );
    const oter_id expected_om00_ter = om.ter( tripoint_om_omt( 25, 25, 0 ) );

    // Populate two neighboring overmaps + an overmap NPC so get_overmaps_near exercises
    // parallel batch pre-decompression + streaming 21-layer RLE decoding on reload.
    overmap &om_east = overmap_buffer.get( point_abs_om( 1, 0 ) );
    om_east.set_seen( tripoint_om_omt( 10, 12, 0 ), om_vision_level::full );
    om_east.add_note( tripoint_om_omt( 10, 12, 0 ), "East Neighbor Marker" );
    const oter_id expected_east_ter = om_east.ter( tripoint_om_omt( 10, 12, 0 ) );

    overmap &om_south = overmap_buffer.get( point_abs_om( 0, 1 ) );
    om_south.set_seen( tripoint_om_omt( 14, 15, -1 ), om_vision_level::details );
    const oter_id expected_south_ter = om_south.ter( tripoint_om_omt( 14, 15, -1 ) );

    map &here = get_map();
    // Straddle the 64-submap segment boundary (60..70) so preload_quads_batch opens
    // 4 distinct .zzip segment archives (0.0.0, 1.0.0, 0.1.0, 1.1.0) in parallel.
    const tripoint_abs_sm origin_sm( 60, 60, 0 );
    here.load( origin_sm, true );

    avatar &you = get_avatar();
    ccb::domains::character::set_save_id( you, save_id );
    you.identity().name = "FastPath Survivor";
    const tripoint_bub_ms ppos( 60, 60, 0 );
    you.setpos( here, ppos );

    shared_ptr_fast<npc> east_npc = make_shared_fast<npc>();
    east_npc->bind_world( &g->runtime() );
    east_npc->normalize();
    east_npc->randomize();
    east_npc->spawn_at_omt( tripoint_abs_omt( OMAPX + 5, 20, 0 ) );
    const character_id east_npc_id = east_npc->getID();
    overmap_buffer.insert_npc( east_npc );

    // Create partial-uniform quads across all 4 .zzip segments.
    const tripoint_bub_ms item_spot( 6, 6, 0 );
    here.ter_set( item_spot, ter_id( "t_floor" ) );
    here.ter_set( tripoint_bub_ms( 80, 6, 0 ), ter_id( "t_floor" ) );
    here.ter_set( tripoint_bub_ms( 6, 80, 0 ), ter_id( "t_floor" ) );
    here.ter_set( tripoint_bub_ms( 80, 80, 0 ), ter_id( "t_floor" ) );
    item test_wrench( itype_id( "wrench" ), calendar::turn );
    test_wrench.set_var( "roundtrip_key", "verified_42" );
    here.add_item_or_charges( item_spot, test_wrench );
    const tripoint_abs_ms abs_item_spot = here.get_abs( item_spot );
    const ter_id sibling_uniform_ter = here.ter( tripoint_bub_ms( 18, 6, 0 ) );

    const tripoint_abs_ms mm_probe = you.pos_abs() + tripoint( 16, 16, 0 );
    {
        restore_on_out_of_scope<bool> real_mm_guard( test_mode );
        test_mode = false;
        map_memory &mm = *ccb::domains::character::player_session( you ).player_map_memory;
        mm.prepare_region( you.pos_abs() - tripoint( 48, 48, 0 ),
                           you.pos_abs() + tripoint( 48, 48, 0 ), &g->runtime() );
        mm.set_tile_terrain( mm_probe, "t_wall", 2, 1 );
        mm.set_tile_decoration( mm_probe, "f_rack", 0, 3 );
        mm.set_tile_symbol( mm_probe, '#' );

        REQUIRE( g->save() );
        REQUIRE( ccb::domains::savegame::flush_async_saves( &g->runtime() ) );
    }
    env.world->add_save( save_t::from_save_id( save_id ) );

    // Exercise warm same-modset g->setup() fast reuse (stamp populated at startup) + g->load().
    CHECK( DynamicDataLoader::get_instance().has_reusable_setup_stamp() );
    REQUIRE( g->setup() );
    REQUIRE( g->setup() );

    {
        restore_on_out_of_scope<bool> real_mm_guard( test_mode );
        test_mode = false;
        REQUIRE( g->load( save_t::from_save_id( save_id ) ) );
        map_memory &mm = *ccb::domains::character::player_session( get_avatar() ).player_map_memory;
        mm.prepare_region( get_avatar().pos_abs() - tripoint( 48, 48, 0 ),
                           get_avatar().pos_abs() + tripoint( 48, 48, 0 ), &g->runtime() );
        const memorized_tile &mt = mm.get_tile( mm_probe );
        CHECK( mt.get_ter_id() == "t_wall" );
        CHECK( mt.get_dec_id() == "f_rack" );
        CHECK( mt.symbol == '#' );
    }

    const tripoint_bub_ms reloaded_spot = get_map().get_bub( abs_item_spot );
    CHECK( get_map().ter( reloaded_spot ) == ter_id( "t_floor" ) );
    CHECK( get_map().ter( reloaded_spot + point( 12, 0 ) ) == sibling_uniform_ter );
    bool found_wrench = false;
    for( const item &it : get_map().i_at( reloaded_spot ) ) {
        if( it.typeId() == itype_id( "wrench" ) &&
            it.get_var( "roundtrip_key" ) == "verified_42" ) {
            found_wrench = true;
        }
    }
    CHECK( found_wrench );
    overmap &reloaded_om = overmap_buffer.get( point_abs_om( 0, 0 ) );
    CHECK( reloaded_om.ter( tripoint_om_omt( 25, 25, 0 ) ) == expected_om00_ter );
    CHECK( reloaded_om.seen( tripoint_om_omt( 25, 25, 0 ) ) == om_vision_level::full );
    CHECK( reloaded_om.note( tripoint_om_omt( 25, 25, 0 ) ) == "FastPath Marker" );

    overmap *reloaded_east = overmap_buffer.get_existing( point_abs_om( 1, 0 ) );
    REQUIRE( reloaded_east != nullptr );
    CHECK( reloaded_east->ter( tripoint_om_omt( 10, 12, 0 ) ) == expected_east_ter );
    CHECK( reloaded_east->seen( tripoint_om_omt( 10, 12, 0 ) ) == om_vision_level::full );
    CHECK( reloaded_east->note( tripoint_om_omt( 10, 12, 0 ) ) == "East Neighbor Marker" );
    CHECK( overmap_buffer.find_npc( east_npc_id ) != nullptr );

    overmap *reloaded_south = overmap_buffer.get_existing( point_abs_om( 0, 1 ) );
    REQUIRE( reloaded_south != nullptr );
    CHECK( reloaded_south->ter( tripoint_om_omt( 14, 15, -1 ) ) == expected_south_ter );
    CHECK( reloaded_south->seen( tripoint_om_omt( 14, 15, -1 ) ) == om_vision_level::details );

    // Re-running worldfactory::init() while an active world is bound must detach
    // options_manager::world_options before destroying all_worlds (no dangling UAF).
    world_generator->init();
    CHECK( world_generator->current_world == nullptr );
    env.world = world_generator->get_world( env.world_name );
    REQUIRE( env.world != nullptr );
    world_generator->set_active_world( env.world );
}

TEST_CASE( "json_array_zero_wrapper_tuples_and_parallel_json_batch_preload",
           "[fast_flexbuffer]" )
{
    JsonValue tuple_jv = json_loader::from_string(
                             R"({"rle":["t_floor",["t_wall",12],["bad",1,2]],"xy":[[3,7,"f_rack"],[1,2,99]]})" );
    JsonObject tuple_jo = tuple_jv.get_object();
    JsonArray rle_ja = tuple_jo.get_array( "rle" );
    std::string_view sv;
    int cnt = 0;
    REQUIRE( rle_ja.next_terrain_rle( sv, cnt ) );
    CHECK( sv == "t_floor" );
    CHECK( cnt == 1 );
    REQUIRE( rle_ja.next_terrain_rle( sv, cnt ) );
    CHECK( sv == "t_wall" );
    CHECK( cnt == 12 );
    CHECK_FALSE( rle_ja.next_terrain_rle( sv, cnt ) );
    JsonArray bad_rle = rle_ja.next_array();
    CHECK( bad_rle.size() == 3 );
    bad_rle.next_string_view();
    bad_rle.next_int();
    bad_rle.next_int();

    JsonArray xy_ja = tuple_jo.get_array( "xy" );
    int x = -1;
    int y = -1;
    REQUIRE( xy_ja.next_xy_string( x, y, sv ) );
    CHECK( x == 3 );
    CHECK( y == 7 );
    CHECK( sv == "f_rack" );
    CHECK_FALSE( xy_ja.next_xy_string( x, y, sv ) );
    JsonArray bad_xy = xy_ja.next_array();
    bad_xy.next_int();
    bad_xy.next_int();
    bad_xy.next_int();

    const std::filesystem::path tmp_dir =
        std::filesystem::temp_directory_path() /
        std::filesystem::u8path( "ccb-batch-preload-test" );
    std::error_code ec;
    std::filesystem::remove_all( tmp_dir, ec );
    REQUIRE( std::filesystem::create_directories( tmp_dir, ec ) );
    on_out_of_scope cleanup_tmp( [&tmp_dir]() {
        std::error_code rm_ec;
        std::filesystem::remove_all( tmp_dir, rm_ec );
    } );

    std::vector<cata_path> batch_paths;
    for( int i = 0; i < 6; ++i ) {
        const std::filesystem::path p =
            tmp_dir / std::filesystem::u8path( "f" + std::to_string( i ) + ".json" );
        std::ofstream out( p, std::ios::binary );
        out << "{\"idx\":" << i << ",\"tag\":\"ok_" << i << "\"}";
        out.close();
        batch_paths.emplace_back( cata_path::root_path::unknown, p );
    }
    batch_paths.emplace_back( cata_path::root_path::unknown,
                              tmp_dir / std::filesystem::u8path( "missing.json" ) );

    std::vector<json_loader::preloaded_json_file> results;
    json_loader::preload_paths_batch( batch_paths, 0, batch_paths.size(), results );
    REQUIRE( results.size() == 7 );
    for( int i = 0; i < 6; ++i ) {
        CHECK( results[i].stat_ok );
        CHECK_FALSE( static_cast<bool>( results[i].error ) );
        REQUIRE( results[i].value.has_value() );
        JsonObject jo = results[i].value->get_object();
        CHECK( jo.get_int( "idx" ) == i );
        CHECK( jo.get_string_view( "tag" ) == "ok_" + std::to_string( i ) );
    }
    CHECK_FALSE( results[6].stat_ok );
    CHECK( static_cast<bool>( results[6].error ) );
}
