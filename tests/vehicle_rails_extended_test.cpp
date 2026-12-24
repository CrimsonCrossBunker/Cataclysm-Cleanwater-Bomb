// Adapted from Cataclysm: Bright Nights PR #1634 (6df28dd845d38f4a2476cdaa86cd30ed213641fc)
// by @olanti-p (CC-BY-SA-3.0) and CBN main z-level ramp rail checks.

#include <cmath>
#include <optional>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

#include "avatar.h"
#include "cata_catch.h"
#include "domains/map/map.h"
#include "domains/map/map_helpers.h"
#include "domains/map/map_scale_constants.h"
#include "domains/map/map_vehicle_ops.h"
#include "domains/map/point.h"
#include "domains/systems/calendar.h"
#include "domains/systems/coordinates.h"
#include "domains/systems/type_id.h"
#include "domains/systems/units.h"
#include "domains/systems/units_utility.h"
#include "domains/vehicles/vehicle.h"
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
const ter_str_id ter_t_rock( "t_rock" );
const ter_str_id ter_t_open_air( "t_open_air" );
const ter_str_id ter_t_railroad_track( "t_railroad_track" );
const ter_str_id ter_t_concrete_ramp_up_low( "t_concrete_ramp_up_low" );
const ter_str_id ter_t_concrete_ramp_up_high( "t_concrete_ramp_up_high" );
const ter_str_id ter_t_concrete_ramp_down_high( "t_concrete_ramp_down_high" );
const ter_str_id ter_t_concrete_ramp_down_low( "t_concrete_ramp_down_low" );
const ter_str_id ter_t_railroad_ramp_up_low( "t_railroad_ramp_up_low" );
const ter_str_id ter_t_railroad_ramp_up_high( "t_railroad_ramp_up_high" );
const ter_str_id ter_t_railroad_ramp_down_high( "t_railroad_ramp_down_high" );
const ter_str_id ter_t_railroad_ramp_down_low( "t_railroad_ramp_down_low" );

struct multi_rail_canvas {
    std::vector<std::vector<std::string>> layers;
    tripoint_rel_ms start_pos = tripoint_rel_ms::zero;
    tripoint_rel_ms end_straight = tripoint_rel_ms::zero;
    std::optional<tripoint_rel_ms> end_left;
    std::optional<tripoint_rel_ms> end_right;

    multi_rail_canvas( std::vector<std::string> single_layer )
        : layers{ std::move( single_layer ) } {}

    multi_rail_canvas( std::vector<std::vector<std::string>> multi_layers )
        : layers( std::move( multi_layers ) ) {}

    point size() const {
        if( layers.empty() || layers.front().empty() ) {
            return point::zero;
        }
        return point( static_cast<int>( layers.front().front().size() ),
                      static_cast<int>( layers.front().size() ) );
    }

    void extract_markers( char start_ter = 'x', char end_ter = 'x', char right_ter = 'x' ) {
        for( size_t z = 0; z < layers.size(); ++z ) {
            for( size_t y = 0; y < layers[z].size(); ++y ) {
                for( size_t x = 0; x < layers[z][y].size(); ++x ) {
                    char &ch = layers[z][y][x];
                    const tripoint_rel_ms pos( static_cast<int>( x ), static_cast<int>( y ),
                                               static_cast<int>( z ) );
                    if( ch == '*' ) {
                        start_pos = pos;
                        ch = start_ter;
                    } else if( ch == 'o' ) {
                        end_straight = pos;
                        ch = end_ter;
                    } else if( ch == 'l' ) {
                        end_left = pos;
                        ch = end_ter;
                    } else if( ch == 'r' ) {
                        end_right = pos;
                        ch = right_ter;
                    }
                }
            }
        }
    }

    void apply( map &here, const tripoint_bub_ms &origin ) const {
        for( size_t z = 0; z < layers.size(); ++z ) {
            for( size_t y = 0; y < layers[z].size(); ++y ) {
                for( size_t x = 0; x < layers[z][y].size(); ++x ) {
                    const tripoint_bub_ms p = origin + tripoint_rel_ms( static_cast<int>( x ),
                                              static_cast<int>( y ), static_cast<int>( z ) );
                    switch( layers[z][y][x] ) {
                        case 'x':
                            here.ter_set( p, ter_t_railroad_track.id() );
                            break;
                        case '#':
                            here.ter_set( p, ter_t_rock.id() );
                            break;
                        case ' ':
                            here.ter_set( p, ter_t_open_air.id() );
                            break;
                        case 'u':
                            here.ter_set( p, ter_t_concrete_ramp_up_low.id() );
                            break;
                        case 'U':
                            here.ter_set( p, ter_t_concrete_ramp_up_high.id() );
                            break;
                        case 'b':
                            here.ter_set( p, ter_t_railroad_ramp_up_low.id() );
                            break;
                        case 'B':
                            here.ter_set( p, ter_t_railroad_ramp_up_high.id() );
                            break;
                        case 'd':
                            here.ter_set( p, ter_t_concrete_ramp_down_high.id() );
                            break;
                        case 'D':
                            here.ter_set( p, ter_t_concrete_ramp_down_low.id() );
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
    }
};

void reset_rail_ext_map()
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

vehicle &spawn_moving_vehicle( map &here, const std::string &veh_id,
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
    veh.cruise_velocity = 200;
    veh.velocity = 200;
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
                 const units::angle &expected_dir, bool check_on_rails )
{
    vehicle &veh = spawn_moving_vehicle( here, veh_id, start_pos, start_dir );
    veh.turn_dir = normalize( start_dir + turn_delta );
    const int tgt_velocity = 200 * move_dir;
    veh.cruise_velocity = tgt_velocity;
    veh.velocity = tgt_velocity;

    bool always_on_rails = true;
    std::ostringstream log;
    for( int cycle = 0; cycle < 100; ++cycle ) {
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

void run_canvas_case( const std::string &veh_id, multi_rail_canvas canvas,
                      const units::angle &start_dir, const units::angle &end_straight_dir,
                      const units::angle &end_left_dir, const units::angle &end_right_dir,
                      bool check_back = true, bool check_on_rails = true,
                      char start_ter = 'x', char end_ter = 'x', char right_ter = 'x' )
{
    canvas.extract_markers( start_ter, end_ter, right_ter );
    const tripoint_bub_ms origin( ( MAPSIZE_X - canvas.size().x ) / 2,
                                  ( MAPSIZE_Y - canvas.size().y ) / 2, 0 );
    const tripoint_bub_ms start = origin + canvas.start_pos;
    const tripoint_bub_ms end_s = origin + canvas.end_straight;
    const tripoint_bub_ms end_l = origin + canvas.end_left.value_or( canvas.end_straight );
    const tripoint_bub_ms end_r = origin + canvas.end_right.value_or( canvas.end_straight );

    auto run_dir = [&]( int move_dir, const tripoint_bub_ms & from, const units::angle & fdir,
    const units::angle & delta, const tripoint_bub_ms & to, const units::angle & tdir ) {
        reset_rail_ext_map();
        map &here = get_map();
        canvas.apply( here, origin );
        run_motion( here, veh_id, move_dir, from, fdir, delta, to, tdir, check_on_rails );
    };

    run_dir( 1, start, start_dir, 0_degrees, end_s, end_straight_dir );
    run_dir( 1, start, start_dir, -15_degrees, end_l, end_left_dir );
    run_dir( 1, start, start_dir, 15_degrees, end_r, end_right_dir );
    if( check_back ) {
        run_dir( -1, end_s, end_straight_dir, 0_degrees, start, start_dir );
    }
}

multi_rail_canvas make_empty_terrain()
{
    return { {
            ".........",
            ".........",
            ".........",
            ".........",
            "..l.o.r..",
            ".........",
            ".........",
            ".........",
            ".........",
            ".........",
            ".........",
            ".........",
            ".........",
            ".........",
            "....*....",
            ".........",
            ".........",
            ".........",
            ".........",
        }
    };
}

multi_rail_canvas make_rails_straight_start_outside()
{
    return { {
            ".........x..x..x.........",
            ".........x..x..x.........",
            ".........x..x..x.........",
            ".........x..x..x.........",
            ".........x..l..x.........",
            ".........x..x..x.........",
            ".........x..x..x.........",
            ".........x..x..x.........",
            ".........x..x..x.........",
            ".........x..x..x.........",
            ".........x..x..x.........",
            ".........x..x..x.........",
            ".........x..x..x.........",
            ".........x..o..x.........",
            ".........x..x..x.....r...",
            ".........x..x..x.........",
            ".........x..x..x.........",
            ".........x..x..x.........",
            ".........x..x..x.........",
            ".........x..x..x.........",
            ".........x..x..x.........",
            ".........x..x..x.........",
            ".........x..x..x.........",
            ".........x..x..x.........",
            ".........x..x..x.........",
            ".........x..x..x.........",
            ".........x..x..x.........",
            ".........x..x..x.........",
            ".........x..x..x.........",
            "......*..x..x..x.........",
            ".........x..x..x.........",
            ".........x..x..x.........",
        }
    };
}

multi_rail_canvas make_rails_diag_end()
{
    return { {
            "..............................",
            ".....................xxxxxxxxx",
            "....................x.........",
            "...................x..........",
            "..................x..xxxxoxxxx",
            ".................x..x.........",
            "................x..x..........",
            "...............x..x..xxxxxxxxx",
            "..............x..x..x.........",
            ".............x..x..x..........",
            "............x..x..x...........",
            "...........x..x..x............",
            "..........x..x..x.............",
            ".........x..x..x..............",
            "........x..x..x...............",
            ".......x..x..x................",
            "......x..x..x.................",
            ".....x..x..x..................",
            "....x..*..x...................",
            "...x..x..x....................",
            "..x..x..x.....................",
            ".x..x..x......................",
            "x..x..x.......................",
            "..x..x........................",
            ".x..x.........................",
            "x..x..........................",
            "..x...........................",
            ".x............................",
            "x.............................",
            "..............................",
        }
    };
}

multi_rail_canvas make_rails_cross()
{
    return { {
            "..............x..x..x.............",
            "..............x..x..x.............",
            "..............x..x..x.............",
            "..............x..x..x.............",
            "..............x..o..x.............",
            "..............x..x..x.............",
            "..............x..x..x.............",
            "..............x..x..x.............",
            "..............x..x..x.............",
            "..............x..x..x.............",
            "xxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxx",
            "..............x..x..x.............",
            "..............x..x..x.............",
            "xxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxx",
            "..............x..x..x.............",
            "..............x..x..x.............",
            "xxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxx",
            "..............x..x..x.............",
            "..............x..x..x.............",
            "..............x..x..x.............",
            "..............x..x..x.............",
            "..............x..x..x.............",
            "..............x..*..x.............",
            "..............x..x..x.............",
            "..............x..x..x.............",
            "..............x..x..x.............",
            "..............x..x..x.............",
        }
    };
}

multi_rail_canvas make_rails_tee_straight()
{
    return { {
            ".x..x..x........x..x..x................",
            "..x..x..x.......x..x..x................",
            "...x..x..x......x..x..x................",
            "....x..x..x.....x..x..x................",
            ".....x..l..x....x..o..x................",
            "......x..x..x...x..x..x................",
            ".......x..x..x..x..x..x................",
            "........x..x..x.x..x..x................",
            ".........x..x..xx..x..x................",
            "..........x..x..x..x..x................",
            "...........x..x.xx.x..x................",
            "............x..xx.xx..x................",
            ".............x..x..x..x........x..x..x.",
            "..............x.xx.xx.x.......x..x..x..",
            "...............xx.xx.xx......x..x..x...",
            "................x..x..x.....x..x..x....",
            "................x..x..x....x..r..x.....",
            "................x..x..x...x..x..x......",
            "................x..x..x..x..x..x.......",
            "................x..x..x.x..x..x........",
            "................x..x..xx..x..x.........",
            "................x..x..x..x..x..........",
            "................x..x.xx.x..x...........",
            "................x..xx.xx..x............",
            "................x..x..x..x.............",
            "................x.xx.xx.x..............",
            "................xx.xx.xx...............",
            "................x..x..x................",
            "................x..x..x................",
            "................x..*..x................",
            "................x..x..x................",
            "................x..x..x................",
            "................x..x..x................",
            "................x..x..x................",
        }
    };
}

multi_rail_canvas make_rails_tee_diag()
{
    return { {
            "..................x..x..x.........x..x..x..",
            "..................x..x..x........x..x..x...",
            "..................x..x..x.......x..x..x....",
            "..................x..x..x......x..x..x.....",
            "..................x..l..x.....x..o..x......",
            "..................x..x..x....x..x..x.......",
            "..................x..x..x...x..x..x........",
            "..................x..x..x..x..x..x.........",
            "..................x..x..x.x..x..x..........",
            "..................x..x..xx..x..x...........",
            "..................x..x..x..x..x............",
            "..................x..x.xx.x..x.............",
            "..................x..xx.xx..x..............",
            "..................x..x..x..x...............",
            "..................x.xx.xx.x................",
            "..................xx.xx.xx.................",
            "..................x..x..x..................",
            ".................x..x..x...................",
            "................x..x..x....................",
            "...............x..x..x.....................",
            "..............x..x..x......................",
            ".............xxxxxxxxxxxxxxxxxxxxxxxxxxxxxx",
            "............x..x..x........................",
            "...........x..x..x.........................",
            "..........x..xxxxxxxxxxxxxxxxxxxxxxxxrxxxxx",
            ".........x..x..x...........................",
            "........x..x..x............................",
            ".......x..x..xxxxxxxxxxxxxxxxxxxxxxxxxxxxxx",
            "......x..x..x..............................",
            ".....x..x..x...............................",
            "....x..*..x................................",
            "...x..x..x.................................",
            "..x..x..x..................................",
            ".x..x..x...................................",
            "x..x..x....................................",
            "..x..x.....................................",
            ".x..x......................................",
            "x..x.......................................",
            "..x........................................",
            ".x.........................................",
            "x..........................................",
            "...........................................",
        }
    };
}

multi_rail_canvas make_rails_straight_ramp()
{
    return { {
            {
                "#########",
                "#########",
                "#########",
                "#########",
                "#########",
                "#########",
                "#########",
                "#########",
                "#########",
                "UBUUBUUBU",
                "ubuubuubu",
                ".x..x..x.",
                ".x..x..x.",
                ".x..x..x.",
                ".x..x..x.",
                ".x..x..x.",
                ".x..x..x.",
                ".x..*..x.",
                ".x..x..x.",
                ".x..x..x.",
                ".x..x..x.",
                ".x..x..x.",
            },
            {
                ".x..x..x.",
                ".x..x..x.",
                ".x..x..x.",
                ".x..x..x.",
                ".x..o..x.",
                ".x..x..x.",
                ".x..x..x.",
                ".x..x..x.",
                ".x..x..x.",
                "dcddcddcd",
                "DCDDCDDCD",
                "         ",
                "         ",
                "         ",
                "         ",
                "         ",
                "         ",
                "         ",
                "         ",
                "         ",
                "         ",
                "         ",
            },
        }
    };
}

} // namespace

TEST_CASE( "vehicle_rail_movement_derailed", "[vehicle][railroad]" )
{
    SECTION( "no_rails" ) {
        const std::string veh_id = GENERATE( "motorcycle_rail", "motorized_draisine_trirail" );
        run_canvas_case( veh_id, make_empty_terrain(),
                         -90_degrees, -90_degrees, -105_degrees, -75_degrees,
                         false, false, '.', '.', '.' );
    }
    SECTION( "get_on_straight_rails" ) {
        run_canvas_case( "motorized_draisine_trirail", make_rails_straight_start_outside(),
                         -60_degrees, -90_degrees, -90_degrees, -45_degrees,
                         false, false, '.', 'x', '.' );
    }
}

TEST_CASE( "vehicle_rail_movement_extended_tracks", "[vehicle][railroad]" )
{
    const std::string veh_id = GENERATE( "motorcycle_rail", "motorized_draisine_trirail" );
    SECTION( "leave_diagonal" ) {
        run_canvas_case( veh_id, make_rails_diag_end(),
                         -45_degrees, 0_degrees, 0_degrees, 0_degrees );
    }
    SECTION( "rail_crossing" ) {
        run_canvas_case( veh_id, make_rails_cross(),
                         -90_degrees, -90_degrees, -90_degrees, -90_degrees );
    }
}

TEST_CASE( "vehicle_rail_movement_trirail_forks", "[vehicle][railroad]" )
{
    const std::string veh_id = GENERATE( "motorcycle_rail", "motorized_draisine_trirail" );
    const bool check_back = veh_id != "motorcycle_rail";
    SECTION( "rails_tee_straight" ) {
        run_canvas_case( veh_id, make_rails_tee_straight(),
                         -90_degrees, -90_degrees, -135_degrees, -45_degrees,
                         check_back );
    }
    SECTION( "rails_tee_diag" ) {
        run_canvas_case( veh_id, make_rails_tee_diag(),
                         -45_degrees, -45_degrees, -90_degrees, 0_degrees,
                         check_back );
    }
}

TEST_CASE( "vehicle_rail_movement_ramp", "[vehicle][railroad][ramp]" )
{
    const std::string veh_id = GENERATE( "motorcycle_rail", "motorized_draisine_trirail" );
    SECTION( "straight_ramp" ) {
        run_canvas_case( veh_id, make_rails_straight_ramp(),
                         -90_degrees, -90_degrees, -90_degrees, -90_degrees,
                         true, true );
    }
}
