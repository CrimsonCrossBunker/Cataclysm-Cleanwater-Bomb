#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <iomanip>
#include <memory>
#include <optional>
#include <sstream>
#include <string>
#include <vector>

#include "avatar.h"
#include "cata_catch.h"
#include "domains/character/effect_source.h"
#include "domains/character/character.h"
#include "domains/creatures/creature_tracker.h"
#include "domains/creatures/monster.h"
#include "domains/game/do_turn_internal.h"
#include "domains/game/gamemode.h"
#include "domains/game/sim_world.h"
#include "domains/game/world_ops.h"
#include "domains/items/item_firearm_ops.h"
#include "domains/map/clzones.h"
#include "domains/map/field_type.h"
#include "domains/map/map.h"
#include "domains/map/map_helpers.h"
#include "domains/map/map_scale_constants.h"
#include "domains/map/map_vehicle_ops.h"
#include "domains/map/map_vision_ops.h"
#include "domains/map/point.h"
#include "domains/map/power_network.h"
#include "domains/systems/calendar.h"
#include "domains/systems/cata_scope_helpers.h"
#include "domains/systems/coordinates.h"
#include "domains/systems/enums.h"
#include "domains/systems/rng.h"
#include "domains/systems/sounds.h"
#include "domains/systems/type_id.h"
#include "domains/systems/units.h"
#include "domains/vehicles/veh_appliance.h"
#include "domains/vehicles/veh_type.h"
#include "domains/vehicles/vehicle.h"
#include "domains/vehicles/vehicle_collision.h"
#include "domains/vehicles/vehicle_fuel_solver.h"
#include "domains/vehicles/vehicle_interaction_ops.h"
#include "domains/vehicles/vehicle_power_grid_solver.h"
#include "domains/vehicles/vehicle_sleep.h"
#include "domains/vehicles/vehicle_topology_ops.h"
#include "domains/vehicles/vpart_position.h"
#include "domains/vehicles/vpart_range.h"
#include "domains/worldgen/weather.h"
#include "game.h"
#include "item.h"
#include "legacy_frontends/legacy_world_globals.h"
#include "map_helpers_tests.h"
#include "options_helpers.h"
#include "player_helpers.h"
#include "sim/world/world_runtime.h"

namespace
{

const itype_id itype_power_cord( "test_power_cord" );
const itype_id itype_storage_battery( "test_storage_battery" );
const itype_id itype_standing_lamp( "test_standing_lamp" );
const vpart_id vpart_storage_battery( "ap_test_storage_battery" );
const vpart_id vpart_standing_lamp( "ap_test_standing_lamp" );
const vproto_id proto_car( "car" );
const vproto_id proto_bicycle( "bicycle" );

struct Quantiles {
    double avg_ms = 0.0;
    double p50_ms = 0.0;
    double p95_ms = 0.0;
    double p99_ms = 0.0;
    double max_ms = 0.0;
};

double pct_sorted( const std::vector<double> &sorted, const double p )
{
    if( sorted.empty() ) {
        return 0.0;
    }
    const double idx = p * static_cast<double>( sorted.size() - 1 );
    const std::size_t lo = static_cast<std::size_t>( std::floor( idx ) );
    const std::size_t hi = std::min( sorted.size() - 1, lo + 1 );
    const double f = idx - static_cast<double>( lo );
    return sorted[lo] * ( 1.0 - f ) + sorted[hi] * f;
}

Quantiles compute_quantiles( std::vector<double> samples )
{
    Quantiles q;
    if( samples.empty() ) {
        return q;
    }
    double sum = 0.0;
    for( const double v : samples ) {
        sum += v;
    }
    std::sort( samples.begin(), samples.end() );
    q.avg_ms = sum / static_cast<double>( samples.size() );
    q.p50_ms = pct_sorted( samples, 0.50 );
    q.p95_ms = pct_sorted( samples, 0.95 );
    q.p99_ms = pct_sorted( samples, 0.99 );
    q.max_ms = samples.back();
    return q;
}

std::string fmt_q( const Quantiles &q )
{
    std::ostringstream os;
    os << std::fixed << std::setprecision( 3 )
       << "avg=" << q.avg_ms << " p50=" << q.p50_ms
       << " p95=" << q.p95_ms << " p99=" << q.p99_ms
       << " max=" << q.max_ms << "ms";
    return os.str();
}

void connect_cord( map &here, const tripoint_bub_ms &a, const tripoint_bub_ms &b )
{
    item cord( itype_power_cord );
    const optional_vpart_position vp_a = here.veh_at( a );
    const optional_vpart_position vp_b = here.veh_at( b );
    REQUIRE( vp_a.has_value() );
    REQUIRE( vp_b.has_value() );
    const ret_val<void> res = ccb::domains::items::link_to( cord, vp_b, vp_a,
                              link_state::vehicle_port );
    REQUIRE( res.success() );
}

} // namespace

TEST_CASE( "town_vehmove_and_map_cache_benchmark", "[.][town][perf][bench]" )
{
    const restore_on_out_of_scope restore_turn( calendar::turn );
    const restore_on_out_of_scope restore_temp( get_weather().forced_temperature );
    const restore_on_out_of_scope restore_wind( get_weather().windspeed );
    const restore_on_out_of_scope restore_safe( g->sim_world().safe_mode );
    const override_option no_autosave( "AUTOSAVE", "false" );
    const on_out_of_scope cleanup( []() {
        sounds::reset_sounds( g->runtime() );
        sounds::reset_markers( g->runtime() );
        g->clear_zombies();
        clear_vehicles();
        clear_avatar();
        clear_map_without_vision();
    } );

    clear_avatar();
    clear_vehicles();
    g->clear_zombies();
    clear_map_without_vision();
    build_test_map( ter_id( "t_pavement" ) );
    set_time( calendar::turn_zero + 12_hours );
    get_weather().forced_temperature = 20_C;
    get_weather().windspeed = 0;
    g->sim_world().safe_mode = SAFE_MODE_OFF;
    g->sim_world().new_game = false;
    if( !g->sim_world().gamemode ) {
        g->sim_world().gamemode = std::make_unique<special_game>();
    }

    map &here = get_map();
    Character &you = get_player_character();
    you.setpos( here, tripoint_bub_ms( 60, 60, 0 ) );

    // Place 40 stationary vehicles + 60 stationary multi-Z appliances (15 connected pairs, 30 isolated)
    for( int i = 0; i < 40; ++i ) {
        const tripoint_bub_ms pos( 16 + ( i % 8 ) * 12, 16 + ( i / 8 ) * 14, 0 );
        const vproto_id &proto = ( i % 3 == 0 ) ? proto_bicycle : proto_car;
        vehicle *v = here.add_vehicle( proto, pos, 0_degrees, 0, veh_spawn_status::UNDAMAGED );
        REQUIRE( v != nullptr );
    }
    for( int i = 0; i < 30; ++i ) {
        if( i % 2 != 0 ) {
            const tripoint_bub_ms bat_pos( 20 + ( i % 10 ) * 9, 96 + ( i / 10 ) * 4, 1 );
            const tripoint_bub_ms lamp_pos( bat_pos.x() + 2, bat_pos.y(), 1 );
            here.ter_set( bat_pos, ter_id( "t_floor" ) );
            here.ter_set( lamp_pos, ter_id( "t_floor" ) );
        }
    }
    here.set_floor_cache_dirty( 1 );
    ccb::domains::maps::build_floor_cache( here, 1 );
    for( int i = 0; i < 30; ++i ) {
        const int z = ( i % 2 == 0 ) ? 0 : 1;
        const tripoint_bub_ms bat_pos( 20 + ( i % 10 ) * 9, 96 + ( i / 10 ) * 4, z );
        const tripoint_bub_ms lamp_pos( bat_pos.x() + 2, bat_pos.y(), z );
        std::optional<item> bat_item( itype_storage_battery );
        std::optional<item> lamp_item( itype_standing_lamp );
        place_appliance( here, bat_pos, vpart_storage_battery, you, bat_item );
        place_appliance( here, lamp_pos, vpart_standing_lamp, you, lamp_item );
        if( i < 15 ) {
            connect_cord( here, bat_pos, lamp_pos );
            vehicle &lamp_v = here.veh_at( lamp_pos )->vehicle();
            for( const vpart_reference &vp : lamp_v.get_all_parts() ) {
                if( vp.info().has_flag( "ENABLED_DRAINS_EPOWER" ) ) {
                    vp.part().enabled = false;
                }
            }
        }
    }
    // Add 4 smoker zombies within range
    for( int i = 0; i < 4; ++i ) {
        const tripoint_bub_ms mpos( 50 + i * 6, 54, 0 );
        monster &zed = spawn_test_monster( "mon_zombie_smoker", mpos );
        zed.set_dest( here.get_abs( mpos ) );
    }

    // Settle 3 turns first
    for( int i = 0; i < 3; ++i ) {
        you.set_moves( 0 );
        ccb::domains::game::step_headless_turn( g->runtime(), false );
    }

    constexpr int kBenchTurns = 80;
    std::vector<double> vehmove_ms;
    std::vector<double> map_cache_ms;
    std::vector<double> mem_ms;
    std::vector<double> full_turn_ms;

    for( int t = 0; t < kBenchTurns; ++t ) {
        const tripoint_bub_ms step_pos( 60 + ( t % 6 ), 60, 0 );
        you.setpos( here, step_pos );

        const auto turn_t0 = std::chrono::steady_clock::now();
        you.set_moves( 0 );

        auto ms = []( auto a, auto b ) {
            return std::chrono::duration<double, std::milli>( b - a ).count();
        };

        const auto vm_t0 = std::chrono::steady_clock::now();
        ccb::domains::maps::vehmove( here );
        vehmove_ms.push_back( ms( vm_t0, std::chrono::steady_clock::now() ) );

        // Refresh existing smoke field intensity=3 before suffix build_map_cache
        const tripoint_bub_ms smoke_pt( 54 + ( t % 3 ), 54, 0 );
        here.add_field( smoke_pt, fd_smoke, 3 );
        const auto mc_t0 = std::chrono::steady_clock::now();
        ccb::domains::maps::build_map_cache( here, 0, true );
        map_cache_ms.push_back( ms( mc_t0, std::chrono::steady_clock::now() ) );

        // Refresh smoke field during monmove before update_map_memory
        here.add_field( smoke_pt, fd_smoke, 3 );
        const auto mem_t0 = std::chrono::steady_clock::now();
        ccb::domains::maps::update_map_memory( here, you );
        mem_ms.push_back( ms( mem_t0, std::chrono::steady_clock::now() ) );

        ccb::domains::game::step_headless_turn( g->runtime(), false );
        full_turn_ms.push_back( ms( turn_t0, std::chrono::steady_clock::now() ) );
    }

    std::ostringstream rep;
    rep << "\n[town_vehmove_and_map_cache_benchmark turns=" << kBenchTurns << "]\n"
        << "  vehmove:   " << fmt_q( compute_quantiles( vehmove_ms ) ) << "\n"
        << "  map_cache: " << fmt_q( compute_quantiles( map_cache_ms ) ) << "\n"
        << "  mem_upd:   " << fmt_q( compute_quantiles( mem_ms ) ) << "\n"
        << "  full_loop: " << fmt_q( compute_quantiles( full_turn_ms ) ) << "\n";
    WARN( rep.str() );
    CHECK( vehmove_ms.size() == kBenchTurns );
}

namespace
{

void settle_vehicles_turns( map &here, const int turns )
{
    for( int i = 0; i < turns; ++i ) {
        calendar::turn += 1_turns;
        ccb::domains::maps::vehmove( here );
    }
}

template<typename FlagT>
int find_part_with_flag( const vehicle &veh, const FlagT &flag )
{
    for( const vpart_reference &vp : veh.get_all_parts() ) {
        if( vp.info().has_flag( flag ) && !vp.part().removed ) {
            return static_cast<int>( vp.part_index() );
        }
    }
    return -1;
}

} // namespace

TEST_CASE( "town_vehicle_sleep_and_wake_invariants", "[town][vehicle][perf]" )
{
    clear_map_without_vision();
    clear_avatar();
    build_test_map( ter_id( "t_pavement" ) );
    map &here = get_map();

    vehicle *const car = here.add_vehicle(
                             vproto_id( "car" ), tripoint_bub_ms( 60, 60, 0 ),
                             0_degrees, 100, veh_spawn_status::UNDAMAGED );
    REQUIRE( car != nullptr );
    const level_cache &lc0 = here.access_cache( 0 );
    CHECK( lc0.active_vehicle_list.count( car ) == 1 );

    settle_vehicles_turns( here, 2 );
    CHECK( car->sim_sleeping );
    CHECK_FALSE( car->enchantment_cache_dirty );
    CHECK( lc0.active_vehicle_list.count( car ) == 0 );

    ccb::domains::vehicles::collision::damage_direct( *car, here, car->part( 0 ), 50 );
    CHECK_FALSE( car->sim_sleeping );
    CHECK( lc0.active_vehicle_list.count( car ) == 1 );
    settle_vehicles_turns( here, 2 );
    CHECK( car->sim_sleeping );

    here.set_floor_cache_dirty( 0 );
    CHECK_FALSE( car->sim_sleeping );
    CHECK( car->support_check_dirty );
    settle_vehicles_turns( here, 2 );
    CHECK( car->sim_sleeping );

    const int door_idx = find_part_with_flag( *car, VPFLAG_OPENABLE );
    if( door_idx >= 0 ) {
        ccb::domains::vehicles::interaction::open( *car, here, door_idx );
        CHECK_FALSE( car->sim_sleeping );
        settle_vehicles_turns( here, 2 );
        CHECK( car->sim_sleeping );
    }

    const int engine_idx = find_part_with_flag( *car, VPFLAG_ENGINE );
    REQUIRE( engine_idx >= 0 );
    const int controls_idx = find_part_with_flag( *car, "CONTROLS" );
    REQUIRE( controls_idx >= 0 );
    ccb::domains::vehicles::power_grid::charge_battery( *car, here, 10000, false );
    const int tank_idx = find_part_with_flag( *car, VPFLAG_FLUIDTANK );
    if( tank_idx >= 0 ) {
        car->part( tank_idx ).ammo_set( itype_id( "gasoline" ), 5000 );
    }
    avatar &driver = get_avatar();
    driver.setpos( here, car->bub_part_pos( here, car->part( controls_idx ) ) );
    ccb::domains::vehicles::fuel::start_engines( *car, here, &driver, false, false );
    process_activity( driver );
    CHECK( car->engine_on );
    CHECK_FALSE( car->sim_sleeping );
    CHECK( lc0.active_vehicle_list.count( car ) == 1 );
    settle_vehicles_turns( here, 2 );
    CHECK_FALSE( car->sim_sleeping );
    CHECK( car->engine_on );
    car->stop_engines( here );
    settle_vehicles_turns( here, 2 );
    CHECK( car->sim_sleeping );
}

TEST_CASE( "town_power_grid_topology_dirty_and_appliance_wake", "[town][power][grid][appliance]" )
{
    clear_map_without_vision();
    clear_avatar();
    build_test_map( ter_id( "t_pavement" ) );
    map &here = get_map();

    const tripoint_bub_ms bat_pos( 60, 60, 0 );
    const tripoint_bub_ms lamp_pos( 62, 60, 0 );
    std::optional<item> bat_item( itype_id( "test_storage_battery" ) );
    std::optional<item> lamp_item( itype_id( "test_standing_lamp" ) );
    place_appliance( here, bat_pos, vpart_id( "ap_test_storage_battery" ),
                     get_player_character(), bat_item );
    place_appliance( here, lamp_pos, vpart_id( "ap_test_standing_lamp" ),
                     get_player_character(), lamp_item );
    vehicle *const parked = here.add_vehicle(
                                vproto_id( "car" ), tripoint_bub_ms( 72, 60, 0 ),
                                0_degrees, -1, veh_spawn_status::UNDAMAGED );
    REQUIRE( parked != nullptr );

    settle_vehicles_turns( here, 1 );
    power_network_manager &pnm = g->power_networks();
    CHECK_FALSE( pnm.is_topology_dirty() );
    CHECK( pnm.all_networks().size() == 3 );
    const power_network *bat_before = pnm.find_network_at( here.get_abs( bat_pos ) );
    REQUIRE( bat_before != nullptr );
    CHECK( bat_before->nodes.size() == 1 );

    item cord( itype_id( "test_power_cord" ) );
    REQUIRE( ccb::domains::items::link_to(
                 cord, here.veh_at( bat_pos ), here.veh_at( lamp_pos ),
                 link_state::vehicle_port ).success() );
    CHECK( pnm.is_topology_dirty() );

    settle_vehicles_turns( here, 1 );
    CHECK_FALSE( pnm.is_topology_dirty() );
    REQUIRE( pnm.all_networks().size() == 2 );
    const power_network *bat_after = pnm.find_network_at( here.get_abs( bat_pos ) );
    REQUIRE( bat_after != nullptr );
    CHECK( bat_after->nodes.size() == 2 );

    vehicle &lamp_veh = here.veh_at( lamp_pos )->vehicle();
    vehicle &bat_veh = here.veh_at( bat_pos )->vehicle();
    const int consumer_idx = find_part_with_flag( lamp_veh, "ENABLED_DRAINS_EPOWER" );
    REQUIRE( consumer_idx >= 0 );
    // Real power_parts deficit: leave lamp ON, drain battery to 0, step vehmove.
    lamp_veh.part( consumer_idx ).enabled = true;
    lamp_veh.part( consumer_idx ).power_disabled = false;
    ccb::domains::vehicles::sleep::wake_vehicle( here, lamp_veh, false );
    ccb::domains::vehicles::power_grid::discharge_battery( bat_veh, here, 100000000, false );
    for( int t = 0; t < 2000 && lamp_veh.part( consumer_idx ).enabled; ++t ) {
        settle_vehicles_turns( here, 1 );
    }
    settle_vehicles_turns( here, 2 );
    CHECK_FALSE( lamp_veh.part( consumer_idx ).enabled );
    CHECK( lamp_veh.part( consumer_idx ).power_disabled );
    CHECK( lamp_veh.sim_sleeping );

    ccb::domains::vehicles::power_grid::charge_battery( bat_veh, here, 1000 );
    settle_vehicles_turns( here, 1 );
    CHECK( lamp_veh.part( consumer_idx ).enabled );
    CHECK_FALSE( lamp_veh.part( consumer_idx ).power_disabled );
}

TEST_CASE( "town_solar_weather_gen_sleeping_matches_active_turn_exact", "[town][vehicle][power]" )
{
    const auto saved_rng = rng_get_engine(); // NOLINT(cata-determinism)
    const time_point base_turn = calendar::turn_zero + calendar::season_length() + 1_days + 12_hours;
    const auto run_solar_pass = [&]( const bool keep_awake ) -> int {
        rng_get_engine() = saved_rng; // NOLINT(cata-determinism)
        clear_map_without_vision();
        clear_avatar();
        clear_vehicles();
        build_test_map( ter_id( "t_pavement" ) );
        map &here = get_map();
        scoped_weather_override clear_weather( WEATHER_CLEAR );
        calendar::turn = base_turn;

        vehicle *const solar = here.add_vehicle(
            vproto_id( "solar_panel_test" ), tripoint_bub_ms( 60, 60, 0 ),
            0_degrees, 0, veh_spawn_status::UNDAMAGED );
        REQUIRE( solar != nullptr );
        const itype_id fuel_battery( "battery" );
        ccb::domains::vehicles::power_grid::update_time( *solar, here, calendar::turn );
        ccb::domains::vehicles::power_grid::discharge_battery( *solar, here, 100000000 );

        for( int i = 0; i < 2; ++i )
        {
            calendar::turn += 1_turns;
            if( keep_awake ) {
                ccb::domains::vehicles::sleep::wake_vehicle( here, *solar, true );
                REQUIRE_FALSE( solar->sim_sleeping );
            }
            ccb::domains::maps::vehmove( here );
        }
        if( !keep_awake )
        {
            REQUIRE( solar->sim_sleeping );
            REQUIRE( here.access_cache( 0 ).weather_gen_vehicles.count( solar ) == 1 );
        }
        ccb::domains::vehicles::power_grid::discharge_battery( *solar, here, 100000000 );

        rng_get_engine() = saved_rng; // NOLINT(cata-determinism)
        for( int t = 0; t < 125; ++t )
        {
            calendar::turn += 1_turns;
            if( keep_awake ) {
                ccb::domains::vehicles::sleep::wake_vehicle( here, *solar, true );
                REQUIRE_FALSE( solar->sim_sleeping );
            }
            ccb::domains::maps::vehmove( here );
            if( !keep_awake ) {
                REQUIRE( solar->sim_sleeping );
            }
        }
        return solar->fuel_left( here, fuel_battery );
    };

    const int active_bat = run_solar_pass( true );
    const int sleep_bat = run_solar_pass( false );
    CHECK( sleep_bat > 0 );
    CHECK( sleep_bat == active_bat );
}
