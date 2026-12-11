#include <cstdio>
#include <map>
#include <string>
#include <utility>
#include <vector>

#include "domains/systems/calendar.h"
#include "cata_catch.h"
#include "domains/character/character.h"
#include "domains/systems/coordinates.h"
#include "domains/systems/enums.h"
#include "legacy_frontends/legacy_world_globals.h"
#include "domains/map/map.h"
#include "domains/map/map_helpers.h"
#include "map_helpers_tests.h"
#include "domains/map/point.h"
#include "domains/systems/test_data.h"
#include "test_statistics.h"
#include "domains/systems/type_id.h"
#include "domains/systems/units.h"
#include "domains/vehicles/vehicle.h"
#include "domains/vehicles/vpart_position.h"
#include "domains/vehicles/vpart_range.h"
#include "domains/vehicles/vehicle_interaction_ops.h"
#include "domains/vehicles/vehicle_kinematics.h"

using efficiency_stat = statistics<long>;

static const efftype_id effect_blind( "blind" );

static void clear_game_drag( const ter_id &terrain )
{
    map &here = get_map();
    // Set to turn 0 to prevent solars from producing power
    calendar::turn = calendar::turn_zero;
    clear_creatures();
    clear_npcs();

    Character &player_character = get_player_character();
    // Move player somewhere safe
    CHECK( !player_character.body_state().in_vehicle );
    player_character.setpos( here, tripoint_bub_ms::zero );
    // Blind the player to avoid needless drawing-related overhead
    player_character.add_effect( effect_blind, 1_turns, true );
    // Make sure the ST is 8 so that muscle powered results are consistent
    player_character.set_str_base( 8 );
    player_character.set_str_bonus( 0 );

    build_test_map( terrain );

    // hard force a rebuild of caches
    here.shift( point_rel_sm::south );
    here.shift( point_rel_sm::north );
}

static vehicle *setup_drag_test( const vproto_id &veh_id )
{
    map &here = get_map();
    clear_vehicles();
    const tripoint_bub_ms map_starting_point( 60, 60, 0 );
    vehicle *veh_ptr = here.add_vehicle( veh_id, map_starting_point, -90_degrees, 0,
                                         veh_spawn_status::UNDAMAGED );

    REQUIRE( veh_ptr != nullptr );
    if( veh_ptr == nullptr ) {
        return nullptr;
    }

    // Remove all items from cargo to normalize weight.
    // turn everything on
    for( const vpart_reference &vp : veh_ptr->get_all_parts() ) {
        veh_ptr->get_items( vp.part() ).clear();
        vp.part().enabled = true;
    }
    // close the doors
    const auto doors = veh_ptr->get_avail_parts( "OPENABLE" );
    for( const vpart_reference &vp :  doors ) {
        const size_t door = vp.part_index();
        ccb::domains::vehicles::interaction::close( *(veh_ptr),  here, door );
    }

    veh_ptr->refresh_insides();
    return veh_ptr;
}

// Algorithm goes as follows:
// Clear map
// Spawn a vehicle
// calculate c_air_drag and c_rolling_resistance
// return whether they're within 5% of expected values
static bool test_drag(
    const vproto_id &veh_id,
    const double expected_c_air = 0, const double expected_c_rr = 0,
    const double expected_c_water = 0,
    const int expected_safe = 0, const int expected_max = 0,
    const bool test_results = false )
{
    map &here = get_map();

    vehicle *veh_ptr = setup_drag_test( veh_id );
    if( veh_ptr == nullptr ) {
        return false;
    }

    const double c_air = ccb::domains::vehicles::kinematics::coeff_air_drag( *(veh_ptr) );
    const double c_rolling = ccb::domains::vehicles::kinematics::coeff_rolling_drag( *(veh_ptr),  here );
    const double c_water = ccb::domains::vehicles::kinematics::coeff_water_drag( *(veh_ptr),  here );
    const int safe_v = ccb::domains::vehicles::kinematics::safe_ground_velocity( *(veh_ptr),  here, false );
    const int max_v = ccb::domains::vehicles::kinematics::max_ground_velocity( *(veh_ptr),  here, false );

    const auto d_in_bounds = [&]( const double expected, double value ) {
        double expected_high = expected * 1.05;
        double expected_low = expected * 0.95;
        CHECK( value >= expected_low );
        CHECK( value <= expected_high );
        return ( value >= expected_low ) && ( value <= expected_high );
    };
    const auto i_in_bounds = [&]( const int expected, int value ) {
        int expected_high = expected * 1.05;
        int expected_low = expected * 0.95;
        CHECK( value >= expected_low );
        CHECK( value <= expected_high );
        return ( value >= expected_low ) && ( value <= expected_high );
    };
    bool valid = test_results;
    if( test_results ) {
        valid &= d_in_bounds( expected_c_air, c_air );
        valid &= d_in_bounds( expected_c_rr, c_rolling );
        valid &= d_in_bounds( expected_c_water, c_water );
        valid &= i_in_bounds( expected_safe, safe_v );
        valid &= i_in_bounds( expected_max, max_v );
    }
    if( !valid ) {
        printf( "    { \"%s\": [ %f, %f, %f, %d, %d ] },\n",
                veh_id.c_str(), c_air, c_rolling, c_water, safe_v, max_v );
        static_cast<void>( fflush( stdout ) );
    }
    return valid;
}

static void print_drag_test_strings( const vproto_id &veh )
{
    test_drag( veh );
    static_cast<void>( fflush( stdout ) );
}

static void test_vehicle_drag( std::pair<const vproto_id, std::vector<double>> &veh_drag )
{
    test_drag( veh_drag.first, veh_drag.second[0], veh_drag.second[1], veh_drag.second[2],
               veh_drag.second[3], veh_drag.second[4], true );
}

/** This is even less of a test. It generates C++ lines for the actual test below */
TEST_CASE( "vehicle_drag_calc_baseline", "[.]" )
{
    clear_game_drag( ter_id( "t_pavement" ) );

    for( std::pair<const vproto_id, std::vector<double>> &veh_drag : test_data::drag_data ) {
        DYNAMIC_SECTION( veh_drag.first.str() ) {
            print_drag_test_strings( veh_drag.first );
        }
    }
}

// format is vehicle, coeff_air_drag, coeff_rolling_drag, coeff_water_drag, safe speed, max speed
// coeffs are dimensionless, speeds are 100ths of mph, so 6101 is 61.01 mph
TEST_CASE( "vehicle_drag", "[vehicle] [engine]" )
{
    clear_game_drag( ter_id( "t_pavement" ) );

    REQUIRE_FALSE( test_data::drag_data.empty() );

    INFO( "Vehicle drag values changed.  Update values in data/mods/TEST_DATA/vehicle_drag_test.json with values printed below." );

    for( std::pair<const vproto_id, std::vector<double>> &veh_drag : test_data::drag_data ) {
        DYNAMIC_SECTION( veh_drag.first.str() ) {
            test_vehicle_drag( veh_drag );
        }
    }
}
