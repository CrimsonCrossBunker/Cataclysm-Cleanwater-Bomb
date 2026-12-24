#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "domains/game/action.h"
#include "activities/travel_activity.h"
#include "avatar.h"
#include "domains/character/avatar_action.h"
#include "cata_catch.h"
#include "domains/systems/cata_scope_helpers.h"
#include "domains/systems/coordinates.h"
#include "domains/map/cuboid_rectangle.h"
#include "domains/systems/enums.h"
#include "game.h"
#include "domains/game/sim_world.h"
#include "legacy_frontends/legacy_world_globals.h"
#include "domains/map/map.h"
#include "domains/map/map_helpers.h"
#include "domains/map/map_iterator.h"
#include "domains/map/pathfinding.h"
#include "activities/player_activity.h"
#include "player_helpers.h"
#include "domains/map/point.h"
#include "domains/systems/type_id.h"
#include "domains/movement/walking.h"
#include "domains/character/char_movement_ops.h"
#include "domains/map/map_pathfinding_ops.h"
#include "domains/map/map_vision_ops.h"

static const activity_id ACT_WAIT( "ACT_WAIT" );

static const ter_str_id ter_t_floor( "t_floor" );
static const ter_str_id ter_t_wall( "t_wall" );

TEST_CASE( "overmap_travel_near_blocked_waypoint", "[pathfinding][overmap][activity]" )
{
    avatar &dummy = get_avatar();
    map &here = get_map();
    clear_avatar();
    clear_map_without_vision();
    ccb::domains::character::clear_destination( dummy );

    dummy.setpos( here, tripoint_bub_ms( 60, 60, 0 ) );
    const tripoint_rel_ms step = GENERATE( tripoint_rel_ms::north, tripoint_rel_ms::east,
                                           tripoint_rel_ms::south, tripoint_rel_ms::west,
                                           tripoint_rel_ms::north_east, tripoint_rel_ms::south_east,
                                           tripoint_rel_ms::south_west, tripoint_rel_ms::north_west );
    const tripoint_abs_omt start_omt = dummy.pos_abs_omt();
    const tripoint_abs_omt next_omt = start_omt + tripoint_rel_omt( step.raw() );
    const tripoint_abs_omt dest_omt = next_omt + tripoint_rel_omt( step.raw() );
    const tripoint_abs_ms start_mid = midpoint( project_bounds<coords::ms>( start_omt ) );
    const tripoint_bub_ms waypoint = here.get_bub( clamp( start_mid,
                                     project_bounds<coords::ms>( next_omt ) ) );
    const bool final_waypoint = GENERATE( false, true );
    const tripoint_bub_ms target = final_waypoint ?
                                   here.get_bub( midpoint( project_bounds<coords::ms>( next_omt ) ) ) : waypoint;
    const int start_distance = GENERATE( 1, 6 );
    const tripoint_bub_ms start_pos = waypoint - step * start_distance;
    const bool blocked_waypoint = GENERATE( false, true );
    CAPTURE( step, final_waypoint, start_distance, blocked_waypoint, start_pos, target );
    dummy.setpos( here, start_pos );
    REQUIRE( dummy.pos_abs_omt() == start_omt );

    for( const tripoint_bub_ms &pos : here.points_in_radius( target, 4 ) ) {
        here.ter_set( pos, ter_t_floor );
    }
    if( blocked_waypoint ) {
        here.ter_set( target, ter_t_wall );
    }
    here.invalidate_map_cache( 0 );
    ccb::domains::maps::build_map_cache( here,  0, true );

    const tripoint_bub_ms reachable = target + step;
    REQUIRE_FALSE( ccb::domains::maps::route( here,  dummy,
                   pathfinding_target::point( reachable ) ).empty() );

    dummy.mind().omt_path = { dest_omt, next_omt, start_omt };
    if( final_waypoint ) {
        dummy.mind().omt_path.erase( dummy.mind().omt_path.begin() );
    }
    dummy.assign_activity( travel_activity_actor() );
    dummy.mind().activity.do_turn( dummy );
    CHECK( dummy.has_destination() );
    const std::vector<tripoint_bub_ms> &route = ccb::domains::character::get_auto_move_route( dummy );
    if( !route.empty() ) {
        CHECK( project_to<coords::omt>( here.get_abs( route.back() ) ) == next_omt );
        if( final_waypoint ) {
            CHECK( pathfinding_target::radius( target, 2 ).contains( route.back() ) );
        }
    }

    ccb::domains::character::clear_destination( dummy );
    dummy.mind().omt_path.clear();
}

TEST_CASE( "automove_continues_and_arrives_across_map_shifts", "[automove][overmap]" )
{
    clear_avatar();
    clear_map_without_vision();
    avatar &traveler = get_avatar();
    map &here = get_map();
    const restore_on_out_of_scope restore_safe_mode( g->sim_world().safe_mode );
    g->sim_world().safe_mode = SAFE_MODE_OFF;
    const tripoint_rel_ms direction = GENERATE( tripoint_rel_ms::north,
                                      tripoint_rel_ms::east, tripoint_rel_ms::south, tripoint_rel_ms::west,
                                      tripoint_rel_ms::north_east, tripoint_rel_ms::south_east,
                                      tripoint_rel_ms::south_west, tripoint_rel_ms::north_west );
    const int start = GENERATE( 66, 71 );
    const int distance = GENERATE( 1, 2, 30 );
    CAPTURE( direction, start, distance );
    traveler.setpos( here, tripoint_bub_ms( start, start, 0 ) );
    REQUIRE( traveler.get_grab_type() == object_type::NONE );
    const tripoint_abs_ms destination = traveler.pos_abs() + direction * distance;
    std::vector<tripoint_bub_ms> route;
    for( int step = 1; step <= distance; ++step ) {
        route.push_back( traveler.pos_bub() + direction * step );
    }
    ccb::domains::character::set_destination( traveler,  route, player_activity( ACT_WAIT, 100 ) );
    int shifts = 0;
    for( int step = 0; step < distance; ++step ) {
        CAPTURE( step );
        REQUIRE( traveler.has_destination() );
        const tripoint_abs_ms target = here.get_abs( ccb::domains::character::get_auto_move_route(
                                           traveler ).front() );
        REQUIRE( ccb::domains::character::get_next_auto_move_direction( traveler ) != ACTION_NULL );
        const std::optional<automove_step> pending = capture_automove_step( traveler, here, target );
        REQUIRE( pending );
        const tripoint_abs_sm before_map = here.get_abs_sub();
        traveler.set_moves( 100 );
        const bool moved = avatar_action::move( traveler, here, direction );
        REQUIRE( moved );
        REQUIRE( traveler.pos_abs() == target );
        if( before_map != here.get_abs_sub() ) {
            ++shifts;
            CHECK_FALSE( pending->context );
        }
        pending->finish( traveler, here, !moved );
        CHECK( ccb::domains::character::get_auto_move_route( traveler ).size() == static_cast<size_t>
               ( distance - step - 1 ) );
    }
    CHECK( traveler.pos_abs() == destination );
    CHECK_FALSE( traveler.has_destination() );
    CHECK( ccb::domains::character::has_destination_activity( traveler ) );
    if( distance == 30 ) {
        CHECK( shifts >= 2 );
    }
    ccb::domains::character::clear_destination( traveler );
}

TEST_CASE( "automove_map_context_checks_preserve_cancellation_and_replacement",
           "[automove][overmap]" )
{
    clear_avatar();
    clear_map_without_vision();
    avatar &traveler = get_avatar();
    map &here = get_map();
    const restore_on_out_of_scope restore_safe_mode( g->sim_world().safe_mode );
    g->sim_world().safe_mode = SAFE_MODE_OFF;
    traveler.setpos( here, tripoint_bub_ms( 71, 66, 0 ) );
    const tripoint_abs_ms origin = traveler.pos_abs();
    const tripoint_abs_ms target = origin + tripoint_rel_ms::east;
    ccb::domains::character::set_destination( traveler,  { here.get_bub( target ),
            here.get_bub( target + tripoint_rel_ms::east )
                                                         } );
    REQUIRE( ccb::domains::character::get_next_auto_move_direction( traveler ) != ACTION_NULL );
    const std::optional<automove_step> pending = capture_automove_step( traveler, here, target );
    REQUIRE( pending );

    SECTION( "context_reset_without_movement" ) {
        here.shift( point_rel_sm::east );
        REQUIRE_FALSE( pending->context );
        pending->finish( traveler, here, false );
        CHECK_FALSE( traveler.is_auto_moving() );
        CHECK( traveler.pos_abs() == origin );
    }
    SECTION( "completed_movement_still_respects_cancellation" ) {
        traveler.set_moves( 100 );
        REQUIRE( avatar_action::move( traveler, here, tripoint_rel_ms::east ) );
        REQUIRE_FALSE( pending->context );
        REQUIRE( traveler.pos_abs() == target );
        pending->finish( traveler, here, true );
        CHECK_FALSE( traveler.is_auto_moving() );
    }
    SECTION( "completed_movement_does_not_cancel_a_replacement_route" ) {
        traveler.set_moves( 100 );
        REQUIRE( avatar_action::move( traveler, here, tripoint_rel_ms::east ) );
        REQUIRE_FALSE( pending->context );
        const std::vector<tripoint_bub_ms> replacement = {
            traveler.pos_bub() + tripoint_rel_ms::north,
            traveler.pos_bub() + tripoint_rel_ms::north * 2
        };
        ccb::domains::character::set_destination( traveler,  replacement );
        const uint64_t generation = ccb::domains::character::destination_generation( traveler );
        pending->finish( traveler, here, false );
        CHECK( ccb::domains::character::get_auto_move_route( traveler ) == replacement );
        CHECK( ccb::domains::character::destination_generation( traveler ) == generation );
    }
    SECTION( "completed_movement_does_not_restore_a_cancelled_route" ) {
        traveler.set_moves( 100 );
        REQUIRE( avatar_action::move( traveler, here, tripoint_rel_ms::east ) );
        REQUIRE_FALSE( pending->context );
        ccb::domains::character::clear_destination( traveler );
        pending->finish( traveler, here, false );
        CHECK_FALSE( traveler.is_auto_moving() );
    }
    ccb::domains::character::clear_destination( traveler );
}
