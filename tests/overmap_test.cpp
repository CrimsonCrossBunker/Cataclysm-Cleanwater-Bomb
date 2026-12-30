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
#include "domains/map/simple_pathfinding.h"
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

static const oter_str_id oter_cabin( "cabin" );
static const oter_str_id oter_cabin_east( "cabin_east" );
static const oter_str_id oter_cabin_north( "cabin_north" );
static const oter_str_id oter_cabin_south( "cabin_south" );
static const oter_str_id oter_cabin_west( "cabin_west" );


static const overmap_special_id overmap_special_Cabin( "Cabin" );
static const overmap_special_id overmap_special_Lab( "Lab" );

static const region_settings_id region_settings_default( "default" );


static std::vector<oter_flags> all_oter_flags()
{
    const int max_flag = static_cast<int>( oter_flags::num_oter_flags );
    std::vector<oter_flags> flags;
    flags.reserve( max_flag );
    for( int i = 0; i < max_flag; ++i ) {
        flags.emplace_back( static_cast<oter_flags>( i ) );
    }
    return flags;
}

static std::vector<std::string> location_flag_strings()
{
    std::unordered_set<std::string> unique_flags;
    for( const overmap_location &loc : overmap_locations::get_all() ) {
        for( const std::string &flag : loc.get_flags() ) {
            unique_flags.insert( flag );
        }
    }
    std::vector<std::string> result( unique_flags.begin(), unique_flags.end() );
    std::sort( result.begin(), result.end() );
    return result;
}

static bool any_terrain_with_flag( const oter_flags flag )
{
    for( const oter_t &ter : overmap_terrains::get_all() ) {
        if( ter.has_flag( flag ) ) {
            return true;
        }
    }
    return false;
}

TEST_CASE( "oter_flags_string_round_trip", "[overmap][flags]" )
{
    const auto &flag_map = io::get_enum_lookup_map<oter_flags>();
    const std::vector<oter_flags> flags = all_oter_flags();

    CHECK( flag_map.size() == flags.size() );

    std::unordered_set<std::string> seen_strings;
    for( const oter_flags flag : flags ) {
        const std::string flag_string = io::enum_to_string( flag );
        CAPTURE( flag_string );
        CHECK_FALSE( flag_string.empty() );
        CHECK( flag_map.count( flag_string ) == 1 );
        CHECK( io::string_to_enum<oter_flags>( flag_string ) == flag );
        CHECK( seen_strings.emplace( flag_string ).second );
    }
}

TEST_CASE( "overmap_location_flags_are_valid", "[overmap][flags]" )
{
    const std::vector<std::string> flags = location_flag_strings();

    for( const std::string &flag : flags ) {
        CAPTURE( flag );
        CHECK( io::enum_is_valid<oter_flags>( flag ) );
        CHECK( io::string_to_enum_optional<oter_flags>( flag ).has_value() );
    }
}

TEST_CASE( "overmap_location_flags_match_terrain_flags", "[overmap][flags]" )
{
    const std::vector<std::string> flags = location_flag_strings();
    const auto &flag_map = io::get_enum_lookup_map<oter_flags>();

    for( const std::string &flag : flags ) {
        const auto iter = flag_map.find( flag );
        if( iter == flag_map.end() ) {
            continue;
        }
        CAPTURE( flag );
        CHECK( any_terrain_with_flag( iter->second ) );
    }
}

TEST_CASE( "set_and_get_overmap_scents", "[overmap]" )
{
    std::unique_ptr<overmap> test_overmap = std::make_unique<overmap>( overmap_buffer, point_abs_om() );

    // By default there are no scents set.
    for( int x = 0; x < 180; ++x ) {
        for( int y = 0; y < 180; ++y ) {
            for( int z = -10; z < 10; ++z ) {
                REQUIRE( test_overmap->scent_at( { x, y, z } ).creation_time ==
                         calendar::before_time_starts );
            }
        }
    }

    time_point creation_time = calendar::turn_zero + 50_turns;
    scent_trace test_scent( creation_time, 90 );
    test_overmap->set_scent( { 75, 85, 0 }, test_scent );
    REQUIRE( test_overmap->scent_at( { 75, 85, 0} ).creation_time == creation_time );
    REQUIRE( test_overmap->scent_at( { 75, 85, 0} ).initial_strength == 90 );
}

TEST_CASE( "default_overmap_generation_always_succeeds", "[overmap][slow]" )
{
    overmap_buffer.clear();
    const int city_size = region_settings_default->get_settings_city().city_size;
    int overmaps_to_construct = 10;
    for( const point_abs_om &candidate_addr : closest_points_first( point_abs_om(), 10 ) ) {
        // Skip populated overmaps.
        if( overmap_buffer.has( candidate_addr ) ) {
            continue;
        }
        overmap_special_batch test_specials = overmap_specials::get_default_batch( candidate_addr,
                                              city_size );
        overmap_buffer.create_custom_overmap( candidate_addr, test_specials );
        for( const overmap_special_placement &special_placement : test_specials ) {
            const overmap_special *special = special_placement.special_details;
            INFO( "In attempt #" << overmaps_to_construct
                  << " failed to place " << special->id.str() );
            int min_occur = special->get_constraints().occurrences.min;
            CHECK( min_occur <= special_placement.instances_placed );
        }
        if( --overmaps_to_construct <= 0 ) {
            break;
        }
    }
}

TEST_CASE( "default_overmap_generation_has_non_mandatory_specials_at_origin", "[overmap][slow]" )
{
    const point_abs_om origin{};

    overmap_special mandatory;
    overmap_special optional;

    overmap_buffer.clear();
    // Get some specific overmap specials so we can assert their presence later.
    // This should probably be replaced with some custom specials created in
    // memory rather than tying this test to these, but it works for now...
    for( const overmap_special &elem : overmap_specials::get_all() ) {
        if( elem.id == overmap_special_Cabin ) {
            optional = elem;
        } else if( elem.id == overmap_special_Lab ) {
            mandatory = elem;
        }
    }

    // Make this mandatory special impossible to place.
    const_cast<int &>( mandatory.get_constraints().city_size.min ) = 999;

    // Construct our own overmap_special_batch containing only our single mandatory
    // and single optional special, so we can make some assertions.
    std::vector<const overmap_special *> specials;
    specials.push_back( &mandatory );
    specials.push_back( &optional );
    overmap_special_batch test_specials = overmap_special_batch( origin, specials );

    // Run the overmap creation, which will try to place our specials.
    overmap_buffer.create_custom_overmap( origin, test_specials );

    // Get the origin overmap...
    overmap *test_overmap = overmap_buffer.get_existing( origin );

    // ...and assert that the optional special exists on this map.
    bool found_optional = false;
    for( int x = 0; x < OMAPX; ++x ) {
        for( int y = 0; y < OMAPY; ++y ) {
            const oter_id t = test_overmap->ter( { x, y, 0 } );
            if( t->id == oter_cabin ||
                t->id == oter_cabin_north || t->id == oter_cabin_east ||
                t->id == oter_cabin_south || t->id == oter_cabin_west ) {
                found_optional = true;
            }
        }
    }

    INFO( "Failed to place optional special on origin " );
    CHECK( found_optional == true );
}

TEST_CASE( "is_ot_match", "[overmap][terrain]" )
{
    SECTION( "exact match" ) {
        // Matches the complete string
        // NOLINTNEXTLINE(cata-ot-match)
        CHECK( is_ot_match( "forest", oter_id( "forest" ), ot_match_type::exact ) );
        // NOLINTNEXTLINE(cata-ot-match)
        CHECK( is_ot_match( "forest_thick", oter_id( "forest_thick" ), ot_match_type::exact ) );

        // Does not exactly match if rotation differs
        // NOLINTNEXTLINE(cata-ot-match)
        CHECK_FALSE( is_ot_match( "sub_station", oter_id( "sub_station_north" ), ot_match_type::exact ) );
        // NOLINTNEXTLINE(cata-ot-match)
        CHECK_FALSE( is_ot_match( "sub_station", oter_id( "sub_station_south" ), ot_match_type::exact ) );
    }

    SECTION( "type match" ) {
        // Matches regardless of rotation
        // NOLINTNEXTLINE(cata-ot-match)
        CHECK( is_ot_match( "sub_station", oter_id( "sub_station_north" ), ot_match_type::type ) );
        // NOLINTNEXTLINE(cata-ot-match)
        CHECK( is_ot_match( "sub_station", oter_id( "sub_station_south" ), ot_match_type::type ) );
        // NOLINTNEXTLINE(cata-ot-match)
        CHECK( is_ot_match( "sub_station", oter_id( "sub_station_east" ), ot_match_type::type ) );
        // NOLINTNEXTLINE(cata-ot-match)
        CHECK( is_ot_match( "sub_station", oter_id( "sub_station_west" ), ot_match_type::type ) );

        // Does not match if base type does not match
        // NOLINTNEXTLINE(cata-ot-match)
        CHECK_FALSE( is_ot_match( "forest", oter_id( "forest_thick" ), ot_match_type::type ) );
        // NOLINTNEXTLINE(cata-ot-match)
        CHECK_FALSE( is_ot_match( "sub_station", oter_id( "sewer_sub_station" ), ot_match_type::type ) );
    }

    SECTION( "prefix match" ) {
        // Matches the complete string
        CHECK( is_ot_match( "forest", oter_id( "forest" ), ot_match_type::prefix ) );
        CHECK( is_ot_match( "forest_thick", oter_id( "forest_thick" ),
                            ot_match_type::prefix ) );

        // Prefix matches when an underscore separator exists
        CHECK( is_ot_match( "forest", oter_id( "forest_thick" ), ot_match_type::prefix ) );
        CHECK( is_ot_match( "underground", oter_id( "underground_sub_station" ), ot_match_type::prefix ) );

        // Prefix itself may contain underscores
        CHECK( is_ot_match( "sewer_end", oter_id( "sewer_end_north" ), ot_match_type::prefix ) );
        CHECK( is_ot_match( "test_forest_very", oter_id( "test_forest_very_thick" ),
                            ot_match_type::prefix ) );

        // Prefix does not match without an underscore separator
        CHECK_FALSE( is_ot_match( "fore", oter_id( "forest" ), ot_match_type::prefix ) );
        CHECK_FALSE( is_ot_match( "fore", oter_id( "forest_thick" ), ot_match_type::prefix ) );

        // Prefix does not match the middle or end
        CHECK_FALSE( is_ot_match( "sub", oter_id( "sewer_sub_station" ), ot_match_type::prefix ) );
        CHECK_FALSE( is_ot_match( "station", oter_id( "sewer_sub_station" ), ot_match_type::prefix ) );
    }

    SECTION( "contains match" ) {
        // Matches the complete string
        CHECK( is_ot_match( "forest", oter_id( "forest" ), ot_match_type::contains ) );
        CHECK( is_ot_match( "forest_thick", oter_id( "forest_thick" ),
                            ot_match_type::contains ) );

        // Matches the beginning/middle/end of an underscore-delimited id
        CHECK( is_ot_match( "sewer", oter_id( "sewer_sub_station" ), ot_match_type::contains ) );
        CHECK( is_ot_match( "sub", oter_id( "sewer_sub_station" ), ot_match_type::contains ) );
        CHECK( is_ot_match( "station", oter_id( "sewer_sub_station" ), ot_match_type::contains ) );

        // Matches the beginning/middle/end without undercores as well
        CHECK( is_ot_match( "sewe", oter_id( "sewer_sub_station" ), ot_match_type::contains ) );
        CHECK( is_ot_match( "er_su", oter_id( "sewer_sub_station" ), ot_match_type::contains ) );
        CHECK( is_ot_match( "_sub_", oter_id( "sewer_sub_station" ), ot_match_type::contains ) );
        CHECK( is_ot_match( "tion", oter_id( "sewer_sub_station" ), ot_match_type::contains ) );

        // Does not match if substring is not contained
        CHECK_FALSE( is_ot_match( "forest", oter_id( "sewer_sub_station" ), ot_match_type::contains ) );
        CHECK_FALSE( is_ot_match( "forestry", oter_id( "forest" ), ot_match_type::contains ) );
    }
}

TEST_CASE( "mutable_overmap_placement", "[overmap][slow]" )
{
    const overmap_special &special =
        *overmap_special_id( GENERATE( "test_crater", "test_microlab" ) );
    const city cit;

    constexpr int num_overmaps = 100;
    constexpr int num_trials_per_overmap = 100;

    global_variables &globvars = get_globals();
    globvars.clear_global_values();

    for( int j = 0; j < num_overmaps; ++j ) {
        // overmap objects are really large, so we don't want them on the
        // stack.  Use unique_ptr and put it on the heap
        std::unique_ptr<overmap> om = std::make_unique<overmap>( overmap_buffer, point_abs_om::zero );
        om_direction::type dir = om_direction::type::north;

        int successes = 0;

        for( int i = 0; i < num_trials_per_overmap; ++i ) {
            tripoint_om_omt try_pos( rng( 0, OMAPX - 1 ), rng( 0, OMAPY - 1 ), 0 );

            // This test can get very spammy, so abort once an error is
            // observed
            if( debug_has_error_been_observed() ) {
                return;
            }

            if( om->can_place_special( special, try_pos, dir, false ) ) {
                std::vector<tripoint_om_omt> placed_points =
                    om->place_special( special, try_pos, dir, cit, false, false );
                CHECK( !placed_points.empty() );
                ++successes;
            }
        }

        CAPTURE( special.id.str() );
        CHECK( successes > num_trials_per_overmap / 2 );
    }
}

TEST_CASE( "build_connection_start_tile_with_invalid_prev_dir_does_not_rotate_invalid",
           "[overmap][overmap_connection]" )
{
    std::unique_ptr<overmap> om = std::make_unique<overmap>( overmap_buffer, point_abs_om::zero );
    const point_om_omt start_pos( 20, 20 );
    const point_om_omt end_pos( 21, 20 );
    const point_om_omt north_road( 20, 19 );

    for( int dx = -2; dx <= 3; ++dx ) {
        for( int dy = -2; dy <= 2; ++dy ) {
            om->ter_set( tripoint_om_omt( start_pos + point( dx, dy ), 0 ), oter_id( "field" ) );
        }
    }
    om->ter_set( tripoint_om_omt( north_road, 0 ), oter_id( "road_ns" ) );

    pf::directed_path<point_om_omt> path;
    path.nodes.emplace_back( start_pos, om_direction::type::east );
    path.nodes.emplace_back( end_pos, om_direction::type::invalid );

    const overmap_connection &road = *overmap_connection_id( "local_road" );
    const std::string errors = capture_debugmsg_during( [&]() {
        om->build_connection( road, path, 0 );
    } );

    CHECK( errors.empty() );
    const oter_id start_ter = om->ter( tripoint_om_omt( start_pos, 0 ) );
    CHECK( road.has( start_ter ) );
    CHECK( start_ter->is_linear() );
    CHECK( om_lines::has_segment( start_ter->get_line(), om_direction::type::north ) );
    CHECK( om_lines::has_segment( start_ter->get_line(), om_direction::type::east ) );
}

TEST_CASE( "local_road_crosses_railroad_and_preserves_existing_crossing",
           "[overmap][overmap_connection][railroad]" )
{
    std::unique_ptr<overmap> om = std::make_unique<overmap>( overmap_buffer, point_abs_om::zero );
    for( int x = 10; x <= 30; ++x ) {
        for( int y = 10; y <= 30; ++y ) {
            om->ter_set( tripoint_om_omt( x, y, 0 ), oter_id( "field" ) );
        }
    }
    const overmap_connection &road = *overmap_connection_id( "local_road" );
    const overmap_connection &rail = *overmap_connection_id( "local_railroad" );

    // Straight N-S railroad at x=20.
    for( int y = 12; y <= 28; ++y ) {
        om->ter_set( tripoint_om_omt( 20, y, 0 ), oter_id( "railroad_ns" ) );
    }
    const pf::directed_path<point_om_omt> road_path =
        om->lay_out_connection( road, point_om_omt( 16, 20 ), point_om_omt( 24, 20 ), 0, false );
    REQUIRE_FALSE( road_path.nodes.empty() );
    om->build_connection( road, road_path, 0 );
    const oter_id crossed = om->ter( tripoint_om_omt( 20, 20, 0 ) );
    CHECK( crossed->type_is( oter_type_str_id( "railroad_level_crossing" ) ) );
    CHECK( om_direction::are_parallel( crossed->get_dir(), om_direction::type::north ) );
    CHECK( om_lines::has_segment( om->ter( tripoint_om_omt( 19, 20, 0 ) )->get_line(),
                                  om_direction::type::east ) );
    CHECK( om_lines::has_segment( om->ter( tripoint_om_omt( 21, 20, 0 ) )->get_line(),
                                  om_direction::type::west ) );

    // Existing railroad_level_crossing_north must be traversed E-W without overwriting,
    // and rejected when traversed N-S.
    om->ter_set( tripoint_om_omt( 20, 25, 0 ), oter_id( "railroad_level_crossing_north" ) );
    om->ter_set( tripoint_om_omt( 19, 25, 0 ), oter_id( "field" ) );
    om->ter_set( tripoint_om_omt( 21, 25, 0 ), oter_id( "field" ) );
    const pf::directed_path<point_om_omt> ew_path =
        om->lay_out_connection( road, point_om_omt( 19, 25 ), point_om_omt( 21, 25 ), 0, false );
    REQUIRE_FALSE( ew_path.nodes.empty() );
    om->build_connection( road, ew_path, 0 );
    CHECK( om->ter( tripoint_om_omt( 20, 25, 0 ) ) == oter_id( "railroad_level_crossing_north" ) );

    // Railroad must not overwrite a 4-way road intersection.
    for( int x = 12; x <= 28; ++x ) {
        om->ter_set( tripoint_om_omt( x, 15, 0 ), oter_id( "field" ) );
    }
    om->ter_set( tripoint_om_omt( 20, 15, 0 ), oter_id( "road_nesw" ) );
    const pf::directed_path<point_om_omt> rail_path =
        om->lay_out_connection( rail, point_om_omt( 17, 15 ), point_om_omt( 23, 15 ), 0, false );
    for( const auto &node : rail_path.nodes ) {
        CHECK( node.pos != point_om_omt( 20, 15 ) );
    }
    CHECK( om->ter( tripoint_om_omt( 20, 15, 0 ) ) == oter_id( "road_nesw" ) );
}

TEST_CASE( "enumerate_items", "[.]" )
{
    for( const itype *id : Item_factory::find(
    []( const itype & type ) -> bool {
    return !!type.gun;
} ) ) {
        printf( "%s ", id->gun->skill_used.str().c_str() );
        printf( "%s\n", id->get_id().str().c_str() );
    }
}

