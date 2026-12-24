#include <bitset>
#include "domains/map/lightmap.h"
#include <array>
#include <functional>
#include <future>
#include <map>
#include <optional>
#include <cstddef>
#include <filesystem>
#include <fstream>
#include <memory>
#include <sstream>
#include <string>
#include <system_error>
#include <vector>

#include "avatar.h"
#include "domains/systems/cached_options.h"
#include "domains/systems/calendar.h"
#include "cata_catch.h"
#include "domains/systems/cata_path.h"
#include "domains/systems/cata_scope_helpers.h"
#include "domains/systems/coordinates.h"
#include "legacy_frontends/curses/cursesdef.h"
#include "domains/systems/enums.h"
#include "game.h"
#include "domains/systems/json.h"
#include "legacy_frontends/map_draw_ui.h"
#include "domains/map/level_cache.h"
#include "domains/systems/lru_cache.h"
#include "domains/map/map.h"
#include "domains/map/map_helpers.h"
#include "map_helpers_tests.h"
#include "domains/map/map_memory.h"
#include "domains/map/map_scale_constants.h"
#include "domains/map/mapdata.h"
#include "domains/systems/mdarray.h"
#include "domains/systems/memory_fast.h"
#include "options_helpers.h"
#include "domains/systems/path_info.h"
#include "player_helpers.h"
#include "domains/map/point.h"
#include "domains/systems/type_id.h"
#include "legacy_frontends/uistate.h"
#include "domains/worldgen/weather_type.h"
#include "legacy_frontends/legacy_world_globals.h"
#include "domains/game/worldfactory.h"
#include "domains/systems/zzip_stack.h"
#include "domains/character/char_movement_ops.h"
#include "domains/character/player_session_state.h"
#include "domains/map/map_vision_ops.h"
#include "domains/map/map_world_ops.h"

#if defined(TILES) || defined(HEADLESS)
    #include "legacy_frontends/curses/cursesdef.h"
#endif

static constexpr tripoint_abs_ms p1{ -SEEX - 2, -SEEY - 3, -1 };
static constexpr tripoint_abs_ms p2{ 5, 7, -1 };
static constexpr tripoint_abs_ms p3{ SEEX * 2 + 5, SEEY + 7, -1 };
static constexpr tripoint_abs_ms p4{ SEEX * 3 + 2, SEEY * 7 + 1, -1 };

static const efftype_id effect_blind( "blind" );

static const furn_str_id furn_f_chair( "f_chair" );

static const ter_str_id ter_t_floor( "t_floor" );
static const ter_str_id ter_t_grass( "t_grass" );
static const ter_str_id ter_t_utility_light( "t_utility_light" );
static const ter_str_id ter_t_wall( "t_wall" );

// Disk-backed fixtures must opt out of test_mode's memory IO bypass.
static void with_map_memory_world( bool compressed, const std::function<void()> &run )
{
    REQUIRE( world_generator->current_world != nullptr );
    WORLD *const previous_world = world_generator->current_world;
    WORLD world;
    world.WORLD_OPTIONS = previous_world->WORLD_OPTIONS;
    std::filesystem::path directory;
    for( int i = 0; i < 100; ++i ) {
        world.world_name = previous_world->world_name + " memory IO " + std::to_string( i );
        std::error_code error;
        const std::filesystem::path candidate = world.folder_path().get_unrelative_path();
        if( std::filesystem::create_directory( candidate, error ) ) {
            directory = candidate;
            break;
        }
        REQUIRE( ( !error || error == std::errc::file_exists ) );
    }
    REQUIRE_FALSE( directory.empty() );
    on_out_of_scope cleanup( [&]() {
        world_generator->set_active_world( previous_world );
        std::error_code error;
        std::filesystem::remove_all( directory, error );
    } );
    restore_on_out_of_scope restore_test_mode( test_mode );
    test_mode = false;
    world_generator->set_active_world( &world );
    if( compressed ) {
        std::ofstream dictionary( directory / std::filesystem::u8path( "mmr.dict" ) );
        dictionary << "map memory region dictionary";
        REQUIRE( dictionary.good() );
    }
    REQUIRE( world.has_compression_enabled() == compressed );
    run();
}

TEST_CASE( "map_memory_disk_reads_preserve_regions_and_observe_later_saves",
           "[map_memory][save][regression]" )
{
    const bool compressed = GENERATE( false, true );
    CAPTURE( compressed );
    with_map_memory_world( compressed, []() {
        const tripoint_abs_ms negative( -100, -101, -1 );
        const tripoint_abs_ms positive( 100, 101, -1 );
        const tripoint_abs_ms upper( 100, 101, 1 );
        const tripoint_abs_ms missing( 500, 500, -1 );
        map_memory writer;
        writer.prepare_region( negative, positive, &g->runtime() );
        writer.set_tile_terrain( negative, "t_floor", 2, 3 );
        writer.set_tile_decoration( negative, "f_chair", 1, 2 );
        writer.set_tile_symbol( negative, U'\u03bb' );
        writer.set_tile_terrain( positive, "t_grass", 3, 1 );
        writer.set_tile_symbol( positive, U'+' );
        writer.prepare_region( upper, upper, &g->runtime() );
        writer.set_tile_symbol( upper, U'^' );
        REQUIRE( writer.save( positive, &g->runtime() ) );

        map_memory reader;
        reader.load( positive, &g->runtime() );
        REQUIRE( reader.prepare_region( negative, positive, &g->runtime() ) );
        CHECK( reader.get_tile( negative ).get_ter_id() == "t_floor" );
        CHECK( reader.get_tile( negative ).get_ter_subtile() == 2 );
        CHECK( reader.get_tile( negative ).get_ter_rotation() == 3 );
        CHECK( reader.get_tile( negative ).get_dec_id() == "f_chair" );
        CHECK( reader.get_tile( negative ).get_dec_subtile() == 1 );
        CHECK( reader.get_tile( negative ).get_dec_rotation() == 2 );
        CHECK( reader.get_tile( negative ).symbol == U'\u03bb' );
        CHECK( reader.get_tile( positive ).symbol == U'+' );
        CHECK_FALSE( reader.prepare_region( negative, positive, &g->runtime() ) );
        CHECK( reader.prepare_region( upper, upper, &g->runtime() ) );
        CHECK( reader.get_tile( upper ).symbol == U'^' );
        CHECK( reader.prepare_region( missing, missing, &g->runtime() ) );
        CHECK( reader.get_tile( missing ) == memorized_tile{} );
        reader.set_tile_symbol( missing, U'?' );
        REQUIRE( reader.save( missing, &g->runtime() ) );

        // The same object must reopen the archive after clear/save. Holding a
        // mapped reader across calls would hide rewritten archive contents.
        reader.clear();
        reader.prepare_region( positive, positive, &g->runtime() );
        CHECK( reader.get_tile( positive ).symbol == U'+' );
        reader.set_tile_symbol( positive, U'!' );
        REQUIRE( reader.save( positive, &g->runtime() ) );
        reader.clear();
        reader.load( positive, &g->runtime() );
        reader.prepare_region( positive, positive, &g->runtime() );
        CHECK( reader.get_tile( positive ).symbol == U'!' );
        reader.prepare_region( missing, missing, &g->runtime() );
        CHECK( reader.get_tile( missing ).symbol == U'?' );
    } );
}

TEST_CASE( "map_memory_releases_clean_regions_but_keeps_unsaved_tiles", "[map_memory][memory]" )
{
    with_map_memory_world( false, []() {
        map_memory memory;
        const tripoint_abs_ms origin( 0, 0, 0 );
        memory.prepare_region( origin, origin, &g->runtime() );
        memory.set_tile_symbol( origin, U'!' );
        const std::size_t initial = memory.submap_count();
        for( int step = 1; step <= 12; ++step ) {
            const tripoint_abs_ms far( step * 1000, step * 1000, 0 );
            memory.prepare_region( far, far, &g->runtime() );
            CHECK( memory.submap_count() <= initial * 3 );
        }
        memory.prepare_region( origin, origin, &g->runtime() );
        CHECK( memory.get_tile( origin ).symbol == U'!' );
        REQUIRE( memory.save( origin, &g->runtime() ) );
        const tripoint_abs_ms far( 12000, 12000, 0 );
        memory.prepare_region( far, far, &g->runtime() );
        CHECK( memory.submap_count() <= initial );
        memory.prepare_region( origin, origin, &g->runtime() );
        CHECK( memory.get_tile( origin ).symbol == U'!' );
        memory.prepare_region( origin - point( 600, 600 ), origin + point( 600, 600 ), &g->runtime() );
        const std::size_t expanded = memory.submap_count();
        memory.prepare_region( origin, origin, &g->runtime() );
        CHECK( memory.submap_count() < expanded );
        CHECK( memory.get_tile( origin ).symbol == U'!' );
    } );
}

TEST_CASE( "guest_map_memory_is_private_to_the_selected_store",
           "[map_memory][save][multiplayer][regression]" )
{
    with_map_memory_world( true, []() {
        const auto root = world_generator->current_world->folder_path() / "guest-memory";
        const auto first = root / "first";
        const auto second = root / "second";
        const tripoint_abs_ms tile( 120, 120, 0 );
        map_memory memory;

        memory.set_private_store( first );
        memory.prepare_region( tile, tile, &g->runtime() );
        memory.set_tile_terrain( tile, "t_floor", 0, 0 );
        REQUIRE( memory.save( tile, &g->runtime() ) );

        memory.set_private_store( second );
        memory.prepare_region( tile, tile, &g->runtime() );
        CHECK( memory.get_tile( tile ).get_ter_id().empty() );
        memory.set_tile_terrain( tile, "t_wall", 0, 0 );
        REQUIRE( memory.save( tile, &g->runtime() ) );

        memory.set_private_store( first );
        memory.prepare_region( tile, tile, &g->runtime() );
        CHECK( memory.get_tile( tile ).get_ter_id() == "t_floor" );
        memory.set_private_store( std::nullopt );
        memory.prepare_region( tile, tile, &g->runtime() );
        CHECK( memory.get_tile( tile ).get_ter_id().empty() );
    } );
}

BENCHMARK_TEST_CASE( "map_memory_first_exploration_compressed_archive",
                     "[map_memory][save][exploration]" )
{
    with_map_memory_world( true, []() {
        constexpr int archive_regions = 4096;
        const std::filesystem::path source =
            ( PATH_INFO::world_base_save_path() / "memory-source" ).get_unrelative_path();
        REQUIRE( std::filesystem::create_directory( source ) );
        mm_region region;
        for( size_t y = 0; y < MM_REG_SIZE; ++y ) {
            for( size_t x = 0; x < MM_REG_SIZE; ++x ) {
                region.submaps[x][y] = make_shared_fast<mm_submap>();
            }
        }
        std::ostringstream output;
        JsonOut json( output );
        region.serialize( json );
        const std::string empty_region = output.str();
        for( int i = 0; i < archive_regions; ++i ) {
            std::ofstream file( source / std::filesystem::u8path( std::to_string( i + 100 ) + ".0.0.mmr" ) );
            file << empty_region;
            REQUIRE( file.good() );
        }
        const std::filesystem::path archive =
            ( PATH_INFO::current_dimension_player_save_path() + ".mm1" ).get_unrelative_path();
        const std::filesystem::path dictionary =
            ( PATH_INFO::world_base_save_path() / "mmr.dict" ).get_unrelative_path();
        {
            const std::shared_ptr<zzip_stack> packed = zzip_stack::create_from_folder(
                        archive, source, dictionary );
            REQUIRE( packed != nullptr );
            REQUIRE( packed->get_entries().size() == archive_regions );
        }
        const tripoint_abs_ms center( 0, 0, 0 );
        map_memory memory;
        BENCHMARK( "prepare new 120x120 viewport beside 4096 saved regions" ) {
            memory.clear();
            memory.prepare_region( center - point( 60, 60 ), center + point( 60, 60 ), &g->runtime() );
            return memory.get_tile( center ).symbol;
        };
        BENCHMARK( "load new 24x24 submaps beside 4096 saved regions" ) {
            memory.clear();
            memory.load( center, &g->runtime() );
        };
    } );
}

TEST_CASE( "map_memory_keeps_region", "[map_memory]" )
{
    map_memory memory;
    CHECK( memory.prepare_region( p1, p2, nullptr ) );
    CHECK( !memory.prepare_region( p1, p2, nullptr ) );
    CHECK( !memory.prepare_region( p1 + tripoint::east, p2 + tripoint::east, nullptr ) );
    CHECK( memory.prepare_region( p2, p3, nullptr ) );
    CHECK( memory.prepare_region( p1, p3, nullptr ) );
    CHECK( !memory.prepare_region( p1, p3, nullptr ) );
    CHECK( !memory.prepare_region( p2, p3, nullptr ) );
    CHECK( memory.prepare_region( p1, p4, nullptr ) );
    CHECK( !memory.prepare_region( p2, p3, nullptr ) );
    CHECK( memory.prepare_region(
               tripoint_abs_ms( p2.xy(), -p2.z() ),
               tripoint_abs_ms( p3.xy(), -p3.z() ),
               nullptr
           ) );
}

TEST_CASE( "map_memory_defaults", "[map_memory]" )
{
    map_memory memory;
    memory.prepare_region( p1, p2, nullptr );
    CHECK( memory.get_tile( p1 ).symbol == 0 );
    memorized_tile default_tile = memory.get_tile( p1 );
    CHECK( default_tile.symbol == 0 );
    CHECK( default_tile.get_ter_id().empty() );
    CHECK( default_tile.get_ter_subtile() == 0 );
    CHECK( default_tile.get_ter_rotation() == 0 );
    CHECK( default_tile.get_dec_id().empty() );
    CHECK( default_tile.get_dec_subtile() == 0 );
    CHECK( default_tile.get_dec_rotation() == 0 );
}

TEST_CASE( "map_memory_rejects_outside_writes_without_cross_map_leaks", "[map_memory]" )
{
    map_memory first;
    map_memory second;
    REQUIRE( first.prepare_region( p1, p2, nullptr ) );
    REQUIRE( second.prepare_region( p1, p2, nullptr ) );
    first.set_tile_symbol( p2, U'A' );
    second.set_tile_symbol( p2, U'B' );

    // These share local tile coordinates with p2, making contamination of the
    // former process-wide writable fallback observable in another memory map.
    const std::array<tripoint_abs_ms, 6> outside = {{
            p2 + point( -SEEX * 20, 0 ), p2 + point( 0, SEEY * 20 ),
            tripoint_abs_ms( p2.xy(), -OVERMAP_DEPTH - 1 ),
            tripoint_abs_ms( p2.xy(), OVERMAP_HEIGHT + 1 ),
            tripoint_abs_ms( -SEEX * 3 + 5, p2.y(), p2.z() ),
            tripoint_abs_ms( p2.x(), -SEEY * 3 + 7, p2.z() )
        }
    };
    for( const tripoint_abs_ms &pos : outside ) {
        INFO( pos );
        first.set_tile_symbol( pos, U'X' );
        first.set_tile_terrain( pos, "t_floor", 3, 2 );
        first.set_tile_decoration( pos, "f_chair", 4, 1 );
        CHECK( first.get_tile( pos ) == mm_submap::default_tile );
        CHECK( second.get_tile( pos ) == mm_submap::default_tile );
        first.clear_tile_decoration( pos );
        CHECK( first.get_tile( pos ) == mm_submap::default_tile );
    }
    CHECK( first.get_tile( p2 ).symbol == U'A' );
    CHECK( second.get_tile( p2 ).symbol == U'B' );
    first.clear();
    CHECK( first.get_tile( p2 ) == mm_submap::default_tile );
    first.set_tile_symbol( p2, U'X' );
    CHECK( first.get_tile( p2 ) == mm_submap::default_tile );
    CHECK( second.get_tile( p2 ).symbol == U'B' );
}

TEST_CASE( "map_memory_indexed_levels_preserve_region_and_reload_bounds", "[map_memory]" )
{
    map_memory memory;
    const tripoint_abs_ms center( -5, -7, 0 );
    REQUIRE( memory.prepare_region( center, center, nullptr ) );
    const map_memory &view = memory;
    for( int z = -OVERMAP_DEPTH; z <= OVERMAP_HEIGHT; ++z ) {
        const tripoint_abs_ms pos( center.xy(), z );
        memory.set_tile_symbol( pos, U'a' + z + OVERMAP_DEPTH );
        CHECK( view.get_tile( pos ).symbol == U'a' + z + OVERMAP_DEPTH );
    }

    const tripoint_abs_ms upper( center.xy(), OVERMAP_HEIGHT );
    REQUIRE( memory.prepare_region( upper, upper, nullptr ) );
    CHECK( view.get_tile( center ).symbol == U'a' + OVERMAP_DEPTH );
    CHECK( view.get_tile( tripoint_abs_ms( center.xy(), -OVERMAP_DEPTH ) ) ==
           mm_submap::default_tile );
    memory.set_tile_symbol( tripoint_abs_ms( center.xy(), -OVERMAP_DEPTH ), U'X' );
    REQUIRE( memory.prepare_region( center, center, nullptr ) );
    // A query outside the previous view never changes the durable submap.
    CHECK( view.get_tile( tripoint_abs_ms( center.xy(), -OVERMAP_DEPTH ) ).symbol == U'a' );
    const tripoint_abs_ms distant = center + point( SEEX * 30, SEEY * 30 );
    REQUIRE( memory.prepare_region( distant, distant, nullptr ) );
    CHECK( view.get_tile( center ) == mm_submap::default_tile );
    REQUIRE( memory.prepare_region( center, center, nullptr ) );
    CHECK( view.get_tile( center ).symbol == U'a' + OVERMAP_DEPTH );
}

TEST_CASE( "map_memory_published_region_supports_independent_const_queries", "[map_memory]" )
{
    map_memory memory;
    REQUIRE( memory.prepare_region( p1, p2, nullptr ) );
    memory.set_tile_symbol( p2, U'Q' );
    const map_memory &view = memory;
    const auto query = [&view]() {
        unsigned sum = 0;
        for( int i = 0; i < 1000; ++i ) {
            sum += view.get_tile( p2 ).symbol;
            sum += view.get_tile( tripoint_abs_ms( p2.xy(), OVERMAP_HEIGHT + 1 ) ).symbol;
            sum += view.get_tile( p2 + point( SEEX * 20, 0 ) ).symbol;
        }
        return sum;
    };
    auto first = std::async( std::launch::async, query );
    auto second = std::async( std::launch::async, query );
    CHECK( first.get() == 1000 * U'Q' );
    CHECK( second.get() == 1000 * U'Q' );
    CHECK( view.get_tile( p2 ).symbol == U'Q' );
}

TEST_CASE( "map_memory_region_presence", "[map_memory]" )
{
    map_memory memory;
    CHECK_FALSE( memory.has_memory_in_region( p1, p2 ) );
    memory.prepare_region( p1, p2, nullptr );
    CHECK_FALSE( memory.has_memory_in_region( p1, p2 ) );

    memory.set_tile_symbol( p2, 1 );
    CHECK( memory.has_memory_in_region( p2, p2 ) );
    CHECK( memory.has_memory_in_region( p1, p2 ) );
    CHECK_FALSE( memory.has_memory_in_region( p1, p1 ) );
    CHECK_FALSE( memory.has_memory_in_region( tripoint_abs_ms( p2.xy(), p2.z() + 1 ),
                 tripoint_abs_ms( p2.xy(), p2.z() + 1 ) ) );
}

TEST_CASE( "map_memory_remembers", "[map_memory]" )
{
    map_memory memory;
    memory.prepare_region( p1, p2, nullptr );
    memory.set_tile_symbol( p1, 1 );
    memory.set_tile_symbol( p2, 2 );
    CHECK( memory.get_tile( p1 ).symbol == 1 );
    CHECK( memory.get_tile( p2 ).symbol == 2 );

    const memorized_tile &mt = memory.get_tile( p2 );

    memory.set_tile_decoration( p2, "foo", 42, 3 );
    CHECK( mt.get_dec_id() == "foo" );
    CHECK( mt.get_dec_subtile() == 42 );
    CHECK( mt.get_dec_rotation() == 3 );
    CHECK( mt.get_ter_id().empty() );
    CHECK( mt.get_ter_subtile() == 0 );
    CHECK( mt.get_ter_rotation() == 0 );

    memory.set_tile_terrain( p2, "t_foo", 43, 2 );
    CHECK( mt.get_dec_id() == "foo" );
    CHECK( mt.get_dec_subtile() == 42 );
    CHECK( mt.get_dec_rotation() == 3 );
    CHECK( mt.get_ter_id() == "t_foo" );
    CHECK( mt.get_ter_subtile() == 43 );
    CHECK( mt.get_ter_rotation() == 2 );

    memory.set_tile_decoration( p2, "bar", 44, 1 );
    CHECK( mt.get_dec_id() == "bar" );
    CHECK( mt.get_dec_subtile() == 44 );
    CHECK( mt.get_dec_rotation() == 1 );
    CHECK( mt.get_ter_id() == "t_foo" );
    CHECK( mt.get_ter_subtile() == 43 );
    CHECK( mt.get_ter_rotation() == 2 );
}

TEST_CASE( "map_memory_overwrites", "[map_memory]" )
{
    map_memory memory;
    memory.prepare_region( p1, p2, nullptr );
    memory.set_tile_symbol( p1, 1 );
    memory.set_tile_symbol( p2, 2 );
    memory.set_tile_symbol( p2, 3 );
    CHECK( memory.get_tile( p1 ).symbol == 1 );
    CHECK( memory.get_tile( p2 ).symbol == 3 );
}

TEST_CASE( "map_memory_forgets", "[map_memory]" )
{
    map_memory memory;
    memory.prepare_region( p1, p2, nullptr );
    memory.set_tile_decoration( p1, "vp_foo", 42, 3 );
    memory.set_tile_terrain( p1, "t_foo", 43, 2 );
    const memorized_tile &mt = memory.get_tile( p1 );
    CHECK( mt.symbol == 0 );
    CHECK( mt.get_ter_id() == "t_foo" );
    CHECK( mt.get_ter_subtile() == 43 );
    CHECK( mt.get_ter_rotation() == 2 );
    CHECK( mt.get_dec_id() == "vp_foo" );
    CHECK( mt.get_dec_subtile() == 42 );
    CHECK( mt.get_dec_rotation() == 3 );
    memory.set_tile_symbol( p1, 1 );
    CHECK( mt.symbol == 1 );
    memory.clear_tile_decoration( p1, /* prefix = */ "vp_" );
    CHECK( mt.symbol == 0 );
    CHECK( mt.get_ter_id() == "t_foo" );
    CHECK( mt.get_ter_subtile() == 43 );
    CHECK( mt.get_ter_rotation() == 2 );
    CHECK( mt.get_dec_id().empty() );
    CHECK( mt.get_dec_subtile() == 0 );
    CHECK( mt.get_dec_rotation() == 0 );
}

TEST_CASE( "map_memory_refreshes_visibility_after_avatar_moves", "[map_memory][vision]" )
{
    clear_map_without_vision();
    clear_avatar();
    scoped_weather_override weather_clear( WEATHER_CLEAR );
    calendar::turn = calendar::turn_zero;

    map &here = get_map();
    avatar &you = get_avatar();
    const tripoint_bub_ms start( 50, 50, 0 );
    const tripoint_bub_ms destination = start + tripoint::east * 20;

    g->place_player( start );
    // place_player() may shift the reality bubble, so convert the destination
    // only after the map has settled at the starting position.
    const tripoint_abs_ms destination_abs = here.get_abs( destination );
    ccb::domains::character::clear_map_memory( you );
    ccb::domains::character::recalc_sight_limits( you );
    REQUIRE( here.ter_set( destination, ter_t_floor ) );

    // Establish a valid visibility cache at the old position.  At midnight,
    // the destination is beyond the avatar's unaided vision.
    here.invalidate_map_cache( start.z() );
    ccb::domains::maps::build_map_cache( here,  start.z() );
    here.invalidate_visibility_cache();
    here.update_visibility_cache( start.z() );
    CHECK_FALSE( you.has_memory_at( destination_abs ) );

    // Vehicle movement and the last step of a turn can move the avatar without
    // rendering a frame.  update_map_memory must refresh visibility itself.
    you.setpos( here, destination, false );
    ccb::domains::maps::update_map_memory( here,  you );

    CHECK( ccb::domains::character::get_memorized_tile( you,
            destination_abs ).get_ter_id() == ter_t_floor.str() );
}

TEST_CASE( "map_memory_refreshes_visibility_after_transparency_changes", "[map_memory][vision]" )
{
    clear_map_without_vision();
    clear_avatar();
    scoped_weather_override weather_clear( WEATHER_CLEAR );
    calendar::turn = calendar::turn_zero + 12_hours;

    map &here = get_map();
    avatar &you = get_avatar();
    const tripoint_bub_ms requested_start( 50, 50, 0 );

    g->place_player( requested_start );
    const tripoint_bub_ms start = you.pos_bub( here );
    const tripoint_bub_ms blocker = start + tripoint::east;
    const tripoint_bub_ms target = start + tripoint::east * 10;
    const tripoint_abs_ms target_abs = here.get_abs( target );
    ccb::domains::character::clear_map_memory( you );
    g->reset_light_level();
    ccb::domains::character::recalc_sight_limits( you );
    REQUIRE( here.ter_set( blocker, ter_t_wall ) );
    REQUIRE( here.ter_set( target, ter_t_floor ) );

    here.invalidate_map_cache( start.z() );
    ccb::domains::maps::build_map_cache( here,  start.z() );
    here.invalidate_visibility_cache();
    here.update_visibility_cache( start.z() );

    const auto target_is_clear = [&]() {
        const level_cache &cache = here.access_cache( target.z() );
        return ccb::domains::maps::get_visibility( here,  cache.visibility_cache[target.x()][target.y()],
                here.get_visibility_variables_cache() ) == visibility_type::CLEAR;
    };

    REQUIRE_FALSE( target_is_clear() );
    CHECK_FALSE( you.has_memory_at( target_abs ) );

    // Opening a door or curtains changes transparency without moving the
    // avatar.  The derived visibility cache must be refreshed before map
    // memory is recorded at the end of the action.
    REQUIRE( here.ter_set( blocker, ter_t_floor ) );
    ccb::domains::maps::update_map_memory( here,  you );

    CHECK( target_is_clear() );
    CHECK( ccb::domains::character::get_memorized_tile( you,
            target_abs ).get_ter_id() == ter_t_floor.str() );
}

TEST_CASE( "map_memory_refreshes_visibility_dependencies", "[map_memory][vision]" )
{
    clear_avatar();
    clear_map();
    scoped_weather_override weather_clear( WEATHER_CLEAR );
    avatar &you = get_avatar();
    map &here = get_map();
    const tripoint_bub_ms original_position = you.pos_bub( here );
    const time_point original_time = calendar::turn;
    on_out_of_scope restore_player( [&]() {
        you.remove_effect( effect_blind );
        ccb::domains::character::recalc_sight_limits( you );
        you.setpos( here, original_position );
        set_time( original_time );
    } );
    set_time( calendar::turn_zero + 12_hours );
    you.setpos( here, tripoint_bub_ms( 60, 60, 0 ) );
    const tripoint_bub_ms target( 64, 60, 0 );
    const tripoint_abs_ms target_abs = here.get_abs( target );
    here.ter_set( target, ter_t_floor );
    const auto target_is_clear = [&]() {
        return ccb::domains::maps::get_visibility( here,
                here.get_cache_ref( 0 ).visibility_cache[target.x()][target.y()],
                here.get_visibility_variables_cache() ) == visibility_type::CLEAR;
    };

    SECTION( "loss and recovery of sight without movement" ) {
        ccb::domains::maps::update_map_memory( here,  you );
        REQUIRE( target_is_clear() );
        ccb::domains::character::clear_map_memory( you );
        you.add_effect( effect_blind, 1_turns );
        ccb::domains::character::recalc_sight_limits( you );
        ccb::domains::maps::update_map_memory( here,  you );
        CHECK_FALSE( target_is_clear() );
        CHECK_FALSE( you.has_memory_at( target_abs ) );
        you.remove_effect( effect_blind );
        ccb::domains::character::recalc_sight_limits( you );
        ccb::domains::maps::update_map_memory( here,  you );
        CHECK( target_is_clear() );
        CHECK( ccb::domains::character::get_memorized_tile( you,
                target_abs ).get_ter_id() == ter_t_floor.str() );
    }
    SECTION( "light source changes without movement" ) {
        set_time( calendar::turn_zero );
        ccb::domains::maps::update_map_memory( here,  you );
        REQUIRE_FALSE( target_is_clear() );
        ccb::domains::character::clear_map_memory( you );
        here.ter_set( target, ter_t_utility_light );
        ccb::domains::maps::update_map_memory( here,  you );
        CHECK( target_is_clear() );
        CHECK( ccb::domains::character::get_memorized_tile( you,
                target_abs ).get_ter_id() == "t_utility_light" );
        here.ter_set( target, ter_t_floor );
        ccb::domains::maps::update_map_memory( here,  you );
        CHECK_FALSE( target_is_clear() );
        CHECK( ccb::domains::character::get_memorized_tile( you,
                target_abs ).get_ter_id() == "t_utility_light" );
    }
    SECTION( "natural light classification changes without an explicit map invalidation" ) {
        ccb::domains::maps::update_map_memory( here,  you );
        const int daylight = here.get_visibility_variables_cache().g_light_level;
        calendar::turn = calendar::turn_zero;
        g->reset_light_level();
        REQUIRE( static_cast<int>( g->light_level( 0 ) ) != daylight );
        ccb::domains::maps::update_map_memory( here,  you );
        CHECK( here.get_visibility_variables_cache().g_light_level ==
               static_cast<int>( g->light_level( 0 ) ) );
    }
    SECTION( "clairvoyant field changes behind a wall" ) {
        for( int y = 0; y < MAPSIZE_Y; ++y ) {
            here.ter_set( tripoint_bub_ms( 61, y, 0 ), ter_t_wall );
        }
        ccb::domains::maps::update_map_memory( here,  you );
        REQUIRE_FALSE( target_is_clear() );
        ccb::domains::character::clear_map_memory( you );
        const field_type_id clairvoyant( "fd_clairvoyant" );
        REQUIRE( here.add_field( target, clairvoyant, 1 ) );
        ccb::domains::maps::update_map_memory( here,  you );
        CHECK( target_is_clear() );
        CHECK( ccb::domains::character::get_memorized_tile( you,
                target_abs ).get_ter_id() == ter_t_floor.str() );
        here.delete_field( target, clairvoyant );
        ccb::domains::maps::update_map_memory( here,  you );
        CHECK_FALSE( target_is_clear() );
    }
}

TEST_CASE( "map_memory_preserves_clean_terrain_and_refreshes_connections", "[map_memory][vision]" )
{
    clear_avatar();
    clear_map();
    scoped_weather_override weather_clear( WEATHER_CLEAR );
    avatar &you = get_avatar();
    map &here = get_map();
    const tripoint_bub_ms original_position = you.pos_bub( here );
    const time_point original_time = calendar::turn;
    on_out_of_scope restore_player( [&]() {
        you.setpos( here, original_position );
        set_time( original_time );
    } );
    set_time( calendar::turn_zero + 12_hours );
    you.setpos( here, tripoint_bub_ms( 60, 60, 0 ) );
    const tripoint_bub_ms target( 64, 60, 0 );
    const tripoint_abs_ms target_abs = here.get_abs( target );
    ccb::domains::character::clear_map_memory( you );

    SECTION( "clean non-connecting memory is retained and real changes are recorded" ) {
        REQUIRE( ter_t_grass->connect_to_groups.none() );
        // Ensure fresh memory even if a preceding test already left grass here.
        REQUIRE( here.ter_set( target, ter_t_wall ) );
        REQUIRE( here.ter_set( target, ter_t_grass ) );
        REQUIRE( ccb::domains::maps::memory_cache_ter_is_dirty( here,  target ) );
        ccb::domains::maps::update_map_memory( here,  you );
        const memorized_tile before = ccb::domains::character::get_memorized_tile( you, target_abs );
        REQUIRE( before.get_ter_id() == ter_t_grass.str() );
        REQUIRE_FALSE( ccb::domains::maps::memory_cache_ter_is_dirty( here,  target ) );
        ccb::domains::maps::update_map_memory( here,  you );
        const memorized_tile &after = ccb::domains::character::get_memorized_tile( you, target_abs );
        CHECK( after.get_ter_id() == before.get_ter_id() );
        CHECK( after.get_ter_subtile() == before.get_ter_subtile() );
        CHECK( after.get_ter_rotation() == before.get_ter_rotation() );
        CHECK( after.symbol == before.symbol );
        here.ter_set( target, ter_t_floor );
        ccb::domains::maps::update_map_memory( here,  you );
        CHECK( ccb::domains::character::get_memorized_tile( you,
                target_abs ).get_ter_id() == ter_t_floor.str() );
    }

    SECTION( "clean connecting terrain follows neighbour changes without a frame" ) {
        REQUIRE( ter_t_wall->connect_to_groups.any() );
        here.ter_set( target, ter_t_wall );
        ccb::domains::maps::update_map_memory( here,  you );
        const memorized_tile before = ccb::domains::character::get_memorized_tile( you, target_abs );
        REQUIRE( before.get_ter_id() == ter_t_wall.str() );
        REQUIRE_FALSE( ccb::domains::maps::memory_cache_ter_is_dirty( here,  target ) );
        const tripoint_bub_ms neighbour = target + tripoint::south;
        here.ter_set( neighbour, ter_t_wall );
        REQUIRE_FALSE( ccb::domains::maps::memory_cache_ter_is_dirty( here,  target ) );
        ccb::domains::maps::update_map_memory( here,  you );
        int subtile = 0;
        int rotation = 0;
        ccb::domains::maps::get_connect_values( target, subtile, rotation,
                                                ter_t_wall->connect_to_groups, ter_t_wall->rotate_to_groups, {} );
        const memorized_tile &connected = ccb::domains::character::get_memorized_tile( you, target_abs );
        CHECK( connected.get_ter_subtile() == subtile );
        CHECK( connected.get_ter_rotation() == rotation );
        CHECK( connected.get_ter_subtile() != before.get_ter_subtile() );
        here.ter_set( neighbour, ter_t_grass );
        ccb::domains::maps::update_map_memory( here,  you );
        CHECK( ccb::domains::character::get_memorized_tile( you,
                target_abs ).get_ter_subtile() == before.get_ter_subtile() );
        CHECK( ccb::domains::character::get_memorized_tile( you,
                target_abs ).get_ter_rotation() == before.get_ter_rotation() );
    }
}

BENCHMARK_TEST_CASE( "unchanged_map_memory_refresh", "[map_memory][vision][map_cache]" )
{
    clear_avatar();
    clear_map();
    scoped_weather_override weather_clear( WEATHER_CLEAR );
    avatar &you = get_avatar();
    map &here = get_map();
    const tripoint_bub_ms original_position = you.pos_bub( here );
    const time_point original_time = calendar::turn;
    on_out_of_scope restore_player( [&]() {
        you.setpos( here, original_position );
        set_time( original_time );
    } );
    set_time( calendar::turn_zero + 12_hours );
    you.setpos( here, tripoint_bub_ms( 60, 60, 0 ) );
    ccb::domains::character::clear_map_memory( you );
    ccb::domains::maps::update_map_memory( here,  you );
    BENCHMARK( "unchanged daytime map memory update" ) {
        ccb::domains::maps::update_map_memory( here,  you );
    };
}

TEST_CASE( "ascii_map_memory_survives_simulation_and_decoration_updates",
           "[map_memory][vision][ascii_regression]" )
{
#if defined(TILES)
    restore_on_out_of_scope restore_use_tiles( use_tiles );
    use_tiles = false;
#endif
    restore_on_out_of_scope restore_turn( calendar::turn );
    clear_map_without_vision();
    clear_avatar();
    calendar::turn = calendar::turn_zero;
    scoped_weather_override weather_clear( WEATHER_CLEAR );

    map &here = get_map();
    avatar &you = get_avatar();
    g->place_player( tripoint_bub_ms( 50, 50, 0 ) );
    const tripoint_bub_ms p = you.pos_bub( here );
    const tripoint_abs_ms abs_p = here.get_abs( p );
    ccb::domains::character::clear_map_memory( you );
    g->reset_light_level();
    ccb::domains::character::recalc_sight_limits( you );

    // Make both caches dirty through real terrain mutations.  Grass is
    // deliberately non-connecting, so an orientation pass will not re-dirty it.
    REQUIRE( here.ter_set( p, ter_t_wall ) );
    REQUIRE( here.ter_set( p, ter_t_grass ) );
    REQUIRE( ter_t_grass->connect_to_groups.none() );
    REQUIRE( ccb::domains::maps::memory_cache_ter_is_dirty( here,  p ) );
    REQUIRE( ccb::domains::maps::memory_cache_dec_is_dirty( here,  p ) );
    const char32_t grass_symbol = ter_t_grass->symbol( calendar::turn );
    REQUIRE( grass_symbol != 0 );
    const char32_t chair_symbol = furn_f_chair->symbol( calendar::turn );
    REQUIRE( grass_symbol != chair_symbol );

    ccb::domains::character::prepare_map_memory_region( you, abs_p, abs_p );
    const auto check_grass_memory = [&]() {
        CHECK( ccb::domains::character::get_memorized_tile( you,
                abs_p ).get_ter_id() == ter_t_grass.str() );
        CHECK( ccb::domains::character::get_memorized_tile( you, abs_p ).symbol == grass_symbol );
    };

    SECTION( "visible_grass_is_recorded_without_any_render" ) {
        REQUIRE( ccb::domains::character::get_memorized_tile( you, abs_p ).symbol == 0 );
        ccb::domains::maps::update_map_memory( here,  you );
        check_grass_memory();

        // Moving away without any intervening render must not lose the only
        // opportunity to record the glyph.  Midnight keeps the old position
        // beyond the avatar's sight, matching a skipped or intermediate frame.
        you.setpos( here, p + tripoint::east * 20, false );
        ccb::domains::maps::update_map_memory( here,  you );
        const level_cache &cache = here.access_cache( p.z() );
        REQUIRE( ccb::domains::maps::get_visibility( here,  cache.visibility_cache[p.x()][p.y()],
                 here.get_visibility_variables_cache() ) != visibility_type::CLEAR );
        check_grass_memory();
    }

    SECTION( "mid_step_memorizes_before_the_next_input_frame" ) {
        restore_on_out_of_scope restore_screenshot( g->queue_screenshot );
        restore_on_out_of_scope restore_menu( uistate.open_menu );
        uistate.open_menu.reset();
        const bool screenshot_pending = GENERATE( false, true );
        const bool animations_enabled = GENERATE( false, true );
        override_option animation_option( "ANIMATIONS", animations_enabled ? "true" : "false" );
        g->queue_screenshot = screenshot_pending;
        INFO( "immediate screenshot frame: " << screenshot_pending );
        INFO( "input animations enabled: " << animations_enabled );
        REQUIRE_FALSE( you.has_destination() );
        REQUIRE_FALSE( ccb::domains::character::has_destination_activity( you ) );

        tripoint_bub_ms last_memorized_pos = p - tripoint::east;
        REQUIRE( ccb::domains::character::get_memorized_tile( you, abs_p ).symbol == 0 );
        g->render_mid_step( you, here, last_memorized_pos );
        CHECK( last_memorized_pos == p );
        check_grass_memory();

        // No input or rendered frame may be required to retain the grass from
        // an intermediate step that is already hidden at the next position.
        you.setpos( here, p + tripoint::east * 20, false );
        g->render_mid_step( you, here, last_memorized_pos );
        CHECK( last_memorized_pos == you.pos_bub( here ) );
        const level_cache &cache = here.access_cache( p.z() );
        REQUIRE( ccb::domains::maps::get_visibility( here,  cache.visibility_cache[p.x()][p.y()],
                 here.get_visibility_variables_cache() ) != visibility_type::CLEAR );
        check_grass_memory();
    }

#if defined(TILES) || defined(HEADLESS)
    SECTION( "render_then_sim_then_render_keeps_newly_seen_grass" ) {
        // These test backends can create windows without a real terminal.
        const catacurses::window w = catacurses::newwin( 1, 1, point::zero );
        REQUIRE( static_cast<bool>( w ) );
        const auto memorize_ascii = [&]() {
            map_draw_ui::drawsq( here, w, p, drawsq_params().center( p ).memorize( true ).output( false ) );
        };
        const bool had_terrain_memory = GENERATE( false, true );
        INFO( "had terrain memory before drawing: " << had_terrain_memory );
        if( had_terrain_memory ) {
            ccb::domains::character::memorize_terrain( you, abs_p, ter_t_grass.str(), 0, 0 );
        }
        // An immediate screenshot or route frame can draw before map-memory maintenance.
        memorize_ascii();
        REQUIRE( ccb::domains::character::get_memorized_tile( you, abs_p ).symbol == grass_symbol );
        REQUIRE_FALSE( ccb::domains::maps::memory_cache_ter_is_dirty( here, p ) );
        REQUIRE( ccb::domains::maps::memory_cache_dec_is_dirty( here, p ) );

        INFO( "after first draw: symbol=" << static_cast<int>( ccb::domains::character::get_memorized_tile(
                    you, abs_p ).symbol )
              << " ter_dirty=" << ccb::domains::maps::memory_cache_ter_is_dirty( here, p )
              << " dec_dirty=" << ccb::domains::maps::memory_cache_dec_is_dirty( here, p ) );
        ccb::domains::maps::update_map_memory( here, you );
        INFO( "after simulation: symbol=" << static_cast<int>( ccb::domains::character::get_memorized_tile(
                    you, abs_p ).symbol )
              << " ter_dirty=" << ccb::domains::maps::memory_cache_ter_is_dirty( here, p )
              << " dec_dirty=" << ccb::domains::maps::memory_cache_dec_is_dirty( here, p ) );
        check_grass_memory();
        memorize_ascii();
        INFO( "after second draw: symbol=" << static_cast<int>( ccb::domains::character::get_memorized_tile(
                    you, abs_p ).symbol )
              << " ter_dirty=" << ccb::domains::maps::memory_cache_ter_is_dirty( here, p )
              << " dec_dirty=" << ccb::domains::maps::memory_cache_dec_is_dirty( here, p ) );
        check_grass_memory();
    }
#endif

    SECTION( "visible_grass_repairs_a_missing_symbol_with_clean_caches" ) {
        ccb::domains::maps::update_map_memory( here,  you );
        // Model the valid glyph and clean cache from an earlier saved view.
        ccb::domains::character::memorize_symbol( you, abs_p, grass_symbol );
        ccb::domains::maps::memory_cache_ter_set_dirty( here,  p, false );
        REQUIRE( ccb::domains::character::get_memorized_tile( you,
                 abs_p ).get_ter_id() == ter_t_grass.str() );
        REQUIRE_FALSE( ccb::domains::maps::memory_cache_ter_is_dirty( here,  p ) );
        REQUIRE_FALSE( ccb::domains::maps::memory_cache_dec_is_dirty( here,  p ) );
        // Model an existing saved grass entry whose ASCII glyph was lost.
        ccb::domains::character::memorize_symbol( you, abs_p, 0 );
        ccb::domains::maps::update_map_memory( here,  you );
        check_grass_memory();
    }

    SECTION( "furniture_addition_and_removal_refresh_the_composite_symbol" ) {
        // Establish valid memory on the unfixed implementation as well, so
        // this section isolates decoration invalidation from first visibility.
        ccb::domains::maps::update_map_memory( here,  you );
        // Model the valid glyph and clean cache from an earlier saved view.
        ccb::domains::character::memorize_symbol( you, abs_p, grass_symbol );
        ccb::domains::maps::memory_cache_ter_set_dirty( here,  p, false );
        REQUIRE( ccb::domains::character::get_memorized_tile( you, abs_p ).symbol == grass_symbol );
        REQUIRE_FALSE( ccb::domains::maps::memory_cache_ter_is_dirty( here,  p ) );
        REQUIRE_FALSE( ccb::domains::maps::memory_cache_dec_is_dirty( here,  p ) );

        REQUIRE( here.furn_set( p, furn_f_chair ) );
        REQUIRE( ccb::domains::maps::memory_cache_dec_is_dirty( here,  p ) );
        // The current implementation only dirties decorations for furn_set.
        ccb::domains::maps::update_map_memory( here,  you );
        CHECK( ccb::domains::character::get_memorized_tile( you,
                abs_p ).get_ter_id() == ter_t_grass.str() );
        CHECK( ccb::domains::character::get_memorized_tile( you,
                abs_p ).get_dec_id() == furn_f_chair.str() );
        CHECK( ccb::domains::character::get_memorized_tile( you, abs_p ).symbol == chair_symbol );

        REQUIRE( here.furn_set( p, furn_str_id::NULL_ID() ) );
        ccb::domains::maps::update_map_memory( here,  you );
        CHECK( ccb::domains::character::get_memorized_tile( you, abs_p ).get_dec_id().empty() );
        check_grass_memory();
    }
}

// TODO: map memory save / load

// The wrapper expands TEST_CASE from cata_catch.h; this file has the required suffix.
// NOLINTNEXTLINE(cata-test-filename)
BENCHMARK_TEST_CASE( "lru_cache_benchmark", "[map_memory]" )
{
    constexpr int max_size = 1000000;

    BENCHMARK_ADVANCED( "insert new keys" )( Catch::Benchmark::Chronometer meter ) {
        lru_cache<tripoint, int> symbol_cache;
        meter.measure( [&]( int i ) {
            symbol_cache.insert( max_size, { i, i % 121 - 60, 0 }, 1 );
        } );
    };

    lru_cache<tripoint, int> symbol_cache;
    symbol_cache.insert( max_size, tripoint::zero, 1 );
    BENCHMARK( "update existing key" ) {
        symbol_cache.insert( max_size, tripoint::zero, 2 );
    };
}

// There are 4 quadrants we want to check,
// 1 | 2
// -----
// 3 | 4
// The partitions are defined by partition.x and partition.y
// Each partition has an expected value, and should be homogenous.
static void check_quadrants( std::bitset<MAPSIZE *SEEX *MAPSIZE *SEEY> &test_cache,
                             const point &partition,
                             bool first_val, bool second_val, bool third_val, bool fourth_val )
{
    int y = 0;
    for( ; y < partition.y; ++y ) {
        std::size_t y_offset = y * SEEX * MAPSIZE;
        int x = 0;
        for( ; x < partition.x; ++x ) {
            INFO( x << " " << y );
            CHECK( first_val == test_cache[ y_offset + x ] );
        }
        for( ; x < SEEX * MAPSIZE; ++x ) {
            INFO( x << " " << y );
            CHECK( second_val == test_cache[ y_offset + x ] );
        }
    }
    for( ; y < SEEY * MAPSIZE; ++y ) {
        std::size_t y_offset = y * SEEX * MAPSIZE;
        int x = 0;
        for( ; x < partition.x; ++x ) {
            INFO( x << " " << y );
            CHECK( third_val == test_cache[ y_offset + x ] );
        }
        for( ; x < SEEX * MAPSIZE; ++x ) {
            INFO( x << " " << y );
            CHECK( fourth_val == test_cache[ y_offset + x ] );
        }
    }
}

static constexpr std::size_t first_twelve = SEEX;
static constexpr std::size_t last_twelve = ( SEEX *MAPSIZE ) - SEEX;

TEST_CASE( "shift_map_memory_bitset_cache" )
{
    std::bitset<MAPSIZE *SEEX *MAPSIZE *SEEY> test_cache;

    GIVEN( "all bits are set" ) {
        test_cache.set();
        WHEN( "positive x shift" ) {
            shift_bitset_cache<MAPSIZE_X, SEEX>( test_cache, point_rel_sm::east );
            THEN( "last 12 columns are 0, rest are 1" ) {
                check_quadrants( test_cache, point( last_twelve, 0 ),
                                 true, false, true, false );
            }
        }
        WHEN( "negative x shift" ) {
            shift_bitset_cache<MAPSIZE_X, SEEX>( test_cache, point_rel_sm::west );
            THEN( "first 12 columns are 0, rest are 1" ) {
                check_quadrants( test_cache, point( first_twelve, 0 ),
                                 false, true, false, true );
            }
        }
        WHEN( "positive y shift" ) {
            shift_bitset_cache<MAPSIZE_X, SEEX>( test_cache, point_rel_sm::south );
            THEN( "last 12 rows are 0, rest are 1" ) {
                check_quadrants( test_cache, point( 0, last_twelve ),
                                 true, true, false, false );
            }
        }
        WHEN( "negative y shift" ) {
            shift_bitset_cache<MAPSIZE_X, SEEX>( test_cache, point_rel_sm::north );
            THEN( "first 12 rows are 0, rest are 1" ) {
                check_quadrants( test_cache, point( 0, first_twelve ),
                                 false, false, true, true );
            }
        }
        WHEN( "positive x, positive y shift" ) {
            shift_bitset_cache<MAPSIZE_X, SEEX>( test_cache, point_rel_sm::south_east );
            THEN( "last 12 columns and rows are 0, rest are 1" ) {
                check_quadrants( test_cache, point( last_twelve, last_twelve ),
                                 true, false, false, false );
            }
        }
        WHEN( "positive x, negative y shift" ) {
            shift_bitset_cache<MAPSIZE_X, SEEX>( test_cache, point_rel_sm::north_east );
            THEN( "last 12 columns and first 12 rows are 0, rest are 1" ) {
                check_quadrants( test_cache, point( last_twelve, first_twelve ),
                                 false, false, true, false );
            }
        }
        WHEN( "negative x, positive y shift" ) {
            shift_bitset_cache<MAPSIZE_X, SEEX>( test_cache, point_rel_sm::south_west );
            THEN( "first 12 columns and last 12 rows are 0, rest are 1" ) {
                check_quadrants( test_cache, point( first_twelve, last_twelve ),
                                 false, true, false, false );
            }
        }
        WHEN( "negative x, negative y shift" ) {
            shift_bitset_cache<MAPSIZE_X, SEEX>( test_cache, point_rel_sm::north_west );
            THEN( "first 12 columns and rows are 0, rest are 1" ) {
                check_quadrants( test_cache, point( first_twelve, first_twelve ),
                                 false, false, false, true );
            }
        }
    }
}

TEST_CASE( "mid_step_visibility_prepares_dirty_lightmap_without_movement",
           "[vision][map][cache][map_memory]" )
{
    clear_avatar();
    clear_map();
    scoped_weather_override weather_clear( WEATHER_CLEAR );
    avatar &you = get_avatar();
    map &here = get_map();
    const tripoint_bub_ms old_pos = you.pos_bub( here );
    const time_point old_time = calendar::turn;
    restore_on_out_of_scope restore_screenshot( g->queue_screenshot );
    restore_on_out_of_scope restore_menu( uistate.open_menu );
    override_option animations( "ANIMATIONS", "true" );
    g->queue_screenshot = false;
    uistate.open_menu.reset();
    on_out_of_scope restore_player( [&]() {
        you.setpos( here, old_pos );
        set_time( old_time );
    } );
    set_time( calendar::turn_zero );
    const tripoint_bub_ms observer( 60, 60, 0 );
    const tripoint_bub_ms target( 64, 60, 0 );
    you.setpos( here, observer );
    const bool extinguish = GENERATE( false, true );
    CAPTURE( extinguish );
    here.ter_set( target, extinguish ? ter_t_utility_light : ter_t_floor );
    ccb::domains::maps::build_map_cache( here,  0 );
    here.update_visibility_cache( 0 );
    const lit_level previous = here.get_cache_ref( 0 ).visibility_cache[target.x()][target.y()];

    // A stationary input step has neither a frame nor movement-driven memory
    // to prepare newly changed light. It must still provide current visibility.
    here.ter_set( target, extinguish ? ter_t_floor : ter_t_utility_light );
    REQUIRE( here.get_cache_ref( 0 ).lightmap_dirty );
    REQUIRE_FALSE( you.has_destination() );
    REQUIRE_FALSE( ccb::domains::character::has_destination_activity( you ) );
    tripoint_bub_ms last_memorized_pos = observer;
    g->render_mid_step( you, here, last_memorized_pos );
    CHECK( last_memorized_pos == observer );
    CHECK_FALSE( here.get_cache_ref( 0 ).lightmap_dirty );
    const auto prepared = here.get_cache_ref( 0 ).visibility_cache;
    CHECK( prepared[target.x()][target.y()] != previous );

    // The later presentation preparation must observe the same grid, rather
    // than repairing the lightmap and replacing a stale intermediate result.
    ccb::domains::maps::build_map_cache( here,  0 );
    here.update_visibility_cache( 0 );
    bool grid_matches = true;
    for( int x = 0; x < MAPSIZE_X; ++x ) {
        grid_matches &= prepared[x] == here.get_cache_ref( 0 ).visibility_cache[x];
    }
    CHECK( grid_matches );
    CHECK( prepared[target.x()][target.y()] == ccb::domains::maps::apparent_light_at( here,  target,
            here.get_visibility_variables_cache() ) );
}
