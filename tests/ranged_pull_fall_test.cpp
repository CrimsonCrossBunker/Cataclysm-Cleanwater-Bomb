#include "domains/character/bodypart.h"
#include "cata_catch.h"
#include "domains/systems/cata_scope_helpers.h"
#include "domains/character/character.h"
#include "domains/systems/coordinates.h"
#include "domains/creatures/creature_tracker.h"
#include "domains/systems/debug.h"
#include "domains/game/do_turn_internal.h"
#include "game.h"
#include "item.h"
#include "legacy_frontends/legacy_world_globals.h"
#include "domains/map/map.h"
#include "domains/map/map_destruction_ops.h"
#include "domains/map/map_helpers.h"
#include "map_helpers_tests.h"
#include "domains/creatures/mattack_actors.h"
#include "domains/creatures/monster.h"
#include "domains/creatures/mtype.h"
#include "player_helpers.h"
#include "domains/map/point.h"
#include "domains/systems/type_id.h"
#include "domains/map/map_world_ops.h"

TEST_CASE( "ranged_pull_from_above_lands_on_ground_at_map_boundary", "[mattack][grab][zlevel]" )
{
    clear_map( -2, 1 );
    clear_avatar();
    map &here = get_map();
    Character &you = get_player_character();
    const int x = GENERATE( 60, 65, 71 );
    const tripoint_bub_ms start( x, 65, 1 );
    for( int tx = 50; tx <= 80; ++tx ) {
        for( int ty = 60; ty <= 70; ++ty ) {
            here.ter_set( tripoint_bub_ms( tx, ty, 0 ), ter_id( "t_dirt" ) );
            here.ter_set( tripoint_bub_ms( tx, ty, 1 ), ter_id( "t_open_air" ) );
        }
    }
    here.ter_set( start, ter_id( "t_floor" ) );
    ccb::domains::maps::vertical_shift( here,  1 );
    you.setpos( here, start );
    on_out_of_scope cleanup( [&]() {
        ccb::domains::maps::vertical_shift( here,  0 );
        you.setpos( here, tripoint_bub_ms( 60, 60, 0 ), false );
        clear_map( -2, 1 );
    } );
    const int direction = GENERATE( -1, 1 );
    CAPTURE( x, direction );
    monster &puller = spawn_test_monster( "mon_debug_puller_strong",
                                          start + tripoint( direction * 2, 0, -1 ) );
    melee_actor attack = dynamic_cast<const melee_actor &>(
                             *puller.type->special_attacks.at( "ranged_pull" ) );
    attack.range = 6;
    attack.grab_data.pull_chance = 100;
    attack.grab_data.pull_weight_ratio = 100;
    const tripoint_abs_ms before = you.pos_abs();
    attack.do_grab( puller, &you, bodypart_id( "torso" ) );
    CHECK( you.pos_abs().xy() != before.xy() );
    CHECK( you.posz() == 0 );
    CHECK( here.get_abs_sub().z() == you.posz() );
    CHECK( here.ter( you.pos_bub( here ) ) == ter_id( "t_dirt" ) );
}

TEST_CASE( "stacked_air_furniture_holds_items_until_support_removed", "[map][zlevel][falling]" )
{
    clear_map( -2, 2 );
    clear_avatar();
    map &here = get_map();
    get_player_character().setpos( here, tripoint_bub_ms( 55, 55, 0 ), false );

    const tripoint_bub_ms shelf_base( 60, 60, 0 );
    const tripoint_bub_ms shelf_top( 60, 60, 1 );
    const tripoint_bub_ms safe_base( 62, 60, 0 );
    const tripoint_bub_ms safe_top( 62, 60, 1 );

    here.ter_set( shelf_base, ter_id( "t_floor" ) );
    here.ter_set( shelf_top, ter_id( "t_open_air" ) );
    here.furn_set( shelf_base, furn_id( "f_warehouse_shelf" ) );
    here.furn_set( shelf_top, furn_id( "f_warehouse_shelf" ), false, false, true );
    here.add_item_or_charges( shelf_top, item( itype_id( "2x4" ) ) );

    here.ter_set( safe_base, ter_id( "t_floor" ) );
    here.ter_set( safe_top, ter_id( "t_open_air" ) );
    here.furn_set( safe_base, furn_id( "f_warehouse_shelf" ) );
    here.furn_set( safe_top, furn_id( "f_safe_c" ), false, false, true );
    here.add_item_or_charges( safe_top, item( itype_id( "rock" ) ) );

    ccb::domains::maps::process_falling( here );

    CHECK( here.furn( shelf_top ) == furn_id( "f_warehouse_shelf" ) );
    CHECK( here.i_at( shelf_top ).size() == 1 );
    CHECK( here.i_at( shelf_base ).empty() );

    CHECK( here.furn( safe_top ) == furn_id( "f_safe_c" ) );
    CHECK( here.i_at( safe_top ).size() == 1 );
    CHECK( here.i_at( safe_base ).empty() );

    here.furn_set( shelf_base, furn_str_id::NULL_ID() );
    here.furn_set( safe_base, furn_str_id::NULL_ID() );
    ccb::domains::maps::process_falling( here );

    CHECK( here.i_at( shelf_top ).empty() );
    CHECK( here.i_at( shelf_base ).size() == 1 );
    CHECK( here.i_at( safe_top ).empty() );
    CHECK( here.i_at( safe_base ).size() == 1 );
}

TEST_CASE( "falling_onto_impassable_shelf_slides_or_avoids_embedding", "[map][zlevel][falling]" )
{
    clear_map( -2, 1 );
    clear_avatar();
    map &here = get_map();
    Character &you = get_player_character();
    you.setpos( here, tripoint_bub_ms( 55, 55, 0 ), false );

    for( int tx = 56; tx <= 64; ++tx ) {
        for( int ty = 56; ty <= 64; ++ty ) {
            here.ter_set( tripoint_bub_ms( tx, ty, 0 ), ter_id( "t_floor" ) );
        }
    }
    const tripoint_bub_ms pit_top( 60, 60, 0 );
    const tripoint_bub_ms pit_bottom( 60, 60, -1 );
    here.ter_set( pit_top, ter_id( "t_open_air" ) );

    SECTION( "open_basement_around_shelf_slides_monster_alive" ) {
        for( int tx = 58; tx <= 62; ++tx ) {
            for( int ty = 58; ty <= 62; ++ty ) {
                here.ter_set( tripoint_bub_ms( tx, ty, -1 ), ter_id( "t_dirt" ) );
            }
        }
        here.furn_set( pit_bottom, furn_id( "f_warehouse_shelf" ) );

        monster &mon = spawn_test_monster( "mon_zombie", pit_top );
        mon.gravity_check( &here );

        CHECK_FALSE( mon.is_dead() );
        CHECK( mon.posz() == -1 );
        CHECK( mon.pos_bub( here ) != pit_bottom );
        CHECK_FALSE( here.impassable( mon.pos_bub( here ) ) );
    }

    SECTION( "plugged_1x1_shelf_pit_neither_embeds_nor_drops_loot" ) {
        for( const tripoint_bub_ms &pt : here.points_in_radius( pit_bottom, 3 ) ) {
            here.ter_set( pt, ter_id( "t_rock" ) );
        }
        here.ter_set( pit_bottom, ter_id( "t_dirt" ) );
        here.furn_set( pit_bottom, furn_id( "f_warehouse_shelf" ) );

        monster &mon = spawn_test_monster( "mon_zombie", pit_top );
        mon.gravity_check( &here );

        CHECK_FALSE( mon.is_dead() );
        CHECK( mon.posz() == 0 );
        CHECK( here.i_at( pit_bottom ).empty() );

        do_turn_detail::monmove( g->runtime(), you );
        CHECK( here.i_at( pit_bottom ).empty() );
    }
}

TEST_CASE( "relocate_stuck_monster_drops_no_corpse_or_loot", "[monster][zlevel]" )
{
    clear_map( -2, 1 );
    clear_avatar();
    map &here = get_map();
    Character &you = get_player_character();
    you.setpos( here, tripoint_bub_ms( 55, 55, 0 ), false );

    const tripoint_bub_ms trapped( 65, 65, -1 );
    for( const tripoint_bub_ms &pt : here.points_in_radius( trapped, 3 ) ) {
        here.ter_set( pt, ter_id( "t_rock" ) );
    }

    monster &mon = spawn_test_monster( "mon_zombie", tripoint_bub_ms( 58, 58, 0 ) );
    mon.setpos( here, trapped );
    REQUIRE_FALSE( debug_has_error_been_observed() );
    do_turn_detail::monmove( g->runtime(), you );
    CHECK_FALSE( debug_has_error_been_observed() );

    CHECK( mon.is_dead() );
    for( const tripoint_bub_ms &pt : here.points_in_radius( trapped, 3 ) ) {
        CHECK( here.i_at( pt ).empty() );
    }
}
