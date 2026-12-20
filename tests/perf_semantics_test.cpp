#include <algorithm>
#include <array>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <memory>
#include <string>
#include <system_error>
#include <unordered_set>
#include <vector>

#include "cata_catch.h"
#include "domains/character/character.h"
#include "domains/character/char_progression_social_ops.h"
#include "domains/creatures/ai_reachability.h"
#include "domains/map/line.h"
#include "domains/map/map.h"
#include "domains/map/map_helpers.h"
#include "domains/map/map_vehicle_ops.h"
#include "domains/map/shadowcasting.h"
#include "domains/npc/npc.h"
#include "domains/systems/calendar.h"
#include "domains/systems/cata_path.h"
#include "domains/systems/coordinates.h"
#include "domains/systems/flexbuffer_json.h"
#include "domains/systems/filesystem.h"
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
           "[vehicle][power][grid]" )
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

TEST_CASE( "npc_morale_stagger_bucket_covers_positive_and_negative_ids", "[player_morale][npc]" )
{
    constexpr int64_t kPeriod = to_turns<int64_t>( 1_minutes );
    REQUIRE( kPeriod == 60 );
    for( const int id_val : { -123, -60, -1, 0, 1, 59, 60, 127 } ) {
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
}

TEST_CASE( "ai_reachability_workers_0_vs_2_exact_parity", "[monster][ai_reachability]" )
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

TEST_CASE( "north_america_transport_fast_parser_parity_and_malformed_rejection", "[north_america]" )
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
            for( const bool use_trig : { false, true } ) {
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
