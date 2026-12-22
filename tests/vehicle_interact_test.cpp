#include <functional>
#include <limits>
#include <optional>
#include <string>
#include <vector>

#include "domains/systems/calendar.h"
#include "cata_catch.h"
#include "domains/character/character.h"
#include "domains/systems/coordinates.h"
#include "domains/systems/enums.h"
#include "item.h"
#include "domains/items/item_location.h"
#include "legacy_frontends/legacy_world_globals.h"
#include "domains/map/map.h"
#include "domains/map/map_helpers.h"
#include "map_helpers_tests.h"
#include "player_helpers.h"
#include "domains/items/pocket_type.h"
#include "domains/map/point.h"
#include "domains/crafting/requirements.h"
#include "domains/systems/ret_val.h"
#include "domains/crafting/temp_crafting_inventory.h"
#include "domains/systems/type_id.h"
#include "domains/systems/units.h"
#include "domains/vehicles/veh_appliance.h"
#include "legacy_frontends/menus/veh_interact.h"
#include "domains/vehicles/veh_type.h"
#include "domains/vehicles/vehicle.h"
#include "domains/items/item_firearm_ops.h"
#include "domains/map/map_vehicle_ops.h"
#include "domains/vehicles/vehicle_topology_ops.h"

static const itype_id itype_UPS_ON( "UPS_ON" );
static const itype_id itype_battery_ups( "battery_ups" );
static const itype_id itype_debug_backpack( "debug_backpack" );
static const itype_id itype_goggles_welding( "goggles_welding" );
static const itype_id itype_hammer( "hammer" );
static const itype_id itype_lc_steel_chunk( "lc_steel_chunk" );
static const itype_id itype_test_storage_battery( "test_storage_battery" );
static const itype_id itype_welder( "welder" );
static const itype_id itype_welding_wire_steel( "welding_wire_steel" );

static const skill_id skill_mechanics( "mechanics" );

static const vpart_id vpart_ap_test_storage_battery( "ap_test_storage_battery" );
static const vpart_id vpart_board( "board" );
static const vpart_id vpart_frame( "frame" );
static const vpart_id vpart_roof( "roof" );

static const vpart_location_id vpart_location_structure( "structure" );

static const vproto_id vehicle_prototype_car( "car" );
static const vproto_id vehicle_prototype_none( "none" );

TEST_CASE( "dealership_batch_installation_selects_compatible_mounts", "[vehicle][vehicle_service]" )
{
    clear_avatar();
    clear_map_without_vision();
    map &here = get_map();
    vehicle *veh = here.add_vehicle( vehicle_prototype_none, tripoint_bub_ms( 60, 60, 0 ),
                                     90_degrees, 0, veh_spawn_status::UNDAMAGED );
    REQUIRE( veh != nullptr );
    REQUIRE( ccb::domains::vehicles::topology::install_part( *( veh ),  here, point_rel_ms::zero,
             vpart_frame ) >= 0 );
    REQUIRE( ccb::domains::vehicles::topology::install_part( *( veh ),  here, point_rel_ms( 1, 0 ),
             vpart_frame ) >= 0 );
    REQUIRE( ccb::domains::vehicles::topology::install_part( *( veh ),  here, point_rel_ms( 1, 1 ),
             vpart_frame ) >= 0 );
    REQUIRE( ccb::domains::vehicles::topology::install_part( *( veh ),  here, point_rel_ms::zero,
             vpart_board ) >= 0 );
    ccb::domains::maps::add_vehicle_to_cache( here,  veh );

    SECTION( "occupied_and_frameless_tiles_are_skipped_inclusively" ) {
        const std::vector<point_rel_ms> expected{ point_rel_ms( 1, 0 ), point_rel_ms( 1, 1 ) };
        CHECK( veh_interact::service_installation_mounts( here, *veh, point_rel_ms::zero,
                point_rel_ms( 1, 1 ), vpart_board.obj() ) == expected );
        CHECK( veh_interact::service_installation_mounts( here, *veh, point_rel_ms( 1, 1 ),
                point_rel_ms::zero, vpart_board.obj() ) == expected );
        CHECK( veh->part_count_real() == 4 );
    }

    SECTION( "a_single_tile_uses_the_same_installation_rules" ) {
        const point_rel_ms mount( 1, 0 );
        const std::vector<point_rel_ms> expected{ mount };
        CHECK( veh_interact::service_installation_mounts( here, *veh, mount, mount,
                vpart_board.obj() ) == expected );
        CHECK( veh_interact::service_installation_mounts( here, *veh, point_rel_ms::zero,
                point_rel_ms::zero, vpart_board.obj() ).empty() );
    }

    SECTION( "later_orders_skip_parts_that_have_already_been_installed" ) {
        REQUIRE( ccb::domains::vehicles::topology::install_part( *( veh ),  here, point_rel_ms( 1, 0 ),
                 vpart_board ) >= 0 );
        const std::vector<point_rel_ms> expected{ point_rel_ms( 1, 1 ) };
        CHECK( veh_interact::service_installation_mounts( here, *veh, point_rel_ms::zero,
                point_rel_ms( 1, 1 ), vpart_board.obj() ) == expected );
    }

    SECTION( "blocked_terrain_is_skipped_at_each_rotated_mount" ) {
        const point_rel_ms blocked_mount( 1, 0 );
        here.ter_set( veh->pos_bub( here ) + ccb::domains::vehicles::topology::coord_translate( *( veh ),
                      blocked_mount ), ter_id( "t_wall" ) );
        const std::vector<point_rel_ms> expected{ point_rel_ms( 1, 1 ) };
        CHECK( veh_interact::service_installation_mounts( here, *veh, point_rel_ms::zero,
                point_rel_ms( 1, 1 ), vpart_board.obj() ) == expected );
        CHECK( veh_interact::service_installation_position_denial( here, *veh, blocked_mount,
                vpart_board.obj() ).has_value() );
    }

    SECTION( "creatures_prevent_installing_obstacles_on_their_tile" ) {
        const point_rel_ms blocked_mount( 1, 0 );
        spawn_test_monster( "mon_zombie",
                            veh->pos_bub( here ) + ccb::domains::vehicles::topology::coord_translate( *( veh ),
                                    blocked_mount ),
                            false );
        const std::vector<point_rel_ms> expected{ point_rel_ms( 1, 1 ) };
        CHECK( veh_interact::service_installation_mounts( here, *veh, point_rel_ms::zero,
                point_rel_ms( 1, 1 ), vpart_board.obj() ) == expected );
    }

    SECTION( "rectangles_crossing_negative_mount_coordinates_are_supported" ) {
        REQUIRE( ccb::domains::vehicles::topology::install_part( *( veh ),  here, point_rel_ms( -1, 0 ),
                 vpart_frame ) >= 0 );
        const std::vector<point_rel_ms> expected{ point_rel_ms( -1, 0 ), point_rel_ms( 1, 0 ) };
        CHECK( veh_interact::service_installation_mounts( here, *veh, point_rel_ms( -1, 0 ),
                point_rel_ms( 1, 0 ), vpart_board.obj() ) == expected );
    }

    SECTION( "oversized_and_extreme_rectangles_are_rejected" ) {
        CHECK( veh_interact::service_installation_mounts( here, *veh, point_rel_ms::zero,
                point_rel_ms( veh_interact::service_installation_area_limit, 0 ),
                vpart_board.obj() ).empty() );
        CHECK( veh_interact::service_installation_mounts( here, *veh,
                point_rel_ms( std::numeric_limits<int>::min(), 0 ),
                point_rel_ms( std::numeric_limits<int>::max(), 0 ), vpart_board.obj() ).empty() );
    }
}

static void test_repair( const std::vector<item> &tools, bool plug_in_tools, bool expect_craftable )
{
    map &here = get_map();
    clear_avatar();
    clear_map_without_vision();

    const tripoint_bub_ms test_origin( 60, 60, 0 );
    Character &player_character = get_player_character();
    player_character.setpos( here, test_origin );
    const item debug_backpack( itype_debug_backpack );
    player_character.wear_item( debug_backpack );

    const tripoint_bub_ms battery_pos = test_origin + tripoint::north_west;
    std::optional<item> battery_item( itype_test_storage_battery );
    place_appliance( here, battery_pos, vpart_ap_test_storage_battery, player_character, battery_item );

    for( const item &gear : tools ) {
        item_location added_tool = player_character.i_add( gear );
        if( plug_in_tools && added_tool->can_link_up() ) {
            ccb::domains::items::link_to( *( added_tool ),
                                          here.veh_at( player_character.pos_bub() + tripoint::north_west ),
                                          link_state::automatic );
            REQUIRE( ccb::domains::items::link( *( added_tool ) ).t_veh );
        }
    }
    player_character.set_skill_level( skill_mechanics, 10 );

    const tripoint_bub_ms vehicle_origin = test_origin + tripoint::south_east;
    vehicle *veh_ptr = here.add_vehicle( vehicle_prototype_car, vehicle_origin, -90_degrees, 0,
                                         veh_spawn_status::UNDAMAGED );

    REQUIRE( veh_ptr != nullptr );
    // Find the frame at the origin.
    static const vpart_id vpart_frame( "frame" );
    vehicle_part *origin_frame = nullptr;
    for( const vpart_reference &part : veh_ptr->get_all_parts() ) {
        if( part.info().id == vpart_frame ) {
            origin_frame = &part.part();
            break;
        }
    }
    REQUIRE( origin_frame != nullptr );
    REQUIRE( origin_frame->hp() == origin_frame->info().durability );
    veh_ptr->mod_hp( *origin_frame, -50 );
    REQUIRE( origin_frame->hp() < origin_frame->info().durability );
    // for a steel frame, one quadrant of damage takes 1000 kJ, 5 chunks of steel and 50 welding wires/rods to fix. (it has 400 max hp)

    const vpart_info &vp = origin_frame->info();
    // Assertions about frame part?

    requirement_data reqs = vp.repair_requirements();
    // Bust cache on crafting_inventory()
    player_character.mod_moves( 1 );
    temp_crafting_inventory crafting_inv = player_character.crafting_inventory();
    bool can_repair = vp.repair_requirements().can_make_with_inventory( &player_character,
                      player_character.crafting_inventory(),
                      is_crafting_component );
    CHECK( can_repair == expect_craftable );
}

TEST_CASE( "repair_vehicle_part", "[vehicle]" )
{
    SECTION( "welder" ) {
        std::vector<item> tools;

        item welder( itype_welder );
        tools.push_back( welder );

        tools.emplace_back( itype_goggles_welding );
        tools.emplace_back( itype_hammer );
        tools.insert( tools.end(), 20, item( itype_lc_steel_chunk ) );
        tools.insert( tools.end(), 200, item( itype_welding_wire_steel ) );
        test_repair( tools, true, true );
    }
    SECTION( "UPS_modded_welder" ) {
        std::vector<item> tools;
        item welder( itype_welder, calendar::turn_zero, 0 );
        welder.put_in( item( itype_battery_ups ), pocket_type::MOD );
        tools.push_back( welder );

        item ups( itype_UPS_ON );
        item ups_mag( ccb::domains::items::magazine_default( ups ) );
        ups_mag.ammo_set( ups_mag.ammo_default(), 1000 );
        ups.put_in( ups_mag, pocket_type::MAGAZINE_WELL );
        tools.push_back( ups );

        tools.emplace_back( itype_goggles_welding );
        tools.emplace_back( itype_hammer );
        tools.insert( tools.end(), 5, item( itype_lc_steel_chunk ) );
        tools.insert( tools.end(), 50, item( itype_welding_wire_steel ) );
        test_repair( tools, false, false );
    }
    SECTION( "welder_missing_goggles" ) {
        std::vector<item> tools;

        item welder( itype_welder );
        tools.push_back( welder );

        tools.emplace_back( itype_hammer );
        tools.insert( tools.end(), 5, item( itype_lc_steel_chunk ) );
        tools.insert( tools.end(), 50, item( itype_welding_wire_steel ) );
        test_repair( tools, true, false );
    }
    SECTION( "welder_missing_charge" ) {
        std::vector<item> tools;

        item welder( itype_welder );
        tools.push_back( welder );

        tools.emplace_back( itype_goggles_welding );
        tools.emplace_back( itype_hammer );
        tools.insert( tools.end(), 5, item( itype_lc_steel_chunk ) );
        tools.insert( tools.end(), 50, item( itype_welding_wire_steel ) );
        test_repair( tools, false, false );
    }
    SECTION( "UPS_modded_welder_missing_charges" ) {
        std::vector<item> tools;
        item welder( itype_welder, calendar::turn_zero, 0 );
        welder.put_in( item( itype_battery_ups ), pocket_type::MOD );
        tools.push_back( welder );

        item ups( itype_UPS_ON );
        item ups_mag( ccb::domains::items::magazine_default( ups ) );
        ups_mag.ammo_set( ups_mag.ammo_default(), 500 );
        ups.put_in( ups_mag, pocket_type::MAGAZINE_WELL );
        tools.push_back( ups );

        tools.emplace_back( itype_goggles_welding );
        tools.insert( tools.end(), 5, item( itype_lc_steel_chunk ) );
        tools.insert( tools.end(), 50, item( itype_welding_wire_steel ) );
        test_repair( tools, false, false );
    }
    SECTION( "welder_missing_consumables" ) {
        std::vector<item> tools;

        item welder( itype_welder );
        tools.push_back( welder );

        tools.emplace_back( itype_goggles_welding );
        test_repair( tools, true, false );
    }
}

TEST_CASE( "vehicle_interaction_selects_hidden_remaining_parts", "[vehicle][vehicle_service]" )
{
    clear_avatar();
    clear_map_without_vision();
    map &here = get_map();
    vehicle *veh = here.add_vehicle( vehicle_prototype_none, tripoint_bub_ms( 60, 60, 0 ),
                                     0_degrees, 0, veh_spawn_status::UNDAMAGED );
    REQUIRE( veh != nullptr );
    const point_rel_ms mount = point_rel_ms::zero;
    const int frame = ccb::domains::vehicles::topology::install_part( *( veh ),  here, mount,
                      vpart_frame );
    REQUIRE( frame >= 0 );
    const int hidden = ccb::domains::vehicles::topology::install_part( *( veh ),  here, mount,
                       vpart_roof );
    REQUIRE( hidden >= 0 );
    CHECK( veh_interact::part_at_mount( *veh, mount ) == frame );

    // Reproduce a legacy wreck containing only a non-displayed component.
    ccb::domains::vehicles::topology::remove_part( *( veh ),  veh->part( frame ) );
    ccb::domains::vehicles::topology::part_removal_cleanup( *( veh ),  here );
    REQUIRE( veh->part_displayed_at( mount ) == -1 );
    const int selected = veh_interact::part_at_mount( *veh, mount );
    REQUIRE( selected >= 0 );
    CHECK( veh->part( selected ).info().id == vpart_roof );
    CHECK( ccb::domains::vehicles::topology::can_unmount( *( veh ),
            veh->part( selected ) ).success() );
    CHECK( veh_interact::part_at_mount( *veh, point_rel_ms( 5, 5 ) ) == -1 );
}
