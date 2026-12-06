#include <functional>
#include <map>
#include <utility>
#include "cata_catch.h"
#include "domains/systems/cata_scope_helpers.h"
#include "domains/systems/coordinates.h"
#include "domains/systems/enums.h"
#include "legacy_frontends/legacy_world_globals.h"
#include "domains/map/map.h"
#include "domains/map/map_helpers.h"
#include "domains/map/point.h"
#include "domains/systems/type_id.h"
#include "domains/systems/units.h"
#include "domains/vehicles/vehicle.h"
#include "domains/map/map_world_ops.h"
#include "domains/vehicles/vehicle_fuel_solver.h"
#include "domains/vehicles/vehicle_kinematics.h"

static const vproto_id vehicle_prototype_SmallFlier1( "SmallFlier1" );

TEST_CASE( "rotorcraft_hover_requires_running_engine_and_consumes_fuel",
           "[vehicle][rotorcraft][fuel]" )
{
    clear_map( -2, 1 );
    map &here = get_map();
    ccb::domains::maps::vertical_shift( here,  1 );
    on_out_of_scope cleanup( [&here]() {
        ccb::domains::maps::vertical_shift( here,  0 );
        clear_map( -2, 1 );
    } );
    vehicle *veh = here.add_vehicle( vehicle_prototype_SmallFlier1,
                                     tripoint_bub_ms( 60, 60, 1 ), 0_degrees, 100,
                                     veh_spawn_status::UNDAMAGED );
    REQUIRE( veh );
    REQUIRE( veh->is_rotorcraft( here ) );
    const bool engine_running = GENERATE( false, true );
    veh->engine_on = engine_running;
    ccb::domains::vehicles::kinematics::set_flying( *(veh),  true );
    ccb::domains::vehicles::kinematics::check_falling_or_floating( *(veh) );
    CHECK( veh->is_flying_in_air() == engine_running );
    CHECK( veh->is_falling != engine_running );

    if( engine_running ) {
        const auto usage = veh->fuel_usage();
        REQUIRE_FALSE( usage.empty() );
        const itype_id fuel = usage.begin()->first;
        const int before = veh->fuel_left( here, fuel );
        REQUIRE( before > 0 );
        for( int turn = 0; turn < 20; ++turn ) {
            ccb::domains::vehicles::kinematics::gain_moves( *(veh),  here );
            ccb::domains::vehicles::kinematics::idle( *(veh),  here, true );
        }
        CHECK( veh->velocity == 0 );
        CHECK( veh->fuel_left( here, fuel ) < before );

        ccb::domains::vehicles::fuel::drain( *(veh),  here, fuel, veh->fuel_left( here, fuel ) );
        ccb::domains::vehicles::kinematics::check_falling_or_floating( *(veh) );
        CHECK_FALSE( veh->is_flying_in_air() );
        CHECK( veh->is_falling );
    }
}
