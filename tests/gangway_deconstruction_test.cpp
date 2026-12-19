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

TEST_CASE( "z_transition_stairs_and_ladders_can_be_deconstructed_with_paired_cleanup",
           "[construction][zlevel][deconstruct]" )
{
    clear_avatar();
    clear_map( -2, 2 );
    map &here = get_map();
    avatar &you = get_avatar();

    auto complete_at = [&]( const std::string & cid, const tripoint_bub_ms & p ) {
        const construction_str_id id( cid );
        REQUIRE( id.is_valid() );
        REQUIRE( can_construct( here, id.obj(), p ) );
        partial_con partial;
        partial.id = id.id();
        ccb::domains::maps::partial_con_set( here, p, partial );
        build_construction_activity_actor actor( here.get_abs( p ) );
        player_activity activity;
        actor.complete_construction( activity, you );
    };

    const construction_str_id deconstruct_id( "constr_deconstruct" );
    REQUIRE( deconstruct_id.is_valid() );

    SECTION( "outdoor_and_indoor_stairs_down_restore_ground_or_floor" ) {
        const tripoint_bub_ms standing( 60, 62, 0 );
        const tripoint_bub_ms out_top( 60, 60, 0 );
        const tripoint_bub_ms out_bot( 60, 60, -1 );
        const tripoint_bub_ms in_top( 62, 60, 0 );
        const tripoint_bub_ms in_bot( 62, 60, -1 );

        here.ter_set( standing, ter_id( "t_dirt" ) );
        you.setpos( here, standing );

        here.ter_set( out_top, ter_id( "t_stairs_down" ) );
        here.ter_set( out_top + tripoint::above, ter_t_open_air );
        here.ter_set( out_bot, ter_id( "t_stairs_up" ) );

        here.ter_set( in_top, ter_id( "t_stairs_down" ) );
        here.ter_set( in_top + tripoint::above, ter_id( "t_flat_roof" ) );
        here.ter_set( in_bot, ter_id( "t_stairs_up" ) );

        CHECK( can_construct( here, deconstruct_id.obj(), out_top ) );
        complete_at( "constr_remove_stairs_down", out_top );
        CHECK( here.ter( out_top ) == ter_id( "t_dirt" ) );
        CHECK( here.ter( out_bot ) == ter_id( "t_rock_floor" ) );
        CHECK_FALSE( here.i_at( standing ).empty() );

        complete_at( "constr_deconstruct", in_top );
        CHECK( here.ter( in_top ) == ter_t_floor );
        CHECK( here.ter( in_bot ) == ter_id( "t_rock_floor" ) );
        CHECK_FALSE( here.i_at( in_top ).empty() );
    }

    SECTION( "roofless_balcony_stairs_and_underground_mine_stairs" ) {
        const tripoint_bub_ms upper_stand( 64, 61, 1 );
        const tripoint_bub_ms upper_stair( 64, 60, 1 );
        const tripoint_bub_ms lower_stair( 64, 60, 0 );
        here.ter_set( upper_stand, ter_id( "t_floor_noroof" ) );
        here.ter_set( upper_stair, ter_id( "t_stairs_down_no_roof" ) );
        here.ter_set( upper_stair + tripoint::above, ter_t_open_air );
        here.ter_set( lower_stair, ter_id( "t_stairs_up" ) );
        you.setpos( here, upper_stand );

        complete_at( "constr_remove_stairs_down", upper_stair );
        CHECK( here.ter( upper_stair ) == ter_id( "t_floor_noroof" ) );
        CHECK( here.ter( lower_stair ) == ter_t_floor );

        const tripoint_bub_ms deep_stand( 66, 61, -2 );
        const tripoint_bub_ms mine_bot( 66, 60, -2 );
        const tripoint_bub_ms mine_top( 66, 60, -1 );
        here.ter_set( deep_stand, ter_id( "t_rock_floor" ) );
        here.ter_set( mine_bot, ter_id( "t_stairs_up" ) );
        here.ter_set( mine_top, ter_id( "t_stairs_down" ) );
        you.setpos( here, deep_stand );

        complete_at( "constr_remove_stairs_up", mine_bot );
        CHECK( here.ter( mine_bot ) == ter_id( "t_rock_floor" ) );
        CHECK( here.ter( mine_top ) == ter_id( "t_rock_floor" ) );
    }

    SECTION( "bidirectional_mine_ladder_clears_selected_leg_cleanly" ) {
        const tripoint_bub_ms mid_stand( 68, 61, -1 );
        const tripoint_bub_ms lad_top( 68, 60, 0 );
        const tripoint_bub_ms lad_mid( 68, 60, -1 );
        const tripoint_bub_ms lad_bot( 68, 60, -2 );
        here.ter_set( mid_stand, ter_id( "t_rock_floor" ) );
        here.ter_set( lad_top + tripoint::above, ter_t_open_air );
        here.ter_set( lad_top, ter_id( "t_ladder_down" ) );
        here.ter_set( lad_mid, ter_id( "t_ladder_up_down" ) );
        here.ter_set( lad_bot, ter_id( "t_ladder_up" ) );
        you.setpos( here, mid_stand );

        complete_at( "constr_remove_downward_ladder_updown", lad_mid );
        CHECK( here.ter( lad_mid ) == ter_id( "t_ladder_up" ) );
        CHECK( here.ter( lad_bot ) == ter_id( "t_rock_floor" ) );
        CHECK( here.ter( lad_top ) == ter_id( "t_ladder_down" ) );

        complete_at( "constr_remove_ladder_single", lad_mid );
        CHECK( here.ter( lad_mid ) == ter_id( "t_rock_floor" ) );
        CHECK( here.ter( lad_top ) == ter_id( "t_dirt" ) );
    }
}

TEST_CASE( "z_transition_ramps_can_be_deconstructed_with_paired_cleanup",
           "[construction][zlevel][deconstruct]" )
{
    clear_avatar();
    clear_map( -2, 2 );
    map &here = get_map();
    avatar &you = get_avatar();

    auto complete_at = [&]( const std::string & cid, const tripoint_bub_ms & p ) {
        const construction_str_id id( cid );
        REQUIRE( id.is_valid() );
        REQUIRE( can_construct( here, id.obj(), p ) );
        partial_con partial;
        partial.id = id.id();
        ccb::domains::maps::partial_con_set( here, p, partial );
        build_construction_activity_actor actor( here.get_abs( p ) );
        player_activity activity;
        actor.complete_construction( activity, you );
    };

    const tripoint_bub_ms low_stand( 60, 62, 0 );
    const tripoint_bub_ms earth_low( 60, 60, 0 );
    const tripoint_bub_ms earth_low_top( 60, 60, 1 );
    const tripoint_bub_ms earth_high( 61, 60, 0 );
    const tripoint_bub_ms earth_high_top( 61, 60, 1 );
    const tripoint_bub_ms high_stand( 62, 60, 1 );

    here.ter_set( low_stand, ter_id( "t_dirt" ) );
    here.ter_set( earth_low, ter_id( "t_earth_ramp_up_low" ) );
    here.ter_set( earth_low_top, ter_id( "t_earth_ramp_down_low" ) );
    here.ter_set( earth_high, ter_id( "t_earth_ramp_up_high" ) );
    here.ter_set( earth_high_top, ter_id( "t_earth_ramp_down_high" ) );
    here.ter_set( high_stand, ter_t_floor );

    you.setpos( here, low_stand );
    here.furn_set( earth_high_top, furn_id( "f_crate_c" ), false, false, true );
    const construction_str_id earth_ramp_con( "constr_remove_earth_ramp" );
    REQUIRE( earth_ramp_con.is_valid() );
    CHECK_FALSE( can_construct( here, earth_ramp_con.obj(), earth_high ) );
    here.furn_set( earth_high_top, furn_str_id::NULL_ID() );

    complete_at( "constr_remove_earth_ramp", earth_low );
    CHECK( here.ter( earth_low ) == ter_id( "t_dirt" ) );
    CHECK( here.ter( earth_low_top ) == ter_t_open_air );

    you.setpos( here, high_stand );
    complete_at( "constr_deconstruct", earth_high_top );
    CHECK( here.ter( earth_high_top ) == ter_t_open_air );
    CHECK( here.ter( earth_high ) == ter_id( "t_dirt" ) );
    CHECK( here.i_at( earth_high_top ).empty() );
    CHECK_FALSE( here.i_at( high_stand ).empty() );

    const tripoint_bub_ms conc_stand( 63, 60, 1 );
    const tripoint_bub_ms conc_bot( 64, 60, 0 );
    const tripoint_bub_ms conc_top( 64, 60, 1 );
    here.ter_set( conc_stand, ter_t_floor );
    here.ter_set( conc_bot, ter_id( "t_concrete_ramp_up_low" ) );
    here.ter_set( conc_top, ter_id( "t_concrete_ramp_down_low" ) );
    you.setpos( here, conc_stand );
    complete_at( "constr_remove_concrete_ramp", conc_top );
    CHECK( here.ter( conc_top ) == ter_t_open_air );
    CHECK( here.ter( conc_bot ) == ter_id( "t_dirt" ) );

    for( const std::string &cid : {
        std::string( "constr_remove_road_ramp" ),
        std::string( "constr_remove_railroad_ramp" ),
        std::string( "constr_remove_slope" )
    } ) {
        CHECK( construction_str_id( cid ).is_valid() );
    }
}
