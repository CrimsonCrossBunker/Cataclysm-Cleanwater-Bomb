#include <algorithm>
#include <array>
#include <climits>
#include <cmath>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include "cata_catch.h"
#include "domains/character/character.h"
#include "domains/creatures/monster.h"
#include "domains/map/gates.h"
#include "domains/map/line.h"
#include "domains/map/map.h"
#include "domains/map/map_pathfinding_ops.h"
#include "domains/map/map_vision_ops.h"
#include "domains/map/pathfinding.h"
#include "domains/movement/movement_system.h"
#include "domains/npc/npc.h"
#include "domains/systems/cata_scope_helpers.h"
#include "domains/systems/coordinates.h"
#include "domains/systems/type_id.h"
#include "domains/systems/units.h"
#include "domains/vehicles/veh_type.h"
#include "domains/vehicles/vehicle.h"
#include "domains/vehicles/vehicle_interaction_ops.h"
#include "domains/vehicles/vehicle_subtile.h"
#include "domains/vehicles/vpart_position.h"
#include "vehicle_subtile_test_helpers.h"

namespace
{

using namespace vehicle_subtile_test;

void verify_fringe_walkable_no_airwall( map &here, Character &you, vehicle &veh,
                                        const std::vector<tripoint_bub_ms> &fringe_tiles )
{
    if( fringe_tiles.empty() ) {
        return;
    }
    const tripoint_bub_ms origin = veh.pos_bub( here );
    const auto &ms = ccb::domains::movement::default_movement_system();
    bool walked = false;
    for( const tripoint_bub_ms &fp : fringe_tiles ) {
        for( const tripoint_rel_ms &d : kOrthoDirs ) {
            const tripoint_bub_ms adj = fp + d;
            if( here.veh_at( adj ).has_value() ||
                veh.find_world_tile_cell( adj - origin ) != nullptr ) {
                continue;
            }
            const tripoint_abs_ms fp_abs = here.get_abs( fp );
            reset_actor_to_state( here, you, veh, { here.get_abs( adj ), -1 } );
            you.set_moves( 500 );
            if( ms.execute_avatar_step( you, here, fp - adj, nullptr ) ) {
                CHECK( you.pos_abs() == fp_abs );
                CHECK_FALSE( you.is_boarded_in_vehicle() );
                walked = true;
                break;
            }
        }
        if( walked ) {
            break;
        }
    }
    CHECK( walked );
}

std::optional<subtile_bfs_state> find_nearest_ground_state(
    const map &here, const std::map<subtile_bfs_state, subtile_bfs_edge> &parent,
    const tripoint_abs_ms &ref_pos )
{
    std::optional<subtile_bfs_state> gnd;
    int best_dist = INT_MAX;
    for( const auto &[st, _] : parent ) {
        const tripoint_bub_ms st_bub = here.get_bub( st.pos );
        if( st.part_idx < 0 && here.inbounds( st_bub ) && !here.veh_at( st_bub ).has_value() ) {
            const int d = rl_dist( st.pos, ref_pos );
            if( d >= 2 && d < best_dist ) {
                best_dist = d;
                gnd = st;
            }
        }
    }
    return gnd;
}

std::optional<subtile_bfs_state> find_mount_goal_state(
    const vehicle &veh, const std::map<subtile_bfs_state, subtile_bfs_edge> &parent,
    const point_rel_ms &target_mount )
{
    for( const auto &[st, _] : parent ) {
        if( st.part_idx >= 0 && veh.part( st.part_idx ).mount == target_mount ) {
            return st;
        }
    }
    return std::nullopt;
}

void verify_osprey_tail_ramp_both_sides( map &here, Character &you, vehicle &osprey,
        const int cabin_idx, const subtile_bfs_state &cabin_state )
{
    close_all_vehicle_doors( osprey, here, 0 );
    int rear_opened = 0;
    int ramp_left_idx = -1;
    int ramp_right_idx = -1;
    for( int i = 0; i < osprey.part_count(); ++i ) {
        const vehicle_part &vp = osprey.part( i );
        if( vp.removed || vp.is_fake || vp.mount_level != 0 ) {
            continue;
        }
        if( vp.mount.x() == -78 &&
            ccb::domains::vehicles::subtile::is_openable_door_part( vp.info() ) ) {
            osprey.part( i ).locked = false;
            ccb::domains::vehicles::interaction::open_or_close( osprey, here, i, true );
            ++rear_opened;
        }
        if( vp.info().has_flag( VPFLAG_BOARDABLE ) ) {
            if( vp.mount == point_rel_ms( -84, -6 ) ) {
                ramp_left_idx = i;
            } else if( vp.mount == point_rel_ms( -84, 6 ) ) {
                ramp_right_idx = i;
            }
        }
    }
    REQUIRE( rear_opened == 3 );
    REQUIRE( ramp_left_idx >= 0 );
    REQUIRE( ramp_right_idx >= 0 );
    osprey.refresh();
    here.invalidate_map_cache( 0 );
    ccb::domains::maps::build_map_cache( here, 0, true );

    const auto local_y = [&]( const tripoint_abs_ms & p ) -> double {
        const tripoint_abs_ms o = osprey.pos_abs();
        const double dx = static_cast<double>( p.x() - o.x() ) * osprey.grid_scale;
        const double dy = static_cast<double>( p.y() - o.y() ) * osprey.grid_scale;
        const double rad = units::to_radians( osprey.face.dir() );
        return -std::sin( rad ) * dx + std::cos( rad ) * dy;
    };

    const auto ramp_exit = run_character_vehicle_bfs( here, you, osprey, cabin_state, true, 8 );
    std::optional<subtile_bfs_state> left_gnd;
    std::optional<subtile_bfs_state> right_gnd;
    int left_best = INT_MAX;
    int right_best = INT_MAX;
    for( const auto &[st, edge] : ramp_exit ) {
        if( st.part_idx >= 0 ) {
            continue;
        }
        const tripoint_bub_ms st_bub = here.get_bub( st.pos );
        if( !here.inbounds( st_bub ) || here.veh_at( st_bub ).has_value() ) {
            continue;
        }
        const bool from_ramp = edge.prev.part_idx >= 0 &&
                               osprey.part( edge.prev.part_idx ).mount.x() == -84;
        const double ly = local_y( st.pos );
        if( ly < -8.0 ) {
            const int bias = from_ramp ? 10 : 0;
            const int d = rl_dist( st.pos, osprey.abs_part_pos( ramp_left_idx ) ) - bias;
            if( d < left_best ) {
                left_best = d;
                left_gnd = st;
            }
        } else if( ly > 8.0 ) {
            const int bias = from_ramp ? 10 : 0;
            const int d = rl_dist( st.pos, osprey.abs_part_pos( ramp_right_idx ) ) - bias;
            if( d < right_best ) {
                right_best = d;
                right_gnd = st;
            }
        }
    }
    REQUIRE( left_gnd.has_value() );
    REQUIRE( right_gnd.has_value() );

    for( const subtile_bfs_state &side_gnd : {
             *left_gnd, *right_gnd
         } ) {
        const auto out_steps = reconstruct_bfs_steps( ramp_exit, cabin_state, side_gnd );
        REQUIRE_FALSE( out_steps.empty() );
        reset_actor_to_state( here, you, osprey, cabin_state );
        execute_avatar_steps( here, you, out_steps );
        CHECK_FALSE( you.is_boarded_in_vehicle() );

        const auto board_map = run_character_vehicle_bfs( here, you, osprey, side_gnd, true, 8 );
        const point_rel_ms cabin_mt = osprey.part( cabin_idx ).mount;
        const auto reboard_goal = find_mount_goal_state( osprey, board_map, cabin_mt );
        REQUIRE( reboard_goal.has_value() );
        const auto in_steps = reconstruct_bfs_steps( board_map, side_gnd, *reboard_goal );
        REQUIRE_FALSE( in_steps.empty() );
        reset_actor_to_state( here, you, osprey, side_gnd );
        execute_avatar_steps( here, you, in_steps );
        CHECK( you.is_boarded_in_vehicle() );

        pathfinding_settings tail_pf = you.get_pathfinding_settings();
        tail_pf.bash_strength.clear();
        tail_pf.allow_open_doors = false;
        tail_pf.max_dist = 60;
        tail_pf.max_length = 120;
        CHECK_FALSE( ccb::domains::maps::route(
                         here, here.get_bub( side_gnd.pos ),
                         pathfinding_target::point( here.get_bub( cabin_state.pos ) ),
                         tail_pf ).empty() );
    }
}

void verify_helicopter_disembark_reboard( const std::string &heli_id, const units::angle facing )
{
    using namespace ccb::domains::vehicles::subtile;

    CAPTURE( heli_id, units::to_degrees( facing ) );
    prepare_clean_collision_map();
    map &here = get_map();
    Character &you = get_player_character();

    vehicle *heli = here.add_vehicle( vproto_id( heli_id ), tripoint_bub_ms( 60, 60, 0 ),
                                      facing, 0, veh_spawn_status::UNDAMAGED );
    REQUIRE( heli != nullptr );
    CHECK( find_subtile_split_components( *heli, {} ).empty() );
    for( const vehicle_part &vp : heli->parts ) {
        if( !vp.removed && !vp.is_fake ) {
            CHECK( vp.mount_level == 0 );
        }
    }

    close_all_vehicle_doors( *heli, here, 0 );
    const tripoint_bub_ms origin = heli->pos_bub( here );
    std::vector<tripoint_bub_ms> fringe_tiles;
    for( const auto &[rel, cell] : heli->world_tile_cells ) {
        if( rel.z() == 0 && cell.tier == tile_occupancy_tier::fringe ) {
            const tripoint_bub_ms fp = origin + rel;
            fringe_tiles.push_back( fp );
            CHECK_FALSE( here.veh_at( fp ).has_value() );
            CHECK( here.is_outside( fp ) );
        }
    }
    verify_fringe_walkable_no_airwall( here, you, *heli, fringe_tiles );

    open_all_vehicle_doors( *heli, here, 0 );
    std::vector<int> seats;
    for( int i = 0; i < heli->part_count(); ++i ) {
        const vehicle_part &vp = heli->part( i );
        if( !vp.removed && !vp.is_fake && vp.mount_level == 0 &&
            vp.info().has_flag( "SEAT" ) && vp.info().has_flag( VPFLAG_BOARDABLE ) ) {
            seats.push_back( i );
        }
    }
    REQUIRE_FALSE( seats.empty() );
    std::vector<int> test_seats;
    if( heli_id.find( "helicopter_apache" ) != std::string::npos ) {
        test_seats = seats;
    } else {
        int pilot = seats.front();
        for( const int s : seats ) {
            if( part_has_controls_at_mount( *heli, s ) ) {
                pilot = s;
                break;
            }
        }
        test_seats.push_back( pilot );
    }

    for( const int seat_idx : test_seats ) {
        const subtile_bfs_state seat_st{ heli->abs_part_pos( seat_idx ), seat_idx };
        const auto exit_p = run_character_vehicle_bfs( here, you, *heli, seat_st, true, 6 );
        const auto gnd_st = find_nearest_ground_state( here, exit_p, seat_st.pos );
        REQUIRE( gnd_st.has_value() );
        reset_actor_to_state( here, you, *heli, seat_st );
        execute_avatar_steps( here, you, reconstruct_bfs_steps( exit_p, seat_st, *gnd_st ) );
        CHECK_FALSE( you.is_boarded_in_vehicle() );

        const auto back_p = run_character_vehicle_bfs( here, you, *heli, *gnd_st, true, 6 );
        const auto back_goal = find_mount_goal_state( *heli, back_p, heli->part( seat_idx ).mount );
        REQUIRE( back_goal.has_value() );
        reset_actor_to_state( here, you, *heli, *gnd_st );
        execute_avatar_steps( here, you, reconstruct_bfs_steps( back_p, *gnd_st, *back_goal ) );
        CHECK( you.is_boarded_in_vehicle() );
        const int landed = heli->find_passenger_part( you );
        REQUIRE( landed >= 0 );
        CHECK( heli->part( landed ).mount == heli->part( seat_idx ).mount );
    }
}

void verify_sealed_osprey_isolation( map &here, Character &you, vehicle &osprey )
{
    using namespace ccb::domains::vehicles::subtile;
    const std::vector<int> standables = collect_standable_parts( osprey, 0 );
    REQUIRE_FALSE( standables.empty() );
    int verified_pairs = 0;
    for( const int idx : standables ) {
        const vehicle_part &svp = osprey.part( idx );
        if( svp.mount.x() <= -84 || ( svp.info().has_flag( VPFLAG_OBSTACLE ) && svp.open == 0 ) ) {
            continue;
        }
        for( const tripoint_rel_ms &d : kAllDirs ) {
            const tripoint_bub_ms in_pos = osprey.bub_part_pos( here, idx );
            const tripoint_bub_ms out_pos = in_pos + d;
            if( here.veh_at( out_pos ).has_value() ) {
                continue;
            }
            step_actor_ctx out_ctx;
            out_ctx.ch = nullptr;
            out_ctx.assume_inside_if_on_boardable = false;
            const auto enter_plan = evaluate_vehicle_step( here, out_pos, in_pos, out_ctx );
            const bool on_open_ramp = enter_plan.verdict == step_verdict::clear &&
                                      enter_plan.target_vehicle == &osprey &&
                                      enter_plan.target_part_idx >= 0 &&
                                      osprey.part( enter_plan.target_part_idx ).mount.x() <= -84;
            CHECK( ( enter_plan.verdict != step_verdict::clear || on_open_ramp ) );

            if( verified_pairs < 3 && enter_plan.verdict == step_verdict::blocked_solid ) {
                reset_actor_to_state( here, you, osprey, { osprey.abs_part_pos( idx ), idx } );
                const tripoint_bub_ms cur_in = osprey.bub_part_pos( here, idx );
                const tripoint_bub_ms cur_out = cur_in + d;
                CHECK( has_subtile_melee_barrier( here, cur_out, cur_in, nullptr, &you ) );
                CHECK( is_melee_blocked_by_vehicle( here, cur_out, cur_in, &you, nullptr ) );
                CHECK( has_subtile_opaque_barrier( here, cur_out, cur_in, nullptr, &you ) );

                monster &zed = spawn_test_monster( "mon_zombie", cur_out );
                CHECK_FALSE( zed.is_adjacent( &you, true ) );
                clear_creatures();
                const tripoint_abs_ms away = here.get_abs( tripoint_bub_ms( 25, 25, 0 ) );
                reset_actor_to_state( here, you, osprey, { away, -1 } );
                ++verified_pairs;
            }
        }
    }
    CHECK( verified_pairs > 0 );
}

} // namespace

TEST_CASE( "subtile_rv_interior_reachability_and_narrow_door_no_self_block",
           "[vehicle][subtile][collision_redesign]" )
{
    on_out_of_scope cleanup( []() {
        clear_creatures();
        clear_npcs();
        clear_vehicles();
        clear_avatar();
    } );

    const std::vector<std::string> camper_protos = {
        "rv", "lux_rv", "surv_rv", "van_camper", "bus_tour", "apc", "rv_double_decker"
    };
    for( const std::string &proto_name : camper_protos ) {
        CAPTURE( proto_name );
        prepare_clean_collision_map();
        map &here = get_map();
        Character &you = get_player_character();
        vehicle *veh = here.add_vehicle( vproto_id( proto_name ), tripoint_bub_ms( 60, 60, 0 ),
                                         0_degrees, 0, veh_spawn_status::UNDAMAGED );
        REQUIRE( veh != nullptr );
        open_all_vehicle_doors( *veh, here, 0 );

        const std::vector<int> standables = collect_standable_parts( *veh, 0 );
        REQUIRE_FALSE( standables.empty() );
        int start_idx = standables.front();
        for( const int idx : standables ) {
            if( veh->part( idx ).info().has_flag( "SEAT" ) ) {
                start_idx = idx;
                break;
            }
        }
        const subtile_bfs_state start_state{ veh->abs_part_pos( start_idx ), start_idx };
        const auto parent = run_character_vehicle_bfs( here, you, *veh, start_state, false );
        std::set<point_rel_ms> reached_mounts;
        for( const auto &[st, _] : parent ) {
            if( st.part_idx >= 0 ) {
                reached_mounts.insert( veh->part( st.part_idx ).mount );
            }
        }
        for( const int idx : standables ) {
            if( veh->part( idx ).info().id.str().find( "door_trunk" ) != std::string::npos ) {
                continue;
            }
            CHECK( reached_mounts.count( veh->part( idx ).mount ) == 1 );
        }
    }

    SECTION( "rv driver seat does not self-block adjacent narrow door closure" ) {
        prepare_clean_collision_map();
        map &here = get_map();
        Character &you = get_player_character();
        vehicle *rv = here.add_vehicle( vproto_id( "rv" ), tripoint_bub_ms( 60, 60, 0 ),
                                        0_degrees, 0, veh_spawn_status::UNDAMAGED );
        REQUIRE( rv != nullptr );
        open_all_vehicle_doors( *rv, here, 0 );
        int seat_idx = -1;
        for( int i = 0; i < rv->part_count(); ++i ) {
            const vehicle_part &vp = rv->part( i );
            if( !vp.removed && !vp.is_fake && vp.mount_level == 0 &&
                vp.info().has_flag( "SEAT" ) && part_has_controls_at_mount( *rv, i ) ) {
                seat_idx = i;
                break;
            }
        }
        REQUIRE( seat_idx >= 0 );
        const subtile_bfs_state start_state{ rv->abs_part_pos( seat_idx ), seat_idx };
        reset_actor_to_state( here, you, *rv, start_state );
        int side_door_idx = -1;
        for( int i = 0; i < rv->part_count(); ++i ) {
            const vehicle_part &vp = rv->part( i );
            if( !vp.removed && !vp.is_fake && vp.mount_level == 0 &&
                ccb::domains::vehicles::subtile::is_openable_door_part( vp.info() ) &&
                vp.open != 0 && rl_dist( rv->abs_part_pos( i ), start_state.pos ) <= 1 ) {
                side_door_idx = i;
                break;
            }
        }
        REQUIRE( side_door_idx >= 0 );
        CHECK_FALSE( doors::check_mon_blocking_door( you, rv->abs_part_pos( side_door_idx ) ) );
    }
}

TEST_CASE( "subtile_osprey_tail_ramp_and_helicopter_fleet_angles",
           "[vehicle][subtile][collision_redesign][pathfinding]" )
{
    on_out_of_scope cleanup( []() {
        clear_creatures();
        clear_npcs();
        clear_vehicles();
        clear_avatar();
    } );

    for( const char *osprey_id : {
             "helicopter_osprey_2a", "helicopter_osprey_2b", "helicopter_osprey_2c"
         } ) {
        prepare_clean_collision_map();
        map &here = get_map();
        vehicle *osprey = here.add_vehicle( vproto_id( osprey_id ), tripoint_bub_ms( 60, 60, 0 ),
                                            0_degrees, 0, veh_spawn_status::UNDAMAGED );
        REQUIRE( osprey != nullptr );
        using ccb::domains::vehicles::subtile::find_subtile_split_components;
        CHECK( find_subtile_split_components( *osprey, {} ).empty() );
        int tail_boom_parts = 0;
        for( const vehicle_part &vp : osprey->parts ) {
            if( !vp.removed && !vp.is_fake ) {
                CHECK( vp.mount_level == 0 );
                tail_boom_parts += ( vp.mount.x() <= -90 ) ? 1 : 0;
            }
        }
        CHECK( tail_boom_parts > 0 );
    }

    for( const units::angle facing : {
             0_degrees, 45_degrees, 90_degrees
         } ) {
        CAPTURE( units::to_degrees( facing ) );
        prepare_clean_collision_map();
        map &here = get_map();
        Character &you = get_player_character();
        vehicle *osprey = here.add_vehicle( vproto_id( "helicopter_osprey_2a" ),
                                            tripoint_bub_ms( 60, 60, 0 ), facing, 0,
                                            veh_spawn_status::UNDAMAGED );
        REQUIRE( osprey != nullptr );
        open_all_vehicle_doors( *osprey, here, 0 );

        int cabin_idx = -1;
        for( int i = 0; i < osprey->part_count(); ++i ) {
            const vehicle_part &vp = osprey->part( i );
            if( !vp.removed && !vp.is_fake && vp.mount_level == 0 &&
                vp.info().has_flag( VPFLAG_BOARDABLE ) &&
                vp.mount.x() <= -30 && vp.mount.x() >= -72 && std::abs( vp.mount.y() ) <= 6 ) {
                cabin_idx = i;
                break;
            }
        }
        REQUIRE( cabin_idx >= 0 );
        const subtile_bfs_state cabin_state{ osprey->abs_part_pos( cabin_idx ), cabin_idx };
        const auto exit_map = run_character_vehicle_bfs( here, you, *osprey, cabin_state, true, 6 );
        const auto gnd_state = find_nearest_ground_state( here, exit_map, cabin_state.pos );
        REQUIRE( gnd_state.has_value() );
        reset_actor_to_state( here, you, *osprey, cabin_state );
        const auto esteps = reconstruct_bfs_steps( exit_map, cabin_state, *gnd_state );
        execute_avatar_steps( here, you, esteps );
        CHECK_FALSE( you.is_boarded_in_vehicle() );
        const auto board_map = run_character_vehicle_bfs( here, you, *osprey, *gnd_state, true, 6 );
        const auto reboard_goal = find_mount_goal_state( *osprey, board_map,
                                  osprey->part( cabin_idx ).mount );
        REQUIRE( reboard_goal.has_value() );
        reset_actor_to_state( here, you, *osprey, *gnd_state );
        const auto bsteps = reconstruct_bfs_steps( board_map, *gnd_state, *reboard_goal );
        execute_avatar_steps( here, you, bsteps );
        CHECK( you.is_boarded_in_vehicle() );

        verify_osprey_tail_ramp_both_sides( here, you, *osprey, cabin_idx, cabin_state );
    }

    SECTION( "helicopter fleet single-body fringe and disembark reboard across 0 and 45 deg" ) {
        const std::vector<std::string> heli_protos = {
            "helicopter_blackhawk_3a", "helicopter_blackhawk_3b", "helicopter_blackhawk_3c",
            "helicopter_apache_1a", "helicopter_apache_1b", "helicopter_apache_1c",
            "SmallFlier1", "Medevac1"
        };
        for( const std::string &heli_id : heli_protos ) {
            for( const units::angle facing : {
                     0_degrees, 45_degrees
                 } ) {
                verify_helicopter_disembark_reboard( heli_id, facing );
            }
        }
    }
}

TEST_CASE( "subtile_fringe_airwall_elimination_nudge_and_combat_vision_isolation",
           "[vehicle][subtile][collision_redesign]" )
{
    using namespace ccb::domains::vehicles::subtile;
    on_out_of_scope cleanup( []() {
        clear_creatures();
        clear_npcs();
        clear_vehicles();
        clear_avatar();
    } );

    for( const units::angle facing : {
             0_degrees, 45_degrees
         } ) {
        CAPTURE( units::to_degrees( facing ) );
        prepare_clean_collision_map();
        map &here = get_map();
        Character &you = get_player_character();
        vehicle *osprey = here.add_vehicle( vproto_id( "helicopter_osprey_2a" ),
                                            tripoint_bub_ms( 60, 60, 0 ), facing, 0,
                                            veh_spawn_status::UNDAMAGED );
        REQUIRE( osprey != nullptr );
        close_all_vehicle_doors( *osprey, here, 0 );

        const tripoint_bub_ms origin = osprey->pos_bub( here );
        std::vector<tripoint_bub_ms> fringe_tiles;
        int nonzero_nudge_count = 0;
        for( const auto &[rel, cell] : osprey->world_tile_cells ) {
            if( rel.z() != 0 || cell.tier != tile_occupancy_tier::fringe ) {
                continue;
            }
            const tripoint_bub_ms p = origin + rel;
            fringe_tiles.push_back( p );
            CHECK_FALSE( here.veh_at( p ).has_value() );
            CHECK( here.is_outside( p ) );
            const auto [nx, ny] = compute_fringe_nudge_at( here, p );
            CHECK( std::abs( nx ) <= 0.28 + 1e-6 );
            CHECK( std::abs( ny ) <= 0.28 + 1e-6 );
            if( std::abs( nx ) > 1e-4 || std::abs( ny ) > 1e-4 ) {
                ++nonzero_nudge_count;
            }
        }
        REQUIRE_FALSE( fringe_tiles.empty() );
        CHECK( nonzero_nudge_count > 0 );
        verify_fringe_walkable_no_airwall( here, you, *osprey, fringe_tiles );
        verify_sealed_osprey_isolation( here, you, *osprey );
    }
}

TEST_CASE( "subtile_cube_van_cheap_180_deg_reentry_regression",
           "[vehicle][subtile][collision_redesign]" )
{
    on_out_of_scope cleanup( []() {
        clear_creatures();
        clear_npcs();
        clear_vehicles();
        clear_avatar();
    } );

    prepare_clean_collision_map();
    map &here = get_map();
    Character &you = get_player_character();
    vehicle *van = here.add_vehicle( vproto_id( "cube_van_cheap" ), tripoint_bub_ms( 60, 60, 0 ),
                                     180_degrees, 0, veh_spawn_status::UNDAMAGED );
    REQUIRE( van != nullptr );
    open_all_vehicle_doors( *van, here, 0 );

    int driver_seat = -1;
    for( int i = 0; i < van->part_count(); ++i ) {
        const vehicle_part &vp = van->part( i );
        if( !vp.removed && !vp.is_fake && vp.mount_level == 0 &&
            vp.info().has_flag( VPFLAG_BOARDABLE ) && part_has_controls_at_mount( *van, i ) ) {
            driver_seat = i;
            break;
        }
    }
    REQUIRE( driver_seat >= 0 );

    const subtile_bfs_state seat_st{ van->abs_part_pos( driver_seat ), driver_seat };
    const auto exit_map = run_character_vehicle_bfs( here, you, *van, seat_st, true, 6 );
    const auto gnd_st = find_nearest_ground_state( here, exit_map, seat_st.pos );
    REQUIRE( gnd_st.has_value() );

    reset_actor_to_state( here, you, *van, seat_st );
    execute_avatar_steps( here, you, reconstruct_bfs_steps( exit_map, seat_st, *gnd_st ) );
    CHECK_FALSE( you.is_boarded_in_vehicle() );

    const auto reentry_map = run_character_vehicle_bfs( here, you, *van, *gnd_st, true, 6 );
    const auto goal_st = find_mount_goal_state( *van, reentry_map, van->part( driver_seat ).mount );
    REQUIRE( goal_st.has_value() );
    reset_actor_to_state( here, you, *van, *gnd_st );
    execute_avatar_steps( here, you, reconstruct_bfs_steps( reentry_map, *gnd_st, *goal_st ) );
    CHECK( you.is_boarded_in_vehicle() );
    const int landed = van->find_passenger_part( you );
    REQUIRE( landed >= 0 );
    CHECK( part_has_controls_at_mount( *van, landed ) );
}
