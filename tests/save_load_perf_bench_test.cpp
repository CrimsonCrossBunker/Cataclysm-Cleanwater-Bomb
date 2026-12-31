#include <chrono>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <iomanip>
#include <iostream>
#include <memory>
#include <optional>
#include <sstream>
#include <string>
#include <system_error>
#include <vector>

#include <flatbuffers/flexbuffers.h>
#include <flatbuffers/idl.h>

#include "cata_catch.h"
#include "domains/camp/basecamp.h"
#include "domains/character/char_movement_ops.h"
#include "domains/character/char_progression_social_ops.h"
#include "domains/character/character.h"
#include "domains/character/character_id.h"
#include "domains/character/player_control.h"
#include "domains/character/player_session_state.h"
#include "domains/creatures/creature_tracker.h"
#include "domains/game/init.h"
#include "domains/game/sim_world.h"
#include "domains/game/world_ops.h"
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
#include "domains/systems/calendar.h"
#include "domains/systems/cata_path.h"
#include "domains/systems/cata_scope_helpers.h"
#include "domains/systems/coordinates.h"
#include "domains/systems/debug.h"
#include "domains/systems/enums.h"
#include "domains/systems/filesystem.h"
#include "domains/systems/json_loader.h"
#include "domains/systems/overmapbuffer.h"
#include "domains/systems/path_info.h"
#include "domains/systems/rng.h"
#include "domains/systems/type_id.h"
#include "domains/systems/units.h"
#include "domains/vehicles/vehicle.h"
#include "domains/worldgen/overmap.h"
#include "domains/worldgen/plant_climate.h"
#include "domains/worldgen/weather.h"
#include "domains/worldgen/weather_type.h"
#include "game.h"
#include "item.h"
#include "legacy_frontends/avatar.h"
#include "legacy_frontends/legacy_world_globals.h"
#include "map_helpers_tests.h"
#include "options_helpers.h"
#include "player_helpers.h"
#include "session/multiplayer/mp_gamestate.h"
#include "session/multiplayer/mp_queue.h"

#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM
    #include "scripting/lua_platform/lua_platform_loader.h"
#endif

namespace
{

using bench_clock = std::chrono::steady_clock;

double elapsed_ms_since( const bench_clock::time_point &t0 )
{
    return std::chrono::duration<double, std::milli>( bench_clock::now() - t0 ).count();
}

struct bench_save_world {
    std::filesystem::path root;
    std::string old_savedir;
    std::string old_world_name;
    std::vector<mod_id> old_world_mods;
    std::string old_last_world;
    std::string old_last_character;
    std::string world_name;
    WORLD *world = nullptr;

    time_point old_turn = calendar::turn;
    bool old_eternal_season = calendar::eternal_season( &g->runtime() );
    time_duration old_season_length = calendar::season_length( &g->runtime() );
    time_point old_start_of_cataclysm = calendar::start_of_cataclysm_for( &g->runtime() );
    time_point old_start_of_game = calendar::start_of_game_for( &g->runtime() );
    season_type old_initial_season = calendar::initial_season_for( &g->runtime() );
    unsigned int old_seed = g->get_seed();
    bool old_north_america = g->sim_world().north_america_world;
    std::optional<point_abs_ms> old_climate_origin = get_weather().climate_origin;
    std::optional<units::temperature> old_forced_temp = get_weather().forced_temperature;
    overmap_global_state old_overmap_state = overmap_buffer.global_state;
    restore_on_out_of_scope<time_point> restore_turn{ calendar::turn };
    restore_on_out_of_scope<cata_default_random_engine> restore_rng{ rng_get_engine() };
    restore_on_out_of_scope<quit_status> restore_quit{ g->sim_world().uquit };
    restore_on_out_of_scope<bool> restore_new_game{ g->sim_world().new_game };
    restore_on_out_of_scope<bool> restore_should_draw{ g->should_draw };

    bench_save_world( const std::string &name_prefix, const bool compressed )
        : old_savedir( PATH_INFO::savedir() )
        , old_last_world( world_generator->last_world_name )
        , old_last_character( world_generator->last_character_name )
        , world_name( name_prefix ) {
        REQUIRE( world_generator != nullptr );
        REQUIRE( world_generator->current_world != nullptr );
        old_world_name = world_generator->current_world->world_name;
        old_world_mods = world_generator->current_world->active_mod_order;
        const std::filesystem::path temp_base = std::filesystem::temp_directory_path();
        std::error_code ec;
        for( int i = 0; i < 100; ++i ) {
            const std::filesystem::path candidate =
                temp_base / std::filesystem::u8path( "ccb-" + name_prefix + "-" + std::to_string( i ) );
            if( std::filesystem::create_directory( candidate, ec ) ) {
                root = candidate;
                break;
            }
            ec.clear();
        }
        REQUIRE_FALSE( root.empty() );

        const override_option comp_opt( "WORLD_COMPRESSION2", compressed ? "true" : "false" );
        cata_mp::mp_on_world_exit();
        PATH_INFO::set_savedir( root.generic_u8string() + "/" );
        world = world_generator->make_new_world( world_name, old_world_mods );
        REQUIRE( world != nullptr );
        world->invalidate_compression_cache();
        REQUIRE( world->has_compression_enabled() == compressed );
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

    ~bench_save_world() {
        ( void )ccb::domains::savegame::flush_async_saves( &g->runtime() );
        cata_mp::mp_on_world_exit();
        cata_mp::get_mp_queue().clear();
        ccb::domains::character::clear_turn_tasks( get_avatar() );
#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM
        cata::lua_platform::restore_baseline_session_for_tests();
#endif
        overmap_buffer.clear();
        MAPBUFFER.clear();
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
        calendar::set_eternal_season( g->runtime(), old_eternal_season );
        calendar::set_season_length( g->runtime(), to_days<int>( old_season_length ) );
        calendar::set_start_of_cataclysm( g->runtime(), old_start_of_cataclysm );
        calendar::set_start_of_game( g->runtime(), old_start_of_game );
        calendar::set_initial_season( g->runtime(), old_initial_season );
        g->set_seed( old_seed );
        g->sim_world().north_america_world = old_north_america;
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

void populate_heavy_late_game_fixture( const std::string &save_id )
{
    avatar &you = get_avatar();
    map &here = get_map();

    // 1. Populate 3 full overmaps + notes + explored seen state + overmap NPCs.
    const std::vector<point_abs_om> om_coords = {
        point_abs_om( 0, 0 ), point_abs_om( 1, 0 ), point_abs_om( 0, 1 )
    };
    for( const point_abs_om &omp : om_coords ) {
        overmap &om = overmap_buffer.get( omp );
        for( int z = -2; z <= 2; ++z ) {
            for( int y = 0; y < OMAPY; y += 3 ) {
                for( int x = 0; x < OMAPX; x += 3 ) {
                    const tripoint_om_omt p( x, y, z );
                    om.set_seen( p, om_vision_level::full );
                    om.explored( p ) = ( ( x + y ) % 2 == 0 );
                }
            }
        }
        for( int n = 0; n < 40; ++n ) {
            om.add_note( tripoint_om_omt( ( n * 4 ) % OMAPX, ( n * 7 ) % OMAPY, 0 ),
                         "Loot stash #" + std::to_string( n ) );
        }
    }

    // Center reality bubble inside overmap (0,0) away from borders so multiple Z levels populate.
    const tripoint_abs_sm center_sm( 60, 60, 0 );
    here.load( center_sm, true );

    ccb::domains::character::set_save_id( you, save_id );
    you.identity().name = "Heavy Save Profiler";
    calendar::turn = calendar::turn_zero + 45_days;
    const tripoint_bub_ms player_pos( 66, 66, 0 );
    you.setpos( here, player_pos );

    // 2. Make 11x11 submaps across z = -2..+2 non-uniform with terrain, furniture, and 3,600+ ground items.
    const ter_id t_floor( "t_floor" );
    const ter_id t_wall( "t_wall" );
    const ter_id t_pavement( "t_pavement" );
    const furn_id f_rack( "f_rack" );
    const furn_id f_table( "f_table" );
    const std::vector<itype_id> item_pool = {
        itype_id( "wrench" ), itype_id( "hammer" ), itype_id( "screwdriver" ),
        itype_id( "bandages" ), itype_id( "aspirin" ), itype_id( "water_clean" ),
        itype_id( "scrap" ), itype_id( "2x4" ), itype_id( "nail" ),
        itype_id( "battery" ), itype_id( "duct_tape" ), itype_id( "welder" )
    };

    for( int z = -2; z <= 2; ++z ) {
        for( int gx = 0; gx < 11; ++gx ) {
            for( int gy = 0; gy < 11; ++gy ) {
                const tripoint_bub_ms base( gx * SEEX, gy * SEEY, z );
                for( int rx = 1; rx <= 8; ++rx ) {
                    for( int ry = 1; ry <= 6; ++ry ) {
                        here.ter_set( base + point( rx, ry ),
                                      ( ( gx + gy ) % 2 == 0 ) ? t_floor : t_pavement );
                    }
                }
                here.ter_set( base + point( 2, 1 ), t_wall );
                here.furn_set( base + point( 3, 3 ), ( gx % 2 == 0 ) ? f_rack : f_table );
                for( int k = 0; k < 6; ++k ) {
                    item ground_it( item_pool[static_cast<std::size_t>( ( gx + gy + k + z + 4 ) % item_pool.size() )],
                                    calendar::turn );
                    if( k == 0 ) {
                        ground_it.set_var( "bench_tag", "sector_" + std::to_string( gx * 11 + gy ) );
                    }
                    here.add_item_or_charges( base + point( 3 + ( k % 6 ), 4 + ( k / 3 ) ), ground_it );
                }
            }
        }
    }

    // 3. Add 6 multi-part vehicles with cargo items.
    for( int v = 0; v < 6; ++v ) {
        const tripoint_bub_ms vpos( 20 + v * 16, 40, 0 );
        for( int dx = -3; dx <= 3; ++dx ) {
            for( int dy = -3; dy <= 3; ++dy ) {
                here.ter_set( vpos + point( dx, dy ), t_pavement );
                here.furn_set( vpos + point( dx, dy ), furn_str_id::NULL_ID() );
            }
        }
        if( vehicle *veh = here.add_vehicle( vproto_id( "car" ), vpos, 0_degrees, 0,
                                             veh_spawn_status::UNDAMAGED ) ) {
            veh->name = "Bench Car " + std::to_string( v );
        }
    }

    // 4. Add 12 overmap NPCs and 24 active monsters.
    for( int n = 0; n < 12; ++n ) {
        shared_ptr_fast<npc> guy = make_shared_fast<npc>();
        guy->bind_world( &g->runtime() );
        guy->normalize();
        guy->randomize();
        guy->spawn_at_precise( you.pos_abs() + tripoint( 40 + n * 4, 40 + n * 3, 0 ) );
        overmap_buffer.insert_npc( guy );
    }
    for( int m = 0; m < 24; ++m ) {
        spawn_test_monster( "mon_zombie", tripoint_bub_ms( 12 + ( m * 4 ) % 100, 20 + ( m / 6 ) * 8, 0 ) );
    }

    // 5. Give player 16 backpacks stuffed with 640 compact nested items + vars.
    const std::vector<itype_id> pack_pool = {
        itype_id( "bandages" ), itype_id( "aspirin" ), itype_id( "scrap" ),
        itype_id( "nail" ), itype_id( "battery" ), itype_id( "duct_tape" )
    };
    for( int b = 0; b < 16; ++b ) {
        item pack( itype_id( "backpack" ), calendar::turn );
        for( int j = 0; j < 40; ++j ) {
            item sub( pack_pool[static_cast<std::size_t>( ( b + j ) % pack_pool.size() )], calendar::turn );
            sub.set_var( "custom_note", "slot_" + std::to_string( j ) );
            pack.put_in( sub, pocket_type::CONTAINER );
        }
        you.wear_item( pack, false );
    }

    // 6. Populate real map_memory across 48x48 submaps x 3 Z-levels (6,912 submaps = ~1M tiles).
    {
        restore_on_out_of_scope<bool> real_mm_guard( test_mode );
        test_mode = false;
        REQUIRE( ccb::domains::character::player_session( you ).player_map_memory != nullptr );
        map_memory &mm = *ccb::domains::character::player_session( you ).player_map_memory;
        const tripoint_abs_ms origin = you.pos_abs() - tripoint( 24 * SEEX, 24 * SEEY, 0 );
        for( int z = -1; z <= 1; ++z ) {
            const tripoint_abs_ms p1( origin.x(), origin.y(), z );
            const tripoint_abs_ms p2( origin.x() + 48 * SEEX, origin.y() + 48 * SEEY, z );
            mm.prepare_region( p1, p2, &g->runtime() );
            for( int sy = 0; sy < 48; ++sy ) {
                for( int sx = 0; sx < 48; ++sx ) {
                    for( int ty = 0; ty < SEEY; ty += 2 ) {
                        for( int tx = 0; tx < SEEX; tx += 2 ) {
                            const tripoint_abs_ms tp( origin.x() + sx * SEEX + tx,
                                                      origin.y() + sy * SEEY + ty, z );
                            mm.set_tile_terrain( tp, ( ( tx + ty ) % 4 == 0 ) ? "t_wall" : "t_floor",
                                                 0, 0 );
                            if( ( sx + sy + tx ) % 7 == 0 ) {
                                mm.set_tile_decoration( tp, "f_rack", 0, 0 );
                            }
                            mm.set_tile_symbol( tp, '.' );
                        }
                    }
                }
            }
        }
    }
}

void run_heavy_save_load_bench( const bool compressed )
{
    const std::string label = compressed ? "compressed_zzip" : "uncompressed_files";
    const std::string save_id = "bench_survivor";
    bench_save_world env( "perf_bench_" + label, compressed );

    populate_heavy_late_game_fixture( save_id );
    const tripoint_abs_sm saved_map_origin = get_map().get_abs_sub();
    const tripoint_abs_ms saved_player_pos = get_avatar().pos_abs();

    {
        restore_on_out_of_scope<bool> real_mm_guard( test_mode );
        test_mode = false;
        const auto t_save0 = bench_clock::now();
        REQUIRE( g->save() );
        REQUIRE( ccb::domains::savegame::flush_async_saves( &g->runtime() ) );
        const double save_ms = elapsed_ms_since( t_save0 );

        std::uint64_t disk_bytes = 0;
        std::size_t disk_files = 0;
        for( const auto &de : std::filesystem::recursive_directory_iterator(
                 env.world->folder_path().get_unrelative_path() ) ) {
            if( de.is_regular_file() ) {
                disk_bytes += de.file_size();
                ++disk_files;
            }
        }
        std::cout << "[SAVE_LOAD_BENCH] mode=" << label
                  << " save_total_ms=" << std::fixed << std::setprecision( 2 ) << save_ms
                  << " disk_files=" << disk_files
                  << " disk_mib=" << ( static_cast<double>( disk_bytes ) / ( 1024.0 * 1024.0 ) )
                  << std::endl;
    }

    env.world->add_save( save_t::from_save_id( save_id ) );

    // Isolate Stage 1: Overmap load (3 populated overmaps + .seen views).
    overmap_buffer.clear();
    json_loader::clear_caches();
    const auto t_om0 = bench_clock::now();
    overmap_buffer.get( point_abs_om( 0, 0 ) );
    overmap_buffer.get( point_abs_om( 1, 0 ) );
    overmap_buffer.get( point_abs_om( 0, 1 ) );
    const double om_load_ms = elapsed_ms_since( t_om0 );

    // Isolate Stage 2: Mapbuffer + map::load (11x11x21 submaps).
    MAPBUFFER.clear();
    json_loader::clear_caches();
    const auto t_map0 = bench_clock::now();
    get_map().load( saved_map_origin, true );
    const double map_load_ms = elapsed_ms_since( t_map0 );

    // Isolate Stage 3: Map memory load + 3D prepare_region.
    double mm_load_ms = 0.0;
    {
        restore_on_out_of_scope<bool> real_mm_guard( test_mode );
        test_mode = false;
        ccb::domains::character::clear_map_memory( get_avatar() );
        json_loader::clear_caches();
        const auto t_mm0 = bench_clock::now();
        ccb::domains::character::load_map_memory( get_avatar() );
        REQUIRE( ccb::domains::character::player_session( get_avatar() ).player_map_memory != nullptr );
        map_memory &mm = *ccb::domains::character::player_session( get_avatar() ).player_map_memory;
        mm.prepare_region( saved_player_pos - tripoint( 66, 66, 0 ),
                           saved_player_pos + tripoint( 66, 66, 0 ), &g->runtime() );
        mm_load_ms = elapsed_ms_since( t_mm0 );
    }

    // Isolate Stage 4: Full cold g->load(save_t) end-to-end (without g->setup()).
    double full_g_load_ms = 0.0;
    {
        restore_on_out_of_scope<bool> real_mm_guard( test_mode );
        test_mode = false;
        MAPBUFFER.clear();
        overmap_buffer.clear();
        ccb::domains::character::clear_map_memory( get_avatar() );
        json_loader::clear_caches();
        const auto t_load0 = bench_clock::now();
        REQUIRE( g->load( save_t::from_save_id( save_id ) ) );
        full_g_load_ms = elapsed_ms_since( t_load0 );
    }
    CHECK( get_avatar().pos_abs() == saved_player_pos );

    std::cout << "[SAVE_LOAD_BENCH] mode=" << label
              << " overmap_3x_ms=" << std::fixed << std::setprecision( 2 ) << om_load_ms
              << " map_load_11x11_ms=" << map_load_ms
              << " map_memory_ms=" << mm_load_ms
              << " full_g_load_ms=" << full_g_load_ms
              << std::endl;

    if( !compressed ) {
        std::vector<std::string> raw_json_blobs;
        std::size_t raw_json_bytes = 0;
        for( const auto &de : std::filesystem::recursive_directory_iterator(
                 env.world->folder_path().get_unrelative_path() ) ) {
            if( !de.is_regular_file() ) {
                continue;
            }
            const std::string ext = de.path().extension().generic_u8string();
            const std::string fname = de.path().filename().generic_u8string();
            if( ext == ".sav" || ext == ".gsav" || ext == ".map" || ext == ".mmr" ||
                fname.rfind( "o.", 0 ) == 0 || fname.find( ".seen." ) != std::string::npos ) {
                std::optional<std::string> body = read_whole_file( de.path() );
                if( body && !body->empty() ) {
                    std::size_t off = 0;
                    if( ( *body )[0] == '#' ) {
                        const std::size_t nl = body->find( '\n' );
                        off = ( nl == std::string::npos ) ? body->size() : ( nl + 1 );
                    }
                    if( off < body->size() ) {
                        raw_json_blobs.push_back( body->substr( off ) );
                        raw_json_bytes += raw_json_blobs.back().size();
                    }
                }
            }
        }
        const auto t_fb_slow0 = bench_clock::now();
        std::size_t slow_parsed_count = 0;
        for( const std::string &blob : raw_json_blobs ) {
            flatbuffers::IDLOptions opts;
            opts.strict_json = true;
            opts.use_flexbuffers = true;
            opts.no_warnings = true;
            flatbuffers::Parser parser{ opts };
            flexbuffers::Builder fbb;
            if( parser.ParseFlexBuffer( blob.c_str(), nullptr, &fbb ) ) {
                ++slow_parsed_count;
            }
        }
        const double fb_slow_ms = elapsed_ms_since( t_fb_slow0 );

        const auto t_fb0 = bench_clock::now();
        std::size_t parsed_count = 0;
        for( const std::string &blob : raw_json_blobs ) {
            JsonValue jv = json_loader::from_string( blob );
            parsed_count += jv.test_object() || jv.test_array() ? 1U : 0U;
        }
        const double fb_parse_ms = elapsed_ms_since( t_fb0 );
        const double mib = static_cast<double>( raw_json_bytes ) / ( 1024.0 * 1024.0 );
        std::cout << "[SAVE_LOAD_BENCH] raw_json_parse_files=" << parsed_count
                  << " slow_parsed=" << slow_parsed_count
                  << " raw_json_mib=" << std::fixed << std::setprecision( 2 ) << mib
                  << " legacy_flatbuffers_parse_ms=" << fb_slow_ms
                  << " legacy_flatbuffers_mib_per_s="
                  << ( fb_slow_ms > 0.0 ? ( mib * 1000.0 / fb_slow_ms ) : 0.0 )
                  << " fast_flexbuffer_parse_ms=" << fb_parse_ms
                  << " fast_flexbuffer_mib_per_s="
                  << ( fb_parse_ms > 0.0 ? ( mib * 1000.0 / fb_parse_ms ) : 0.0 )
                  << std::endl;
    }

    if( compressed ) {
        // Also measure worldfactory::init() with 20 worlds + full main_menu load (g->setup() + g->load()).
        for( int w = 0; w < 19; ++w ) {
            REQUIRE( world_generator->make_new_world(
                         "extra_world_" + std::to_string( w ),
                         env.world->active_mod_order ) != nullptr );
        }
        const auto t_wf0 = bench_clock::now();
        world_generator->init();
        const double wf_init_ms = elapsed_ms_since( t_wf0 );
        env.world = world_generator->get_world( env.world_name );
        REQUIRE( env.world != nullptr );
        world_generator->set_active_world( env.world );

        // Keep test_mode == true during g->setup() in headless cata_test-tiles
        // so load_tileset() does not attempt GPU uploads without an SDL renderer.
        // Force one cold g->setup() first to measure cold setup AND stamp reuse,
        // while proving g->setup() safely tears down populated world entities first.
#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM
        cata::lua_platform::release_baseline_session_for_tests();
#endif
        DynamicDataLoader::get_instance().invalidate_reusable_setup_stamp();
        const auto t_setup_cold0 = bench_clock::now();
        REQUIRE( g->setup() );
        const double setup_cold_ms = elapsed_ms_since( t_setup_cold0 );
#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM
        cata::lua_platform::protect_baseline_session_for_tests( &g->runtime() );
#endif

        double post_cold_load_ms = 0.0;
        {
            restore_on_out_of_scope<bool> real_mm_guard( test_mode );
            test_mode = false;
            const auto t_post_cold_load0 = bench_clock::now();
            REQUIRE( g->load( save_t::from_save_id( save_id ) ) );
            post_cold_load_ms = elapsed_ms_since( t_post_cold_load0 );
        }
        ( void )post_cold_load_ms;

        // Now measure Main Menu same-modset reload (g->setup() fast reuse + g->load()).
        const auto t_setup_same0 = bench_clock::now();
        REQUIRE( g->setup() );
        const double setup_same_world_ms = elapsed_ms_since( t_setup_same0 );

        double post_setup_load_ms = 0.0;
        {
            restore_on_out_of_scope<bool> real_mm_guard( test_mode );
            test_mode = false;
            const auto t_post_setup_load0 = bench_clock::now();
            REQUIRE( g->load( save_t::from_save_id( save_id ) ) );
            post_setup_load_ms = elapsed_ms_since( t_post_setup_load0 );
        }
        CHECK( get_avatar().pos_abs() == saved_player_pos );

        std::cout << "[SAVE_LOAD_BENCH] worldfactory_init_20w_ms=" << std::fixed
                  << std::setprecision( 2 ) << wf_init_ms
                  << " g_setup_cold_ms=" << setup_cold_ms
                  << " g_setup_same_world_ms=" << setup_same_world_ms
                  << " post_setup_g_load_ms=" << post_setup_load_ms
                  << " main_menu_total_reload_ms=" << ( setup_same_world_ms + post_setup_load_ms )
                  << std::endl;
    }
}

} // namespace

TEST_CASE( "save_load_extreme_perf_profile", "[.][perf][save_load_bench]" )
{
    run_heavy_save_load_bench( false );
    run_heavy_save_load_bench( true );
}
