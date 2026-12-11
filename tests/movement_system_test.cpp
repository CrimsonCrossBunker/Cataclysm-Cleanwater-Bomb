#include <algorithm>
#include <string>

#include "avatar.h"
#include "domains/character/avatar_action.h"
#include "cata_catch.h"
#include "domains/systems/coordinates.h"
#include "domains/movement/movement_system.h"
#include "game.h"
#include "legacy_frontends/legacy_world_globals.h"
#include "domains/map/map.h"
#include "domains/map/map_helpers.h"
#include "map_helpers_tests.h"
#include "domains/creatures/monster.h"
#include "domains/npc/npc.h"
#include "player_helpers.h"
#include "protocol/command.h"
#include "sim/world/world_mutation_log.h"
#include "domains/systems/type_id.h"
#include "domains/movement/walking.h"

namespace
{

const ter_str_id ter_t_floor( "t_floor" );
const ter_str_id ter_t_stairs_down( "t_stairs_down" );
const ter_str_id ter_t_stairs_up( "t_stairs_up" );
const ter_str_id ter_t_wall( "t_wall" );

bool has_moved_event( const ccb::sim::WorldMutationLog &log, const tripoint_abs_ms &from,
                      const tripoint_abs_ms &to )
{
    for( const ccb::sim::DomainEvent &ev : log.events() ) {
        if( ev.kind == ccb::sim::DomainEventKind::entity_moved &&
            ev.from_pos.has_value() && ev.to_pos.has_value() &&
            ev.from_pos->x == from.x() && ev.from_pos->y == from.y() &&
            ev.from_pos->z == from.z() &&
            ev.to_pos->x == to.x() && ev.to_pos->y == to.y() && ev.to_pos->z == to.z() ) {
            return true;
        }
    }
    return false;
}

} // namespace

TEST_CASE( "movement_system_command_walk_and_log", "[movement_system][refactor_safety]" )
{
    clear_map_without_vision();
    clear_avatar();
    avatar &dummy = get_avatar();
    map &here = get_map();
    const tripoint_bub_ms start = dummy.pos_bub( here );
    const tripoint_bub_ms walk_dest = start + tripoint_rel_ms::east;
    const tripoint_bub_ms wall_tile = walk_dest + tripoint_rel_ms::east;
    here.ter_set( start, ter_t_floor );
    here.ter_set( walk_dest, ter_t_floor );
    here.ter_set( wall_tile, ter_t_wall );
    dummy.set_moves( 200 );

    const auto &sys = ccb::domains::movement::default_movement_system();

    // Actor mismatch must reject without moving.
    ccb::protocol::WorldCommand mismatch_cmd;
    mismatch_cmd.sequence = 101;
    mismatch_cmd.actor = ccb::protocol::ActorRef::from_monster( 999 );
    ccb::protocol::WalkMoveCmd bad_walk;
    bad_walk.dx = 1;
    mismatch_cmd.payload = bad_walk;
    ccb::sim::WorldMutationLog reject_log;
    const ccb::protocol::CommandResult mismatch_res =
        sys.execute( mismatch_cmd, dummy, here, &reject_log );
    CHECK( mismatch_res.status == ccb::protocol::CommandStatus::rejected );
    CHECK( mismatch_res.reason_code == "actor_mismatch" );
    CHECK( dummy.pos_bub( here ) == start );
    CHECK( reject_log.events().empty() );

    // Valid WalkMoveCmd must move and record both dirty entity and DomainEvent::entity_moved.
    ccb::protocol::WorldCommand ok_cmd;
    ok_cmd.sequence = 102;
    ok_cmd.actor = ccb::protocol::ActorRef::from_character( dummy.getID().get_value() );
    ccb::protocol::WalkMoveCmd walk_payload;
    walk_payload.dx = 1;
    ok_cmd.payload = walk_payload;

    ccb::sim::WorldMutationLog move_log;
    const tripoint_abs_ms before_abs = dummy.pos_abs();
    const ccb::protocol::CommandResult ok_res = sys.execute( ok_cmd, dummy, here, &move_log );
    CHECK( ok_res.status == ccb::protocol::CommandStatus::applied );
    CHECK( dummy.pos_bub( here ) == walk_dest );
    CHECK( !move_log.dirty_entities().empty() );
    CHECK( has_moved_event( move_log, before_abs, dummy.pos_abs() ) );

    // Walking into an impassable wall rejects cleanly without moving.
    ccb::protocol::WorldCommand wall_cmd;
    wall_cmd.sequence = 103;
    wall_cmd.actor = ccb::protocol::ActorRef::from_character( dummy.getID().get_value() );
    wall_cmd.payload = walk_payload;
    ccb::sim::WorldMutationLog wall_log;
    const ccb::protocol::CommandResult wall_res = sys.execute( wall_cmd, dummy, here, &wall_log );
    CHECK( wall_res.status == ccb::protocol::CommandStatus::rejected );
    CHECK( wall_res.reason_code == "movement_blocked" );
    CHECK( dummy.pos_bub( here ) == walk_dest );
}

TEST_CASE( "movement_system_walk_and_avatar_action_thin_wrappers",
           "[movement_system][refactor_safety]" )
{
    clear_map_without_vision();
    clear_avatar();
    avatar &dummy = get_avatar();
    map &here = get_map();
    const tripoint_bub_ms p0 = dummy.pos_bub( here );
    const tripoint_bub_ms p1 = p0 + tripoint_rel_ms::east;
    const tripoint_bub_ms p2 = p1 + tripoint_rel_ms::south;
    here.ter_set( p0, ter_t_floor );
    here.ter_set( p1, ter_t_floor );
    here.ter_set( p2, ter_t_floor );
    dummy.set_moves( 300 );

    REQUIRE( g->walk_move( dummy, p1, false, false, nullptr ) );
    CHECK( dummy.pos_bub( here ) == p1 );

    walk_move_choices choices;
    choices.destination = here.get_abs( p2 );
    REQUIRE( avatar_action::move( dummy, here, tripoint_rel_ms::south, &choices ) );
    CHECK( dummy.pos_bub( here ) == p2 );
}

TEST_CASE( "movement_system_monster_step_and_log", "[movement_system][refactor_safety]" )
{
    clear_map_without_vision();
    clear_avatar();
    map &here = get_map();
    const tripoint_bub_ms origin = get_avatar().pos_bub( here ) + tripoint_rel_ms( 4, 0, 0 );
    const tripoint_bub_ms step_bub = origin + tripoint_rel_ms::east;
    here.ter_set( origin, ter_t_floor );
    here.ter_set( step_bub, ter_t_floor );

    monster &mon = spawn_test_monster( "mon_zombie", origin );
    mon.set_moves( 200 );
    const tripoint_abs_ms before_abs = mon.pos_abs();

    ccb::sim::WorldMutationLog log;
    const monster_movement_result res =
        ccb::domains::movement::default_movement_system().execute_monster_step(
            mon, here, here.get_abs( step_bub ), step_bub, false, false, before_abs,
            nullptr, &log );
    CHECK( res == monster_movement_result::acted );
    CHECK( mon.pos_bub( here ) == step_bub );
    CHECK( has_moved_event( log, before_abs, mon.pos_abs() ) );
}

TEST_CASE( "movement_system_npc_step_and_log", "[movement_system][refactor_safety]" )
{
    clear_map_without_vision();
    clear_avatar();
    map &here = get_map();
    const tripoint_bub_ms npc_start = get_avatar().pos_bub( here ) + tripoint_rel_ms( -4, 0, 0 );
    const tripoint_bub_ms npc_next = npc_start + tripoint_rel_ms::west;
    here.ter_set( npc_start, ter_t_floor );
    here.ter_set( npc_next, ter_t_floor );

    npc &guy = spawn_npc( npc_start.xy(), "test_talker" );
    guy.set_moves( 200 );
    const tripoint_abs_ms before_abs = guy.pos_abs();

    bool aborted = false;
    ccb::sim::WorldMutationLog log;
    const bool moved = ccb::domains::movement::default_movement_system().execute_npc_step(
                           guy, here, npc_next, npc_next, true, aborted, &log );
    CHECK_FALSE( aborted );
    CHECK( moved );
    CHECK( guy.pos_bub( here ) == npc_next );
    CHECK( has_moved_event( log, before_abs, guy.pos_abs() ) );
}

TEST_CASE( "movement_system_vertical_stairs_and_log", "[movement_system][refactor_safety]" )
{
    clear_map_without_vision();
    clear_avatar();
    avatar &dummy = get_avatar();
    map &here = get_map();
    const tripoint_bub_ms lower = dummy.pos_bub( here );
    const tripoint_bub_ms upper( lower.xy(), lower.z() + 1 );
    REQUIRE( here.inbounds( upper ) );

    here.ter_set( lower, ter_t_stairs_up );
    here.ter_set( upper, ter_t_stairs_down );
    dummy.set_moves( 300 );

    const auto &sys = ccb::domains::movement::default_movement_system();
    const tripoint_abs_ms start_abs = dummy.pos_abs();
    ccb::sim::WorldMutationLog up_log;
    sys.execute_vertical( dummy, 1, false, false, nullptr, &up_log );
    CHECK( dummy.pos_abs() == here.get_abs( upper ) );
    CHECK( has_moved_event( up_log, start_abs, dummy.pos_abs() ) );

    ccb::sim::WorldMutationLog down_log;
    sys.execute_vertical( dummy, -1, false, false, nullptr, &down_log );
    CHECK( dummy.pos_abs() == start_abs );
    CHECK( has_moved_event( down_log, here.get_abs( upper ), start_abs ) );
}
