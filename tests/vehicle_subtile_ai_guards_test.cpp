#include <cmath>
#include <optional>
#include <string>
#include <vector>

#include "avatar.h"
#include "cata_catch.h"
#include "domains/character/character.h"
#include "domains/creatures/creature_tracker.h"
#include "domains/creatures/monster.h"
#include "domains/map/map.h"
#include "domains/map/map_destruction_ops.h"
#include "domains/map/map_pathfinding_ops.h"
#include "domains/map/map_vehicle_ops.h"
#include "domains/map/map_vision_ops.h"
#include "domains/map/pathfinding.h"
#include "domains/map/point.h"
#include "domains/npc/npc.h"
#include "domains/systems/coordinates.h"
#include "domains/systems/type_id.h"
#include "domains/systems/units.h"
#include "domains/vehicles/veh_type.h"
#include "domains/vehicles/vehicle.h"
#include "domains/vehicles/vehicle_interaction_ops.h"
#include "domains/vehicles/vehicle_subtile.h"
#include "domains/vehicles/vehicle_topology_ops.h"
#include "domains/vehicles/vpart_position.h"
#include "game.h"
#include "legacy_frontends/legacy_world_globals.h"
#include "vehicle_subtile_test_helpers.h"

namespace
{

using namespace vehicle_subtile_test;
using ccb::domains::vehicles::subtile::can_climb_through_subtile_window_part;
using ccb::domains::vehicles::subtile::find_vehicle_melee_blocker;
using ccb::domains::vehicles::subtile::has_nearby_subtile_boundary;
using ccb::domains::vehicles::subtile::has_subtile_opaque_barrier;
using ccb::domains::vehicles::subtile::is_melee_blocked_by_vehicle;

const fault_id fault_broken_window( "fault_broken_window" );
const mtype_id mon_zombie( "mon_zombie" );
const string_id<npc_template> npc_template_test_talker( "test_talker" );
const vproto_id vehicle_prototype_bicycle( "bicycle" );

struct test_cabin_rig {
    vehicle *veh = nullptr;
    int seat_idx = -1;
    int door_idx = -1;
    int win_idx = -1;
    tripoint_bub_ms inside_tile;
    tripoint_bub_ms outside_tile;
};

test_cabin_rig spawn_door_window_rig( map &here, const tripoint_bub_ms &origin,
                                      const std::string &window_id )
{
    vehicle &veh = spawn_blank_subtile_vehicle( here, origin, 8 );
    install_and_sync( veh, here, point_rel_ms( 0, 0 ), "frame" );
    const int seat_idx = ccb::domains::vehicles::topology::install_part(
                             veh, here, tripoint_rel_ms( 0, 0, 0 ), vpart_id( "seat" ) );
    REQUIRE( seat_idx >= 0 );
    install_and_sync( veh, here, point_rel_ms( 0, -3 ), "frame_narrow" );
    const int door_idx = ccb::domains::vehicles::topology::install_part(
                             veh, here, tripoint_rel_ms( 0, -3, 0 ), vpart_id( "door_subtile" ) );
    REQUIRE( door_idx >= 0 );
    const int win_idx = ccb::domains::vehicles::topology::install_part(
                            veh, here, tripoint_rel_ms( 0, -3, 0 ), vpart_id( window_id ) );
    REQUIRE( win_idx >= 0 );
    veh.part( door_idx ).open = 0;
    veh.part( win_idx ).open = 0;
    ccb::domains::vehicles::topology::precalc_mounts( veh, 0, veh.face.dir(), point_rel_ms::zero );
    veh.rebuild_world_tile_parts();
    veh.refresh();
    ccb::domains::maps::cache_vehicle_parts( here, veh );
    here.invalidate_map_cache( 0 );
    ccb::domains::maps::build_map_cache( here, 0, true );

    test_cabin_rig rig;
    rig.veh = &veh;
    rig.seat_idx = seat_idx;
    rig.door_idx = door_idx;
    rig.win_idx = win_idx;
    rig.inside_tile = origin;
    rig.outside_tile = origin + tripoint::north;
    return rig;
}

void sync_vehicle_and_cache( vehicle &veh, map &here )
{
    ccb::domains::vehicles::topology::precalc_mounts( veh, 0, veh.face.dir(), point_rel_ms::zero );
    veh.rebuild_world_tile_parts();
    veh.refresh();
    ccb::domains::maps::cache_vehicle_parts( here, veh );
    here.invalidate_map_cache( 0 );
    ccb::domains::maps::build_map_cache( here, 0, true );
}

} // namespace

TEST_CASE( "subtile_window_reach_climb_and_guard_reinforcements", "[vehicle][subtile][guards]" )
{
    prepare_clean_collision_map();
    map &here = get_map();
    Character &you = get_player_character();
    const tripoint_bub_ms origin( 60, 60, 0 );

    test_cabin_rig rig = spawn_door_window_rig( here, origin, "atlas_roll_down_window" );
    vehicle &veh = *rig.veh;
    you.setpos( here, rig.inside_tile );
    ccb::domains::maps::board_vehicle( here, rig.inside_tile, &you );
    REQUIRE( veh.find_passenger_part( you ) >= 0 );

    monster *z = g->place_critter_at( mon_zombie, rig.outside_tile );
    REQUIRE( z != nullptr );

    SECTION( "closed intact door window blocks melee and monster climb" ) {
        CHECK( is_melee_blocked_by_vehicle( here, rig.outside_tile, rig.inside_tile, &you, z ) );
        CHECK( is_melee_blocked_by_vehicle( here, rig.inside_tile, rig.outside_tile, z, &you ) );
        CHECK_FALSE( can_climb_through_subtile_window_part( veh, rig.door_idx ) );
        CHECK_FALSE( z->will_move_to( &here, rig.inside_tile ) );
    }

    SECTION( "rolled-down cabin window allows melee and monster climb through closed door" ) {
        veh.part( rig.win_idx ).open = 1;
        sync_vehicle_and_cache( veh, here );

        CHECK_FALSE(
            is_melee_blocked_by_vehicle( here, rig.outside_tile, rig.inside_tile, &you, z ) );
        CHECK_FALSE(
            is_melee_blocked_by_vehicle( here, rig.inside_tile, rig.outside_tile, z, &you ) );
        CHECK( can_climb_through_subtile_window_part( veh, rig.door_idx ) );
        CHECK( z->will_move_to( &here, rig.inside_tile ) );

        pathfinding_settings pf = z->get_pathfinding_settings();
        pf.allow_open_doors = false;
        pf.allow_climb_vehicle_windows = true;
        const int cost = ccb::domains::maps::cost_to_pass(
                             here, rig.outside_tile, rig.inside_tile, pf, PathfindingFlags() );
        CHECK( cost == vpart_position::window_climb_movecost );
    }

    SECTION( "broken window fault or shattered glass allows melee and monster climb" ) {
        REQUIRE( veh.part( rig.win_idx ).fault_set( fault_broken_window ) );
        sync_vehicle_and_cache( veh, here );

        CHECK_FALSE(
            is_melee_blocked_by_vehicle( here, rig.outside_tile, rig.inside_tile, &you, z ) );
        CHECK( can_climb_through_subtile_window_part( veh, rig.door_idx ) );
        CHECK( z->will_move_to( &here, rig.inside_tile ) );
    }

    SECTION( "window_bars blocks melee, climb, and exterior broken-window unlock pathing" ) {
        const int guard_idx = ccb::domains::vehicles::topology::install_part(
                                  veh, here, tripoint_rel_ms( 0, -3, 0 ),
                                  vpart_id( "window_bars" ) );
        REQUIRE( guard_idx >= 0 );
        veh.part( rig.win_idx ).open = 1;
        veh.part( rig.door_idx ).locked = true;
        sync_vehicle_and_cache( veh, here );

        tripoint_bub_ms blocker_pos;
        CHECK( is_melee_blocked_by_vehicle( here, rig.outside_tile, rig.inside_tile, &you, z ) );
        CHECK( is_melee_blocked_by_vehicle( here, rig.inside_tile, rig.outside_tile, z, &you ) );
        CHECK( find_vehicle_melee_blocker(
                   here, rig.outside_tile, rig.inside_tile, &you, blocker_pos, z ) >= 0 );
        CHECK_FALSE( can_climb_through_subtile_window_part( veh, rig.door_idx ) );
        CHECK_FALSE( z->will_move_to( &here, rig.inside_tile ) );

        // Even if the glass is completely broken, intact rebar still blocks reach and climb.
        veh.part( rig.win_idx ).open = 0;
        veh.mod_hp( veh.part( rig.win_idx ), -( veh.part( rig.win_idx ).hp() + 10 ) );
        REQUIRE( veh.part( rig.win_idx ).is_broken() );
        sync_vehicle_and_cache( veh, here );

        CHECK( is_melee_blocked_by_vehicle( here, rig.outside_tile, rig.inside_tile, &you, z ) );
        CHECK_FALSE( can_climb_through_subtile_window_part( veh, rig.door_idx ) );
        CHECK_FALSE( z->will_move_to( &here, rig.inside_tile ) );

        pathfinding_settings pf;
        pf.allow_open_doors = false;
        pf.allow_unlock_doors = true;
        pf.allow_climb_vehicle_windows = true;
        pf.bash_strength.clear();
        const int cost = ccb::domains::maps::cost_to_pass(
                             here, rig.outside_tile, rig.inside_tile, pf, PathfindingFlags() );
        CHECK( cost != 12 );
        CHECK( cost != vpart_position::window_climb_movecost );
    }

    SECTION( "window_armor_plate blocks vision even when cabin window is rolled down" ) {
        const int guard_idx = ccb::domains::vehicles::topology::install_part(
                                  veh, here, tripoint_rel_ms( 0, -3, 0 ),
                                  vpart_id( "window_armor_plate" ) );
        REQUIRE( guard_idx >= 0 );
        veh.part( rig.win_idx ).open = 1;
        sync_vehicle_and_cache( veh, here );

        CHECK( has_subtile_opaque_barrier(
                   here, rig.inside_tile, rig.outside_tile, &you, nullptr ) );
        CHECK( is_melee_blocked_by_vehicle( here, rig.outside_tile, rig.inside_tile, &you, z ) );
        CHECK_FALSE( z->will_move_to( &here, rig.inside_tile ) );
    }
}

TEST_CASE( "subtile_45deg_fringe_boundary_blocks_ai_clipping_and_exposes_blocker",
           "[vehicle][subtile][guards]" )
{
    prepare_clean_collision_map();
    map &here = get_map();
    const tripoint_bub_ms origin( 60, 60, 0 );

    vehicle *veh = here.add_vehicle( vproto_id( "rv" ), origin, 45_degrees, 0,
                                     veh_spawn_status::UNDAMAGED );
    REQUIRE( veh != nullptr );
    close_all_vehicle_doors( *veh, here, 0 );

    // Find a diagonal fringe-to-fringe pair (both veh_at == nullptr) separated by solid hull.
    std::optional<std::pair<tripoint_bub_ms, tripoint_bub_ms>> fringe_pair;
    for( int dx = -10; dx <= 10 && !fringe_pair; ++dx ) {
        for( int dy = -10; dy <= 10 && !fringe_pair; ++dy ) {
            const tripoint_bub_ms a = origin + tripoint( dx, dy, 0 );
            if( here.veh_at( a ).has_value() ) {
                continue;
            }
            for( const tripoint_rel_ms &dir : kAllDirs ) {
                const tripoint_bub_ms b = a + dir;
                if( here.veh_at( b ).has_value() ||
                    !has_nearby_subtile_boundary( here, a, b ) ) {
                    continue;
                }
                ccb::domains::vehicles::subtile::step_actor_ctx ctx;
                ctx.ch = nullptr;
                ctx.allow_interior_slide = false;
                ctx.allow_threshold_step = true;
                ctx.assume_inside_if_on_boardable = true;
                const auto plan =
                    ccb::domains::vehicles::subtile::evaluate_vehicle_step( here, a, b, ctx );
                if( plan.verdict == ccb::domains::vehicles::subtile::step_verdict::blocked_solid ) {
                    fringe_pair = { a, b };
                    break;
                }
            }
        }
    }
    REQUIRE( fringe_pair.has_value() );
    const tripoint_bub_ms tile_a = fringe_pair->first;
    const tripoint_bub_ms tile_b = fringe_pair->second;
    REQUIRE_FALSE( here.veh_at( tile_a ).has_value() );
    REQUIRE_FALSE( here.veh_at( tile_b ).has_value() );

    monster *z = g->place_critter_at( mon_zombie, tile_a );
    REQUIRE( z != nullptr );
    CHECK_FALSE( z->will_move_to( &here, tile_b ) );

    tripoint_bub_ms blocker_pos;
    CHECK( is_melee_blocked_by_vehicle( here, tile_a, tile_b, nullptr, z ) );
    CHECK( find_vehicle_melee_blocker( here, tile_a, tile_b, nullptr, blocker_pos, z ) >= 0 );

    const character_id nid = here.place_npc( tile_a.xy(), npc_template_test_talker );
    npc *guy = g->find_npc( nid );
    REQUIRE( guy != nullptr );
    guy->setpos( here, tile_a );
    CHECK_FALSE( guy->can_move_to( tile_b, true ) );
}

TEST_CASE( "subtile_slim_bicycle_preserves_core_cargo_and_grab_destruction",
           "[vehicle][subtile][guards]" )
{
    prepare_clean_collision_map();
    map &here = get_map();
    const tripoint_bub_ms origin( 60, 60, 0 );

    SECTION( "bicycle at 0 deg keeps rear basket accessible as core tile" ) {
        vehicle *bike = here.add_vehicle( vehicle_prototype_bicycle, origin, 0_degrees, 0,
                                          veh_spawn_status::UNDAMAGED );
        REQUIRE( bike != nullptr );
        const tripoint_bub_ms rear_pos = origin + tripoint::west;
        CHECK( bike->is_world_tile_core( rear_pos - bike->pos_bub( here ) ) );
        const std::optional<vpart_reference> cargo = here.veh_at( rear_pos ).cargo();
        REQUIRE( cargo.has_value() );
        CHECK_FALSE( cargo->part().is_broken() );
    }

    SECTION( "bicycle at -90 deg keeps grabbed front section destroyable" ) {
        avatar &you = get_avatar();
        you.setpos( here, origin );
        const tripoint_bub_ms veh_origin = origin + tripoint::south_east;
        vehicle *bike = here.add_vehicle( vehicle_prototype_bicycle, veh_origin, -90_degrees, 0,
                                          veh_spawn_status::UNDAMAGED );
        REQUIRE( bike != nullptr );
        const tripoint_bub_ms grab_point = origin + tripoint::east;
        CHECK( bike->is_world_tile_core( grab_point - bike->pos_bub( here ) ) );
        you.grab( object_type::VEHICLE, tripoint_rel_ms::east );
        REQUIRE( you.get_grab_type() == object_type::VEHICLE );

        ccb::domains::maps::destroy( here, grab_point );
        CHECK( bike->get_parts_at( &here, grab_point, "", part_status_flag::available ).empty() );
        CHECK( you.get_grab_type() == object_type::NONE );
    }
}
