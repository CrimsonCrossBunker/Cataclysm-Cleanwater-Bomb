#include <array>
#include <cmath>
#include <optional>
#include <set>
#include <string>
#include <vector>

#include "cata_catch.h"
#include "domains/character/character.h"
#include "domains/game/action.h"
#include "domains/game/sim_world.h"
#include "domains/map/gates.h"
#include "domains/map/map.h"
#include "domains/map/map_vehicle_ops.h"
#include "domains/movement/movement_system.h"
#include "domains/npc/npc.h"
#include "domains/systems/calendar.h"
#include "domains/systems/cata_scope_helpers.h"
#include "domains/systems/coordinates.h"
#include "domains/systems/enums.h"
#include "domains/systems/type_id.h"
#include "domains/systems/units.h"
#include "domains/vehicles/veh_type.h"
#include "domains/vehicles/vehicle.h"
#include "domains/vehicles/vehicle_interaction_ops.h"
#include "domains/vehicles/vehicle_subtile.h"
#include "domains/vehicles/vehicle_topology_ops.h"
#include "domains/vehicles/vpart_position.h"
#include "game.h"
#include "item.h"
#include "legacy_frontends/legacy_world_globals.h"
#include "vehicle_subtile_test_helpers.h"

namespace
{

using namespace vehicle_subtile_test;

void verify_apache_ortho_board_and_disembark( const std::string &apache_id,
        const units::angle facing )
{
    using namespace ccb::domains::vehicles::subtile;

    CAPTURE( apache_id, units::to_degrees( facing ) );
    prepare_clean_collision_map();
    map &here = get_map();
    Character &you = get_player_character();
    const auto &ms = ccb::domains::movement::default_movement_system();

    vehicle *heli = here.add_vehicle( vproto_id( apache_id ), tripoint_bub_ms( 60, 60, 0 ),
                                      facing, 0, veh_spawn_status::UNDAMAGED );
    REQUIRE( heli != nullptr );
    lock_and_close_reset_doors( *heli, here, 0 );

    std::vector<int> door_indices;
    for( int i = 0; i < heli->part_count(); ++i ) {
        const vehicle_part &vp = heli->part( i );
        if( !vp.removed && !vp.is_fake && !vp.is_broken() && vp.mount_level == 0 &&
            is_openable_door_part( vp.info() ) &&
            heli->part_with_feature( vp.mount, "WINDOW", true ) >= 0 ) {
            door_indices.push_back( i );
        }
    }
    REQUIRE_FALSE( door_indices.empty() );

    int bumped_door = -1;
    tripoint_abs_ms start_grass_abs;
    tripoint_rel_ms bump_dir;
    for( const int d_idx : door_indices ) {
        const tripoint_bub_ms d_bub = heli->bub_part_pos( here, d_idx );
        for( const tripoint_rel_ms &dir : kOrthoDirs ) {
            const tripoint_bub_ms out_bub = d_bub - dir;
            if( !here.inbounds( out_bub ) || here.veh_at( out_bub ).has_value() ) {
                continue;
            }
            reset_actor_to_state( here, you, *heli, { here.get_abs( out_bub ), -1 } );
            step_actor_ctx ctx;
            ctx.ch = &you;
            const subtile_step_plan plan = evaluate_vehicle_step(
                                               here, you.pos_bub( here ),
                                               you.pos_bub( here ) + dir, ctx );
            if( plan.verdict == step_verdict::blocked_door &&
                plan.target_vehicle == heli && plan.blocker_part_idx == d_idx ) {
                bumped_door = d_idx;
                start_grass_abs = you.pos_abs();
                bump_dir = dir;
                break;
            }
        }
        if( bumped_door >= 0 ) {
            break;
        }
    }
    REQUIRE( bumped_door >= 0 );

    // Step 1: Bump closed door open from exterior grass.
    reset_actor_to_state( here, you, *heli, { start_grass_abs, -1 } );
    you.set_moves( 500 );
    REQUIRE( ms.execute_avatar_step( you, here, bump_dir, nullptr ) );
    CHECK( heli->part( bumped_door ).open != 0 );
    CHECK_FALSE( you.is_boarded_in_vehicle() );

    // Step 2: Orthogonal-only BFS from outside grass -> CONTROLS seat.
    const subtile_bfs_state outside_st{ start_grass_abs, -1 };
    const auto board_map = run_character_vehicle_bfs( here, you, *heli, outside_st, true, 6, true );
    std::optional<subtile_bfs_state> controls_goal;
    for( const auto &[st, _] : board_map ) {
        if( st.part_idx >= 0 && part_has_controls_at_mount( *heli, st.part_idx ) ) {
            controls_goal = st;
            break;
        }
    }
    REQUIRE( controls_goal.has_value() );
    const auto board_steps = reconstruct_bfs_steps( board_map, outside_st, *controls_goal );
    REQUIRE_FALSE( board_steps.empty() );
    reset_actor_to_state( here, you, *heli, outside_st );
    for( const tripoint_rel_ms &d : board_steps ) {
        REQUIRE( std::abs( d.x() ) + std::abs( d.y() ) == 1 );
        you.set_moves( 500 );
        REQUIRE( ms.execute_avatar_step( you, here, d, nullptr ) );
    }
    const int seated_part = heli->find_passenger_part( you );
    REQUIRE( seated_part >= 0 );
    CHECK( part_has_controls_at_mount( *heli, seated_part ) );

    // Step 3: Orthogonal-only disembark back to pure ground.
    const subtile_bfs_state seated_st{ you.pos_abs(), seated_part };
    const auto exit_map = run_character_vehicle_bfs( here, you, *heli, seated_st, true, 6, true );
    std::optional<subtile_bfs_state> ground_goal;
    for( const auto &[st, _] : exit_map ) {
        const tripoint_bub_ms st_bub = here.get_bub( st.pos );
        if( st.part_idx < 0 && here.inbounds( st_bub ) && !here.veh_at( st_bub ).has_value() ) {
            ground_goal = st;
            break;
        }
    }
    REQUIRE( ground_goal.has_value() );
    const auto exit_steps = reconstruct_bfs_steps( exit_map, seated_st, *ground_goal );
    REQUIRE_FALSE( exit_steps.empty() );
    reset_actor_to_state( here, you, *heli, seated_st );
    for( const tripoint_rel_ms &d : exit_steps ) {
        REQUIRE( std::abs( d.x() ) + std::abs( d.y() ) == 1 );
        you.set_moves( 500 );
        REQUIRE( ms.execute_avatar_step( you, here, d, nullptr ) );
    }
    CHECK_FALSE( you.is_boarded_in_vehicle() );
    CHECK_FALSE( here.veh_at( you.pos_bub( here ) ).has_value() );
}

} // namespace

TEST_CASE( "subtile_apache_bump_open_and_orthogonal_boarding",
           "[vehicle][subtile][collision_redesign]" )
{
    const restore_on_out_of_scope restore_safe( g->sim_world().safe_mode );
    g->sim_world().safe_mode = SAFE_MODE_OFF;
    on_out_of_scope cleanup( []() {
        clear_creatures();
        clear_npcs();
        clear_vehicles();
        clear_avatar();
    } );

    for( const std::string &apache_id :
         std::array<std::string, 2> { "helicopter_apache_1a", "helicopter_apache_1b" } ) {
        const std::array<units::angle, 5> facings = {
            0_degrees, 45_degrees, 90_degrees, 180_degrees, 270_degrees
        };
        for( const units::angle facing : facings ) {
            verify_apache_ortho_board_and_disembark( apache_id, facing );
        }
    }
}

TEST_CASE( "subtile_electronic_lock_curtain_hatch_and_inside_only_doors",
           "[vehicle][subtile][collision_redesign]" )
{
    using namespace ccb::domains::vehicles::subtile;
    const restore_on_out_of_scope restore_safe( g->sim_world().safe_mode );
    g->sim_world().safe_mode = SAFE_MODE_OFF;
    on_out_of_scope cleanup( []() {
        clear_creatures();
        clear_npcs();
        clear_vehicles();
        clear_avatar();
    } );

    SECTION( "apache electronic lock o-key detection and paired car_key_fob unlock" ) {
        prepare_clean_collision_map();
        map &here = get_map();
        Character &you = get_player_character();
        vehicle *heli = here.add_vehicle( vproto_id( "helicopter_apache_1a" ),
                                          tripoint_bub_ms( 60, 60, 0 ), 0_degrees, 0,
                                          veh_spawn_status::UNDAMAGED );
        REQUIRE( heli != nullptr );
        lock_and_close_reset_doors( *heli, here, 0 );

        int door_idx = -1;
        for( int i = 0; i < heli->part_count(); ++i ) {
            const vehicle_part &vp = heli->part( i );
            if( !vp.removed && !vp.is_fake && !vp.is_broken() &&
                is_openable_door_part( vp.info() ) && vp.info().has_flag( "LOCKABLE_DOOR" ) ) {
                door_idx = i;
                break;
            }
        }
        REQUIRE( door_idx >= 0 );
        REQUIRE( ccb::domains::vehicles::topology::install_part(
                     *heli, here, heli->part( door_idx ).mount_pos3(),
                     vpart_id( "door_elock" ) ) >= 0 );
        heli->refresh();
        heli->assign_electronic_key_id();
        heli->lock_all_closed();
        REQUIRE( heli->part( door_idx ).locked );

        const tripoint_bub_ms door_pos = heli->bub_part_pos( here, door_idx );
        tripoint_bub_ms out_pos;
        bool found_out = false;
        for( const tripoint_rel_ms &dir : kOrthoDirs ) {
            const tripoint_bub_ms cand = door_pos + dir;
            if( here.inbounds( cand ) && !here.veh_at( cand ).has_value() ) {
                out_pos = cand;
                found_out = true;
                break;
            }
        }
        REQUIRE( found_out );
        you.setpos( here, out_pos );

        const tripoint_bub_ms cur_door_pos = heli->bub_part_pos( here, door_idx );
        CHECK( can_interact_at( ACTION_OPEN, here, cur_door_pos ) );
        CHECK( doors::begin_open( here, you, cur_door_pos ).result == open_tile_result::OPEN_FAIL );
        CHECK( heli->part( door_idx ).locked );

        you.wear_item( item( itype_id( "backpack" ) ), false );
        item paired_key(
            itype_id( "car_key_fob" ), calendar::start_of_cataclysm_for( here.world() ) );
        paired_key.set_var( "vehicle_lock_id", std::to_string( heli->lock_key_id ) );
        you.i_add( paired_key );
        you.set_moves( 500 );
        CHECK( doors::open_immediately( here, you, cur_door_pos ) );
        CHECK_FALSE( heli->part( door_idx ).locked );
        CHECK( heli->part( door_idx ).open != 0 );
    }

    SECTION( "osprey 3-panel rear hatch linked opening" ) {
        prepare_clean_collision_map();
        map &here = get_map();
        vehicle *osprey = here.add_vehicle( vproto_id( "helicopter_osprey_2a" ),
                                            tripoint_bub_ms( 60, 60, 0 ), 0_degrees, 0,
                                            veh_spawn_status::UNDAMAGED );
        REQUIRE( osprey != nullptr );
        lock_and_close_reset_doors( *osprey, here, 0 );

        std::vector<int> rear_hatches;
        for( int i = 0; i < osprey->part_count(); ++i ) {
            const vehicle_part &vp = osprey->part( i );
            if( !vp.removed && !vp.is_fake && vp.mount.x() == -78 &&
                vp.info().id == vpart_id( "hatch_opaque" ) ) {
                rear_hatches.push_back( i );
            }
        }
        REQUIRE( rear_hatches.size() == 3 );
        ccb::domains::vehicles::interaction::open( *osprey, here, rear_hatches.front() );
        for( const int idx : rear_hatches ) {
            CHECK( osprey->part( idx ).open != 0 );
        }
    }

    SECTION( "bump-to-open respects OPENCLOSE_INSIDE from outside vs inside" ) {
        prepare_clean_collision_map();
        map &here = get_map();
        Character &you = get_player_character();
        const auto &ms = ccb::domains::movement::default_movement_system();

        const vpart_id inside_only_door( "door_wood_opaque" );
        REQUIRE( inside_only_door.is_valid() );
        const bool had_flag = inside_only_door->has_flag( "OPENCLOSE_INSIDE" );
        auto &mutable_flags = const_cast<std::set<std::string> &>( inside_only_door->get_flags() );
        if( !had_flag ) {
            mutable_flags.insert( "OPENCLOSE_INSIDE" );
        }
        on_out_of_scope restore_flag( [&]() {
            if( !had_flag ) {
                mutable_flags.erase( "OPENCLOSE_INSIDE" );
            }
        } );

        vehicle &veh = spawn_blank_subtile_vehicle( here, tripoint_bub_ms( 60, 60, 0 ), 8 );
        install_and_sync( veh, here, point_rel_ms( 0, 0 ), "frame" );
        install_and_sync( veh, here, point_rel_ms( 6, 0 ), "frame" );
        const int seat_idx = ccb::domains::vehicles::topology::install_part(
                                 veh, here, tripoint_rel_ms( 0, 0, 0 ), vpart_id( "seat" ) );
        const int door_idx = ccb::domains::vehicles::topology::install_part(
                                 veh, here, tripoint_rel_ms( 6, 0, 0 ), inside_only_door );
        REQUIRE( seat_idx >= 0 );
        REQUIRE( door_idx >= 0 );
        ccb::domains::vehicles::topology::precalc_mounts(
            veh, 0, veh.face.dir(), point_rel_ms::zero );
        veh.refresh();
        ccb::domains::maps::cache_vehicle_parts( here, veh );
        here.invalidate_map_cache( 0 );
        ccb::domains::maps::build_map_cache( here, 0, true );

        const tripoint_bub_ms out_bub = veh.bub_part_pos( here, door_idx ) +
                                        ( veh.bub_part_pos( here, door_idx ) -
                                          veh.bub_part_pos( here, seat_idx ) );
        reset_actor_to_state( here, you, veh, { here.get_abs( out_bub ), -1 } );
        you.set_moves( 500 );
        CHECK_FALSE( ms.execute_avatar_step(
                         you, here, veh.bub_part_pos( here, door_idx ) - you.pos_bub( here ),
                         nullptr ) );
        CHECK( veh.part( door_idx ).open == 0 );

        reset_actor_to_state( here, you, veh, { veh.abs_part_pos( seat_idx ), seat_idx } );
        you.set_moves( 500 );
        CHECK( ms.execute_avatar_step(
                   you, here, veh.bub_part_pos( here, door_idx ) - you.pos_bub( here ),
                   nullptr ) );
        CHECK( veh.part( door_idx ).open != 0 );
    }

    SECTION( "van_camper inside driver seat opens v_curtain before door_subtile" ) {
        prepare_clean_collision_map();
        map &here = get_map();
        Character &you = get_player_character();
        CHECK_FALSE( is_openable_door_part( *vpart_id( "v_curtain" ) ) );

        vehicle *camper = here.add_vehicle( vproto_id( "van_camper" ),
                                            tripoint_bub_ms( 60, 60, 0 ), 0_degrees, 0,
                                            veh_spawn_status::UNDAMAGED );
        REQUIRE( camper != nullptr );
        lock_and_close_reset_doors( *camper, here, 0 );

        int seat_idx = -1;
        int door_idx = -1;
        int curtain_idx = -1;
        for( int i = 0; i < camper->part_count(); ++i ) {
            const vehicle_part &vp = camper->part( i );
            if( vp.removed || vp.is_fake || vp.mount_level != 0 ) {
                continue;
            }
            if( seat_idx < 0 && vp.info().has_flag( VPFLAG_BOARDABLE ) &&
                part_has_controls_at_mount( *camper, i ) ) {
                seat_idx = i;
            }
            if( vp.mount == point_rel_ms( 0, -7 ) ) {
                if( vp.info().id == vpart_id( "door_subtile" ) ) {
                    door_idx = i;
                } else if( vp.info().id == vpart_id( "v_curtain" ) ) {
                    curtain_idx = i;
                }
            }
        }
        REQUIRE( seat_idx >= 0 );
        REQUIRE( door_idx >= 0 );
        REQUIRE( curtain_idx >= 0 );
        if( camper->part( curtain_idx ).open != 0 ) {
            ccb::domains::vehicles::interaction::open_or_close( *camper, here, curtain_idx, false );
        }
        reset_actor_to_state( here, you, *camper, { camper->abs_part_pos( seat_idx ), seat_idx } );
        const tripoint_bub_ms target_dir_tile = you.pos_bub( here ) + tripoint_rel_ms( 0, -1, 0 );

        you.set_moves( 500 );
        REQUIRE( doors::open_immediately( here, you, target_dir_tile ) );
        CHECK( camper->part( curtain_idx ).open != 0 );
        CHECK( camper->part( door_idx ).open == 0 );

        you.set_moves( 500 );
        REQUIRE( doors::open_immediately( here, you, target_dir_tile ) );
        CHECK( camper->part( door_idx ).open != 0 );
    }
}

TEST_CASE( "subtile_threshold_step_frunk_guard_and_shared_tile_npc",
           "[vehicle][subtile][collision_redesign]" )
{
    using namespace ccb::domains::vehicles::subtile;
    const restore_on_out_of_scope restore_safe( g->sim_world().safe_mode );
    g->sim_world().safe_mode = SAFE_MODE_OFF;
    on_out_of_scope cleanup( []() {
        clear_creatures();
        clear_npcs();
        clear_vehicles();
        clear_avatar();
    } );

    SECTION( "standalone narrow door single-step threshold boarding" ) {
        prepare_clean_collision_map();
        map &here = get_map();
        Character &you = get_player_character();
        vehicle &veh = spawn_blank_subtile_vehicle( here, tripoint_bub_ms( 60, 60, 0 ), 8 );
        install_and_sync( veh, here, point_rel_ms( 0, 0 ), "frame" );
        const int narrow_frame = ccb::domains::vehicles::topology::install_part(
                                     veh, here, tripoint_rel_ms( 6, 0, 0 ),
                                     vpart_id( "frame_narrow" ) );
        veh.part( narrow_frame ).variant = "horizontal";
        const int seat_idx = ccb::domains::vehicles::topology::install_part(
                                 veh, here, tripoint_rel_ms( 0, 0, 0 ), vpart_id( "seat" ) );
        const int door_idx = ccb::domains::vehicles::topology::install_part(
                                 veh, here, tripoint_rel_ms( 6, 0, 0 ),
                                 vpart_id( "door_subtile" ) );
        veh.part( door_idx ).variant = "horizontal";
        ccb::domains::vehicles::topology::precalc_mounts(
            veh, 0, veh.face.dir(), point_rel_ms::zero );
        veh.refresh();
        ccb::domains::maps::cache_vehicle_parts( here, veh );
        here.invalidate_map_cache( 0 );
        ccb::domains::maps::build_map_cache( here, 0, true );

        const tripoint_abs_ms seat_abs = veh.abs_part_pos( seat_idx );
        const tripoint_bub_ms outside_pos = veh.bub_part_pos( here, door_idx ) +
                                            ( veh.bub_part_pos( here, door_idx ) -
                                              veh.bub_part_pos( here, seat_idx ) );
        reset_actor_to_state( here, you, veh, { here.get_abs( outside_pos ), -1 } );

        step_actor_ctx ctx;
        ctx.ch = &you;
        ctx.allow_threshold_step = true;
        CHECK( evaluate_vehicle_step( here, you.pos_bub( here ),
                                      veh.bub_part_pos( here, door_idx ), ctx ).verdict ==
               step_verdict::blocked_door );

        ccb::domains::vehicles::interaction::open_or_close( veh, here, door_idx, true );
        veh.refresh();
        const subtile_step_plan open_plan = evaluate_vehicle_step(
                                                here, you.pos_bub( here ),
                                                veh.bub_part_pos( here, door_idx ), ctx );
        CHECK( open_plan.verdict == step_verdict::clear );
        CHECK( open_plan.is_threshold_step );
        CHECK( open_plan.target_part_idx == seat_idx );

        you.set_moves( 500 );
        const auto &ms = ccb::domains::movement::default_movement_system();
        REQUIRE( ms.execute_avatar_step(
                     you, here, veh.bub_part_pos( here, door_idx ) - you.pos_bub( here ),
                     nullptr ) );
        CHECK( you.pos_abs() == seat_abs );
        CHECK( veh.find_passenger_part( you ) == seat_idx );
    }

    SECTION( "45-deg rv narrow door orthogonal threshold step and shared-tile npc bypass" ) {
        prepare_clean_collision_map();
        map &here = get_map();
        Character &you = get_player_character();
        const auto &ms = ccb::domains::movement::default_movement_system();
        vehicle *rv = here.add_vehicle( vproto_id( "rv" ), tripoint_bub_ms( 60, 60, 0 ),
                                        45_degrees, 0, veh_spawn_status::UNDAMAGED );
        REQUIRE( rv != nullptr );
        lock_and_close_reset_doors( *rv, here, 0 );

        int driver_seat = -1;
        int codriver_seat = -1;
        int codriver_door = -1;
        for( int i = 0; i < rv->part_count(); ++i ) {
            const vehicle_part &vp = rv->part( i );
            if( vp.removed || vp.is_fake || vp.mount_level != 0 ) {
                continue;
            }
            if( vp.mount == point_rel_ms( 0, -5 ) && vp.info().has_flag( VPFLAG_BOARDABLE ) ) {
                driver_seat = i;
            } else if( vp.mount == point_rel_ms( 0, 5 ) &&
                       vp.info().has_flag( VPFLAG_BOARDABLE ) ) {
                codriver_seat = i;
            } else if( vp.mount == point_rel_ms( 0, 9 ) && is_openable_door_part( vp.info() ) ) {
                codriver_door = i;
            }
        }
        REQUIRE( driver_seat >= 0 );
        REQUIRE( codriver_seat >= 0 );
        REQUIRE( codriver_door >= 0 );
        REQUIRE( rv->abs_part_pos( driver_seat ) == rv->abs_part_pos( codriver_seat ) );

        ccb::domains::vehicles::interaction::open_or_close( *rv, here, codriver_door, true );
        npc &buddy = spawn_npc( point_bub_ms( 25, 25 ), "test_talker" );
        buddy.setpos( here, rv->bub_part_pos( here, driver_seat ) );
        ccb::domains::maps::board_vehicle_part( here, *rv, driver_seat, &buddy );
        REQUIRE( rv->find_passenger_part( buddy ) == driver_seat );

        const tripoint_bub_ms door_bub = rv->bub_part_pos( here, codriver_door );
        bool boarded_codriver = false;
        for( const tripoint_rel_ms &dir : kOrthoDirs ) {
            const tripoint_bub_ms out_bub = door_bub - dir;
            if( !here.inbounds( out_bub ) || here.veh_at( out_bub ).has_value() ) {
                continue;
            }
            reset_actor_to_state( here, you, *rv, { here.get_abs( out_bub ), -1 } );
            you.set_moves( 500 );
            if( ms.execute_avatar_step( you, here, dir, nullptr ) && you.is_boarded_in_vehicle() ) {
                const int p = rv->find_passenger_part( you );
                if( p >= 0 && p != driver_seat ) {
                    boarded_codriver = true;
                    CHECK( rv->find_passenger_part( buddy ) == driver_seat );
                    break;
                }
            }
        }
        CHECK( boarded_codriver );
    }

    SECTION( "car_micro open frunk prevents cross-car teleport" ) {
        prepare_clean_collision_map();
        map &here = get_map();
        Character &you = get_player_character();
        const auto &ms = ccb::domains::movement::default_movement_system();
        vehicle *micro = here.add_vehicle( vproto_id( "car_micro" ), tripoint_bub_ms( 60, 60, 0 ),
                                           0_degrees, 0, veh_spawn_status::UNDAMAGED );
        REQUIRE( micro != nullptr );

        int frunk_idx = -1;
        for( int i = 0; i < micro->part_count(); ++i ) {
            if( !micro->part( i ).removed && !micro->part( i ).is_fake &&
                micro->part( i ).info().id == vpart_id( "frunk" ) ) {
                frunk_idx = i;
                break;
            }
        }
        REQUIRE( frunk_idx >= 0 );
        ccb::domains::vehicles::interaction::open_or_close( *micro, here, frunk_idx, true );
        const tripoint_bub_ms nose_grass =
            micro->bub_part_pos( here, frunk_idx ) + tripoint_rel_ms( 1, 0, 0 );
        const tripoint_abs_ms nose_abs = here.get_abs( nose_grass );
        reset_actor_to_state( here, you, *micro, { nose_abs, -1 } );

        step_actor_ctx ctx;
        ctx.ch = &you;
        CHECK( evaluate_vehicle_step( here, you.pos_bub( here ),
                                      micro->bub_part_pos( here, frunk_idx ), ctx ).verdict !=
               step_verdict::clear );
        you.set_moves( 500 );
        ms.execute_avatar_step( you, here,
                                micro->bub_part_pos( here, frunk_idx ) -
                                you.pos_bub( here ), nullptr );
        CHECK( you.pos_abs() == nose_abs );
        CHECK_FALSE( you.is_boarded_in_vehicle() );
    }
}
