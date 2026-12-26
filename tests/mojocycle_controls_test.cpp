#include <string>
#include <vector>

#include "avatar.h"
#include "domains/character/bodypart.h"
#include "cata_catch.h"
#include "domains/systems/coordinates.h"
#include "domains/creatures/creature.h"
#include "domains/systems/enums.h"
#include "legacy_frontends/legacy_world_globals.h"
#include "domains/map/map.h"
#include "domains/map/map_helpers.h"
#include "player_helpers.h"
#include "domains/map/point.h"
#include "domains/systems/type_id.h"
#include "domains/systems/units.h"
#include "domains/vehicles/vehicle.h"
#include "domains/vehicles/veh_type.h"
#include "domains/vehicles/vehicle_fuel_solver.h"
#include "domains/character/char_mutations_ops.h"

static const trait_id trait_SMALL( "SMALL" );
static const vpart_id vpart_controls( "controls" );
static const vproto_id vehicle_prototype_motorcycle( "motorcycle" );

// Requires --mods=magiclysm; exclude it from core-only default test runs.
TEST_CASE( "mojocycle_controls_allow_small_and_leg_disabled_casters", "[.][magiclysm][mojocycle]" )
{
    const bool cooperative = GENERATE( false, true );
    const bool small = GENERATE( false, true );
    CAPTURE( cooperative, small );
    clear_avatar();
    clear_map();
    map &here = get_map();
    avatar &you = get_avatar();
    you.setpos( here, { 60, 60, 0 } );
    if( small ) {
        you.set_mutation( trait_SMALL );
        REQUIRE( you.get_size() == creature_size::small );
    } else {
        you.set_part_hp_cur( body_part_leg_l.id(), 0 );
        you.set_part_hp_cur( body_part_leg_r.id(), 0 );
        REQUIRE( ccb::domains::character::get_working_leg_count( you ) == 0 );
    }
    const vproto_id prototype( cooperative ? "magic_comcycle" : "magic_motorcycle" );
    REQUIRE( prototype.is_valid() );
    vehicle *veh = here.add_vehicle( prototype, you.pos_bub(), 0_degrees, 100,
                                     veh_spawn_status::UNDAMAGED );
    REQUIRE( veh != nullptr );
    REQUIRE( !veh->engines.empty() );
    CHECK( veh->has_part( you.pos_abs(), "CONTROLS" ) );
    CHECK_FALSE( veh->has_part( you.pos_abs(), "NEED_LEG" ) );
    CHECK_FALSE( veh->has_part( you.pos_abs(), "INOPERABLE_SMALL" ) );
    vehicle_part &engine = veh->part( veh->engines.front() );
    engine.enabled = true;
    REQUIRE( ccb::domains::vehicles::fuel::auto_select_fuel( *( veh ),  here, engine ) );
    CHECK( veh->start_engine( here, engine ) );

    // The change must not remove restrictions from ordinary vehicle controls.
    CHECK( vpart_controls->has_flag( "NEED_LEG" ) );
    CHECK( vpart_controls->has_flag( "INOPERABLE_SMALL" ) );
    here.destroy_vehicle( veh );

    vehicle *ordinary = here.add_vehicle( vehicle_prototype_motorcycle, you.pos_bub(), 0_degrees,
                                          100, veh_spawn_status::UNDAMAGED );
    REQUIRE( ordinary != nullptr );
    REQUIRE( !ordinary->engines.empty() );
    REQUIRE( ordinary->has_part( you.pos_abs(), "CONTROLS" ) );
    vehicle_part &ordinary_engine = ordinary->part( ordinary->engines.front() );
    ordinary_engine.enabled = true;
    REQUIRE( ccb::domains::vehicles::fuel::auto_select_fuel( *( ordinary ),  here, ordinary_engine ) );
    CHECK_FALSE( ordinary->start_engine( here, ordinary_engine ) );
    here.destroy_vehicle( ordinary );
}
