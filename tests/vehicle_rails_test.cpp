// Adapted from Cataclysm: Bright Nights PR #1634 (6df28dd845d38f4a2476cdaa86cd30ed213641fc)
// and PR #2112 (ba9c7bb24140a15dda82a7b390df94ab36111410) by @olanti-p (CC-BY-SA-3.0).

#include <cmath>
#include <cstdlib>
#include <optional>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

#include "avatar.h"
#include "cata_catch.h"
#include "domains/character/char_movement_ops.h"
#include "domains/map/map.h"
#include "domains/map/map_helpers.h"
#include "domains/map/map_scale_constants.h"
#include "domains/map/map_vehicle_ops.h"
#include "domains/map/map_vision_ops.h"
#include "domains/map/point.h"
#include "domains/systems/calendar.h"
#include "domains/systems/coordinates.h"
#include "domains/systems/type_id.h"
#include "domains/systems/units.h"
#include "domains/systems/units_utility.h"
#include "domains/vehicles/vehicle.h"
#include "domains/vehicles/vehicle_control.h"
#include "domains/vehicles/vehicle_kinematics.h"
#include "domains/vehicles/vehicle_rails.h"
#include "domains/vehicles/vpart_range.h"
#include "legacy_frontends/legacy_world_globals.h"
#include "map_helpers_tests.h"
#include "player_helpers.h"

namespace
{

const efftype_id effect_blind( "blind" );
const ter_str_id ter_t_pavement( "t_pavement" );
const ter_str_id ter_t_railroad_track( "t_railroad_track" );
const ter_str_id ter_t_railroad_ramp_up_low( "t_railroad_ramp_up_low" );
const ter_str_id ter_t_railroad_ramp_up_high( "t_railroad_ramp_up_high" );
const ter_str_id ter_t_railroad_ramp_down_high( "t_railroad_ramp_down_high" );
const ter_str_id ter_t_railroad_ramp_down_low( "t_railroad_ramp_down_low" );

struct rail_canvas {
    std::vector<std::string> rows;
    tripoint_rel_ms start_pos = tripoint_rel_ms::zero;
    tripoint_rel_ms end_straight = tripoint_rel_ms::zero;
    std::optional<tripoint_rel_ms> end_left;
    std::optional<tripoint_rel_ms> end_right;

    rail_canvas( std::vector<std::string> r ) : rows( std::move( r ) ) {}

    point size() const {
        return point( rows.empty() ? 0 : static_cast<int>( rows.front().size() ),
                      static_cast<int>( rows.size() ) );
    }

    void extract_markers() {
        for( int y = 0; y < static_cast<int>( rows.size() ); ++y ) {
            for( int x = 0; x < static_cast<int>( rows[y].size() ); ++x ) {
                char &ch = rows[y][x];
                if( ch == '*' ) {
                    start_pos = tripoint_rel_ms( x, y, 0 );
                    ch = 'x';
                } else if( ch == 'o' ) {
                    end_straight = tripoint_rel_ms( x, y, 0 );
                    ch = 'x';
                } else if( ch == 'l' ) {
                    end_left = tripoint_rel_ms( x, y, 0 );
                    ch = 'x';
                } else if( ch == 'r' ) {
                    end_right = tripoint_rel_ms( x, y, 0 );
                    ch = 'x';
                }
            }
        }
    }

    void apply( map &here, const tripoint_bub_ms &origin ) const {
        for( int y = 0; y < static_cast<int>( rows.size() ); ++y ) {
            for( int x = 0; x < static_cast<int>( rows[y].size() ); ++x ) {
                const tripoint_bub_ms p = origin + tripoint_rel_ms( x, y, 0 );
                switch( rows[y][x] ) {
                    case 'x':
                        here.ter_set( p, ter_t_railroad_track.id() );
                        break;
                    case 'b':
                        here.ter_set( p, ter_t_railroad_ramp_up_low.id() );
                        break;
                    case 'B':
                        here.ter_set( p, ter_t_railroad_ramp_up_high.id() );
                        break;
                    case 'c':
                        here.ter_set( p, ter_t_railroad_ramp_down_high.id() );
                        break;
                    case 'C':
                        here.ter_set( p, ter_t_railroad_ramp_down_low.id() );
                        break;
                    default:
                        here.ter_set( p, ter_t_pavement.id() );
                        break;
                }
            }
        }
    }
};

void reset_rail_test_map()
{
    calendar::turn = calendar::turn_zero;
    clear_avatar();
    clear_creatures();
    clear_npcs();
    clear_vehicles();
    avatar &u = get_avatar();
    u.setpos( get_map(), tripoint_bub_ms::zero );
    u.add_effect( effect_blind, 365_days );
    build_test_map( ter_t_pavement.id() );
}

vehicle &spawn_moving_rail_vehicle( map &here, const std::string &veh_id,
                                    const tripoint_bub_ms &target_pos,
                                    const units::angle &face_dir )
{
    const tripoint_bub_ms initial_pos( MAPSIZE_X * 3 / 4, MAPSIZE_Y * 3 / 4, 0 );
    vehicle *veh_ptr = here.add_vehicle( vproto_id( veh_id ), initial_pos, face_dir, 100,
                                         veh_spawn_status::UNDAMAGED );
    REQUIRE( veh_ptr != nullptr );
    vehicle &veh = *veh_ptr;
    for( const vpart_reference &vp : veh.get_all_parts() ) {
        veh.get_items( veh.part( vp.part_index() ) ).clear();
    }
    veh.refresh_insides();
    veh.tags.insert( "IN_CONTROL_OVERRIDE" );
    veh.engine_on = true;
    constexpr int tgt_velocity = 200;
    veh.cruise_velocity = tgt_velocity;
    veh.velocity = tgt_velocity;
    veh.vertical_velocity = 0;

    for( int i = 0; i < 3; ++i ) {
        ccb::domains::maps::vehmove( here );
        ccb::domains::vehicles::kinematics::idle( veh, here, true );
    }
    ccb::domains::maps::displace_vehicle( here, veh, target_pos - veh.pos_bub( here ) );
    return veh;
}

void run_motion( map &here, const std::string &veh_id, int move_dir,
                 const tripoint_bub_ms &start_pos, const units::angle &start_dir,
                 const units::angle &turn_delta, const tripoint_bub_ms &expected_pos,
                 const units::angle &expected_dir, bool check_on_rails = true )
{
    vehicle &veh = spawn_moving_rail_vehicle( here, veh_id, start_pos, start_dir );
    veh.turn_dir = normalize( start_dir + turn_delta );
    const int tgt_velocity = 200 * move_dir;
    veh.cruise_velocity = tgt_velocity;
    veh.velocity = tgt_velocity;

    bool always_on_rails = true;
    std::ostringstream log;
    for( int cycle = 0; cycle < 80; ++cycle ) {
        const bool on_rails = ccb::domains::vehicles::rails::is_on_rails( here, veh );
        always_on_rails &= on_rails;
        ccb::domains::maps::vehmove( here );
        ccb::domains::vehicles::kinematics::idle( veh, here, true );
        REQUIRE_FALSE( veh.skidding );
        log << veh.pos_bub( here ).to_string() << " dir="
            << std::lround( units::to_degrees( veh.face.dir() ) )
            << " on=" << ( on_rails ? 1 : 0 ) << "\n";
        if( veh.pos_bub( here ) == expected_pos ) {
            break;
        }
    }
    CAPTURE( veh_id, move_dir, start_pos, start_dir, turn_delta, expected_pos, expected_dir,
             veh.pos_bub( here ), veh.face.dir(), always_on_rails, log.str() );
    CHECK( veh.pos_bub( here ) == expected_pos );
    CHECK( units::to_degrees( normalize( veh.face.dir() ) ) ==
           Approx( units::to_degrees( normalize( expected_dir ) ) ) );
    if( check_on_rails ) {
        CHECK( always_on_rails );
    }
}

void run_canvas_case( const std::string &veh_id, rail_canvas canvas,
                      const units::angle &start_dir, const units::angle &end_straight_dir,
                      const units::angle &end_left_dir, const units::angle &end_right_dir,
                      bool check_back = true, bool check_on_rails = true )
{
    canvas.extract_markers();
    reset_rail_test_map();
    map &here = get_map();
    const tripoint_bub_ms origin( ( MAPSIZE_X - canvas.size().x ) / 2,
                                  ( MAPSIZE_Y - canvas.size().y ) / 2, 0 );
    canvas.apply( here, origin );

    const tripoint_bub_ms start = origin + canvas.start_pos;
    const tripoint_bub_ms end_s = origin + canvas.end_straight;
    const tripoint_bub_ms end_l = origin + canvas.end_left.value_or( canvas.end_straight );
    const tripoint_bub_ms end_r = origin + canvas.end_right.value_or( canvas.end_straight );

    run_motion( here, veh_id, 1, start, start_dir, 0_degrees, end_s, end_straight_dir,
                check_on_rails );
    reset_rail_test_map();
    canvas.apply( here, origin );
    run_motion( here, veh_id, 1, start, start_dir, -15_degrees, end_l, end_left_dir,
                check_on_rails );
    reset_rail_test_map();
    canvas.apply( here, origin );
    run_motion( here, veh_id, 1, start, start_dir, 15_degrees, end_r, end_right_dir,
                check_on_rails );
    if( check_back ) {
        reset_rail_test_map();
        canvas.apply( here, origin );
        run_motion( here, veh_id, -1, end_s, end_straight_dir, 0_degrees, start, start_dir,
                    check_on_rails );
    }
}

rail_canvas make_straight_shifting_left()
{
    return { {
            ".x..x..x...",
            ".x..x..x...",
            ".x..x..x...",
            ".x..x..x...",
            ".x..o..x...",
            ".x..x..x...",
            ".x..x..x...",
            ".x..x..x...",
            ".x..x..x...",
            ".x..x..x...",
            ".x..x..x...",
            "..x..x..x..",
            "..x..x..x..",
            "..x..x..x..",
            "..x..x..x..",
            "..x..x..x..",
            "..x..x..x..",
            "...x..x..x.",
            "...x..x..x.",
            "...x..x..x.",
            "...x..x..x.",
            "...x..x..x.",
            "...x..x..x.",
            "...x..*..x.",
            "...x..x..x.",
            "...x..x..x.",
            "...x..x..x.",
            "...x..x..x.",
        }
    };
}

rail_canvas make_straight_shifting_right()
{
    return { {
            "...x..x..x.",
            "...x..x..x.",
            "...x..x..x.",
            "...x..x..x.",
            "...x..o..x.",
            "...x..x..x.",
            "...x..x..x.",
            "...x..x..x.",
            "...x..x..x.",
            "...x..x..x.",
            "...x..x..x.",
            "..x..x..x..",
            "..x..x..x..",
            "..x..x..x..",
            "..x..x..x..",
            "..x..x..x..",
            "..x..x..x..",
            ".x..x..x...",
            ".x..x..x...",
            ".x..x..x...",
            ".x..x..x...",
            ".x..x..x...",
            ".x..x..x...",
            ".x..*..x...",
            ".x..x..x...",
            ".x..x..x...",
            ".x..x..x...",
            ".x..x..x...",
        }
    };
}

rail_canvas make_diag_shifting_left()
{
    return { {
            "....................x..x..x..",
            "...................x..x..x...",
            "..................x..x..x....",
            ".................x..x..x.....",
            "................x..o..x......",
            "...............x..x..x.......",
            "..............x..x..x........",
            ".............x..x..x.........",
            "............x..x..x..........",
            "...........x..x..x...........",
            "..........x..x..x............",
            "..........x..x..x............",
            ".........x..x..x.............",
            "........x..x..x..............",
            ".......x..x..x...............",
            ".......x..x..x...............",
            "......x..x..x................",
            ".....x..x..x.................",
            "....x..x..x..................",
            "...x..x..x...................",
            "..x..*..x....................",
            ".x..x..x.....................",
            "x..x..x......................",
            "..x..x.......................",
            ".x..x........................",
            "x..x.........................",
            "..x..........................",
            ".x...........................",
            "x............................",
        }
    };
}

rail_canvas make_diag_shifting_right()
{
    return { {
            "......................x..x..x..",
            ".....................x..x..x...",
            "....................x..x..x....",
            "...................x..x..x.....",
            "..................x..o..x......",
            ".................x..x..x.......",
            "................x..x..x........",
            "...............x..x..x.........",
            "..............x..x..x..........",
            ".............x..x..x...........",
            "...........xx.xx.xx............",
            "..........x..x..x..............",
            ".........x..x..x...............",
            ".......xx.xx.xx................",
            "......x..x..x..................",
            ".....x..x..x...................",
            "....x..x..x....................",
            "...x..x..x.....................",
            "..x..*..x......................",
            ".x..x..x.......................",
            "x..x..x........................",
            "..x..x.........................",
            ".x..x..........................",
            "x..x...........................",
            "..x............................",
            ".x.............................",
            "x..............................",
        }
    };
}

} // namespace

TEST_CASE( "vehicle_rail_movement_straight_and_diag", "[vehicle][railroad]" )
{
    const std::string veh_id = GENERATE( "motorcycle_rail", "motorized_draisine_trirail" );
    SECTION( "straight" ) {
        rail_canvas c{ {
                ".x..x..x.",
                ".x..x..x.",
                ".x..x..x.",
                ".x..o..x.",
                ".x..x..x.",
                ".x..x..x.",
                ".x..x..x.",
                ".x..x..x.",
                ".x..*..x.",
                ".x..x..x.",
                ".x..x..x.",
            }
        };
        run_canvas_case( veh_id, c, -90_degrees, -90_degrees, -90_degrees, -90_degrees );
    }
    SECTION( "diagonal" ) {
        rail_canvas c{ {
                "...........x..x..x.",
                "..........x..x..x..",
                ".........x..x..x...",
                "........x..o..x....",
                ".......x..x..x.....",
                "......x..x..x......",
                ".....x..x..x.......",
                "....x..x..x........",
                "...x..*..x.........",
                "..x..x..x..........",
                ".x..x..x...........",
            }
        };
        run_canvas_case( veh_id, c, -45_degrees, -45_degrees, -45_degrees, -45_degrees );
    }
}

TEST_CASE( "vehicle_rail_movement_curve_and_fork", "[vehicle][railroad]" )
{
    const std::string veh_id = GENERATE( "motorcycle_rail", "motorized_draisine_trirail" );
    SECTION( "soft_curve_right" ) {
        rail_canvas c{ {
                "............x..x..x.",
                "...........x..x..x..",
                "..........x..x..x...",
                ".........x..o..x....",
                "........x..x..x.....",
                ".......x..x..x......",
                "......x..x..x.......",
                ".....x..x..x........",
                "....x..x..x.........",
                "...x..x..x..........",
                "..x..x..x...........",
                ".x..x..x............",
                ".x..x..x............",
                ".x..x..x............",
                ".x..x..x............",
                ".x..*..x............",
                ".x..x..x............",
                ".x..x..x............",
            }
        };
        run_canvas_case( veh_id, c, -90_degrees, -45_degrees, -45_degrees, -45_degrees );
    }
    SECTION( "fork_straight_left_right" ) {
        if( veh_id == "motorcycle_rail" ) {
            rail_canvas c{ {
                    ".x...x...x.",
                    "..l..o..r..",
                    "...x.x.x...",
                    "....xxx....",
                    ".....*.....",
                    ".....x.....",
                    ".....x.....",
                    ".....x.....",
                }
            };
            run_canvas_case( veh_id, c, -90_degrees, -90_degrees, -135_degrees, -45_degrees );
        } else {
            rail_canvas c{ {
                    ".x..x..x.",
                    ".x..o..x.",
                    ".x..x..x.",
                    ".x..*..x.",
                    ".x..x..x.",
                    ".x..x..x.",
                }
            };
            c.extract_markers();
            reset_rail_test_map();
            map &here = get_map();
            const tripoint_bub_ms origin( 40, 40, 0 );
            c.apply( here, origin );
            CHECK( ccb::domains::vehicles::rails::can_use_rails(
                       spawn_moving_rail_vehicle( here, veh_id, origin + c.start_pos, -90_degrees ) ) );
        }
    }
}

TEST_CASE( "vehicle_rail_movement_shifting", "[vehicle][railroad]" )
{
    const std::string veh_id = GENERATE( "motorcycle_rail", "motorized_draisine_trirail" );
    SECTION( "straight_shifting_left" ) {
        run_canvas_case( veh_id, make_straight_shifting_left(),
                         -90_degrees, -90_degrees, -90_degrees, -90_degrees );
    }
    SECTION( "straight_shifting_right" ) {
        run_canvas_case( veh_id, make_straight_shifting_right(),
                         -90_degrees, -90_degrees, -90_degrees, -90_degrees );
    }
    SECTION( "diag_shifting_left" ) {
        run_canvas_case( veh_id, make_diag_shifting_left(),
                         -45_degrees, -45_degrees, -45_degrees, -45_degrees );
    }
    SECTION( "diag_shifting_right" ) {
        run_canvas_case( veh_id, make_diag_shifting_right(),
                         -45_degrees, -45_degrees, -45_degrees, -45_degrees );
    }
}

TEST_CASE( "vehicle_rail_snap_back_and_handbrake_no_skid", "[vehicle][railroad]" )
{
    reset_rail_test_map();
    map &here = get_map();
    const tripoint_bub_ms center( 60, 60, 0 );
    for( int y = -10; y <= 10; ++y ) {
        here.ter_set( center + tripoint_rel_ms( -3, y, 0 ), ter_t_railroad_track.id() );
        here.ter_set( center + tripoint_rel_ms( 0, y, 0 ), ter_t_railroad_track.id() );
        here.ter_set( center + tripoint_rel_ms( 3, y, 0 ), ter_t_railroad_track.id() );
    }
    SECTION( "snap_back_from_15_degrees" ) {
        vehicle &veh = spawn_moving_rail_vehicle( here, "motorized_draisine_trirail", center,
                       -75_degrees );
        CHECK_FALSE( ccb::domains::vehicles::rails::is_on_rails( here, veh ) );
        const auto res = ccb::domains::vehicles::rails::process_movement_on_rails( here, veh );
        CHECK( res.do_turn );
        CHECK( units::to_degrees( normalize( res.turn_dir ) ) == Approx( 270.0 ) );
    }
    SECTION( "handbrake_never_skids_on_rails" ) {
        vehicle &veh = spawn_moving_rail_vehicle( here, "motorized_draisine_trirail", center,
                       -90_degrees );
        REQUIRE( ccb::domains::vehicles::rails::is_on_rails( here, veh ) );
        avatar &driver = get_avatar();
        const auto controls = veh.get_avail_parts( "CONTROLS" );
        const auto it = controls.begin();
        REQUIRE( it != controls.end() );
        const tripoint_bub_ms seat_pos = veh.bub_part_pos( here, it->part() );
        driver.setpos( here, seat_pos );
        ccb::domains::maps::board_vehicle( here, seat_pos, &driver );
        REQUIRE( driver.body_state().in_vehicle );
        driver.body_state().controlling_vehicle = true;
        veh.last_turn = 15_degrees;
        veh.velocity = 10000;
        REQUIRE( ::brake_vehicle( driver, here ) );
        CHECK_FALSE( veh.skidding );
    }
}
