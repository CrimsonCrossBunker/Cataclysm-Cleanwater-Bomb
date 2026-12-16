#include <map>
#include <vector>

#include "activities/activity_actor_definitions.h"
#include "avatar.h"
#include "cata_catch.h"
#include "domains/crafting/construction.h"
#include "domains/systems/coordinates.h"
#include "item.h"
#include "legacy_frontends/legacy_world_globals.h"
#include "domains/map/map.h"
#include "domains/map/map_helpers.h"
#include "activities/player_activity.h"
#include "player_helpers.h"
#include "domains/map/point.h"
#include "domains/crafting/requirements.h"
#include "domains/systems/type_id.h"
#include "domains/systems/units.h"
#include "domains/map/map_world_ops.h"

static const construction_str_id construction_constr_metal_gangway( "constr_metal_gangway" );
static const itype_id itype_2x4( "2x4" );
static const itype_id itype_nail( "nail" );
static const itype_id itype_splinter( "splinter" );
static const itype_id itype_steel_plate( "steel_plate" );
static const ter_str_id ter_t_floor( "t_floor" );
static const ter_str_id ter_t_open_air( "t_open_air" );

TEST_CASE( "gangways_have_working_deconstruction_recipes", "[construction][gangway]" )
{
    const bool metal = GENERATE( false, true );
    CAPTURE( metal );
    clear_avatar();
    clear_map( -2, 1 );
    map &here = get_map();
    avatar &you = get_avatar();
    const tripoint_bub_ms standing( 60, 60, 1 );
    const tripoint_bub_ms bridge( 61, 60, 1 );
    here.ter_set( standing, ter_t_floor );
    you.setpos( here, standing );
    const construction_str_id id( metal ? "constr_remove_st_gangway" : "constr_remove_wd_gangway" );
    REQUIRE( id.is_valid() );
    const construction &con = id.obj();
    CHECK( con.group == construction_group_str_id( metal ? "remove_metal_floor" : "remove_floor" ) );
    CHECK( con.time == 180000 );
    CHECK( con.requirements.is_valid() );
    here.ter_set( bridge, ter_t_floor );
    CHECK_FALSE( can_construct( here, con, bridge ) );
    here.ter_set( bridge, ter_str_id( metal ? "t_floor_metal_gangway" : "t_floor_wooden_gangway" ) );
    REQUIRE( can_construct( here, con, bridge ) );
    partial_con partial;
    partial.id = id.id();
    ccb::domains::maps::partial_con_set( here,  bridge, partial );
    build_construction_activity_actor actor( here.get_abs( bridge ) );
    player_activity activity;
    actor.complete_construction( activity, you );
    CHECK( here.ter( bridge ) == ter_t_open_air );
    CHECK( ccb::domains::maps::partial_con_at( here,  bridge ) == nullptr );
    CHECK( here.ter( standing ) == ter_t_floor );
    CHECK( you.pos_bub() == standing );
    CHECK_FALSE( can_construct( here, con, bridge ) );

    std::map<itype_id, int> salvage;
    for( const item &it : here.i_at( standing ) ) {
        salvage[it.typeId()] += it.count_by_charges() ? it.charges : 1;
    }
    if( metal ) {
        const construction &build = construction_constr_metal_gangway.obj();
        const auto &components = build.requirements->get_components();
        REQUIRE( components.size() == 1 );
        REQUIRE( components.front().size() == 1 );
        CHECK( components.front().front().type == itype_steel_plate );
        CHECK( components.front().front().count == 2 );
        CHECK( salvage[itype_steel_plate] >= 1 );
        CHECK( salvage[itype_steel_plate] <= components.front().front().count );
        CHECK( item( itype_steel_plate ).weight() * salvage[itype_steel_plate] <=
               item( itype_steel_plate ).weight() * 2 );
        CHECK( salvage.size() == 1 );
    } else {
        CHECK( salvage[itype_splinter] >= 2 );
        CHECK( salvage[itype_splinter] <= 32 );
        CHECK( salvage[itype_2x4] <= 8 );
        CHECK( salvage[itype_nail] >= 5 );
        CHECK( salvage[itype_nail] <= 10 );
    }
}

TEST_CASE( "roofed_constructions_add_above_roof_only_over_open_air", "[construction][roof]" )
{
    clear_avatar();
    clear_map( -2, OVERMAP_HEIGHT );
    map &here = get_map();
    avatar &you = get_avatar();
    you.setpos( here, tripoint_bub_ms( 60, 62, 0 ), false );

    auto complete_at = [&]( const std::string & cid, const tripoint_bub_ms & p ) {
        const construction_str_id id( cid );
        REQUIRE( id.is_valid() );
        partial_con partial;
        partial.id = id.id();
        ccb::domains::maps::partial_con_set( here, p, partial );
        build_construction_activity_actor actor( here.get_abs( p ) );
        player_activity activity;
        actor.complete_construction( activity, you );
    };

    const tripoint_bub_ms p_wall( 60, 60, 0 );
    const tripoint_bub_ms p_floor( 61, 60, 0 );
    const tripoint_bub_ms p_door_frame( 62, 60, 0 );
    const tripoint_bub_ms p_door( 63, 60, 0 );
    const tripoint_bub_ms p_window( 64, 60, 0 );
    const tripoint_bub_ms p_junk_floor( 65, 60, 0 );
    const tripoint_bub_ms p_existing_above( 66, 60, 0 );
    for( int x = 60; x <= 66; ++x ) {
        here.ter_set( tripoint_bub_ms( x, 60, 0 ), ter_id( "t_dirt" ) );
        here.ter_set( tripoint_bub_ms( x, 60, 1 ), ter_t_open_air );
    }
    here.ter_set( p_wall, ter_id( "t_wall_half" ) );
    here.ter_set( p_door, ter_id( "t_door_frame" ) );
    here.ter_set( p_existing_above, ter_id( "t_wall_half" ) );
    here.ter_set( p_existing_above + tripoint::above, ter_t_floor );

    complete_at( "constr_wall_wood", p_wall );
    complete_at( "constr_floor", p_floor );
    complete_at( "constr_door_frame", p_door_frame );
    complete_at( "constr_door", p_door );
    complete_at( "constr_window_empty", p_window );
    complete_at( "constr_junk_floor", p_junk_floor );
    complete_at( "constr_wall_wood", p_existing_above );

    CHECK( here.ter( p_wall + tripoint::above ) == ter_id( "t_wood_roof" ) );
    CHECK( here.ter( p_floor + tripoint::above ) == ter_id( "t_wood_treated_roof" ) );
    CHECK( here.ter( p_door_frame + tripoint::above ) == ter_id( "t_wood_roof" ) );
    CHECK( here.ter( p_door + tripoint::above ) == ter_id( "t_wood_roof" ) );
    CHECK( here.ter( p_window + tripoint::above ) == ter_id( "t_flat_roof" ) );
    CHECK( here.ter( p_junk_floor + tripoint::above ) == ter_id( "t_metal_flat_roof" ) );
    CHECK( here.ter( p_existing_above + tripoint::above ) == ter_t_floor );

    const tripoint_bub_ms p_top( 60, 61, OVERMAP_HEIGHT );
    here.ter_set( p_top, ter_id( "t_wall_half" ) );
    you.setpos( here, tripoint_bub_ms( 60, 62, OVERMAP_HEIGHT ), false );
    complete_at( "constr_wall_wood", p_top );
    CHECK( here.ter( p_top ) == ter_id( "t_wall_wood" ) );
}
