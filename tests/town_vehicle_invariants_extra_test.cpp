#include <optional>

#include "cata_catch.h"
#include "domains/character/effect_source.h"
#include "domains/map/level_cache.h"
#include "domains/map/map.h"
#include "domains/map/map_helpers.h"
#include "domains/map/map_vehicle_ops.h"
#include "domains/map/map_vision_ops.h"
#include "domains/systems/calendar.h"
#include "domains/systems/cata_scope_helpers.h"
#include "domains/systems/coordinates.h"
#include "domains/systems/type_id.h"
#include "domains/systems/units.h"
#include "domains/vehicles/veh_type.h"
#include "domains/vehicles/vehicle.h"
#include "domains/vehicles/vehicle_power_grid_solver.h"
#include "domains/vehicles/vehicle_sleep.h"
#include "domains/vehicles/vehicle_topology_ops.h"
#include "domains/worldgen/weather.h"
#include "legacy_frontends/legacy_world_globals.h"
#include "map_helpers_tests.h"
#include "options_helpers.h"
#include "player_helpers.h"

namespace
{

const vproto_id proto_car( "car" );
const vproto_id proto_bicycle( "bicycle" );

void settle_vehicles_turns( map &here, const int turns )
{
    for( int i = 0; i < turns; ++i ) {
        calendar::turn += 1_turns;
        ccb::domains::maps::vehmove( here );
    }
}

} // namespace

TEST_CASE( "town_vehicle_real_gameplay_sleep_invariants", "[town][vehicle][perf]" )
{
    const restore_on_out_of_scope restore_turn( calendar::turn );
    const on_out_of_scope cleanup( []() {
        clear_vehicles();
        clear_avatar();
        clear_map_without_vision();
    } );

    SECTION( "add_effect and remove_effect wake sleeping vehicle without orphaning" ) {
        clear_map_without_vision();
        clear_avatar();
        clear_vehicles();
        build_test_map( ter_id( "t_pavement" ) );
        map &here = get_map();
        vehicle *const car = here.add_vehicle(
                                 proto_car, tripoint_bub_ms( 60, 60, 0 ),
                                 0_degrees, -1, veh_spawn_status::UNDAMAGED );
        REQUIRE( car != nullptr );
        settle_vehicles_turns( here, 2 );
        REQUIRE( car->sim_sleeping );
        const level_cache &lc0 = here.access_cache( 0 );
        REQUIRE( lc0.active_vehicle_list.count( car ) == 0 );

        const efftype_id eff_tag( "debug_no_staggered" );
        car->add_effect( effect_source::empty(), eff_tag, 10_turns );
        CHECK_FALSE( car->sim_sleeping );
        CHECK( lc0.active_vehicle_list.count( car ) == 1 );

        car->remove_effect( eff_tag );
        settle_vehicles_turns( here, 2 );
        CHECK( car->sim_sleeping );
        CHECK( lc0.active_vehicle_list.count( car ) == 0 );
    }

    SECTION( "clean_vehicle_parts runs for dirty sleeping vehicle" ) {
        clear_map_without_vision();
        clear_avatar();
        clear_vehicles();
        build_test_map( ter_id( "t_pavement" ) );
        map &here = get_map();
        vehicle *const car = here.add_vehicle(
                                 proto_car, tripoint_bub_ms( 60, 60, 0 ),
                                 0_degrees, -1, veh_spawn_status::UNDAMAGED );
        REQUIRE( car != nullptr );
        settle_vehicles_turns( here, 2 );
        REQUIRE( car->sim_sleeping );
        const int part_count_real_before = car->part_count_real();
        REQUIRE( part_count_real_before > 1 );
        int rm_idx = -1;
        for( int i = car->part_count() - 1; i >= 0; --i ) {
            const vehicle_part &vp = car->part( i );
            if( !vp.is_fake && !vp.removed && !vp.has_fake ) {
                rm_idx = i;
                break;
            }
        }
        REQUIRE( rm_idx >= 0 );
        ccb::domains::vehicles::topology::remove_part( *car, car->part( rm_idx ) );
        REQUIRE( car->part( rm_idx ).removed );
        settle_vehicles_turns( here, 1 );
        CHECK( car->part_count_real() < part_count_real_before );
    }

    SECTION( "collision with a sleeping vehicle wakes it" ) {
        clear_map_without_vision();
        clear_avatar();
        clear_vehicles();
        build_test_map( ter_id( "t_pavement" ) );
        map &here = get_map();
        vehicle *const parked = here.add_vehicle(
                                    proto_car, tripoint_bub_ms( 62, 60, 0 ),
                                    0_degrees, -1, veh_spawn_status::UNDAMAGED );
        vehicle *const ram = here.add_vehicle(
                                 proto_bicycle, tripoint_bub_ms( 58, 60, 0 ),
                                 0_degrees, -1, veh_spawn_status::UNDAMAGED );
        REQUIRE( parked != nullptr );
        REQUIRE( ram != nullptr );
        settle_vehicles_turns( here, 2 );
        REQUIRE( parked->sim_sleeping );

        ram->velocity = 4000;
        ccb::domains::vehicles::sleep::wake_vehicle( here, *ram );
        settle_vehicles_turns( here, 1 );
        CHECK_FALSE( parked->sim_sleeping );
    }

    SECTION( "rainwater funnel sleeps in weather_gen list and collects rain" ) {
        clear_map_without_vision();
        clear_avatar();
        clear_vehicles();
        build_test_map( ter_id( "t_pavement" ) );
        map &here = get_map();
        scoped_weather_override rainy( weather_type_id( "rain" ) );
        calendar::turn = calendar::turn_zero + 12_hours;

        vehicle *const veh = here.add_vehicle(
                                 vproto_id( "none" ), tripoint_bub_ms( 60, 60, 0 ),
                                 0_degrees, 0, veh_spawn_status::UNDAMAGED );
        REQUIRE( veh != nullptr );
        REQUIRE( ccb::domains::vehicles::topology::install_part(
                     *veh, here, tripoint_rel_ms::zero, vpart_id( "frame" ) ) >= 0 );
        const int tank_idx = ccb::domains::vehicles::topology::install_part(
                                 *veh, here, tripoint_rel_ms::zero, vpart_id( "tank" ) );
        REQUIRE( tank_idx >= 0 );
        veh->part( tank_idx ).ammo_unset();
        REQUIRE( ccb::domains::vehicles::topology::install_part(
                     *veh, here, tripoint_rel_ms::zero, vpart_id( "funnel" ) ) >= 0 );
        veh->last_update = calendar::turn;

        settle_vehicles_turns( here, 2 );
        CHECK( veh->sim_sleeping );
        CHECK( ccb::domains::vehicles::sleep::is_weather_gen_vehicle( *veh ) );
        CHECK( here.access_cache( 0 ).weather_gen_vehicles.count( veh ) == 1 );

        calendar::turn += 5_minutes;
        ccb::domains::maps::vehmove( here );
        CHECK( veh->part( tank_idx ).ammo_remaining() > 0 );
    }

    SECTION( "stationary non-buoyant vehicle on deep water stays awake and sinks" ) {
        clear_map_without_vision();
        clear_avatar();
        clear_vehicles();
        build_test_map( ter_id( "t_pavement" ) );
        map &here = get_map();
        vehicle *const car = here.add_vehicle(
                                 proto_car, tripoint_bub_ms( 60, 60, 0 ),
                                 0_degrees, -1, veh_spawn_status::UNDAMAGED );
        REQUIRE( car != nullptr );
        settle_vehicles_turns( here, 2 );
        REQUIRE( car->sim_sleeping );
        for( const tripoint_abs_ms &pt : car->get_points() ) {
            here.ter_set( here.get_bub( pt ), ter_id( "t_water_dp" ) );
        }
        here.ter_set( tripoint_bub_ms( 60, 60, 0 ), ter_id( "t_water_dp" ) );
        CHECK_FALSE( car->sim_sleeping );
        REQUIRE_FALSE( car->can_float( here ) );
        for( int i = 0; i < 4; ++i ) {
            calendar::turn += 1_turns;
            ccb::domains::maps::vehmove( here );
            if( here.veh_at( tripoint_bub_ms( 60, 60, 0 ) ) == std::nullopt ) {
                break;
            }
        }
        CHECK_FALSE( here.veh_at( tripoint_bub_ms( 60, 60, 0 ) ).has_value() );
    }

    SECTION( "active CABIN_HVAC prevents sleep and sleeping restores when off" ) {
        clear_map_without_vision();
        clear_avatar();
        clear_vehicles();
        build_test_map( ter_id( "t_pavement" ) );
        map &here = get_map();
        vehicle *const veh = here.add_vehicle(
                                 vproto_id( "none" ), tripoint_bub_ms( 60, 60, 0 ),
                                 0_degrees, 0, veh_spawn_status::UNDAMAGED );
        REQUIRE( veh != nullptr );
        REQUIRE( ccb::domains::vehicles::topology::install_part(
                     *veh, here, tripoint_rel_ms::zero, vpart_id( "frame" ) ) >= 0 );
        const int hvac_idx = ccb::domains::vehicles::topology::install_part(
                                 *veh, here, tripoint_rel_ms::zero, vpart_id( "atlas_cabin_hvac" ) );
        REQUIRE( hvac_idx >= 0 );
        veh->part( hvac_idx ).enabled = true;
        CHECK( ccb::domains::vehicles::sleep::should_wake_for_state( *veh ) );
        CHECK_FALSE( ccb::domains::vehicles::sleep::can_sleep_simulation( *veh ) );
        settle_vehicles_turns( here, 2 );
        CHECK_FALSE( veh->sim_sleeping );

        veh->part( hvac_idx ).enabled = false;
        CHECK( ccb::domains::vehicles::sleep::can_sleep_simulation( *veh ) );
        settle_vehicles_turns( here, 2 );
        CHECK( veh->sim_sleeping );
    }

    SECTION( "upper deck vehicle headlight lights upper Z level" ) {
        clear_map_without_vision();
        clear_avatar();
        clear_vehicles();
        build_test_map( ter_id( "t_pavement" ) );
        set_time( calendar::turn_zero + 0_hours );
        map &here = get_map();
        REQUIRE( here.supports_zlevels() );
        const tripoint_bub_ms origin( 60, 60, 0 );
        vehicle *const veh = here.add_vehicle(
                                 vproto_id( "none" ), origin, 0_degrees, 0,
                                 veh_spawn_status::UNDAMAGED );
        REQUIRE( veh != nullptr );
        REQUIRE( ccb::domains::vehicles::topology::install_part(
                     *veh, here, tripoint_rel_ms::zero, vpart_id( "frame" ) ) >= 0 );
        REQUIRE( ccb::domains::vehicles::topology::install_part(
                     *veh, here, tripoint_rel_ms::above, vpart_id( "frame" ) ) >= 0 );
        const int bat_idx = ccb::domains::vehicles::topology::install_part(
                                *veh, here, tripoint_rel_ms::zero, vpart_id( "storage_battery" ) );
        const int light_idx = ccb::domains::vehicles::topology::install_part(
                                  *veh, here, tripoint_rel_ms::above, vpart_id( "headlight" ) );
        REQUIRE( bat_idx >= 0 );
        REQUIRE( light_idx >= 0 );
        ccb::domains::vehicles::power_grid::charge_battery( *veh, here, 10000, false );
        veh->part( light_idx ).enabled = false;
        ccb::domains::maps::set_lightmap_cache_dirty( here, 1 );
        ccb::domains::maps::build_map_cache( here, 1, false );
        const float dark_light = here.ambient_light_at( tripoint_bub_ms( 62, 60, 1 ) );

        veh->part( light_idx ).enabled = true;
        ccb::domains::maps::set_lightmap_cache_dirty( here, 1 );
        ccb::domains::maps::build_map_cache( here, 1, false );
        CHECK( here.ambient_light_at( tripoint_bub_ms( 62, 60, 1 ) ) > dark_light );
    }
}
