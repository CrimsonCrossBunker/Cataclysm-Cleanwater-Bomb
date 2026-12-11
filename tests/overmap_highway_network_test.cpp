#include <algorithm>
#include <array>
#include <bitset>
#include <cmath>
#include <cstdio>
#include <functional>
#include <initializer_list>
#include <list>
#include <map>
#include <memory>
#include <optional>
#include <regex>
#include <set>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

#include "domains/systems/calendar.h"
#include "cata_catch.h"
#include "domains/worldgen/city.h"
#include "domains/systems/common_types.h"
#include "domains/systems/coordinates.h"
#include "domains/map/cube_direction.h"
#include "domains/systems/debug.h"
#include "domains/systems/enum_conversions.h"
#include "domains/systems/enums.h"
#include "game.h"
#include "domains/systems/global_vars.h"
#include "item.h"
#include "domains/items/item_factory.h"
#include "domains/items/itype.h"
#include "domains/map/map.h"
#include "map_helpers_tests.h"
#include "domains/map/map_iterator.h"
#include "domains/map/map_scale_constants.h"
#include "legacy_frontends/legacy_world_globals.h"
#include "domains/map/mapbuffer.h"
#include "domains/npc/npc.h"
#include "domains/worldgen/omdata.h"
#include "domains/systems/options.h"
#include "legacy_frontends/output.h"
#include "domains/worldgen/overmap.h"
#include "overmap_test_helpers.h"
#include "domains/game/worldfactory.h"
#include "domains/worldgen/overmap_connection.h"
#include "domains/worldgen/overmap_location.h"
#include "domains/worldgen/overmap_types.h"
#include "domains/systems/overmapbuffer.h"
#include "domains/map/point.h"
#include "domains/crafting/recipe.h"
#include "domains/worldgen/regional_settings.h"
#include "domains/systems/rng.h"
#include "domains/systems/test_data.h"
#include "domains/systems/type_id.h"
#include "domains/systems/value_ptr.h"
#include "domains/vehicles/vehicle.h"
#include "domains/vehicles/vpart_position.h"
#include "domains/worldgen/overmap_ui.h"
#include "domains/systems/catacharset.h"
#include "domains/worldgen/overmap_map_data_cache.h"
#include "domains/systems/color.h"
#include "domains/systems/cata_scope_helpers.h"
#include "domains/systems/mod_manager.h"
#include "options_helpers.h"
#include "domains/worldgen/overmap_debug.h"
#include "domains/worldgen/overmap_noise.h"
#include "domains/items/item_pockets_ops.h"

static const overmap_connection_id overmap_connection_local_railroad( "local_railroad" );
static const overmap_connection_id overmap_connection_local_road( "local_road" );

TEST_CASE( "highway_find_intersection_bounds", "[overmap]" )
{
    overmap_buffer.clear();
    highway_intersection_grid &highway_grid =
        overmap_buffer.global_state.highway_intersections;
    highway_grid.set_grid_origin( point_abs_om::zero );
    point_abs_om pos = highway_grid.get_grid_origin();

    const int c_separation = get_option<int>( "HIGHWAY_GRID_COLUMN_SEPARATION" );
    const int r_separation = get_option<int>( "HIGHWAY_GRID_ROW_SEPARATION" );

    const int col_test = c_separation / 2;
    const int row_test = r_separation / 2;
    const int col_test_2 = c_separation * 1.5;
    const int row_test_2 = r_separation * 1.5;

    //check points in 8 directions of origin
    std::vector<std::pair<point_rel_om, point_rel_om>> input_output_pairs = {
        //inside quadrants surrounding origin + 0,0
        { point_rel_om( col_test, 0 ), point_rel_om( 0, 0 ) },
        { point_rel_om( -col_test, 0 ), point_rel_om( -c_separation, 0 ) },
        { point_rel_om( 0, row_test ), point_rel_om( 0, 0 ) },
        { point_rel_om( 0, -row_test ), point_rel_om( 0, -r_separation ) },
        { point_rel_om( col_test, row_test ), point_rel_om( 0, 0 ) },
        { point_rel_om( -col_test, row_test ), point_rel_om( -c_separation, 0 ) },
        { point_rel_om( col_test, -row_test ), point_rel_om( 0, -r_separation ) },
        //on grid points
        { point_rel_om( 0, 0 ), point_rel_om( 0, 0 ) },
        { point_rel_om( -c_separation, 0 ), point_rel_om( -c_separation, 0 ) },
        { point_rel_om( c_separation, 0 ), point_rel_om( c_separation, 0 ) },
        { point_rel_om( 0, -r_separation ), point_rel_om( 0, -r_separation ) },
        { point_rel_om( 0, r_separation ), point_rel_om( 0, r_separation ) },
        //outside quadrants surrounding origin + 0,0
        { point_rel_om( col_test_2, 0 ), point_rel_om( c_separation, 0 ) },
        { point_rel_om( -col_test_2, 0 ), point_rel_om( -c_separation * 2, 0 ) },
        { point_rel_om( 0, row_test_2 ), point_rel_om( 0, r_separation ) },
        { point_rel_om( 0, -row_test_2 ), point_rel_om( 0, -r_separation * 2 ) },
        { point_rel_om( col_test_2, row_test_2 ), point_rel_om( c_separation, r_separation ) },
        { point_rel_om( -col_test_2, row_test_2 ), point_rel_om( -c_separation * 2, r_separation ) },
        { point_rel_om( col_test_2, -row_test_2 ), point_rel_om( c_separation, -r_separation * 2 ) },
        { point_rel_om( -col_test_2, -row_test_2 ), point_rel_om( -c_separation * 2, -r_separation * 2 ) }
    };

    for( const std::pair<point_rel_om, point_rel_om> &p : input_output_pairs ) {
        std::vector<point_abs_om> bounds = highway_grid.find_feature_point_bounds( pos + p.first );
        CHECK( bounds.back() == pos + p.second );
    }

}

TEST_CASE( "highway_connections_default_to_invalid", "[overmap][highway]" )
{
    overmap_buffer.clear();

    point_abs_om pos;
    bool found = false;
    for( const point_abs_om &candidate : closest_points_first( point_abs_om(), 50 ) ) {
        if( !overmap_buffer.has( candidate ) ) {
            pos = candidate;
            found = true;
            break;
        }
    }
    REQUIRE( found );

    // Heap-allocated because overmap's map_layer arrays overflow the stack.
    auto om = std::make_unique<overmap>( overmap_buffer, pos );
    const auto &conns = overmap_test_helper::get_highway_connections( *om );
    for( int i = 0; i < 4; i++ ) {
        CAPTURE( i );
        CHECK( conns[i] == tripoint_om_omt::invalid );
        CHECK( conns[i] != tripoint_om_omt::zero );
    }
}

TEST_CASE( "highway_neighbor_missing_connections_no_crash", "[overmap][highway]" )
{
    const int broken_direction = GENERATE( 0, 1, 2, 3 );
    const tripoint_om_omt missing_connection = GENERATE( tripoint_om_omt::zero,
        tripoint_om_omt::invalid );
    const bool include_valid_neighbor = GENERATE( false, true );
    CAPTURE( broken_direction, missing_connection, include_valid_neighbor );
    const int valid_direction = ( broken_direction + 2 ) % 4;
    const std::array<tripoint_om_omt, 4> border_points = {
        tripoint_om_omt( OMAPX / 2, 0, 0 ), tripoint_om_omt( OMAPX - 1, OMAPY / 2, 0 ),
        tripoint_om_omt( OMAPX / 2, OMAPY - 1, 0 ), tripoint_om_omt( 0, OMAPY / 2, 0 )
    };
    auto victim = std::make_unique<overmap>( overmap_buffer, point_abs_om::zero );
    auto broken_neighbor = std::make_unique<overmap>( overmap_buffer, point_abs_om::zero );
    auto valid_neighbor = std::make_unique<overmap>( overmap_buffer, point_abs_om::zero );
    std::array<tripoint_om_omt, 4> broken_connections;
    broken_connections.fill( missing_connection );
    overmap_test_helper::set_highway_connections( *broken_neighbor, broken_connections );
    overmap_test_helper::set_highway_connections( *valid_neighbor, border_points );
    std::vector<const overmap *> neighbors( 4, nullptr );
    neighbors[broken_direction] = broken_neighbor.get();
    neighbors[valid_direction] = include_valid_neighbor ? valid_neighbor.get() : nullptr;
    std::bitset<4> connections;
    connections.set( broken_direction );
    connections.set( valid_direction, include_valid_neighbor );
    std::array<tripoint_om_omt, 4> end_points;
    end_points.fill( tripoint_om_omt::invalid );

    const std::string diagnostics = capture_debugmsg_during( [&]() {
        REQUIRE( overmap_test_helper::select_highway_end_points( *victim, neighbors,
            end_points, connections ) );
    } );
    CHECK( diagnostics.empty() );
    CHECK_FALSE( connections[broken_direction] );
    CHECK( end_points[broken_direction] == tripoint_om_omt::invalid );
    CHECK( connections.count() == ( include_valid_neighbor ? 1 : 0 ) );
    CHECK( connections[valid_direction] == include_valid_neighbor );
    CHECK( end_points[valid_direction] == ( include_valid_neighbor ? border_points[valid_direction] :
                                            tripoint_om_omt::invalid ) );
}

TEST_CASE( "overmap_generation_is_deterministic", "[overmap]" )
{
    // Verify that overmap generation produces identical results when the RNG
    // engine starts from the same state.  Catches stale distribution cache
    // bugs and any other hidden nondeterminism in the generation pipeline.

    // NOLINTNEXTLINE(cata-determinism)
    const cata_default_random_engine saved_engine = rng_get_engine();

    map &main_map = get_map();
    const point_abs_om origin = project_to<coords::om>( main_map.get_abs_sub().xy() );

    // Generate a 2x2 cluster of overmaps (origin + 3 neighbors).
    const std::vector<point_abs_om> cluster = closest_points_first( origin, 0, 1 );

    constexpr int runs = 3;
    std::vector<std::vector<oter_id>> snapshots( runs );

    for( int run = 0; run < runs; ++run ) {
        overmap_buffer.clear();
        rng_get_engine() = saved_engine;

        // Touch all overmaps in the cluster to trigger generation.
        for( const point_abs_om &om : cluster ) {
            const point_abs_omt omt = project_to<coords::omt>( om );
            overmap_buffer.ter( { omt, 0 } );
        }

        // Snapshot every z=0 tile across the cluster.
        std::vector<oter_id> &snap = snapshots[run];
        snap.reserve( cluster.size() * OMAPX * OMAPY );
        for( const point_abs_om &om : cluster ) {
            const point_abs_omt omt_start = project_to<coords::omt>( om );
            const point_abs_omt omt_end = omt_start + point::south_east * OMAPX;
            for( int y = omt_start.y(); y < omt_end.y(); ++y ) {
                for( int x = omt_start.x(); x < omt_end.x(); ++x ) {
                    snap.push_back( overmap_buffer.ter( { point_abs_omt( x, y ), 0 } ) );
                }
            }
        }
    }

    // Compare each run against the first.
    for( int run = 1; run < runs; ++run ) {
        REQUIRE( snapshots[run].size() == snapshots[0].size() );
        bool match = true;
        for( size_t i = 0; i < snapshots[0].size(); ++i ) {
            if( snapshots[run][i] != snapshots[0][i] ) {
                // Report the first mismatch with tile coordinates.
                const int tiles_per_om = OMAPX * OMAPY;
                const int om_idx = static_cast<int>( i ) / tiles_per_om;
                const int local = static_cast<int>( i ) % tiles_per_om;
                const int y = local / OMAPX;
                const int x = local % OMAPX;
                CAPTURE( run, om_idx, x, y );
                CAPTURE( snapshots[0][i]->id );
                CAPTURE( snapshots[run][i]->id );
                FAIL( "overmap terrain mismatch between run 0 and run " << run );
                match = false;
                break;
            }
        }
        if( match ) {
            SUCCEED( "run " << run << " matches run 0" );
        }
    }
}

namespace
{
void fill_railroad_test_overmap( overmap &om )
{
    for( int x = 0; x < OMAPX; ++x ) {
        for( int y = 0; y < OMAPY; ++y ) {
            om.ter_set( tripoint_om_omt( x, y, 0 ), oter_id( "field" ) );
        }
    }
}

bool railroad_reaches( const overmap &om, const tripoint_om_omt &start,
                       const std::function<bool( const tripoint_om_omt & )> &goal )
{
    const overmap_connection &rails = *overmap_connection_local_railroad;
    std::vector<tripoint_om_omt> pending{ start };
    std::set<tripoint_om_omt> visited;
    while( !pending.empty() ) {
        const tripoint_om_omt p = pending.back();
        pending.pop_back();
        if( !overmap::inbounds( p ) || !visited.insert( p ).second || !rails.has( om.ter( p ) ) ) {
            continue;
        }
        if( goal( p ) ) {
            return true;
        }
        for( const om_direction::type dir : om_direction::all ) {
            const tripoint_om_omt next = p + om_direction::displace( dir );
            if( overmap::inbounds( next ) && rails.has( om.ter( next ) ) &&
                om_lines::has_segment( om.ter( p )->get_line(), dir ) &&
                om_lines::has_segment( om.ter( next )->get_line(), om_direction::opposite( dir ) ) ) {
                pending.push_back( next );
            }
        }
    }
    return false;
}
} // namespace

// Requires --mods=railroads; the Mod is not part of the default test world.
TEST_CASE( "railroad_stations_join_the_network", "[.][overmap][railroads]" )
{
    const overmap_special_id id( GENERATE( "Railway Station", "railroad_station_city" ) );
    const om_direction::type direction = GENERATE( om_direction::type::north,
        om_direction::type::east, om_direction::type::south,
        om_direction::type::west );
    CAPTURE( id.str(), direction );
    REQUIRE( id.is_valid() );
    REQUIRE( overmap_connection_local_railroad.is_valid() );
    auto om = std::make_unique<overmap>( overmap_buffer, point_abs_om::zero );
    fill_railroad_test_overmap( *om );
    const tripoint_om_omt origin( 60, 60, 0 );
    const city cit( point_om_omt( 100, 120 ), 4 );

    SECTION( "station placed after the regional railroad" ) {
        for( int x = 20; x <= 120; ++x ) {
            om->ter_set( tripoint_om_omt( x, 40, 0 ), oter_id( "railroad_ew" ) );
        }
        REQUIRE_FALSE( om->place_special( *id, origin, direction, cit, false, false ).empty() );
        for( const tripoint_rel_omt offset : {
                 tripoint_rel_omt( 0, 0, 0 ), tripoint_rel_omt( 0, 5, 0 )
             } ) {
            const tripoint_om_omt entrance = origin + om_direction::rotate( offset, direction );
            CHECK( railroad_reaches( *om, entrance, []( const tripoint_om_omt & p ) {
                return p.y() == 40;
            } ) );
        }
        CHECK_FALSE( overmap_connection_local_railroad->has(
                         om->ter( tripoint_om_omt( cit.pos, 0 ) ) ) );
    }
    SECTION( "city station placed before the regional railroad" ) {
        REQUIRE_FALSE( om->place_special( *id, origin, direction, cit, false, false ).empty() );
        overmap_test_helper::generate_railroads( *om );
        for( const tripoint_rel_omt offset : {
                 tripoint_rel_omt( 0, 0, 0 ), tripoint_rel_omt( 0, 5, 0 )
             } ) {
            const tripoint_om_omt entrance = origin + om_direction::rotate( offset, direction );
            CHECK( railroad_reaches( *om, entrance, []( const tripoint_om_omt & p ) {
                return p.x() == 0 || p.y() == 0 || p.x() == OMAPX - 1 || p.y() == OMAPY - 1;
            } ) );
        }
    }
    // Network generation must preserve the station, its parking lot and other levels.
    for( const overmap_special_terrain &terrain : id->get_terrains() ) {
        // Road entrance line shapes are extended by the existing road connector.
        if( terrain.terrain->is_linear() ) {
            continue;
        }
        const tripoint_om_omt pos = origin + om_direction::rotate( terrain.p, direction );
        CHECK( om->ter( pos ) == terrain.terrain->get_rotated( direction ) );
    }
}

// Hidden ([.]): Requires --mods=railroads; the Mod is not loaded in the default test world.
TEST_CASE( "railroad_special_connection_skips_unreachable_track", "[.][overmap][railroads]" )
{
    REQUIRE( overmap_connection_local_railroad.is_valid() );
    auto om = std::make_unique<overmap>( overmap_buffer, point_abs_om::zero );
    fill_railroad_test_overmap( *om );
    for( int x = 29; x <= 31; ++x ) {
        for( int y = 29; y <= 31; ++y ) {
            om->ter_set( tripoint_om_omt( x, y, 0 ), oter_id( "solid_earth" ) );
        }
    }
    om->ter_set( tripoint_om_omt( 30, 30, 0 ), oter_id( "railroad_ew" ) );
    om->ter_set( tripoint_om_omt( 45, 40, 0 ), oter_id( "railroad_ew" ) );
    const tripoint_om_omt entrance( 30, 40, 0 );
    om->build_special_connection( point_om_omt( 100, 100 ), entrance,
                                  *overmap_connection_local_railroad, false, cube_direction::north );
    CHECK( railroad_reaches( *om, entrance, []( const tripoint_om_omt & p ) {
        return p == tripoint_om_omt( 45, 40, 0 );
    } ) );
    CHECK_FALSE( railroad_reaches( *om, entrance, []( const tripoint_om_omt & p ) {
        return p == tripoint_om_omt( 30, 30, 0 );
    } ) );
}

TEST_CASE( "special_road_connections_keep_their_city_target", "[overmap][connections]" )
{
    auto om = std::make_unique<overmap>( overmap_buffer, point_abs_om::zero );
    fill_railroad_test_overmap( *om );
    const tripoint_om_omt entrance( 40, 40, 0 );
    const point_om_omt target( 70, 70 );
    const overmap_connection &road = *overmap_connection_local_road;
    om->ter_set( tripoint_om_omt( 45, 40, 0 ), oter_id( "road_ew" ) );
    om->build_special_connection( target, entrance, road, false, cube_direction::north );
    CHECK( road.has( om->ter( entrance ) ) );
    CHECK( road.has( om->ter( tripoint_om_omt( target, 0 ) ) ) );
}

namespace merged_overmap_label_visibility_test
{

TEST_CASE( "overmap_labels_do_not_reveal_underground_camps", "[overmap][ui]" )
{
    CHECK( ui::omap::label_visible_at_z( -2, -2 ) );
    CHECK_FALSE( ui::omap::label_visible_at_z( -2, -1 ) );
    CHECK_FALSE( ui::omap::label_visible_at_z( -2, 0 ) );
    CHECK_FALSE( ui::omap::label_visible_at_z( -2, 3 ) );
    CHECK_FALSE( ui::omap::label_visible_at_z( 0, -2 ) );
    CHECK( ui::omap::label_visible_at_z( 0, 0 ) );
    CHECK( ui::omap::label_visible_at_z( 0, 3 ) );
    CHECK( ui::omap::label_visible_at_z( 3, 3 ) );
    CHECK_FALSE( ui::omap::label_visible_at_z( 3, 0 ) );
}

} // namespace merged_overmap_label_visibility_test

namespace merged_overmap_map_data_cache_test
{

static const oter_str_id oter_road_nesw( "road_nesw" );
static const oter_str_id oter_solid_earth( "solid_earth" );

static const string_id<map_data_summary> map_data_summary_empty_omt( "empty_omt" );
static const string_id<map_data_summary> map_data_summary_full_omt( "full_omt" );

TEST_CASE( "default_OMT_is_passable", "[hordes][overmap][map_data]" )
{
    std::unique_ptr<overmap> test_overmap = std::make_unique<overmap>( overmap_buffer, point_abs_om() );
    // Pick an arbitrary OMT.weapname_
    tripoint_om_omt arbitrary_omt{ rng( 0, 179 ), rng( 0, 179 ), 0 };
    CAPTURE( test_overmap->ter( arbitrary_omt ) );
    for( point_omt_ms omt_cursor; omt_cursor.y() < 24; ++omt_cursor.y() ) {
        for( omt_cursor.x() = 0; omt_cursor.x() < 24; ++omt_cursor.x() ) {
            CAPTURE( omt_cursor );
            CHECK( test_overmap->passable( project_combine( arbitrary_omt, omt_cursor ) ) );
        }
    }
    // Toggle to impassable.
    test_overmap->ter_set( arbitrary_omt, oter_solid_earth );
    CAPTURE( test_overmap->ter( arbitrary_omt ) );
    for( point_omt_ms omt_cursor; omt_cursor.y() < 24; ++omt_cursor.y() ) {
        for( omt_cursor.x() = 0; omt_cursor.x() < 24; ++omt_cursor.x() ) {
            CAPTURE( omt_cursor );
            CHECK( !test_overmap->passable( project_combine( arbitrary_omt, omt_cursor ) ) );
        }
    }
    // Toggle back to passable.
    test_overmap->ter_set( arbitrary_omt, oter_road_nesw );
    CAPTURE( test_overmap->ter( arbitrary_omt ) );
    for( point_omt_ms omt_cursor; omt_cursor.y() < 24; ++omt_cursor.y() ) {
        for( omt_cursor.x() = 0; omt_cursor.x() < 24; ++omt_cursor.x() ) {
            CAPTURE( omt_cursor );
            CHECK( test_overmap->passable( project_combine( arbitrary_omt, omt_cursor ) ) );
        }
    }
}

TEST_CASE( "check_placeholders_in_isolation", "[map_data]" )
{
    const map_data_summary &full_omt = *map_data_summary_full_omt;
    for( point cursor; cursor.y < 24; ++cursor.y ) {
        for( cursor.x = 0; cursor.x < 24; ++cursor.x ) {
            CAPTURE( cursor );
            CHECK( !full_omt.passable[ cursor.y * 24 + cursor.x ] );
        }
    }
    const map_data_summary &empty_omt = *map_data_summary_empty_omt;
    for( point cursor; cursor.y < 24; ++cursor.y ) {
        for( cursor.x = 0; cursor.x < 24; ++cursor.x ) {
            CAPTURE( cursor );
            CHECK( empty_omt.passable[ cursor.y * 24 + cursor.x ] );
        }
    }
}

TEST_CASE( "round_trip_bitset_to_base64", "[map_data][hordes]" )
{
    map_data_summary test_summary;
    int bitset_size = test_summary.passable.size();
    REQUIRE( bitset_size == 576 );
    REQUIRE( test_summary.passable.none() );
    // Set some bits to yes at random.
    for( int i = 0; i < bitset_size; ++i ) {
        test_summary.passable.set( i, one_in( 5 ) );
    }
    // Verify we set at least something.
    REQUIRE( test_summary.passable.any() );
    std::string packed_bitset = base64_encode_bitset( test_summary.passable );
    CAPTURE( packed_bitset );
    map_data_summary copied_summary;
    base64_decode_bitset( packed_bitset, copied_summary.passable );
    CHECK( test_summary.passable == copied_summary.passable );
}

} // namespace merged_overmap_map_data_cache_test

namespace merged_overmap_mission_visibility_test
{

TEST_CASE( "overmap_mission_markers_indicate_the_target_level", "[overmap][ui][mission]" )
{
    const int viewed_z = GENERATE( -2, 0, 2 );
    const int target_z = GENERATE( -2, 0, 2 );
    const bool highlight_mission = GENERATE( false, true );
    const bool blink = GENERATE( false, true );
    const tripoint_abs_omt viewed( 10, 20, viewed_z );
    oter_display_options opts( viewed, 0 );
    opts.blink = blink;
    opts.hilite_mission = highlight_mission;
    opts.show_pc = false;
    opts.showhordes = false;
    oter_display_args args( om_vision_level::unseen );
    args.los = 0;
    const std::pair<std::string, nc_color> terrain = oter_symbol_and_color( viewed, args, opts );

    opts.mission_target = tripoint_abs_omt( viewed.xy() + point::east, target_z );
    CHECK( oter_symbol_and_color( viewed, args, opts ) == terrain );

    opts.mission_target = tripoint_abs_omt( viewed.xy(), target_z );
    const std::pair<std::string, nc_color> marker = oter_symbol_and_color( viewed, args, opts );
    if( target_z == viewed_z && highlight_mission ) {
        CHECK( marker.first == terrain.first );
        CHECK( marker.second == red_background( terrain.second ) );
    } else if( blink || highlight_mission ) {
        CHECK( marker.first == ( target_z > viewed_z ? "^" : target_z < viewed_z ? "v" : "*" ) );
        CHECK( marker.second == c_red );
    } else {
        CHECK( marker == terrain );
    }
}

} // namespace merged_overmap_mission_visibility_test

namespace merged_overmap_mod_source_test
{

static const oter_str_id oter_test_forest_very_thick( "test_forest_very_thick" );

TEST_CASE( "overmap_mod_source_can_be_hidden_at_every_elevation", "[overmap][mod_source]" )
{
    const int z = GENERATE( -1, 0, 1 );
    const tripoint_abs_omt pos( 60, 60, z );
    const oter_id old_terrain = overmap_buffer.ter( pos );
    const om_vision_level old_vision = overmap_buffer.seen( pos );
    on_out_of_scope restore( [&]() {
        overmap_buffer.ter_set( pos, old_terrain );
        overmap_buffer.set_seen( pos, old_vision );
    } );
    overmap_buffer.ter_set( pos, oter_test_forest_very_thick.id() );
    overmap_buffer.set_seen( pos, om_vision_level::full );

    const mod_manager *const mman = g->runtime().worlds() != nullptr
                                    ? &g->runtime().worlds()->get_mod_manager() : nullptr;
    const std::string origin = get_origin( oter_test_forest_very_thick->get_type_id()->src, mman );
    REQUIRE_FALSE( oter_test_forest_very_thick->get_type_id()->src.empty() );
    const tripoint_abs_sm where = project_to<coords::sm>( pos );
    std::string shown;
    {
        const override_option enabled( "SHOW_OVERMAP_MOD_SOURCE", "true" );
        shown = overmap_buffer.get_description_at( where,
            get_option<bool>( "SHOW_OVERMAP_MOD_SOURCE" ) );
        CHECK( shown.find( origin ) != std::string::npos );
    }
    {
        const override_option disabled( "SHOW_OVERMAP_MOD_SOURCE", "false" );
        const std::string hidden = overmap_buffer.get_description_at( where,
            get_option<bool>( "SHOW_OVERMAP_MOD_SOURCE" ) );
        CHECK( hidden.find( origin ) == std::string::npos );
        // Hiding attribution must not change the terrain or city description.
        CHECK( shown == hidden + "\n" + origin );
    }
}

} // namespace merged_overmap_mod_source_test

namespace merged_overmap_noise_test
{

// Hidden ([.]): Manual debug overmap-noise exporters with zero assertions; write .pgm files to CWD.
TEST_CASE( "om_noise_layer_forest_export", "[.]" )
{
    const om_noise::om_noise_layer_forest f( point_abs_omt(), 1920237457 );
    om_debug::export_raw_noise( "forest-map-raw.pgm", f, OMAPX, OMAPY );
}

TEST_CASE( "om_noise_layer_floodplain_export", "[.]" )
{
    const om_noise::om_noise_layer_floodplain f( point_abs_omt(), 1920237457 );
    om_debug::export_raw_noise( "floodplain-map-raw.pgm", f, OMAPX, OMAPY );
}

TEST_CASE( "om_noise_layer_lake_export", "[.]" )
{
    const om_noise::om_noise_layer_lake f( point_abs_omt(), 1920237457 );
    om_debug::export_raw_noise( "lake-map-raw.pgm", f, OMAPX * 5, OMAPY * 5 );
    om_debug::export_interpreted_noise( "lake-map-interp.pgm", f, OMAPX * 5, OMAPY * 5, 0.25, false );
}

} // namespace merged_overmap_noise_test
