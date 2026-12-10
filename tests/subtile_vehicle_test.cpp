#include <algorithm>
#include <cmath>
#include <cstdint>
#include <string>

#include "cata_catch.h"
#include "domains/character/character.h"
#include "item.h"
#include "domains/map/map.h"
#include "domains/map/map_helpers.h"
#include "domains/map/map_vehicle_ops.h"
#include "domains/map/point.h"
#include "domains/systems/calendar.h"
#include "domains/systems/coordinates.h"
#include "domains/systems/enums.h"
#include "domains/systems/type_id.h"
#include "domains/systems/units.h"
#include "domains/vehicles/veh_prototype.h"
#include "domains/vehicles/veh_type.h"
#include "domains/vehicles/veh_type_powertrain.h"
#include "domains/vehicles/vehicle.h"
#include "domains/vehicles/vehicle_drivetrain.h"
#include "domains/vehicles/vehicle_interaction_ops.h"
#include "domains/vehicles/vehicle_subtile.h"
#include "domains/vehicles/vehicle_topology_ops.h"
#include "legacy_frontends/legacy_world_globals.h"
#include "player_helpers.h"

namespace
{

vehicle &spawn_blank_subtile_vehicle( map &here, const tripoint_bub_ms &pos, int grid_scale = 8 )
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
    ccb::domains::vehicles::topology::precalc_mounts( veh, 0, veh.face.dir(), point_rel_ms::zero );
    veh.rebuild_world_tile_parts();
}

vehicle &build_road_chassis( map &here, const tripoint_bub_ms &pos, const std::string &engine_id,
                             const std::string &transmission_id, const std::string &tire_id )
{
    vehicle &veh = spawn_blank_subtile_vehicle( here, pos, 8 );
    const vpart_id frame_id( "frame" );
    const vpart_id hub_id( "wheel_mount_medium" );
    const vpart_id steer_hub_id( "wheel_mount_medium_steerable" );
    const vpart_id wheel_id( tire_id );

    REQUIRE( ccb::domains::vehicles::topology::install_part( veh, here, point_rel_ms::zero, frame_id ) >= 0 );
    REQUIRE( ccb::domains::vehicles::topology::install_part( veh, here, point_rel_ms( 6, 0 ), frame_id ) >= 0 );
    REQUIRE( ccb::domains::vehicles::topology::install_part( veh, here, point_rel_ms( -6, 0 ), frame_id ) >= 0 );
    REQUIRE( ccb::domains::vehicles::topology::install_part( veh, here, point_rel_ms( 6, -4 ), frame_id ) >= 0 );
    REQUIRE( ccb::domains::vehicles::topology::install_part( veh, here, point_rel_ms( 6, 4 ), frame_id ) >= 0 );
    REQUIRE( ccb::domains::vehicles::topology::install_part( veh, here, point_rel_ms( -6, -4 ), frame_id ) >= 0 );
    REQUIRE( ccb::domains::vehicles::topology::install_part( veh, here, point_rel_ms( -6, 4 ), frame_id ) >= 0 );

    REQUIRE( ccb::domains::vehicles::topology::install_part( veh, here, point_rel_ms::zero, vpart_id( "seat" ) ) >= 0 );
    REQUIRE( ccb::domains::vehicles::topology::install_part( veh, here, point_rel_ms::zero, vpart_id( "controls" ) ) >= 0 );
    REQUIRE( ccb::domains::vehicles::topology::install_part( veh, here, point_rel_ms( 6, 0 ), vpart_id( engine_id ) ) >= 0 );
    if( !transmission_id.empty() ) {
        REQUIRE( ccb::domains::vehicles::topology::install_part(
                     veh, here, point_rel_ms( 6, 0 ), vpart_id( transmission_id ) ) >= 0 );
    }
    REQUIRE( ccb::domains::vehicles::topology::install_part( veh, here, point_rel_ms( 6, -4 ), steer_hub_id ) >= 0 );
    REQUIRE( ccb::domains::vehicles::topology::install_part( veh, here, point_rel_ms( 6, -4 ), wheel_id ) >= 0 );
    REQUIRE( ccb::domains::vehicles::topology::install_part( veh, here, point_rel_ms( 6, 4 ), steer_hub_id ) >= 0 );
    REQUIRE( ccb::domains::vehicles::topology::install_part( veh, here, point_rel_ms( 6, 4 ), wheel_id ) >= 0 );
    REQUIRE( ccb::domains::vehicles::topology::install_part( veh, here, point_rel_ms( -6, -4 ), hub_id ) >= 0 );
    REQUIRE( ccb::domains::vehicles::topology::install_part( veh, here, point_rel_ms( -6, -4 ), wheel_id ) >= 0 );
    REQUIRE( ccb::domains::vehicles::topology::install_part( veh, here, point_rel_ms( -6, 4 ), hub_id ) >= 0 );
    REQUIRE( ccb::domains::vehicles::topology::install_part( veh, here, point_rel_ms( -6, 4 ), wheel_id ) >= 0 );
    ccb::domains::vehicles::topology::precalc_mounts( veh, 0, veh.face.dir(), point_rel_ms::zero );
    veh.refresh();
    return veh;
}

void prepare_clean_test_map()
{
    clear_map_without_vision();
    clear_vehicles();
    clear_avatar();
    map &here = get_map();
    get_player_character().setpos( here, tripoint_bub_ms( 40, 40, 0 ) );
}

} // namespace

TEST_CASE( "subtile_vehicle_prototypes_and_geometry_bounds", "[vehicle][subtile]" )
{
    prepare_clean_test_map();
    map &here = get_map();

    const vproto_id car_proto( "car" );
    const vproto_id police_proto( "policecar" );
    const vproto_id police_old_proto( "policecar_old" );
    REQUIRE( car_proto.is_valid() );
    REQUIRE( police_proto.is_valid() );
    REQUIRE( police_old_proto.is_valid() );
    CHECK( car_proto->grid_scale == 8 );
    CHECK( car_proto->target_curb_mass > 0_gram );
    CHECK( police_old_proto->grid_scale == 8 );
    CHECK( police_old_proto->drive_layout == "RWD" );
    CHECK( police_old_proto->front_tire == "wheel_235_55r17_all_season" );
    CHECK( std::any_of( police_proto->parts.begin(), police_proto->parts.end(),
    []( const vehicle_prototype::part_def & part ) {
        return part.part == vpart_id( "transmission_us_at4" );
    } ) );
    CHECK( std::none_of( police_proto->parts.begin(), police_proto->parts.end(),
    []( const vehicle_prototype::part_def & part ) {
        return part.part == vpart_id( "transmission_us_at6" );
    } ) );

    vehicle &a = spawn_blank_subtile_vehicle( here, tripoint_bub_ms( 60, 60, 0 ), 8 );
    install_and_sync( a, here, point_rel_ms::zero, "frame" );
    install_and_sync( a, here, point_rel_ms( 6, 0 ), "frame" );
    CHECK( a.is_subtile() );
    CHECK( a.metric_length() > 1.0 );
    CHECK( a.metric_width() > 0.5 );

    const ccb::domains::vehicles::subtile::part_subtile_box box =
        ccb::domains::vehicles::subtile::local_part_box( a, a.part( 1 ) );
    CHECK( ( box.min_x + box.max_x ) * 0.5 == Approx( 6.0 / 8.0 ) );
    CHECK( ( box.max_x - box.min_x ) * 0.5 > 0.0 );
    CHECK( a.subtile_overlaps_point( a.pos_abs() + tripoint_rel_ms( 1, 0, 0 ),
                                     tripoint_rel_ms( 1, 0, 0 ), 1 ) );

    vehicle &b = spawn_blank_subtile_vehicle( here, tripoint_bub_ms( 64, 60, 0 ), 8 );
    install_and_sync( b, here, point_rel_ms::zero, "frame" );
    CHECK_FALSE( a.subtile_overlaps_vehicle( b, tripoint_rel_ms::zero, here ) );
}

TEST_CASE( "subtile_drivetrain_transmission_and_tire_contracts", "[vehicle][drivetrain][powertrain]" )
{
    prepare_clean_test_map();
    map &here = get_map();
    Character &driver = get_player_character();

    const vpart_id road_tire( "wheel_235_55r17_all_season" );
    const vpart_id slick_tire( "wheel_245_40r18_slick" );
    REQUIRE( road_tire->wheel_info );
    REQUIRE( road_tire->wheel_info->tire );
    REQUIRE( slick_tire->wheel_info );
    REQUIRE( slick_tire->wheel_info->tire );
    CHECK( road_tire->wheel_info->tire->is_valid() );
    CHECK( road_tire->wheel_info->tire->diameter_m() > 0.55 );
    CHECK( slick_tire->wheel_info->tire->dry_grip > slick_tire->wheel_info->tire->wet_grip );

    const vpart_id mt5( "transmission_jp_mt5" );
    const vpart_id at4( "transmission_us_at4" );
    REQUIRE( mt5->transmission_info );
    REQUIRE( at4->transmission_info );
    CHECK( mt5->transmission_info->parsed_type() == transmission_type::manual );
    CHECK( mt5->transmission_info->ratios.size() == 5 );
    CHECK( at4->transmission_info->parsed_type() == transmission_type::automatic );
    CHECK( at4->transmission_info->ratios.size() == 4 );

    vehicle &car = build_road_chassis( here, tripoint_bub_ms( 55, 55, 0 ), "engine_v6",
                                       "transmission_jp_mt5", "wheel_235_55r17_all_season" );
    REQUIRE( car.uses_road_transmission() );
    REQUIRE( car.is_manual_transmission() );
    CHECK_FALSE( car.shift_transmission( driver, 1 ) );

    car.configure_driveline( here, "AWD", "longitudinal", "floor" );
    CHECK( car.drive_layout() == "AWD" );
    CHECK( car.has_part( "DRIVE_DIFFERENTIAL" ) );
    CHECK( car.has_part( "DRIVE_SHAFT" ) );
    CHECK( car.has_part( "TRANSFER_CASE" ) );
    CHECK( car.has_part( "GEAR_SELECTOR" ) );
    CHECK( car.driveline_efficiency() < 1.0 );
    CHECK( ccb::domains::vehicles::drivetrain::compute_driveline_efficiency( car ) ==
           Approx( car.driveline_efficiency() ) );

    CHECK( car.transmission_gear == 1 );
    CHECK( car.shift_transmission( driver, 1 ) );
    CHECK( car.transmission_gear == 2 );
    CHECK( car.shift_transmission( driver, -1 ) );
    CHECK( car.transmission_gear == 1 );

    car.configure_exhaust( here );
    CHECK( car.has_part( "EXHAUST_PIPE" ) );
    CHECK_FALSE( car.mufflers.empty() );

    vehicle &ev = build_road_chassis( here, tripoint_bub_ms( 70, 55, 0 ), "engine_electric",
                                      "", "wheel_245_40r18_slick" );
    ev.configure_driveline( here, "FWD", "transverse", "column" );
    CHECK( ev.drive_layout() == "FWD" );
    ev.configure_exhaust( here );
    CHECK_FALSE( ev.has_part( "EXHAUST_PIPE" ) );
    CHECK( ev.mufflers.empty() );
}

TEST_CASE( "subtile_ballast_aerodynamic_drag_and_hardness", "[vehicle][armor][subtile]" )
{
    prepare_clean_test_map();
    map &here = get_map();

    vehicle &veh = spawn_blank_subtile_vehicle( here, tripoint_bub_ms( 60, 60, 0 ), 8 );
    const int front_frame = ccb::domains::vehicles::topology::install_part(
                                veh, here, point_rel_ms::zero, vpart_id( "frame" ) );
    const int rear_frame = ccb::domains::vehicles::topology::install_part(
                               veh, here, point_rel_ms( -6, 0 ), vpart_id( "frame" ) );
    const int fwd_frame = ccb::domains::vehicles::topology::install_part(
                              veh, here, point_rel_ms( 6, 0 ), vpart_id( "frame" ) );
    REQUIRE( front_frame >= 0 );
    REQUIRE( rear_frame >= 0 );
    REQUIRE( fwd_frame >= 0 );
    ccb::domains::vehicles::topology::precalc_mounts( veh, 0, veh.face.dir(), point_rel_ms::zero );
    veh.refresh();

    veh.init_chassis_ballast( 1500_kilogram );
    const units::mass full_ballast = veh.current_chassis_ballast();
    CHECK( full_ballast > 1000_kilogram );

    const int base_hardness = veh.effective_part_hardness( front_frame );
    REQUIRE( base_hardness > 1 );
    REQUIRE( ccb::domains::vehicles::topology::install_part(
                 veh, here, point_rel_ms::zero, vpart_id( "rebar_plate" ) ) >= 0 );
    CHECK( veh.effective_part_hardness( front_frame ) >= base_hardness );

    const double bare_cd = veh.aerodynamic_cd();
    REQUIRE( ccb::domains::vehicles::topology::install_part(
                 veh, here, point_rel_ms::zero, vpart_id( "halfboard" ) ) >= 0 );
    REQUIRE( ccb::domains::vehicles::topology::install_part(
                 veh, here, point_rel_ms( 6, 0 ), vpart_id( "windshield" ) ) >= 0 );
    const int door_idx = ccb::domains::vehicles::topology::install_part(
                             veh, here, point_rel_ms( -6, 0 ), vpart_id( "door" ) );
    REQUIRE( door_idx >= 0 );
    veh.refresh();

    const double closed_cd = veh.aerodynamic_cd();
    CHECK( closed_cd < bare_cd );

    ccb::domains::vehicles::interaction::open_or_close( veh, here, door_idx, true );
    CHECK( veh.part( door_idx ).open );
    CHECK( veh.aerodynamic_cd() > closed_cd );

    veh.mod_hp( veh.part( front_frame ), -veh.part( front_frame ).hp() );
    CHECK( veh.effective_part_hardness( front_frame ) >= 1 );

    ccb::domains::vehicles::topology::remove_part( veh, veh.part( rear_frame ) );
    REQUIRE( veh.part( rear_frame ).removed );
    ccb::domains::vehicles::topology::do_remove_part_actual( veh, &here );
    CHECK( veh.current_chassis_ballast() < full_ballast );
}

TEST_CASE( "vehicle_electronic_locks_hood_isolation_and_glazing", "[vehicle][security]" )
{
    prepare_clean_test_map();
    map &here = get_map();
    Character &you = get_player_character();

    const vpart_id hood_id( "hood" );
    const vpart_id trunk_glass_id( "door_trunk_glass" );
    CHECK( hood_id->has_flag( "ENGINE_HOOD" ) );
    CHECK( hood_id->has_flag( "OPENABLE" ) );
    CHECK( trunk_glass_id->has_flag( "WINDOW" ) );
    CHECK( trunk_glass_id->has_flag( "WINDSHIELD" ) );

    vehicle &veh = spawn_blank_subtile_vehicle( here, tripoint_bub_ms( 60, 60, 0 ), 8 );
    REQUIRE( ccb::domains::vehicles::topology::install_part(
                 veh, here, point_rel_ms::zero, vpart_id( "frame" ) ) >= 0 );
    REQUIRE( ccb::domains::vehicles::topology::install_part(
                 veh, here, point_rel_ms( 6, 0 ), vpart_id( "frame" ) ) >= 0 );
    REQUIRE( ccb::domains::vehicles::topology::install_part(
                 veh, here, point_rel_ms( 12, 0 ), vpart_id( "frame" ) ) >= 0 );
    const int door_idx = ccb::domains::vehicles::topology::install_part(
                             veh, here, point_rel_ms::zero, vpart_id( "door" ) );
    REQUIRE( door_idx >= 0 );
    REQUIRE( ccb::domains::vehicles::topology::install_part(
                 veh, here, point_rel_ms::zero, vpart_id( "door_elock" ) ) >= 0 );
    const int glass_idx = ccb::domains::vehicles::topology::install_part(
                              veh, here, point_rel_ms( 6, 0 ), vpart_id( "windshield" ) );
    const int hood_idx = ccb::domains::vehicles::topology::install_part(
                             veh, here, point_rel_ms( 12, 0 ), hood_id );
    REQUIRE( glass_idx >= 0 );
    REQUIRE( hood_idx >= 0 );
    ccb::domains::vehicles::topology::precalc_mounts( veh, 0, veh.face.dir(), point_rel_ms::zero );
    veh.refresh();

    veh.mod_hp( veh.part( glass_idx ), -veh.part( glass_idx ).hp() );
    CHECK_FALSE( veh.has_broken_window_for_part( hood_idx ) );

    veh.assign_electronic_key_id();
    REQUIRE( veh.lock_key_id != 0 );
    CHECK( veh.part_has_electronic_lock( door_idx ) );

    veh.lock_all_closed();
    CHECK( veh.part( door_idx ).locked );
    const tripoint_bub_ms door_pos = veh.bub_part_pos( here, door_idx );
    CHECK( veh.has_locked_electronic_part_at( here, door_pos ) );
    CHECK( veh.is_part_locked_or_covered( door_idx, &you ) );

    you.wear_item( item( itype_id( "backpack" ) ), false );
    item wrong_key( itype_id( "car_key_fob" ), calendar::start_of_cataclysm_for( here.world() ) );
    wrong_key.set_var( "vehicle_lock_id", "999999999" );
    you.i_add( wrong_key );
    CHECK_FALSE( veh.try_unlock_with_key( you, &door_pos ) );
    CHECK( veh.part( door_idx ).locked );

    item paired_key( itype_id( "car_key_fob" ), calendar::start_of_cataclysm_for( here.world() ) );
    paired_key.set_var( "vehicle_lock_id", std::to_string( veh.lock_key_id ) );
    you.i_add( paired_key );
    CHECK( veh.try_unlock_with_key( you, &door_pos ) );
    CHECK_FALSE( veh.part( door_idx ).locked );
}
