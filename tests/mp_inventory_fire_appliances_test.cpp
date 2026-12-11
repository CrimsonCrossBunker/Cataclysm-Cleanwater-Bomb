#include "mp_inventory_test_helpers.h"

using namespace mp_inventory_test;


TEST_CASE( "owned_fire_start_keeps_its_operator_source_and_surface_across_save_load",
           "[mp_inventory_activity][fire_start_owned]" )
{
    reload_fixture fixture;
    npc &who = fixture.remote();
    bind_feedback_player( who, 'a', 701 );
    map &here = get_map();
    avatar &host = get_avatar();
    host.setpos( here, tripoint_bub_ms( 30, 30, 0 ), false );
    const int host_moves = host.get_moves();
    const auto target = who.pos_bub() + tripoint::east;
    here.ter_set( target, ter_id( "t_floor" ) );
    item fuel( itype_id( "paper" ) );
    fuel.charges = 200;
    here.add_item( target, fuel );
    REQUIRE( ccb::domains::maps::is_flammable( here,  target ) );
    who.set_wielded_item( item( itype_id( "lighter" ) ) );
    item_location tool = who.get_wielded_item();
    tool->ammo_set( itype_id( "butane" ), 100 );
    const std::string start = fire_request( fixture, who, tool, target );
    fixture.run( who, start );
    REQUIRE( who.mind().activity.id() == activity_id( "ACT_START_FIRE" ) );
    const auto generation = who.mind().activity.identity_generation();
    fixture.run( who, start );
    CHECK( who.mind().activity.identity_generation() == generation );
    CHECK( tool->ammo_remaining() == 100 );
    save_reload_activity( who );
    bool success = false;
    bool copy = false;
    bool replaced_tool = false;
    SECTION( "complete_and_replay" ) {
        success = true;
    }
    SECTION( "same_type_replacement_tool" ) {
        replaced_tool = true;
        who.remove_weapon();
        who.set_wielded_item( item( itype_id( "lighter" ) ) );
        tool = who.get_wielded_item();
        tool->ammo_set( itype_id( "butane" ), 100 );
    }
    SECTION( "changed_furniture" ) {
        here.furn_set( target, furn_str_id( "f_chair" ) );
    }
    SECTION( "operator_moved_out_of_reach" ) {
        who.setpos( here, who.pos_bub() + tripoint( 0, 3, 0 ), false );
    }
    SECTION( "operator_underwater" ) {
        ccb::domains::character::set_underwater( who,  true );
    }
    SECTION( "activity_copied_to_another_player" ) {
        npc &other = spawn_npc( { 60, 61 }, "test_talker" );
        clear_character( other, true );
        other.setpos( here, who.pos_bub(), false );
        other.mind().activity = who.mind().activity;
        other.mind().activity.actor->do_turn( other.mind().activity, other );
        CHECK_FALSE( other.mind().activity );
        CHECK( who.mind().activity.id() == activity_id( "ACT_START_FIRE" ) );
        copy = true;
    }
    if( !copy ) {
        who.mind().activity.moves_left = 1;
        who.set_moves( 100 );
        const std::string step = fixture.request( who, "step" );
        const std::string errors = capture_debugmsg_during( [&]() {
            fixture.run( who, step );
            fixture.run( who, step );
        } );
        CHECK( errors == ( replaced_tool ?
                           "item_location lost its target item during a save/load cycle" : "" ) );
        CHECK_FALSE( who.mind().activity );
    }
    CHECK( static_cast<bool>( here.get_field( target, field_type_id( "fd_fire" ) ) ) == success );
    CHECK( tool->ammo_remaining() == ( success ? 99 : 100 ) );
    CHECK( host.get_moves() == host_moves );
    CHECK_FALSE( host.mind().activity );
}


TEST_CASE( "owned_fireplace_actions_keep_fuel_tools_and_recovery_with_the_acting_player",
           "[mp_inventory_activity][fireplace_owned]" )
{
    reload_fixture fixture;
    npc &who = fixture.remote();
    bind_feedback_player( who, 'a', 701 );
    map &here = get_map();
    const auto tile = who.pos_bub() + tripoint::east;
    const auto supply = who.pos_bub() + tripoint( -2, 0, 0 );
    const furn_str_id brazier( "f_brazier" );
    const field_type_id fire( "fd_fire" );
    here.ter_set( tile, ter_id( "t_floor" ) );
    REQUIRE( here.furn_set( tile, brazier ) );
    fireplace_selection choice{ fireplace_action::light_with_tool, who.pos_abs(),
                                tool_activity_target::capture( here, here.get_abs( tile ) ),
                                std::nullopt, std::nullopt };
    const auto submit = [&]() {
        who.set_moves( 100 );
        fixture.run( who, fixture.request( who, "start", [&]( JsonOut & out ) {
            out.member( "kind", "fireplace" );
            out.member( "fireplace", choice );
        } ) );
    };

    SECTION( "a ground lighter remains in place and pays for saved work once" ) {
        const itype_id lighter( "lighter" );
        item &stored = here.add_item( supply, item( lighter ) );
        stored.ammo_set( itype_id( "butane" ), 100 );
        const item_location tool( map_cursor( get_map(), supply ), &stored );
        who.set_wielded_item( item( lighter ) );
        who.get_wielded_item()->ammo_set( itype_id( "butane" ), 50 );
        choice.tool = capture_item_source( who, tool );
        here.add_item( tile, item( itype_id( "paper" ), calendar::turn, 200 ) );
        REQUIRE( ccb::domains::maps::is_flammable( here,  tile ) );
        submit();
        REQUIRE( who.mind().activity.id() == activity_id( "ACT_START_FIRE" ) );
        save_reload_activity( who );
        who.mind().activity.moves_left = 1;
        who.set_moves( 100 );
        const std::string step = fixture.request( who, "step" );
        fixture.run( who, step );
        fixture.run( who, step );
        CHECK_FALSE( who.mind().activity );
        CHECK( here.get_field( tile, fire ) );
        CHECK( tool.pos_bub( here ) == supply );
        CHECK( tool->ammo_remaining() == 99 );
        CHECK( who.get_wielded_item()->ammo_remaining() == 50 );
    }

    SECTION( "bionic ignition and quenching use only the operator's capabilities" ) {
        const bionic_id lighter( "bio_lighter" );
        avatar &host = get_avatar();
        for( const tripoint_bub_ms &point : here.points_in_radius( who.pos_bub(), pickup_range ) ) {
            here.i_clear( point );
        }
        prepare_targeted_bionic( host, lighter );
        host.set_wielded_item( item( itype_id( "rock" ) ) );
        const auto foreign_tool_tile = who.pos_bub() + tripoint::west;
        item &foreign_tool = here.add_item( foreign_tool_tile, item( itype_id( "rock" ) ) );
        const faction_id foreign_owner( "free_merchants" );
        REQUIRE( who.get_faction_id() != foreign_owner );
        foreign_tool.set_owner( foreign_owner );
        const auto host_power = host.get_power_level();
        choice.action = fireplace_action::light_with_bionic;
        submit();
        REQUIRE_FALSE( here.get_field( tile, fire ) );
        prepare_targeted_bionic( who, lighter );
        REQUIRE( can_light_fireplace_with_bionic( who ) );
        const auto power = who.get_power_level();
        submit();
        REQUIRE( here.get_field( tile, fire ) );
        CHECK( who.get_power_level() == power - lighter->power_activate );
        CHECK( host.get_power_level() == host_power );

        who.set_moves( 100 );
        choice.action = fireplace_action::extinguish;
        submit();
        REQUIRE( here.get_field( tile, fire ) );
        who.set_wielded_item( item( itype_id( "rock" ) ) );
        submit();
        CHECK_FALSE( here.get_field( tile, fire ) );
    }

    SECTION( "a burning brazier needs consent and can only be recovered once" ) {
        REQUIRE( here.add_field( tile, fire, 1 ) );
        deployed_furniture_selection teardown{ who.pos_abs(), here.get_abs( tile ), brazier };
        const auto request = [&]() {
            return fixture.request( who, "start", [&]( JsonOut & out ) {
                out.member( "kind", "take_down_furniture" );
                out.member( "furniture", teardown );
            } );
        };
        fixture.run( who, request() );
        REQUIRE( here.furn( tile ) == brazier );
        teardown.allow_burning = true;
        fixture.run( who, request() );
        REQUIRE_FALSE( here.has_furn( tile ) );
        fixture.run( who, request() );
        CHECK( here.get_field( tile, fire ) );
        int recovered = 0;
        for( const item &entry : here.i_at( tile ) ) {
            recovered += entry.typeId() == itype_id( "brazier" ) ? 1 : 0;
        }
        CHECK( recovered == 1 );
    }
}


TEST_CASE( "owned_fire_uses_the_selected_tinder_once_and_rejects_replaced_tinder",
           "[mp_inventory_activity][fire_start_owned]" )
{
    reload_fixture fixture;
    npc &who = fixture.remote();
    bind_feedback_player( who, 'a', 701 );
    map &here = get_map();
    get_avatar().setpos( here, tripoint_bub_ms( 30, 30, 0 ), false );
    const auto target = who.pos_bub() + tripoint::east;
    const auto supply = who.pos_bub() + tripoint::south;
    item fuel( itype_id( "paper" ) );
    fuel.charges = 200;
    here.add_item( target, fuel );
    REQUIRE( ccb::domains::maps::is_flammable( here,  target ) );
    who.set_wielded_item( item( itype_id( "lighter" ) ) );
    item_location tool = who.get_wielded_item();
    tool->ammo_set( itype_id( "butane" ), 100 );
    tool->set_flag( flag_id( "REQUIRES_TINDER" ) );
    item_location tinder( map_cursor( get_map(), supply ), &here.add_item( supply, item( itype_id( "twig" ) ) ) );
    const std::string outcome = GENERATE( "finish", "replace", "cancel", "missing_choice" );
    const auto selected = outcome == "missing_choice" ? item_location() : tinder;
    fixture.run( who, fire_request( fixture, who, tool, target, selected ) );
    if( outcome == "missing_choice" ) {
        CHECK_FALSE( who.mind().activity );
        CHECK( tinder );
    } else {
        REQUIRE( who.mind().activity.id() == activity_id( "ACT_START_FIRE" ) );
        CHECK( tinder );
        save_reload_activity( who );
        if( outcome == "replace" ) {
            tinder.remove_item();
            tinder = item_location( map_cursor( get_map(), supply ), &here.add_item( supply,
                item( itype_id( "twig" ) ) ) );
        }
        who.set_moves( 100 );
        fixture.run( who, fixture.request( who, outcome == "cancel" ? "cancel" : "step" ) );
        if( outcome == "finish" ) {
            REQUIRE( who.mind().activity.id() == activity_id( "ACT_START_FIRE" ) );
            CHECK_FALSE( tinder );
            CHECK( here.i_at( supply ).empty() );
            save_reload_activity( who );
            who.mind().activity.moves_left = 1;
            who.set_moves( 100 );
            const std::string finish = fixture.request( who, "step" );
            fixture.run( who, finish );
            fixture.run( who, finish );
        } else {
            CHECK( tinder );
        }
        CHECK_FALSE( who.mind().activity );
    }
    CHECK( static_cast<bool>( here.get_field( target,
            field_type_id( "fd_fire" ) ) ) == ( outcome == "finish" ) );
    CHECK( tool->ammo_remaining() == ( outcome == "finish" ? 99 : 100 ) );
    CHECK_FALSE( get_avatar().mind().activity );
}


TEST_CASE( "client_fire_selection_does_not_clear_or_spend_from_a_smoking_rack",
           "[mp_inventory_activity][fire_start_owned]" )
{
    reload_fixture fixture;
    avatar &who = get_avatar();
    map &here = get_map();
    const auto target = who.pos_bub() + tripoint::east;
    here.furn_set( target, furn_str_id( "f_smoking_rack" ) );
    item_location contents( map_cursor( get_map(), target ), &here.add_item( target,
            item( itype_id( "rock" ) ) ) );
    who.set_wielded_item( item( itype_id( "lighter" ) ) );
    item_location tool = who.get_wielded_item();
    tool->ammo_set( itype_id( "butane" ), 100 );
    cata_mp::set_client_mode( true );
    who.set_moves( 100 );
    const auto rng = rng_get_engine();
    std::string method = "firestarter";
    REQUIRE( cata_mp::client_activate_item( tool, method, here.get_abs( target ) ) );
    CHECK( cata_mp::inventory_activity_view( who.mind().activity ) );
    CHECK( contents );
    CHECK( contents.pos_bub( here ) == target );
    CHECK( tool->ammo_remaining() == 100 );
    CHECK( rng_get_engine() == rng );
    CHECK( here.furn( target ) == furn_str_id( "f_smoking_rack" ) );
    CHECK_FALSE( here.get_field( target, field_type_id( "fd_fire" ) ) );
}


TEST_CASE( "owned_item_moving_conserves_charges_and_uses_the_selected_cargo_after_reload",
           "[mp_inventory_activity][item_move_owned]" )
{
    reload_fixture fixture;
    npc &who = fixture.remote();
    map &here = get_map();
    const auto origin = who.pos_bub();
    const auto ground = origin + tripoint::west;
    const auto cargo = origin + tripoint::east;
    for( const auto &pos : {
             ground, origin, cargo
         } ) {
        here.ter_set( pos, ter_id( "t_floor" ) );
    }
    vehicle *veh = here.add_vehicle( vproto_id( "none" ), cargo, 0_degrees, 0,
                                     veh_spawn_status::UNDAMAGED );
    REQUIRE( veh );
    veh->set_owner( who.get_faction_id() );
    REQUIRE( ccb::domains::vehicles::topology::install_part( *(veh),  here, point_rel_ms::zero, vpart_id( "frame" ) ) >= 0 );
    const int trunk = ccb::domains::vehicles::topology::install_part( *(veh),  here, point_rel_ms::zero, vpart_id( "trunk" ) );
    REQUIRE( trunk >= 0 );
    veh->refresh();
    ccb::domains::maps::add_vehicle_to_cache( here,  veh );
    REQUIRE( here.veh_at( cargo ).cargo() );

    const itype_id nail( "nail" );
    who.set_wielded_item( item( nail, calendar::turn, 60 ) );
    const auto carried = who.get_wielded_item();
    REQUIRE( carried );
    const auto start = [&]( const item_move_selection & selection ) {
        who.set_moves( 100 );
        fixture.run( who, fixture.request( who, "start", [&]( JsonOut & out ) {
            out.member( "kind", "item_move" );
            out.member( "move", selection );
        } ) );
    };
    const auto endpoint = [&]( const tripoint_bub_ms & pos ) {
        return tool_activity_target::capture( here, here.get_abs( pos ) );
    };
    const auto step = [&]() {
        who.set_moves( 100 );
        const auto wire = fixture.request( who, "step" );
        fixture.run( who, wire );
        return wire;
    };

    item_move_selection drop;
    drop.origin = who.pos_abs();
    drop.target = endpoint( ground );
    drop.dropping = true;
    drop.items.emplace_back( capture_item_source( who, carried ), 40 );
    start( drop );
    REQUIRE( cata_mp::owns_inventory_activity( who ) );
    CHECK( carried->count() == 60 );
    const auto drop_step = step();
    CHECK_FALSE( who.mind().activity );
    REQUIRE( here.i_at( ground ).size() == 1 );
    item_location pile( map_cursor( get_map(), ground ), &here.i_at( ground ).only_item() );
    REQUIRE( pile->count() == 40 );
    CHECK( carried->count() == 20 );
    fixture.run( who, drop_step );
    CHECK( pile->count() == 40 );

    item_move_selection load;
    load.origin = who.pos_abs();
    load.target = endpoint( cargo );
    load.cargo = veh->part( trunk ).get_base().uid().get_value();
    load.items.emplace_back( capture_item_source( who, pile ), 25 );
    auto forged = load;
    ++forged.cargo;
    start( forged );
    REQUIRE_FALSE( who.mind().activity );
    CHECK( pile->count() == 40 );
    CHECK( veh->get_items( veh->part( trunk ) ).empty() );

    start( load );
    REQUIRE( cata_mp::owns_inventory_activity( who ) );
    save_reload_activity( who );
    REQUIRE( cata_mp::owns_inventory_activity( who ) );
    SECTION( "the original part receives exactly the selected charges" ) {
        step();
        REQUIRE( veh->get_items( veh->part( trunk ) ).size() == 1 );
        CHECK( veh->get_items( veh->part( trunk ) ).only_item().count() == 25 );
        CHECK( pile->count() == 15 );
        CHECK( carried->count() == 20 );
    }
    SECTION( "a replacement part at the same tile is not the destination" ) {
        veh->part( trunk ).set_base( item( veh->part( trunk ).get_base() ) );
        REQUIRE( veh->part( trunk ).get_base().uid().get_value() != load.cargo );
        step();
        CHECK( veh->get_items( veh->part( trunk ) ).empty() );
        CHECK( pile->count() == 40 );
    }
    CHECK_FALSE( who.mind().activity );
    CHECK_FALSE( get_avatar().mind().activity );
}


TEST_CASE( "owned_appliance_conversion_uses_the_registered_device_and_client_direction",
           "[mp_inventory_activity][appliance_conversion_owned]" )
{
    reload_fixture fixture;
    npc &who = fixture.remote();
    bind_feedback_player( who, 'a', 701 );
    const faction_id owner( "free_merchants" );
    who.set_fac( owner );
    map &here = get_map();
    const tripoint_bub_ms tile = who.pos_bub( here ) + tripoint::east;
    const bool directed = GENERATE( false, true );
    const furn_str_id furniture( directed ? "f_arcade_machine" : "f_arcfurnace_empty" );
    const itype_id appliance( directed ? "arcade_machine" : "arc_furnace" );
    here.ter_set( tile, ter_id( "t_floor" ) );
    REQUIRE( here.furn_set( tile, furniture ) );
    appliance_conversion_selection choice{ who.pos_abs(),
                                           tool_activity_target::capture( here, here.get_abs( tile ) ), itype_id( "standing_lamp" ),
                                           directed ? std::make_optional( 90.0 ) : std::nullopt
                                         };
    const auto request = [&]() {
        return fixture.request( who, "start", [&]( JsonOut & out ) {
            out.member( "kind", "appliance_conversion" );
            out.member( "conversion", choice );
        } );
    };
    fixture.run( who, request() );
    CHECK( here.furn( tile ) == furniture );
    CHECK_FALSE( here.veh_at( tile ) );

    choice.appliance = appliance;
    const std::string convert = request();
    fixture.run( who, convert );
    REQUIRE_FALSE( here.has_furn( tile ) );
    const auto converted = here.veh_at( tile );
    REQUIRE( converted );
    CHECK( converted->vehicle().is_appliance() );
    CHECK( converted->vehicle().get_owner() == owner );
    const vehicle_part &installed = converted->vehicle().part( converted->part_index() );
    CHECK( installed.get_base().typeId() == appliance );
    if( directed ) {
        CHECK( installed.direction == 90_degrees );
    }
    CHECK( fixture.reload.refresh_observers );
    const int64_t identity = converted->vehicle().uid().get_value();
    fixture.run( who, convert );
    fixture.run( who, request() );
    const auto remaining = here.veh_at( tile );
    REQUIRE( remaining );
    CHECK( remaining->vehicle().uid().get_value() == identity );
}


TEST_CASE( "owned_arc_furnace_finishes_only_the_observed_legacy_batch",
           "[mp_inventory_activity][arc_furnace_owned]" )
{
    reload_fixture fixture;
    const restore_on_out_of_scope restore_turn( calendar::turn );
    calendar::turn = calendar::turn_zero + 1_days;
    npc &who = fixture.remote();
    bind_feedback_player( who, 'a', 701 );
    map &here = get_map();
    const auto tile = who.pos_bub( here ) + tripoint::east;
    const furn_str_id firing( "f_arcfurnace_full" );
    const furn_str_id idle( "f_arcfurnace_empty" );
    const itype_id carbide( "chem_carbide" );
    here.ter_set( tile, ter_id( "t_floor" ) );
    REQUIRE( here.furn_set( tile, firing ) );
    item &batch = ccb::domains::maps::add_item_unprocessed( here,  tile, item( carbide, calendar::turn, 4 ) );
    const itype_id rock( "rock" );
    ccb::domains::maps::add_item_unprocessed( here,  tile, item( rock ) );
    arc_furnace::completion choice{ who.pos_abs(),
    tool_activity_target::capture( here, here.get_abs( tile ) ), { { batch.uid().get_value(), 4 } }
                                  };
    const auto request = [&]() {
        return fixture.request( who, "start", [&]( JsonOut & out ) {
            out.member( "kind", "finish_arc_furnace" );
            out.member( "furnace", choice );
        } );
    };
    fixture.run( who, request() );
    REQUIRE( here.furn( tile ) == firing );
    calendar::turn += 2_hours;
    batch.charges += 1;
    fixture.run( who, request() );
    REQUIRE( here.furn( tile ) == firing );
    CHECK( batch.charges == 5 );
    REQUIRE( arc_furnace::inspect( who, here, tile, choice ) );
    const std::string finish = request();
    fixture.run( who, finish );
    REQUIRE( here.furn( tile ) == idle );
    fixture.run( who, finish );
    int charges = 0;
    int rocks = 0;
    for( const item &entry : here.i_at( tile ) ) {
        if( entry.typeId() == carbide ) {
            charges += entry.charges;
        } else if( entry.typeId() == rock ) {
            ++rocks;
        }
    }
    CHECK( charges == 5 );
    CHECK( rocks == 1 );
}


TEST_CASE( "owned_stook_checks_the_selected_batch_and_waits_for_all_grain",
           "[mp_inventory_activity][stook_owned]" )
{
    reload_fixture fixture;
    const restore_on_out_of_scope restore_turn( calendar::turn );
    calendar::turn = calendar::turn_zero + 30_days;
    npc &who = fixture.remote();
    bind_feedback_player( who, 'a', 701 );
    map &here = get_map();
    const tripoint_bub_ms tile = who.pos_bub( here ) + tripoint::east;
    const furn_str_id idle( "f_stook_empty" );
    const furn_str_id drying( "f_stook_full" );
    here.ter_set( tile, ter_id( "t_grass" ) );
    REQUIRE( here.furn_set( tile, idle ) );
    ccb::domains::maps::build_map_cache( here,  tile.z() );
    REQUIRE( here.is_outside( tile ) );
    const auto wheat_birthday = calendar::turn - 5_days;
    const auto buckwheat_birthday = calendar::turn - 1_days;
    item &wheat = ccb::domains::maps::add_item_unprocessed( here,  tile, item( itype_id( "wheat_stalks" ), wheat_birthday,
        2 ) );
    ccb::domains::maps::add_item_unprocessed( here,  tile, item( itype_id( "buckwheat_stalks" ), buckwheat_birthday, 3 ) );
    const auto stand = stook::inspect( who, here, tile, stook::operation::stand );
    REQUIRE( stand );
    const auto request = [&]( const stook::command & command ) {
        return fixture.request( who, "start", [&]( JsonOut & out ) {
            out.member( "kind", "stook" );
            out.member( "stook", command );
        } );
    };

    ++wheat.charges;
    fixture.run( who, request( *stand ) );
    CHECK( here.furn( tile ) == idle );
    --wheat.charges;
    fixture.run( who, request( *stand ) );
    REQUIRE( here.furn( tile ) == drying );

    calendar::turn += 10_days;
    stook::command early{ stook::operation::harvest, who.pos_abs(),
                          tool_activity_target::capture( here, here.get_abs( tile ) ), stand->batch
                        };
    fixture.run( who, request( early ) );
    CHECK( here.furn( tile ) == drying );
    CHECK_FALSE( stook::inspect( who, here, tile, stook::operation::harvest ) );

    calendar::turn += 3_days;
    const itype_id meat( "meat" );
    ccb::domains::maps::add_item_unprocessed( here,  tile, item( meat ) );
    const auto harvest = stook::inspect( who, here, tile, stook::operation::harvest );
    REQUIRE( harvest );
    const std::string finish = request( *harvest );
    fixture.run( who, finish );
    REQUIRE_FALSE( here.has_furn( tile ) );
    fixture.run( who, finish );
    const map_stack products = here.i_at( tile );
    REQUIRE( products.size() == 3 );
    int dried_wheat = 0;
    int dried_buckwheat = 0;
    int unchanged_meat = 0;
    for( const item &entry : products ) {
        if( entry.typeId() == itype_id( "dry_wheat_stalks" ) ) {
            dried_wheat += entry.count();
            CHECK( ccb::domains::items::birthday( entry ) == wheat_birthday );
        } else if( entry.typeId() == itype_id( "dry_buckwheat_stalks" ) ) {
            dried_buckwheat += entry.count();
            CHECK( ccb::domains::items::birthday( entry ) == buckwheat_birthday );
        } else if( entry.typeId() == meat ) {
            ++unchanged_meat;
        }
    }
    CHECK( dried_wheat == 2 );
    CHECK( dried_buckwheat == 3 );
    CHECK( unchanged_meat == 1 );
}


TEST_CASE( "owned_furniture_autoclave_validates_water_batch_and_cycle",
           "[mp_inventory_activity][autoclave_owned]" )
{
    reload_fixture fixture;
    const restore_on_out_of_scope restore_turn( calendar::turn );
    calendar::turn = calendar::turn_zero + 1_days;
    npc &who = fixture.remote();
    bind_feedback_player( who, 'a', 701 );
    map &here = get_map();
    const tripoint_bub_ms tile = who.pos_bub( here ) + tripoint::east;
    const tripoint_bub_ms supply = who.pos_bub( here ) + tripoint::west;
    const furn_str_id idle( "f_autoclave" );
    const furn_str_id running( "f_autoclave_full" );
    const itype_id water( "water_clean" );
    const flag_id unpacked_flag( "NO_PACKED" );
    const flag_id unsterile( "NO_STERILE" );
    REQUIRE( here.furn_set( tile, idle ) );

    item cbm( itype_id( "bio_power_storage" ), calendar::turn - 1_hours );
    cbm.unset_flag( flag_FILTHY );
    cbm.unset_flag( unpacked_flag );
    cbm.set_flag( unsterile );
    item &packed = ccb::domains::maps::add_item_unprocessed( here,  tile, cbm );
    cbm.set_flag( unpacked_flag );
    item &unpacked = ccb::domains::maps::add_item_unprocessed( here,  tile, cbm );
    REQUIRE_FALSE( packed.is_null() );
    REQUIRE_FALSE( unpacked.is_null() );

    item can( itype_id( "jerrycan_big" ), calendar::turn );
    REQUIRE( can.put_in( item( water, calendar::turn, 32 ), pocket_type::CONTAINER ).success() );
    who.set_wielded_item( can );
    item &nearby = ccb::domains::maps::add_item_unprocessed( here,  supply, can );
    REQUIRE_FALSE( nearby.is_null() );

    auto start = autoclave::inspect( who, here, tile, autoclave::operation::start );
    REQUIRE( start );
    start->components = { { usage_from::both, item_comp( water, 64 ) } };
    const auto request = [&]( const autoclave::command & command ) {
        return fixture.request( who, "start", [&]( JsonOut & out ) {
            out.member( "kind", "autoclave" );
            out.member( "autoclave", command );
        } );
    };

    autoclave::command invalid = *start;
    invalid.components.front().use_from = usage_from::player;
    fixture.run( who, request( invalid ) );
    CHECK( here.furn( tile ) == idle );
    unpacked.set_flag( flag_FILTHY );
    fixture.run( who, request( *start ) );
    CHECK( here.furn( tile ) == idle );
    CHECK( ccb::domains::items::age( packed, calendar::turn ) == 1_hours );
    CHECK( who.charges_of( water ) == 32 );
    CHECK( nearby.charges_of( water ) == 32 );

    unpacked.unset_flag( flag_FILTHY );
    const std::string start_request = request( *start );
    fixture.run( who, start_request );
    REQUIRE( here.furn( tile ) == running );
    fixture.run( who, start_request );
    CHECK( who.charges_of( water ) == 0 );
    CHECK( nearby.charges_of( water ) == 0 );
    CHECK( ccb::domains::items::age( packed, calendar::turn ) == 0_turns );

    const autoclave::command early{ autoclave::operation::finish, who.pos_abs(),
                                    tool_activity_target::capture( here, here.get_abs( tile ) ), start->batch, {}, {}
                                  };
    fixture.run( who, request( early ) );
    CHECK( here.furn( tile ) == running );
    CHECK( packed.has_flag( unsterile ) );
    calendar::turn += 90_minutes;
    const auto finish = autoclave::inspect( who, here, tile, autoclave::operation::finish );
    REQUIRE( finish );
    fixture.run( who, request( *finish ) );
    CHECK( here.furn( tile ) == idle );
    CHECK_FALSE( packed.has_flag( unsterile ) );
    CHECK( unpacked.has_flag( unsterile ) );
}


TEST_CASE( "owned_mill_loads_once_brakes_and_finishes_on_the_native_clock",
           "[mp_inventory_activity][mill_owned]" )
{
    reload_fixture fixture;
    const restore_on_out_of_scope restore_turn( calendar::turn );
    calendar::turn = calendar::turn_zero + 1_days;
    npc &who = fixture.remote();
    bind_feedback_player( who, 'a', 701 );
    map &here = get_map();
    const tripoint_bub_ms tile = who.pos_bub( here ) + tripoint::east;
    const furn_str_id wind( "f_wind_mill" );
    const itype_id rice( "dry_rice" );
    const itype_id flour( "flour_wheat_free" );
    here.ter_set( tile, ter_id( "t_grass" ) );
    REQUIRE( here.furn_set( tile, wind ) );
    ccb::domains::maps::build_map_cache( here,  tile.z() );
    REQUIRE( here.is_outside( tile ) );
    who.set_wielded_item( item( rice, calendar::turn, 20 ) );

    const auto request = [&]( const mill::command & command ) {
        return fixture.request( who, "start", [&]( JsonOut & out ) {
            out.member( "kind", "mill" );
            out.member( "mill", command );
        } );
    };
    mill::command load = mill::inspect( who, here, tile );
    load.action = mill::operation::load;
    load.input = comp_selection<item_comp> { usage_from::player, item_comp( rice, 10 ) };
    const std::string load_request = request( load );
    fixture.run( who, load_request );
    fixture.run( who, load_request );
    CHECK( who.charges_of( rice ) == 10 );
    REQUIRE( here.i_at( tile ).size() == 1 );
    item &grain = *here.i_at( tile ).begin();
    REQUIRE( grain.typeId() == rice );
    CHECK( grain.count() == 10 );

    who.set_moves( 100 );
    const mill::command start = mill::inspect( who, here, tile );
    ++grain.charges;
    fixture.run( who, request( start ) );
    CHECK_FALSE( mill::is_active( here, tile ) );
    --grain.charges;
    fixture.run( who, request( start ) );
    REQUIRE( mill::is_active( here, tile ) );
    CHECK( grain.has_flag( flag_PROCESSING ) );
    mill::command stop = mill::inspect( who, here, tile );
    stop.action = mill::operation::stop;
    fixture.run( who, request( stop ) );
    REQUIRE( here.furn( tile ) == wind );
    REQUIRE( here.i_at( tile ).size() == 1 );
    CHECK_FALSE( grain.has_flag( flag_PROCESSING ) );

    fixture.run( who, request( mill::inspect( who, here, tile ) ) );
    REQUIRE( mill::is_active( here, tile ) );
    item *clock = nullptr;
    for( item &entry : here.i_at( tile ) ) {
        if( entry.typeId() == mill::clock_type ) {
            clock = &entry;
        }
    }
    REQUIRE( clock );
    calendar::turn += mill::duration - 1_minutes;
    CHECK_FALSE( ccb::domains::items::process( *(clock),  here, nullptr, tile ) );
    CHECK( mill::is_active( here, tile ) );
    calendar::turn += 1_minutes;
    REQUIRE( ccb::domains::items::process( *(clock),  here, nullptr, tile ) );
    here.i_rem( tile, clock );
    CHECK( here.furn( tile ) == wind );
    int produced = 0;
    for( const item &entry : here.i_at( tile ) ) {
        CHECK( entry.typeId() == flour );
        produced += entry.count();
    }
    CHECK( produced == 40 );
}


TEST_CASE( "owned_furniture_reload_checks_capacity_and_moves_only_the_selected_stack",
           "[mp_inventory_activity][furniture_reload_owned]" )
{
    reload_fixture fixture;
    npc &who = fixture.remote();
    bind_feedback_player( who, 'a', 701 );
    map &here = get_map();
    const tripoint_bub_ms origin = who.pos_bub( here );
    const tripoint_bub_ms station = origin + tripoint::east;
    const tripoint_bub_ms supply_tile = origin + tripoint::west;
    const itype_id charcoal( "charcoal" );
    REQUIRE( here.furn_set( station, furn_str_id( "f_forge" ) ) );
    furniture_reload::command choice;
    choice.origin = who.pos_abs();
    choice.target = tool_activity_target::capture( here, here.get_abs( station ) );
    choice.type = charcoal;
    const auto request = [&]() {
        return fixture.request( who, "start", [&]( JsonOut & out ) {
            out.member( "kind", "furniture_reload" );
            out.member( "reload", choice );
        } );
    };

    SECTION( "loading rechecks capacity and debits the selected nearby supply once" ) {
        const int capacity = furniture_reload::remaining_capacity( here, station, item( charcoal ) );
        REQUIRE( capacity > 1 );
        ccb::domains::maps::add_item_unprocessed( here,  station, item( charcoal, calendar::turn, capacity - 1 ) );
        item &supply = ccb::domains::maps::add_item_unprocessed( here,  supply_tile, item( charcoal, calendar::turn, 4 ) );
        const item_location source( map_cursor( get_map(), supply_tile ), &supply );
        choice.source = capture_item_source( who, source );
        choice.quantity = 2;
        fixture.run( who, request() );
        REQUIRE( supply.charges == 4 );
        CHECK_FALSE( fixture.reload.refresh_observers );

        choice.quantity = 1;
        const std::string load = request();
        fixture.run( who, load );
        CHECK( supply.charges == 3 );
        CHECK( furniture_reload::remaining_capacity( here, station, *source ) == 0 );
        const auto &tiles = fixture.reload.changed_tiles;
        CHECK( std::find( tiles.begin(), tiles.end(), here.get_abs( supply_tile ) ) != tiles.end() );
        who.set_moves( 100 );
        fixture.run( who, load );
        CHECK( supply.charges == 3 );
    }

    SECTION( "unloading retrieves only the selected stack from the sealed forge" ) {
        const bool stash = GENERATE( false, true );
        if( stash ) {
            REQUIRE( who.wear_item( item( itype_id( "backpack" ) ), false ).has_value() );
        }
        const auto birthday = calendar::turn - 1_days;
        item &retained = ccb::domains::maps::add_item_unprocessed( here,  station, item( charcoal, calendar::turn, 4 ) );
        item &unloaded = ccb::domains::maps::add_item_unprocessed( here,  station, item( charcoal, birthday, 5 ) );
        choice.action = furniture_reload::operation::unload;
        choice.source = capture_item_source( who, item_location( map_cursor( get_map(), station ), &unloaded ) );
        const std::string unload = request();
        fixture.run( who, unload );
        REQUIRE( here.i_at( station ).size() == 1 );
        CHECK( retained.charges == 4 );
        who.set_moves( 100 );
        fixture.run( who, unload );
        if( stash ) {
            CHECK( here.i_at( origin ).empty() );
            CHECK( who.charges_of( charcoal ) == 5 );
        } else {
            REQUIRE( here.i_at( origin ).size() == 1 );
            CHECK( here.i_at( origin ).only_item().charges == 5 );
            CHECK( ccb::domains::items::birthday( here.i_at( origin ).only_item() ) == birthday );
        }
    }
}


TEST_CASE( "owned_keg_actions_conserve_liquid_across_refill_drinking_and_saved_dispensing",
           "[mp_inventory_activity][keg_owned]" )
{
    reload_fixture fixture;
    npc &who = fixture.remote();
    bind_feedback_player( who, 'a', 701 );
    map &here = get_map();
    const auto tile = who.pos_bub() + tripoint::east;
    const itype_id water( "water_clean" );
    const itype_id bottle( "bottle_plastic" );
    REQUIRE( here.furn_set( tile, furn_str_id( "f_wood_keg" ) ) );
    keg::command choice;
    choice.origin = who.pos_abs();
    choice.target = tool_activity_target::capture( here, here.get_abs( tile ) );
    const auto submit = [&]() {
        who.set_moves( 100 );
        fixture.run( who, fixture.request( who, "start", [&]( JsonOut & out ) {
            out.member( "kind", "keg" );
            out.member( "keg", choice );
        } ) );
    };
    const auto step = [&]() {
        who.set_moves( 100 );
        fixture.run( who, fixture.request( who, "step" ) );
    };

    SECTION( "refilling a nearly full keg debits only the selected player's liquid" ) {
        item portable( bottle );
        REQUIRE( portable.put_in( item( water, calendar::turn, 2 ), pocket_type::CONTAINER ).success() );
        who.set_wielded_item( portable );
        avatar &host = get_avatar();
        host.set_wielded_item( std::move( portable ) );
        item_location source = who.get_wielded_item();
        item_location host_source = host.get_wielded_item();
        item initial( water, calendar::turn );
        const int limit = ccb::domains::items::charges_per_volume( initial,  keg::capacity( here, tile ) );
        REQUIRE( limit > 2 );
        initial.charges = limit - 1;
        item &batch = ccb::domains::maps::add_item_unprocessed( here,  tile, std::move( initial ), true );
        ccb::domains::maps::add_item_unprocessed( here,  tile, item( itype_id( "rock" ) ) );
        choice.batch = batch.uid().get_value();
        choice.supplies = { capture_item_source( host, item_location( host_source, &host_source->only_item() ) ) };
        submit();
        REQUIRE( batch.charges == limit - 1 );
        REQUIRE( host_source->only_item().charges == 2 );

        choice.supplies = { capture_item_source( who, item_location( source, &source->only_item() ) ) };
        submit();
        CHECK( batch.charges == limit );
        CHECK( source->only_item().charges == 1 );
        CHECK( here.i_at( tile ).size() == 2 );
        submit();
        CHECK( batch.charges == limit );
        CHECK( source->only_item().charges == 1 );
    }

    SECTION( "dispensing stops at capacity and rejects a replaced destination after loading" ) {
        item &batch = ccb::domains::maps::add_item_unprocessed( here,  tile, item( water, calendar::turn, 5 ), true );
        choice.batch = batch.uid().get_value();
        who.set_wielded_item( item( bottle ) );
        choice.action = keg::operation::dispense;
        choice.destination.emplace();
        choice.destination->source = choice.batch;
        choice.destination->kind = LD_ITEM;
        choice.destination->container = capture_item_source( who, who.get_wielded_item() );
        submit();
        REQUIRE( who.mind().activity.id() == activity_id( "ACT_FILL_LIQUID" ) );
        save_reload_activity( who );
        SECTION( "same bottle" ) {
            step();
            REQUIRE_FALSE( ccb::domains::items::is_container_empty( *(who.get_wielded_item()) ) );
            CHECK( who.get_wielded_item()->only_item().charges == 2 );
            CHECK( batch.charges == 3 );
            step();
            CHECK_FALSE( who.mind().activity );
            CHECK( batch.charges == 3 );
        }
        SECTION( "different bottle of the same type" ) {
            who.set_wielded_item( item( bottle ) );
            step();
            CHECK_FALSE( who.mind().activity );
            CHECK( ccb::domains::items::is_container_empty( *(who.get_wielded_item()) ) );
            CHECK( batch.charges == 5 );
        }
    }

    SECTION( "canceling a drink keeps the serving in the keg" ) {
        item &batch = ccb::domains::maps::add_item_unprocessed( here,  tile, item( water, calendar::turn, 3 ), true );
        choice.batch = batch.uid().get_value();
        choice.action = keg::operation::drink;
        choice.allow_consequences = true;
        who.set_thirst( 100 );
        const auto water_before = who.metabolism().stomach.get_water();
        submit();
        REQUIRE( who.mind().activity.id() == activity_id( "ACT_CONSUME" ) );
        fixture.run( who, fixture.request( who, "cancel" ) );
        REQUIRE_FALSE( who.mind().activity );
        CHECK( batch.charges == 3 );
        CHECK( who.metabolism().stomach.get_water() == water_before );
        submit();
        REQUIRE( who.mind().activity.id() == activity_id( "ACT_CONSUME" ) );
        who.mind().activity.moves_left = 1;
        step();
        CHECK( batch.charges == 2 );
        CHECK( who.metabolism().stomach.get_water() > water_before );
    }
}


TEST_CASE( "owned_fermentation_conserves_supplies_and_resumes_exact_bottling",
           "[mp_inventory_activity][fermentation_owned]" )
{
    using fermentation_vessel::operation;
    const bool compost = GENERATE( false, true );
    reload_fixture fixture;
    const restore_on_out_of_scope restore_turn( calendar::turn );
    calendar::turn = calendar::turn_zero + 12_hours;
    npc &who = fixture.remote();
    map &here = get_map();
    const auto target = who.pos_bub() + tripoint::east;
    const furn_str_id open( compost ? "f_compost_empty" : "f_fvat_wood_empty" );
    const furn_str_id closed( compost ? "f_compost_full" : "f_fvat_wood_full" );
    const itype_id feed( compost ? "fermentable_liquid_mixture" : "brew_kvass" );
    const itype_id product( compost ? "fermented_fertilizer_liquid" : "kvass" );
    here.ter_set( target, ter_str_id( "t_floor" ) );
    REQUIRE( here.furn_set( target, open ) );
    item jug( itype_id( "jug_plastic" ), calendar::turn );
    constexpr int batch_size = 4;
    REQUIRE( jug.put_in( item( feed, calendar::turn, batch_size ), pocket_type::CONTAINER ).success() );
    who.set_wielded_item( std::move( jug ) );
    item_location container = who.get_wielded_item();
    REQUIRE( container );
    const item_location supply( container, &container->only_item() );

    const auto submit = [&]( const fermentation_vessel::command & command ) {
        who.set_moves( 100 );
        fixture.run( who, fixture.request( who, "start", [&]( JsonOut & out ) {
            out.member( "kind", "fermentation" );
            out.member( "vessel", command );
        } ) );
    };
    const auto capture = [&]( operation action ) {
        const auto items = here.i_at( target );
        return fermentation_vessel::capture( who, here, target, action,
                                             items.empty() ? nullptr : &*items.begin() );
    };
    auto deposit = capture( operation::deposit );
    deposit.start_after_deposit = true;
    deposit.supplies.push_back( capture_item_source( who, supply ) );
    auto forged = deposit;
    forged.supplies.front().path.back() += 1000;
    submit( forged );
    REQUIRE( here.i_at( target ).empty() );
    CHECK( container->only_item().charges == batch_size );

    submit( deposit );
    REQUIRE( here.furn( target ) == closed );
    REQUIRE( here.i_at( target ).size() == 1 );
    CHECK( here.i_at( target ).only_item().charges == batch_size );
    CHECK( container->empty() );
    submit( deposit );
    CHECK( here.i_at( target ).only_item().charges == batch_size );

    const auto finish = capture( operation::finish );
    const time_duration fermentation_time = fermentation_vessel::duration( here.furn( target ),
        here.i_at( target ).only_item() );
    REQUIRE( fermentation_time > 0_turns );
    submit( finish );
    CHECK( here.i_at( target ).only_item().typeId() == feed );
    if( compost && fermentation_time > 31_days ) {
        calendar::turn += 31_days;
        const auto collect = capture( operation::gather_gas );
        REQUIRE( fermentation_vessel::gas_days_available( here.i_at( target ).only_item(), calendar::turn ) == 1 );
        submit( collect );
        CHECK( ccb::domains::items::age( here.i_at( target ).only_item(), calendar::turn ) == 31_days );
        CHECK( fermentation_vessel::gas_days_available( here.i_at( target ).only_item(), calendar::turn ) == 0 );
        const auto gas_charges = who.charges_of( itype_id( "biogas" ) );
        const auto items_after = here.i_at( who.pos_bub() ).size();
        submit( collect );
        CHECK( who.charges_of( itype_id( "biogas" ) ) == gas_charges );
        CHECK( here.i_at( who.pos_bub() ).size() == items_after );
        CHECK( fermentation_vessel::gas_days_available( here.i_at( target ).only_item(), calendar::turn ) == 0 );
    }
    calendar::turn += fermentation_time;
    submit( finish );
    REQUIRE( here.i_at( target ).size() == 1 );
    const item &result = here.i_at( target ).only_item();
    REQUIRE( result.typeId() == product );
    REQUIRE( result.charges == batch_size );
    const int first_pour = std::min( batch_size,
                                     std::max( 1, ccb::domains::items::charges_per_volume( result,  units::from_liter( 4.0F / 6.0F ) ) ) );
    REQUIRE( first_pour < batch_size );
    submit( finish );
    CHECK( here.i_at( target ).only_item().charges == batch_size );

    auto drain = capture( operation::drain );
    drain.destination = unload_liquid_choice{};
    drain.destination->source = drain.batch;
    drain.destination->kind = LD_ITEM;
    drain.destination->container = capture_item_source( who, container );
    submit( drain );
    REQUIRE( cata_mp::owns_inventory_activity( who ) );
    REQUIRE( who.mind().activity.id() == activity_id( "ACT_FILL_LIQUID" ) );
    CHECK( container->empty() );
    const std::string first = fixture.request( who, "step" );
    fixture.run( who, first );
    REQUIRE_FALSE( container->empty() );
    CHECK( container->only_item().charges == first_pour );
    CHECK( here.i_at( target ).only_item().charges == batch_size - first_pour );
    fixture.run( who, first );
    CHECK( container->only_item().charges == first_pour );

    save_reload_activity( who );
    REQUIRE( cata_mp::owns_inventory_activity( who ) );
    for( int turn = 0; turn < batch_size && who.mind().activity; ++turn ) {
        who.set_moves( 100 );
        fixture.run( who, fixture.request( who, "step" ) );
    }
    CHECK_FALSE( who.mind().activity );
    CHECK( here.furn( target ) == open );
    CHECK( here.i_at( target ).empty() );
    CHECK( container->only_item().typeId() == product );
    CHECK( container->only_item().charges == batch_size );
    CHECK_FALSE( get_avatar().mind().activity );
}


TEST_CASE( "owned_smoking_rack_moves_exact_supplies_and_rejects_a_stale_quench",
           "[mp_inventory_activity][smoking_rack_owned]" )
{
    using smoking_rack::operation;
    reload_fixture fixture;
    const restore_on_out_of_scope restore_turn( calendar::turn );
    npc &who = fixture.remote();
    map &here = get_map();
    const auto origin = who.pos_bub();
    const auto target = origin + tripoint::east;
    const furn_str_id idle( "f_metal_smoking_rack" );
    const furn_str_id active( "f_metal_smoking_rack_active" );
    here.ter_set( origin, ter_str_id( "t_floor" ) );
    here.ter_set( target, ter_str_id( "t_floor" ) );
    REQUIRE( here.furn_set( target, idle ) );
    calendar::turn = calendar::turn_zero + 12_hours;
    const bionic_id lighter( "bio_lighter" );
    prepare_targeted_bionic( who, lighter );
    const auto starting_power = who.get_power_level();

    const itype_id charcoal( "charcoal" );
    const itype_id meat( "meat" );
    const auto count_on = [&]( const tripoint_bub_ms & pos, const itype_id & type ) {
        int total = 0;
        for( const item &it : here.i_at( pos ) ) {
            if( it.typeId() == type ) {
                total += it.count();
            }
        }
        return total;
    };
    const auto send = [&]( const smoking_rack::command & command ) {
        who.set_moves( 100 );
        fixture.run( who, fixture.request( who, "start", [&]( JsonOut & out ) {
            out.member( "kind", "smoking_rack" );
            out.member( "rack", command );
        } ) );
    };
    const auto capture = [&]( operation action ) {
        return smoking_rack::capture( who, here, target, action );
    };

    item_location fuel( map_cursor( get_map(), origin ),
                        &here.add_item( origin, item( charcoal, calendar::turn, 4000 ) ) );
    item_location food( map_cursor( get_map(), origin ), &here.add_item( origin, item( meat, calendar::turn ) ) );
    REQUIRE( fuel );
    REQUIRE( food );
    const int food_count = food->count();
    const int batch_fuel = smoking_rack::fuel_required( food->volume() );
    REQUIRE( batch_fuel * 2 < 3990 );
    auto load_food = capture( operation::load_food );
    load_food.items.push_back( { capture_item_source( who, food ), food_count } );
    auto load_coal = capture( operation::load_fuel );
    load_coal.items.push_back( { capture_item_source( who, fuel ), batch_fuel * 2 + 10 } );
    auto forged = load_coal;
    forged.items.front().source.position = here.get_abs( origin + tripoint( 4, 0, 0 ) );
    send( forged );
    CHECK( fuel->charges == 4000 );
    CHECK( count_on( target, charcoal ) == 0 );

    send( load_food );
    REQUIRE( count_on( target, meat ) == food_count );
    CHECK( count_on( origin, meat ) == 0 );
    send( load_coal );
    REQUIRE( count_on( target, charcoal ) == batch_fuel * 2 + 10 );
    CHECK( fuel->charges == 4000 - batch_fuel * 2 - 10 );
    send( capture( operation::fire_bionic ) );
    REQUIRE( here.furn( target ) == active );
    CHECK_FALSE( can_take_down_deployed_furniture( who, here, { who.pos_abs(), here.get_abs( target ), active } ) );
    CHECK( count_on( target, charcoal ) == batch_fuel + 10 );
    CHECK( who.get_power_level() == starting_power - lighter->power_activate );

    const auto quench_first = capture( operation::quench );
    REQUIRE( quench_first.batch > 0 );
    send( capture( operation::remove_food ) );
    CHECK( count_on( target, meat ) == food_count );
    send( quench_first );
    REQUIRE( here.furn( target ) == idle );
    CHECK( count_on( target, itype_id( "fake_smoke_plume" ) ) == 0 );
    for( const item &it : here.i_at( target ) ) {
        CHECK_FALSE( it.has_flag( flag_PROCESSING ) );
    }

    send( capture( operation::fire_bionic ) );
    REQUIRE( here.furn( target ) == active );
    REQUIRE( capture( operation::quench ).batch != quench_first.batch );
    send( quench_first );
    REQUIRE( here.furn( target ) == active );
    CHECK( count_on( target, charcoal ) == 10 );
    const int ground_fuel = count_on( origin, charcoal );
    const auto remove_excess = capture( operation::remove_fuel );
    send( remove_excess );
    CHECK( count_on( target, charcoal ) == 0 );
    CHECK( count_on( origin, charcoal ) == ground_fuel + 10 );
    send( remove_excess );
    CHECK( count_on( origin, charcoal ) == ground_fuel + 10 );

    send( capture( operation::quench ) );
    REQUIRE( here.furn( target ) == idle );
    send( capture( operation::remove_food ) );
    CHECK( count_on( target, meat ) == 0 );
    CHECK( count_on( origin, meat ) == food_count );
    const deployed_furniture_selection takedown{ who.pos_abs(), here.get_abs( target ), idle };
    who.set_moves( 100 );
    fixture.run( who, fixture.request( who, "start", [&]( JsonOut & out ) {
        out.member( "kind", "take_down_furniture" );
        out.member( "furniture", takedown );
    } ) );
    CHECK_FALSE( here.has_furn( target ) );
    CHECK( count_on( target, itype_id( "metal_smoking_rack" ) ) == 1 );
}


TEST_CASE( "owned_kiln_checks_the_operator_and_completes_the_same_batch_once",
           "[mp_inventory_activity][kiln_owned]" )
{
    reload_fixture fixture;
    const restore_on_out_of_scope restore_turn( calendar::turn );
    npc &who = fixture.remote();
    map &here = get_map();
    const auto target = who.pos_bub() + tripoint::east;
    const furn_str_id idle( "f_kiln_portable_empty" );
    const furn_str_id firing( "f_kiln_portable_full" );
    here.ter_set( target, ter_str_id( "t_floor" ) );
    REQUIRE( here.furn_set( target, idle ) );
    here.add_item( target, item( itype_id( "log" ) ) );

    const auto submit = [&]( const charcoal_kiln::command & command ) {
        who.set_moves( 100 );
        fixture.run( who, fixture.request( who, "start", [&]( JsonOut & out ) {
            out.member( "kind", "kiln" );
            out.member( "kiln", command );
        } ) );
    };
    const auto ignite = charcoal_kiln::capture( who, here, target,
        charcoal_kiln::operation::fire_bionic );
    submit( ignite );
    REQUIRE( here.furn( target ) == idle );
    REQUIRE( here.i_at( target ).size() == 1 );
    CHECK( here.i_at( target ).begin()->typeId() == itype_id( "log" ) );

    const bionic_id lighter( "bio_lighter" );
    prepare_targeted_bionic( who, lighter );
    REQUIRE( ccb::domains::character::enough_power_for( who,  lighter ) );
    const auto starting_power = who.get_power_level();
    const auto host_power = get_avatar().get_power_level();
    auto stale_origin = ignite;
    stale_origin.origin += tripoint::west;
    submit( stale_origin );
    CHECK( who.get_power_level() == starting_power );
    REQUIRE( here.furn( target ) == idle );

    submit( ignite );
    REQUIRE( here.furn( target ) == firing );
    CHECK( who.get_power_level() == starting_power - lighter->power_activate );
    CHECK( get_avatar().get_power_level() == host_power );
    REQUIRE( here.i_at( target ).size() == 1 );
    const item &batch = *here.i_at( target ).begin();
    REQUIRE( batch.typeId() == itype_id( "unfinished_charcoal" ) );
    const int expected_yield = item::find_type( itype_id( "charcoal" ) )->charges_per_volume(
                                   batch.volume() );
    REQUIRE( expected_yield > 0 );
    const auto inspect = charcoal_kiln::capture( who, here, target, charcoal_kiln::operation::inspect );
    REQUIRE( inspect.batch > 0 );

    submit( ignite );
    CHECK( who.get_power_level() == starting_power - lighter->power_activate );
    submit( inspect );
    REQUIRE( here.furn( target ) == firing );
    CHECK( here.i_at( target ).begin()->uid().get_value() == inspect.batch );

    calendar::turn += 24_hours;
    auto stale_batch = inspect;
    ++stale_batch.batch;
    submit( stale_batch );
    REQUIRE( here.furn( target ) == firing );
    item_location unrelated( map_cursor( get_map(), target ), &here.add_item( target,
            item( itype_id( "rock" ) ) ) );
    REQUIRE( unrelated );
    submit( inspect );
    REQUIRE( here.furn( target ) == idle );
    REQUIRE( unrelated );
    CHECK( unrelated.pos_bub( here ) == target );
    const auto verify_yield = [&]() {
        int charcoal = 0;
        for( const item &it : here.i_at( target ) ) {
            CHECK( it.typeId() != itype_id( "unfinished_charcoal" ) );
            if( it.typeId() == itype_id( "charcoal" ) ) {
                charcoal += it.charges;
            }
        }
        CHECK( charcoal == expected_yield );
        CHECK( here.i_at( target ).size() == 2 );
    };
    verify_yield();
    submit( inspect );
    verify_yield();
}


TEST_CASE( "client_kiln_ignition_waits_for_authoritative_state",
           "[mp_inventory_activity][kiln_owned]" )
{
    reload_fixture fixture;
    avatar &who = get_avatar();
    map &here = get_map();
    const auto target = who.pos_bub() + tripoint::east;
    const furn_str_id idle( "f_kiln_empty" );
    here.ter_set( target, ter_str_id( "t_floor" ) );
    REQUIRE( here.furn_set( target, idle ) );
    item_location wood( map_cursor( get_map(), target ), &here.add_item( target, item( itype_id( "log" ) ) ) );
    REQUIRE( wood );
    prepare_targeted_bionic( who, bionic_id( "bio_lighter" ) );
    const auto starting_power = who.get_power_level();
    const auto rng = rng_get_engine();
    cata_mp::set_client_mode( true );
    REQUIRE( cata_mp::client_kiln_command( charcoal_kiln::capture( who, here, target,
            charcoal_kiln::operation::fire_bionic ) ) );
    CHECK( cata_mp::inventory_activity_view( who.mind().activity ) );
    CHECK( here.furn( target ) == idle );
    CHECK( wood );
    CHECK( who.get_power_level() == starting_power );
    CHECK( rng_get_engine() == rng );
}
