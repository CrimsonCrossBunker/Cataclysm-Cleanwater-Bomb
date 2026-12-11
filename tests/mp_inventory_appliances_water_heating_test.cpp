#include "mp_inventory_test_helpers.h"

using namespace mp_inventory_test;


TEST_CASE( "owned_washer_uses_operator_supplies_and_never_duplicates_start_costs",
           "[multiplayer][vehicle_appliance_owned]" )
{
    appliance_fixture fixture;
    npc &who = fixture.remote();
    auto &recipient = bind_feedback_player( who, 'a', 701 );
    vehicle &target = electronic_vehicle( who );
    const int machine = install_test_appliance( who, target, "washing_machine" );
    fill_appliance_water( target );
    add_dirty_cargo( target, machine );
    who.i_add( item( itype_id( "detergent" ), calendar::turn, 10 ) );
    // Adding supplies can wield them and spend the fixture's initial moves.
    who.set_moves( 100 );
    get_avatar().i_add( item( itype_id( "detergent" ), calendar::turn, 20 ) );
    const auto rng = rng_get_engine();
    const auto query = query_vehicle_appliance( who, get_map(), target,
        target.abs_part_pos( target.part( machine ) ),
        target.part( machine ).get_base().uid().get_value() );
    REQUIRE( query );
    REQUIRE( query->appliance );
    REQUIRE( query->appliance->detergent );
    REQUIRE( valid_vehicle_appliance_selection( who, get_map(), target, query->position,
            *query->appliance ) );
    CHECK_FALSE( target.part( machine ).enabled );
    CHECK( target.fuel_left( get_map(), itype_id( "water" ) ) == 100 );
    CHECK( who.charges_of( itype_id( "detergent" ) ) == 10 );
    CHECK( rng_get_engine() == rng );
    const auto request = control_request( fixture, who, *query );
    fixture.run( who, request );
    CHECK( target.part( machine ).enabled );
    CHECK( ccb::domains::items::age( target.get_items( target.part( machine ) ).only_item(), calendar::turn ) == 0_turns );
    CHECK( target.fuel_left( get_map(), itype_id( "water" ) ) == 76 );
    CHECK( who.charges_of( itype_id( "detergent" ) ) == 5 );
    CHECK( get_avatar().charges_of( itype_id( "detergent" ) ) == 20 );
    CHECK_FALSE( recipient.feedback.pending.empty() );
    fixture.run( who, request );
    // A new request with the same desired state is also a harmless no-op.
    fixture.run( who, control_request( fixture, who, *query ) );
    CHECK( target.fuel_left( get_map(), itype_id( "water" ) ) == 76 );
    CHECK( who.charges_of( itype_id( "detergent" ) ) == 5 );
    fixture.run( who, control_request( fixture, who, appliance_choice( who, target, machine,
            false ) ) );
    CHECK_FALSE( target.part( machine ).enabled );
    CHECK( who.charges_of( itype_id( "detergent" ) ) == 5 );
}


TEST_CASE( "owned_washer_rejects_forged_or_stale_choices_without_consuming_resources",
           "[multiplayer][vehicle_appliance_owned]" )
{
    appliance_fixture fixture;
    npc &who = fixture.remote();
    bind_feedback_player( who, 'a', 701 );
    vehicle &target = electronic_vehicle( who );
    const int machine = install_test_appliance( who, target, "washing_machine" );
    fill_appliance_water( target );
    add_dirty_cargo( target, machine );
    who.i_add( item( itype_id( "detergent" ), calendar::turn, 5 ) );
    // Adding supplies can wield them and spend the fixture's initial moves.
    who.set_moves( 100 );
    get_avatar().i_add( item( itype_id( "detergent" ), calendar::turn, 20 ) );
    auto choice = appliance_choice( who, target, machine, true, true );
    SECTION( "only the host has detergent" ) {
        who.use_charges( itype_id( "detergent" ), 5 );
    }
    SECTION( "wrong quantity" ) {
        choice.appliance->detergent->comp.count = 0;
    }
    SECTION( "wrong material" ) {
        choice.appliance->detergent->comp.type = itype_id( "water" );
    }
    SECTION( "invalid source" ) {
        choice.appliance->detergent->use_from = usage_from::none;
    }
    SECTION( "operator left" ) {
        who.setpos( get_map(), tripoint_bub_ms( 100, 100, 0 ) );
    }
    SECTION( "operator has no moves" ) {
        who.set_moves( 0 );
    }
    SECTION( "locked vehicle" ) {
        target.is_locked = true;
    }
    SECTION( "replacement machine" ) {
        const point_rel_ms mount = target.part( machine ).mount;
        ccb::domains::vehicles::topology::remove_part( target,  target.part( machine ) );
        REQUIRE( ccb::domains::vehicles::topology::install_part( target,  get_map(), mount, vpart_id( "washing_machine" ) ) >= 0 );
    }
    const int detergent = who.charges_of( itype_id( "detergent" ) );
    fixture.run( who, control_request( fixture, who, choice ) );
    CHECK_FALSE( target.part( machine ).enabled );
    CHECK( target.fuel_left( get_map(), itype_id( "water" ) ) == 100 );
    CHECK( who.charges_of( itype_id( "detergent" ) ) == detergent );
    CHECK( get_avatar().charges_of( itype_id( "detergent" ) ) == 20 );
}


TEST_CASE( "owned_dishwasher_preserves_content_rules_and_mixed_source_selection",
           "[multiplayer][vehicle_appliance_owned]" )
{
    appliance_fixture fixture;
    npc &who = fixture.remote();
    bind_feedback_player( who, 'a', 701 );
    vehicle &target = electronic_vehicle( who );
    const int machine = install_test_appliance( who, target, "dishwasher" );
    fill_appliance_water( target, itype_id( "water_clean" ) );
    const bool soft = GENERATE( false, true );
    add_dirty_cargo( target, machine, itype_id( soft ? "tshirt" : "bio_power_storage" ) );
    who.i_add( item( itype_id( "detergent" ), calendar::turn, 2 ) );
    // Adding supplies can wield them and spend the fixture's initial moves.
    who.set_moves( 100 );
    get_map().add_item_or_charges( who.pos_bub(), item( itype_id( "detergent" ), calendar::turn, 3 ) );
    fixture.run( who, control_request( fixture, who,
                                       appliance_choice( who, target, machine, true, true, usage_from::both ) ) );
    CHECK( target.part( machine ).enabled == !soft );
    CHECK( target.fuel_left( get_map(), itype_id( "water_clean" ) ) == ( soft ? 100 : 76 ) );
    CHECK( who.charges_of( itype_id( "detergent" ) ) == ( soft ? 2 : 0 ) );
    CHECK( get_map().i_at( who.pos_bub() ).empty() == !soft );
}


TEST_CASE( "owned_autoclave_preserves_sterilization_preconditions",
           "[multiplayer][vehicle_appliance_owned]" )
{
    appliance_fixture fixture;
    npc &who = fixture.remote();
    bind_feedback_player( who, 'a', 701 );
    vehicle &target = electronic_vehicle( who );
    const int machine = install_test_appliance( who, target, "autoclave" );
    fill_appliance_water( target );
    item cbm( itype_id( "bio_power_storage" ), calendar::turn );
    cbm.unset_flag( flag_FILTHY );
    cbm.unset_flag( flag_id( "NO_PACKED" ) );
    ccb::domains::items::set_age( cbm,  30_minutes, calendar::turn );
    bool valid = true;
    SECTION( "packed CBM" ) {}
    SECTION( "unpacked CBM" ) {
        cbm.set_flag( flag_id( "NO_PACKED" ) );
        valid = false;
    }
    SECTION( "filthy CBM" ) {
        cbm.set_flag( flag_FILTHY );
        valid = false;
    }
    REQUIRE( target.add_item( get_map(), target.part( machine ), cbm ) );
    fixture.run( who, control_request( fixture, who, appliance_choice( who, target, machine, true ) ) );
    CHECK( target.part( machine ).enabled == valid );
    CHECK( target.fuel_left( get_map(), itype_id( "water" ) ) == ( valid ? 92 : 100 ) );
    CHECK( ccb::domains::items::age( target.get_items( target.part( machine ) ).only_item(), calendar::turn ) ==
           ( valid ? 0_turns : 30_minutes ) );
}


TEST_CASE( "owned_cooker_checks_power_and_resets_nested_food_progress",
           "[multiplayer][vehicle_appliance_owned]" )
{
    appliance_fixture fixture;
    npc &who = fixture.remote();
    bind_feedback_player( who, 'a', 701 );
    vehicle &target = electronic_vehicle( who );
    const int machine = install_test_appliance( who, target, "app_electric_cooker" );
    item food( itype_id( "meat" ), calendar::turn );
    food.set_var( "cook_energy_done", "123" );
    item jar( itype_id( "jar_glass_sealed" ), calendar::turn );
    REQUIRE( jar.put_in( food, pocket_type::CONTAINER ).success() );
    REQUIRE( target.add_item( get_map(), target.part( machine ), jar ) );
    const bool powered = GENERATE( false, true );
    if( !powered ) {
        ccb::domains::vehicles::power_grid::discharge_battery( target,  get_map(), target.fuel_left( get_map(), itype_id( "battery" ) ) );
    }
    fixture.run( who, control_request( fixture, who, appliance_choice( who, target, machine, true ) ) );
    CHECK( target.part( machine ).enabled == powered );
    const item &stored = target.get_items( target.part( machine ) ).only_item();
    const item *raw = stored.all_items_top( pocket_type::CONTAINER ).front();
    CHECK( raw->get_var( "cook_energy_done" ) == ( powered ? "0" : "123" ) );
}


TEST_CASE( "owned_weather_station_start_and_cancel_reuse_native_timer",
           "[multiplayer][vehicle_appliance_owned]" )
{
    appliance_fixture fixture;
    npc &who = fixture.remote();
    bind_feedback_player( who, 'a', 701 );
    vehicle &target = electronic_vehicle( who );
    const int machine = install_test_appliance( who, target, "veh_mobile_weather_station" );
    const auto start = control_request( fixture, who, appliance_choice( who, target, machine, true ) );
    fixture.run( who, start );
    CHECK( target.part( machine ).enabled );
    REQUIRE( target.get_items( target.part( machine ) ).size() == 1 );
    CHECK( target.get_items( target.part( machine ) ).only_item().typeId() ==
           itype_id( "mws_weather_data_incomplete" ) );
    CHECK( ccb::domains::items::age( target.get_items( target.part( machine ) ).only_item(), calendar::turn ) == 0_turns );
    fixture.run( who, start );
    CHECK( target.get_items( target.part( machine ) ).size() == 1 );
    fixture.run( who, control_request( fixture, who, appliance_choice( who, target, machine,
            false ) ) );
    CHECK_FALSE( target.part( machine ).enabled );
}


TEST_CASE( "owned_boiler_outside_its_dimension_never_destroys_cargo",
           "[multiplayer][vehicle_appliance_owned]" )
{
    appliance_fixture fixture;
    npc &who = fixture.remote();
    bind_feedback_player( who, 'a', 701 );
    vehicle &target = electronic_vehicle( who );
    const int machine = install_test_appliance( who, target, "ap_nl_safehouse_boiler" );
    REQUIRE( target.add_item( get_map(), target.part( machine ), item( itype_id( "rock" ),
            calendar::turn ) ) );
    const int battery = target.fuel_left( get_map(), itype_id( "battery" ) );
    fixture.run( who, control_request( fixture, who, appliance_choice( who, target, machine, true ) ) );
    CHECK( target.get_items( target.part( machine ) ).size() == 1 );
    CHECK( target.fuel_left( get_map(), itype_id( "battery" ) ) == battery );
}


TEST_CASE( "native_appliance_callback_uses_owned_command_and_stable_hardware_identity",
           "[multiplayer][vehicle_appliance_owned]" )
{
    appliance_fixture fixture;
    avatar &who = get_avatar();
    vehicle &target = electronic_vehicle( who );
    const int machine = install_test_appliance( who, target, "washing_machine" );
    fill_appliance_water( target );
    add_dirty_cargo( target, machine );
    who.i_add( item( itype_id( "detergent" ), calendar::turn, 10 ) );
    // Adding supplies can wield them and spend the fixture's initial moves.
    who.set_moves( 100 );
    veh_menu menu( target, "appliances" );
    add_vehicle_appliance_menu( menu, get_map(), target,
                                target.abs_part_pos( target.part( machine ) ) );
    const auto entries = menu.get_items();
    REQUIRE( entries.size() == 1 );
    CHECK_FALSE( target.part( machine ).enabled );
    const bool removed = GENERATE( false, true );
    if( removed ) {
        ccb::domains::vehicles::topology::remove_part( target,  target.part( machine ) );
    }
    entries.front()._on_submit();
    CHECK( who.charges_of( itype_id( "detergent" ) ) == ( removed ? 10 : 5 ) );
    CHECK( target.fuel_left( get_map(), itype_id( "water" ) ) == ( removed ? 100 : 76 ) );
}


TEST_CASE( "owned_faucet_transfer_keeps_native_rate_save_and_exact_resource_counts",
           "[multiplayer][vehicle_water_owned]" )
{
    appliance_fixture fixture;
    npc &who = fixture.remote();
    bind_feedback_player( who, 'a', 701 );
    vehicle &target = electronic_vehicle( who );
    const int tap = install_test_appliance( who, target, "water_faucet" );
    const int tank = test_water_tank( target );
    const item_location bottle = who.i_add( item( itype_id( "bottle_plastic" ), calendar::turn ) );
    REQUIRE( bottle );
    who.set_moves( 100 );
    const auto choice = fill_water_choice( who, target, tap, tank, bottle );
    const auto rng = rng_get_engine();
    REQUIRE( valid_vehicle_water_selection( who, get_map(), target, choice.position, *choice.water ) );
    CHECK( rng_get_engine() == rng );
    const auto request = control_request( fixture, who, choice );
    fixture.run( who, request );
    REQUIRE( cata_mp::owns_inventory_activity( who ) );
    CHECK( who.mind().activity.id() == activity_id( "ACT_FILL_LIQUID" ) );
    CHECK( target.part( tank ).ammo_remaining() == 4 );
    CHECK( bottle->empty() );
    fixture.run( who, request );
    CHECK( target.part( tank ).ammo_remaining() == 4 );
    const std::string step = fixture.request( who, "step" );
    fixture.run( who, step );
    REQUIRE_FALSE( bottle->empty() );
    CHECK( bottle->only_item().charges == 1 );
    CHECK( target.part( tank ).ammo_remaining() == 3 );
    CHECK( who.get_moves() == 0 );
    CHECK( fixture.reload.refresh_observers );
    fixture.run( who, step );
    CHECK( target.part( tank ).ammo_remaining() == 3 );
    save_reload_activity( who );
    who.set_moves( 100000 );
    fixture.run( who, fixture.request( who, "step" ) );
    CHECK( target.part( tank ).ammo_remaining() == 2 );
    CHECK( bottle->only_item().charges == 2 );
    who.set_moves( 100 );
    fixture.run( who, fixture.request( who, "step" ) );
    CHECK_FALSE( who.mind().activity );
    CHECK( target.part( tank ).ammo_remaining() == 2 );
    CHECK( bottle->only_item().charges == 2 );
    CHECK_FALSE( get_avatar().mind().activity );
}


TEST_CASE( "owned_faucet_transfer_revalidates_access_and_source_each_turn",
           "[multiplayer][vehicle_water_owned]" )
{
    appliance_fixture fixture;
    npc &who = fixture.remote();
    vehicle &target = electronic_vehicle( who );
    const int tap = install_test_appliance( who, target, "water_faucet" );
    const int tank = test_water_tank( target );
    item_location bottle = who.i_add( item( itype_id( "bottle_plastic" ), calendar::turn ) );
    who.set_moves( 100 );
    fixture.run( who, control_request( fixture, who, fill_water_choice( who, target, tap, tank,
            bottle ) ) );
    REQUIRE( who.mind().activity );
    SECTION( "faucet removed" ) {
        ccb::domains::vehicles::topology::remove_part( target,  target.part( tap ) );
    }
    SECTION( "liquid replaced in same tank" ) {
        target.part( tank ).ammo_unset();
        target.part( tank ).ammo_set( itype_id( "water_clean" ), 4 );
    }
    SECTION( "operator left" ) {
        who.setpos( get_map(), tripoint_bub_ms( 100, 100, 0 ) );
    }
    SECTION( "destination no longer belongs to operator" ) {
        get_avatar().i_add( *bottle );
        bottle.remove_item();
    }
    SECTION( "cancel without moves" ) {
        who.set_moves( -5 );
        fixture.run( who, fixture.request( who, "cancel" ) );
    }
    fixture.run( who, fixture.request( who, "step" ) );
    CHECK_FALSE( who.mind().activity );
    CHECK( target.part( tank ).ammo_remaining() == 4 );
    if( bottle ) {
        CHECK( bottle->empty() );
    }
}


TEST_CASE( "owned_faucet_drinking_uses_remote_tank_and_only_operator_needs",
           "[multiplayer][vehicle_water_owned]" )
{
    appliance_fixture fixture;
    npc &who = fixture.remote();
    bind_feedback_player( who, 'a', 701 );
    vehicle &target = electronic_vehicle( who );
    const int tap = install_test_appliance( who, target, "water_faucet" );
    const int tank = test_water_tank( target );
    who.set_thirst( 100 );
    target.is_locked = true; // Native faucets remain accessible on a locked car.
    const std::string host = needs_state( get_avatar() );
    auto choice = water_choice( who, target, tap, tank, "drink" );
    fixture.run( who, control_request( fixture, who, choice ) );
    REQUIRE( cata_mp::owns_inventory_activity( who ) );
    CHECK( who.mind().activity.id() == activity_id( "ACT_CONSUME" ) );
    REQUIRE( who.mind().activity.moves_left > 0 );
    CHECK( target.part( tank ).ammo_remaining() == 4 );
    save_reload_activity( who );
    const bool removed = GENERATE( false, true );
    if( removed ) {
        ccb::domains::vehicles::topology::remove_part( target,  target.part( tap ) );
    }
    const auto completed = finish_consumption( who, &fixture );
    const auto &step = completed.request;
    REQUIRE_FALSE( who.mind().activity );
    CHECK( target.part( tank ).ammo_remaining() == ( removed ? 4 : 3 ) );
    CHECK( fixture.reload.refresh_observers );
    CHECK( needs_state( get_avatar() ) == host );
    const std::string after = needs_state( who );
    fixture.run( who, step );
    CHECK( needs_state( who ) == after );
    CHECK( target.part( tank ).ammo_remaining() == ( removed ? 4 : 3 ) );
}


TEST_CASE( "owned_vehicle_purification_is_atomic_and_replays_without_power_loss",
           "[multiplayer][vehicle_water_owned]" )
{
    appliance_fixture fixture;
    npc &who = fixture.remote();
    bind_feedback_player( who, 'a', 701 );
    vehicle &target = electronic_vehicle( who );
    const int tool = install_test_appliance( who, target, "water_purifier" );
    const int tank = test_water_tank( target, itype_id( "water" ), 100 );
    const bool frozen = GENERATE( false, true );
    if( frozen ) {
        item_location base = item_location::from_vehicle_part( vehicle_cursor( target, tank ) );
        ccb::domains::items::set_item_temperature( base->only_item(),  units::from_kelvin( 250 ) );
        REQUIRE( base->only_item().made_of( phase_id::SOLID ) );
    }
    const int cost = 100 * itype_id( "water_purifier" )->charges_to_use();
    ccb::domains::vehicles::power_grid::discharge_battery( target,  get_map(), INT_MAX );
    const bool enough = GENERATE( false, true );
    ccb::domains::vehicles::power_grid::charge_battery( target,  get_map(), enough ? cost : cost - 1 );
    const int battery = target.fuel_left( get_map(), itype_id( "battery" ) );
    REQUIRE( battery == ( enough ? cost : cost - 1 ) );
    const auto choice = water_choice( who, target, tool, tank, "purify" );
    const auto request = control_request( fixture, who, choice );
    fixture.run( who, request );
    CHECK( target.part( tank ).ammo_current() == itype_id( enough ? "water_clean" : "water" ) );
    CHECK( target.part( tank ).ammo_remaining() == 100 );
    CHECK( target.fuel_left( get_map(), itype_id( "battery" ) ) == ( enough ? 0 : battery ) );
    fixture.run( who, request );
    fixture.run( who, control_request( fixture, who, choice ) );
    CHECK( target.fuel_left( get_map(), itype_id( "battery" ) ) == ( enough ? 0 : battery ) );
    CHECK( target.part( tank ).ammo_remaining() == 100 );
}


TEST_CASE( "owned_vehicle_water_rejects_forged_hardware_sources_and_destinations",
           "[multiplayer][vehicle_water_owned]" )
{
    appliance_fixture fixture;
    npc &who = fixture.remote();
    vehicle &target = electronic_vehicle( who );
    const int tap = install_test_appliance( who, target, "water_faucet" );
    const int tank = test_water_tank( target );
    const item_location bottle = who.i_add( item( itype_id( "bottle_plastic" ), calendar::turn ) );
    who.set_moves( 100 );
    auto choice = fill_water_choice( who, target, tap, tank, bottle );
    SECTION( "missing hardware identity" ) {
        choice.water->tool = 0;
    }
    SECTION( "wrong liquid identity" ) {
        choice.water->liquid++;
    }
    SECTION( "tank is not faucet" ) {
        choice.water->tool = choice.water->tank;
    }
    SECTION( "no purifier" ) {
        choice.water->operation = "purify";
        choice.water->destination.reset();
    }
    SECTION( "different fuel in tank" ) {
        target.part( tank ).ammo_set( itype_id( "gasoline" ), 4 );
    }
    SECTION( "destination is source tank" ) {
        auto &to = *choice.water->destination;
        to.kind = LD_VEH;
        to.vehicle = target.uid().get_value();
        to.tank = choice.water->tank;
    }
    SECTION( "destination outside reach" ) {
        choice.water->destination->kind = LD_GROUND;
        choice.water->destination->position = who.pos_abs() + tripoint_rel_ms( 10, 10, 0 );
    }
    fixture.run( who, control_request( fixture, who, choice ) );
    CHECK_FALSE( who.mind().activity );
    CHECK( bottle->empty() );
    CHECK( target.part( tank ).ammo_remaining() == 4 );
}


TEST_CASE( "native_faucet_menu_uses_readonly_queries_and_owned_drinking",
           "[multiplayer][vehicle_water_owned]" )
{
    appliance_fixture fixture;
    avatar &who = get_avatar();
    vehicle &target = electronic_vehicle( who );
    const int tap = install_test_appliance( who, target, "water_faucet" );
    const int tank = test_water_tank( target );
    who.set_thirst( 100 );
    const auto rng = rng_get_engine();
    veh_menu menu( target, "water" );
    add_vehicle_water_menu( menu, get_map(), target, target.abs_part_pos( target.part( tap ) ) );
    const auto entries = menu.get_items();
    REQUIRE( entries.size() == 2 );
    CHECK( rng_get_engine() == rng );
    CHECK( target.part( tank ).ammo_remaining() == 4 );
    const bool removed = GENERATE( false, true );
    if( removed ) {
        ccb::domains::vehicles::topology::remove_part( target,  target.part( tap ) );
    }
    entries[1]._on_submit();
    CHECK( static_cast<bool>( who.mind().activity ) == !removed );
    CHECK( target.part( tank ).ammo_remaining() == 4 );
}


TEST_CASE( "legacy_actorless_liquid_save_still_executes_its_native_transfer",
           "[multiplayer][vehicle_water_owned]" )
{
    appliance_fixture fixture;
    avatar &who = get_avatar();
    vehicle &target = electronic_vehicle( who );
    install_test_appliance( who, target, "water_faucet" );
    const int tank = test_water_tank( target );
    item_location base = item_location::from_vehicle_part( vehicle_cursor( target, tank ) );
    const item_location bottle = who.i_add( item( itype_id( "bottle_plastic" ), calendar::turn ) );
    who.set_moves( 100 );
    liquid_dest_opt destination;
    destination.dest_opt = LD_ITEM;
    destination.item_loc = bottle;
    REQUIRE( liquid_handler::perform_liquid_transfer( g->runtime(), base->only_item(), nullptr,
            &target, tank, destination, true ) );
    REQUIRE( who.mind().activity.actor );
    std::ostringstream encoded;
    JsonOut out( encoded );
    who.mind().activity.serialize( out );
    JsonValue value = json_loader::from_string( encoded.str() );
    value.bind_world( &g->runtime() );
    player_activity restored;
    restored.deserialize( value.get_object() );
    who.mind().activity = std::move( restored );
    REQUIRE( who.mind().activity.id() == activity_id( "ACT_FILL_LIQUID" ) );
    REQUIRE( who.mind().activity.actor );
    CHECK( who.mind().activity.execution() == activity_execution::local );
    who.mind().activity.do_turn( who );
    REQUIRE_FALSE( bottle->empty() );
    CHECK( bottle->only_item().charges == 1 );
    CHECK( target.part( tank ).ammo_remaining() == 3 );
}


TEST_CASE( "mounted_heating_owns_food_power_duration_and_saved_completion",
           "[multiplayer][vehicle_heating_owned]" )
{
    appliance_fixture fixture;
    npc &who = fixture.remote();
    who.set_wielded_item( item( itype_id( "apple" ), calendar::turn, 2 ) );
    item_location food = who.get_wielded_item();
    ccb::domains::items::set_item_temperature( *(food),  units::from_kelvin( 280 ) );
    vehicle &target = electronic_vehicle( who );
    const auto choice = heating_choice( who, target, food );
    const std::string host = needs_state( get_avatar() );
    const units::mass mass = food->count_by_charges() ? food->weight( false, false ) / food->charges :
                             food->weight( false, false );
    const auto required = heating_requirements_for_weight( 0_gram, mass, food->volume( false, true,
        1 ) );
    const int battery = target.fuel_left( get_map(), itype_id( "battery" ) );
    const auto rng = rng_get_engine();
    CHECK( valid_vehicle_heating( who, get_map(), target, choice.position, *choice.heating ) );
    CHECK( rng_get_engine() == rng );
    const std::string start = control_request( fixture, who, choice );
    fixture.run( who, start );
    REQUIRE( is_vehicle_heating( who.mind().activity ) );
    CHECK( who.mind().activity.moves_total == required.time );
    CHECK( target.fuel_left( get_map(), itype_id( "battery" ) ) == battery );
    fixture.run( who, start );
    save_reload_activity( who );
    const auto completed = finish_vehicle_heating( fixture, who );
    CHECK_FALSE( who.mind().activity );
    CHECK( target.fuel_left( get_map(), itype_id( "battery" ) ) ==
           battery - required.ammo * itype_id( "hotplate" )->charges_to_use() );
    const auto hot = who.items_with( []( const item & it ) {
        return it.typeId() == itype_id( "apple" ) && it.has_own_flag( flag_HOT );
    } );
    REQUIRE( hot.size() == 1 );
    CHECK( hot.front()->count() == 1 );
    const int remaining = target.fuel_left( get_map(), itype_id( "battery" ) );
    fixture.run( who, completed.first );
    CHECK( target.fuel_left( get_map(), itype_id( "battery" ) ) == remaining );
    CHECK( needs_state( get_avatar() ) == host );
}


TEST_CASE( "mounted_heating_cancels_without_loss_when_inputs_or_access_change",
           "[multiplayer][vehicle_heating_owned]" )
{
    appliance_fixture fixture;
    npc &who = fixture.remote();
    item_location food = drinking_source( who );
    ccb::domains::items::set_item_temperature( *(food),  units::from_kelvin( 280 ) );
    vehicle &target = electronic_vehicle( who );
    const auto choice = heating_choice( who, target, food );
    fixture.run( who, control_request( fixture, who, choice ) );
    REQUIRE( is_vehicle_heating( who.mind().activity ) );
    // Resolve by stable identity without retaining a part pointer across mutation.
    int index = -1;
    for( const vpart_reference &entry : target.get_all_parts() ) {
        if( entry.part().get_base().uid().get_value() == choice.heating->part ) {
            index = entry.part_index();
        }
    }
    REQUIRE( index >= 0 );
    SECTION( "heater removed" ) {
        ccb::domains::vehicles::topology::remove_part( target,  target.part( index ) );
    }
    SECTION( "installed tool replaced" ) {
        target.get_tools( target.part( index ) ).clear();
        target.get_tools( target.part( index ) ).emplace_back(
            itype_id( "hotplate" ), calendar::turn, -1, &g->runtime() );
    }
    SECTION( "operator moved away" ) {
        who.setpos( get_map(), who.pos_bub() + tripoint_rel_ms( 5, 0, 0 ) );
    }
    SECTION( "power exhausted" ) {
        ccb::domains::vehicles::power_grid::discharge_battery( target,  get_map(), INT_MAX );
    }
    SECTION( "selected portion disappeared" ) {
        food->charges = 0;
    }
    SECTION( "cancel without moves" ) {
        who.set_moves( 0 );
        fixture.run( who, fixture.request( who, "cancel" ) );
    }
    const int battery = target.fuel_left( get_map(), itype_id( "battery" ) );
    const int charges = food->charges;
    if( who.mind().activity ) {
        who.set_moves( 100 );
        fixture.run( who, fixture.request( who, "step" ) );
    }
    CHECK_FALSE( who.mind().activity );
    CHECK( target.fuel_left( get_map(), itype_id( "battery" ) ) == battery );
    CHECK( food->charges == charges );
    CHECK_FALSE( food->has_own_flag( flag_HOT ) );
}


TEST_CASE( "mounted_heating_preserves_liquid_until_owner_choice_and_replays_without_duplication",
           "[multiplayer][vehicle_heating_owned]" )
{
    appliance_fixture fixture;
    npc &who = fixture.remote();
    item_location food = drinking_source( who );
    ccb::domains::items::set_item_temperature( *(food),  units::from_kelvin( 280 ) );
    vehicle &target = electronic_vehicle( who );
    const auto choice = heating_choice( who, target, food );
    fixture.run( who, control_request( fixture, who, choice ) );
    finish_vehicle_heating( fixture, who );
    REQUIRE( food->charges == 1 );
    REQUIRE( vehicle_heating_liquid( who.mind().activity ) );
    CHECK( vehicle_heating_liquid( who.mind().activity )->charges == 1 );
    CHECK( vehicle_heating_liquid( who.mind().activity )->has_own_flag( flag_HOT ) );
    const int battery = target.fuel_left( get_map(), itype_id( "battery" ) );
    save_reload_activity( who );
    const auto pending = vehicle_heating_liquid( who.mind().activity );
    REQUIRE( pending );
    item_location bottle = who.i_add( item( itype_id( "bottle_plastic" ) ) );
    unload_liquid_choice destination;
    destination.source = pending->uid().get_value();
    destination.kind = LD_ITEM;
    destination.container = capture_item_source( who, bottle );
    who.set_moves( 100 );
    const std::string request = fixture.request( who, "choose", [&]( JsonOut & out ) {
        out.member( "liquid", destination );
    } );
    fixture.run( who, request );
    REQUIRE_FALSE( who.mind().activity );
    REQUIRE_FALSE( bottle->empty() );
    CHECK( bottle->only_item().charges == 1 );
    CHECK( bottle->only_item().has_own_flag( flag_HOT ) );
    fixture.run( who, request );
    CHECK( bottle->only_item().charges == 1 );
    CHECK( target.fuel_left( get_map(), itype_id( "battery" ) ) == battery );
}


TEST_CASE( "mounted_heating_rejects_forged_requests_before_consuming_resources",
           "[multiplayer][vehicle_heating_owned]" )
{
    appliance_fixture fixture;
    npc &who = fixture.remote();
    item_location food = drinking_source( who );
    vehicle &target = electronic_vehicle( who );
    auto choice = heating_choice( who, target, food );
    SECTION( "wrong tool identity" ) {
        ++choice.heating->installed_tool;
    }
    SECTION( "missing hardware" ) {
        choice.heating->part = 0;
    }
    SECTION( "unavailable method" ) {
        choice.heating->method = "HEAT_ALL_ITEMS";
    }
    SECTION( "oversized portion" ) {
        choice.heating->items.front().second = 999;
    }
    SECTION( "duplicate item" ) {
        choice.heating->items.push_back( choice.heating->items.front() );
    }
    SECTION( "another player's item" ) {
        choice.heating->items.front().first = capture_item_source( get_avatar(),
            drinking_source( get_avatar() ) );
    }
    SECTION( "locked electric vehicle" ) {
        target.is_locked = true;
    }
    const int battery = target.fuel_left( get_map(), itype_id( "battery" ) );
    fixture.run( who, control_request( fixture, who, choice ) );
    CHECK_FALSE( who.mind().activity );
    CHECK( food->charges == 2 );
    CHECK( target.fuel_left( get_map(), itype_id( "battery" ) ) == battery );
}


TEST_CASE( "canceling_saved_heated_liquid_keeps_the_result_and_does_not_refund_spent_energy",
           "[multiplayer][vehicle_heating_owned]" )
{
    appliance_fixture fixture;
    npc &who = fixture.remote();
    item_location food = drinking_source( who );
    ccb::domains::items::set_item_temperature( *(food),  units::from_kelvin( 280 ) );
    vehicle &target = electronic_vehicle( who );
    const auto choice = heating_choice( who, target, food );
    fixture.run( who, control_request( fixture, who, choice ) );
    const auto completed = finish_vehicle_heating( fixture, who );
    REQUIRE( vehicle_heating_liquid( who.mind().activity ) );
    const int64_t output_id = vehicle_heating_liquid( who.mind().activity )->uid().get_value();
    const JsonValue view = json_loader::from_string( completed.second );
    const JsonObject state = view.get_object();
    state.allow_omitted_members();
    CHECK( state.get_int64( "liquid_source_uid" ) == output_id );
    save_reload_activity( who );
    const int battery = target.fuel_left( get_map(), itype_id( "battery" ) );
    who.set_moves( 0 );
    fixture.run( who, fixture.request( who, "cancel" ) );
    CHECK_FALSE( who.mind().activity );
    int spilled = 0;
    for( const item &it : get_map().i_at( who.pos_bub() ) ) {
        if( it.typeId() == itype_id( "water_clean" ) ) {
            spilled += it.charges;
            CHECK( it.has_own_flag( flag_HOT ) );
        }
    }
    CHECK( spilled == 1 );
    CHECK( food->charges == 1 );
    CHECK( target.fuel_left( get_map(), itype_id( "battery" ) ) == battery );
}


TEST_CASE( "legacy_portable_heating_actor_still_loads_and_finishes",
           "[vehicle_heating_owned]" )
{
    appliance_fixture fixture;
    npc &who = fixture.remote();
    REQUIRE( who.wear_item( item( itype_id( "backpack" ) ), false ).has_value() );
    who.set_wielded_item( item( itype_id( "hotplate" ), calendar::turn ) );
    item_location food = who.i_add( item( itype_id( "apple" ), calendar::turn, 1 ) );
    ccb::domains::items::set_item_temperature( *(food),  units::from_kelvin( 280 ) );
    heating_requirements required{ 0_ml, 0, 100 };
    heater source{ who.get_wielded_item(), false, 0, 0, {}, false };
    who.assign_activity( heat_activity_actor( {{food, 1}}, required, source ) );
    std::ostringstream encoded;
    JsonOut out( encoded );
    who.mind().activity.serialize( out );
    JsonValue value = json_loader::from_string( encoded.str() );
    value.bind_world( &g->runtime() );
    player_activity restored;
    restored.deserialize( value.get_object() );
    REQUIRE( dynamic_cast<heat_activity_actor *>( restored.actor.get() ) );
    CHECK_FALSE( is_vehicle_heating( restored ) );
    who.mind().activity = std::move( restored );
    who.set_moves( 100 );
    who.mind().activity.do_turn( who );
    CHECK_FALSE( who.mind().activity );
    CHECK( who.items_with( []( const item & it ) {
        return it.typeId() == itype_id( "apple" ) && it.has_own_flag( flag_HOT );
    } ).size() == 1 );
}


TEST_CASE( "item_source_search_range_remains_native_operation_owned",
           "[vehicle_heating_owned]" )
{
    appliance_fixture fixture;
    npc &who = fixture.remote();
    const tripoint_bub_ms location = who.pos_bub() + tripoint_rel_ms( 2, 0, 0 );
    item &placed = get_map().add_item_or_charges( location, item( itype_id( "apple" ), calendar::turn,
        1 ) );
    item_location source( map_cursor( get_map(), location ), &placed );
    const auto identity = capture_item_source( who, source );
    CHECK_FALSE( resolve_item_source( who, get_map(), identity ) );
    CHECK( resolve_item_source( who, get_map(), identity, 3 ) == source );
    // Ground items are shared by nearby players, but the range belongs to the
    // acting character and cannot be extended by a distant player's request.
    CHECK( resolve_item_source( get_avatar(), get_map(), identity, 3 ) == source );
    get_avatar().setpos( get_map(), who.pos_bub() + tripoint_rel_ms( 10, 0, 0 ) );
    CHECK_FALSE( resolve_item_source( get_avatar(), get_map(), identity, 3 ) );
}


TEST_CASE( "mounted_hotplate_charges_startup_once_and_preserves_legacy_position_handoff",
           "[multiplayer][vehicle_heating_owned]" )
{
    appliance_fixture fixture;
    npc &who = fixture.remote();
    item_location food = drinking_source( who );
    ccb::domains::items::set_item_temperature( *(food),  units::from_kelvin( 280 ) );
    vehicle &target = electronic_vehicle( who );
    const int gas_tank = install_test_appliance( who, target, "small_pressure_tank" );
    target.part( gas_tank ).ammo_set( itype_id( "propane" ), 1000 );
    REQUIRE( target.part( gas_tank ).ammo_remaining() == 1000 );
    const itype_id tool( "test_vehicle_hotplate_startup" );
    const auto choice = heating_choice( who, target, food, tool.str() );
    REQUIRE( choice.heating->method == "HOTPLATE" );
    const int before = target.fuel_left( get_map(), itype_id( "propane" ) );
    const int initial = ccb::domains::items::ammo_required( item( tool ) );
    REQUIRE( initial > 0 );
    const auto required = heating_requirements_for_weight( 0_gram,
        food->weight( false, false ) / food->charges, food->volume( false, true, 1 ) );
    const std::string start = control_request( fixture, who, choice );
    fixture.run( who, start );
    REQUIRE( is_vehicle_heating( who.mind().activity ) );
    CHECK( target.fuel_left( get_map(), itype_id( "propane" ) ) == before - initial );
    fixture.run( who, start );
    save_reload_activity( who );
    CHECK( target.fuel_left( get_map(), itype_id( "propane" ) ) == before - initial );
    finish_vehicle_heating( fixture, who );
    CHECK( target.fuel_left( get_map(), itype_id( "propane" ) ) ==
           before - initial - required.ammo * tool->charges_to_use() );
    who.cancel_activity();

    avatar &local = get_avatar();
    local.setpos( get_map(), get_map().get_bub( choice.position ) + tripoint_rel_ms( 0, 1, 0 ) );
    heating_requirements legacy_cost{ 0_ml, 0, 100 };
    heater old_source{ {}, false, 0, 0, {}, true };
    local.assign_activity( heat_activity_actor( {}, legacy_cost, old_source ) );
    REQUIRE( vehicle::use_vehicle_tool( target, &get_map(), get_map().get_bub( choice.position ),
                                        tool, true ) );
    REQUIRE( local.mind().activity.coords.size() == 1 );
    CHECK( local.mind().activity.coords.front() == choice.position );
}
