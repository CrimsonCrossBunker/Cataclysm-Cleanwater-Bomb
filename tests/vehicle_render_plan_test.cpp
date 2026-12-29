#include <algorithm>
#include <cmath>
#include <cstdint>
#include <string>
#include <vector>

#include "cata_catch.h"
#include "domains/character/character.h"
#include "domains/map/map.h"
#include "domains/map/map_helpers.h"
#include "domains/map/map_vehicle_ops.h"
#include "domains/map/point.h"
#include "domains/systems/cata_scope_helpers.h"
#include "domains/systems/coordinates.h"
#include "domains/systems/hsv_color.h"
#include "domains/systems/type_id.h"
#include "domains/systems/units.h"
#include "domains/vehicles/veh_prototype.h"
#include "domains/vehicles/veh_type.h"
#include "domains/vehicles/vehicle.h"
#include "domains/vehicles/vehicle_interaction_ops.h"
#include "domains/vehicles/vehicle_part_location.h"
#include "domains/vehicles/vehicle_part_sprite.h"
#include "domains/vehicles/vehicle_render_plan.h"
#include "domains/vehicles/vehicle_topology_ops.h"
#include "domains/vehicles/vpart_position.h"
#include "legacy_frontends/legacy_world_globals.h"
#include "options_helpers.h"
#include "player_helpers.h"

namespace
{

void prepare_clean_test_map()
{
    clear_map_without_vision();
    clear_vehicles();
    clear_avatar();
    map &here = get_map();
    get_player_character().setpos( here, tripoint_bub_ms( 40, 40, 0 ) );
}

vehicle &spawn_blank_subtile_vehicle( map &here, const tripoint_bub_ms &pos, const int grid_scale )
{
    vehicle *veh = here.add_vehicle( vproto_id( "none" ), pos, 0_degrees, 0,
                                     veh_spawn_status::UNDAMAGED );
    REQUIRE( veh != nullptr );
    veh->grid_scale = grid_scale;
    return *veh;
}

void install_and_sync( vehicle &veh, map &here, const point_rel_ms &mount, const std::string &id )
{
    REQUIRE( ccb::domains::vehicles::topology::install_part(
                 veh, here, tripoint_rel_ms( mount, 0 ), vpart_id( id ) ) >= 0 );
    ccb::domains::vehicles::topology::precalc_mounts(
        veh, 0, veh.face.dir(), point_rel_ms::zero );
    veh.rebuild_world_tile_parts();
}

void check_layer_and_paint_semantics()
{
    namespace rp = ccb::domains::vehicles::render_plan;

    const vpart_location_id loc_roof( "roof" );
    const vpart_location_id loc_center( "center" );
    const vpart_location_id loc_on_roof( "on_roof" );
    CHECK( loc_roof->z_order == 8 );
    CHECK( loc_roof->z_order > loc_center->z_order );
    CHECK( loc_roof->z_order < loc_on_roof->z_order );

    const vpart_id headlight_id( "headlight" );
    const vpart_id hood_id( "hood" );
    const vpart_id frame_id( "frame" );
    const vpart_id windshield_id( "windshield" );
    const vpart_id roof_id( "roof" );
    const vpart_id controls_id( "controls" );
    const vpart_id dashboard_id( "dashboard" );

    CHECK( headlight_id->is_illumination_part() );
    CHECK( headlight_id->suppresses_body_paint_tint() );
    CHECK( windshield_id->suppresses_body_paint_tint() );
    CHECK_FALSE( hood_id->suppresses_body_paint_tint() );
    CHECK_FALSE( roof_id->suppresses_body_paint_tint() );

    CHECK( rp::classify_part_layer( headlight_id.obj() ) == rp::render_layer::exterior_trim );
    CHECK( rp::classify_part_layer( hood_id.obj() ) == rp::render_layer::body_wall );
    CHECK( rp::classify_part_layer( frame_id.obj() ) == rp::render_layer::floor );
    CHECK( rp::classify_part_layer( windshield_id.obj() ) == rp::render_layer::glass );
    CHECK( rp::classify_part_layer( roof_id.obj() ) == rp::render_layer::roof_deck );
    CHECK( rp::classify_part_layer( controls_id.obj() ) == rp::render_layer::interior_high );
    CHECK( rp::classify_part_layer( dashboard_id.obj() ) == rp::render_layer::interior_high );

    CHECK( rp::physical_height_3d_for_layer( rp::render_layer::floor ) <
           rp::physical_height_3d_for_layer( rp::render_layer::body_wall ) );
    CHECK( rp::physical_height_3d_for_layer( rp::render_layer::body_wall ) <
           rp::physical_height_3d_for_layer( rp::render_layer::exterior_trim ) );
    CHECK( rp::physical_height_3d_for_layer( rp::render_layer::exterior_trim ) <
           rp::physical_height_3d_for_layer( rp::render_layer::roof_deck ) );
}

void verify_plan_item_order(
    const ccb::domains::vehicles::render_plan::vehicle_render_plan &plan )
{
    namespace rp = ccb::domains::vehicles::render_plan;
    for( std::size_t i = 1; i < plan.items.size(); ++i ) {
        const rp::render_part_item &a = plan.items[i - 1];
        const rp::render_part_item &b = plan.items[i];
        CHECK( a.mount_level <= b.mount_level );
        if( a.mount_level != b.mount_level ) {
            continue;
        }
        CHECK( static_cast<int>( a.layer ) <= static_cast<int>( b.layer ) );
        if( a.layer != b.layer || a.sub_priority != b.sub_priority ) {
            continue;
        }
        const int area_a = a.eff_sub_size.x * a.eff_sub_size.y;
        const int area_b = b.eff_sub_size.x * b.eff_sub_size.y;
        CHECK( area_a >= area_b );
        if( area_a == area_b ) {
            CHECK( std::abs( a.mount.y() ) <= std::abs( b.mount.y() ) );
        }
    }
}

void verify_render_plan_contract( vehicle &veh, map &here, const int hood_l )
{
    namespace rp = ccb::domains::vehicles::render_plan;
    const vpart_id headlight_id( "headlight" );
    const vpart_id hood_id( "hood" );
    const vpart_id windshield_id( "windshield" );

    const std::uint64_t rev_before = veh.render_revision;
    const auto plan1 = veh.get_render_plan();
    REQUIRE( plan1 != nullptr );
    CHECK( !plan1->floor_boxes.empty() );
    CHECK( !plan1->cabin_cutaway_boxes.empty() );
    verify_plan_item_order( *plan1 );

    int max_hood_pos = -1;
    int min_hl_pos = static_cast<int>( plan1->items.size() );
    for( int i = 0; i < static_cast<int>( plan1->items.size() ); ++i ) {
        if( plan1->items[i].id == hood_id ) {
            max_hood_pos = std::max( max_hood_pos, i );
        }
        if( plan1->items[i].id == headlight_id ) {
            min_hl_pos = std::min( min_hl_pos, i );
        }
        if( plan1->items[i].id == windshield_id ) {
            CHECK_FALSE( plan1->items[i].primary_tint.has_value() );
        }
    }
    CHECK( max_hood_pos >= 0 );
    CHECK( min_hl_pos > max_hood_pos );
    CHECK( veh.get_render_plan() == plan1 );

    veh.refresh();
    CHECK( veh.render_revision > rev_before );
    const auto plan2 = veh.get_render_plan();
    CHECK( plan2 != plan1 );
    CHECK( plan2->revision > plan1->revision );

    ccb::domains::vehicles::interaction::open_or_close( veh, here, hood_l, true );
    const auto plan3 = veh.get_render_plan();
    CHECK( plan3 != plan2 );
    CHECK( plan3->revision > plan2->revision );
    const auto open_hood_it = std::find_if( plan3->items.begin(), plan3->items.end(),
    [hood_l]( const rp::render_part_item & item ) {
        return item.part_index == hood_l;
    } );
    REQUIRE( open_hood_it != plan3->items.end() );
    CHECK( open_hood_it->is_open_door );
    CHECK( open_hood_it->bucket == rp::composite_bucket::dynamic_overlay );
}

void verify_part_displayed_and_emissive_contracts(
    vehicle &veh, map &here, const int roof_c, const int seat_idx, const int hl_l )
{
    namespace rp = ccb::domains::vehicles::render_plan;
    const tripoint_rel_ms origin( 0, 0, 0 );

    // Outside passenger view: roof displays when roof=true, never leaks into below_roof-only pass.
    CHECK( veh.part_displayed_at( origin, false, true, true ) == roof_c );
    CHECK( veh.part_displayed_at( origin, false, false, true ) == roof_c );
    CHECK( veh.part_displayed_at( origin, false, true, false ) == seat_idx );

    // Boarded passenger view: roof hides even when roof=true is requested.
    Character &you = get_player_character();
    here.board_vehicle_part( veh, seat_idx, &you );
    on_out_of_scope unboard( [&]() {
        if( veh.is_passenger( you ) ) {
            ccb::domains::maps::unboard_vehicle(
                here, vpart_reference( veh, seat_idx ), &you, false );
        }
    } );
    REQUIRE( veh.is_passenger( you ) );
    CHECK( veh.part_displayed_at( origin, false, true, true ) == seat_idx );
    CHECK( veh.part_displayed_at( origin, false, false, true ) == -1 );
    CHECK( veh.part_displayed_at( origin, false, true, false ) == seat_idx );
    ccb::domains::maps::unboard_vehicle( here, vpart_reference( veh, seat_idx ), &you, false );

    // Headlight toggle updates is_emissive_active and monotonically advances plan revision.
    veh.part( hl_l ).enabled = false;
    veh.refresh();
    const auto plan_off = veh.get_render_plan();
    const auto find_hl = [hl_l]( const rp::vehicle_render_plan & p ) {
        return std::find_if( p.items.begin(), p.items.end(),
        [hl_l]( const rp::render_part_item & it ) {
            return it.part_index == hl_l;
        } );
    };
    const auto hl_off = find_hl( *plan_off );
    REQUIRE( hl_off != plan_off->items.end() );
    CHECK_FALSE( hl_off->is_emissive_active );

    veh.part( hl_l ).enabled = true;
    veh.refresh();
    const auto plan_on = veh.get_render_plan();
    CHECK( plan_on->revision > plan_off->revision );
    const auto hl_on = find_hl( *plan_on );
    REQUIRE( hl_on != plan_on->items.end() );
    CHECK( hl_on->is_emissive_active );

    // Disabling VEHICLE_PART_COLOR strips tints from all render plan items.
    {
        const override_option no_paint( "VEHICLE_PART_COLOR", "false" );
        const auto plan_nocolor = veh.get_render_plan();
        CHECK( plan_nocolor->revision > plan_on->revision );
        for( const rp::render_part_item &it : plan_nocolor->items ) {
            CHECK_FALSE( it.primary_tint.has_value() );
            CHECK_FALSE( it.secondary_tint.has_value() );
        }
    }
}

void verify_multideck_box_isolation( map &here )
{
    namespace rp = ccb::domains::vehicles::render_plan;
    vehicle &deck_veh = spawn_blank_subtile_vehicle( here, tripoint_bub_ms( 55, 80, 0 ), 8 );
    REQUIRE( ccb::domains::vehicles::topology::install_part(
                 deck_veh, here, tripoint_rel_ms( 0, 0, 0 ), vpart_id( "frame" ) ) >= 0 );
    REQUIRE( ccb::domains::vehicles::topology::install_part(
                 deck_veh, here, tripoint_rel_ms( 0, 0, 0 ), vpart_id( "seat" ) ) >= 0 );
    REQUIRE( ccb::domains::vehicles::topology::install_part(
                 deck_veh, here, tripoint_rel_ms( 0, 0, 1 ), vpart_id( "frame" ) ) >= 0 );
    REQUIRE( ccb::domains::vehicles::topology::install_part(
                 deck_veh, here, tripoint_rel_ms( 6, 0, 1 ), vpart_id( "frame" ) ) >= 0 );
    REQUIRE( ccb::domains::vehicles::topology::install_part(
                 deck_veh, here, tripoint_rel_ms( 6, 0, 1 ), vpart_id( "roof" ) ) >= 0 );
    ccb::domains::vehicles::topology::precalc_mounts(
        deck_veh, 0, deck_veh.face.dir(), point_rel_ms::zero );
    deck_veh.rebuild_world_tile_parts();
    deck_veh.refresh();

    const auto plan = deck_veh.get_render_plan();
    REQUIRE( plan != nullptr );
    CHECK( plan->min_deck == 0 );
    CHECK( plan->max_deck == 1 );
    const auto has_box = []( const std::vector<rp::render_mount_box> &boxes,
                             const int lvl, const point_rel_ms &m ) {
        return std::any_of( boxes.begin(), boxes.end(),
        [lvl, &m]( const rp::render_mount_box & b ) {
            return b.mount_level == lvl && b.mount == m;
        } );
    };
    CHECK( has_box( plan->floor_boxes, 0, point_rel_ms( 0, 0 ) ) );
    CHECK( has_box( plan->floor_boxes, 1, point_rel_ms( 6, 0 ) ) );
    CHECK_FALSE( has_box( plan->floor_boxes, 0, point_rel_ms( 6, 0 ) ) );
    CHECK( has_box( plan->cabin_cutaway_boxes, 0, point_rel_ms( 0, 0 ) ) );
    CHECK_FALSE( has_box( plan->cabin_cutaway_boxes, 1, point_rel_ms( 0, 0 ) ) );
    CHECK( has_box( plan->cabin_cutaway_boxes, 1, point_rel_ms( 6, 0 ) ) );
    CHECK_FALSE( has_box( plan->cabin_cutaway_boxes, 0, point_rel_ms( 6, 0 ) ) );
}

} // namespace

TEST_CASE( "vehicle_sprite_redesign_orientation_and_variant_contracts",
           "[vehicle][subtile][render_plan]" )
{
    prepare_clean_test_map();
    map &here = get_map();

    // 1. variant_default must follow definition order (not lexicographical map::begin),
    //    and door_trunk default must not fall back to "front".
    const vpart_id door_trunk_id( "door_trunk" );
    REQUIRE( door_trunk_id.is_valid() );
    CHECK( door_trunk_id->variant_default != "front" );
    CHECK( door_trunk_id->variant_default.empty() );

    const vpart_id windshield_id( "windshield" );
    REQUIRE( windshield_id.is_valid() );
    CHECK( windshield_id->variant_default == "horizontal" );

    // 2. Motorcycle wheels (#front / #rear) must never be flipped sideways.
    vehicle *moto = here.add_vehicle( vproto_id( "motorcycle" ), tripoint_bub_ms( 50, 50, 0 ),
                                      0_degrees, 0, veh_spawn_status::UNDAMAGED );
    REQUIRE( moto != nullptr );
    int checked_moto_wheels = 0;
    for( const vehicle_part &vp : moto->parts ) {
        if( vp.removed || vp.is_fake || !vp.info().has_flag( VPFLAG_WHEEL ) ) {
            continue;
        }
        const point eff = moto->effective_sub_size( vp );
        CHECK( eff.x > eff.y );
        ++checked_moto_wheels;
    }
    CHECK( checked_moto_wheels >= 2 );

    // 3. Corner windshields on ambulance (windshield#wheel_left/right) and humvee
    //    (reinforced_windshield#nw/ne) must stay horizontal (2x6) and not be crushed.
    vehicle *amb = here.add_vehicle( vproto_id( "ambulance" ), tripoint_bub_ms( 65, 50, 0 ),
                                     0_degrees, 0, veh_spawn_status::UNDAMAGED );
    REQUIRE( amb != nullptr );
    int amb_corner_ws = 0;
    for( const vehicle_part &vp : amb->parts ) {
        if( !vp.removed && !vp.is_fake && vp.info().id == windshield_id &&
            ( vp.variant == "wheel_left" || vp.variant == "wheel_right" ) ) {
            CHECK( amb->effective_sub_size( vp ) == point( 2, 6 ) );
            ++amb_corner_ws;
        }
    }
    CHECK( amb_corner_ws == 2 );

    vehicle *humvee = here.add_vehicle( vproto_id( "humvee" ), tripoint_bub_ms( 80, 50, 0 ),
                                        0_degrees, 0, veh_spawn_status::UNDAMAGED );
    REQUIRE( humvee != nullptr );
    const vpart_id reinf_ws_id( "reinforced_windshield" );
    int humvee_corner_ws = 0;
    for( const vehicle_part &vp : humvee->parts ) {
        if( !vp.removed && !vp.is_fake && vp.info().id == reinf_ws_id &&
            ( vp.variant == "nw" || vp.variant == "ne" ) ) {
            CHECK( humvee->effective_sub_size( vp ) == point( 2, 6 ) );
            ++humvee_corner_ws;
        }
    }
    CHECK( humvee_corner_ws == 2 );

    // 4. Explicit side-window variants on schoolbus still orient longitudinally (6x2),
    //    and per-instance direction 90 deg overrides variant orientation.
    vehicle *bus = here.add_vehicle( vproto_id( "schoolbus" ), tripoint_bub_ms( 65, 70, 0 ),
                                     0_degrees, 0, veh_spawn_status::UNDAMAGED );
    REQUIRE( bus != nullptr );
    int bus_side_ws = 0;
    for( const vehicle_part &vp : bus->parts ) {
        if( !vp.removed && !vp.is_fake && vp.info().id == windshield_id &&
            ( vp.variant == "vertical_left" || vp.variant == "nw_edge" ) ) {
            CHECK( bus->effective_sub_size( vp ) == point( 6, 2 ) );
            ++bus_side_ws;
        }
    }
    CHECK( bus_side_ws >= 2 );

    vehicle &custom = spawn_blank_subtile_vehicle( here, tripoint_bub_ms( 45, 70, 0 ), 8 );
    install_and_sync( custom, here, point_rel_ms::zero, "frame" );
    const int ws_idx = ccb::domains::vehicles::topology::install_part(
                           custom, here, tripoint_rel_ms( 0, 0, 0 ), windshield_id );
    REQUIRE( ws_idx >= 0 );
    custom.part( ws_idx ).variant = "horizontal";
    CHECK( custom.effective_sub_size( custom.part( ws_idx ) ) == point( 2, 6 ) );
    custom.part( ws_idx ).direction = 90_degrees;
    CHECK( custom.effective_sub_size( custom.part( ws_idx ) ) == point( 6, 2 ) );
}

TEST_CASE( "vehicle_sprite_redesign_layers_roof_lights_paint_and_plan",
           "[vehicle][subtile][render_plan]" )
{
    namespace rp = ccb::domains::vehicles::render_plan;

    prepare_clean_test_map();
    check_layer_and_paint_semantics();

    map &here = get_map();
    const vpart_id headlight_id( "headlight" );
    const vpart_id hood_id( "hood" );
    const vpart_id frame_id( "frame" );
    const vpart_id windshield_id( "windshield" );
    const vpart_id roof_id( "roof" );

    vehicle &veh = spawn_blank_subtile_vehicle( here, tripoint_bub_ms( 60, 60, 0 ), 8 );
    install_and_sync( veh, here, point_rel_ms( 0, 0 ), "frame" );
    install_and_sync( veh, here, point_rel_ms( 0, 6 ), "frame" );
    install_and_sync( veh, here, point_rel_ms( 6, 0 ), "frame" );
    install_and_sync( veh, here, point_rel_ms( 12, 0 ), "frame" );
    install_and_sync( veh, here, point_rel_ms( 12, -6 ), "frame" );
    install_and_sync( veh, here, point_rel_ms( 12, 6 ), "frame" );

    const int roof_c = ccb::domains::vehicles::topology::install_part(
                           veh, here, tripoint_rel_ms( 0, 0, 0 ), roof_id );
    const int roof_r = ccb::domains::vehicles::topology::install_part(
                           veh, here, tripoint_rel_ms( 0, 6, 0 ), roof_id );
    const int seat_idx = ccb::domains::vehicles::topology::install_part(
                             veh, here, tripoint_rel_ms( 0, 0, 0 ), vpart_id( "seat" ) );
    const int hood_l = ccb::domains::vehicles::topology::install_part(
                           veh, here, tripoint_rel_ms( 12, -6, 0 ), hood_id );
    const int hood_r = ccb::domains::vehicles::topology::install_part(
                           veh, here, tripoint_rel_ms( 12, 6, 0 ), hood_id );
    const int hl_l = ccb::domains::vehicles::topology::install_part(
                         veh, here, tripoint_rel_ms( 12, -6, 0 ), headlight_id );
    const int hl_r = ccb::domains::vehicles::topology::install_part(
                         veh, here, tripoint_rel_ms( 12, 6, 0 ), headlight_id );
    const int ws_idx = ccb::domains::vehicles::topology::install_part(
                           veh, here, tripoint_rel_ms( 0, 6, 0 ), windshield_id );
    REQUIRE( roof_c >= 0 );
    REQUIRE( roof_r >= 0 );
    REQUIRE( seat_idx >= 0 );
    REQUIRE( hood_l >= 0 );
    REQUIRE( hood_r >= 0 );
    REQUIRE( hl_l >= 0 );
    REQUIRE( hl_r >= 0 );
    REQUIRE( ws_idx >= 0 );

    veh.part( ws_idx ).set_color( RGBColor( 200, 30, 30, 255 ), RGBColor( 200, 30, 30, 255 ) );
    veh.part( hood_l ).set_color( RGBColor( 200, 30, 30, 255 ), RGBColor( 200, 30, 30, 255 ) );
    ccb::domains::vehicles::topology::precalc_mounts(
        veh, 0, veh.face.dir(), point_rel_ms::zero );
    veh.rebuild_world_tile_parts();
    veh.refresh();

    const tripoint_rel_ms roof_tile = veh.part( roof_c ).precalc[0];
    const std::vector<vehicle_part_sprite> with_roof = veh.get_subtile_sprites( roof_tile, true );
    const std::vector<vehicle_part_sprite> without_roof =
        veh.get_subtile_sprites( roof_tile, false );
    const auto roof_it = std::find_if( with_roof.begin(), with_roof.end(),
    [&]( const vehicle_part_sprite & s ) {
        return s.id == roof_id;
    } );
    REQUIRE( roof_it != with_roof.end() );
    CHECK( roof_it->is_roof );
    CHECK( ( roof_it->roof_neighbor_mask & rp::roof_mask_right ) != 0 );
    CHECK( std::none_of( without_roof.begin(), without_roof.end(),
    [&]( const vehicle_part_sprite & s ) {
        return s.id == roof_id;
    } ) );

    const tripoint_rel_ms ws_tile = veh.part( ws_idx ).precalc[0];
    const std::vector<vehicle_part_sprite> ws_sprites = veh.get_subtile_sprites( ws_tile, true );
    const auto ws_sprite_it = std::find_if( ws_sprites.begin(), ws_sprites.end(),
    [&]( const vehicle_part_sprite & s ) {
        return s.id == windshield_id;
    } );
    REQUIRE( ws_sprite_it != ws_sprites.end() );
    CHECK_FALSE( ws_sprite_it->tint.has_value() );

    const tripoint_rel_ms hl_tile = veh.part( hl_l ).precalc[0];
    const std::vector<vehicle_part_sprite> hl_sprites = veh.get_subtile_sprites( hl_tile, true );
    const auto find_id = [&]( const vpart_id & target ) {
        return std::find_if( hl_sprites.begin(), hl_sprites.end(),
        [&]( const vehicle_part_sprite & s ) {
            return s.id == target;
        } );
    };
    const auto hl_it = find_id( headlight_id );
    const auto hood_it = find_id( hood_id );
    const auto frame_it = find_id( frame_id );
    REQUIRE( hl_it != hl_sprites.end() );
    REQUIRE( hood_it != hl_sprites.end() );
    REQUIRE( frame_it != hl_sprites.end() );
    CHECK( hl_it->render_layer_z > hood_it->render_layer_z );
    CHECK( hood_it->render_layer_z > frame_it->render_layer_z );
    CHECK( hl_it->z_order > hood_it->z_order );
    CHECK( hl_it->is_point_accessory );
    CHECK( hl_it->scale_x >= Approx( 0.375f ) );
    CHECK( hl_it->scale_y >= Approx( 0.375f ) );

    verify_render_plan_contract( veh, here, hood_l );
    verify_part_displayed_and_emissive_contracts( veh, here, roof_c, seat_idx, hl_l );
    verify_multideck_box_isolation( here );
}
