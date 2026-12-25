#include <cmath>
#include <string>
#include <vector>

#include "avatar.h"
#include "cata_catch.h"
#include "domains/character/char_movement_ops.h"
#include "domains/map/map.h"
#include "domains/map/map_helpers.h"
#include "domains/map/map_scale_constants.h"
#include "domains/map/map_vehicle_ops.h"
#include "domains/systems/calendar.h"
#include "domains/systems/coordinates.h"
#include "domains/systems/type_id.h"
#include "domains/systems/units.h"
#include "domains/systems/units_utility.h"
#include "domains/vehicles/vehicle.h"
#include "domains/vehicles/vehicle_kinematics.h"
#include "domains/vehicles/vehicle_rails.h"
#include "domains/vehicles/vehicle_sleep.h"
#include "domains/vehicles/vpart_range.h"
#include "legacy_frontends/legacy_world_globals.h"
#include "map_helpers_tests.h"
#include "player_helpers.h"

namespace
{

const efftype_id effect_blind( "blind" );
const ter_str_id ter_t_pavement( "t_pavement" );
const ter_str_id ter_t_railroad_track( "t_railroad_track" );
const oter_str_id oter_mine_shaft_lower_sub_station_north( "mine_shaft_lower_sub_station_north" );

void reset_train_test_map()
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

void lay_4_tile_vertical_track( map &here, int left_rail_x, int y_min, int y_max )
{
    for( int y = y_min; y <= y_max; ++y ) {
        here.ter_set( tripoint_bub_ms( left_rail_x, y, 0 ), ter_t_railroad_track.id() );
        here.ter_set( tripoint_bub_ms( left_rail_x + 4, y, 0 ), ter_t_railroad_track.id() );
    }
}

void verify_train_drives_straight( map &here, const std::string &veh_id,
                                   const tripoint_bub_ms &start_pos,
                                   const units::angle &face_dir,
                                   bool powered, int track_center_x )
{
    vehicle *veh_ptr = here.add_vehicle( vproto_id( veh_id ), start_pos, face_dir, 100,
                                         veh_spawn_status::UNDAMAGED );
    REQUIRE( veh_ptr != nullptr );
    vehicle &veh = *veh_ptr;
    for( const vpart_reference &vp : veh.get_all_parts() ) {
        veh.get_items( veh.part( vp.part_index() ) ).clear();
    }
    veh.refresh_insides();
    REQUIRE( ccb::domains::vehicles::rails::can_use_rails( veh ) );
    CHECK( ccb::domains::vehicles::rails::is_on_rails( here, veh ) );

    if( powered ) {
        veh.tags.insert( "IN_CONTROL_OVERRIDE" );
        veh.engine_on = true;
        veh.cruise_velocity = 200;
        veh.velocity = 200;
    } else {
        veh.cruise_velocity = 0;
        veh.velocity = 3000;
    }
    veh.vertical_velocity = 0;
    veh.turn_dir = normalize( face_dir );
    ccb::domains::vehicles::sleep::wake_vehicle( here, veh );

    const tripoint_bub_ms initial = veh.pos_bub( here );
    bool always_on_rails = true;
    for( int cycle = 0; cycle < 15; ++cycle ) {
        always_on_rails &= ccb::domains::vehicles::rails::is_on_rails( here, veh );
        ccb::domains::maps::vehmove( here );
        ccb::domains::vehicles::kinematics::idle( veh, here, true );
        REQUIRE_FALSE( veh.skidding );
    }
    const tripoint_bub_ms final_pos = veh.pos_bub( here );
    CAPTURE( veh_id, face_dir, initial, final_pos, veh.face.dir(), always_on_rails );
    CHECK( always_on_rails );
    CHECK( final_pos.x() == track_center_x );
    CHECK( final_pos.y() != initial.y() );
    CHECK( units::to_degrees( normalize( veh.face.dir() ) ) ==
           Approx( units::to_degrees( normalize( face_dir ) ) ) );
}

void verify_spawn_aligned( map &here, const std::string &veh_id,
                           const tripoint_bub_ms &pos,
                           const units::angle &face_dir )
{
    clear_vehicles();
    vehicle *veh_ptr = here.add_vehicle( vproto_id( veh_id ), pos, face_dir, 100,
                                         veh_spawn_status::UNDAMAGED );
    REQUIRE( veh_ptr != nullptr );
    CAPTURE( veh_id, pos, units::to_degrees( face_dir ), veh_ptr->grid_scale,
             veh_ptr->pivot_anchor[0], veh_ptr->rail_profile );
    CHECK( ccb::domains::vehicles::rails::can_use_rails( *veh_ptr ) );
    CHECK( ccb::domains::vehicles::rails::is_on_rails( here, *veh_ptr ) );
}

} // namespace

TEST_CASE( "real_trains_align_and_drive_on_4_tile_tracks", "[vehicle][railroad]" )
{
    struct train_case {
        const char *id;
        int x;
        int y;
        units::angle dir;
        bool powered;
    };
    const train_case cases[] = {
        { "train_diesel_locomotive", 60, 75, -90_degrees, true },
        { "train_electrical_loco1300", 60, 75, -90_degrees, true },
        { "train_car_passenger_small", 60, 75, -90_degrees, false },
        { "train_car_passenger", 60, 75, -90_degrees, false },
        { "electric_tram", 59, 75, -90_degrees, true },
        { "electric_tram", 61, 45, 90_degrees, true },
        { "coal_hopper", 59, 75, -90_degrees, true },
        { "coal_hopper", 61, 45, 90_degrees, true },
    };

    for( const train_case &tc : cases ) {
        DYNAMIC_SECTION( std::string( tc.id ) << "_dir_" << std::lround( units::to_degrees( tc.dir ) ) ) {
            reset_train_test_map();
            map &here = get_map();
            lay_4_tile_vertical_track( here, 58, 20, 100 );
            verify_train_drives_straight( here, tc.id, tripoint_bub_ms( tc.x, tc.y, 0 ),
                                          tc.dir, tc.powered, 60 );
        }
    }
}

TEST_CASE( "mine_subway_station_and_railroad_spawn_alignment", "[vehicle][railroad]" )
{
    CHECK( vproto_id( "coal_hopper" ).is_valid() );
    CHECK( vproto_id( "electric_tram" ).is_valid() );
    CHECK( oter_mine_shaft_lower_sub_station_north.is_valid() );

    reset_train_test_map();
    map &here = get_map();
    // Standard dual-track columns in railroad.data.lua, railroad_station.data.lua,
    // sub_station.data.lua, and mine_shaft_lower_sub_station: rails at (4, 8) and (15, 19).
    lay_4_tile_vertical_track( here, 4, 0, 40 );
    lay_4_tile_vertical_track( here, 15, 0, 40 );

    const std::vector<std::string> symmetric_trains = {
        "train_car_passenger_small",
        "train_diesel_locomotive",
        "train_car_passenger",
        "train_electrical_loco1300",
    };
    for( const std::string &id : symmetric_trains ) {
        verify_spawn_aligned( here, id, tripoint_bub_ms( 6, 20, 0 ), 90_degrees );
        verify_spawn_aligned( here, id, tripoint_bub_ms( 6, 20, 0 ), 270_degrees );
        verify_spawn_aligned( here, id, tripoint_bub_ms( 17, 20, 0 ), 90_degrees );
        verify_spawn_aligned( here, id, tripoint_bub_ms( 17, 20, 0 ), 270_degrees );
    }

    const std::vector<std::string> asymmetric_trains = {
        "coal_hopper",
        "electric_tram",
    };
    for( const std::string &id : asymmetric_trains ) {
        verify_spawn_aligned( here, id, tripoint_bub_ms( 7, 20, 0 ), 90_degrees );
        verify_spawn_aligned( here, id, tripoint_bub_ms( 16, 20, 0 ), 270_degrees );
    }
}
