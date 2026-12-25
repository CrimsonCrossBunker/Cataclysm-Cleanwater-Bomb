#include "mp_inventory_test_helpers.h"

using namespace mp_inventory_test;


TEST_CASE( "remote_cbm_control_and_deactivation_belong_to_operator", "[mp_bionic_remote]" )
{
    vehicle_control_fixture fixture;
    npc &who = fixture.remote();
    bind_feedback_player( who, 'a', 701 );
    const bionic_id id( "bio_remote" );
    const unsigned int uid = prepare_targeted_bionic( who, id );
    vehicle &target = radio_vehicle( who );
    target.engine_on = true;
    const auto power = who.get_power_level();
    const auto host_power = get_avatar().get_power_level();
    const auto request = bionic_radio_request( fixture, who, uid, "control", target.uid().get_value() );
    fixture.run( who, request );
    CHECK_FALSE( who.mind().activity );
    CHECK( ccb::domains::character::has_active_bionic( who,  id ) );
    CHECK( resolve_remote_vehicle( who, get_map() ) == &target );
    CHECK( who.get_power_level() == power - 1_kJ );
    CHECK_FALSE( who.get_wielded_item() );
    CHECK_FALSE( ccb::domains::character::has_active_item( who,  itype_id( "remotevehcontrol" ) ) );
    CHECK_FALSE( resolve_remote_vehicle( get_avatar(), get_map() ) );
    CHECK( get_avatar().get_power_level() == host_power );
    const auto rng = rng_get_engine();
    fixture.run( who, request );
    CHECK( who.get_power_level() == power - 1_kJ );
    CHECK( rng_get_engine() == rng );
    fixture.run( who, bionic_switch_request( fixture, who, uid, id, false ) );
    CHECK_FALSE( ccb::domains::character::has_active_bionic( who,  id ) );
    CHECK_FALSE( resolve_remote_vehicle( who, get_map() ) );
    CHECK( who.get_power_level() == power - 1_kJ );
    CHECK( target.engine_on );
}


TEST_CASE( "remote_cbm_security_saves_owner_roll_and_bills_only_success", "[mp_bionic_remote]" )
{
    vehicle_control_fixture fixture;
    npc &who = fixture.remote();
    bind_feedback_player( who, 'a', 701 );
    const bionic_id id( "bio_remote" );
    const unsigned int uid = prepare_targeted_bionic( who, id );
    vehicle &target = radio_vehicle( who );
    target.engine_on = true;
    item facade( itype_id( "remotevehcontrol" ), calendar::turn_zero );
    facade.set_flag( flag_USES_BIONIC_POWER );
    facade.charges = 200;
    arrange_security_prompt( who, facade, target );
    who.set_moves( 1000 );
    const auto power = who.get_power_level();
    const auto request = bionic_radio_request( fixture, who, uid, "control", target.uid().get_value() );
    fixture.run( who, request );
    auto *actor = dynamic_cast<remote_vehicle_activity_actor *>( who.mind().activity.actor.get() );
    REQUIRE( actor );
    REQUIRE( actor->uses_bionic() );
    REQUIRE( actor->waiting_for_security() );
    CHECK( who.get_power_level() == power );
    CHECK_FALSE( ccb::domains::character::has_active_bionic( who,  id ) );
    const auto scanned = rng_get_engine();
    fixture.run( who, request );
    CHECK( rng_get_engine() == scanned );
    save_reload_activity( who );
    CHECK( rng_get_engine() == scanned );
    const bool consent = GENERATE( false, true );
    const auto answer = fixture.request( who, "choose", [&]( JsonOut & out ) {
        out.member( "remote_security", consent );
    } );
    fixture.run( who, answer );
    CHECK_FALSE( who.mind().activity );
    CHECK( ccb::domains::character::has_active_bionic( who,  id ) == consent );
    CHECK( who.get_power_level() == power - ( consent ? 1_kJ : 0_kJ ) );
    CHECK( target.is_locked == !consent );
    CHECK( ( resolve_remote_vehicle( who, get_map() ) == &target ) == consent );
    CHECK( who.get_moves() < 1000 );
    const auto settled = rng_get_engine();
    const int moves = who.get_moves();
    fixture.run( who, answer );
    CHECK( rng_get_engine() == settled );
    CHECK( who.get_moves() == moves );
    CHECK( who.get_power_level() == power - ( consent ? 1_kJ : 0_kJ ) );
}


TEST_CASE( "remote_cbm_one_action_keeps_installed_identity_through_engine_start",
           "[mp_bionic_remote]" )
{
    vehicle_control_fixture fixture;
    npc &who = fixture.remote();
    bind_feedback_player( who, 'a', 701 );
    const unsigned int uid = prepare_targeted_bionic( who, bionic_id( "bio_remote" ) );
    vehicle &target = radio_vehicle( who, false );
    const auto power = who.get_power_level();
    const auto reply = fixture.run( who, bionic_radio_request( fixture, who, uid, "action",
        target.uid().get_value() ) );
    auto *actor = dynamic_cast<remote_vehicle_activity_actor *>( who.mind().activity.actor.get() );
    REQUIRE( actor );
    REQUIRE( actor->waiting_for_action() );
    JsonObject response = json_loader::from_string( reply ).get_object();
    response.allow_omitted_members();
    CHECK( response.has_object( "remote_controller_preview" ) );
    CHECK_FALSE( response.has_member( "remote_controller" ) );
    CHECK( who.get_power_level() == power );
    SECTION( "cancel after access costs once" ) {
        const auto cancel = fixture.request( who, "cancel" );
        fixture.run( who, cancel );
        CHECK_FALSE( who.mind().activity );
        CHECK( who.get_power_level() == power - 1_kJ );
        fixture.run( who, cancel );
        CHECK( who.get_power_level() == power - 1_kJ );
    }
    SECTION( "engine startup owns the CBM identity rather than a temporary item" ) {
        vehicle_control_selection choice;
        choice.vehicle_id = target.uid().get_value();
        choice.position = target.get_avail_parts( "CTRL_ELECTRONIC" ).begin()->pos_abs();
        choice.action = "start";
        fixture.run( who, fixture.request( who, "choose", [&]( JsonOut & out ) {
            out.member( "vehicle_control", choice );
        } ) );
        REQUIRE( who.mind().activity.id() == activity_id( "ACT_START_ENGINES" ) );
        CHECK( who.get_power_level() == power - 1_kJ );
        CHECK_FALSE( who.body_state().controlling_vehicle );
        CHECK_FALSE( ccb::domains::character::has_active_bionic( who,  bionic_id( "bio_remote" ) ) );
        save_reload_activity( who );
        const bool shorted = GENERATE( false, true );
        if( shorted ) {
            ( *who.find_bionic_by_uid( uid ) )->incapacitated_time = 1_minutes;
        }
        who.set_moves( who.mind().activity.moves_left );
        fixture.run( who, fixture.request( who, "step" ) );
        CHECK_FALSE( who.mind().activity );
        CHECK( target.engine_on == !shorted );
        CHECK( who.get_power_level() == power - 1_kJ );
        CHECK_FALSE( resolve_remote_vehicle( who, get_map() ) );
    }
}


TEST_CASE( "remote_cbm_radio_signals_spend_only_operators_time_and_power", "[mp_bionic_remote]" )
{
    vehicle_control_fixture fixture;
    npc &who = fixture.remote();
    const unsigned int uid = prepare_targeted_bionic( who, bionic_id( "bio_remote" ) );
    who.set_moves( 1000 );
    const auto power = who.get_power_level();
    const auto host_power = get_avatar().get_power_level();
    const int host_moves = get_avatar().get_moves();
    const int button = GENERATE( 1, 2, 3, 4 );
    const auto request = fixture.request( who, "start", [&]( JsonOut & out ) {
        out.member( "kind", "bionic_activation" );
        out.member( "bionic_uid", uid );
        out.member( "bionic_type", "bio_remote" );
        out.member( "radio", button );
    } );
    fixture.run( who, request );
    CHECK( who.get_power_level() == power - ( button < 4 ? 1_kJ : 0_kJ ) );
    CHECK( who.get_moves() == ( button < 4 ? 800 : 1000 ) );
    CHECK_FALSE( ccb::domains::character::has_active_bionic( who,  bionic_id( "bio_remote" ) ) );
    CHECK( get_avatar().get_power_level() == host_power );
    CHECK( get_avatar().get_moves() == host_moves );
    const auto rng = rng_get_engine();
    fixture.run( who, request );
    CHECK( rng_get_engine() == rng );
    CHECK( who.get_power_level() == power - ( button < 4 ? 1_kJ : 0_kJ ) );
}


TEST_CASE( "radio_car_moves_only_for_its_operator_and_retains_identity", "[mp_radio_car]" )
{
    vehicle_control_fixture fixture;
    map &here = get_map();
    npc &who = fixture.remote();
    who.setpos( here, tripoint_bub_ms( 50, 50, 0 ) );
    get_avatar().setpos( here, tripoint_bub_ms( 30, 30, 0 ) );
    item_location controller = toy_radio_controller( who );
    const tripoint_bub_ms origin( 52, 50, 0 );
    const item_location car = toy_car( here, origin );
    const int64_t uid = car->uid().get_value();
    REQUIRE( ccb::domains::items::magazine_current( *( car ) ) );
    const int battery_ammo = ccb::domains::items::magazine_current( *( car ) )->ammo_remaining();
    const int64_t battery_uid = ccb::domains::items::magazine_current( *( car ) )->uid().get_value();
    const auto actor_position = who.pos_abs();
    const auto host_position = get_avatar().pos_abs();
    const int host_moves = get_avatar().get_moves();
    const auto start = toy_radio_request( fixture, who, 0 );
    fixture.run( who, start );
    REQUIRE( has_radio_car_control( who, here ) );
    REQUIRE( controller->active );
    const int ammo = controller->ammo_remaining();
    fixture.run( who, start );
    CHECK( controller->ammo_remaining() == ammo );
    const auto binding = read_radio_car_binding( who, here );
    REQUIRE( binding );
    CHECK( binding->car == uid );
    CHECK( binding->position == here.get_abs( origin ) );
    const int moves = who.get_moves();
    const auto drive = toy_drive_request( fixture, who, *binding, point_rel_ms( 1, 0 ) );
    fixture.run( who, drive );
    const auto moved = read_radio_car_binding( who, here );
    REQUIRE( moved );
    CHECK( moved->car == uid );
    CHECK( moved->position == here.get_abs( origin + point_rel_ms( 1, 0 ) ) );
    CHECK( here.i_at( origin ).empty() );
    REQUIRE( here.i_at( origin + point_rel_ms( 1, 0 ) ).size() == 1 );
    const item &remaining = here.i_at( origin + point_rel_ms( 1, 0 ) ).only_item();
    CHECK( remaining.uid().get_value() == uid );
    CHECK( remaining.active );
    REQUIRE( ccb::domains::items::magazine_current( remaining ) );
    CHECK( ccb::domains::items::magazine_current( remaining )->ammo_remaining() == battery_ammo );
    CHECK( ccb::domains::items::magazine_current( remaining )->uid().get_value() == battery_uid );
    CHECK( who.get_moves() == moves - 50 );
    CHECK( who.pos_abs() == actor_position );
    CHECK( get_avatar().pos_abs() == host_position );
    CHECK( get_avatar().get_moves() == host_moves );
    const auto rng = rng_get_engine();
    fixture.run( who, drive );
    CHECK( who.get_moves() == moves - 50 );
    CHECK( rng_get_engine() == rng );
    fixture.run( who, toy_radio_request( fixture, who, 0 ) );
    CHECK_FALSE( has_radio_car_binding( who ) );
    CHECK_FALSE( controller->active );
}


TEST_CASE( "radio_car_rejects_stale_targets_collisions_and_invalid_directions", "[mp_radio_car]" )
{
    vehicle_control_fixture fixture;
    map &here = get_map();
    npc &who = fixture.remote();
    toy_radio_controller( who );
    const tripoint_bub_ms origin = who.pos_bub() + point_rel_ms( 2, 0 );
    item_location car = toy_car( here, origin );
    fixture.run( who, toy_radio_request( fixture, who, 0 ) );
    const auto binding = read_radio_car_binding( who, here );
    REQUIRE( binding );
    point_rel_ms direction( 1, 0 );
    SECTION( "replacement at the same tile is not the connected car" ) {
        car.remove_item();
        car = toy_car( here, origin );
        REQUIRE( car->uid().get_value() != binding->car );
    }
    SECTION( "obstacle" ) {
        here.ter_set( origin + direction, ter_str_id( "t_wall" ) );
    }
    SECTION( "invalid direction including integer minimum" ) {
        direction.x() = std::numeric_limits<int>::min();
    }
    SECTION( "controller lost" ) {
        who.remove_weapon();
    }
    const int moves = who.get_moves();
    fixture.run( who, toy_drive_request( fixture, who, *binding, direction ) );
    CHECK( who.get_moves() == moves );
    REQUIRE( car );
    CHECK( car.pos_bub( here ) == origin );
}


TEST_CASE( "radio_controllers_do_not_steal_or_clear_another_players_car", "[mp_radio_car]" )
{
    vehicle_control_fixture fixture;
    map &here = get_map();
    npc &who = fixture.remote();
    who.setpos( here, tripoint_bub_ms( 50, 50, 0 ) );
    avatar &host = get_avatar();
    host.setpos( here, tripoint_bub_ms( 30, 30, 0 ) );
    item_location controller = toy_radio_controller( who );
    const item_location first = toy_car( here, tripoint_bub_ms( 52, 50, 0 ) );
    fixture.run( who, toy_radio_request( fixture, who, 0 ) );
    REQUIRE( has_radio_car_control( who, here ) );
    item_location host_controller = toy_radio_controller( host );
    REQUIRE_FALSE( connect_radio_car( host, here, *host_controller ) );
    const item_location second = toy_car( here, tripoint_bub_ms( 32, 30, 0 ) );
    REQUIRE( connect_radio_car( host, here, *host_controller ) );
    host_controller->active = true;
    REQUIRE( has_radio_car_control( host, here ) );
    const auto host_binding = read_radio_car_binding( host, here );
    REQUIRE( host_binding );
    CHECK( host_binding->car == second->uid().get_value() );
    item dropped = *controller;
    who.remove_weapon();
    iuse::radiocontrol_tick( nullptr, &dropped, who.pos_bub() );
    CHECK_FALSE( dropped.active );
    CHECK( has_radio_car_control( host, here ) );
    CHECK_FALSE( has_radio_car_control( who, here ) );
    CHECK( read_radio_car_binding( host, here )->car == host_binding->car );
    CHECK( first->uid().get_value() != second->uid().get_value() );
}


TEST_CASE( "radio_car_legacy_binding_and_turn_projection_keep_absolute_identity", "[mp_radio_car]" )
{
    vehicle_control_fixture fixture;
    map &here = get_map();
    npc &who = fixture.remote();
    item_location controller = toy_radio_controller( who );
    controller->active = true;
    const tripoint_bub_ms origin = who.pos_bub() + point_rel_ms( 2, 0 );
    const item_location car = toy_car( here, origin );
    who.set_value( "remote_controlling", tripoint_abs_ms( origin.raw() ) );
    const auto legacy = read_radio_car_binding( who, here );
    REQUIRE( legacy );
    CHECK( legacy->position == here.get_abs( origin ) );
    CHECK( legacy->car == car->uid().get_value() );
    fixture.run( who, toy_drive_request( fixture, who, *legacy, point_rel_ms( 1, 0 ) ) );
    CHECK_FALSE( who.maybe_get_value( "remote_controlling" ) );
    const auto moved = read_radio_car_binding( who, here );
    REQUIRE( moved );
    CHECK( moved->position == here.get_abs( origin + point_rel_ms( 1, 0 ) ) );
    std::ostringstream encoded;
    JsonOut out( encoded );
    who.store_turn_state( out );
    const auto rng = rng_get_engine();
    disconnect_radio_car( who );
    who.load_turn_state( json_loader::from_string( encoded.str() ).get_object() );
    REQUIRE( read_radio_car_binding( who, here ) );
    CHECK( read_radio_car_binding( who, here )->car == moved->car );
    CHECK( read_radio_car_binding( who, here )->position == moved->position );
    CHECK( read_radio_car_binding( who, here )->controller == controller->uid().get_value() );
    CHECK( rng_get_engine() == rng );
}


TEST_CASE( "radio_car_cbm_binding_uses_installed_operator_and_deactivates_cleanly",
           "[mp_radio_car]" )
{
    vehicle_control_fixture fixture;
    map &here = get_map();
    npc &who = fixture.remote();
    const bionic_id type( "bio_remote" );
    const unsigned int uid = prepare_targeted_bionic( who, type );
    const item_location car = toy_car( here, who.pos_bub() + point_rel_ms( 2, 0 ) );
    const auto power = who.get_power_level();
    const auto request = fixture.request( who, "start", [&]( JsonOut & out ) {
        out.member( "kind", "bionic_activation" );
        out.member( "bionic_uid", uid );
        out.member( "bionic_type", type );
        out.member( "radio", 0 );
    } );
    fixture.run( who, request );
    REQUIRE( has_radio_car_control( who, here ) );
    const auto binding = read_radio_car_binding( who, here );
    REQUIRE( binding );
    CHECK( binding->car == car->uid().get_value() );
    CHECK( binding->bionic == uid );
    CHECK( binding->controller == 0 );
    CHECK( who.get_power_level() == power - 1_kJ );
    fixture.run( who, bionic_switch_request( fixture, who, uid, type, false ) );
    CHECK_FALSE( has_radio_car_binding( who ) );
    CHECK_FALSE( ccb::domains::character::has_active_bionic( who,  type ) );
    CHECK( who.get_power_level() == power - 1_kJ );
}


TEST_CASE( "radio_car_client_movement_does_not_move_replica_items", "[mp_radio_car]" )
{
    vehicle_control_fixture fixture;
    map &here = get_map();
    avatar &who = get_avatar();
    item_location controller = toy_radio_controller( who );
    const tripoint_bub_ms origin = who.pos_bub() + point_rel_ms( 2, 0 );
    const item_location car = toy_car( here, origin );
    REQUIRE( connect_radio_car( who, here, *controller ) );
    controller->active = true;
    const auto binding = read_radio_car_binding( who, here );
    REQUIRE( binding );
    const auto rng = rng_get_engine();
    cata_mp::set_client_mode( true );
    REQUIRE( cata_mp::client_drive_radio_car( point_rel_ms( 1, 0 ) ) );
    REQUIRE( car );
    CHECK( car.pos_bub( here ) == origin );
    CHECK( read_radio_car_binding( who, here )->position == binding->position );
    CHECK( rng_get_engine() == rng );
    CHECK( cata_mp::inventory_activity_view( who.mind().activity ) );
}


TEST_CASE( "remote_controller_take_and_stop_belong_to_operator_and_replay_once",
           "[multiplayer][vehicle_remote_owned]" )
{
    vehicle_control_fixture fixture;
    npc &who = fixture.remote();
    bind_feedback_player( who, 'a', 701 );
    vehicle &target = radio_vehicle( who );
    target.engine_on = true;
    const item_location controller = remote_controller( who );
    const int before = controller->ammo_remaining();
    const int host_moves = get_avatar().get_moves();
    const auto request = radio_request( fixture, who, "control", target.uid().get_value() );
    const std::string result = fixture.run( who, request );
    CHECK( controller->active );
    CHECK( resolve_remote_vehicle( who, get_map() ) == &target );
    CHECK_FALSE( resolve_remote_vehicle( get_avatar(), get_map() ) );
    CHECK( get_avatar().get_moves() == host_moves );
    CHECK_FALSE( get_avatar().mind().activity );
    CHECK( controller->ammo_remaining() == before - 1 );
    const auto rng = rng_get_engine();
    fixture.run( who, request );
    CHECK( controller->ammo_remaining() == before - 1 );
    CHECK( rng_get_engine() == rng );
    JsonObject reply = json_loader::from_string( result ).get_object();
    reply.allow_omitted_members();
    JsonObject binding = reply.get_object( "remote_vehicle" );
    binding.allow_omitted_members();
    CHECK( binding.get_int64( "uid" ) == target.uid().get_value() );
    fixture.run( who, radio_request( fixture, who, "stop" ) );
    CHECK_FALSE( controller->active );
    CHECK_FALSE( resolve_remote_vehicle( who, get_map() ) );
    CHECK( target.engine_on );
}


TEST_CASE( "remote_security_scan_survives_save_and_owner_choice_without_reroll",
           "[multiplayer][vehicle_remote_owned]" )
{
    vehicle_control_fixture fixture;
    npc &who = fixture.remote();
    bind_feedback_player( who, 'a', 701 );
    vehicle &target = radio_vehicle( who );
    target.engine_on = true;
    item_location controller = remote_controller( who );
    arrange_security_prompt( who, *controller, target );
    const auto request = radio_request( fixture, who, "control", target.uid().get_value() );
    fixture.run( who, request );
    auto *actor = dynamic_cast<remote_vehicle_activity_actor *>( who.mind().activity.actor.get() );
    REQUIRE( actor );
    REQUIRE( actor->waiting_for_security() );
    CHECK( who.get_moves() == 1000 );
    const auto scanned = rng_get_engine();
    fixture.run( who, request );
    CHECK( rng_get_engine() == scanned );
    save_reload_activity( who );
    REQUIRE( cata_mp::owns_inventory_activity( who ) );
    actor = dynamic_cast<remote_vehicle_activity_actor *>( who.mind().activity.actor.get() );
    REQUIRE( actor );
    REQUIRE( actor->waiting_for_security() );
    CHECK( rng_get_engine() == scanned );
    const bool consent = GENERATE( false, true );
    const int charges = controller->charges;
    const int ammo = controller->ammo_remaining();
    const int battery_ammo = ccb::domains::items::magazine_current( *( controller ) )->ammo_remaining();
    const auto answer = fixture.request( who, "choose", [&]( JsonOut & out ) {
        out.member( "remote_security", consent );
    } );
    fixture.run( who, answer );
    CHECK_FALSE( who.mind().activity );
    if( consent ) {
        CHECK_FALSE( target.is_locked );
        CHECK( resolve_remote_vehicle( who, get_map() ) == &target );
        const int effort = ( 1000 - who.get_moves() ) / 100;
        CHECK( controller->charges == charges - effort );
        CHECK( controller->ammo_remaining() == ammo - effort - 1 );
        CHECK( ccb::domains::items::magazine_current( *( controller ) )->ammo_remaining() == battery_ammo -
               1 );
        CHECK( who.get_moves() <= 800 );
        CHECK( who.get_moves() >= 200 );
    } else {
        CHECK( target.is_locked );
        CHECK_FALSE( controller->active );
        CHECK( who.get_moves() == 900 );
        CHECK( controller->charges == charges - 1 );
        CHECK( controller->ammo_remaining() == ammo - 1 );
        CHECK( ccb::domains::items::magazine_current( *( controller ) )->ammo_remaining() == battery_ammo );
        CHECK( rng_get_engine() == scanned );
    }
    const auto final_rng = rng_get_engine();
    const int final_moves = who.get_moves();
    fixture.run( who, answer );
    CHECK( rng_get_engine() == final_rng );
    CHECK( who.get_moves() == final_moves );
}


TEST_CASE( "one_remote_vehicle_action_keeps_native_startup_without_granting_driving",
           "[multiplayer][vehicle_remote_owned]" )
{
    vehicle_control_fixture fixture;
    map &here = get_map();
    npc &who = fixture.remote();
    bind_feedback_player( who, 'a', 701 );
    vehicle &target = radio_vehicle( who, false );
    const item_location controller = remote_controller( who );
    fixture.run( who, radio_request( fixture, who, "action", target.uid().get_value() ) );
    auto *actor = dynamic_cast<remote_vehicle_activity_actor *>( who.mind().activity.actor.get() );
    REQUIRE( actor );
    REQUIRE( actor->waiting_for_action() );
    CHECK_FALSE( controller->active );
    CHECK_FALSE( resolve_remote_vehicle( who, here ) );
    vehicle_control_selection choice;
    choice.vehicle_id = target.uid().get_value();
    choice.position = target.get_avail_parts( "CTRL_ELECTRONIC" ).begin()->pos_abs();
    choice.action = "start";
    const std::string action = fixture.request( who, "choose", [&]( JsonOut & out ) {
        out.member( "vehicle_control", choice );
    } );
    fixture.run( who, action );
    REQUIRE( who.mind().activity.id() == activity_id( "ACT_START_ENGINES" ) );
    REQUIRE( cata_mp::owns_inventory_activity( who ) );
    CHECK_FALSE( who.body_state().controlling_vehicle );
    CHECK_FALSE( controller->active );
    save_reload_activity( who );
    SECTION( "startup completes with the same controller" ) {
        who.set_moves( who.mind().activity.moves_left );
        fixture.run( who, fixture.request( who, "step" ) );
        CHECK_FALSE( who.mind().activity );
        CHECK( target.engine_on );
        CHECK_FALSE( resolve_remote_vehicle( who, here ) );
    }
    SECTION( "dropping the controller cancels the saved startup" ) {
        who.remove_weapon();
        who.set_moves( 1000 );
        fixture.run( who, fixture.request( who, "step" ) );
        CHECK_FALSE( who.mind().activity );
        CHECK_FALSE( target.engine_on );
    }
}


TEST_CASE( "remote_access_rejects_unreachable_and_replaced_vehicles_before_rng",
           "[multiplayer][vehicle_remote_owned]" )
{
    vehicle_control_fixture fixture;
    npc &who = fixture.remote();
    bind_feedback_player( who, 'a', 701 );
    vehicle &target = radio_vehicle( who );
    const item_location controller = remote_controller( who );
    const int64_t uid = target.uid().get_value();
    SECTION( "out of radio range" ) {
        who.setpos( get_map(), tripoint_bub_ms( 1, 1, 0 ) );
    }
    SECTION( "original vehicle no longer exists" ) {
        get_map().destroy_vehicle( &target );
    }
    const auto rng = rng_get_engine();
    const int ammo = controller->ammo_remaining();
    fixture.run( who, radio_request( fixture, who, "control", uid ) );
    CHECK_FALSE( who.mind().activity );
    CHECK_FALSE( controller->active );
    CHECK( controller->ammo_remaining() == ammo );
    CHECK( who.get_moves() == 1000 );
    CHECK( rng_get_engine() == rng );
}


TEST_CASE( "local_remote_controller_retains_native_invocation_result_and_charge",
           "[multiplayer][vehicle_remote_owned]" )
{
    vehicle_control_fixture fixture;
    npc &who = fixture.remote();
    vehicle &target = radio_vehicle( who );
    target.engine_on = true;
    item_location controller = remote_controller( who );
    const int before = controller->ammo_remaining();
    item_activation_choices choices;
    choices.remote_vehicle_action = "control";
    choices.remote_vehicle_uid = target.uid().get_value();
    // invoke_item returns whether the item itself was consumed, not success.
    CHECK_FALSE( who.Character::invoke_item( controller.get_item(), "REMOTEVEH", who.pos_bub(),
            who.get_moves(), &choices ) );
    CHECK( controller->ammo_remaining() == before - 1 );
    CHECK( controller->active );
    CHECK( resolve_remote_vehicle( who, get_map() ) == &target );
    CHECK_FALSE( who.mind().activity );
}


TEST_CASE( "local_vehicle_menu_requires_its_live_remote_controller_outside_reach",
           "[multiplayer][vehicle_remote_owned]" )
{
    vehicle_control_fixture fixture;
    avatar &who = get_avatar();
    map &here = get_map();
    vehicle &target = radio_vehicle( who );
    who.setpos( here, tripoint_bub_ms( 50, 50, 0 ) );
    target.engine_on = true;
    const item_location controller = remote_controller( who );
    const tripoint_bub_ms controls = target.get_avail_parts( "CONTROLS" ).begin()->pos_bub( here );
    REQUIRE( rl_dist( controls, who.pos_bub() ) > 1 );
    const int access = GENERATE( 0, 1, 2 );
    INFO( "0: ordinary menu, 1: authenticated radio, 2: dropped controller; access=" << access );
    veh_menu menu( target, "test remote vehicle menu" );
    if( access != 0 ) {
        menu.remote_controller = &controller;
    }
    ccb::domains::vehicles::interaction::build_interact_menu( target,  menu, &here, controls, false );
    const std::vector<veh_menu_item> entries = menu.get_items();
    const auto stop = std::find_if( entries.begin(), entries.end(), []( const veh_menu_item & entry ) {
        return entry._hotkey_action == "TOGGLE_ENGINE";
    } );
    REQUIRE( stop != entries.end() );
    REQUIRE( stop->_enabled );
    REQUIRE( stop->_on_submit );
    if( access == 2 ) {
        who.remove_weapon();
    }
    stop->_on_submit();
    CHECK( target.engine_on == ( access != 1 ) );
    CHECK_FALSE( who.body_state().controlling_vehicle );
    CHECK_FALSE( resolve_remote_vehicle( who, here ) );
}


TEST_CASE( "saved_remote_security_scan_never_uses_a_replacement_controller",
           "[multiplayer][vehicle_remote_owned]" )
{
    vehicle_control_fixture fixture;
    npc &who = fixture.remote();
    bind_feedback_player( who, 'a', 701 );
    vehicle &target = radio_vehicle( who );
    item_location controller = remote_controller( who );
    arrange_security_prompt( who, *controller, target );
    fixture.run( who, radio_request( fixture, who, "control", target.uid().get_value() ) );
    REQUIRE( who.mind().activity.id() == activity_id( "ACT_REMOTE_VEHICLE" ) );
    save_reload_activity( who );
    who.remove_weapon();
    controller = remote_controller( who );
    const int ammo = controller->ammo_remaining();
    fixture.run( who, fixture.request( who, "choose", []( JsonOut & out ) {
        out.member( "remote_security", true );
    } ) );
    CHECK_FALSE( who.mind().activity );
    CHECK( target.is_locked );
    CHECK_FALSE( controller->active );
    CHECK( controller->ammo_remaining() == ammo );
    CHECK_FALSE( resolve_remote_vehicle( who, get_map() ) );
}


TEST_CASE( "owned_vehicle_device_choices_are_read_only_and_replay_once",
           "[multiplayer][vehicle_electronics_owned]" )
{
    vehicle_control_fixture fixture;
    map &here = get_map();
    npc &who = fixture.remote();
    auto &recipient = bind_feedback_player( who, 'a', 701 );
    vehicle &target = electronic_vehicle( who );
    for( const vpart_reference &part : target.get_avail_parts( "CONE_LIGHT" ) ) {
        part.part().enabled = false;
    }
    const auto initial_rng = rng_get_engine();
    const auto options = vehicle_electronics_options( who, here, target );
    const auto lights = std::find_if( options.begin(),
                                      options.end(), []( const vehicle_electronics_option & option ) {
        return option.choice.system == "CONE_LIGHT";
    } );
    REQUIRE( lights != options.end() );
    CHECK( lights->enabled );
    CHECK( lights->choice.enabled );
    require_lights( target, false );
    CHECK( rng_get_engine() == initial_rng );
    const auto request = control_request( fixture, who, electronic_choice( who, target, "CONE_LIGHT",
        true ) );
    fixture.run( who, request );
    require_lights( target, true );
    CHECK( here.get_cache_ref( who.posz() ).lightmap_dirty );
    CHECK_FALSE( recipient.feedback.pending.empty() );
    const auto rng = rng_get_engine();
    fixture.run( who, request );
    require_lights( target, true );
    CHECK( rng_get_engine() == rng );
    fixture.run( who, control_request( fixture, who, electronic_choice( who, target, "CONE_LIGHT",
            false ) ) );
    require_lights( target, false );
    CHECK_FALSE( who.body_state().controlling_vehicle );
    CHECK_FALSE( get_avatar().body_state().controlling_vehicle );
}


TEST_CASE( "owned_vehicle_electronics_rejects_forged_systems_and_lost_access",
           "[multiplayer][vehicle_electronics_owned]" )
{
    vehicle_control_fixture fixture;
    npc &who = fixture.remote();
    bind_feedback_player( who, 'a', 701 );
    vehicle &target = electronic_vehicle( who );
    for( const vpart_reference &part : target.get_avail_parts( "CONE_LIGHT" ) ) {
        part.part().enabled = false;
    }
    auto choice = electronic_choice( who, target, "CONE_LIGHT", true );
    SECTION( "engine is not an electronic switch" ) {
        choice.electronics->system = "ENGINE";
    }
    SECTION( "group does not accept arbitrary part IDs" ) {
        choice.electronics->part_id = 123456;
    }
    SECTION( "operator left the controls" ) {
        who.setpos( get_map(), tripoint_bub_ms( 100, 100, 0 ) );
    }
    SECTION( "vehicle was locked" ) {
        target.is_locked = true;
    }
    SECTION( "electronic controls were removed" ) {
        for( const vpart_reference &control : target.get_avail_parts( "CTRL_ELECTRONIC" ) ) {
            ccb::domains::vehicles::topology::remove_part( target,  control.part() );
        }
        REQUIRE_FALSE( vehicle_electronics_position( who, get_map(), target ) );
    }
    const auto rng = rng_get_engine();
    fixture.run( who, control_request( fixture, who, choice ) );
    require_lights( target, false );
    CHECK_FALSE( target.engine_on );
    CHECK( rng_get_engine() == rng );
}


TEST_CASE( "owned_camera_and_reactor_commands_validate_power_and_hardware_identity",
           "[multiplayer][vehicle_electronics_owned]" )
{
    vehicle_control_fixture fixture;
    map &here = get_map();
    npc &who = fixture.remote();
    bind_feedback_player( who, 'a', 701 );
    vehicle &target = electronic_vehicle( who );
    SECTION( "camera state is explicit and refreshes visibility" ) {
        REQUIRE( ccb::domains::vehicles::topology::install_part( target,  here, point_rel_ms::zero,
                vpart_id( "cam_control" ) ) >= 0 );
        target.camera_on = false;
        const auto request = control_request( fixture, who, electronic_choice( who, target, "camera",
            true ) );
        fixture.run( who, request );
        CHECK( target.camera_on );
        CHECK( here.get_cache_ref( who.posz() ).seen_cache_dirty );
        fixture.run( who, request );
        CHECK( target.camera_on );
        fixture.run( who, control_request( fixture, who, electronic_choice( who, target, "camera",
                false ) ) );
        CHECK_FALSE( target.camera_on );
        ccb::domains::vehicles::power_grid::discharge_battery( target,  here, target.fuel_left( here,
                itype_id( "battery" ) ) );
        REQUIRE( target.fuel_left( here, itype_id( "battery" ) ) == 0 );
        fixture.run( who, control_request( fixture, who, electronic_choice( who, target, "camera",
                true ) ) );
        CHECK_FALSE( target.camera_on );
    }
    SECTION( "removed reactor never addresses its replacement" ) {
        const point_rel_ms mount = next_electronic_mount( target );
        REQUIRE( ccb::domains::vehicles::topology::install_part( target,  here, mount,
                vpart_id( "frame" ) ) >= 0 );
        const int index = ccb::domains::vehicles::topology::install_part( target,  here, mount,
            vpart_id( "compact_ASRG_containment" ) );
        REQUIRE( index >= 0 );
        target.part( index ).enabled = false;
        const int64_t id = target.part( index ).get_base().uid().get_value();
        const auto choice = electronic_choice( who, target, "reactor", true, id );
        fixture.run( who, control_request( fixture, who, choice ) );
        CHECK( target.part( index ).enabled );
        ccb::domains::vehicles::topology::remove_part( target,  target.part( index ) );
        const int replacement = ccb::domains::vehicles::topology::install_part( target,  here, mount,
            vpart_id( "compact_ASRG_containment" ) );
        REQUIRE( replacement >= 0 );
        target.part( replacement ).enabled = false;
        REQUIRE( target.part( replacement ).get_base().uid().get_value() != id );
        fixture.run( who, control_request( fixture, who, choice ) );
        CHECK_FALSE( target.part( replacement ).enabled );
    }
}


TEST_CASE( "owned_motorized_doors_keep_native_blocking_locking_and_group_rules",
           "[multiplayer][vehicle_electronics_owned]" )
{
    vehicle_control_fixture fixture;
    map &here = get_map();
    npc &who = fixture.remote();
    auto &recipient = bind_feedback_player( who, 'a', 701 );
    vehicle &target = electronic_vehicle( who );
    const auto doors = target.get_avail_parts( "DOOR" );
    REQUIRE_FALSE( empty( doors ) );
    const int door = doors.begin()->part_index();
    const point_rel_ms mount = target.part( door ).mount;
    const int motor = ccb::domains::vehicles::topology::install_part( target,  here, mount,
        vpart_id( "door_motor" ) );
    REQUIRE( motor >= 0 );
    if( !ccb::domains::vehicles::interaction::part_has_lock( target,  door ) ) {
        REQUIRE( ccb::domains::vehicles::topology::install_part( target,  here, mount,
                vpart_id( "door_lock" ) ) >= 0 );
    }
    const int64_t id = target.part( door ).get_base().uid().get_value();
    ccb::domains::vehicles::interaction::open( target,  here, door );
    const auto close = electronic_choice( who, target, "door_open", false, id );
    get_avatar().setpos( here, here.get_bub( target.abs_part_pos( target.part( door ) ) ) );
    fixture.run( who, control_request( fixture, who, close ) );
    CHECK( target.part( door ).open );
    CHECK_FALSE( recipient.feedback.pending.empty() );
    get_avatar().setpos( here, tripoint_bub_ms( 30, 30, 0 ) );
    fixture.run( who, control_request( fixture, who, close ) );
    CHECK_FALSE( target.part( door ).open );
    fixture.run( who, control_request( fixture, who, electronic_choice( who, target, "door_lock", true,
            id ) ) );
    CHECK( target.part( door ).locked );
    const auto all_open = control_request( fixture, who, electronic_choice( who, target, "doors_open",
        true ) );
    fixture.run( who, all_open );
    CHECK_FALSE( target.part( door ).locked );
    CHECK( target.part( door ).open );
    fixture.run( who, all_open );
    CHECK( target.part( door ).open );
    fixture.run( who, control_request( fixture, who, electronic_choice( who, target,
            "doors_and_curtains_close", false ) ) );
    CHECK_FALSE( target.part( door ).open );
    ccb::domains::vehicles::topology::remove_part( target,  target.part( motor ) );
    fixture.run( who, control_request( fixture, who, electronic_choice( who, target, "door_open", true,
            id ) ) );
    CHECK_FALSE( target.part( door ).open );
}


TEST_CASE( "remote_one_shot_electronics_uses_the_authorized_controller_once",
           "[multiplayer][vehicle_electronics_owned]" )
{
    vehicle_control_fixture fixture;
    npc &who = fixture.remote();
    bind_feedback_player( who, 'a', 701 );
    vehicle &target = radio_vehicle( who );
    const item_location controller = remote_controller( who );
    for( const vpart_reference &part : target.get_avail_parts( "CONE_LIGHT" ) ) {
        part.part().enabled = false;
    }
    fixture.run( who, radio_request( fixture, who, "action", target.uid().get_value() ) );
    REQUIRE( who.mind().activity.id() == activity_id( "ACT_REMOTE_VEHICLE" ) );
    auto choice = electronic_choice( who, target, "CONE_LIGHT", true );
    choice.position = target.get_avail_parts( "REMOTE_CONTROLS" ).begin()->pos_abs();
    const int ammo = controller->ammo_remaining();
    const auto request = fixture.request( who, "choose", [&]( JsonOut & out ) {
        out.member( "vehicle_control", choice );
    } );
    fixture.run( who, request );
    CHECK_FALSE( who.mind().activity );
    require_lights( target, true );
    CHECK( controller->ammo_remaining() == ammo - 1 );
    CHECK_FALSE( resolve_remote_vehicle( who, get_map() ) );
    fixture.run( who, request );
    CHECK( controller->ammo_remaining() == ammo - 1 );
}


TEST_CASE( "native_electronics_menu_dispatches_the_same_operator_command",
           "[multiplayer][vehicle_electronics_owned]" )
{
    vehicle_control_fixture fixture;
    avatar &who = get_avatar();
    map &here = get_map();
    vehicle &target = electronic_vehicle( who );
    for( const vpart_reference &part : target.get_avail_parts( "CONE_LIGHT" ) ) {
        part.part().enabled = false;
    }
    veh_menu menu( target, "test electronics" );
    ccb::domains::vehicles::interaction::build_electronics_menu( target,  here, menu );
    require_lights( target, false );
    const auto entries = menu.get_items();
    const auto lights = std::find_if( entries.begin(),
                                      entries.end(), []( const veh_menu_item & entry ) {
        return entry._hotkey_action == "TOGGLE_HEADLIGHT";
    } );
    REQUIRE( lights != entries.end() );
    REQUIRE( lights->_enabled );
    REQUIRE( lights->_on_submit );
    lights->_on_submit();
    require_lights( target, true );
}


TEST_CASE( "planter_enabling_reads_the_operator_environment_instead_of_the_host",
           "[multiplayer][vehicle_electronics_owned]" )
{
    vehicle_control_fixture fixture;
    npc &who = fixture.remote();
    map &here = get_map();
    vehicle &target = electronic_vehicle( who );
    const int planter = ccb::domains::vehicles::topology::install_part( target,  here,
        next_electronic_mount( target ),
        vpart_id( "seed_drill" ) );
    REQUIRE( planter >= 0 );
    who.setpos( here, tripoint_bub_ms( 50, 50, 0 ), false );
    here.ter_set( who.pos_bub(), ter_str_id( "t_greenhouse_tilled" ) );
    get_avatar().setpos( here, tripoint_bub_ms( 30, 30, -1 ), false );
    REQUIRE( warm_enough_to_plant( get_weather(), who.pos_bub(),
                                   itype_id( "seed_buckwheat" ) ).success() );
    REQUIRE_FALSE( warm_enough_to_plant( get_weather(), get_avatar().pos_bub(),
                                         itype_id( "seed_buckwheat" ) ).success() );
    CHECK( can_enable_vehicle_part( who, here, target, target.part( planter ) ) );
    CHECK_FALSE( target.can_enable( here, target.part( planter ) ) );
    // Ordinary soil must forecast temperature without advancing wind or gameplay RNG.
    here.ter_set( who.pos_bub(), ter_str_id( "t_dirt" ) );
    const auto rng = rng_get_engine();
    const int wind = g->runtime().transient_state().current_winddir;
    vehicle_electronics_options( who, here, target );
    CHECK( rng_get_engine() == rng );
    CHECK( g->runtime().transient_state().current_winddir == wind );
}


namespace
{
vehicle &spawn_locked_policecar( map &here, Character &actor )
{
    vehicle &car = owned_test_vehicle( actor, tripoint_bub_ms( 60, 60, 0 ), "policecar" );
    const auto ctrl = car.get_avail_parts( "CTRL_ELECTRONIC" );
    REQUIRE_FALSE( empty( ctrl ) );
    actor.setpos( here, ctrl.begin()->pos_bub( here ) );
    actor.set_moves( 100 );
    for( const vpart_reference &part : car.get_avail_parts( "CONE_LIGHT" ) ) {
        part.part().enabled = true;
    }
    for( const vpart_reference &part : car.get_avail_parts( "CIRCLE_LIGHT" ) ) {
        part.part().enabled = true;
    }
    car.is_locked = true;
    return car;
}
} // namespace

TEST_CASE( "locked_vehicle_allows_turning_off_lights_but_blocks_enabling_and_submenus",
           "[multiplayer][vehicle_electronics_owned]" )
{
    vehicle_control_fixture fixture;
    map &here = get_map();

    SECTION( "native electronics menu allows turning off lights on locked police car" ) {
        avatar &player = get_avatar();
        vehicle &target = spawn_locked_policecar( here, player );

        veh_menu menu( target, "test locked electronics" );
        ccb::domains::vehicles::interaction::build_electronics_menu( target, here, menu );
        const auto entries = menu.get_items();
        const auto find_action = [&]( const std::string & action ) {
            return std::find_if( entries.begin(), entries.end(), [&]( const veh_menu_item & entry ) {
                return entry._hotkey_action == action;
            } );
        };
        const auto headlights = find_action( "TOGGLE_HEADLIGHT" );
        const auto overhead = find_action( "TOGGLE_OVERHEAD_LIGHT" );
        REQUIRE( headlights != entries.end() );
        REQUIRE( overhead != entries.end() );
        CHECK_FALSE( headlights->_check_locked );
        CHECK_FALSE( overhead->_check_locked );
        REQUIRE( overhead->_on_submit );
        overhead->_on_submit();
        for( const vpart_reference &part : target.get_avail_parts( "CIRCLE_LIGHT" ) ) {
            CHECK_FALSE( part.part().enabled );
        }

        veh_menu locked_menu( target, "test locked electronics after off" );
        ccb::domains::vehicles::interaction::build_electronics_menu( target, here, locked_menu );
        const auto locked_entries = locked_menu.get_items();
        const auto find_locked = [&]( const std::string & action ) {
            return std::find_if( locked_entries.begin(), locked_entries.end(),
                                 [&]( const veh_menu_item & entry ) {
                return entry._hotkey_action == action;
            } );
        };
        const auto overhead_on = find_locked( "TOGGLE_OVERHEAD_LIGHT" );
        REQUIRE( overhead_on != locked_entries.end() );
        CHECK( overhead_on->_check_locked );
        const auto stereo_on = find_locked( "TOGGLE_STEREO" );
        REQUIRE( stereo_on != locked_entries.end() );
        CHECK( stereo_on->_check_locked );
    }

    SECTION( "multiplayer command allows turning off lights on locked police car" ) {
        npc &who = fixture.remote();
        bind_feedback_player( who, 'a', 701 );
        vehicle &mp_target = spawn_locked_policecar( here, who );
        fixture.run( who, control_request( fixture, who,
                                           electronic_choice( who, mp_target, "CONE_LIGHT", false ) ) );
        require_lights( mp_target, false );
        fixture.run( who, control_request( fixture, who,
                                           electronic_choice( who, mp_target, "CIRCLE_LIGHT", false ) ) );
        for( const vpart_reference &part : mp_target.get_avail_parts( "CIRCLE_LIGHT" ) ) {
            CHECK_FALSE( part.part().enabled );
        }
        fixture.run( who, control_request( fixture, who,
                                           electronic_choice( who, mp_target, "CONE_LIGHT", true ) ) );
        require_lights( mp_target, false );
        fixture.run( who, control_request( fixture, who,
                                           electronic_choice( who, mp_target, "CONE_LIGHT", false, 123456 ) ) );
        CHECK_FALSE( vehicle_electronics_allowed_when_locked(
                         vehicle_electronics_selection{ "doors_open", 0, false } ) );
        CHECK_FALSE( vehicle_electronics_allowed_when_locked(
                         vehicle_electronics_selection{ "CONE_LIGHT", 123456, false } ) );
        CHECK_FALSE( vehicle_electronics_allowed_when_locked(
                         vehicle_electronics_selection{ "CONE_LIGHT", 0, true } ) );
    }
}


TEST_CASE( "vehicle_interact_menu_places_board_seat_after_examine_and_tracking",
           "[vehicle_interact_menu][vehicle_electronics_owned]" )
{
    vehicle_control_fixture fixture;
    map &here = get_map();
    avatar &player = get_avatar();
    vehicle &target = owned_test_vehicle( player, tripoint_bub_ms( 60, 60, 0 ) );
    std::optional<tripoint_bub_ms> seat_pos;
    std::optional<tripoint_bub_ms> outside_pos;
    for( const vpart_reference &part : target.get_avail_parts( "SEAT" ) ) {
        const tripoint_bub_ms pos = part.pos_bub( here );
        const optional_vpart_position vp = here.veh_at( pos );
        if( !vp || !vp->part_with_feature( VPFLAG_BOARDABLE, true ) ) {
            continue;
        }
        for( const tripoint_bub_ms &adj : here.points_in_radius( pos, 1 ) ) {
            if( adj.z() == pos.z() && !here.veh_at( adj ) ) {
                seat_pos = pos;
                outside_pos = adj;
                break;
            }
        }
        if( seat_pos && outside_pos ) {
            break;
        }
    }
    REQUIRE( seat_pos.has_value() );
    REQUIRE( outside_pos.has_value() );
    player.setpos( here, *outside_pos );
    veh_menu menu( target, "test interact order" );
    ccb::domains::vehicles::interaction::build_interact_menu( target, menu, &here, *seat_pos, false );
    const auto entries = menu.get_items();
    REQUIRE( entries.size() >= 3 );
    CHECK( entries[0]._hotkey_action == "EXAMINE_VEHICLE" );
    CHECK( entries[1]._hotkey_action == "TOGGLE_TRACKING" );
    CHECK( entries[2]._text == _( "Board seat" ) );
}
