#include "mp_inventory_test_helpers.h"

using namespace mp_inventory_test;


TEST_CASE( "owned_portable_repair_keeps_choices_resources_and_saved_progress_with_its_player",
           "[multiplayer][repair_owned]" )
{
    appliance_fixture fixture;
    npc &who = fixture.remote();
    const item_location target = repair_fixture_target( who );
    const item_location tool = repair_fixture_tool( who );
    const std::string host_before = needs_state( get_avatar() );
    const std::string start = repair_start_request( fixture, who, tool );
    const std::string started = fixture.run( who, start );
    REQUIRE( repair_actor( who ).waiting );
    JsonValue response = json_loader::from_string( started );
    JsonObject data = response.get_object();
    data.allow_omitted_members();
    REQUIRE( data.has_object( "repair_prompt" ) );
    repair_activity_actor prompt;
    prompt.read( data.get_object( "repair_prompt" ) );
    CHECK( prompt.source.portable.path == repair_actor( who ).source.portable.path );
    fixture.run( who, start );
    CHECK( tool->ammo_remaining() == 1000 );
    const std::string choose = repair_choose_request( fixture, who, repair_choice( who, target ) );
    fixture.run( who, choose );
    REQUIRE_FALSE( repair_actor( who ).waiting );
    CHECK( who.mind().activity.moves_total == 100 );
    fixture.run( who, choose );
    save_reload_activity( who );
    who.set_moves( 100 );
    const std::string step = fixture.request( who, "step" );
    fixture.run( who, step );
    REQUIRE( repair_actor( who ).waiting );
    CHECK( target->damage() == itype::damage_scale );
    CHECK( who.charges_of( itype_id( "steel_chunk" ) ) == 9 );
    CHECK( tool->ammo_remaining() == 1000 - ccb::domains::items::ammo_required( *(tool) ) );
    fixture.run( who, step );
    CHECK( target->damage() == itype::damage_scale );
    CHECK( who.charges_of( itype_id( "steel_chunk" ) ) == 9 );
    CHECK( needs_state( get_avatar() ) == host_before );
    who.set_moves( 0 );
    fixture.run( who, fixture.request( who, "cancel" ) );
    CHECK_FALSE( who.mind().activity );
}


TEST_CASE( "repair_menu_keeps_the_selected_workpiece_across_remote_choices_and_save",
           "[multiplayer][repair_owned]" )
{
    appliance_fixture fixture;
    npc &who = fixture.remote();
    item_location target = repair_fixture_target( who );
    const item_location tool = repair_fixture_tool( who );
    const item_repair::repair_target workpiece = item_repair::capture_target( who, target );
    const auto start = fixture.request( who, "start", [&]( JsonOut & out ) {
        out.member( "kind", "repair_selected" );
        out.member( "tool", capture_item_source( who, tool ) );
        out.member( "method", "repair_metal" );
        out.member( "workpiece", workpiece );
    } );
    const std::string started = fixture.run( who, start );
    REQUIRE( repair_actor( who ).waiting );
    REQUIRE( repair_actor( who ).preferred_target );
    REQUIRE( repair_actor( who ).preferred_target->matches( workpiece.source ) );
    JsonValue result = json_loader::from_string( started );
    JsonObject response = result.get_object();
    response.allow_omitted_members();
    repair_activity_actor prompt;
    prompt.read( response.get_object( "repair_prompt" ) );
    REQUIRE( prompt.preferred_target );
    CHECK( prompt.preferred_target->matches( workpiece.source ) );

    item_location other = who.i_add( item( itype_id( "pot" ) ) );
    REQUIRE( other );
    other->set_damage( 2 * itype::damage_scale );
    other->set_degradation( 0 );
    who.invalidate_crafting_inventory();
    auto substituted = repair_choice( who, other );
    fixture.run( who, repair_choose_request( fixture, who, substituted ) );
    CHECK( repair_actor( who ).waiting );
    CHECK( target->damage() == 2 * itype::damage_scale );
    CHECK( other->damage() == 2 * itype::damage_scale );
    CHECK( tool->ammo_remaining() == 1000 );

    bool should_repair = true;
    SECTION( "original item" ) {
        fixture.run( who, repair_choose_request( fixture, who, repair_choice( who, target ) ) );
    }
    SECTION( "explicitly choose a different item" ) {
        substituted.change_target = true;
        fixture.run( who, repair_choose_request( fixture, who, substituted ) );
        CHECK_FALSE( repair_actor( who ).preferred_target );
    }
    SECTION( "selected item disappears after the choice" ) {
        fixture.run( who, repair_choose_request( fixture, who, repair_choice( who, target ) ) );
        target.remove_item();
        should_repair = false;
    }
    REQUIRE_FALSE( repair_actor( who ).waiting );
    save_reload_activity( who );
    who.set_moves( 100 );
    const std::string step = fixture.request( who, "step" );
    fixture.run( who, step );
    fixture.run( who, step );
    const bool changed_to_other = substituted.change_target;
    if( target ) {
        CHECK( target->damage() == ( changed_to_other ? 2 : 1 ) * itype::damage_scale );
    }
    CHECK( other->damage() == ( changed_to_other ? 1 : 2 ) * itype::damage_scale );
    CHECK( tool->ammo_remaining() == 1000 - ( should_repair ? ccb::domains::items::ammo_required( *(tool) ) : 0 ) );
    CHECK( who.charges_of( itype_id( "steel_chunk" ) ) == ( should_repair ? 9 : 10 ) );
    CHECK_FALSE( get_avatar().mind().activity );
}


TEST_CASE( "owned_repair_rejects_another_players_items_and_unavailable_material_choices",
           "[multiplayer][repair_owned]" )
{
    appliance_fixture fixture;
    npc &who = fixture.remote();
    const item_location target = repair_fixture_target( who );
    const item_location tool = repair_fixture_tool( who );
    fixture.run( who, repair_start_request( fixture, who, tool ) );
    auto choice = repair_choice( who, target );
    SECTION( "another player's target" ) {
        choice.target = capture_item_source( get_avatar(), repair_fixture_target( get_avatar() ) );
    }
    SECTION( "unrelated component type" ) {
        choice.material.comp.type = itype_id( "apple" );
    }
    SECTION( "unavailable nearby components" ) {
        choice.material.use_from = usage_from::map;
    }
    SECTION( "invalid repeat mode" ) {
        choice.repeat = 2;
    }
    SECTION( "refitting a rigid pot" ) {
        choice.repeat = static_cast<int>( repair_repeat::REFIT_ONCE );
    }
    const auto random_before = rng_get_engine();
    fixture.run( who, repair_choose_request( fixture, who, choice ) );
    CHECK( repair_actor( who ).waiting );
    CHECK( rng_get_engine() == random_before );
    CHECK( who.charges_of( itype_id( "steel_chunk" ) ) == 10 );
    CHECK( target->damage() == 2 * itype::damage_scale );
    CHECK( tool->ammo_remaining() == 1000 );
}


TEST_CASE( "mounted_repair_bills_the_selected_vehicle_once_and_keeps_inventory_tool_power",
           "[multiplayer][repair_owned]" )
{
    appliance_fixture fixture;
    npc &who = fixture.remote();
    const item_location target = repair_fixture_target( who );
    const item_location carried_tool = repair_fixture_tool( who );
    vehicle &car = electronic_vehicle( who );
    const auto selected = mounted_repair_choice( who, car );
    const int before = car.fuel_left( get_map(), itype_id( "battery" ) );
    const auto random_before = rng_get_engine();
    CHECK( valid_vehicle_repair( who, get_map(), car, selected.position, *selected.repair ) );
    CHECK( rng_get_engine() == random_before );
    fixture.run( who, control_request( fixture, who, selected ) );
    fixture.run( who, repair_choose_request( fixture, who, repair_choice( who, target ) ) );
    REQUIRE_FALSE( repair_actor( who ).waiting );
    save_reload_activity( who );
    who.set_moves( 100 );
    const auto step = fixture.request( who, "step" );
    fixture.run( who, step );
    REQUIRE( repair_actor( who ).waiting );
    CHECK( car.fuel_left( get_map(),
                          itype_id( "battery" ) ) == before - ccb::domains::items::ammo_required( *(carried_tool) ) );
    CHECK( carried_tool->ammo_remaining() == 1000 );
    CHECK( who.charges_of( itype_id( "steel_chunk" ) ) == 9 );
    CHECK( target->damage() == itype::damage_scale );
    fixture.run( who, step );
    CHECK( car.fuel_left( get_map(),
                          itype_id( "battery" ) ) == before - ccb::domains::items::ammo_required( *(carried_tool) ) );
}


TEST_CASE( "mounted_repair_rechecks_hardware_access_and_materials_before_attempting",
           "[multiplayer][repair_owned]" )
{
    appliance_fixture fixture;
    npc &who = fixture.remote();
    const item_location target = repair_fixture_target( who );
    vehicle &car = electronic_vehicle( who );
    const auto selected = mounted_repair_choice( who, car );
    fixture.run( who, control_request( fixture, who, selected ) );
    fixture.run( who, repair_choose_request( fixture, who, repair_choice( who, target ) ) );
    REQUIRE_FALSE( repair_actor( who ).waiting );
    const int before = car.fuel_left( get_map(), itype_id( "battery" ) );
    SECTION( "owner moved away" ) {
        who.setpos( get_map(), who.pos_bub() + tripoint_rel_ms( 8, 0, 0 ) );
    }
    SECTION( "locked vehicle" ) {
        car.is_locked = true;
    }
    SECTION( "removed hardware" ) {
        for( const vpart_reference &part : car.get_all_parts() ) {
            if( part.part().get_base().uid().get_value() == selected.repair->part ) {
                ccb::domains::vehicles::topology::remove_part( car,  part.part() );
                break;
            }
        }
    }
    SECTION( "replaced installed tool" ) {
        for( const vpart_reference &part : car.get_all_parts() ) {
            if( part.part().get_base().uid().get_value() == selected.repair->part ) {
                car.get_tools( part.part() ).clear();
                car.get_tools( part.part() ).emplace_back(
                    itype_id( "test_owned_repair_tool" ), calendar::turn, -1, &g->runtime() );
                break;
            }
        }
    }
    SECTION( "material moved out of reach" ) {
        for( item *component : who.items_with( []( const item & it ) {
        return it.typeId() == itype_id( "steel_chunk" );
        } ) ) {
            item_location( who, component ).remove_item();
        }
        who.invalidate_crafting_inventory();
    }
    // TEST_DATA's completion event consumes RNG even without a repair attempt.
    // Observe after its callback, immediately before the actor settles the work.
    reload_events events;
    who.set_moves( 100 );
    fixture.run( who, fixture.request( who, "step" ) );
    CHECK( target->damage() == 2 * itype::damage_scale );
    CHECK( car.fuel_left( get_map(), itype_id( "battery" ) ) == before );
    REQUIRE( events.finishes == 1 );
    REQUIRE( events.rng_at_finish );
    CHECK( rng_get_engine() == *events.rng_at_finish );
    CHECK( ( !who.mind().activity || repair_actor( who ).waiting ) );
}


TEST_CASE( "owned_repair_preserves_native_attempt_and_random_sequence",
           "[multiplayer][repair_owned]" )
{
    appliance_fixture fixture;
    npc &who = fixture.remote();
    item_location target = repair_fixture_target( who );
    item_location tool = repair_fixture_tool( who );
    who.set_skill_level( skill_id( "fabrication" ), 10 );
    fixture.run( who, repair_start_request( fixture, who, tool ) );
    fixture.run( who, repair_choose_request( fixture, who, repair_choice( who, target ) ) );
    const auto *native = dynamic_cast<const repair_item_actor *>(
                             tool->get_use( "repair_metal" )->get_actor_ptr() );
    REQUIRE( native );
    const auto random_before = rng_get_engine();
    REQUIRE( native->repair( who, *tool, target ) == repair_item_actor::AS_SUCCESS );
    ccb::domains::items::consume_tool_uses( *(tool),  1, get_map(), who.pos_bub(), &who );
    const auto expected_rng = rng_get_engine();
    const int expected_damage = target->damage();
    const int expected_ammo = tool->ammo_remaining();
    const int expected_components = who.charges_of( itype_id( "steel_chunk" ) );
    target->set_damage( 2 * itype::damage_scale );
    tool->ammo_set( itype_id( "battery" ), 1000 );
    who.i_add( item( itype_id( "steel_chunk" ) ) );
    who.invalidate_crafting_inventory();
    rng_get_engine() = random_before;
    repair_actor( who ).finish( who.mind().activity, who );
    CHECK( target->damage() == expected_damage );
    CHECK( tool->ammo_remaining() == expected_ammo );
    CHECK( who.charges_of( itype_id( "steel_chunk" ) ) == expected_components );
    CHECK( rng_get_engine() == expected_rng );
}


TEST_CASE( "actorless_legacy_repair_still_loads_and_completes",
           "[multiplayer][repair_owned]" )
{
    appliance_fixture fixture;
    npc &who = fixture.remote();
    const item_location target = repair_fixture_target( who );
    const item_location tool = repair_fixture_tool( who );
    player_activity legacy( activity_id( "ACT_REPAIR_ITEM" ), 100 );
    legacy.targets = { tool, target };
    legacy.str_values = { "repair_metal" };
    legacy.values = { static_cast<int>( repair_repeat::ONCE ) };
    std::ostringstream encoded;
    JsonOut out( encoded );
    legacy.serialize( out );
    JsonValue value = json_loader::from_string( encoded.str() );
    value.bind_world( &g->runtime() );
    player_activity restored;
    restored.deserialize( value.get_object() );
    REQUIRE( restored.id() == activity_id( "ACT_REPAIR_ITEM" ) );
    auto *repair = dynamic_cast<repair_item_activity_actor *>( restored.actor.get() );
    REQUIRE( repair != nullptr );
    repair->set_no_menu( true );
    who.mind().activity = std::move( restored );
    who.mind().activity.actor->finish( who.mind().activity, who );
    CHECK_FALSE( who.mind().activity );
    CHECK( target->damage() == itype::damage_scale );
    CHECK( tool->ammo_remaining() == 1000 - ccb::domains::items::ammo_required( *(tool) ) );
}


TEST_CASE( "owned_repair_repeat_and_refit_stop_at_the_native_completion_boundary",
           "[multiplayer][repair_owned]" )
{
    appliance_fixture fixture;
    npc &who = fixture.remote();
    item_location target = repair_fixture_target( who );
    const item_location tool = repair_fixture_tool( who );
    const bool refit = GENERATE( false, true );
    if( refit ) {
        target = who.i_add( item( itype_id( "lc_chainmail_vest" ) ) );
        REQUIRE( target );
        target->set_damage( 2 * itype::damage_scale );
        target->set_degradation( 0 );
        target->unset_flag( flag_FIT );
        REQUIRE( target->has_flag( flag_VARSIZE ) );
        who.i_add( item( itype_id( "lc_chain_link" ) ) );
    }
    who.set_moves( 100 );
    fixture.run( who, repair_start_request( fixture, who, tool ) );
    auto choice = repair_choice( who, target );
    choice.repeat = static_cast<int>( refit ? repair_repeat::REFIT_FULL : repair_repeat::FULL );
    if( refit ) {
        choice.material.comp.type = itype_id( "lc_chain_link" );
    }
    // Quantities are derived by the server, even if a client supplies a forged one.
    choice.material.comp.count = -999;
    fixture.run( who, repair_choose_request( fixture, who, choice ) );
    REQUIRE_FALSE( repair_actor( who ).waiting );
    const int attempts = refit ? 1 : 2;
    for( int i = 0; i < attempts; ++i ) {
        who.set_moves( 100 );
        fixture.run( who, fixture.request( who, "step" ) );
    }
    REQUIRE( repair_actor( who ).waiting );
    CHECK( target->damage() == ( refit ? 2 * itype::damage_scale : 0 ) );
    if( refit ) {
        CHECK( target->has_flag( flag_FIT ) );
    }
    CHECK( who.charges_of( itype_id( "steel_chunk" ) ) == ( refit ? 10 : 10 - attempts ) );
    if( refit ) {
        CHECK( who.amount_of( itype_id( "lc_chain_link" ) ) == 0 );
    }
    CHECK( tool->ammo_remaining() == 1000 - attempts * ccb::domains::items::ammo_required( *(tool) ) );
    who.set_moves( 100 );
    fixture.run( who, fixture.request( who, "step" ) );
    CHECK( tool->ammo_remaining() == 1000 - attempts * ccb::domains::items::ammo_required( *(tool) ) );
}


TEST_CASE( "mounted_multimag_repair_consumes_each_bound_resource_once",
           "[multiplayer][repair_owned]" )
{
    appliance_fixture fixture;
    npc &who = fixture.remote();
    const item_location target = repair_fixture_target( who );
    vehicle &car = electronic_vehicle( who );
    test_water_tank( car, itype_id( "gasoline" ), 1000 );
    const auto selected = mounted_repair_choice( who, car,
        itype_id( "test_owned_multimag_repair_tool" ) );
    const int battery = car.fuel_left( get_map(), itype_id( "battery" ) );
    const int fuel = car.fuel_left( get_map(), itype_id( "gasoline" ) );
    fixture.run( who, control_request( fixture, who, selected ) );
    fixture.run( who, repair_choose_request( fixture, who, repair_choice( who, target ) ) );
    REQUIRE_FALSE( repair_actor( who ).waiting );
    save_reload_activity( who );
    who.set_moves( 100 );
    const auto step = fixture.request( who, "step" );
    fixture.run( who, step );
    CHECK( target->damage() == itype::damage_scale );
    CHECK( car.fuel_left( get_map(), itype_id( "battery" ) ) == battery - 2 );
    CHECK( car.fuel_left( get_map(), itype_id( "gasoline" ) ) == fuel - 5 );
    fixture.run( who, step );
    CHECK( car.fuel_left( get_map(), itype_id( "battery" ) ) == battery - 2 );
    CHECK( car.fuel_left( get_map(), itype_id( "gasoline" ) ) == fuel - 5 );
}


TEST_CASE( "repair_resize_uses_the_operator_body_instead_of_the_host",
           "[multiplayer][repair_owned]" )
{
    appliance_fixture fixture;
    npc &who = fixture.remote();
    get_avatar().set_mutation( trait_id( "SMALL2" ) );
    REQUIRE( get_avatar().get_size() == creature_size::tiny );
    REQUIRE( who.get_size() == creature_size::medium );
    item clothing( itype_id( "lc_chainmail_vest" ) );
    clothing.set_flag( flag_FIT );
    clothing.set_flag( flag_UNDERSIZE );
    REQUIRE( clothing.has_flag( flag_VARSIZE ) );
    item tool( itype_id( "test_owned_repair_tool" ) );
    const auto *native = dynamic_cast<const repair_item_actor *>(
                             tool.get_use( "repair_metal" )->get_actor_ptr() );
    REQUIRE( native );
    CHECK( native->default_action( who, clothing, 10 ) == repair_item_actor::RT_UPSIZING );
    CHECK( native->default_action( get_avatar(), clothing, 10 ) != repair_item_actor::RT_UPSIZING );
}


TEST_CASE( "owned_vehicle_tool_transfers_follow_the_operator_and_ignore_repeated_requests",
           "[multiplayer][vehicle_toolstation_owned]" )
{
    appliance_fixture fixture;
    npc &who = fixture.remote();
    REQUIRE( who.wear_item( item( itype_id( "backpack" ) ), false ).has_value() );
    vehicle &target = electronic_vehicle( who );
    const int station = install_test_appliance( who, target, "veh_tools_workshop" );
    target.is_locked = true; // Native tool attachment does not require the ignition key.
    const item_location tool = who.i_add( empty_station_tool() );
    REQUIRE( tool );
    auto attach = station_choice( who, target, station );
    attach.toolstation->source = capture_item_source( who, tool );
    const auto request = control_request( fixture, who, attach );
    const int moves = who.get_moves();
    fixture.run( who, request );
    REQUIRE( target.get_tools( target.part( station ) ).size() == 1 );
    CHECK( who.amount_of( itype_id( "welder" ) ) == 0 );
    CHECK( get_avatar().amount_of( itype_id( "welder" ) ) == 0 );
    CHECK( who.get_moves() == moves );
    CHECK_FALSE( resolve_item_source( who, get_map(), *attach.toolstation->source ) );
    CHECK( target.get_tools( target.part( station ) ).front().damage() == itype::damage_scale );
    CHECK( target.get_tools( target.part( station ) ).front().get_var( "station_test_owner" ) ==
           "remote" );
    fixture.run( who, request );
    fixture.run( who, control_request( fixture, who, attach ) );
    REQUIRE( target.get_tools( target.part( station ) ).size() == 1 );

    auto detach = station_choice( who, target, station );
    detach.toolstation->tool_id = target.get_tools( target.part( station ) ).front().uid().get_value();
    const auto removal = control_request( fixture, who, detach );
    fixture.run( who, removal );
    CHECK( target.get_tools( target.part( station ) ).empty() );
    REQUIRE( who.amount_of( itype_id( "welder" ) ) == 1 );
    const auto received = who.items_with( []( const item & candidate ) {
        return candidate.typeId() == itype_id( "welder" );
    } );
    REQUIRE( received.size() == 1 );
    CHECK( received.front()->damage() == itype::damage_scale );
    CHECK( received.front()->get_var( "station_test_owner" ) == "remote" );
    fixture.run( who, removal );
    fixture.run( who, control_request( fixture, who, detach ) );
    CHECK( who.amount_of( itype_id( "welder" ) ) == 1 );
    CHECK( get_avatar().amount_of( itype_id( "welder" ) ) == 0 );
}


TEST_CASE( "owned_vehicle_tool_attachment_revalidates_item_rules_and_player_access",
           "[multiplayer][vehicle_toolstation_owned]" )
{
    appliance_fixture fixture;
    npc &who = fixture.remote();
    REQUIRE( who.wear_item( item( itype_id( "backpack" ) ), false ).has_value() );
    vehicle &target = electronic_vehicle( who );
    const int station = install_test_appliance( who, target, "veh_tools_workshop" );
    item_location tool = who.i_add( empty_station_tool() );
    REQUIRE( tool );
    auto choice = station_choice( who, target, station );
    choice.toolstation->source = capture_item_source( who, tool );
    REQUIRE( valid_vehicle_tool_selection( who, get_map(), target, choice.position,
                                           *choice.toolstation ) );
    SECTION( "another player's tool" ) {
        get_avatar().set_wielded_item( empty_station_tool() );
        choice.toolstation->source = capture_item_source( get_avatar(), get_avatar().get_wielded_item() );
    }
    SECTION( "tool is no longer empty" ) {
        item wrench( itype_id( "cordless_impact_wrench" ) );
        item battery( itype_id( "heavy_battery_cell" ) );
        battery.ammo_set( itype_id( "battery" ), 20 );
        REQUIRE( wrench.put_in( battery, pocket_type::MAGAZINE_WELL ).success() );
        REQUIRE_FALSE( wrench.empty() );
        const item_location loaded = who.i_add( wrench );
        REQUIRE( loaded );
        choice.toolstation->source = capture_item_source( who, loaded );
    }
    SECTION( "unsupported item" ) {
        choice.toolstation->source = capture_item_source( who, who.i_add( item( itype_id( "rock" ) ) ) );
    }
    SECTION( "same tool type already attached" ) {
        target.get_tools( target.part( station ) ).push_back( empty_station_tool() );
    }
    SECTION( "owner moved out of reach" ) {
        who.setpos( get_map(), who.pos_bub() + tripoint_rel_ms( 6, 0, 0 ) );
    }
    SECTION( "station identity changed" ) {
        ++choice.toolstation->part_id;
    }
    SECTION( "station removed" ) {
        ccb::domains::vehicles::topology::remove_part( target,  target.part( station ) );
    }
    SECTION( "attach and detach supplied together" ) {
        choice.toolstation->tool_id = tool->uid().get_value();
    }
    SECTION( "wrong command action" ) {
        choice.action = "start";
    }
    SECTION( "vehicle belongs to someone else" ) {
        who.set_fac( faction_id( "free_merchants" ) );
        target.set_owner( get_avatar() );
        REQUIRE_FALSE( target.is_owned_by( who ) );
    }
    const size_t installed = target.get_tools( target.part( station ) ).size();
    const auto random_before = rng_get_engine();
    fixture.run( who, control_request( fixture, who, choice ) );
    CHECK( target.get_tools( target.part( station ) ).size() == installed );
    CHECK( who.amount_of( itype_id( "welder" ) ) == 1 );
    CHECK( rng_get_engine() == random_before );
}


TEST_CASE( "owned_vehicle_tool_detachment_rejects_stale_or_foreign_hardware",
           "[multiplayer][vehicle_toolstation_owned]" )
{
    appliance_fixture fixture;
    npc &who = fixture.remote();
    vehicle &target = electronic_vehicle( who );
    const int station = install_test_appliance( who, target, "veh_tools_workshop" );
    target.get_tools( target.part( station ) ).push_back( empty_station_tool() );
    auto choice = station_choice( who, target, station );
    choice.toolstation->tool_id = target.get_tools( target.part( station ) ).front().uid().get_value();
    SECTION( "same type replaced the selected tool" ) {
        target.get_tools( target.part( station ) ).clear();
        target.get_tools( target.part( station ) ).push_back( empty_station_tool() );
        REQUIRE( target.get_tools( target.part( station ) ).front().uid().get_value() !=
                 choice.toolstation->tool_id );
    }
    SECTION( "tool belongs to another station" ) {
        const int other = install_test_appliance( who, target, "veh_tools_workshop" );
        target.get_tools( target.part( other ) ).push_back( empty_station_tool() );
        choice.toolstation->tool_id = target.get_tools( target.part( other ) ).front().uid().get_value();
        who.setpos( get_map(), get_map().get_bub( choice.position ) );
    }
    SECTION( "no installed identity" ) {
        choice.toolstation->tool_id = 0;
    }
    SECTION( "hardware removed" ) {
        ccb::domains::vehicles::topology::remove_part( target,  target.part( station ) );
    }
    SECTION( "out of reach" ) {
        who.setpos( get_map(), who.pos_bub() + tripoint_rel_ms( 6, 0, 0 ) );
    }
    const size_t installed = target.get_tools( target.part( station ) ).size();
    fixture.run( who, control_request( fixture, who, choice ) );
    CHECK( target.get_tools( target.part( station ) ).size() == installed );
    CHECK( who.amount_of( itype_id( "welder" ) ) == 0 );
    CHECK( get_avatar().amount_of( itype_id( "welder" ) ) == 0 );
}


TEST_CASE( "owned_vehicle_tool_detachment_keeps_native_overflow_placement",
           "[multiplayer][vehicle_toolstation_owned]" )
{
    appliance_fixture fixture;
    npc &who = fixture.remote();
    who.set_wielded_item( item( itype_id( "rock" ) ) );
    vehicle &target = electronic_vehicle( who );
    const int station = install_test_appliance( who, target, "veh_tools_workshop" );
    target.get_tools( target.part( station ) ).push_back( empty_station_tool() );
    REQUIRE_FALSE( who.can_pickVolume( target.get_tools( target.part( station ) ).front(), false ) );
    auto choice = station_choice( who, target, station );
    choice.toolstation->tool_id = target.get_tools( target.part( station ) ).front().uid().get_value();
    const auto request = control_request( fixture, who, choice );
    fixture.run( who, request );
    fixture.run( who, request );
    CHECK( target.get_tools( target.part( station ) ).empty() );
    int found = 0;
    for( const item &tool : get_map().i_at( who.pos_bub() ) ) {
        if( tool.typeId() == itype_id( "welder" ) ) {
            ++found;
            CHECK( tool.damage() == itype::damage_scale );
            CHECK( tool.get_var( "station_test_owner" ) == "remote" );
        }
    }
    CHECK( found == 1 );
    CHECK( get_avatar().amount_of( itype_id( "welder" ) ) == 0 );
}


TEST_CASE( "vehicle_tool_menu_does_not_eject_items_before_an_explicit_detach",
           "[multiplayer][vehicle_toolstation_owned]" )
{
    appliance_fixture fixture;
    avatar &who = get_avatar();
    vehicle &target = electronic_vehicle( who );
    const int station = install_test_appliance( who, target, "veh_tools_workshop" );
    target.get_tools( target.part( station ) ).emplace_back(
        itype_id( "rock" ), calendar::turn, -1, &g->runtime() );
    const int64_t identity = target.get_tools( target.part( station ) ).front().uid().get_value();
    veh_menu menu( target, "toolstation" );
    ccb::domains::vehicles::interaction::build_interact_menu( target,  menu, &get_map(), get_map().get_bub( target.abs_part_pos(
                target.part( station ) ) ), false );
    REQUIRE( target.get_tools( target.part( station ) ).size() == 1 );
    CHECK( target.get_tools( target.part( station ) ).front().uid().get_value() == identity );
    CHECK( who.amount_of( itype_id( "rock" ) ) == 0 );
    auto choice = station_choice( who, target, station );
    choice.toolstation->tool_id = identity;
    REQUIRE( execute_vehicle_control( who, get_map(), choice ) );
    CHECK( target.get_tools( target.part( station ) ).empty() );
}


TEST_CASE( "mounted_towels_clean_only_the_operator_and_do_not_repeat_requests",
           "[multiplayer][vehicle_tool_use_owned]" )
{
    vehicle_control_fixture fixture;
    npc &who = fixture.remote();
    bind_feedback_player( who, 'a', 701 );
    vehicle &target = electronic_vehicle( who );
    const bool installed = GENERATE( false, true );
    const int part = install_test_appliance( who, target,
        installed ? "veh_tools_kitchen" : "towel_hanger" );
    if( installed ) {
        target.get_tools( target.part( part ) ).emplace_back(
            itype_id( "towel" ), calendar::turn, -1, &g->runtime() );
    }
    auto choice = instant_tool_choice( who, target, part );
    CHECK( ( choice.tool_use->installed_tool != 0 ) == installed );
    target.is_locked = true; // Unpowered tools do not require the ignition key.
    who.add_effect( efftype_id( "slimed" ), 10_minutes );
    get_avatar().add_effect( efftype_id( "slimed" ), 10_minutes );
    const int host_moves = get_avatar().get_moves();
    const int power = ccb::domains::vehicles::power_grid::battery_left( target,  get_map() );
    const std::string request = control_request( fixture, who, choice );
    fixture.run( who, request );
    CHECK_FALSE( who.has_effect( efftype_id( "slimed" ) ) );
    CHECK( who.get_moves() == 50 );
    CHECK( get_avatar().has_effect( efftype_id( "slimed" ) ) );
    CHECK( get_avatar().get_moves() == host_moves );
    CHECK( ccb::domains::vehicles::power_grid::battery_left( target,  get_map() ) == power );
    who.add_effect( efftype_id( "slimed" ), 10_minutes );
    const auto rng = rng_get_engine();
    fixture.run( who, request );
    CHECK( who.has_effect( efftype_id( "slimed" ) ) );
    CHECK( who.get_moves() == 50 );
    CHECK( rng_get_engine() == rng );
}


TEST_CASE( "mounted_weather_readings_charge_the_selected_vehicle_and_reach_the_operator",
           "[multiplayer][vehicle_tool_use_owned]" )
{
    vehicle_control_fixture fixture;
    npc &who = fixture.remote();
    auto &recipient = bind_feedback_player( who, 'a', 701 );
    vehicle &target = electronic_vehicle( who );
    const int part = install_test_appliance( who, target, "veh_mobile_weather_station" );
    const auto choice = instant_tool_choice( who, target, part );
    const int power = ccb::domains::vehicles::power_grid::battery_left( target,  get_map() );
    REQUIRE( power > 1 );
    Messages::clear_messages();
    recipient.feedback.pending.clear();
    const auto request = control_request( fixture, who, choice );
    fixture.run( who, request );
    CHECK( ccb::domains::vehicles::power_grid::battery_left( target,  get_map() ) == power - 1 );
    CHECK_FALSE( recipient.feedback.pending.empty() );
    CHECK( Messages::recent_messages( 10 ).empty() );
    CHECK( who.get_moves() == 100 );
    fixture.run( who, request );
    CHECK( ccb::domains::vehicles::power_grid::battery_left( target,  get_map() ) == power - 1 );
}


TEST_CASE( "mounted_tools_reject_changed_hardware_access_and_forged_actions_before_effects",
           "[multiplayer][vehicle_tool_use_owned]" )
{
    vehicle_control_fixture fixture;
    npc &who = fixture.remote();
    vehicle &target = electronic_vehicle( who );
    const int part = install_test_appliance( who, target, "veh_mobile_weather_station" );
    auto choice = instant_tool_choice( who, target, part );
    const std::string failure = GENERATE( "part", "installed", "type", "method", "action", "removed",
                                          "distance", "locked", "owner", "power", "incorporeal" );
    CAPTURE( failure );
    if( failure == "part" ) {
        ++choice.tool_use->part;
    } else if( failure == "installed" ) {
        choice.tool_use->installed_tool = target.part( part ).get_base().uid().get_value();
    } else if( failure == "type" ) {
        choice.tool_use->tool = "towel";
    } else if( failure == "method" ) {
        choice.tool_use->method = "HOTPLATE";
    } else if( failure == "action" ) {
        choice.action = "stop";
    } else if( failure == "removed" ) {
        ccb::domains::vehicles::topology::remove_part( target,  target.part( part ) );
    } else if( failure == "distance" ) {
        who.setpos( get_map(), tripoint_bub_ms( 30, 30, 0 ) );
    } else if( failure == "locked" ) {
        target.is_locked = true;
    } else if( failure == "owner" ) {
        target.set_owner( faction_id( "no_faction" ) );
    } else if( failure == "power" ) {
        ccb::domains::vehicles::power_grid::discharge_battery( target,  get_map(), ccb::domains::vehicles::power_grid::battery_left( target,  get_map() ) );
    } else if( failure == "incorporeal" ) {
        who.add_effect( efftype_id( "incorporeal" ), 1_hours );
    }
    const auto rng = rng_get_engine();
    const int power = ccb::domains::vehicles::power_grid::battery_left( target,  get_map() );
    CHECK_FALSE( execute_vehicle_control( who, get_map(), choice ) );
    CHECK( ccb::domains::vehicles::power_grid::battery_left( target,  get_map() ) == power );
    CHECK( who.get_moves() == 100 );
    CHECK_FALSE( who.mind().activity );
    CHECK( rng_get_engine() == rng );
}


TEST_CASE( "mounted_tool_menu_is_readonly_and_revalidates_installed_identity",
           "[multiplayer][vehicle_tool_use_owned]" )
{
    vehicle_control_fixture fixture;
    avatar &who = get_avatar();
    vehicle &target = electronic_vehicle( who );
    const int part = install_test_appliance( who, target, "veh_tools_kitchen" );
    auto &tools = target.get_tools( target.part( part ) );
    tools.emplace_back( itype_id( "towel" ) );
    const auto choice = instant_tool_choice( who, target, part );
    who.add_effect( efftype_id( "slimed" ), 10_minutes );
    const auto rng = rng_get_engine();
    veh_menu menu( target, "tool fixture" );
    add_vehicle_tool_use_menu( menu, get_map(), target, choice.position );
    const auto entries = menu.get_items();
    REQUIRE( entries.size() == 1 );
    REQUIRE( entries.front()._enabled );
    REQUIRE( entries.front()._on_submit );
    CHECK( rng_get_engine() == rng );
    CHECK( who.has_effect( efftype_id( "slimed" ) ) );
    SECTION( "native menu uses the same operation" ) {
        entries.front()._on_submit();
        CHECK_FALSE( who.has_effect( efftype_id( "slimed" ) ) );
        CHECK( who.get_moves() == 50 );
    }
    SECTION( "a replacement of the same type is not the selected tool" ) {
        tools.clear();
        tools.emplace_back( itype_id( "towel" ) );
        entries.front()._on_submit();
        CHECK( who.has_effect( efftype_id( "slimed" ) ) );
        CHECK( who.get_moves() == 100 );
    }
    SECTION( "client submits a choice without applying local gameplay" ) {
        cata_mp::set_client_mode( true );
        const auto before = rng_get_engine();
        entries.front()._on_submit();
        CHECK( who.has_effect( efftype_id( "slimed" ) ) );
        CHECK( rng_get_engine() == before );
        CHECK( g->multiplayer_session().client_inventory_activity.pending_request != 0 );
    }
}


TEST_CASE( "portable_weather_and_towels_use_the_same_owned_native_callbacks",
           "[multiplayer][vehicle_tool_use_owned]" )
{
    vehicle_control_fixture fixture;
    npc &who = fixture.remote();
    bind_feedback_player( who, 'a', 701 );
    who.set_wielded_item( item( itype_id( "towel" ) ) );
    who.add_effect( efftype_id( "slimed" ), 10_minutes );
    CHECK( execute_owned_item_activation( who, who.get_wielded_item(), "TOWEL", who.pos_abs(), false,
                                          false ) );
    CHECK_FALSE( who.has_effect( efftype_id( "slimed" ) ) );
    CHECK( who.get_wielded_item()->is_filthy() );
    CHECK( who.get_wielded_item()->has_flag( flag_WET ) );
    CHECK( who.get_moves() == 50 );
    who.set_wielded_item( item( itype_id( "hygrometer" ) ) );
    CHECK( execute_owned_item_activation( who, who.get_wielded_item(), "WEATHER_TOOL", who.pos_abs(),
                                          false, false ) );
    CHECK( who.get_moves() == 50 );
}


TEST_CASE( "owned_sawing_preserves_progress_and_bills_the_selected_source_once",
           "[multiplayer][hacksaw_owned]" )
{
    vehicle_control_fixture fixture;
    npc &who = fixture.remote();
    bind_feedback_player( who, 'a', 701 );
    const item_location carried = portable_saw( who );
    vehicle &car = electronic_vehicle( who );
    const auto choice = mounted_saw_choice( who, car );
    const bool mounted = GENERATE( false, true );
    const auto target = *choice.tool_use->target;
    const int power = ccb::domains::vehicles::power_grid::battery_left( car,  get_map() );
    const int personal = carried->ammo_remaining();
    const int host_moves = get_avatar().get_moves();
    const auto request = mounted ? control_request( fixture, who, choice ) : saw_request( fixture, who,
        target );
    fixture.run( who, request );
    REQUIRE( who.mind().activity.id() == activity_id( "ACT_HACKSAW" ) );
    CHECK( who.mind().activity.execution() == activity_execution::authoritative );
    CHECK( who.mind().activity.moves_left == to_moves<int>( 5_minutes ) / 2 );
    CHECK( who.mind().activity.exertion_level() == LIGHT_EXERCISE );
    const int progress = who.mind().activity.moves_left;
    fixture.run( who, request );
    CHECK( who.mind().activity.moves_left == progress );
    save_reload_activity( who );
    who.set_moves( 100 );
    fixture.run( who, fixture.request( who, "step" ) );
    CHECK( who.mind().activity.moves_left < progress );
    CHECK( ccb::domains::vehicles::power_grid::battery_left( car,  get_map() ) == power - ( mounted ? 1 : 0 ) );
    CHECK( carried->ammo_remaining() == personal - ( mounted ? 0 : 1 ) );
    save_reload_activity( who );
    who.mind().activity.moves_left = 1;
    who.set_moves( 100 );
    const auto finish = fixture.request( who, "step" );
    fixture.run( who, finish );
    CHECK_FALSE( who.mind().activity );
    CHECK( get_map().furn( get_map().get_bub( target ) ) == furn_str_id( "test_f_hacksaw1" ) );
    CHECK( ccb::domains::vehicles::power_grid::battery_left( car,  get_map() ) == power - ( mounted ? 2 : 0 ) );
    CHECK( carried->ammo_remaining() == personal - ( mounted ? 0 : 2 ) );
    const auto rng = rng_get_engine();
    fixture.run( who, finish );
    CHECK( rng_get_engine() == rng );
    CHECK( get_avatar().get_moves() == host_moves );
}


TEST_CASE( "owned_sawing_cancels_stale_hardware_and_changed_targets_without_charge",
           "[multiplayer][hacksaw_owned]" )
{
    vehicle_control_fixture fixture;
    npc &who = fixture.remote();
    vehicle &car = electronic_vehicle( who );
    const auto choice = mounted_saw_choice( who, car );
    fixture.run( who, control_request( fixture, who, choice ) );
    REQUIRE( who.mind().activity );
    save_reload_activity( who );
    const std::string failure = GENERATE( "installed_tool", "part", "target", "range", "locked" );
    CAPTURE( failure );
    if( failure == "installed_tool" || failure == "part" ) {
        for( const vpart_reference &part : car.get_all_parts() ) {
            if( part.part().get_base().uid().get_value() == choice.tool_use->part ) {
                if( failure == "part" ) {
                    ccb::domains::vehicles::topology::remove_part( car,  part.part() );
                } else {
                    auto &tools = car.get_tools( part.part() );
                    tools.clear();
                    tools.emplace_back( itype_id( "reciprocating_saw" ), calendar::turn, -1, &g->runtime() );
                }
                break;
            }
        }
    } else if( failure == "target" ) {
        get_map().furn_set( get_map().get_bub( *choice.tool_use->target ),
                            furn_str_id( "test_f_hacksaw3" ) );
    } else if( failure == "range" ) {
        who.setpos( get_map(), tripoint_bub_ms( 30, 30, 0 ) );
    } else {
        car.is_locked = true;
    }
    const int power = ccb::domains::vehicles::power_grid::battery_left( car,  get_map() );
    const auto surface = get_map().furn( get_map().get_bub( *choice.tool_use->target ) );
    who.mind().activity.moves_left = 1;
    who.set_moves( 100 );
    fixture.run( who, fixture.request( who, "step" ) );
    CHECK_FALSE( who.mind().activity );
    CHECK( ccb::domains::vehicles::power_grid::battery_left( car,  get_map() ) == power );
    CHECK( get_map().furn( get_map().get_bub( *choice.tool_use->target ) ) == surface );
}


TEST_CASE( "owned_sawing_rebinds_resumed_work_between_portable_and_mounted_tools",
           "[multiplayer][hacksaw_owned]" )
{
    vehicle_control_fixture fixture;
    npc &who = fixture.remote();
    vehicle &car = electronic_vehicle( who );
    const auto choice = mounted_saw_choice( who, car );
    who.set_wielded_item( item( itype_id( "test_hacksaw" ) ) );
    const auto target = *choice.tool_use->target;
    fixture.run( who, saw_request( fixture, who, target ) );
    REQUIRE( who.mind().activity );
    who.set_moves( 100 );
    fixture.run( who, fixture.request( who, "step" ) );
    const int remaining = who.mind().activity.moves_left;
    fixture.run( who, fixture.request( who, "cancel" ) );
    REQUIRE_FALSE( who.mind().activity );
    REQUIRE_FALSE( who.mind().backlog.empty() );
    who.set_moves( 100 );
    fixture.run( who, control_request( fixture, who, choice ) );
    REQUIRE( who.mind().activity );
    CHECK( who.mind().activity.moves_left == remaining / 2 );
    save_reload_activity( who );
    const int power = ccb::domains::vehicles::power_grid::battery_left( car,  get_map() );
    who.set_moves( 100 );
    fixture.run( who, fixture.request( who, "step" ) );
    CHECK( ccb::domains::vehicles::power_grid::battery_left( car,  get_map() ) == power - 1 );
    const int mounted_remaining = who.mind().activity.moves_left;
    fixture.run( who, fixture.request( who, "cancel" ) );
    who.set_moves( 100 );
    fixture.run( who, saw_request( fixture, who, target ) );
    REQUIRE( who.mind().activity );
    CHECK( who.mind().activity.moves_left == mounted_remaining * 2 );
    const int after = ccb::domains::vehicles::power_grid::battery_left( car,  get_map() );
    who.set_moves( 100 );
    fixture.run( who, fixture.request( who, "step" ) );
    CHECK( ccb::domains::vehicles::power_grid::battery_left( car,  get_map() ) == after );
}


TEST_CASE( "mounted_sawing_does_not_keep_unpaid_progress_and_bills_all_fuel_pockets",
           "[multiplayer][hacksaw_owned]" )
{
    vehicle_control_fixture fixture;
    npc &who = fixture.remote();
    vehicle &car = electronic_vehicle( who );
    test_water_tank( car, itype_id( "gasoline" ), 1000 );
    const auto choice = mounted_saw_choice( who, car, "test_owned_multimag_saw" );
    fixture.run( who, control_request( fixture, who, choice ) );
    REQUIRE( who.mind().activity );
    const int battery = ccb::domains::vehicles::power_grid::battery_left( car,  get_map() );
    const int fuel = car.fuel_left( get_map(), itype_id( "gasoline" ) );
    who.set_moves( 100 );
    const auto step = fixture.request( who, "step" );
    fixture.run( who, step );
    CHECK( ccb::domains::vehicles::power_grid::battery_left( car,  get_map() ) == battery - 2 );
    CHECK( car.fuel_left( get_map(), itype_id( "gasoline" ) ) == fuel - 5 );
    const int progress = who.mind().activity.moves_left;
    fixture.run( who, step );
    CHECK( who.mind().activity.moves_left == progress );
    ccb::domains::vehicles::power_grid::discharge_battery( car,  get_map(), ccb::domains::vehicles::power_grid::battery_left( car,  get_map() ) );
    who.set_moves( 100 );
    fixture.run( who, fixture.request( who, "step" ) );
    CHECK_FALSE( who.mind().activity );
    REQUIRE_FALSE( who.mind().backlog.empty() );
    CHECK( who.mind().backlog.front().moves_left == progress );
    CHECK( car.fuel_left( get_map(), itype_id( "gasoline" ) ) == fuel - 5 );
    ccb::domains::vehicles::power_grid::charge_battery( car,  get_map(), 100 );
    who.set_moves( 100 );
    fixture.run( who, control_request( fixture, who, choice ) );
    REQUIRE( who.mind().activity );
    CHECK( who.mind().activity.moves_left == progress );
}


TEST_CASE( "owned_portable_sawing_rechecks_saved_sources_and_competing_work",
           "[multiplayer][hacksaw_owned]" )
{
    vehicle_control_fixture fixture;
    npc &who = fixture.remote();
    const auto tool = portable_saw( who );
    const auto pos = who.pos_bub() + tripoint_rel_ms( 0, 1, 0 );
    get_map().furn_set( pos, furn_str_id( "test_f_hacksaw2" ) );
    fixture.run( who, saw_request( fixture, who, get_map().get_abs( pos ) ) );
    REQUIRE( who.mind().activity );
    save_reload_activity( who );
    SECTION( "lost tool after saving" ) {
        who.remove_weapon();
        who.set_moves( 100 );
        fixture.run( who, fixture.request( who, "step" ) );
        CHECK_FALSE( who.mind().activity );
        CHECK( get_map().furn( pos ) == furn_str_id( "test_f_hacksaw2" ) );
    }
    SECTION( "another player completes the same surface" ) {
        avatar &host = get_avatar();
        host.setpos( get_map(), pos + tripoint_rel_ms( 0, 1, 0 ) );
        portable_saw( host );
        REQUIRE( start_hacksaw_work( host, host.get_wielded_item(), get_map().get_abs( pos ) ) );
        host.mind().activity.moves_left = 1;
        host.set_moves( 100 );
        host.mind().activity.do_turn( host );
        CHECK_FALSE( host.mind().activity );
        const int personal = tool->ammo_remaining();
        who.mind().activity.moves_left = 1;
        who.set_moves( 100 );
        fixture.run( who, fixture.request( who, "step" ) );
        CHECK_FALSE( who.mind().activity );
        CHECK( get_map().furn( pos ) == furn_str_id( "test_f_hacksaw1" ) );
        CHECK( tool->ammo_remaining() == personal );
    }
}


TEST_CASE( "legacy_saw_saves_acquire_owned_sources_and_resume_saved_progress",
           "[multiplayer][hacksaw_owned]" )
{
    vehicle_control_fixture fixture;
    npc &who = fixture.remote();
    vehicle &car = electronic_vehicle( who );
    const auto choice = mounted_saw_choice( who, car );
    const bool mounted = GENERATE( false, true );
    const bool already_paused = GENERATE( false, true );
    CAPTURE( mounted, already_paused );
    const auto portable = mounted ? item_location::nowhere : portable_saw( who );
    std::ostringstream stream;
    JsonOut out( stream );
    out.start_object();
    out.member( "target", get_map().get_bub( *choice.tool_use->target ) );
    out.member( "tool", portable );
    out.member( "type", mounted ? std::make_optional( itype_id( "reciprocating_saw" ) ) :
                std::nullopt );
    out.member( "veh_pos", mounted ? std::make_optional( get_map().get_bub( choice.position ) ) :
                std::nullopt );
    out.member( "moves_left", 500 );
    out.end_object();
    JsonValue value = json_loader::from_string( stream.str() );
    value.bind_world( &g->runtime() );
    const auto actor = hacksaw_activity_actor::deserialize( value );
    who.mind().activity = player_activity( *actor );
    who.mind().activity.moves_total = 1000;
    who.mind().activity.moves_left = 500;
    const int power = ccb::domains::vehicles::power_grid::battery_left( car,  get_map() );
    if( !already_paused ) {
        who.set_moves( 100 );
        who.mind().activity.do_turn( who );
        REQUIRE( who.mind().activity );
        CHECK( who.mind().activity.exertion_level() == LIGHT_EXERCISE );
    }
    CHECK( ccb::domains::vehicles::power_grid::battery_left( car,  get_map() ) == power - ( mounted && !already_paused ? 1 : 0 ) );
    const int remaining = who.mind().activity.moves_left;
    who.cancel_activity();
    who.set_moves( 100 );
    if( mounted ) {
        REQUIRE( execute_vehicle_control( who, get_map(), choice ) );
    } else {
        REQUIRE( start_hacksaw_work( who, portable, *choice.tool_use->target ) );
    }
    CHECK( who.mind().activity.moves_left == remaining );
    save_reload_activity( who );
    CHECK_FALSE( get_avatar().mind().activity );
}


TEST_CASE( "owned_saw_target_validation_and_client_selection_do_not_apply_gameplay",
           "[multiplayer][hacksaw_owned]" )
{
    vehicle_control_fixture fixture;
    avatar &who = get_avatar();
    who.setpos( get_map(), tripoint_bub_ms( 60, 60, 0 ) );
    who.set_moves( 100 );
    const auto source = portable_saw( who );
    const auto pos = who.pos_abs() + tripoint( 0, 1, 0 );
    get_map().furn_set( get_map().get_bub( pos ), furn_str_id( "test_f_hacksaw2" ) );
    const int ammo = source->ammo_remaining();
    SECTION( "invalid target" ) {
        const auto own_position = who.pos_abs();
        const auto target = GENERATE_COPY( own_position, pos + tripoint( 0, 8, 0 ),
                                           own_position + tripoint( 1, 0, 0 ) );
        const auto rng = rng_get_engine();
        fixture.run( who, saw_request( fixture, who, target ) );
        CHECK_FALSE( who.mind().activity );
        CHECK( source->ammo_remaining() == ammo );
        CHECK( rng_get_engine() == rng );
    }
    SECTION( "explicit client target submits without local work" ) {
        cata_mp::set_client_mode( true );
        const auto rng = rng_get_engine();
        std::string method = "HACKSAW";
        REQUIRE( cata_mp::client_activate_item( source, method, pos ) );
        CHECK( source->ammo_remaining() == ammo );
        CHECK( get_map().furn( get_map().get_bub( pos ) ) == furn_str_id( "test_f_hacksaw2" ) );
        CHECK( rng_get_engine() == rng );
        CHECK( who.mind().activity.execution() == activity_execution::presentation );
    }
}


TEST_CASE( "saw_resume_progress_is_set_before_callbacks_and_does_not_overwrite_replacement_activity",
           "[multiplayer][hacksaw_owned]" )
{
    vehicle_control_fixture fixture;
    npc &who = fixture.remote();
    vehicle &car = electronic_vehicle( who );
    const auto choice = mounted_saw_choice( who, car );
    who.set_wielded_item( item( itype_id( "test_hacksaw" ) ) );
    fixture.run( who, saw_request( fixture, who, *choice.tool_use->target ) );
    who.set_moves( 100 );
    fixture.run( who, fixture.request( who, "step" ) );
    const int remaining = who.mind().activity.moves_left;
    fixture.run( who, fixture.request( who, "cancel" ) );
    class replace_on_resume : public event_subscriber
    {
        public:
            using event_subscriber::notify;

            Character &who;
            int expected;
            bool fired = false;
            replace_on_resume( Character &who, int expected ) : who( who ), expected( expected ) {
                get_event_bus().subscribe( this );
            }
            void notify( const cata::event &event ) override {
                if( event.type() == event_type::character_starts_activity &&
                    event.get<bool>( "resume" ) && event.get<character_id>( "character" ) == who.getID() ) {
                    fired = true;
                    CHECK( who.mind().activity.moves_left == expected );
                    who.mind().activity = player_activity( activity_id( "ACT_WAIT" ), 777 );
                }
            }
    } replacement( who, remaining / 2 );
    who.set_moves( 100 );
    fixture.run( who, control_request( fixture, who, choice ) );
    CHECK( replacement.fired );
    CHECK( who.mind().activity.id() == activity_id( "ACT_WAIT" ) );
    CHECK( who.mind().activity.moves_left == 777 );
}
