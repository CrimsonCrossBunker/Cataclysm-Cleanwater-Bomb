#include <algorithm>
#include <array>
#include <string>
#include <vector>

#include "cata_catch.h"
#include "domains/character/character.h"
#include "domains/character/sleep.h"
#include "domains/map/map.h"
#include "domains/map/map_helpers.h"
#include "domains/map/map_vehicle_ops.h"
#include "domains/map/point.h"
#include "domains/map/tileray.h"
#include "domains/systems/calendar.h"
#include "domains/systems/coordinates.h"
#include "domains/systems/type_id.h"
#include "domains/systems/units.h"
#include "domains/vehicles/veh_type.h"
#include "domains/vehicles/vehicle.h"
#include "domains/vehicles/vehicle_interaction_ops.h"
#include "domains/vehicles/vehicle_topology_ops.h"
#include "domains/vehicles/vpart_position.h"
#include "item.h"
#include "legacy_frontends/legacy_world_globals.h"
#include "player_helpers.h"

namespace
{

const itype_id itype_pillow( "pillow" );
const vpart_id vpart_aisle( "aisle" );
const vpart_id vpart_board( "board" );
const vpart_id vpart_door_sliding( "door_sliding" );
const vpart_id vpart_door_trunk( "door_trunk" );
const vpart_id vpart_frame( "frame" );
const vpart_id vpart_frame_narrow( "frame_narrow" );
const vpart_id vpart_hatch( "hatch" );
const vpart_id vpart_seat( "seat" );
const vpart_id vpart_trunk( "trunk" );
const vpart_id vpart_windshield( "windshield" );
const vproto_id vproto_bus( "bus" );
const vproto_id vproto_bus_tour( "bus_tour" );
const vproto_id vproto_none( "none" );
const vproto_id vproto_rv( "rv" );
const vproto_id vproto_train_car_passenger( "train_car_passenger" );
const vproto_id vproto_underlift_tow_truck( "underlift_tow_truck" );

void prepare_clean_test_map()
{
    clear_map_without_vision();
    clear_vehicles();
    clear_avatar();
}

void sync_vehicle_geometry( map &here, vehicle &veh )
{
    ccb::domains::vehicles::topology::precalc_mounts( veh, 0, veh.face.dir(), point_rel_ms::zero );
    ccb::domains::vehicles::topology::precalc_mounts( veh, 1, veh.face.dir(), point_rel_ms::zero );
    veh.refresh();
    ccb::domains::maps::add_vehicle_to_cache( here, &veh );
    ccb::domains::maps::rebuild_vehicle_level_caches( here, false );
}

int install_part_req( vehicle &veh, map &here, const tripoint_rel_ms &mount, const vpart_id &id,
                      const std::string &variant = "" )
{
    const int idx = ccb::domains::vehicles::topology::install_part( veh, here, mount, id );
    REQUIRE( idx >= 0 );
    if( !variant.empty() ) {
        veh.part( idx ).variant = variant;
    }
    return idx;
}

int find_first_part_with_flag( const vehicle &veh, const std::string &flag )
{
    for( int i = 0; i < veh.part_count(); ++i ) {
        const vehicle_part &vp = veh.part( i );
        if( !vp.removed && !vp.is_fake && vp.mount_level == 0 && vp.info().has_flag( flag ) ) {
            return i;
        }
    }
    return -1;
}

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

bool contains_index( const std::vector<int> &indices, const int target )
{
    return std::find( indices.begin(), indices.end(), target ) != indices.end();
}

struct side_hatch_rig {
    vehicle *veh = nullptr;
    int left_trunk_cargo = -1;
    int right_trunk_cargo = -1;
    int left_hatch = -1;
    int right_hatch = -1;
};

side_hatch_rig build_overhang_side_hatch_rig( map &here, const units::angle facing )
{
    side_hatch_rig rig;
    rig.veh = here.add_vehicle( vproto_none, tripoint_bub_ms( 60, 60, 0 ),
                                facing, 0, veh_spawn_status::UNDAMAGED );
    REQUIRE( rig.veh != nullptr );
    rig.veh->grid_scale = 8;

    install_part_req( *rig.veh, here, tripoint_rel_ms( 0, 0, 0 ), vpart_frame );
    install_part_req( *rig.veh, here, tripoint_rel_ms( 0, -3, 0 ), vpart_frame );
    rig.left_trunk_cargo =
        install_part_req( *rig.veh, here, tripoint_rel_ms( 0, -3, 0 ), vpart_trunk );
    install_part_req( *rig.veh, here, tripoint_rel_ms( 0, 3, 0 ), vpart_frame );
    rig.right_trunk_cargo =
        install_part_req( *rig.veh, here, tripoint_rel_ms( 0, 3, 0 ), vpart_trunk );

    install_part_req( *rig.veh, here, tripoint_rel_ms( 0, -7, 0 ), vpart_frame_narrow );
    rig.left_hatch =
        install_part_req( *rig.veh, here, tripoint_rel_ms( 0, -7, 0 ), vpart_door_trunk, "left" );
    install_part_req( *rig.veh, here, tripoint_rel_ms( 0, 7, 0 ), vpart_frame_narrow );
    rig.right_hatch =
        install_part_req( *rig.veh, here, tripoint_rel_ms( 0, 7, 0 ), vpart_door_trunk, "right" );
    sync_vehicle_geometry( here, *rig.veh );
    return rig;
}

} // namespace

TEST_CASE( "subtile_rv_bed_comfort_and_pillow_sleep_aid_across_orientations",
           "[vehicle][subtile][sleep]" )
{
    const std::array<units::angle, 4> facings = {
        0_degrees, 45_degrees, 90_degrees, 180_degrees
    };
    for( const units::angle facing : facings ) {
        CAPTURE( units::to_degrees( facing ) );
        prepare_clean_test_map();
        map &here = get_map();
        Character &you = get_player_character();

        vehicle *rv = here.add_vehicle( vproto_rv, tripoint_bub_ms( 60, 60, 0 ),
                                        facing, 0, veh_spawn_status::UNDAMAGED );
        REQUIRE( rv != nullptr );
        REQUIRE( rv->is_subtile() );

        const int bed_idx = find_first_part_with_flag( *rv, "BED" );
        const int aisle_idx = find_first_part_with_flag( *rv, "AISLE" );
        REQUIRE( bed_idx >= 0 );
        REQUIRE( aisle_idx >= 0 );

        const tripoint_bub_ms initial_bed_pos = rv->bub_part_pos( here, bed_idx );
        you.setpos( here, initial_bed_pos );
        ccb::domains::maps::board_vehicle_part( here, *rv, bed_idx, &you );
        REQUIRE( rv->find_passenger_part( you ) == bed_idx );

        // Re-query bubble coords after board_vehicle_part since update_map may shift bubble.
        const tripoint_bub_ms bed_pos = you.pos_bub( here );
        const tripoint_bub_ms aisle_pos = rv->bub_part_pos( here, aisle_idx );

        const int bed_comfort = comfort_data::human_comfort_at( here, bed_pos, &you );
        const int aisle_comfort = comfort_data::human_comfort_at( here, aisle_pos, nullptr );
        CHECK( bed_comfort >= 4 );
        CHECK( bed_comfort > aisle_comfort );

        const item pillow( itype_pillow );
        REQUIRE( rv->add_item( here, rv->part( bed_idx ), pillow ).has_value() );

        item found_aid;
        CHECK( comfort_data::try_get_sleep_aid_at( here, bed_pos, found_aid, &you ) );
        CHECK( found_aid.typeId() == itype_pillow );

        const comfort_data::response resp =
            comfort_data::human().get_comfort_at( you, bed_pos, calendar::turn );
        CHECK( resp.comfort >= bed_comfort + comfort_data::COMFORT_SLEEP_AID );
        CHECK_FALSE( resp.sleep_aid.empty() );

        ccb::domains::maps::unboard_vehicle( here, vpart_reference( *rv, bed_idx ), &you );
    }
}

TEST_CASE( "subtile_bare_frame_sleep_comfort_falls_back_to_move_cost",
           "[vehicle][subtile][sleep]" )
{
    prepare_clean_test_map();
    map &here = get_map();
    Character &you = get_player_character();

    vehicle *veh = here.add_vehicle( vproto_none, tripoint_bub_ms( 60, 60, 0 ),
                                     0_degrees, 0, veh_spawn_status::UNDAMAGED );
    REQUIRE( veh != nullptr );
    veh->grid_scale = 8;
    const int frame_idx = install_part_req( *veh, here, tripoint_rel_ms( 0, 0, 0 ), vpart_frame );
    sync_vehicle_geometry( here, *veh );

    const tripoint_bub_ms initial_pos = veh->bub_part_pos( here, frame_idx );
    you.setpos( here, initial_pos );
    ccb::domains::maps::board_vehicle_part( here, *veh, frame_idx, &you );
    REQUIRE( veh->find_passenger_part( you ) == frame_idx );

    const tripoint_bub_ms frame_pos = you.pos_bub( here );
    const int bare_comfort = comfort_data::human_comfort_at( here, frame_pos, &you );
    CHECK( bare_comfort == -here.move_cost( frame_pos ) );
    CHECK( bare_comfort < 0 );

    ccb::domains::maps::unboard_vehicle( here, vpart_reference( *veh, frame_idx ), &you );
}

TEST_CASE( "subtile_bus_tour_side_hatch_cross_tile_forward_and_variants",
           "[vehicle][subtile][cargo]" )
{
    SECTION( "bus_tour at 60 degrees forwards side door_trunk#left across world tiles" ) {
        prepare_clean_test_map();
        map &here = get_map();

        vehicle *bus = here.add_vehicle( vproto_bus_tour, tripoint_bub_ms( 60, 60, 0 ),
                                         60_degrees, 0, veh_spawn_status::UNDAMAGED );
        REQUIRE( bus != nullptr );
        REQUIRE( bus->is_subtile() );

        const int front_trunk = find_part_at_mount( *bus, point_rel_ms( -12, -5 ), vpart_trunk );
        REQUIRE( front_trunk >= 0 );
        CHECK_FALSE( ccb::domains::vehicles::topology::remove_part( *bus,
                     bus->part( front_trunk ) ) );
        REQUIRE( bus->part( front_trunk ).removed );
        sync_vehicle_geometry( here, *bus );

        const int hatch_idx = find_part_at_mount( *bus, point_rel_ms( -18, -7 ), vpart_door_trunk );
        const int inward_trunk = find_part_at_mount( *bus, point_rel_ms( -18, -5 ), vpart_trunk );
        REQUIRE( hatch_idx >= 0 );
        REQUIRE( inward_trunk >= 0 );

        const vehicle_part &hatch_vp = bus->part( hatch_idx );
        const vehicle_part &trunk_vp = bus->part( inward_trunk );
        CHECK( hatch_vp.variant == "left" );
        CHECK( bus->effective_sub_size( hatch_vp ).x > bus->effective_sub_size( hatch_vp ).y );
        REQUIRE( hatch_vp.precalc[0] != trunk_vp.precalc[0] );

        ccb::domains::vehicles::interaction::open_or_close( *bus, here, hatch_idx, false );
        const std::vector<int> closed_cargo =
            bus->cargo_parts_at_world_tile( hatch_vp.precalc[0], false, true );
        CHECK( closed_cargo.empty() );

        ccb::domains::vehicles::interaction::open_or_close( *bus, here, hatch_idx, true );
        const std::vector<int> open_cargo =
            bus->cargo_parts_at_world_tile( hatch_vp.precalc[0], false, true );
        CHECK( contains_index( open_cargo, inward_trunk ) );
    }

    SECTION( "bus and underlift_tow_truck load explicit left and right door_trunk variants" ) {
        prepare_clean_test_map();
        map &here = get_map();

        vehicle *bus = here.add_vehicle( vproto_bus, tripoint_bub_ms( 60, 60, 0 ),
                                         0_degrees, 0, veh_spawn_status::UNDAMAGED );
        REQUIRE( bus != nullptr );
        const int bus_hatch = find_part_at_mount( *bus, point_rel_ms( -18, -7 ), vpart_door_trunk );
        REQUIRE( bus_hatch >= 0 );
        CHECK( bus->part( bus_hatch ).variant == "left" );

        vehicle *tow = here.add_vehicle( vproto_underlift_tow_truck, tripoint_bub_ms( 60, 80, 0 ),
                                         0_degrees, 0, veh_spawn_status::UNDAMAGED );
        REQUIRE( tow != nullptr );
        const int left_h = find_part_at_mount( *tow, point_rel_ms( -18, -7 ), vpart_door_trunk );
        const int right_h = find_part_at_mount( *tow, point_rel_ms( -18, 7 ), vpart_door_trunk );
        REQUIRE( left_h >= 0 );
        REQUIRE( right_h >= 0 );
        CHECK( tow->part( left_h ).variant == "left" );
        CHECK( tow->part( right_h ).variant == "right" );
    }
}

TEST_CASE( "subtile_side_door_trunk_forward_rotations_and_lock_boundaries",
           "[vehicle][subtile][cargo][security]" )
{
    SECTION( "rotated overhang door_trunk#left and #right forward only when open" ) {
        const std::array<units::angle, 4> facings = {
            0_degrees, 45_degrees, 90_degrees, 180_degrees
        };
        for( const units::angle facing : facings ) {
            CAPTURE( units::to_degrees( facing ) );
            prepare_clean_test_map();
            map &here = get_map();
            const side_hatch_rig rig = build_overhang_side_hatch_rig( here, facing );
            const tripoint_rel_ms left_tile = rig.veh->part( rig.left_hatch ).precalc[0];
            const tripoint_rel_ms right_tile = rig.veh->part( rig.right_hatch ).precalc[0];

            REQUIRE( left_tile != rig.veh->part( rig.left_trunk_cargo ).precalc[0] );
            REQUIRE( right_tile != rig.veh->part( rig.right_trunk_cargo ).precalc[0] );

            CHECK( rig.veh->cargo_parts_at_world_tile( left_tile, false, true ).empty() );
            CHECK( rig.veh->cargo_parts_at_world_tile( right_tile, false, true ).empty() );

            ccb::domains::vehicles::interaction::open_or_close( *rig.veh, here, rig.left_hatch,
                    true );
            ccb::domains::vehicles::interaction::open_or_close( *rig.veh, here, rig.right_hatch,
                    true );

            const std::vector<int> left_cargo =
                rig.veh->cargo_parts_at_world_tile( left_tile, false, true );
            const std::vector<int> right_cargo =
                rig.veh->cargo_parts_at_world_tile( right_tile, false, true );
            CHECK( contains_index( left_cargo, rig.left_trunk_cargo ) );
            CHECK( contains_index( right_cargo, rig.right_trunk_cargo ) );
        }
    }

    SECTION( "locked closed side hatch rejects forwarding and outside cargo access" ) {
        prepare_clean_test_map();
        map &here = get_map();
        Character &you = get_player_character();
        const side_hatch_rig rig = build_overhang_side_hatch_rig( here, 0_degrees );

        rig.veh->part( rig.left_hatch ).open = 0;
        rig.veh->part( rig.left_hatch ).locked = true;
        const tripoint_rel_ms left_tile = rig.veh->part( rig.left_hatch ).precalc[0];
        const tripoint_bub_ms left_bub = rig.veh->bub_part_pos( here, rig.left_hatch );
        you.setpos( here, left_bub + tripoint_rel_ms( 0, -2, 0 ) );

        CHECK( rig.veh->cargo_parts_at_world_tile( left_tile, false, true ).empty() );
        CHECK( rig.veh->is_tile_cargo_locked_from( here, left_bub, &you ) );
    }

    SECTION( "open side hatch cannot bypass a locked cover on the target inward tile" ) {
        prepare_clean_test_map();
        map &here = get_map();
        const side_hatch_rig rig = build_overhang_side_hatch_rig( here, 0_degrees );

        const int locked_lid =
            install_part_req( *rig.veh, here, tripoint_rel_ms( 0, 0, 0 ), vpart_hatch );
        rig.veh->part( locked_lid ).open = 0;
        rig.veh->part( locked_lid ).locked = true;
        sync_vehicle_geometry( here, *rig.veh );

        ccb::domains::vehicles::interaction::open_or_close( *rig.veh, here, rig.left_hatch, true );
        const tripoint_rel_ms left_tile = rig.veh->part( rig.left_hatch ).precalc[0];
        CHECK( rig.veh->cargo_parts_at_world_tile( left_tile, false, true ).empty() );

        rig.veh->part( locked_lid ).locked = false;
        rig.veh->part( locked_lid ).open = 1;
        const std::vector<int> unlocked_cargo =
            rig.veh->cargo_parts_at_world_tile( left_tile, false, true );
        CHECK( contains_index( unlocked_cargo, rig.left_trunk_cargo ) );
    }
}

TEST_CASE( "subtile_side_door_does_not_pierce_walls_tangentially_and_boards_do_not_forward",
           "[vehicle][subtile][cargo]" )
{
    SECTION( "open side door with inward seat does not forward along X through solid wall" ) {
        prepare_clean_test_map();
        map &here = get_map();

        vehicle *veh = here.add_vehicle( vproto_none, tripoint_bub_ms( 60, 60, 0 ),
                                         0_degrees, 0, veh_spawn_status::UNDAMAGED );
        REQUIRE( veh != nullptr );
        veh->grid_scale = 8;

        install_part_req( *veh, here, tripoint_rel_ms( 0, 0, 0 ), vpart_frame );
        install_part_req( *veh, here, tripoint_rel_ms( 0, -3, 0 ), vpart_frame );
        install_part_req( *veh, here, tripoint_rel_ms( 0, -3, 0 ), vpart_seat );
        install_part_req( *veh, here, tripoint_rel_ms( -6, 0, 0 ), vpart_frame );
        install_part_req( *veh, here, tripoint_rel_ms( -6, -3, 0 ), vpart_frame );
        install_part_req( *veh, here, tripoint_rel_ms( -6, -3, 0 ), vpart_aisle );
        install_part_req( *veh, here, tripoint_rel_ms( -6, -5, 0 ), vpart_frame );
        install_part_req( *veh, here, tripoint_rel_ms( -6, -5, 0 ), vpart_trunk );
        install_part_req( *veh, here, tripoint_rel_ms( -6, -7, 0 ), vpart_frame_narrow );
        install_part_req( *veh, here, tripoint_rel_ms( -6, -7, 0 ), vpart_board, "vertical_left" );
        install_part_req( *veh, here, tripoint_rel_ms( 6, 0, 0 ), vpart_frame );
        install_part_req( *veh, here, tripoint_rel_ms( 6, -5, 0 ), vpart_frame );
        install_part_req( *veh, here, tripoint_rel_ms( 6, -5, 0 ), vpart_trunk );
        install_part_req( *veh, here, tripoint_rel_ms( 6, -7, 0 ), vpart_frame_narrow );
        install_part_req( *veh, here, tripoint_rel_ms( 6, -7, 0 ), vpart_board, "vertical_left" );
        install_part_req( *veh, here, tripoint_rel_ms( 0, -7, 0 ), vpart_frame_narrow );
        const int side_hatch =
            install_part_req( *veh, here, tripoint_rel_ms( 0, -7, 0 ), vpart_door_trunk, "left" );
        sync_vehicle_geometry( here, *veh );

        ccb::domains::vehicles::interaction::open_or_close( *veh, here, side_hatch, true );
        const tripoint_rel_ms hatch_tile = veh->part( side_hatch ).precalc[0];
        CHECK( veh->cargo_parts_at_world_tile( hatch_tile, false, true ).empty() );
    }

    SECTION( "solid opaque board never forwards cargo from adjacent inward tile" ) {
        prepare_clean_test_map();
        map &here = get_map();

        vehicle *veh = here.add_vehicle( vproto_none, tripoint_bub_ms( 60, 60, 0 ),
                                         0_degrees, 0, veh_spawn_status::UNDAMAGED );
        REQUIRE( veh != nullptr );
        veh->grid_scale = 8;

        install_part_req( *veh, here, tripoint_rel_ms( 0, 0, 0 ), vpart_frame );
        install_part_req( *veh, here, tripoint_rel_ms( 0, -3, 0 ), vpart_frame );
        const int trunk_idx =
            install_part_req( *veh, here, tripoint_rel_ms( 0, -3, 0 ), vpart_trunk );
        install_part_req( *veh, here, tripoint_rel_ms( 0, -7, 0 ), vpart_frame_narrow );
        const int board_idx = install_part_req( *veh, here, tripoint_rel_ms( 0, -7, 0 ),
                                                vpart_board, "vertical_left" );
        sync_vehicle_geometry( here, *veh );

        const tripoint_rel_ms board_tile = veh->part( board_idx ).precalc[0];
        REQUIRE( board_tile != veh->part( trunk_idx ).precalc[0] );
        CHECK( veh->cargo_parts_at_world_tile( board_tile, false, true ).empty() );
    }
}

TEST_CASE( "train_car_passenger_loads_explicit_end_door_and_side_windshield_variants",
           "[vehicle][subtile]" )
{
    prepare_clean_test_map();
    map &here = get_map();

    vehicle *train = here.add_vehicle( vproto_train_car_passenger,
                                       tripoint_bub_ms( 60, 60, 0 ), 0_degrees, 0,
                                       veh_spawn_status::UNDAMAGED );
    REQUIRE( train != nullptr );

    int left_ws = 0;
    int right_ws = 0;
    int front_doors = 0;
    int rear_doors = 0;
    for( const vehicle_part &vp : train->parts ) {
        if( vp.removed || vp.is_fake ) {
            continue;
        }
        if( vp.info().id == vpart_windshield ) {
            if( vp.variant == "vertical_left" ) {
                CHECK( train->effective_sub_size( vp ).x > train->effective_sub_size( vp ).y );
                ++left_ws;
            } else if( vp.variant == "vertical_right" ) {
                CHECK( train->effective_sub_size( vp ).x > train->effective_sub_size( vp ).y );
                ++right_ws;
            }
        }
        if( vp.info().id == vpart_door_sliding ) {
            if( vp.variant == "horizontal_front" ) {
                CHECK( train->effective_sub_size( vp ).y > train->effective_sub_size( vp ).x );
                ++front_doors;
            } else if( vp.variant == "horizontal_rear" ) {
                CHECK( train->effective_sub_size( vp ).y > train->effective_sub_size( vp ).x );
                ++rear_doors;
            }
        }
    }
    CHECK( left_ws >= 2 );
    CHECK( right_ws >= 2 );
    CHECK( front_doors >= 1 );
    CHECK( rear_doors >= 1 );
}
