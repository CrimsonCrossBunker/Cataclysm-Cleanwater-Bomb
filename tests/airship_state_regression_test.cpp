#include "avatar.h"
#include "domains/systems/calendar.h"
#include "cata_catch.h"
#include "domains/systems/cata_scope_helpers.h"
#include "domains/systems/coordinates.h"
#include "domains/systems/debug.h"
#include "game.h"
#include "item.h"
#include "legacy_frontends/legacy_world_globals.h"
#include "domains/map/map.h"
#include "domains/map/map_helpers.h"
#include "map_helpers_tests.h"
#include "domains/creatures/monster.h"
#include "player_helpers.h"
#include "domains/map/point.h"
#include "domains/systems/type_id.h"
#include "domains/systems/units.h"
#include "domains/vehicles/vehicle.h"
#include "domains/vehicles/vpart_position.h"
#include "domains/vehicles/vpart_range.h"
#include "domains/map/map_destruction_ops.h"
#include "domains/map/map_items_ops.h"
#include "domains/map/map_vehicle_ops.h"
#include "domains/map/map_world_ops.h"

TEST_CASE( "airborne_vehicle_carries_tied_animal", "[vehicle][regression][airship_rider]" )
{
    clear_map( -2, 2 );
    clear_avatar();
    map &here = get_map();
    const tripoint_bub_ms seat( 60, 60, 1 );
    ccb::domains::maps::vertical_shift( here,  seat.z() );
    on_out_of_scope restore_level( [&]() {
        ccb::domains::maps::vertical_shift( here,  0 );
        clear_map( -2, 2 );
    } );
    for( int z = 1; z <= 2; ++z ) {
        for( int x = 58; x <= 65; ++x ) {
            for( int y = 58; y <= 62; ++y ) {
                here.ter_set( tripoint_bub_ms( x, y, z ), ter_id( "t_open_air" ) );
            }
        }
    }
    vehicle *veh = here.add_vehicle( vproto_id( "bicycle" ), seat, 0_degrees, 0,
                                     veh_spawn_status::UNDAMAGED );
    REQUIRE( veh != nullptr );
    monster &cow = spawn_test_monster( "mon_cow", seat );
    cow.add_effect( efftype_id( "tied" ), 1_turns, true );
    REQUIRE( veh->get_riders().size() == 1 );
    const int seat_part = veh->get_riders().front().prt;
    tripoint_rel_ms movement = tripoint_rel_ms::above;
    SECTION( "takeoff" ) {}
    SECTION( "horizontal_flight" ) {
        movement = tripoint_rel_ms::east;
    }
    SECTION( "descent" ) {
        movement = tripoint_rel_ms::below;
    }
    REQUIRE( ccb::domains::maps::displace_vehicle( here,  *veh, movement ) );
    CHECK( cow.pos_bub( here ) == veh->bub_part_pos( here, seat_part ) );
    CHECK( cow.pos_bub( here ).z() == seat.z() + movement.z() );
    CHECK( cow.has_effect( efftype_id( "tied" ) ) );
    // Normal gravity checks after the displacement must see the moved deck.
    cow.gravity_check( &here );
    CHECK( cow.pos_bub( here ) == veh->bub_part_pos( here, seat_part ) );
    REQUIRE( ccb::domains::maps::displace_vehicle( here,  *veh, tripoint_rel_ms::east ) );
    CHECK( cow.pos_bub( here ) == veh->bub_part_pos( here, seat_part ) );
}

TEST_CASE( "airborne_vehicle_supports_unboarded_character_above_monster", "[vehicle][regression]" )
{
    clear_map( -2, 1 );
    clear_avatar();
    map &here = get_map();
    avatar &you = get_avatar();
    const tripoint_bub_ms seat( 60, 60, 1 );
    ccb::domains::maps::vertical_shift( here,  seat.z() );
    on_out_of_scope restore_level( [&]() {
        ccb::domains::maps::vertical_shift( here,  0 );
        clear_map( -2, 1 );
    } );
    here.ter_set( seat, ter_id( "t_open_air" ) );
    vehicle *veh = here.add_vehicle( vproto_id( "bicycle" ), seat, 0_degrees, 0,
                                     veh_spawn_status::UNDAMAGED );
    REQUIRE( veh != nullptr );
    REQUIRE( ccb::domains::maps::has_vehicle_floor( here,  seat ) );
    // Moving between vehicle parts temporarily clears in_vehicle.
    you.setpos( here, seat, false );
    spawn_test_monster( "mon_zombie", seat + tripoint::below );
    REQUIRE_FALSE( you.body_state().in_vehicle );
    const tripoint_abs_ms original = you.pos_abs();
    CHECK_FALSE( ccb::domains::maps::try_fall( here,  seat, &you ) );
    CHECK( you.pos_abs() == original );
    ccb::domains::maps::board_vehicle( here,  seat, &you );
    you.body_state().controlling_vehicle = true;
    CHECK( capture_debugmsg_during( [&]() {
        ccb::domains::maps::board_vehicle( here,  seat, &you );
    } ).empty() );
    CHECK( you.body_state().controlling_vehicle );
    CHECK( veh->is_passenger( you ) );
    ccb::domains::maps::unboard_vehicle( here,  you.pos_bub() );
    you.setpos( here, tripoint_bub_ms( 61, 60, 0 ) );
}

TEST_CASE( "appliance_connections_skip_submaps_left_behind_by_shift", "[map][vehicle][regression]" )
{
    clear_map();
    map &here = get_map();
    const tripoint_bub_ms edge( 6, 0, 0 );
    here.add_item( edge, item( itype_id( "disinfectant" ) ) );
    ccb::domains::maps::update_submaps_with_active_items( here );
    const tripoint_abs_sm old_submap = project_to<coords::sm>( here.get_abs( edge ) );
    REQUIRE( here.get_submaps_with_active_items().count( old_submap ) == 1 );
    here.shift( point_rel_sm( 0, 1 ) );
    on_out_of_scope restore_map( [&]() {
        here.shift( point_rel_sm( 0, -1 ) );
        clear_map();
    } );
    REQUIRE_FALSE( here.inbounds( project_to<coords::ms>( old_submap ) ) );
    vehicle grid( vproto_id( "none" ) );
    CHECK( capture_debugmsg_during( [&]() {
        CHECK( ccb::domains::maps::item_network_connections( here,  &grid ).empty() );
    } ).empty() );
}
