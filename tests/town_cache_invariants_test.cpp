#include <atomic>
#include <chrono>
#include <cstddef>
#include <optional>
#include <thread>
#include <utility>
#include <vector>

#include "avatar.h"
#include "cata_catch.h"
#include "domains/character/character.h"
#include "domains/game/sim_world.h"
#include "domains/items/pocket_type.h"
#include "domains/map/clzones.h"
#include "domains/map/field_type.h"
#include "domains/map/level_cache.h"
#include "domains/map/lightmap.h"
#include "domains/map/map.h"
#include "domains/map/map_fields_scent_ops.h"
#include "domains/map/map_helpers.h"
#include "domains/map/map_vehicle_ops.h"
#include "domains/map/map_vision_ops.h"
#include "domains/map/power_network.h"
#include "domains/systems/calendar.h"
#include "domains/systems/coordinates.h"
#include "domains/systems/enums.h"
#include "domains/systems/messages.h"
#include "domains/systems/type_id.h"
#include "domains/systems/units.h"
#include "domains/vehicles/vehicle.h"
#include "domains/vehicles/vehicle_power_grid_solver.h"
#include "domains/vehicles/vehicle_topology_ops.h"
#include "domains/vehicles/vpart_position.h"
#include "domains/vehicles/vpart_range.h"
#include "game.h"
#include "item.h"
#include "legacy_frontends/legacy_world_globals.h"
#include "map_helpers_tests.h"
#include "player_helpers.h"
#include "session/sim_thread_bridge.h"

namespace
{

std::optional<tripoint_bub_ms> find_opaque_part_pos( const map &here, const vehicle &veh )
{
    for( const vpart_reference &vp : veh.get_all_parts_with_fakes() ) {
        if( vp.has_feature( VPFLAG_OPAQUE ) && !vp.part().is_broken() ) {
            const int dpart = veh.part_with_feature( vp.part_index(), VPFLAG_OPENABLE, true );
            if( dpart < 0 || !veh.part( dpart ).open ) {
                return veh.bub_part_pos( here, vp.part() );
            }
        }
    }
    return std::nullopt;
}

} // namespace

TEST_CASE( "town_vehicle_move_updates_vzones_and_power_network", "[town][zone][vehicle]" )
{
    clear_map_without_vision();
    clear_avatar();
    build_test_map( ter_id( "t_pavement" ) );
    map &here = get_map();

    const tripoint_bub_ms veh_pos( 60, 60, 0 );
    vehicle *const cart = here.add_vehicle(
                              vproto_id( "shopping_cart" ), veh_pos,
                              0_degrees, 0, veh_spawn_status::UNDAMAGED );
    REQUIRE( cart != nullptr );
    const std::optional<vpart_reference> cargo = here.veh_at( veh_pos ).cargo();
    REQUIRE( cargo.has_value() );

    zone_manager &zm = get_zone_manager();
    const tripoint_abs_ms old_abs = here.get_abs( veh_pos );
    zone_data vzone( "CartZone", zone_type_id( "LOOT_UNSORTED" ), faction_id( "your_followers" ),
                     false, true, old_abs, old_abs );
    vzone.set_is_vehicle( true );
    cart->loot_zones.emplace( cargo->mount_pos3(), vzone );
    ccb::domains::maps::register_vehicle_zone( here, cart );
    cart->zones_dirty = true;
    zm.cache_vzones_if_dirty( &here );

    const std::vector<const zone_data *> before_zones =
        zm.get_zones_at( old_abs, zone_type_id( "LOOT_UNSORTED" ), faction_id( "your_followers" ) );
    CHECK_FALSE( before_zones.empty() );

    power_network_manager &pnm = g->power_networks();
    calendar::turn += 1_turns;
    ccb::domains::maps::vehmove( here );
    CHECK_FALSE( pnm.is_topology_dirty() );

    ccb::domains::vehicles::topology::precalc_mounts( *cart, 1, cart->face.dir(), point_rel_ms::zero );
    REQUIRE( ccb::domains::maps::displace_vehicle( here, *cart, tripoint_rel_ms::east ) );
    CHECK( pnm.is_topology_dirty() );

    zm.cache_vzones_if_dirty( &here );
    const tripoint_abs_ms moved_abs = here.get_abs( veh_pos + tripoint_rel_ms::east );
    CHECK( zm.get_zones_at(
               old_abs, zone_type_id( "LOOT_UNSORTED" ), faction_id( "your_followers" ) ).empty() );
    CHECK_FALSE( zm.get_zones_at(
                     moved_abs, zone_type_id( "LOOT_UNSORTED" ), faction_id( "your_followers" ) ).empty() );
}

TEST_CASE( "town_field_optical_guard_and_solid_floor_lightmap_stop", "[town][field][lightmap]" )
{
    clear_map_without_vision();
    clear_avatar();
    build_test_map( ter_id( "t_pavement" ) );
    map &here = get_map();
    REQUIRE( here.supports_zlevels() );

    avatar &player_character = get_avatar();
    player_character.setpos( here, tripoint_bub_ms( 60, 62, 0 ) );
    const tripoint_bub_ms smoke_pt( 60, 60, 0 );
    here.add_field( smoke_pt, fd_smoke, 3 );
    ccb::domains::maps::build_map_cache( here, 0, false );
    here.update_visibility_cache( 0 );

    level_cache &ch0 = here.get_cache( 0 );
    level_cache &ch_below = here.get_cache( -1 );
    ch0.seen_cache_dirty = false;
    ch0.lightmap_dirty = false;
    ch0.transparency_cache_dirty.reset();

    // Re-adding the same field at unchanged intensity must not dirty optical caches.
    here.add_field( smoke_pt, fd_smoke, 3 );
    CHECK( ch0.transparency_cache_dirty.none() );
    CHECK_FALSE( ch0.lightmap_dirty );
    CHECK_FALSE( ch0.seen_cache_dirty );

    // Removing the opaque smoke field transitions optical state and must dirty all optical caches.
    ccb::domains::maps::set_field_intensity( here, smoke_pt, fd_smoke, 0 );
    CHECK( ch0.transparency_cache_dirty.any() );
    CHECK( ch0.lightmap_dirty );
    CHECK( ch0.seen_cache_dirty );

    ccb::domains::maps::build_map_cache( here, 0, false );
    ch0.lightmap_dirty = false;
    ch_below.lightmap_dirty = false;
    REQUIRE( ch0.no_floor_gaps );
    REQUIRE_FALSE( ch0.floor_cache_dirty );

    ccb::domains::maps::set_lightmap_cache_dirty_below( here, 0 );
    CHECK( ch0.lightmap_dirty );
    CHECK_FALSE( ch_below.lightmap_dirty );

    here.set_floor_cache_dirty( 0 );
    CHECK( ch0.lightmap_dirty );
    CHECK( ch_below.lightmap_dirty );
}

TEST_CASE( "town_visibility_fast_path_and_submap_veh_caching", "[town][vision][memory]" )
{
    clear_map_without_vision();
    clear_avatar();
    build_test_map( ter_id( "t_pavement" ) );
    map &here = get_map();
    REQUIRE( here.supports_zlevels() );

    avatar &player_character = get_avatar();
    player_character.setpos( here, tripoint_bub_ms( 60, 64, 0 ) );
    vehicle *const car = here.add_vehicle(
                             vproto_id( "test_van" ), tripoint_bub_ms( 60, 60, 0 ),
                             0_degrees, -1, veh_spawn_status::UNDAMAGED );
    REQUIRE( car != nullptr );
    const std::optional<tripoint_bub_ms> opaque_pt = find_opaque_part_pos( here, *car );
    REQUIRE( opaque_pt.has_value() );

    ccb::domains::maps::build_map_cache( here, 0, true );
    here.update_visibility_cache( 0 );
    const level_cache &underground = here.access_cache( -1 );
    CHECK( underground.seen_cache_empty );
    CHECK( underground.camera_cache_empty );
    here.update_visibility_cache( -1 );
    CHECK( underground.visibility_cache_all_blank );

    here.set_transparency_cache_dirty( *opaque_pt, true );
    ccb::domains::maps::build_map_cache( here, 0, true );
    CHECK( here.access_cache( 0 ).transparency_cache[opaque_pt->x()][opaque_pt->y()] ==
           LIGHT_TRANSPARENCY_SOLID );

    player_character.body_state().recoil = 0;
    here.invalidate_visibility_cache();
    here.update_visibility_cache( 0 );
    CHECK_FALSE( here.access_cache( 0 ).visibility_cache_all_blank );
    player_character.body_state().recoil = MAX_RECOIL;
}

TEST_CASE( "sim_thread_bridge_hot_input_counter_and_mouse_coalescing", "[sim_thread_bridge][perf]" )
{
    ccb::session::SimThreadBridge bridge;
    bridge.set_top_level_input_state( true, false );

    ccb::sim::session::QueuedGameplayInput move1;
    move1.action = "MOUSE_MOVE";
    move1.mouse_x = 120;
    move1.mouse_y = 240;
    move1.requires_ui_sync = true;
    CHECK( bridge.push_gameplay_input_from_ui( move1 ) );
    CHECK( bridge.push_gameplay_input_from_ui( move1 ) );

    ccb::sim::session::QueuedGameplayInput pop_ev;
    REQUIRE( bridge.try_pop_gameplay_input_from_sim( pop_ev ) );
    CHECK( pop_ev.action == "MOUSE_MOVE" );
    CHECK_FALSE( bridge.try_pop_gameplay_input_from_sim( pop_ev ) );

    bridge.set_top_level_input_state( true, false );
    CHECK( bridge.push_gameplay_input_from_ui( move1 ) );
    REQUIRE( bridge.try_pop_gameplay_input_from_sim( pop_ev ) );
    CHECK( pop_ev.mouse_x == 120 );

    constexpr int kHotBurst = 512;
    std::atomic<int> popped_hot{ 0 };
    std::thread consumer( [&]() {
        ccb::sim::session::QueuedGameplayInput ev;
        while( popped_hot.load( std::memory_order_acquire ) < kHotBurst ) {
            if( bridge.wait_for_gameplay_input_from_sim( ev, std::chrono::milliseconds( 50 ) ) ) {
                CHECK_FALSE( ev.requires_ui_sync );
                popped_hot.fetch_add( 1, std::memory_order_release );
            }
        }
    } );
    for( int i = 0; i < kHotBurst; ++i ) {
        ccb::sim::session::QueuedGameplayInput hot;
        hot.action = "RIGHT";
        hot.requires_ui_sync = false;
        while( !bridge.push_gameplay_input_from_ui( hot ) ) {
            std::this_thread::yield();
        }
    }
    consumer.join();
    CHECK( popped_hot.load( std::memory_order_acquire ) == kHotBurst );
    CHECK_FALSE( bridge.has_queued_hot_gameplay_input() );

    // Filling the input ring must not poison cached MOUSE_MOVE coordinates on a failed push.
    bridge.set_top_level_input_state( true, false );
    int pushed = 0;
    while( pushed < 128 ) {
        ccb::sim::session::QueuedGameplayInput fill;
        fill.action = "RIGHT";
        fill.requires_ui_sync = false;
        if( !bridge.push_gameplay_input_from_ui( fill ) ) {
            break;
        }
        ++pushed;
    }
    REQUIRE( pushed > 0 );
    ccb::sim::session::QueuedGameplayInput failed_mouse;
    failed_mouse.action = "MOUSE_MOVE";
    failed_mouse.mouse_x = 500;
    failed_mouse.mouse_y = 600;
    failed_mouse.requires_ui_sync = true;
    CHECK_FALSE( bridge.push_gameplay_input_from_ui( failed_mouse ) );
    REQUIRE( bridge.try_pop_gameplay_input_from_sim( pop_ev ) );
    CHECK( bridge.push_gameplay_input_from_ui( failed_mouse ) );
    while( bridge.try_pop_gameplay_input_from_sim( pop_ev ) ) {
    }
}

TEST_CASE( "town_phase_t3_vision_touched_z_mask_preserves_underground_empty",
           "[town][t3][vision]" )
{
    clear_map_without_vision();
    clear_avatar();
    build_test_map( ter_id( "t_pavement" ) );
    map &here = get_map();
    REQUIRE( here.supports_zlevels() );

    const tripoint_bub_ms player_pos( 60, 60, 0 );
    for( int dx = -2; dx <= 2; ++dx ) {
        for( int dy = -2; dy <= 2; ++dy ) {
            if( std::abs( dx ) == 2 || std::abs( dy ) == 2 ) {
                here.ter_set( player_pos + point( dx, dy ), ter_id( "t_wall" ) );
            }
        }
    }
    // Open a floor gap far outside the opaque room so no_floor_gaps is false on z=0.
    here.ter_set( tripoint_bub_ms( 60, 35, 0 ), ter_id( "t_open_air" ) );
    here.ter_set( tripoint_bub_ms( 60, 35, -1 ), ter_id( "t_floor" ) );
    avatar &player_character = get_avatar();
    player_character.setpos( here, player_pos );

    here.invalidate_map_cache( 0 );
    ccb::domains::maps::build_map_cache( here, 0, true );
    REQUIRE_FALSE( here.access_cache( 0 ).no_floor_gaps );
    here.update_visibility_cache( 0 );
    here.update_visibility_cache( -1 );
    CHECK( here.access_cache( -1 ).seen_cache_empty );
    CHECK( here.access_cache( -1 ).visibility_cache_all_blank );

    // Opening a floor gap right next to the player must expose z=-1 immediately.
    const tripoint_bub_ms near_pit( 61, 60, 0 );
    here.ter_set( near_pit, ter_id( "t_open_air" ) );
    here.ter_set( tripoint_bub_ms( 61, 60, -1 ), ter_id( "t_floor" ) );
    here.set_floor_cache_dirty( 0 );
    here.set_seen_cache_dirty( 0 );
    ccb::domains::maps::build_map_cache( here, 0, true );
    here.update_visibility_cache( 0 );
    here.update_visibility_cache( -1 );
    CHECK_FALSE( here.access_cache( -1 ).seen_cache_empty );
    CHECK_FALSE( here.access_cache( -1 ).visibility_cache_all_blank );
}

TEST_CASE( "town_phase_t3_vehicle_light_parts_and_cargo_cache_invalidation",
           "[town][t3][vehicle][lightmap]" )
{
    clear_map_without_vision();
    clear_avatar();
    build_test_map( ter_id( "t_pavement" ) );
    set_time( calendar::turn_zero + 0_hours );
    map &here = get_map();
    avatar &player_character = get_avatar();
    player_character.setpos( here, tripoint_bub_ms( 55, 60, 0 ) );

    vehicle *const cart = here.add_vehicle(
                              vproto_id( "shopping_cart" ), tripoint_bub_ms( 60, 60, 0 ),
                              0_degrees, -1, veh_spawn_status::UNDAMAGED );
    REQUIRE( cart != nullptr );
    REQUIRE_FALSE( cart->uncovered_cargo_parts.empty() );
    const int cargo_idx = cart->uncovered_cargo_parts.front();
    vehicle_part &cargo_vp = cart->part( cargo_idx );

    ccb::domains::maps::set_lightmap_cache_dirty( here, 0 );
    ccb::domains::maps::build_map_cache( here, 0, false );
    CHECK_FALSE( cart->cargo_light_cache_dirty );
    CHECK_FALSE( cart->has_luminous_cargo );
    const float dark_light = here.ambient_light_at( tripoint_bub_ms( 60, 60, 0 ) );

    // Adding an active flashlight into uncovered cargo must invalidate and light the map.
    item lamp( itype_id( "flashlight_on" ) );
    item battery( itype_id( "medium_battery_cell" ) );
    battery.ammo_set( battery.ammo_default(), 50 );
    REQUIRE( lamp.put_in( battery, pocket_type::MAGAZINE_WELL ).success() );
    const auto added = cart->add_item( here, cargo_vp, lamp );
    REQUIRE( added.has_value() );
    CHECK( cart->cargo_light_cache_dirty );
    ccb::domains::maps::set_lightmap_cache_dirty( here, 0 );
    ccb::domains::maps::build_map_cache( here, 0, false );
    CHECK( cart->has_luminous_cargo );
    CHECK( here.ambient_light_at( tripoint_bub_ms( 60, 60, 0 ) ) > dark_light );

    // Removing the luminous item must invalidate and restore unlit ambient level.
    REQUIRE( cart->remove_item( cargo_vp, &( **added ) ) );
    CHECK( cart->cargo_light_cache_dirty );
    ccb::domains::maps::set_lightmap_cache_dirty( here, 0 );
    ccb::domains::maps::build_map_cache( here, 0, false );
    CHECK_FALSE( cart->has_luminous_cargo );
}

TEST_CASE( "town_door_curtain_roof_toggle_and_mid_step_render_key",
           "[town][vision][memory][render_key]" )
{
    clear_map_without_vision();
    clear_avatar();
    build_test_map( ter_id( "t_pavement" ) );
    map &here = get_map();
    avatar &you = get_avatar();
    const tripoint_bub_ms player_pos( 60, 62, 0 );
    you.setpos( here, player_pos );

    // Enclosed room with a closed door, curtain window, and roof above.
    const tripoint_bub_ms door_pt( 60, 60, 0 );
    const tripoint_bub_ms win_pt( 62, 60, 0 );
    const tripoint_bub_ms roof_pt( 60, 62, 1 );
    here.ter_set( door_pt, ter_id( "t_door_c" ) );
    here.ter_set( win_pt, ter_id( "t_curtains" ) );
    here.ter_set( roof_pt, ter_id( "t_flat_roof" ) );
    here.set_floor_cache_dirty( 1 );
    ccb::domains::maps::build_map_cache( here, 0, false );
    ccb::domains::maps::build_map_cache( here, 1, false );
    here.update_visibility_cache( 0 );
    CHECK( here.access_cache( 0 ).transparency_cache[door_pt.x()][door_pt.y()] ==
           LIGHT_TRANSPARENCY_SOLID );
    CHECK( here.access_cache( 0 ).transparency_cache[win_pt.x()][win_pt.y()] ==
           LIGHT_TRANSPARENCY_SOLID );

    // Opening door and curtain must dirty transparency and flip tile to transparent.
    here.ter_set( door_pt, ter_id( "t_door_o" ) );
    here.ter_set( win_pt, ter_id( "t_window_domestic" ) );
    CHECK( here.get_cache( 0 ).transparency_cache_dirty.any() );
    ccb::domains::maps::build_map_cache( here, 0, false );
    CHECK( here.access_cache( 0 ).transparency_cache[door_pt.x()][door_pt.y()] !=
           LIGHT_TRANSPARENCY_SOLID );
    CHECK( here.access_cache( 0 ).transparency_cache[win_pt.x()][win_pt.y()] !=
           LIGHT_TRANSPARENCY_SOLID );

    // Removing the roof above dirties floor cache on z=1 and refreshes z=0/z=1 lightmap.
    here.get_cache( 1 ).floor_cache_dirty = false;
    here.get_cache( 0 ).lightmap_dirty = false;
    here.ter_set( roof_pt, ter_id( "t_open_air" ) );
    CHECK( here.get_cache( 1 ).floor_cache_dirty );
    CHECK( here.get_cache( 1 ).lightmap_dirty );

    // Establish baseline mid-step render key, then verify message revision and dirty flags break skip.
    tripoint_bub_ms last_mem_pos = player_pos;
    g->sim_world().skip_mid_step_render = false;
    ccb::domains::maps::build_map_cache( here, 0, false );
    here.update_visibility_cache( 0 );
    g->render_mid_step( you, here, last_mem_pos );
    CHECK( g->should_skip_mid_step_render( you, here ) );

    const std::uint64_t rev_before = ccb::sim::messages::revision( &g->runtime() );
    ccb::sim::messages::push( &g->runtime(), "bump" );
    CHECK( ccb::sim::messages::revision( &g->runtime() ) > rev_before );
    CHECK_FALSE( g->should_skip_mid_step_render( you, here ) );

    g->render_mid_step( you, here, last_mem_pos );
    CHECK( g->should_skip_mid_step_render( you, here ) );

    here.get_cache( 0 ).lightmap_dirty = true;
    CHECK_FALSE( g->should_skip_mid_step_render( you, here ) );

    // Even when skip_mid_step_render is forced true, render_mid_step must still run build_map_cache.
    here.get_cache( 0 ).seen_cache_dirty = true;
    g->sim_world().skip_mid_step_render = true;
    g->render_mid_step( you, here, last_mem_pos );
    g->sim_world().skip_mid_step_render = false;
    CHECK_FALSE( here.get_cache( 0 ).lightmap_dirty );
    CHECK_FALSE( here.get_cache( 0 ).seen_cache_dirty );
}
