#include <algorithm>
#include <optional>
#include <string>
#include <vector>

#include "cata_catch.h"
#include "domains/character/char_progression_social_ops.h"
#include "domains/character/character.h"
#include "domains/character/character_oracle.h"
#include "domains/crafting/temp_crafting_inventory.h"
#include "domains/creatures/behavior.h"
#include "domains/items/item_location.h"
#include "domains/map/map.h"
#include "domains/map/map_helpers.h"
#include "domains/map/map_vehicle_ops.h"
#include "domains/map/tileray.h"
#include "domains/npc/npc.h"
#include "domains/npc/npctalk.h"
#include "domains/systems/calendar.h"
#include "domains/systems/coordinates.h"
#include "domains/systems/enums.h"
#include "domains/systems/string_id.h"
#include "domains/systems/type_id.h"
#include "domains/systems/units.h"
#include "domains/vehicles/vehicle.h"
#include "domains/vehicles/vehicle_selector.h"
#include "domains/vehicles/vehicle_topology_ops.h"
#include "domains/vehicles/vpart_position.h"
#include "item.h"
#include "legacy_frontends/legacy_world_globals.h"
#include "player_helpers.h"

namespace
{

const faction_id faction_your_followers( "your_followers" );
const itype_id itype_9mm( "9mm" );
const itype_id itype_backpack( "backpack" );
const itype_id itype_glock_19( "glock_19" );
const itype_id itype_glockmag( "glockmag" );
const itype_id itype_rock( "rock" );
const string_id<behavior::node_t> behavior_node_t_npc_decision( "npc_decision" );
const vpart_id vpart_aisle( "aisle" );
const vpart_id vpart_door_subtile( "door_subtile" );
const vpart_id vpart_frame( "frame" );
const vpart_id vpart_seat( "seat" );
const vpart_id vpart_trunk( "trunk" );
const vproto_id vproto_none( "none" );
const vproto_id vproto_pickup_technical( "pickup_technical" );

int find_part_at_mount( const vehicle &veh, const point_rel_ms &mount, const vpart_id &id )
{
    for( int i = 0; i < veh.part_count(); ++i ) {
        const vehicle_part &vp = veh.part( i );
        if( !vp.removed && !vp.is_fake && vp.mount == mount && vp.info().id == id ) {
            return i;
        }
    }
    return -1;
}

void sync_vehicle_geometry( map &here, vehicle &veh )
{
    ccb::domains::vehicles::topology::precalc_mounts( veh, 0, veh.face.dir(), point_rel_ms::zero );
    ccb::domains::vehicles::topology::precalc_mounts( veh, 1, veh.face.dir(), point_rel_ms::zero );
    veh.refresh();
    ccb::domains::maps::add_vehicle_to_cache( here, &veh );
    ccb::domains::maps::rebuild_vehicle_level_caches( here, false );
}

int install_part_req( vehicle &veh, map &here, const point_rel_ms &mount, const vpart_id &id )
{
    const int idx = ccb::domains::vehicles::topology::install_part(
                        veh, here, tripoint_rel_ms( mount, 0 ), id );
    REQUIRE( idx >= 0 );
    return idx;
}

item make_loaded_glock_mag()
{
    item mag( itype_glockmag );
    mag.ammo_set( itype_9mm, 15 );
    REQUIRE( mag.ammo_remaining() == 15 );
    return mag;
}

bool contains_cargo_part( const std::vector<item_location> &found, const vehicle &veh,
                          const int expected_part )
{
    return std::any_of( found.begin(), found.end(), [&]( const item_location & loc ) {
        const vehicle_cursor *cur = loc.veh_cursor();
        return cur != nullptr && &cur->veh == &veh &&
               static_cast<int>( cur->part ) == expected_part;
    } );
}

bool list_ammo_contains_part( const Character &you, const item_location &gun_loc,
                              const vehicle &veh, const int expected_part )
{
    std::vector<item::reload_option> ammo_list;
    you.list_ammo( gun_loc, ammo_list, false );
    for( const item::reload_option &opt : ammo_list ) {
        const vehicle_cursor *cur = opt.ammo.veh_cursor();
        if( cur != nullptr && &cur->veh == &veh &&
            static_cast<int>( cur->part ) == expected_part ) {
            CHECK_FALSE( opt.ammo.describe( &you ).empty() );
            return true;
        }
    }
    return false;
}

void assert_reachable_cargo_reloadable( Character &you, const map &here, vehicle &veh,
                                        const item_location &gun_loc, const int cargo_part )
{
    const tripoint_bub_ms cargo_pos = veh.bub_part_pos( here, cargo_part );
    you.setpos( const_cast<map &>( here ), cargo_pos + tripoint_rel_ms::east );
    const std::vector<item_location> found =
        ccb::domains::character::find_ammo( you, *gun_loc, false, 1 );
    CHECK( contains_cargo_part( found, veh, cargo_part ) );
    CHECK( list_ammo_contains_part( you, gun_loc, veh, cargo_part ) );
}

} // namespace

TEST_CASE( "subtile_vehicle_reload_finds_ammo_across_all_cargo_mounts",
           "[vehicle][subtile][cargo]" )
{
    clear_map_without_vision();
    clear_vehicles();
    clear_avatar();
    map &here = get_map();
    Character &you = get_player_character();

    const tripoint_bub_ms origin( 50, 50, 0 );
    vehicle *veh = here.add_vehicle( vproto_pickup_technical, origin, 90_degrees, 0,
                                     veh_spawn_status::UNDAMAGED );
    REQUIRE( veh != nullptr );
    REQUIRE( veh->is_subtile() );
    for( int i = 0; i < veh->part_count(); ++i ) {
        vehicle_part &vp = veh->part( i );
        vp.locked = false;
        if( vp.info().id == vpart_door_subtile ) {
            vp.open = 1;
        }
    }

    const int front_seat = find_part_at_mount( *veh, point_rel_ms( 0, -4 ), vpart_seat );
    const int passenger_seat = find_part_at_mount( *veh, point_rel_ms( 0, 4 ), vpart_seat );
    const int turret_seat = find_part_at_mount( *veh, point_rel_ms( -12, 4 ), vpart_seat );
    const int rear_aisle = find_part_at_mount( *veh, point_rel_ms( -18, 4 ), vpart_aisle );
    const int trunk_a = find_part_at_mount( *veh, point_rel_ms( -12, -4 ), vpart_trunk );
    const int trunk_b = find_part_at_mount( *veh, point_rel_ms( -18, -4 ), vpart_trunk );
    REQUIRE( front_seat >= 0 );
    REQUIRE( passenger_seat >= 0 );
    REQUIRE( turret_seat >= 0 );
    REQUIRE( rear_aisle >= 0 );
    REQUIRE( trunk_a >= 0 );
    REQUIRE( trunk_b >= 0 );

    sync_vehicle_geometry( here, *veh );

    const tripoint_bub_ms front_tile = veh->bub_part_pos( here, front_seat );
    const optional_vpart_position front_vp = here.veh_at( front_tile );
    REQUIRE( front_vp.has_value() );
    REQUIRE( static_cast<int>( front_vp->part_index() ) != front_seat );

    REQUIRE( veh->add_item( here, veh->part( front_seat ), make_loaded_glock_mag() ).has_value() );
    REQUIRE( veh->add_item( here, veh->part( passenger_seat ), make_loaded_glock_mag() ).has_value() );
    REQUIRE( veh->add_item( here, veh->part( turret_seat ), make_loaded_glock_mag() ).has_value() );
    REQUIRE( veh->add_item( here, veh->part( rear_aisle ), make_loaded_glock_mag() ).has_value() );
    REQUIRE( veh->add_item( here, veh->part( trunk_a ), make_loaded_glock_mag() ).has_value() );
    REQUIRE( veh->add_item( here, veh->part( trunk_b ), make_loaded_glock_mag() ).has_value() );
    REQUIRE( veh->add_item( here, veh->part( rear_aisle ), item( itype_rock ) ).has_value() );
    REQUIRE( veh->add_item( here, veh->part( trunk_b ), item( itype_rock ) ).has_value() );

    you.wear_item( item( itype_backpack ), false, false );
    const item_location gun_loc = you.i_add( item( itype_glock_19 ) );
    REQUIRE( gun_loc );

    SECTION( "all cargo mounts are visible to reload and crafting at 90 degrees" ) {
        assert_reachable_cargo_reloadable( you, here, *veh, gun_loc, front_seat );
        assert_reachable_cargo_reloadable( you, here, *veh, gun_loc, passenger_seat );
        assert_reachable_cargo_reloadable( you, here, *veh, gun_loc, turret_seat );
        assert_reachable_cargo_reloadable( you, here, *veh, gun_loc, rear_aisle );
        assert_reachable_cargo_reloadable( you, here, *veh, gun_loc, trunk_a );
        assert_reachable_cargo_reloadable( you, here, *veh, gun_loc, trunk_b );

        you.setpos( here, veh->bub_part_pos( here, rear_aisle ) );
        you.invalidate_crafting_inventory();
        CHECK( you.crafting_inventory().amount_of( itype_rock ) >= 1 );

        you.setpos( here, veh->bub_part_pos( here, trunk_b ) );
        you.invalidate_crafting_inventory();
        CHECK( you.crafting_inventory().amount_of( itype_rock ) >= 1 );
    }

    SECTION( "all cargo mounts remain reloadable when parked diagonally" ) {
        veh->face = tileray( 45_degrees );
        veh->turn_dir = 45_degrees;
        sync_vehicle_geometry( here, *veh );

        assert_reachable_cargo_reloadable( you, here, *veh, gun_loc, front_seat );
        assert_reachable_cargo_reloadable( you, here, *veh, gun_loc, passenger_seat );
        assert_reachable_cargo_reloadable( you, here, *veh, gun_loc, turret_seat );
        assert_reachable_cargo_reloadable( you, here, *veh, gun_loc, rear_aisle );
        assert_reachable_cargo_reloadable( you, here, *veh, gun_loc, trunk_a );
        assert_reachable_cargo_reloadable( you, here, *veh, gun_loc, trunk_b );
    }
}

TEST_CASE( "guarding_npc_in_vehicle_moves_guard_pos_with_vehicle", "[npc][guard][vehicle]" )
{
    clear_map_without_vision();
    clear_vehicles();
    clear_avatar();
    calendar::turn = calendar::turn_zero + 12_hours;
    map &here = get_map();
    Character &pc = get_player_character();

    const tripoint_bub_ms driver_pos( 60, 60, 0 );
    vehicle *veh = here.add_vehicle( vproto_none, driver_pos, 0_degrees, 0,
                                     veh_spawn_status::UNDAMAGED );
    REQUIRE( veh != nullptr );
    install_part_req( *veh, here, point_rel_ms( 0, 0 ), vpart_frame );
    install_part_req( *veh, here, point_rel_ms( 0, 0 ), vpart_seat );
    install_part_req( *veh, here, point_rel_ms( 0, 1 ), vpart_frame );
    const int npc_seat_idx = install_part_req( *veh, here, point_rel_ms( 0, 1 ), vpart_seat );
    sync_vehicle_geometry( here, *veh );

    pc.setpos( here, driver_pos );
    ccb::domains::maps::board_vehicle( here, driver_pos, &pc );
    REQUIRE( pc.body_state().in_vehicle );

    const tripoint_bub_ms npc_seat_pos = veh->bub_part_pos( here, npc_seat_idx );
    npc &guy = spawn_npc( npc_seat_pos.xy() + point::east * 3, "test_talker" );
    clear_character( guy, true );
    guy.set_fac( faction_your_followers );
    guy.set_attitude( NPCATT_FOLLOW );
    guy.set_mission( NPC_MISSION_NULL );
    guy.guard_pos = std::nullopt;
    guy.clear_ai_guard_pos();
    guy.setpos( here, npc_seat_pos );
    ccb::domains::maps::board_vehicle( here, npc_seat_pos, &guy );
    REQUIRE( guy.body_state().in_vehicle );

    talk_function::assign_guard( guy );
    const tripoint_abs_ms start_abs = guy.pos_abs();
    REQUIRE( guy.is_guarding() );
    REQUIRE( guy.get_guard_post() == start_abs );

    SECTION( "displacing vehicle updates guard anchor and keeps npc seated" ) {
        for( int step = 0; step < 5; ++step ) {
            ccb::domains::vehicles::topology::precalc_mounts(
                *veh, 1, veh->face.dir(), point_rel_ms::zero );
            REQUIRE( ccb::domains::maps::displace_vehicle( here, *veh, tripoint_rel_ms::east ) );
        }
        veh->velocity = 0;
        const tripoint_abs_ms moved_abs = guy.pos_abs();
        REQUIRE( moved_abs != start_abs );
        REQUIRE( guy.body_state().in_vehicle );
        CHECK( guy.get_guard_post() == moved_abs );
        CHECK( guy.goal == guy.pos_abs_omt() );

        behavior::character_oracle_t oracle( &guy );
        CHECK( oracle.displaced_from_post( "" ) == behavior::status_t::failure );
        behavior::tree decision_tree;
        decision_tree.add( &behavior_node_t_npc_decision.obj() );
        CHECK( decision_tree.tick( &oracle ) == "hold_position" );

        for( int turn = 0; turn < 3; ++turn ) {
            guy.set_moves( 100 );
            guy.move();
            CHECK( guy.body_state().in_vehicle );
            CHECK( guy.pos_abs() == moved_abs );
        }
    }

    SECTION( "stale guard_pos in existing save still keeps guarding npc inside vehicle" ) {
        ccb::domains::vehicles::topology::precalc_mounts(
            *veh, 1, veh->face.dir(), point_rel_ms::zero );
        REQUIRE( ccb::domains::maps::displace_vehicle( here, *veh, tripoint_rel_ms( 4, 0, 0 ) ) );
        veh->velocity = 0;
        const tripoint_abs_ms moved_abs = guy.pos_abs();
        guy.set_guard_pos( start_abs );
        REQUIRE( guy.body_state().in_vehicle );
        REQUIRE( guy.get_guard_post() == start_abs );

        behavior::character_oracle_t oracle( &guy );
        CHECK( oracle.displaced_from_post( "" ) == behavior::status_t::failure );
        CHECK( oracle.duty_urgency( "" ) == Approx( 0.45f ) );

        for( int turn = 0; turn < 3; ++turn ) {
            guy.set_moves( 100 );
            guy.move();
            CHECK( guy.body_state().in_vehicle );
            CHECK( guy.pos_abs() == moved_abs );
        }
    }
}
