#include "mp_inventory_test_helpers.h"
#include "domains/character/char_bionics_ops.h"

using namespace mp_inventory_test;


TEST_CASE( "owned_turret_configuration_is_explicit_and_does_not_take_another_drivers_controls",
           "[multiplayer][vehicle_turret_owned]" )
{
    owned_turret_fixture fixture;
    npc &who = fixture.remote();
    vehicle &car = fixture.rig( who );
    const int index = fixture.install( car );
    const int control = ccb::domains::vehicles::topology::install_part( car,  get_map(),
                        point_rel_ms::zero,
                        vpart_id( "controls_turret" ) );
    REQUIRE( control >= 0 );
    avatar &driver = get_avatar();
    driver.setpos( get_map(), who.pos_bub() );
    driver.body_state().controlling_vehicle = true;
    who.setpos( get_map(), who.pos_bub() + tripoint_rel_ms( 1, 0, 0 ) );
    const int driver_moves = driver.get_moves();
    auto choice = fixture.choice( who, car, index, "targeting" );
    choice.turret->turrets.front().automatic = true;
    const auto rng = rng_get_engine();
    REQUIRE( valid_vehicle_turret_control( who, get_map(), car, *choice.turret ) );
    CHECK( rng_get_engine() == rng );
    CHECK_FALSE( car.part( index ).enabled );
    const auto request = control_request( fixture, who, choice );
    fixture.run( who, request );
    CHECK( car.part( index ).enabled );
    CHECK( car.part( control ).enabled );
    fixture.run( who, request );
    CHECK( car.part( index ).enabled );
    CHECK( car.part( index ).target.first == car.part( index ).target.second );
    choice = fixture.choice( who, car, index, "mode" );
    choice.turret->turrets.front().mode = gun_mode_id( "BURST" );
    fixture.run( who, control_request( fixture, who, choice ) );
    CHECK( ccb::domains::items::gun_get_mode_id( car.part( index ).get_base() ) ==
           gun_mode_id( "BURST" ) );
    CHECK( driver.body_state().controlling_vehicle );
    CHECK_FALSE( who.body_state().controlling_vehicle );
    CHECK( driver.get_moves() == driver_moves );
    CHECK( who.get_moves() == 100 );
    CHECK( rng_get_engine() == rng );
}


TEST_CASE( "owned_console_turrets_bill_the_operator_and_selected_vehicle_once",
           "[multiplayer][vehicle_turret_owned]" )
{
    owned_turret_fixture fixture;
    npc &who = fixture.remote();
    vehicle &car = fixture.rig( who );
    const int first = fixture.install( car );
    const std::string operation = GENERATE( "aim_manual", "aim_single" );
    const int second = operation == "aim_manual" ?
                       fixture.install( car, point_rel_ms( 1, 0 ) ) : -1;
    auto choice = fixture.choice( who, car, first, operation );
    if( second >= 0 ) {
        choice.turret->turrets.push_back( capture_vehicle_turret( car, car.part( second ) ) );
    }
    get_avatar().set_mutation( trait_id( "GUNSHY" ) );
    get_avatar().set_moves( 321 );
    const auto host_target = get_avatar().mind().last_target_pos;
    const int battery = ccb::domains::vehicles::power_grid::battery_left( car,  get_map() );
    const auto wire = control_request( fixture, who, choice );
    REQUIRE( valid_vehicle_turret_control( who, get_map(), car, *choice.turret ) );
    REQUIRE( vehicle_control_accessible( who, get_map(), car, choice.position, choice.action ) );
    fixture.run( who, wire );
    CHECK( who.get_moves() == 0 );
    const int consumed = 15 - car.part( first ).get_base().ammo_remaining() +
                         ( second < 0 ? 0 : 15 - car.part( second ).get_base().ammo_remaining() );
    REQUIRE( consumed > 0 );
    CHECK( battery - ccb::domains::vehicles::power_grid::battery_left( car,
            get_map() ) == consumed * 5 );
    CHECK( car.part( first ).target.first == car.part( first ).target.second );
    CHECK( get_avatar().get_moves() == 321 );
    CHECK( get_avatar().mind().last_target_pos == host_target );
    const auto rng = rng_get_engine();
    const int after = ccb::domains::vehicles::power_grid::battery_left( car,  get_map() );
    fixture.run( who, wire );
    CHECK( ccb::domains::vehicles::power_grid::battery_left( car,  get_map() ) == after );
    CHECK( rng_get_engine() == rng );
}


TEST_CASE( "owned_direct_turret_fire_uses_the_shooters_selected_mode_and_native_cost",
           "[multiplayer][vehicle_turret_owned]" )
{
    owned_turret_fixture fixture;
    npc &who = fixture.remote();
    vehicle &car = fixture.rig( who );
    const int index = fixture.install( car );
    auto choice = fixture.choice( who, car, index, "fire_direct" );
    choice.turret->turrets.front().mode = gun_mode_id( "BURST" );
    // Direct operation of the mounted gun does not acquire locked driving controls.
    car.is_locked = true;
    const int host_moves = get_avatar().get_moves();
    const double host_recoil = get_avatar().body_state().recoil;
    const int battery = ccb::domains::vehicles::power_grid::battery_left( car,  get_map() );
    const auto rng = rng_get_engine();
    REQUIRE( valid_vehicle_turret_control( who, get_map(), car, *choice.turret ) );
    CHECK( rng_get_engine() == rng );
    CHECK( ccb::domains::items::gun_get_mode_id( car.part( index ).get_base() ) ==
           gun_mode_id( "DEFAULT" ) );
    fixture.run( who, control_request( fixture, who, choice ) );
    REQUIRE( who.get_moves() < 100 );
    CHECK( ccb::domains::items::gun_get_mode_id( car.part( index ).get_base() ) ==
           gun_mode_id( "BURST" ) );
    const int consumed = 15 - car.part( index ).get_base().ammo_remaining();
    REQUIRE( consumed > 0 );
    CHECK( battery - ccb::domains::vehicles::power_grid::battery_left( car,
            get_map() ) == consumed * 5 );
    CHECK( get_avatar().get_moves() == host_moves );
    CHECK( get_avatar().body_state().recoil == host_recoil );
    CHECK_FALSE( who.has_effect( efftype_id( "on_roof" ) ) );
}


TEST_CASE( "owned_automatic_turret_override_schedules_native_fire_without_firing_during_selection",
           "[multiplayer][vehicle_turret_owned]" )
{
    owned_turret_fixture fixture;
    npc &who = fixture.remote();
    vehicle &car = fixture.rig( who );
    const int index = fixture.install( car );
    car.part( index ).enabled = true;
    auto choice = fixture.choice( who, car, index, "aim_auto" );
    const int battery = ccb::domains::vehicles::power_grid::battery_left( car,  get_map() );
    const auto rng = rng_get_engine();
    REQUIRE( valid_vehicle_turret_control( who, get_map(), car, *choice.turret ) );
    CHECK( car.part( index ).target.second != *choice.turret->target );
    CHECK( rng_get_engine() == rng );
    fixture.run( who, control_request( fixture, who, choice ) );
    CHECK( who.get_moves() == 0 );
    CHECK( car.part( index ).target.second == *choice.turret->target );
    CHECK( ccb::domains::vehicles::power_grid::battery_left( car,  get_map() ) == battery );
    CHECK( car.part( index ).get_base().ammo_remaining() == 15 );
    REQUIRE( ccb::domains::vehicles::interaction::automatic_fire_turret( car,
             car.part( index ) ) > 0 );
    CHECK( ccb::domains::vehicles::power_grid::battery_left( car,  get_map() ) < battery );
    CHECK( car.part( index ).target.first == car.part( index ).target.second );
}


TEST_CASE( "owned_turret_rejects_stale_hardware_targets_roles_and_resources_before_side_effects",
           "[multiplayer][vehicle_turret_owned]" )
{
    owned_turret_fixture fixture;
    npc &who = fixture.remote();
    vehicle &car = fixture.rig( who );
    const int index = fixture.install( car );
    auto choice = fixture.choice( who, car, index, "aim_manual" );
    const std::string fault = GENERATE( "hardware", "part_position", "mode", "ammo", "operator",
                                        "range", "locked", "role", "duplicate", "power", "trait", "automatic" );
    CAPTURE( fault );
    auto &selected = choice.turret->turrets.front();
    if( fault == "hardware" ) {
        selected.part += 100000;
    } else if( fault == "part_position" ) {
        selected.position += tripoint( 0, 1, 0 );
    } else if( fault == "mode" ) {
        selected.mode = gun_mode_id( "not_a_gun_mode" );
    } else if( fault == "ammo" ) {
        selected.ammo = itype_id( "gasoline" );
    } else if( fault == "operator" ) {
        who.setpos( get_map(), who.pos_bub() + tripoint_rel_ms( 1, 0, 0 ) );
    } else if( fault == "range" ) {
        choice.turret->target = who.pos_abs() + tripoint( 100, 0, 0 );
    } else if( fault == "locked" ) {
        car.is_locked = true;
    } else if( fault == "role" ) {
        choice.action = "turret_direct";
    } else if( fault == "duplicate" ) {
        choice.turret->turrets.push_back( selected );
    } else if( fault == "power" ) {
        ccb::domains::vehicles::power_grid::discharge_battery( car,  get_map(),
                ccb::domains::vehicles::power_grid::battery_left( car,  get_map() ) );
    } else if( fault == "trait" ) {
        who.set_mutation( trait_id( "BRAWLER" ) );
    } else if( fault == "automatic" ) {
        car.part( index ).enabled = true;
    }
    const auto rng = rng_get_engine();
    const int battery = ccb::domains::vehicles::power_grid::battery_left( car,  get_map() );
    const auto previous_target = car.part( index ).target;
    CHECK_FALSE( execute_vehicle_control( who, get_map(), choice ) );
    CHECK( rng_get_engine() == rng );
    CHECK( who.get_moves() == 100 );
    CHECK( ccb::domains::vehicles::power_grid::battery_left( car,  get_map() ) == battery );
    CHECK( car.part( index ).get_base().ammo_remaining() == 15 );
    CHECK( car.part( index ).target == previous_target );
}


TEST_CASE( "owned_turret_configuration_validates_the_whole_selection_before_applying_changes",
           "[multiplayer][vehicle_turret_owned]" )
{
    owned_turret_fixture fixture;
    npc &who = fixture.remote();
    vehicle &car = fixture.rig( who );
    const int first = fixture.install( car );
    const int second = fixture.install( car, point_rel_ms( 1, 0 ) );
    auto choice = fixture.choice( who, car, first, "mode" );
    choice.turret->turrets.front().mode = gun_mode_id( "BURST" );
    choice.turret->turrets.push_back( capture_vehicle_turret( car, car.part( second ) ) );
    SECTION( "one part has been replaced" ) {
        item replacement( itype_id( "test_multimag_turret_gun" ) );
        car.part( second ).set_base( std::move( replacement ) );
    }
    SECTION( "one mode does not exist" ) {
        choice.turret->turrets.back().mode = gun_mode_id( "absent" );
    }
    const auto rng = rng_get_engine();
    CHECK_FALSE( execute_vehicle_control( who, get_map(), choice ) );
    CHECK( ccb::domains::items::gun_get_mode_id( car.part( first ).get_base() ) ==
           gun_mode_id( "DEFAULT" ) );
    CHECK( rng_get_engine() == rng );
}


TEST_CASE( "client_turret_choices_do_not_fire_or_change_live_modes_ammo_and_targets",
           "[multiplayer][vehicle_turret_owned]" )
{
    owned_turret_fixture fixture;
    avatar &who = get_avatar();
    vehicle &car = fixture.rig( who );
    const int index = fixture.install( car );
    auto choice = fixture.choice( who, car, index, "fire_direct" );
    choice.turret->turrets.front().mode = gun_mode_id( "BURST" );
    const int battery = ccb::domains::vehicles::power_grid::battery_left( car,  get_map() );
    const auto previous_target = car.part( index ).target;
    const auto rng = rng_get_engine();
    REQUIRE( valid_vehicle_turret_control( who, get_map(), car, *choice.turret ) );
    CHECK( who.get_moves() == 100 );
    cata_mp::set_client_mode( true );
    REQUIRE( cata_mp::client_vehicle_control( choice ) );
    CHECK( who.mind().activity.execution() == activity_execution::presentation );
    // The local input grant waits for the server; turret costs are not applied locally.
    CHECK( who.get_moves() == 0 );
    who.mind().activity.do_turn( who );
    CHECK( ccb::domains::vehicles::power_grid::battery_left( car,  get_map() ) == battery );
    CHECK( car.part( index ).get_base().ammo_remaining() == 15 );
    CHECK( ccb::domains::items::gun_get_mode_id( car.part( index ).get_base() ) ==
           gun_mode_id( "DEFAULT" ) );
    CHECK( car.part( index ).target == previous_target );
    CHECK( rng_get_engine() == rng );
    CHECK( g->multiplayer_session().client_inventory_activity.pending_request != 0 );
}


TEST_CASE( "owned_turret_preview_preserves_rotated_mount_range_without_changing_the_weapon",
           "[multiplayer][vehicle_turret_owned]" )
{
    owned_turret_fixture fixture;
    npc &who = fixture.remote();
    vehicle &car = fixture.rig( who, 90_degrees );
    const int index = fixture.install( car, point_rel_ms( 1, 0 ) );
    who.setpos( get_map(), car.bub_part_pos( get_map(), index ) );
    auto choice = fixture.choice( who, car, index, "fire_direct" );
    const auto data = ccb::domains::vehicles::interaction::turret_query( car,  car.part( index ) );
    choice.turret->target = who.pos_abs() + tripoint( data.range(), 0, 0 );
    REQUIRE( data.in_range( *choice.turret->target ) );
    const auto rng = rng_get_engine();
    const int battery = ccb::domains::vehicles::power_grid::battery_left( car,  get_map() );
    REQUIRE( valid_vehicle_turret_control( who, get_map(), car, *choice.turret ) );
    CHECK( rng_get_engine() == rng );
    CHECK( ccb::domains::vehicles::power_grid::battery_left( car,  get_map() ) == battery );
    CHECK( car.part( index ).get_base().ammo_remaining() == 15 );
}


TEST_CASE( "owned_console_target_on_the_turret_mount_preserves_native_no_shot_behavior",
           "[multiplayer][vehicle_turret_owned]" )
{
    owned_turret_fixture fixture;
    npc &who = fixture.remote();
    vehicle &car = fixture.rig( who );
    const int index = fixture.install( car );
    who.setpos( get_map(), who.pos_bub() + tripoint_rel_ms( 1, 0, 0 ) );
    auto choice = fixture.choice( who, car, index, "aim_single" );
    choice.turret->target = choice.turret->turrets.front().position;
    const int battery = ccb::domains::vehicles::power_grid::battery_left( car,  get_map() );
    REQUIRE( execute_vehicle_control( who, get_map(), choice ) );
    CHECK( who.get_moves() == 0 );
    CHECK( ccb::domains::vehicles::power_grid::battery_left( car,  get_map() ) == battery );
    CHECK( car.part( index ).get_base().ammo_remaining() == 15 );
    CHECK( car.part( index ).target.first == car.part( index ).target.second );
}


TEST_CASE( "owned_harness_returns_the_rope_to_the_operator_once",
           "[multiplayer][vehicle_harness_owned]" )
{
    owned_harness_fixture fixture;
    npc &who = fixture.remote();
    fixture.prepare( who );
    auto choice = fixture.choice( who );
    const int host_rope = get_avatar().amount_of( itype_id( "rope_6" ) );
    const int operator_rope = who.amount_of( itype_id( "rope_6" ) );
    const auto rng = rng_get_engine();
    REQUIRE( valid_vehicle_harness( who, get_map(), *fixture.car, choice.position, *choice.harness ) );
    CHECK( rng_get_engine() == rng );
    CHECK( fixture.animal->has_effect( efftype_id( "tied" ) ) );
    const auto request = control_request( fixture, who, choice );
    fixture.run( who, request );
    CHECK( fixture.animal->has_effect( efftype_id( "harnessed" ) ) );
    CHECK_FALSE( fixture.animal->has_effect( efftype_id( "tied" ) ) );
    CHECK( fixture.animal->pos_abs() == choice.position );
    CHECK_FALSE( fixture.animal->tied_item );
    CHECK( who.amount_of( itype_id( "rope_6" ) ) == operator_rope + 1 );
    CHECK( get_avatar().amount_of( itype_id( "rope_6" ) ) == host_rope );
    fixture.run( who, request );
    CHECK( who.amount_of( itype_id( "rope_6" ) ) == operator_rope + 1 );
}


TEST_CASE( "owned_harness_rejects_changed_animals_hardware_and_occupied_positions",
           "[multiplayer][vehicle_harness_owned]" )
{
    owned_harness_fixture fixture;
    npc &who = fixture.remote();
    fixture.prepare( who );
    auto choice = fixture.choice( who );
    const std::string invalid = GENERATE( "animal", "part", "position", "hostile", "occupied" );
    if( invalid == "animal" ) {
        ++choice.harness->animal;
    } else if( invalid == "part" ) {
        ++choice.harness->part;
    } else if( invalid == "position" ) {
        choice.harness->animal_position += tripoint( 1, 0, 0 );
    } else if( invalid == "hostile" ) {
        fixture.animal->friendly = 0;
    } else {
        get_avatar().setpos( get_map(), get_map().get_bub( choice.position ) );
    }
    const auto position = fixture.animal->pos_abs();
    const auto rng = rng_get_engine();
    fixture.run( who, control_request( fixture, who, choice ) );
    CHECK( fixture.animal->pos_abs() == position );
    CHECK( fixture.animal->has_effect( efftype_id( "tied" ) ) );
    CHECK_FALSE( fixture.animal->has_effect( efftype_id( "harnessed" ) ) );
    CHECK( fixture.animal->tied_item );
    CHECK( who.amount_of( itype_id( "rope_6" ) ) == 0 );
    CHECK( rng_get_engine() == rng );
}


TEST_CASE( "client_harness_selection_cannot_move_the_animal_or_take_its_rope",
           "[multiplayer][vehicle_harness_owned]" )
{
    owned_harness_fixture fixture;
    avatar &who = get_avatar();
    fixture.prepare( who );
    const auto choice = fixture.choice( who );
    const auto origin = fixture.animal->pos_abs();
    cata_mp::set_client_mode( true );
    REQUIRE( cata_mp::client_vehicle_control( choice ) );
    who.mind().activity.do_turn( who );
    CHECK( fixture.animal->pos_abs() == origin );
    CHECK( fixture.animal->has_effect( efftype_id( "tied" ) ) );
    CHECK_FALSE( fixture.animal->has_effect( efftype_id( "harnessed" ) ) );
    CHECK( fixture.animal->tied_item );
    CHECK( who.amount_of( itype_id( "rope_6" ) ) == 0 );
}


TEST_CASE( "owned_bionic_weapon_uses_the_operators_disposition_and_restores_its_binding",
           "[multiplayer][mp_bionic_weapon]" )
{
    reload_fixture fixture;
    npc &who = fixture.remote();
    avatar &host = get_avatar();
    const bionic_id id( "bio_claws" );
    const unsigned int uid = prepare_targeted_bionic( who, id );
    who.set_wielded_item( item( itype_id( "hammer" ) ) );
    host.set_wielded_item( item( itype_id( "wrench" ) ) );
    const int64_t held = who.get_wielded_item()->uid().get_value();
    const auto power = who.get_power_level();
    const auto host_power = host.get_power_level();
    const std::string request = fixture.request( who, "start", [&]( JsonOut & out ) {
        out.member( "kind", "bionic_activation" );
        out.member( "bionic_uid", uid );
        out.member( "bionic_type", id );
        out.member( "weapon", held );
        out.member( "unwield" );
        out.start_object();
        out.member( "action", "drop" );
        out.member( "container", 0 );
        out.member( "pocket", 0 );
        out.end_object();
    } );
    const std::string reply = fixture.run( who, request );
    REQUIRE( ccb::domains::character::is_using_bionic_weapon( who ) );
    CHECK( ccb::domains::character::get_weapon_bionic_uid( who ) == uid );
    CHECK( who.get_power_level() == power - id->power_activate );
    REQUIRE( host.get_wielded_item() );
    CHECK( host.get_wielded_item()->typeId() == itype_id( "wrench" ) );
    CHECK( host.get_power_level() == host_power );
    const auto rng = rng_get_engine();
    fixture.run( who, request );
    CHECK( who.get_power_level() == power - id->power_activate );
    CHECK( rng_get_engine() == rng );

    // Body projections can precede the inventory ACK on the other channel.
    std::ostringstream turn;
    JsonOut turn_out( turn );
    who.store_turn_state( turn_out );
    host.load_turn_state( json_loader::from_string( turn.str() ).get_object() );
    CHECK( ccb::domains::character::get_weapon_bionic_uid( host ) == uid );
    REQUIRE( host.get_wielded_item() );
    CHECK( host.get_wielded_item()->typeId() == itype_id( "wrench" ) );

    cata_mp::set_client_mode( true );
    player_activity presentation{ invoke_item_activity_actor( item_location(), std::string() ) };
    presentation.set_execution( activity_execution::presentation );
    host.assign_activity( presentation );
    auto &view = g->multiplayer_session().client_inventory_activity;
    view.active = true;
    view.pending_request = fixture.sequence;
    REQUIRE( cata_mp::client_apply_message( reply ) );
    cata_mp::client_update_inventory_activity_view();
    REQUIRE( ccb::domains::character::is_using_bionic_weapon( host ) );
    CHECK( ccb::domains::character::get_weapon_bionic_uid( host ) == uid );
    CHECK( rng_get_engine() == rng );
    cata_mp::set_client_mode( false );

    std::ostringstream encoded;
    JsonOut out( encoded );
    ccb::domains::character::store_player_state( who,  out );
    host.load_player_state( json_loader::from_string( encoded.str() ).get_object() );
    CHECK( ccb::domains::character::is_using_bionic_weapon( host ) );
    CHECK( ccb::domains::character::get_weapon_bionic_uid( host ) == uid );
    CHECK( rng_get_engine() == rng );
    REQUIRE( host.deactivate_bionic( **host.find_bionic_by_uid( uid ) ) );
    CHECK_FALSE( host.get_wielded_item() );
    CHECK_FALSE( ccb::domains::character::is_using_bionic_weapon( host ) );
    CHECK( ccb::domains::character::is_using_bionic_weapon( who ) );
}


TEST_CASE( "owned_bionic_weapon_rejects_changed_hands_before_activation",
           "[multiplayer][mp_bionic_weapon]" )
{
    reload_fixture fixture;
    npc &who = fixture.remote();
    const bionic_id id( "bio_claws" );
    const unsigned int uid = prepare_targeted_bionic( who, id );
    who.set_wielded_item( item( itype_id( "hammer" ) ) );
    bionic_activation_choices choice;
    choice.weapon = who.get_wielded_item()->uid().get_value();
    choice.unwield = item_disposition{ "drop", 0, 0 };
    const bool invalid_disposition = GENERATE( false, true );
    if( invalid_disposition ) {
        choice.unwield->action = "invalid";
    } else {
        who.set_wielded_item( item( itype_id( "hammer" ) ) );
    }
    const auto power = who.get_power_level();
    const auto rng = rng_get_engine();
    CHECK_FALSE( execute_owned_bionic_action( who, uid, id, choice ) );
    CHECK_FALSE( ccb::domains::character::has_active_bionic( who,  id ) );
    CHECK( who.get_power_level() == power );
    CHECK( rng_get_engine() == rng );
    REQUIRE( who.get_wielded_item() );
    CHECK( who.get_wielded_item()->typeId() == itype_id( "hammer" ) );
}


TEST_CASE( "owned_bionic_teleport_moves_only_its_operator_and_does_not_repeat",
           "[multiplayer][mp_bionic_weapon]" )
{
    reload_fixture fixture;
    npc &who = fixture.remote();
    const bionic_id id( "bio_teleport" );
    const unsigned int uid = prepare_targeted_bionic( who, id );
    ccb::domains::character::set_max_power_level( who,  id->power_activate + 100_kJ );
    who.set_power_level( who.get_max_power_level() );
    const auto origin = who.pos_abs();
    const auto host_position = get_avatar().pos_abs();
    const auto host_power = get_avatar().get_power_level();
    const auto power = who.get_power_level();
    const auto request = bionic_switch_request( fixture, who, uid, id, true );
    fixture.run( who, request );
    CHECK( who.pos_abs() != origin );
    CHECK( who.get_power_level() == power - id->power_activate );
    CHECK( get_avatar().pos_abs() == host_position );
    CHECK( get_avatar().get_power_level() == host_power );
    const auto destination = who.pos_abs();
    const auto rng = rng_get_engine();
    fixture.run( who, request );
    CHECK( who.pos_abs() == destination );
    CHECK( rng_get_engine() == rng );
}


TEST_CASE( "owned_spell_waits_for_its_caster_and_finishes_once_after_save_restore",
           "[multiplayer][mp_spell_owned]" )
{
    reload_fixture fixture;
    npc &who = fixture.remote();
    avatar &host = get_avatar();
    const spell_id id( "test_eoc_spell" );
    spell &selected = prepare_owned_test_spell( who, id );
    // This test casts at the operator. Guarantee success while keeping the
    // native hit survivable so the server can send the resulting spellbook.
    who.set_int_base( character_max_int );
    selected.set_level( who, 12 );
    REQUIRE( selected.spell_fail( who ) == 0.0f );
    const int mana = who.progression().magic->available_mana();
    const int cost = selected.energy_cost( who );
    const int health = who.get_hp();
    const int host_health = host.get_hp();
    const int host_mana = host.progression().magic->available_mana();
    reload_events events;
    fixture.run( who, fixture.request( who, "start", [&]( JsonOut & out ) {
        out.member( "kind", "spell" );
        out.member( "spell", id );
    } ) );
    finish_owned_casting_time( fixture, who );
    CHECK( events.finishes == 0 );
    CHECK( who.progression().magic->available_mana() == mana );
    CHECK( who.get_hp() == health );
    save_reload_activity( who );
    const auto rng_before_choice = rng_get_engine();
    who.set_moves( 100 );
    fixture.run( who, fixture.request( who, "step" ) );
    CHECK( rng_get_engine() == rng_before_choice );
    CHECK( events.finishes == 0 );

    const int64_t host_casting_revision = fixture.inventory.revision;
    spell_casting_choice choice;
    choice.target = who.pos_abs();
    const std::string request = fixture.request( who, "choose", [&]( JsonOut & out ) {
        out.member( "spell_choice", choice );
    } );
    const int64_t choice_request = fixture.sequence;
    const std::string reply = fixture.run( who, request );
    REQUIRE( fixture.inventory.revision > host_casting_revision );
    REQUIRE_FALSE( reply.empty() );
    CHECK_FALSE( who.mind().activity );
    CHECK( events.finishes == 1 );
    CHECK( who.progression().magic->available_mana() == mana - cost );
    CHECK( who.get_hp() < health );
    CHECK( host.get_hp() == host_health );
    CHECK( host.progression().magic->available_mana() == host_mana );
    const int settled_health = who.get_hp();
    const auto settled_rng = rng_get_engine();
    fixture.run( who, request );
    CHECK( events.finishes == 1 );
    CHECK( who.get_hp() == settled_health );
    CHECK( rng_get_engine() == settled_rng );

    // Apply the real reply to a frontend with a different learned spellbook.
    host.progression().magic->learn_spell( spell_id( "test_spell_pew" ), host, true );
    cata_mp::set_client_mode( true );
    player_activity presentation{ invoke_item_activity_actor( item_location(), std::string() ) };
    presentation.set_execution( activity_execution::presentation );
    host.assign_activity( presentation );
    auto &view = g->multiplayer_session().client_inventory_activity;
    view.active = true;
    view.pending_request = choice_request;
    const auto rng_before_apply = rng_get_engine();
    REQUIRE( cata_mp::client_apply_message( reply ) );
    REQUIRE( cata_mp::is_client_mode() );
    REQUIRE( host.progression().magic->knows_spell( id ) );
    CHECK_FALSE( host.progression().magic->knows_spell( spell_id( "test_spell_pew" ) ) );
    CHECK( host.progression().magic->get_spell( id ).xp() == who.progression().magic->get_spell(
               id ).xp() );
    CHECK( rng_get_engine() == rng_before_apply );
    cata_mp::set_client_mode( false );
}


TEST_CASE( "owned_spell_rejects_unlearned_and_stale_targets_without_spending_resources",
           "[multiplayer][mp_spell_owned]" )
{
    reload_fixture fixture;
    npc &who = fixture.remote();
    const spell_id id( "test_eoc_spell" );
    const int initial_mana = who.progression().magic->available_mana();
    const auto initial_rng = rng_get_engine();
    fixture.run( who, fixture.request( who, "start", [&]( JsonOut & out ) {
        out.member( "kind", "spell" );
        out.member( "spell", id );
        out.member( "always_succeeds", true );
        out.member( "fake_spell_level", 20 );
    } ) );
    CHECK_FALSE( who.mind().activity );
    CHECK( who.progression().magic->available_mana() == initial_mana );
    CHECK( rng_get_engine() == initial_rng );

    prepare_owned_test_spell( who, id );
    fixture.run( who, fixture.request( who, "start", [&]( JsonOut & out ) {
        out.member( "kind", "spell" );
        out.member( "spell", id );
    } ) );
    finish_owned_casting_time( fixture, who );
    const int mana = who.progression().magic->available_mana();
    const auto rng = rng_get_engine();
    spell_casting_choice choice;
    choice.target = get_avatar().pos_abs();
    who.set_moves( 100 );
    fixture.run( who, fixture.request( who, "choose", [&]( JsonOut & out ) {
        out.member( "spell_choice", choice );
    } ) );
    REQUIRE( who.mind().activity );
    CHECK( who.progression().magic->available_mana() == mana );
    CHECK( rng_get_engine() == rng );
    who.set_moves( 0 );
    fixture.run( who, fixture.request( who, "cancel" ) );
    CHECK_FALSE( who.mind().activity );
    CHECK( who.progression().magic->available_mana() == mana );
}


TEST_CASE( "spell_component_choices_keep_the_native_zero_radius_and_shared_quantity_budget",
           "[multiplayer][mp_spell_owned]" )
{
    reload_fixture fixture;
    npc &who = fixture.remote();
    spell selected( spell_id( "test_spell_json" ) );
    REQUIRE( selected.has_components() );
    item_location rag = get_map().add_item_or_charges_ret_loc(
                            who.pos_bub() + tripoint::east, item( itype_id( "test_rag" ) ) );
    spell_casting_choice choice;
    choice.components.push_back( { usage_from::map, selected.components().get_components().front().front() } );
    const auto rng = rng_get_engine();
    CHECK_FALSE( valid_spell_casting_choice( who, selected, choice, false, true ) );
    REQUIRE( rag );
    CHECK( rng_get_engine() == rng );
    rag.remove_item();
    get_map().add_item_or_charges( who.pos_bub(), item( itype_id( "test_rag" ) ) );
    REQUIRE( valid_spell_casting_choice( who, selected, choice, false, true ) );
    CHECK( rng_get_engine() == rng );
    consume_spell_casting_components( who, choice );
    CHECK_FALSE( valid_spell_casting_choice( who, selected, choice, false, true ) );

    who.i_add( item( itype_id( "test_rag" ) ) );
    choice.components.front().use_from = usage_from::player;
    choice.components.front().comp.count = 0;
    CHECK_FALSE( valid_spell_casting_choice( who, selected, choice, false, true ) );
    CHECK( who.has_amount( itype_id( "test_rag" ), 1 ) );
}


TEST_CASE( "spellbook_callbacks_run_once_for_the_requesting_player_and_views_keep_temporary_modifiers",
           "[multiplayer][mp_spell_owned]" )
{
    reload_fixture fixture;
    npc &who = fixture.remote();
    const spell_id id( "test_eoc_spell" );
    prepare_owned_test_spell( who, id ).set_message( no_translation( "Casting snapshot message" ) );
    prepare_owned_test_spell( get_avatar(), id );
    class spellbook_events : public event_subscriber
    {
            Character &owner;
        public:
            using event_subscriber::notify;

            int count = 0;
            explicit spellbook_events( Character &who ) : owner( who ) {
                get_event_bus().subscribe( this );
            }
            void notify( const cata::event &event ) override {
                if( event.type() == event_type::opens_spellbook &&
                    event.get<character_id>( "character" ) == owner.getID() ) {
                    ++count;
                    owner.progression().magic->caster_level_adjustment = 3;
                }
            }
    } events( who );
    const std::string request = fixture.request( who, "start", [&]( JsonOut & out ) {
        out.member( "kind", "spellbook" );
        out.member( "recast", false );
    } );
    const std::string reply = fixture.run( who, request );
    CHECK( events.count == 1 );
    CHECK( who.progression().magic->get_spell( id ).get_temp_level_adjustment() == 3 );
    CHECK( get_avatar().progression().magic->get_spell( id ).get_temp_level_adjustment() == 0 );
    fixture.run( who, request );
    CHECK( events.count == 1 );
    cata_mp::set_client_mode( true );
    player_activity presentation{ invoke_item_activity_actor( item_location(), std::string() ) };
    presentation.set_execution( activity_execution::presentation );
    get_avatar().assign_activity( presentation );
    auto &view = g->multiplayer_session().client_inventory_activity;
    view.active = true;
    view.pending_request = fixture.sequence;
    const auto rng = rng_get_engine();
    REQUIRE( cata_mp::client_apply_message( reply ) );
    CHECK( view.spellbook_ready );
    CHECK( get_avatar().progression().magic->get_spell( id ).get_temp_level_adjustment() == 3 );
    CHECK( get_avatar().progression().magic->get_spell( id ).message() == "Casting snapshot message" );
    CHECK( events.count == 1 );
    CHECK( rng_get_engine() == rng );
    cata_mp::set_client_mode( false );
}


TEST_CASE( "client_spell_selection_does_not_cast_or_open_the_authoritative_spellbook",
           "[multiplayer][mp_spell_owned]" )
{
    reload_fixture fixture;
    avatar &who = get_avatar();
    const spell_id id( "test_eoc_spell" );
    spell &selected = prepare_owned_test_spell( who, id );
    const int mana = who.progression().magic->available_mana();
    const int health = who.get_hp();
    const auto rng = rng_get_engine();
    reload_events events;
    cata_mp::set_client_mode( true );
    REQUIRE( who.cast_spell( selected, false, std::nullopt ) );
    REQUIRE( cata_mp::inventory_activity_view( who.mind().activity ) );
    who.mind().activity.do_turn( who );
    CHECK( who.progression().magic->available_mana() == mana );
    CHECK( who.get_hp() == health );
    CHECK( events.starts == 0 );
    CHECK( events.finishes == 0 );
    CHECK( rng_get_engine() == rng );
    cata_mp::set_client_mode( false );
}


TEST_CASE( "bionic_spells_wait_for_the_operators_target_instead_of_using_npc_ai",
           "[multiplayer][mp_spell_owned]" )
{
    reload_fixture fixture;
    npc &who = fixture.remote();
    avatar &host = get_avatar();
    host.setpos( get_map(), who.pos_bub() + tripoint::east );
    const bionic_id id( "bio_taser" );
    const unsigned int uid = prepare_targeted_bionic( who, id );
    const auto power = who.get_power_level();
    const auto host_power = host.get_power_level();
    fixture.run( who, fixture.request( who, "start", [&]( JsonOut & out ) {
        out.member( "kind", "bionic_activation" );
        out.member( "bionic_uid", uid );
        out.member( "bionic_type", id );
    } ) );
    finish_owned_casting_time( fixture, who );
    const int health = host.get_hp();
    spell_casting_choice choice;
    choice.target = host.pos_abs();
    who.set_moves( 100 );
    fixture.run( who, fixture.request( who, "choose", [&]( JsonOut & out ) {
        out.member( "spell_choice", choice );
    } ) );
    CHECK_FALSE( who.mind().activity );
    CHECK( who.get_power_level() < power );
    CHECK( host.get_power_level() == host_power );
    CHECK( host.get_hp() < health );
}


TEST_CASE( "item_spell_completion_consumes_one_unit_and_rejects_a_lost_casting_item",
           "[multiplayer][mp_spell_owned]" )
{
    reload_fixture fixture;
    npc &who = fixture.remote();
    get_avatar().setpos( get_map(), who.pos_bub() + tripoint( 5, 0, 0 ) );
    who.progression().magic->set_mana( who.progression().magic->max_mana( who ) );
    item source_item( itype_id( "aspirin" ), calendar::turn, 2 );
    source_item.set_flag( flag_SINGLE_USE );
    item_location source = who.i_add( source_item );
    cast_spell_actor caster;
    caster.item_spell = spell_id( "test_eoc_spell" );
    caster.spell_level = 1;
    caster.no_fail = true;
    who.mind().activity.set_execution( activity_execution::authoritative );
    REQUIRE( caster.use( &who, *source, &get_map(), who.pos_bub() ) );
    finish_owned_casting_time( fixture, who );
    const int mana = who.progression().magic->available_mana();
    const int health = who.get_hp();
    const bool remove_source = GENERATE( false, true );
    if( remove_source ) {
        source.remove_item();
    }
    who.set_moves( 100 );
    spell_casting_choice choice;
    choice.target = who.pos_abs();
    fixture.run( who, fixture.request( who, "choose", [&]( JsonOut & out ) {
        out.member( "spell_choice", choice );
    } ) );
    CHECK_FALSE( who.mind().activity );
    if( remove_source ) {
        CHECK( who.progression().magic->available_mana() == mana );
        CHECK( who.get_hp() == health );
    } else {
        REQUIRE( source );
        CHECK( source->charges == 1 );
        CHECK( who.get_hp() < health );
    }
}


TEST_CASE( "owned_metal_cutting_reloads_bills_only_operator_and_cancels_competing_work",
           "[mp_inventory_activity][metal_cutting_owned]" )
{
    const bool torch = GENERATE( false, true );
    CAPTURE( torch );
    reload_fixture fixture;
    map &here = get_map();
    npc &who = fixture.remote();
    bind_feedback_player( who, 'a', 701 );
    avatar &host = get_avatar();
    host.setpos( here, tripoint_bub_ms( 62, 60, 0 ) );
    const item_location tool = equip_cutting_tool( who, torch );
    const item_location host_tool = equip_cutting_tool( host, torch );
    const tripoint_bub_ms target( 61, 60, 0 );
    here.furn_set( target, furn_str_id( torch ? "test_f_oxytorch2" : "test_f_boltcut2" ) );
    const auto request = cutting_request( fixture, who, tool, torch, here.get_abs( target ) );
    fixture.run( who, request );
    REQUIRE( who.mind().activity );
    CHECK( who.mind().activity.execution() == activity_execution::authoritative );
    const int initial_work = who.mind().activity.moves_left;
    fixture.run( who, request );
    CHECK( who.mind().activity.moves_left == initial_work );
    save_reload_activity( who );

    REQUIRE( execute_owned_item_activation( host, host_tool, torch ? "OXYTORCH" : "BOLTCUTTERS",
                                            here.get_abs( target ), false, false ) );
    REQUIRE( host.mind().activity );
    const auto fuel = tool->ammo_remaining();
    const auto host_fuel = host_tool->ammo_remaining();
    const int host_moves = host.get_moves();
    who.mind().activity.moves_left = 1;
    who.set_moves( 100 );
    const auto finish = fixture.request( who, "step" );
    fixture.run( who, finish );
    CHECK_FALSE( who.mind().activity );
    const auto result = furn_str_id( torch ? "test_f_oxytorch1" : "test_f_boltcut1" ).id();
    CHECK( here.furn( target ) == result );
    CHECK( tool->ammo_remaining() == fuel - ccb::domains::items::ammo_required( *( tool ) ) );
    CHECK( host_tool->ammo_remaining() == host_fuel );
    CHECK( host.get_moves() == host_moves );
    const auto after_rng = rng_get_engine();
    fixture.run( who, finish );
    CHECK( here.furn( target ) == result );
    CHECK( rng_get_engine() == after_rng );
    host.mind().activity.moves_left = 1;
    host.set_moves( 100 );
    host.mind().activity.do_turn( host );
    CHECK_FALSE( host.mind().activity );
    CHECK( here.furn( target ) == result );
    CHECK( host_tool->ammo_remaining() == host_fuel );
}


TEST_CASE( "owned_metal_cutting_revalidates_saved_source_surface_range_and_tool_method",
           "[mp_inventory_activity][metal_cutting_owned]" )
{
    const bool torch = GENERATE( false, true );
    const std::string change = GENERATE( "source", "surface", "range", "transformed" );
    CAPTURE( torch, change );
    reload_fixture fixture;
    map &here = get_map();
    npc &who = fixture.remote();
    bind_feedback_player( who, 'a', 701 );
    item_location tool = equip_cutting_tool( who, torch );
    const tripoint_bub_ms target( 61, 60, 0 );
    here.furn_set( target, furn_str_id( torch ? "test_f_oxytorch2" : "test_f_boltcut2" ) );
    fixture.run( who, cutting_request( fixture, who, tool, torch, here.get_abs( target ) ) );
    REQUIRE( who.mind().activity );
    save_reload_activity( who );
    if( change == "source" ) {
        item replacement( tool->typeId() );
        if( torch ) {
            replacement.ammo_set( itype_id( "oxyacetylene" ) );
        }
        who.set_wielded_item( std::move( replacement ) );
        tool = who.get_wielded_item();
    } else if( change == "surface" ) {
        here.furn_set( target, furn_str_id( torch ? "test_f_oxytorch3" : "test_f_boltcut3" ) );
    } else if( change == "range" ) {
        who.setpos( here, tripoint_bub_ms( 60, 62, 0 ) );
    } else {
        tool->convert( itype_id( "rock" ) );
    }
    const auto fuel = tool->ammo_remaining();
    const auto surface = here.furn( target );
    who.mind().activity.moves_left = 1;
    who.set_moves( 100 );
    fixture.run( who, fixture.request( who, "step" ) );
    CHECK_FALSE( who.mind().activity );
    CHECK( here.furn( target ) == surface );
    CHECK( tool->ammo_remaining() == fuel );
}


TEST_CASE( "owned_torch_uses_an_in_place_ground_source_and_requires_operator_glare_protection",
           "[mp_inventory_activity][metal_cutting_owned]" )
{
    reload_fixture fixture;
    map &here = get_map();
    npc &who = fixture.remote();
    bind_feedback_player( who, 'a', 701 );
    const auto host_tool = equip_cutting_tool( get_avatar(), true );
    item torch( itype_id( "oxy_torch" ) );
    torch.ammo_set( itype_id( "oxyacetylene" ) );
    item &placed = here.add_item_or_charges( who.pos_bub( here ), std::move( torch ) );
    const item_location source( map_cursor( get_map(), who.pos_abs() ), &placed );
    REQUIRE( ccb::domains::items::ammo_sufficient( *( source ),  &who ) );
    const tripoint_bub_ms target( 61, 60, 0 );
    here.furn_set( target, furn_str_id( "test_f_oxytorch2" ) );
    // The host's welding protection must never authorize the other player.
    fixture.run( who, cutting_request( fixture, who, source, true, here.get_abs( target ) ) );
    CHECK_FALSE( who.mind().activity );
    REQUIRE( who.wear_item( item( itype_id( "test_goggles_welding" ) ), false ) );
    who.set_moves( 1000 );
    fixture.run( who, cutting_request( fixture, who, source, true, here.get_abs( target ) ) );
    REQUIRE( who.mind().activity );
    CHECK( locate_cutting_tool( who, placed ) == source );
    CHECK_FALSE( who.has_item( placed ) );
    save_reload_activity( who );
    const auto fuel = source->ammo_remaining();
    const auto host_fuel = host_tool->ammo_remaining();
    who.mind().activity.moves_left = 1;
    who.set_moves( 100 );
    fixture.run( who, fixture.request( who, "step" ) );
    CHECK_FALSE( who.mind().activity );
    CHECK( here.furn( target ) == furn_str_id( "test_f_oxytorch1" ).id() );
    CHECK( source->ammo_remaining() == fuel - ccb::domains::items::ammo_required( *( source ) ) );
    CHECK( host_tool->ammo_remaining() == host_fuel );
}
