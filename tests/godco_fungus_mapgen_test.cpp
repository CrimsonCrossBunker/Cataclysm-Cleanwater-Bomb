#include <functional>
#include <string>

#include "avatar.h"
#include "cata_catch.h"
#include "domains/character/char_progression_social_ops.h"
#include "domains/character/character_id.h"
#include "domains/map/map.h"
#include "domains/map/map_helpers.h"
#include "domains/map/mapbuffer.h"
#include "domains/map/tinymap.h"
#include "domains/missions/mission.h"
#include "domains/systems/cata_scope_helpers.h"
#include "domains/systems/coordinates.h"
#include "domains/systems/debug.h"
#include "domains/systems/overmapbuffer.h"
#include "domains/systems/type_id.h"
#include "domains/worldgen/omdata.h"
#include "domains/worldgen/overmap.h"
#include "game.h"
#include "legacy_frontends/legacy_world_globals.h"
#include "map_helpers_tests.h"
#include "player_helpers.h"

static const furn_str_id furn_f_thistle( "f_thistle" );
static const mission_type_id mission_godco_greenwood_1( "MISSION_GODCO_GREENWOOD_1" );
static const oter_str_id oter_field( "field" );
static const oter_str_id oter_forest( "forest" );
static const ter_str_id ter_t_grass( "t_grass" );

TEST_CASE( "godco_fungus_mission_clears_preexisting_weeds", "[mapgen][mission]" )
{
    REQUIRE( g != nullptr );
    const mission_type *const definition = mission_type::get( mission_godco_greenwood_1 );
    REQUIRE( definition != nullptr );
    REQUIRE( definition->id == mission_godco_greenwood_1 );
    REQUIRE( definition->start );

    const tripoint_abs_omt player_omt( 90, 90, 0 );
    const tripoint_abs_omt target_omt( 115, 90, 0 );
    const tripoint_abs_omt outside_omt( 116, 91, 0 );

    const auto reset_clean_world = [player_omt]() {
        get_missions().clear_all();
        ccb::domains::character::reset_all_missions( get_avatar() );
        clear_creatures();
        clear_npcs();
        overmap_buffer.clear();
        MAPBUFFER.clear();
        get_map() = map();
        get_map().bind_world( &g->runtime() );
        overmap_special_batch empty_specials( point_abs_om{} );
        overmap_buffer.create_custom_overmap( point_abs_om{}, empty_specials );
        get_map().load( project_to<coords::sm>( player_omt ), false );
        clear_avatar();
        get_avatar().move_to( project_to<coords::ms>( player_omt ) );
    };

    const on_out_of_scope cleanup( [&]() {
        reset_clean_world();
    } );
    reset_clean_world();

    // Ensure target_omt is the sole matching "field" at >= min_distance (20) on the existing overmap.
    for( int x = 0; x < OMAPX; ++x ) {
        for( int y = 0; y < OMAPY; ++y ) {
            overmap_buffer.ter_set( tripoint_abs_omt( x, y, 0 ), oter_forest.id() );
        }
    }
    overmap_buffer.ter_set( target_omt, oter_field.id() );

    const tripoint_omt_ms target( 21, 21, 0 );
    const tripoint_omt_ms outside( 6, 6, 0 );
    {
        tinymap target_map( &g->runtime() );
        target_map.main_cleanup_override( false );
        target_map.load( target_omt, false );
        for( const tripoint_omt_ms &p : target_map.points_on_zlevel() ) {
            target_map.i_clear( p );
        }
        target_map.ter_set( target, ter_t_grass );
        target_map.furn_set( target, furn_f_thistle );

        tinymap outside_map( &g->runtime() );
        outside_map.main_cleanup_override( false );
        outside_map.load( outside_omt, false );
        outside_map.furn_set( outside, furn_f_thistle );
    }

    avatar &player = get_avatar();
    mission *const assigned = get_missions().reserve_new(
                                  mission_godco_greenwood_1, character_id() );
    REQUIRE( assigned != nullptr );
    const std::string diagnostics = capture_debugmsg_during( [&assigned, &player]() {
        assigned->assign( player );
    } );
    INFO( diagnostics );
    CHECK( diagnostics.empty() );
    REQUIRE( assigned->has_target() );
    CHECK( assigned->get_target() == target_omt );

    tinymap target_map( &g->runtime() );
    target_map.main_cleanup_override( false );
    target_map.load( target_omt, false );
    tinymap outside_map( &g->runtime() );
    outside_map.main_cleanup_override( false );
    outside_map.load( outside_omt, false );
    CHECK( target_map.furn( target ) != furn_f_thistle );
    CHECK( outside_map.furn( outside ) == furn_f_thistle );
}

