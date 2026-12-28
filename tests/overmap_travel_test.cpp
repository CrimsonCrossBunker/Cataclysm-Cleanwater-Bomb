#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <tuple>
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
#include "domains/map/line.h"
#include "domains/map/map.h"
#include "domains/map/map_helpers.h"
#include "map_helpers_tests.h"
#include "domains/map/map_iterator.h"
#include "domains/map/pathfinding.h"
#include "activities/player_activity.h"
#include "domains/character/player_session_state.h"
#include "player_helpers.h"
#include "domains/map/point.h"
#include "domains/systems/overmapbuffer.h"
#include "domains/systems/type_id.h"
#include "domains/systems/units.h"
#include "domains/movement/walking.h"
#include "domains/character/char_movement_ops.h"
#include "domains/map/map_pathfinding_ops.h"
#include "domains/map/map_vision_ops.h"
#include "domains/vehicles/vehicle.h"
#include "domains/vehicles/vehicle_autopilot_planner.h"
#include "domains/worldgen/overmap_travel_path.h"
#include "domains/worldgen/overmap_types.h"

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

namespace
{
class scoped_overmap_patch
{
    public:
        scoped_overmap_patch( const tripoint_abs_omt &origin, int min_dx, int max_dx,
                              int min_dy, int max_dy, const oter_id &fill_ter ) {
            for( int dx = min_dx; dx <= max_dx; ++dx ) {
                for( int dy = min_dy; dy <= max_dy; ++dy ) {
                    const tripoint_abs_omt p = origin + tripoint( dx, dy, 0 );
                    saved_.emplace_back( p, overmap_buffer.ter( p ), overmap_buffer.seen( p ) );
                    overmap_buffer.ter_set( p, fill_ter );
                    overmap_buffer.set_seen( p, om_vision_level::full );
                }
            }
        }

        ~scoped_overmap_patch() {
            for( const auto &[p, old_ter, old_seen] : saved_ ) {
                overmap_buffer.ter_set( p, old_ter );
                overmap_buffer.set_seen( p, old_seen );
            }
        }

    private:
        std::vector<std::tuple<tripoint_abs_omt, oter_id, om_vision_level>> saved_;
};
} // namespace

TEST_CASE( "overmap_autotravel_replans_from_current_omt_after_interruption",
           "[pathfinding][overmap][activity]" )
{
    clear_avatar();
    clear_map_without_vision();
    build_test_map( ter_t_floor.id() );
    avatar &traveler = get_avatar();
    map &here = get_map();
    ccb::domains::character::clear_destination( traveler );
    traveler.mind().omt_path.clear();
    ccb::domains::worldgen::set_overmap_travel_metadata( traveler, false, false );

    traveler.setpos( here, tripoint_bub_ms( 36, 36, 0 ) );
    const tripoint_abs_omt origin_omt = traveler.pos_abs_omt();
    const scoped_overmap_patch patch( origin_omt, -1, 8, -1, 4, oter_id( "field" ) );

    const tripoint_abs_omt dest_omt = origin_omt + tripoint( 6, 2, 0 );
    const std::vector<tripoint_abs_omt> initial_path =
        ccb::domains::worldgen::build_overmap_travel_path(
            traveler, dest_omt, /*driving=*/false, /*direct_travel=*/false,
            /*require_seen_dest=*/true );
    REQUIRE( initial_path.size() >= 7 );
    REQUIRE( initial_path.front() == dest_omt );
    REQUIRE( initial_path.back() == origin_omt );

    traveler.mind().omt_path = initial_path;
    traveler.assign_activity( travel_activity_actor() );
    traveler.mind().activity.do_turn( traveler );
    REQUIRE( traveler.has_destination() );
    const tripoint_abs_omt old_first_step = traveler.mind().omt_path.back();
    REQUIRE( old_first_step != origin_omt );
    REQUIRE( old_first_step.y() < origin_omt.y() + 2 );

    // Simulate interruption mid-journey.
    ccb::domains::character::clear_destination( traveler );

    SECTION( "moved_to_different_off_route_omt_replans_without_backtracking" ) {
        const tripoint_abs_omt detour_omt = origin_omt + tripoint( 0, 2, 0 );
        const tripoint_bub_ms detour_pos =
            here.get_bub( midpoint( project_bounds<coords::ms>( detour_omt ) ) );
        REQUIRE( here.inbounds( detour_pos ) );
        traveler.setpos( here, detour_pos );
        REQUIRE( traveler.pos_abs_omt() == detour_omt );

        const std::vector<tripoint_abs_omt> stale_path = traveler.mind().omt_path;
        ccb::domains::worldgen::refresh_overmap_travel_preview_path( traveler, /*driving=*/false );
        REQUIRE_FALSE( traveler.mind().omt_path.empty() );
        CHECK( traveler.mind().omt_path.front() == dest_omt );
        CHECK( traveler.mind().omt_path.back() == detour_omt );
        CHECK( std::find( traveler.mind().omt_path.begin(), traveler.mind().omt_path.end(),
                          old_first_step ) == traveler.mind().omt_path.end() );

        // Also verify L1 travel_activity_actor self-heals even if resumed with stale omt_path.
        traveler.mind().omt_path = stale_path;
        traveler.assign_activity( travel_activity_actor() );
        traveler.mind().activity.do_turn( traveler );
        REQUIRE( traveler.has_destination() );
        REQUIRE_FALSE( traveler.mind().omt_path.empty() );
        CHECK( traveler.mind().omt_path.front() == dest_omt );
        const tripoint_abs_omt replanned_next = traveler.mind().omt_path.back();
        CHECK( replanned_next == detour_omt + tripoint::east );
        CHECK( std::find( traveler.mind().omt_path.begin(), traveler.mind().omt_path.end(),
                          old_first_step ) == traveler.mind().omt_path.end() );
    }

    SECTION( "interrupted_inside_starting_omt_does_not_skip_first_waypoint" ) {
        REQUIRE( traveler.pos_abs_omt() == origin_omt );
        traveler.assign_activity( travel_activity_actor() );
        traveler.mind().activity.do_turn( traveler );
        REQUIRE( traveler.has_destination() );
        REQUIRE_FALSE( traveler.mind().omt_path.empty() );
        CHECK( traveler.mind().omt_path.front() == dest_omt );
        CHECK( square_dist( origin_omt, traveler.mind().omt_path.back() ) == 1 );
    }

    SECTION( "manually_reaching_destination_clears_route_cleanly" ) {
        const tripoint_abs_omt near_dest = origin_omt + tripoint( 1, 1, 0 );
        traveler.mind().omt_path = { near_dest, origin_omt };
        const tripoint_bub_ms arrived_pos =
            here.get_bub( midpoint( project_bounds<coords::ms>( near_dest ) ) );
        REQUIRE( here.inbounds( arrived_pos ) );
        traveler.setpos( here, arrived_pos );
        REQUIRE( traveler.pos_abs_omt() == near_dest );

        ccb::domains::worldgen::refresh_overmap_travel_preview_path( traveler, /*driving=*/false );
        CHECK( traveler.mind().omt_path.empty() );
    }

    ccb::domains::character::clear_destination( traveler );
    traveler.mind().omt_path.clear();
    ccb::domains::worldgen::set_overmap_travel_metadata( traveler, false, false );
}

TEST_CASE( "autodrive_replans_from_current_vehicle_omt_after_off_route_detour",
           "[vehicle][autodrive][overmap]" )
{
    clear_avatar();
    clear_map_without_vision();
    build_test_map( ter_id( "t_pavement" ) );
    map &here = get_map();
    avatar &driver = get_avatar();
    ccb::domains::character::clear_map_memory( driver );

    const tripoint_bub_ms probe( 36, 36, 0 );
    const tripoint_abs_omt start_omt = project_to<coords::omt>( here.get_abs( probe ) );
    const scoped_overmap_patch patch( start_omt, -1, 7, -1, 4, oter_id( "road_nesw" ) );

    const tripoint_abs_omt detour_omt = start_omt + tripoint( 0, 2, 0 );
    const tripoint_abs_omt dest_omt = start_omt + tripoint( 5, 2, 0 );
    const tripoint_abs_ms detour_origin = project_to<coords::ms>( detour_omt );
    const tripoint_abs_ms mem_min = detour_origin - tripoint( 24, 24, 0 );
    const tripoint_abs_ms mem_max = detour_origin + tripoint( 71, 47, 0 );
    ccb::domains::character::prepare_map_memory_region( driver, mem_min, mem_max );
    for( int x = mem_min.x(); x <= mem_max.x(); ++x ) {
        for( int y = mem_min.y(); y <= mem_max.y(); ++y ) {
            ccb::domains::character::memorize_terrain(
                driver, tripoint_abs_ms( x, y, 0 ), "t_pavement", 0, 0 );
        }
    }
    REQUIRE( driver.is_map_memory_valid() );

    const tripoint_bub_ms veh_start = here.get_bub( detour_origin + tripoint( 12, 12, 0 ) );
    REQUIRE( here.inbounds( veh_start ) );
    vehicle *veh = here.add_vehicle( vproto_id( "car" ), veh_start, 0_degrees, 100,
                                     veh_spawn_status::UNDAMAGED );
    REQUIRE( veh != nullptr );
    veh->add_tag( "IN_CONTROL_OVERRIDE" );
    driver.setpos( here, veh_start + tripoint::south * 6 );
    set_time_to_day();

    veh->engine_on = true;
    veh->velocity = 0;
    veh->cruise_velocity = 0;
    veh->is_autodriving = true;
    // Stale interrupted path anchored back near start_omt (manhattan_dist > 1 from detour_omt).
    const tripoint_abs_omt stale_waypoint = start_omt + tripoint( 1, 0, 0 );
    driver.mind().omt_path = { dest_omt, start_omt + tripoint( 2, 0, 0 ), stale_waypoint };
    driver.set_moves( 1000 );

    REQUIRE( ccb::domains::vehicles::autopilot::do_autodrive( *veh, here, driver ) ==
             autodrive_result::ok );
    REQUIRE_FALSE( driver.mind().omt_path.empty() );
    CHECK( driver.mind().omt_path.front() == dest_omt );
    CHECK( driver.mind().omt_path.back() == detour_omt + tripoint::east );
    CHECK( std::find( driver.mind().omt_path.begin(), driver.mind().omt_path.end(),
                      stale_waypoint ) == driver.mind().omt_path.end() );

    ccb::domains::vehicles::autopilot::stop_autodriving( *veh, false );
    driver.mind().omt_path.clear();
    ccb::domains::worldgen::set_overmap_travel_metadata( driver, false, false );
    here.destroy_vehicle( veh );
}
