#include "mp_inventory_test_helpers.h"
#include "domains/character/char_movement_ops.h"

using namespace mp_inventory_test;


TEST_CASE( "grab_state_belongs_to_the_character_and_survives_save_and_projection",
           "[multiplayer][grab_owned]" )
{
    reload_fixture fixture;
    npc &who = fixture.remote();
    bind_feedback_player( who, 'a', 701 );
    who.grab( object_type::VEHICLE, tripoint_rel_ms::east );
    REQUIRE( who.get_grab_type() == object_type::VEHICLE );
    CHECK( who.body_state().grab_point == tripoint_rel_ms::east );
    CHECK( get_avatar().get_grab_type() == object_type::NONE );
    const std::string mode = GENERATE( "save", "player_state", "turn_state" );
    std::ostringstream stream;
    JsonOut out( stream );
    if( mode == "save" ) {
        who.serialize( out );
        npc restored;
        restored.bind_world( &g->runtime() );
        restored.deserialize( json_loader::from_string( stream.str() ).get_object() );
        CHECK( restored.get_grab_type() == object_type::VEHICLE );
        CHECK( restored.body_state().grab_point == tripoint_rel_ms::east );
    } else {
        if( mode == "player_state" ) {
            ccb::domains::character::store_player_state( who,  out );
        } else {
            who.store_turn_state( out );
        }
        const auto rng = rng_get_engine();
        const JsonObject state = json_loader::from_string( stream.str() ).get_object();
        if( mode == "player_state" ) {
            get_avatar().load_player_state( state );
        } else {
            get_avatar().load_turn_state( state );
        }
        CHECK( get_avatar().get_grab_type() == object_type::VEHICLE );
        CHECK( get_avatar().body_state().grab_point == tripoint_rel_ms::east );
        CHECK( rng_get_engine() == rng );
    }
    who.grab( object_type::NONE );
    CHECK( who.body_state().grab_point == tripoint_rel_ms::zero );
}


TEST_CASE( "native_hauling_setup_and_completion_use_the_operator",
           "[multiplayer][hauling][grab_owned]" )
{
    reload_fixture fixture;
    npc &who = fixture.remote();
    bind_feedback_player( who, 'a', 701 );
    map &here = get_map();
    const auto source = who.pos_bub();
    item_location load = here.add_item_or_charges_ret_loc( source, item( itype_id( "test_rock" ) ) );
    ccb::domains::character::start_hauling( who,  { load } );
    who.setpos( here, source + tripoint::east );
    who.mind().activity.set_execution( activity_execution::authoritative );
    g->start_hauling( who, source );
    REQUIRE( who.mind().activity.id() == activity_id( "ACT_MOVE_ITEMS" ) );
    CHECK( who.mind().activity.execution() == activity_execution::authoritative );
    CHECK_FALSE( get_avatar().mind().activity );
    CHECK_FALSE( get_avatar().is_hauling() );
    who.set_moves( 100000 );
    who.mind().activity.actor->do_turn( who.mind().activity, who );
    CHECK_FALSE( who.mind().activity );
    CHECK( ccb::domains::maps::get_haulable_items( here,  source ).empty() );
    REQUIRE( who.inventory_state().haul_list.size() == 1 );
    CHECK( who.inventory_state().haul_list.front().pos_bub( here ) == who.pos_bub() );
}


TEST_CASE( "hauling_rejects_foreign_sources_and_reassigned_jobs",
           "[multiplayer][hauling][grab_owned]" )
{
    reload_fixture fixture;
    npc &who = fixture.remote();
    npc &other = fixture.remote();
    bind_feedback_player( who, 'a', 701 );
    bind_feedback_player( other, 'b', 702 );
    map &here = get_map();
    const auto source = who.pos_bub() + tripoint::west;
    item_location load = here.add_item_or_charges_ret_loc( source, item( itype_id( "test_rock" ) ) );
    SECTION( "another character carries the selected item" ) {
        other.set_wielded_item( item( itype_id( "test_rock" ) ) );
        load = other.get_wielded_item();
    }
    SECTION( "another player reserved the ground item" ) {
        activity_helpers::mark_activity_item( *load, other );
    }
    SECTION( "serialized job assigned to a different operator" ) {
        assign_authoritative_activity( who, move_items_activity_actor( { load }, { 0 }, false,
                                       tripoint_rel_ms::zero, true ) );
        who.set_moves( 0 );
        who.mind().activity.actor->do_turn( who.mind().activity, who );
        save_activity( who );
        other.mind().activity = who.mind().activity;
        other.set_moves( 100000 );
        other.mind().activity.actor->do_turn( other.mind().activity, other );
        CHECK_FALSE( other.mind().activity );
        CHECK( load );
        CHECK( ccb::domains::maps::get_haulable_items( here,  source ).size() == 1 );
        return;
    }
    assign_authoritative_activity( who, move_items_activity_actor( { load }, { 0 }, false,
                                   tripoint_rel_ms::zero, true ) );
    who.set_moves( 100000 );
    who.mind().activity.actor->do_turn( who.mind().activity, who );
    CHECK_FALSE( who.mind().activity );
    CHECK( load );
    CHECK( who.inventory_state().haul_list.empty() );
}


TEST_CASE( "grab_commands_resolve_the_selected_object_on_the_authority",
           "[mp_inventory_activity][grab_owned]" )
{
    reload_fixture fixture;
    npc &who = fixture.remote();
    bind_feedback_player( who, 'a', 701 );
    map &here = get_map();
    get_avatar().grab( object_type::NONE );
    const auto target = who.pos_bub() + tripoint::east;
    here.furn_set( target, furn_str_id( "f_chair" ) );
    const auto choice = query_grab( who, here, target );
    REQUIRE( choice );
    CHECK( who.get_grab_type() == object_type::NONE );
    const auto wire = fixture.request( who, "start", [&]( JsonOut & out ) {
        out.member( "kind", "grab" );
        out.member( "grab", *choice );
    } );
    bool accepted = false;
    bool authorized = true;
    SECTION( "current adjacent furniture" ) {
        accepted = true;
    }
    SECTION( "target changed while choosing" ) {
        here.furn_set( target, furn_str_id( "f_crate_o" ) );
    }
    SECTION( "operator walked away" ) {
        who.setpos( here, who.pos_bub() + tripoint( -3, 0, 0 ) );
    }
    SECTION( "unowned connection" ) {
        authorized = false;
    }
    fixture.run( who, wire, authorized );
    CHECK( ( who.get_grab_type() == object_type::FURNITURE ) == accepted );
    CHECK( get_avatar().get_grab_type() == object_type::NONE );
    if( accepted ) {
        who.grab( object_type::NONE );
        fixture.run( who, wire );
        CHECK( who.get_grab_type() == object_type::NONE );
    }
}


TEST_CASE( "grab_vehicle_choice_rejects_replacement_at_the_same_tile",
           "[mp_inventory_activity][grab_owned][vehicle]" )
{
    vehicle_control_fixture fixture;
    npc &who = fixture.remote();
    bind_feedback_player( who, 'a', 701 );
    map &here = get_map();
    const auto target = who.pos_bub() + tripoint::east;
    const auto create = [&]() {
        vehicle *veh = here.add_vehicle( vproto_id( "none" ), target, 0_degrees, 0,
                                         veh_spawn_status::UNDAMAGED );
        REQUIRE( veh );
        veh->set_owner( who.get_faction_id() );
        REQUIRE( ccb::domains::vehicles::topology::install_part( *( veh ),  here, point_rel_ms::zero,
                 vpart_id( "frame" ) ) >= 0 );
        veh->refresh();
        ccb::domains::maps::add_vehicle_to_cache( here,  veh );
        return veh;
    };
    vehicle *veh = create();
    auto choice = query_grab( who, here, target );
    REQUIRE( choice );
    bool accepted = false;
    SECTION( "unchanged part" ) {
        accepted = true;
    }
    SECTION( "another vehicle with identical parts" ) {
        here.destroy_vehicle( veh );
        veh = create();
    }
    SECTION( "another part ID" ) {
        ++choice->part_id;
    }
    CHECK( execute_grab( who, here, *choice ) == accepted );
    CHECK( ( who.get_grab_type() == object_type::VEHICLE ) == accepted );
    CHECK( here.veh_at( target ) );
}


TEST_CASE( "native_furniture_drag_uses_operator_strength_and_moves_container_contents",
           "[grab_owned][multiplayer]" )
{
    reload_fixture fixture;
    npc &who = fixture.remote();
    bind_feedback_player( who, 'a', 701 );
    map &here = get_map();
    avatar &host = get_avatar();
    host.setpos( here, tripoint_bub_ms( 30, 30, 0 ) );
    host.set_str_base( 1 );
    host.grab( object_type::VEHICLE, tripoint_rel_ms::north );
    const int host_moves = host.get_moves();
    who.set_str_base( 50 );
    const auto target = who.pos_bub() + tripoint::east;
    here.furn_set( target, furn_str_id( "f_crate_o" ) );
    here.add_item_or_charges( target, item( itype_id( "test_rock" ) ) );
    who.grab( object_type::FURNITURE, tripoint_rel_ms::east );
    REQUIRE( g->can_move_furniture( who, who.pos_bub(), tripoint_rel_ms::west ) );
    const int cost = g->grabbed_furn_move_time( who, tripoint_rel_ms::west );
    host.set_str_base( 50 );
    CHECK( g->grabbed_furn_move_time( who, tripoint_rel_ms::west ) == cost );
    REQUIRE_FALSE( g->grabbed_furn_move( who, tripoint_rel_ms::west ) );
    CHECK( here.furn( who.pos_bub() ) == furn_str_id( "f_crate_o" ) );
    CHECK_FALSE( here.has_furn( target ) );
    CHECK( here.i_at( target ).empty() );
    REQUIRE( here.i_at( who.pos_bub() ).size() == 1 );
    CHECK( here.i_at( who.pos_bub() ).begin()->typeId() == itype_id( "test_rock" ) );
    CHECK( host.pos_bub() == tripoint_bub_ms( 30, 30, 0 ) );
    CHECK( host.get_moves() == host_moves );
    CHECK( host.body_state().grab_point == tripoint_rel_ms::north );
    CHECK( host.get_grab_type() == object_type::VEHICLE );
}


TEST_CASE( "furniture_drag_cannot_push_into_another_player",
           "[grab_owned][multiplayer]" )
{
    reload_fixture fixture;
    npc &who = fixture.remote();
    map &here = get_map();
    const auto target = who.pos_bub() + tripoint::east;
    here.furn_set( target, furn_str_id( "f_chair" ) );
    who.grab( object_type::FURNITURE, tripoint_rel_ms::east );
    get_avatar().setpos( here, target + tripoint::east );
    CHECK_FALSE( g->can_move_furniture( who, target + tripoint::east, tripoint_rel_ms::east ) );
}


TEST_CASE( "hauling_selection_splits_only_on_authority_and_rejects_stale_or_duplicate_sources",
           "[mp_inventory_activity][grab_owned][hauling]" )
{
    reload_fixture fixture;
    npc &who = fixture.remote();
    bind_feedback_player( who, 'a', 701 );
    map &here = get_map();
    const auto position = who.pos_bub();
    item_location load = here.add_item_or_charges_ret_loc( position,
                         item( itype_id( "nail" ), calendar::turn, 100 ) );
    hauling_selection choice;
    choice.action = "select";
    choice.position = who.pos_abs();
    choice.items.push_back( { capture_item_source( who, load ), 25 } );
    CHECK( load->charges == 100 );
    CHECK_FALSE( who.is_hauling() );
    bool accepted = false;
    SECTION( "partial ground stack" ) {
        accepted = true;
    }
    SECTION( "same source twice" ) {
        choice.items.push_back( choice.items.front() );
    }
    SECTION( "more than available" ) {
        choice.items.front().quantity = 101;
    }
    SECTION( "another player reserved it" ) {
        activity_helpers::mark_activity_item( *load, get_avatar() );
    }
    SECTION( "source is now carried" ) {
        who.set_wielded_item( *load );
        load.remove_item();
        load = who.get_wielded_item();
    }
    const std::string wire = fixture.request( who, "start", [&]( JsonOut & out ) {
        out.member( "kind", "haul" );
        out.member( "haul", choice );
    } );
    fixture.run( who, wire );
    CHECK( who.is_hauling() == accepted );
    CHECK( load->charges == ( accepted ? 75 : 100 ) );
    if( accepted ) {
        REQUIRE( who.inventory_state().haul_list.size() == 1 );
        CHECK( who.inventory_state().haul_list.front()->charges == 25 );
        CHECK( who.inventory_state().suppress_autohaul );
        CHECK( here.i_at( position ).size() == 2 );
        fixture.run( who, wire );
        CHECK( load->charges == 75 );
        CHECK( here.i_at( position ).size() == 2 );
    } else {
        CHECK( who.inventory_state().haul_list.empty() );
    }
}


TEST_CASE( "hauling_preferences_and_turn_projection_do_not_toggle_native_gameplay",
           "[mp_inventory_activity][grab_owned][hauling]" )
{
    reload_fixture fixture;
    npc &who = fixture.remote();
    bind_feedback_player( who, 'a', 701 );
    map &here = get_map();
    ccb::domains::character::stop_hauling( get_avatar() );
    get_avatar().setpos( here, who.pos_bub() );
    const item_location load = here.add_item_or_charges_ret_loc( who.pos_bub(),
                               item( itype_id( "test_rock" ) ) );
    hauling_selection choice;
    choice.position = who.pos_abs();
    choice.action = "all";
    choice.enable_autohaul = true;
    REQUIRE( execute_hauling( who, here, choice ) );
    choice.action = "filter";
    choice.filter = "rock";
    REQUIRE( execute_hauling( who, here, choice ) );
    const item_location extra = here.add_item_or_charges_ret_loc( who.pos_bub(),
                                item( itype_id( "nail" ), calendar::turn, 100 ) );
    std::ostringstream stream;
    JsonOut out( stream );
    who.store_turn_state( out );
    const auto rng = rng_get_engine();
    get_avatar().load_turn_state( json_loader::from_string( stream.str() ).get_object() );
    CHECK( rng_get_engine() == rng );
    CHECK( get_avatar().is_hauling() );
    CHECK( ccb::domains::character::is_autohauling( get_avatar() ) );
    CHECK( get_avatar().inventory_state().hauling_filter == "rock" );
    REQUIRE( get_avatar().inventory_state().haul_list.size() == 1 );
    CHECK( get_avatar().inventory_state().haul_list.front() == load );
    CHECK( extra->charges == 100 );
    CHECK_FALSE( get_avatar().mind().activity );
}


TEST_CASE( "native_vehicle_drag_bills_and_moves_the_actual_operator_object",
           "[grab_owned][multiplayer][vehicle]" )
{
    vehicle_control_fixture fixture;
    npc &who = fixture.remote();
    bind_feedback_player( who, 'a', 701 );
    map &here = get_map();
    avatar &host = get_avatar();
    host.setpos( here, tripoint_bub_ms( 30, 30, 0 ) );
    host.grab( object_type::NONE );
    host.set_str_base( 1 );
    who.set_str_base( 50 );
    const int host_moves = host.get_moves();
    const auto position = who.pos_bub() + tripoint::east;
    vehicle *target = here.add_vehicle( vproto_id( "none" ), position, 0_degrees, 0,
                                        veh_spawn_status::UNDAMAGED );
    REQUIRE( target );
    target->set_owner( who.get_faction_id() );
    REQUIRE( ccb::domains::vehicles::topology::install_part( *( target ),  here, point_rel_ms::zero,
             vpart_id( "frame" ) ) >= 0 );
    target->refresh();
    ccb::domains::maps::add_vehicle_to_cache( here,  target );
    const auto identity = target->uid().get_value();
    const auto choice = query_grab( who, here, position );
    REQUIRE( choice );
    REQUIRE( execute_grab( who, here, *choice ) );
    const int moves = who.get_moves();
    REQUIRE_FALSE( grabbed_vehicle_test_access::move( *g, who, tripoint_rel_ms::west ) );
    target = vehicle::find_vehicle_by_uid( here, identity );
    REQUIRE( target );
    CHECK( target->pos_bub( here ) == position + tripoint::west );
    CHECK( who.get_moves() < moves );
    CHECK( host.get_moves() == host_moves );
    CHECK( host.get_grab_type() == object_type::NONE );
    CHECK( host.pos_bub() == tripoint_bub_ms( 30, 30, 0 ) );
}


TEST_CASE( "continued_vehicle_drag_keeps_the_saved_vehicle_and_part_identity",
           "[grab_owned][multiplayer][vehicle]" )
{
    vehicle_control_fixture fixture;
    npc &who = fixture.remote();
    bind_feedback_player( who, 'a', 701 );
    map &here = get_map();
    get_avatar().setpos( here, tripoint_bub_ms( 30, 30, 0 ) );
    who.set_str_base( 50 );
    const auto target = who.pos_bub() + tripoint::east;
    const auto create = [&]() {
        vehicle *veh = here.add_vehicle( vproto_id( "none" ), target, 0_degrees, 0,
                                         veh_spawn_status::UNDAMAGED );
        REQUIRE( veh );
        veh->set_owner( who.get_faction_id() );
        REQUIRE( ccb::domains::vehicles::topology::install_part( *( veh ),  here, point_rel_ms::zero,
                 vpart_id( "frame" ) ) >= 0 );
        veh->refresh();
        ccb::domains::maps::add_vehicle_to_cache( here,  veh );
        return veh;
    };
    vehicle *veh = create();
    who.grab( object_type::VEHICLE, tripoint_rel_ms::east );
    REQUIRE( ccb::domains::character::validate_grab( who,  here ) );
    const auto generation = ccb::domains::character::grab_generation( who );
    const int held_part = ccb::domains::character::grabbed_vehicle_part( who,  here );
    REQUIRE( held_part >= 0 );
    std::ostringstream stream;
    JsonOut out( stream );
    who.store_turn_state( out );
    std::ostringstream saved;
    JsonOut save_out( saved );
    who.serialize( save_out );
    bool unchanged = false;
    SECTION( "the same saved handhold" ) {
        unchanged = true;
    }
    SECTION( "a replacement vehicle at the same point" ) {
        here.destroy_vehicle( veh );
        veh = create();
    }
    SECTION( "a replacement part on the same vehicle" ) {
        veh->part( held_part ).set_base( item( veh->part( held_part ).info().base_item,
                                               calendar::turn, -1, &g->runtime() ) );
    }
    SECTION( "the removed part is still waiting for cache cleanup" ) {
        veh->part( held_part ).removed = true;
    }
    npc restored;
    restored.bind_world( &g->runtime() );
    restored.deserialize( json_loader::from_string( saved.str() ).get_object() );
    CHECK( ccb::domains::character::grab_generation( restored ) == generation );
    CHECK( ccb::domains::character::validate_grab( restored,  here ) == unchanged );
    const auto rng = rng_get_engine();
    who.load_turn_state( json_loader::from_string( stream.str() ).get_object() );
    CHECK( rng_get_engine() == rng );
    CHECK( ccb::domains::character::grab_generation( who ) == generation );
    CHECK( ccb::domains::character::validate_grab( who,  here ) == unchanged );
    const int moves = who.get_moves();
    REQUIRE_FALSE( grabbed_vehicle_test_access::move( *g, who, tripoint_rel_ms::west ) );
    if( unchanged ) {
        CHECK( veh->pos_bub( here ) == target + tripoint::west );
        who.setpos( here, who.pos_bub() + tripoint::west );
        CHECK( ccb::domains::character::validate_grab( who,  here ) );
    } else {
        CHECK( veh->pos_bub( here ) == target );
        CHECK( who.get_grab_type() == object_type::NONE );
        CHECK( who.get_moves() == moves );
        CHECK( rng_get_engine() == rng );
    }
}


TEST_CASE( "moving_shared_furniture_invalidates_other_players_old_hold",
           "[grab_owned][multiplayer][walking_owned]" )
{
    reload_fixture fixture;
    npc &first = fixture.remote();
    bind_feedback_player( first, 'a', 701 );
    npc &second = fixture.remote();
    bind_feedback_player( second, 'b', 702 );
    map &here = get_map();
    get_avatar().setpos( here, tripoint_bub_ms( 30, 30, 0 ) );
    const tripoint_bub_ms target( 62, 60, 0 );
    first.setpos( here, target + tripoint::west );
    second.setpos( here, target + tripoint::north );
    first.set_str_base( 50 );
    second.set_str_base( 50 );
    here.furn_set( target, furn_str_id( "f_chair" ) );
    first.grab( object_type::FURNITURE, tripoint_rel_ms::east );
    second.grab( object_type::FURNITURE, tripoint_rel_ms::south );
    assign_authoritative_activity( first, move_furniture_activity_actor( tripoint_rel_ms::east, false,
                                   walk_move_choices{} ) );
    assign_authoritative_activity( second, move_furniture_activity_actor( tripoint_rel_ms::south, false,
                                   walk_move_choices{} ) );
    REQUIRE( first.mind().activity );
    REQUIRE( second.mind().activity );
    second.mind().activity.set_execution( GENERATE( activity_execution::local,
                                          activity_execution::authoritative ) );
    save_activity( second );
    first.mind().activity.actor->finish( first.mind().activity, first );
    REQUIRE( here.furn( target + tripoint::east ) == furn_str_id( "f_chair" ) );
    REQUIRE( first.pos_bub() == target );
    REQUIRE( ccb::domains::character::validate_grab( first,  here ) );
    // Another chair arriving at the original cell must not revive the old job.
    here.furn_set( target, furn_str_id( "f_chair" ) );
    CHECK_FALSE( ccb::domains::character::validate_grab( second,  here ) );
    const auto rng = rng_get_engine();
    second.mind().activity.actor->finish( second.mind().activity, second );
    CHECK_FALSE( second.mind().activity );
    CHECK( second.get_grab_type() == object_type::NONE );
    CHECK( second.pos_bub() == target + tripoint::north );
    CHECK( here.furn( target ) == furn_str_id( "f_chair" ) );
    CHECK_FALSE( here.has_furn( target + tripoint::south ) );
    CHECK( ccb::domains::character::validate_grab( first,  here ) );
    CHECK( rng_get_engine() == rng );
}


TEST_CASE( "saved_furniture_activity_does_not_take_over_a_new_grab",
           "[grab_owned][multiplayer][walking_owned]" )
{
    reload_fixture fixture;
    npc &who = fixture.remote();
    bind_feedback_player( who, 'a', 701 );
    map &here = get_map();
    const auto origin = who.pos_bub();
    const auto target = origin + tripoint::east;
    here.furn_set( target, furn_str_id( "f_chair" ) );
    who.grab( object_type::FURNITURE, tripoint_rel_ms::east );
    who.assign_activity( move_furniture_activity_actor( tripoint_rel_ms::east, false ) );
    who.mind().activity.set_execution( GENERATE( activity_execution::local,
                                       activity_execution::authoritative ) );
    save_activity( who );
    player_activity stale = who.mind().activity;
    who.cancel_activity();
    who.grab( object_type::FURNITURE, tripoint_rel_ms::east );
    const auto generation = ccb::domains::character::grab_generation( who );
    who.mind().activity = std::move( stale );
    const auto rng = rng_get_engine();
    who.mind().activity.actor->finish( who.mind().activity, who );
    CHECK_FALSE( who.mind().activity );
    CHECK( who.pos_bub() == origin );
    CHECK( ccb::domains::character::grab_generation( who ) == generation );
    CHECK( ccb::domains::character::validate_grab( who,  here ) );
    CHECK( here.furn( target ) == furn_str_id( "f_chair" ) );
    CHECK( rng_get_engine() == rng );
}


TEST_CASE( "shared_native_walk_moves_and_bills_only_its_operator",
           "[multiplayer][walking_owned]" )
{
    reload_fixture fixture;
    npc &who = fixture.remote();
    bind_feedback_player( who, 'a', 701 );
    map &here = get_map();
    avatar &host = get_avatar();
    host.setpos( here, tripoint_bub_ms( 30, 30, 0 ) );
    host.grab( object_type::NONE );
    who.grab( object_type::NONE );
    const auto origin = who.pos_bub();
    const auto destination = origin + tripoint::east;
    here.ter_set( origin, ter_id( "t_floor" ) );
    here.ter_set( destination, ter_id( "t_floor" ) );
    const auto map_origin = here.get_abs_sub();
    const int host_moves = host.get_moves();
    const int host_stamina = host.get_stamina();
    who.set_moves( 1000 );
    const int expected_cost = ccb::domains::character::run_cost( who,
                              ccb::domains::maps::combined_movecost( here,  origin, destination ), false );
    const walk_move_choices choices;
    REQUIRE( g->walk_move( who, destination, false, false, &choices ) );
    CHECK( who.pos_bub() == destination );
    CHECK( who.get_moves() == 1000 - expected_cost );
    CHECK( host.pos_bub() == tripoint_bub_ms( 30, 30, 0 ) );
    CHECK( host.get_moves() == host_moves );
    CHECK( host.get_stamina() == host_stamina );
    CHECK( here.get_abs_sub() == map_origin );
}


TEST_CASE( "owned_furniture_finish_preserves_the_next_hauling_activity",
           "[multiplayer][walking_owned][grab_owned][hauling]" )
{
    reload_fixture fixture;
    npc &who = fixture.remote();
    bind_feedback_player( who, 'a', 701 );
    map &here = get_map();
    get_avatar().setpos( here, tripoint_bub_ms( 30, 30, 0 ) );
    get_avatar().grab( object_type::NONE );
    who.set_str_base( 50 );
    const auto origin = who.pos_bub();
    const auto destination = origin + tripoint::east;
    here.ter_set( origin, ter_id( "t_floor" ) );
    here.ter_set( destination, ter_id( "t_floor" ) );
    here.ter_set( destination + tripoint::east, ter_id( "t_floor" ) );
    here.furn_set( destination, furn_str_id( "f_chair" ) );
    const auto load = here.add_item_or_charges_ret_loc( origin, item( itype_id( "test_rock" ) ) );
    ccb::domains::character::start_hauling( who,  { load } );
    who.grab( object_type::FURNITURE, tripoint_rel_ms::east );
    who.mind().activity.set_execution( activity_execution::authoritative );
    const walk_move_choices choices;
    REQUIRE( g->walk_move( who, destination, false, false, &choices ) );
    REQUIRE( who.mind().activity.id() == activity_id( "ACT_FURNITURE_MOVE" ) );
    CHECK( who.pos_bub() == origin );
    save_reload_activity( who );
    who.mind().activity.actor->finish( who.mind().activity, who );
    CHECK( who.pos_bub() == destination );
    CHECK( here.furn( destination + tripoint::east ) == furn_str_id( "f_chair" ) );
    REQUIRE( who.mind().activity.id() == activity_id( "ACT_MOVE_ITEMS" ) );
    CHECK( who.mind().activity.execution() == activity_execution::authoritative );
    who.set_moves( 100000 );
    who.mind().activity.actor->do_turn( who.mind().activity, who );
    CHECK( here.i_at( origin ).empty() );
    REQUIRE( here.i_at( destination ).size() == 1 );
    CHECK( here.i_at( destination ).begin()->typeId() == itype_id( "test_rock" ) );
    CHECK_FALSE( get_avatar().mind().activity );
    CHECK( get_avatar().pos_bub() == tripoint_bub_ms( 30, 30, 0 ) );
}


TEST_CASE( "furniture_activity_rejects_reassignment_and_replaced_target_after_reload",
           "[multiplayer][walking_owned][grab_owned]" )
{
    reload_fixture fixture;
    npc &who = fixture.remote();
    bind_feedback_player( who, 'a', 701 );
    map &here = get_map();
    avatar &host = get_avatar();
    host.setpos( here, tripoint_bub_ms( 30, 30, 0 ) );
    host.grab( object_type::VEHICLE, tripoint_rel_ms::north );
    const auto origin = who.pos_bub();
    const auto target = origin + tripoint::east;
    here.furn_set( target, furn_str_id( "f_chair" ) );
    who.grab( object_type::FURNITURE, tripoint_rel_ms::east );
    who.assign_activity( move_furniture_activity_actor( tripoint_rel_ms::east, false ) );
    who.mind().activity.set_execution( GENERATE( activity_execution::local,
                                       activity_execution::authoritative ) );
    save_activity( who );
    SECTION( "another body receives the saved job" ) {
        npc &other = fixture.remote();
        bind_feedback_player( other, 'b', 702 );
        other.grab( object_type::FURNITURE, tripoint_rel_ms::east );
        other.mind().activity = who.mind().activity;
        other.mind().activity.actor->finish( other.mind().activity, other );
        CHECK_FALSE( other.mind().activity );
        CHECK( other.pos_bub() == origin );
        CHECK( here.furn( target ) == furn_str_id( "f_chair" ) );
    }
    SECTION( "the furniture was replaced" ) {
        here.furn_set( target, furn_str_id( "f_crate_o" ) );
        who.mind().activity.actor->finish( who.mind().activity, who );
        CHECK_FALSE( who.mind().activity );
        CHECK( who.pos_bub() == origin );
        CHECK( here.furn( target ) == furn_str_id( "f_crate_o" ) );
    }
    SECTION( "cancel belongs to the operator" ) {
        who.cancel_activity();
        CHECK( who.get_grab_type() == object_type::NONE );
    }
    CHECK( host.get_grab_type() == object_type::VEHICLE );
    CHECK( host.body_state().grab_point == tripoint_rel_ms::north );
}


TEST_CASE( "vehicle_loaded_furniture_uses_the_same_saved_activity_and_operator",
           "[multiplayer][walking_owned][grab_owned][vehicle]" )
{
    vehicle_control_fixture fixture;
    npc &who = fixture.remote();
    bind_feedback_player( who, 'a', 701 );
    map &here = get_map();
    get_avatar().setpos( here, tripoint_bub_ms( 30, 30, 0 ) );
    const auto origin = who.pos_bub();
    const auto target = origin + tripoint::east;
    const auto destination = target + tripoint::east;
    here.ter_set( origin, ter_id( "t_floor" ) );
    here.ter_set( target, ter_id( "t_floor" ) );
    here.ter_set( destination, ter_id( "t_floor" ) );
    vehicle *veh = here.add_vehicle( vproto_id( "none" ), target, 0_degrees, 0,
                                     veh_spawn_status::UNDAMAGED );
    REQUIRE( veh );
    veh->set_owner( who.get_faction_id() );
    REQUIRE( ccb::domains::vehicles::topology::install_part( *( veh ),  here, point_rel_ms::zero,
             vpart_id( "frame" ) ) >= 0 );
    const int part = ccb::domains::vehicles::topology::install_part( *( veh ),  here,
                     point_rel_ms::zero, vpart_id( "trunk" ) );
    REQUIRE( part >= 0 );
    item base = veh->part( part ).get_base();
    base.set_var( "tied_down_furniture", "f_chair" );
    veh->part( part ).set_base( std::move( base ) );
    veh->refresh();
    ccb::domains::maps::add_vehicle_to_cache( here,  veh );
    who.set_str_base( 50 );
    who.grab( object_type::FURNITURE_ON_VEHICLE, tripoint_rel_ms::east );
    assign_authoritative_activity( who, move_furniture_activity_actor( tripoint_rel_ms::east, false,
                                   walk_move_choices{} ) );
    REQUIRE( who.mind().activity );
    who.mind().activity.set_execution( GENERATE( activity_execution::local,
                                       activity_execution::authoritative ) );
    save_activity( who );
    who.mind().activity.actor->finish( who.mind().activity, who );
    CHECK( who.pos_bub() == target );
    CHECK( here.furn( destination ) == furn_str_id( "f_chair" ) );
    CHECK_FALSE( veh->part( part ).get_base().has_var( "tied_down_furniture" ) );
    CHECK( who.get_grab_type() == object_type::FURNITURE );
    CHECK( ccb::domains::character::validate_grab( who,  here ) );
    CHECK( get_avatar().pos_bub() == tripoint_bub_ms( 30, 30, 0 ) );
}


TEST_CASE( "furniture_hold_follows_loading_and_unloading_across_consecutive_steps",
           "[multiplayer][walking_owned][grab_owned][vehicle]" )
{
    vehicle_control_fixture fixture;
    npc &who = fixture.remote();
    bind_feedback_player( who, 'a', 701 );
    map &here = get_map();
    get_avatar().setpos( here, tripoint_bub_ms( 30, 30, 0 ) );
    who.set_str_base( 50 );
    const auto origin = who.pos_bub();
    const auto target = origin + tripoint::east;
    const auto deck = target + tripoint::east;
    for( int x = 0; x < 4; ++x ) {
        here.ter_set( origin + tripoint( x, 0, 0 ), ter_id( "t_floor" ) );
    }
    vehicle *veh = here.add_vehicle( vproto_id( "none" ), deck, 0_degrees, 0,
                                     veh_spawn_status::UNDAMAGED );
    REQUIRE( veh );
    veh->set_owner( who.get_faction_id() );
    REQUIRE( ccb::domains::vehicles::topology::install_part( *( veh ),  here, point_rel_ms::zero,
             vpart_id( "frame" ) ) >= 0 );
    const int trunk = ccb::domains::vehicles::topology::install_part( *( veh ),  here,
                      point_rel_ms::zero, vpart_id( "trunk" ) );
    REQUIRE( trunk >= 0 );
    veh->refresh();
    ccb::domains::maps::add_vehicle_to_cache( here,  veh );
    here.furn_set( target, furn_str_id( "f_chair" ) );
    who.grab( object_type::FURNITURE, tripoint_rel_ms::east );
    assign_authoritative_activity( who, move_furniture_activity_actor( tripoint_rel_ms::east, false,
                                   walk_move_choices{} ) );
    REQUIRE( who.mind().activity );
    who.mind().activity.actor->finish( who.mind().activity, who );
    REQUIRE( who.pos_bub() == target );
    REQUIRE( who.get_grab_type() == object_type::FURNITURE_ON_VEHICLE );
    REQUIRE( ccb::domains::character::validate_grab( who,  here ) );
    CHECK( veh->part( trunk ).get_base().get_var( "tied_down_furniture" ) == "f_chair" );
    assign_authoritative_activity( who, move_furniture_activity_actor( tripoint_rel_ms::east, false,
                                   walk_move_choices{} ) );
    REQUIRE( who.mind().activity );
    who.mind().activity.set_execution( GENERATE( activity_execution::local,
                                       activity_execution::authoritative ) );
    save_activity( who );
    who.mind().activity.actor->finish( who.mind().activity, who );
    CHECK( who.pos_bub() == deck );
    CHECK( who.get_grab_type() == object_type::FURNITURE );
    CHECK( ccb::domains::character::validate_grab( who,  here ) );
    CHECK( here.furn( deck + tripoint::east ) == furn_str_id( "f_chair" ) );
    CHECK_FALSE( veh->part( trunk ).get_base().has_var( "tied_down_furniture" ) );
}


TEST_CASE( "walking_hazard_queries_and_consent_belong_to_the_operator",
           "[multiplayer][walking_owned]" )
{
    reload_fixture fixture;
    npc &who = fixture.remote();
    bind_feedback_player( who, 'a', 701 );
    map &here = get_map();
    avatar &host = get_avatar();
    host.setpos( here, tripoint_bub_ms( 30, 30, 0 ) );
    host.add_effect( efftype_id( "blind" ), 1_hours );
    const auto origin = who.pos_bub();
    const auto destination = origin + tripoint::east;
    here.add_field( destination, field_type_id( "fd_fire" ), 3 );
    REQUIRE( host.is_blind() );
    CHECK( g->get_dangerous_tile( host, destination ).empty() );
    REQUIRE_FALSE( g->get_dangerous_tile( who, destination ).empty() );
    const int moves = who.get_moves();
    walk_move_choices choices;
    REQUIRE_FALSE( g->walk_move( who, destination, false, false, &choices ) );
    CHECK( who.pos_bub() == origin );
    CHECK( who.get_moves() == moves );
    choices.allow_danger = true;
    REQUIRE( g->walk_move( who, destination, false, false, &choices ) );
    CHECK( who.pos_bub() == destination );
    CHECK( host.pos_bub() == tripoint_bub_ms( 30, 30, 0 ) );
}

#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM

TEST_CASE( "shared_walking_hooks_bind_the_operator_and_revalidate_hook_mutations",
           "[multiplayer][walking_owned][lua][platform]" )
{
    namespace platform = cata::lua_platform;
    platform::shutdown();
    reload_fixture fixture;
    sol::state lua;
    lua.open_libraries( sol::lib::base );
    sol::table ccb = lua.create_table();
    const std::string mod = "owned_walking_hook";
    const auto runtime = platform::make_runtime( mod, 4111, lua );
    const on_out_of_scope cleanup( []() {
        platform::shutdown();
    } );
    platform::install_runtime_api( runtime, lua, ccb );
    platform::set_active_runtimes( { runtime } );
    platform::runtime_world_ready( true );
    lua["ccb"] = ccb;
    npc &who = fixture.remote();
    bind_feedback_player( who, 'a', 701 );
    map &here = get_map();
    avatar &host = get_avatar();
    host.setpos( here, tripoint_bub_ms( 30, 30, 0 ) );
    const auto origin = who.pos_bub();
    const auto destination = origin + tripoint::east;
    here.ter_set( origin, ter_id( "t_floor" ) );
    here.ter_set( destination, ter_id( "t_floor" ) );
    const bool replace_destination = GENERATE( false, true );
    const bool cancel_move = GENERATE( false, true );
    lua["cancel_move"] = cancel_move;
    lua.set_function( "mutate_destination", [&]() {
        if( replace_destination ) {
            here.ter_set( destination, ter_id( "t_wall" ) );
        }
    } );
    const auto registered = lua.safe_script( R"lua(
ccb.runtime.handler("move_player", function(context)
    local state = ccb.state.character
    state.set("player_moves", state.get("player_moves", 0) + 1)
    mutate_destination()
    return not cancel_move
end)
ccb.runtime.handler("move_character", function(context)
    local state = ccb.state.character
    state.set("character_moves", state.get("character_moves", 0) + 1)
    return true
end)
ccb.runtime.hook("on_player_try_move", "move_player")
ccb.runtime.hook("on_character_try_move", "move_character")
)lua", sol::script_pass_on_error );
    REQUIRE( registered.valid() );
    const walk_move_choices choices;
    const bool moved = !replace_destination && !cancel_move;
    CHECK( g->walk_move( who, destination, false, false, &choices ) == moved );
    CHECK( who.pos_bub() == ( moved ? destination : origin ) );
    const auto &values = who.identity().lua_character_state.for_mod( mod );
    REQUIRE( values.count( "player_moves" ) == 1 );
    REQUIRE( values.count( "character_moves" ) == 1 );
    CHECK( std::get<int64_t>( values.at( "player_moves" ) ) == 1 );
    CHECK( std::get<int64_t>( values.at( "character_moves" ) ) == 1 );
    CHECK( host.identity().lua_character_state.for_mod( mod ).empty() );
    CHECK( host.pos_bub() == tripoint_bub_ms( 30, 30, 0 ) );
}
#endif


TEST_CASE( "walking_intents_validate_authority_origin_and_unit_direction_before_moving",
           "[mp_inventory_activity][walking_owned]" )
{
    reload_fixture fixture;
    npc &who = fixture.remote();
    bind_feedback_player( who, 'a', 701 );
    map &here = get_map();
    avatar &host = get_avatar();
    host.setpos( here, tripoint_bub_ms( 30, 30, 0 ) );
    const auto origin = who.pos_abs();
    const auto destination = who.pos_bub() + tripoint::east;
    here.ter_set( who.pos_bub(), ter_id( "t_floor" ) );
    here.ter_set( destination, ter_id( "t_floor" ) );
    const auto map_origin = here.get_abs_sub();
    tripoint_abs_ms submitted_origin = origin;
    tripoint_rel_ms direction = tripoint_rel_ms::east;
    bool authorized = true;
    bool accepted = false;
    std::string mode = "walk";
    SECTION( "current request and duplicate replay" ) {
        accepted = true;
    }
    SECTION( "unowned player" ) {
        authorized = false;
    }
    SECTION( "stale source tile" ) {
        submitted_origin += tripoint_rel_ms::west;
    }
    SECTION( "multi tile teleport" ) {
        direction = tripoint_rel_ms( 5, 0, 0 );
    }
    SECTION( "client supplied vertical motion" ) {
        direction = tripoint_rel_ms( 1, 0, 1 );
    }
    SECTION( "unknown movement mode" ) {
        mode = "not_a_movement_mode";
    }
    who.set_moves( 1000 );
    const int stamina = who.get_stamina();
    const int host_moves = host.get_moves();
    const int host_stamina = host.get_stamina();
    const int cost = ccb::domains::character::run_cost( who,  ccb::domains::maps::combined_movecost( here,  who.pos_bub(), destination ), false );
    walk_move_choices choices;
    choices.destination = here.get_abs( destination );
    const std::string wire = fixture.request( who, "start", [&]( JsonOut & out ) {
        out.member( "kind", "walk" );
        out.member( "origin", submitted_origin );
        out.member( "direction", direction );
        out.member( "mode", mode );
        out.member( "choices", choices );
        out.member( "dz", 10 ); // An obsolete field must never override the map.
    } );
    fixture.run( who, wire, authorized );
    CHECK( who.pos_abs() == ( accepted ? here.get_abs( destination ) : origin ) );
    CHECK( who.get_moves() == ( accepted ? 1000 - cost : 1000 ) );
    if( !accepted ) {
        CHECK( who.get_stamina() == stamina );
    }
    const auto settled_position = who.pos_abs();
    const int settled_moves = who.get_moves();
    const int settled_stamina = who.get_stamina();
    fixture.run( who, wire, authorized );
    CHECK( who.pos_abs() == settled_position );
    CHECK( who.get_moves() == settled_moves );
    CHECK( who.get_stamina() == settled_stamina );
    CHECK( host.pos_bub() == tripoint_bub_ms( 30, 30, 0 ) );
    CHECK( host.get_moves() == host_moves );
    CHECK( host.get_stamina() == host_stamina );
    CHECK( here.get_abs_sub() == map_origin );
}


TEST_CASE( "walking_authority_derives_ramp_height_from_terrain",
           "[mp_inventory_activity][walking_owned]" )
{
    reload_fixture fixture;
    npc &who = fixture.remote();
    bind_feedback_player( who, 'a', 701 );
    map &here = get_map();
    get_avatar().setpos( here, tripoint_bub_ms( 30, 30, 0 ) );
    const auto origin = who.pos_bub();
    const auto lower = origin + tripoint::east;
    const auto upper = lower + tripoint( 0, 0, 1 );
    here.ter_set( origin, ter_id( "t_floor" ) );
    here.ter_set( lower, ter_id( "t_ramp_up_high" ) );
    here.ter_set( upper, ter_id( "t_floor" ) );
    ccb::domains::maps::build_map_cache( here,  0 );
    ccb::domains::maps::build_map_cache( here,  1 );
    walk_move_choices choices;
    choices.destination = here.get_abs( upper );
    who.set_moves( 1000 );
    fixture.run( who, fixture.request( who, "start", [&]( JsonOut & out ) {
        out.member( "kind", "walk" );
        out.member( "origin", who.pos_abs() );
        out.member( "direction", tripoint_rel_ms::east );
        out.member( "mode", "walk" );
        out.member( "choices", choices );
        out.member( "dz", -7 );
    } ) );
    CHECK( who.pos_bub() == upper );
    CHECK( get_avatar().posz() == 0 );
}


TEST_CASE( "walking_request_runs_native_furniture_activity_on_the_requesting_player",
           "[mp_inventory_activity][walking_owned][grab_owned]" )
{
    reload_fixture fixture;
    npc &who = fixture.remote();
    bind_feedback_player( who, 'a', 701 );
    map &here = get_map();
    get_avatar().setpos( here, tripoint_bub_ms( 30, 30, 0 ) );
    const auto origin = who.pos_bub();
    const auto chair = origin + tripoint::east;
    const auto destination = chair + tripoint::east;
    for( const auto &p : {
             origin, chair, destination
         } ) {
        here.ter_set( p, ter_id( "t_floor" ) );
    }
    here.furn_set( chair, furn_str_id( "f_chair" ) );
    who.set_str_base( 50 );
    who.grab( object_type::FURNITURE, tripoint_rel_ms::east );
    walk_move_choices choices;
    choices.destination = here.get_abs( chair );
    who.set_moves( 1000 );
    fixture.run( who, fixture.request( who, "start", [&]( JsonOut & out ) {
        out.member( "kind", "walk" );
        out.member( "origin", who.pos_abs() );
        out.member( "direction", tripoint_rel_ms::east );
        out.member( "mode", "walk" );
        out.member( "choices", choices );
    } ) );
    REQUIRE( who.mind().activity.id() == activity_id( "ACT_FURNITURE_MOVE" ) );
    CHECK( who.mind().activity.execution() == activity_execution::authoritative );
    save_reload_activity( who );
    who.set_moves( 100000 );
    fixture.run( who, fixture.request( who, "step" ) );
    CHECK( who.pos_bub() == chair );
    CHECK( here.furn( destination ) == furn_str_id( "f_chair" ) );
    CHECK_FALSE( get_avatar().mind().activity );
    CHECK( get_avatar().pos_bub() == tripoint_bub_ms( 30, 30, 0 ) );
}


TEST_CASE( "remote_swimming_requires_consent_and_changes_only_the_swimmer",
           "[multiplayer][walking_owned][swimming]" )
{
    reload_fixture fixture;
    npc &who = fixture.remote();
    bind_feedback_player( who, 'a', 701 );
    map &here = get_map();
    avatar &host = get_avatar();
    host.setpos( here, tripoint_bub_ms( 30, 30, 0 ) );
    const auto origin = who.pos_bub();
    const auto destination = origin + tripoint::east;
    here.ter_set( origin, ter_id( "t_floor" ) );
    here.ter_set( destination, ter_id( "t_water_dp" ) );
    who.add_effect( efftype_id( "onfire" ), 1_minutes, bodypart_id( "torso" ) );
    who.set_moves( 1000 );
    const int host_moves = host.get_moves();
    const int host_stamina = host.get_stamina();
    walk_move_choices choices;
    choices.destination = here.get_abs( destination );
    avatar_action::move( who, here, tripoint_rel_ms::east, &choices );
    CHECK( who.pos_bub() == origin );
    CHECK( who.has_effect( efftype_id( "onfire" ) ) );
    CHECK( who.get_moves() == 1000 );
    choices.allow_swimming = true;
    avatar_action::move( who, here, tripoint_rel_ms::east, &choices );
    CHECK( who.pos_bub() == destination );
    CHECK_FALSE( who.has_effect( efftype_id( "onfire" ) ) );
    CHECK( who.get_moves() < 1000 );
    CHECK( host.pos_bub() == tripoint_bub_ms( 30, 30, 0 ) );
    CHECK( host.get_moves() == host_moves );
    CHECK( host.get_stamina() == host_stamina );
}


TEST_CASE( "walking_uses_native_injured_leg_and_player_mode_transition_rules",
           "[mp_inventory_activity][walking_owned]" )
{
    reload_fixture fixture;
    npc &who = fixture.remote();
    bind_feedback_player( who, 'a', 701 );
    map &here = get_map();
    get_avatar().setpos( here, tripoint_bub_ms( 30, 30, 0 ) );
    const auto origin = who.pos_bub();
    const auto destination = origin + tripoint::east;
    here.ter_set( origin, ter_id( "t_floor" ) );
    here.ter_set( destination, ter_id( "t_floor" ) );
    std::string requested_mode = "crouch";
    SECTION( "mode change is charged once before native walking" ) {}
    SECTION( "broken legs force prone movement" ) {
        requested_mode = "walk";
        who.set_part_hp_cur( bodypart_id( "leg_l" ), 0 );
        who.set_part_hp_cur( bodypart_id( "leg_r" ), 0 );
    }
    const int switch_cost = ccb::domains::character::move_mode_switch_cost( who,  who.current_movement_mode(),
        move_mode_id( requested_mode ) );
    who.set_stamina( who.get_stamina_max() );
    const int stamina = who.get_stamina();
    walk_move_choices choices;
    choices.destination = here.get_abs( destination );
    // Native walking computes its cost from the origin, after movement mode
    // changes and before spending stamina.
    const move_mode_id old_mode = who.current_movement_mode();
    const move_mode_id movement_mode( requested_mode == "walk" ? "prone" : requested_mode );
    who.set_movement_mode( movement_mode );
    const int walking_cost = ccb::domains::character::run_cost( who,  ccb::domains::maps::combined_movecost( here,  origin, destination ), false );
    who.set_movement_mode( old_mode );
    who.set_moves( 1000 );
    fixture.run( who, fixture.request( who, "start", [&]( JsonOut & out ) {
        out.member( "kind", "walk" );
        out.member( "origin", who.pos_abs() );
        out.member( "direction", tripoint_rel_ms::east );
        out.member( "mode", requested_mode );
        out.member( "choices", choices );
    } ) );
    REQUIRE( who.pos_bub() == destination );
    if( requested_mode == "walk" ) {
        CHECK( who.is_prone() );
    } else {
        CHECK( who.is_crouching() );
    }
    CHECK( who.get_stamina() < stamina );
    CHECK( who.get_moves() == 1000 - switch_cost - walking_cost );
    CHECK( ccb::domains::character::is_walking( get_avatar() ) );
}


TEST_CASE( "native_vertical_movement_uses_operator_height_without_recentring_host",
           "[multiplayer][vertical_movement_owned]" )
{
    reload_fixture fixture;
    npc &who = fixture.remote();
    bind_feedback_player( who, 'a', 701 );
    map &here = get_map();
    avatar &host = get_avatar();
    host.setpos( here, tripoint_bub_ms( 30, 30, 0 ) );
    const tripoint_bub_ms origin( 60, 60, 2 );
    const auto destination = origin + tripoint::below;
    here.ter_set( origin, ter_id( "t_stairs_down" ) );
    here.ter_set( destination, ter_id( "t_stairs_up" ) );
    who.setpos( here, origin, false );
    who.set_moves( 1000 );
    const auto map_origin = here.get_abs_sub();
    const int host_moves = host.get_moves();
    const int host_stamina = host.get_stamina();
    vertical_move_choices choices;
    choices.landing = here.get_abs( destination );
    g->vertical_move( who, -1, false, false, &choices );
    CHECK( who.pos_bub() == destination );
    CHECK( who.get_moves() == 900 );
    CHECK( host.pos_bub() == tripoint_bub_ms( 30, 30, 0 ) );
    CHECK( host.get_moves() == host_moves );
    CHECK( host.get_stamina() == host_stamina );
    CHECK( here.get_abs_sub() == map_origin );
}


TEST_CASE( "stair_search_is_relative_to_operator_not_host",
           "[multiplayer][vertical_movement_owned]" )
{
    reload_fixture fixture;
    npc &who = fixture.remote();
    map &here = get_map();
    const tripoint_bub_ms origin( 60, 60, 1 );
    here.ter_set( origin, ter_id( "t_stairs_down" ) );
    who.setpos( here, origin, false );
    const auto near_operator = tripoint_bub_ms( 61, 60, 0 );
    const auto far_operator = tripoint_bub_ms( 70, 60, 0 );
    here.ter_set( near_operator, ter_id( "t_stairs_up" ) );
    here.ter_set( far_operator, ter_id( "t_stairs_up" ) );
    get_avatar().setpos( here, tripoint_bub_ms( 71, 60, 0 ) );
    REQUIRE( g->find_stairs( here, 0, origin ) );
    CHECK( *g->find_stairs( here, 0, origin ) == near_operator );
    // A host looking through open air must not suppress the operator's stairs.
    get_avatar().setpos( here, tripoint_bub_ms( 71, 60, 2 ), false );
    here.ter_set( get_avatar().pos_bub(), ter_id( "t_open_air" ) );
    REQUIRE( g->find_stairs( here, 0, origin ) );
    CHECK( *g->find_stairs( here, 0, origin ) == near_operator );
}


TEST_CASE( "vertical_movement_does_not_push_another_player_or_accept_changed_landing",
           "[multiplayer][vertical_movement_owned]" )
{
    reload_fixture fixture;
    npc &who = fixture.remote();
    bind_feedback_player( who, 'a', 701 );
    map &here = get_map();
    const auto origin = who.pos_bub();
    const auto destination = origin + tripoint::above;
    here.ter_set( origin, ter_id( "t_stairs_up" ) );
    here.ter_set( destination, ter_id( "t_stairs_down" ) );
    get_avatar().setpos( here, tripoint_bub_ms( 30, 30, 0 ) );
    vertical_move_choices choices;
    choices.landing = here.get_abs( destination );
    choices.allow_blocker = true;
    SECTION( "another player occupies the stairs" ) {
        get_avatar().setpos( here, destination, false );
    }
    SECTION( "stairs changed while owner chose" ) {
        choices.landing = here.get_abs( destination + tripoint::east );
    }
    who.set_moves( 1000 );
    const auto host_position = get_avatar().pos_abs();
    g->vertical_move( who, 1, false, false, &choices );
    CHECK( who.pos_bub() == origin );
    CHECK( who.get_moves() == 1000 );
    CHECK( get_avatar().pos_abs() == host_position );
}


TEST_CASE( "missing_stairs_consume_only_the_operators_selected_rope",
           "[multiplayer][vertical_movement_owned]" )
{
    reload_fixture fixture;
    npc &who = fixture.remote();
    bind_feedback_player( who, 'a', 701 );
    map &here = get_map();
    const tripoint_bub_ms origin( 60, 60, 1 );
    const auto destination = origin + tripoint::below;
    here.ter_set( origin, ter_id( "t_stairs_down" ) );
    here.ter_set( destination, ter_id( "t_floor" ) );
    who.setpos( here, origin, false );
    get_avatar().setpos( here, tripoint_bub_ms( 30, 30, 0 ) );
    const itype_id rope( "rope_30" );
    who.i_add( item( rope ) );
    get_avatar().i_add( item( rope ) );
    REQUIRE_FALSE( g->find_stairs( here, 0, origin ) );
    bool deployed = false;
    vertical_move_choices choices;
    choices.landing = here.get_abs( destination );
    SECTION( "selected rope remains available" ) {
        choices.drop_aid = "rope";
        REQUIRE( g->find_or_make_stairs( who, here, 0, deployed, false, origin, &choices ) );
        CHECK( deployed );
        CHECK_FALSE( who.has_amount( rope, 1 ) );
    }
    SECTION( "a different aid was selected" ) {
        choices.drop_aid = "grapnel";
        CHECK_FALSE( g->find_or_make_stairs( who, here, 0, deployed, false, origin, &choices ) );
        CHECK_FALSE( deployed );
        CHECK( who.has_amount( rope, 1 ) );
    }
    CHECK( get_avatar().has_amount( rope, 1 ) );
}


TEST_CASE( "climbing_slip_risk_uses_operator_limbs_strength_and_stamina",
           "[multiplayer][vertical_movement_owned]" )
{
    reload_fixture fixture;
    npc &who = fixture.remote();
    bind_feedback_player( who, 'a', 701 );
    const auto risk = [&]() {
        const restore_on_out_of_scope restore_rng( rng_get_engine() );
        return g->slip_down_chance( who, game::climb_maneuver::up,
                                    climbing_aid_id( "default" ), false );
    };
    who.set_str_base( 4 );
    who.set_dex_base( 4 );
    const float weak = risk();
    get_avatar().set_str_base( 80 );
    get_avatar().set_dex_base( 80 );
    get_avatar().set_stamina( 0 );
    CHECK( risk() == Approx( weak ) );
    who.set_str_base( 40 );
    who.set_dex_base( 40 );
    const float strong = risk();
    CHECK( strong < weak );
    who.set_stamina( 0 );
    CHECK( risk() > strong );
}


TEST_CASE( "climb_descent_revalidates_and_consumes_the_operators_aid",
           "[multiplayer][vertical_movement_owned][climbing]" )
{
    reload_fixture fixture;
    npc &who = fixture.remote();
    bind_feedback_player( who, 'a', 701 );
    map &here = get_map();
    avatar &host = get_avatar();
    host.setpos( here, tripoint_bub_ms( 30, 30, 0 ) );
    const tripoint_bub_ms origin( 60, 60, 1 );
    const auto ledge = origin + tripoint::east;
    const auto bottom = ledge + tripoint::below;
    here.ter_set( origin, ter_id( "t_floor" ) );
    here.ter_set( ledge, ter_id( "t_open_air" ) );
    here.ter_set( bottom, ter_id( "t_floor" ) );
    here.furn_set( ledge, furn_str_id( "f_null" ) );
    here.furn_set( bottom, furn_str_id( "f_null" ) );
    who.setpos( here, origin, false );
    who.set_str_base( 40 );
    who.set_dex_base( 40 );
    const itype_id grapnel( "grapnel" );
    const climbing_aid_id aid( "item_grapnel" );
    host.i_add( item( grapnel ) );
    bool accepted = false;
    SECTION( "operator has the selected aid" ) {
        who.i_add( item( grapnel ) );
        accepted = true;
    }
    SECTION( "only host has the selected aid" ) {}
    SECTION( "deployment would overwrite existing furniture" ) {
        who.i_add( item( grapnel ) );
        here.furn_set( bottom, furn_str_id( "f_chair" ) );
    }
    CHECK( g->can_climb_down_using( who, ledge, aid ) == accepted );
    const int host_moves = host.get_moves();
    g->climb_down_using( who, ledge, aid, true, true );
    CHECK( who.pos_bub() == ( accepted ? bottom : origin ) );
    if( accepted ) {
        CHECK_FALSE( who.has_amount( grapnel, 1 ) );
        CHECK( here.furn( bottom ) == furn_str_id( "f_rope_up" ) );
    }
    CHECK( host.has_amount( grapnel, 1 ) );
    CHECK( host.pos_bub() == tripoint_bub_ms( 30, 30, 0 ) );
    CHECK( host.get_moves() == host_moves );
}


TEST_CASE( "vertical_intents_revalidate_stairs_and_cannot_force_client_teleports",
           "[mp_inventory_activity][vertical_movement_owned]" )
{
    reload_fixture fixture;
    npc &who = fixture.remote();
    bind_feedback_player( who, 'a', 701 );
    map &here = get_map();
    avatar &host = get_avatar();
    host.setpos( here, tripoint_bub_ms( 30, 30, 0 ) );
    const tripoint_bub_ms origin( 60, 60, 2 );
    const auto destination = origin + tripoint::below;
    here.ter_set( origin, ter_id( "t_stairs_down" ) );
    here.ter_set( destination, ter_id( "t_stairs_up" ) );
    who.setpos( here, origin, false );
    who.set_moves( 1000 );
    vertical_move_selection choice;
    choice.origin = who.pos_abs();
    choice.target = choice.origin;
    choice.direction = -1;
    choice.choices.landing = here.get_abs( destination );
    bool authorized = true;
    bool accepted = false;
    std::string mode = "walk";
    SECTION( "current stairs and replay" ) {
        accepted = true;
    }
    SECTION( "unowned player" ) {
        authorized = false;
    }
    SECTION( "stale source" ) {
        choice.origin += tripoint_rel_ms::east;
    }
    SECTION( "multi floor direction" ) {
        choice.direction = -2;
    }
    SECTION( "horizontal movement is not a vertical operation" ) {
        choice.direction = 0;
    }
    SECTION( "unknown movement mode" ) {
        mode = "not_a_movement_mode";
    }
    SECTION( "changed landing" ) {
        choice.choices.landing = here.get_abs( destination + tripoint::east );
    }
    SECTION( "removed stairs cannot be bypassed by a client force flag" ) {
        here.ter_set( origin, ter_id( "t_floor" ) );
    }
    const auto host_position = host.pos_abs();
    const auto map_origin = here.get_abs_sub();
    const int host_moves = host.get_moves();
    const auto wire = fixture.request( who, "start", [&]( JsonOut & out ) {
        out.member( "kind", "vertical_move" );
        out.member( "vertical", choice );
        out.member( "mode", mode );
        out.member( "force", true );
        out.member( "dz", -8 );
    } );
    fixture.run( who, wire, authorized );
    CHECK( who.pos_bub() == ( accepted ? destination : origin ) );
    CHECK( who.get_moves() == ( accepted ? 900 : 1000 ) );
    const auto settled_position = who.pos_abs();
    const int settled_moves = who.get_moves();
    fixture.run( who, wire, authorized );
    CHECK( who.pos_abs() == settled_position );
    CHECK( who.get_moves() == settled_moves );
    CHECK( host.pos_abs() == host_position );
    CHECK( host.get_moves() == host_moves );
    CHECK( here.get_abs_sub() == map_origin );
}


TEST_CASE( "vertical_client_request_does_not_simulate_movement_or_consume_randomness",
           "[mp_inventory_activity][vertical_movement_owned]" )
{
    reload_fixture fixture;
    avatar &who = get_avatar();
    map &here = get_map();
    const tripoint_bub_ms origin( 60, 60, 2 );
    here.ter_set( origin, ter_id( "t_stairs_down" ) );
    here.ter_set( origin + tripoint::below, ter_id( "t_stairs_up" ) );
    who.setpos( here, origin, false );
    who.set_moves( 1000 );
    vertical_move_selection choice;
    choice.origin = who.pos_abs();
    choice.target = choice.origin;
    choice.direction = -1;
    choice.choices.landing = here.get_abs( origin + tripoint::below );
    const auto state = rng_get_engine();
    const int stamina = who.get_stamina();
    cata_mp::set_client_mode( true );
    REQUIRE( cata_mp::client_vertical_move( choice ) );
    CHECK( who.pos_bub() == origin );
    CHECK( who.get_stamina() == stamina );
    CHECK( rng_get_engine() == state );
    CHECK( cata_mp::inventory_activity_view( who.mind().activity ) );
}


TEST_CASE( "vehicle_ladder_requests_bind_the_part_and_recompute_the_descent",
           "[mp_inventory_activity][vertical_movement_owned]" )
{
    vehicle_control_fixture fixture;
    npc &who = fixture.remote();
    bind_feedback_player( who, 'a', 701 );
    map &here = get_map();
    get_avatar().setpos( here, tripoint_bub_ms( 30, 30, 0 ) );
    const tripoint_bub_ms origin( 60, 60, 2 );
    const auto bottom = origin + tripoint( 0, 0, -2 );
    here.ter_set( origin, ter_id( "t_open_air" ) );
    here.ter_set( origin + tripoint::below, ter_id( "t_open_air" ) );
    here.ter_set( bottom, ter_id( "t_floor" ) );
    vehicle *veh = here.add_vehicle( vproto_id( "none" ), origin, 0_degrees, 0,
                                     veh_spawn_status::UNDAMAGED );
    REQUIRE( veh );
    REQUIRE( ccb::domains::vehicles::topology::install_part( *(veh),  here, point_rel_ms::zero, vpart_id( "frame" ) ) >= 0 );
    const int part = ccb::domains::vehicles::topology::install_part( *(veh),  here, point_rel_ms::zero, vpart_id( "ladder_3" ) );
    REQUIRE( part >= 0 );
    veh->refresh();
    ccb::domains::maps::add_vehicle_to_cache( here,  veh );
    who.setpos( here, origin, false );
    who.set_moves( 1000 );
    REQUIRE( ccb::domains::maps::vehicle_ladder_destination( here,  origin, -1 ) == bottom );
    vertical_move_selection choice;
    choice.origin = who.pos_abs();
    choice.target = here.get_abs( bottom );
    choice.action = "ladder";
    choice.direction = -1;
    choice.vehicle = veh->uid().get_value();
    choice.part = veh->part( part ).get_base().uid().get_value();
    choice.choices.landing = choice.target;
    bool accepted = false;
    SECTION( "current three story ladder derives a two level landing" ) {
        accepted = true;
    }
    SECTION( "part replaced at the same mount" ) {
        ccb::domains::vehicles::topology::remove_part( *(veh),  veh->part( part ) );
        REQUIRE( veh->part( part ).removed );
        ccb::domains::vehicles::topology::part_removal_cleanup( *(veh),  here );
        REQUIRE( ccb::domains::vehicles::topology::install_part( *(veh),  here, point_rel_ms::zero, vpart_id( "ladder_3" ) ) >= 0 );
        veh->refresh();
        ccb::domains::maps::add_vehicle_to_cache( here,  veh );
    }
    SECTION( "new obstruction below the ladder" ) {
        here.ter_set( origin + tripoint::below, ter_id( "t_wall" ) );
    }
    const int host_moves = get_avatar().get_moves();
    const auto map_origin = here.get_abs_sub();
    fixture.run( who, fixture.request( who, "start", [&]( JsonOut & out ) {
        out.member( "kind", "vertical_move" );
        out.member( "vertical", choice );
        out.member( "mode", "walk" );
    } ) );
    CHECK( who.pos_bub() == ( accepted ? bottom : origin ) );
    if( accepted ) {
        CHECK( who.get_moves() < 1000 );
    } else {
        CHECK( who.get_moves() == 1000 );
    }
    CHECK( get_avatar().get_moves() == host_moves );
    CHECK( here.get_abs_sub() == map_origin );
}


TEST_CASE( "climb_preview_is_read_only_and_request_rechecks_the_selected_owners_aid",
           "[mp_inventory_activity][vertical_movement_owned][climbing]" )
{
    reload_fixture fixture;
    npc &who = fixture.remote();
    bind_feedback_player( who, 'a', 701 );
    map &here = get_map();
    avatar &host = get_avatar();
    host.setpos( here, tripoint_bub_ms( 30, 30, 0 ) );
    const tripoint_bub_ms origin( 60, 60, 1 );
    const auto ledge = origin + tripoint::east;
    const auto bottom = ledge + tripoint::below;
    here.ter_set( origin, ter_id( "t_floor" ) );
    here.ter_set( ledge, ter_id( "t_open_air" ) );
    here.ter_set( bottom, ter_id( "t_floor" ) );
    who.setpos( here, origin, false );
    who.set_str_base( 40 );
    who.set_dex_base( 40 );
    const itype_id grapnel( "grapnel" );
    host.i_add( item( grapnel ) );
    who.i_add( item( grapnel ) );
    who.set_moves( 1000 );
    vertical_move_selection choice;
    choice.origin = who.pos_abs();
    choice.target = here.get_abs( ledge );
    choice.direction = -1;
    choice.action = "climb";
    choice.aid = climbing_aid_id( "item_grapnel" );
    const auto before = rng_get_engine();
    REQUIRE( g->climb_down_prompt( who, ledge, choice.aid ) );
    CHECK( rng_get_engine() == before );
    CHECK( who.pos_bub() == origin );
    CHECK( who.get_moves() == 1000 );
    CHECK( who.has_amount( grapnel, 1 ) );
    CHECK_FALSE( here.has_furn( bottom ) );
    bool accepted = true;
    SECTION( "same operator completes the descent" ) {}
    SECTION( "selected aid removed after preview" ) {
        who.use_amount( grapnel, 1 );
        accepted = false;
    }
    const auto wire = fixture.request( who, "start", [&]( JsonOut & out ) {
        out.member( "kind", "vertical_move" );
        out.member( "vertical", choice );
        out.member( "mode", "walk" );
    } );
    fixture.run( who, wire );
    CHECK( who.pos_bub() == ( accepted ? bottom : origin ) );
    CHECK_FALSE( who.has_amount( grapnel, 1 ) );
    CHECK( host.has_amount( grapnel, 1 ) );
    if( accepted ) {
        CHECK( here.furn( bottom ) == furn_str_id( "f_rope_up" ) );
    } else {
        CHECK_FALSE( here.has_furn( bottom ) );
        CHECK( who.get_moves() == 1000 );
    }
    const auto settled = who.pos_abs();
    const int moves = who.get_moves();
    fixture.run( who, wire );
    CHECK( who.pos_abs() == settled );
    CHECK( who.get_moves() == moves );
}


TEST_CASE( "vertical_preview_uses_authoritative_geometry_without_spending_a_turn",
           "[mp_inventory_activity][vertical_movement_owned]" )
{
    reload_fixture fixture;
    npc &who = fixture.remote();
    bind_feedback_player( who, 'a', 701 );
    map &here = get_map();
    get_avatar().setpos( here, tripoint_bub_ms( 30, 30, 0 ) );
    const tripoint_bub_ms origin( 60, 60, 2 );
    const tripoint_bub_ms destination( 61, 60, 1 );
    here.ter_set( origin, ter_id( "t_stairs_down" ) );
    here.ter_set( destination, ter_id( "t_stairs_up" ) );
    who.setpos( here, origin, false );
    who.set_moves( 1000 );
    bool authorized = true;
    bool accepted = true;
    auto submitted_origin = who.pos_abs();
    SECTION( "native destination differs from the tile directly below" ) {}
    SECTION( "unowned query" ) {
        authorized = false;
        accepted = false;
    }
    SECTION( "moved while query was pending" ) {
        submitted_origin += tripoint_rel_ms::east;
        accepted = false;
    }
    const auto before = rng_get_engine();
    const int stamina = who.get_stamina();
    const auto result = fixture.run( who, fixture.request( who, "start", [&]( JsonOut & out ) {
        out.member( "kind", "vertical_query" );
        out.member( "origin", submitted_origin );
        out.member( "direction", -1 );
    } ), authorized );
    JsonValue result_json = json_loader::from_string( result );
    JsonObject response = result_json.get_object();
    response.allow_omitted_members();
    CHECK( response.has_object( "vertical_prompt" ) == accepted );
    CHECK( who.pos_bub() == origin );
    CHECK( who.get_moves() == 1000 );
    CHECK( who.get_stamina() == stamina );
    CHECK_FALSE( who.mind().activity );
    CHECK( rng_get_engine() == before );
    if( accepted ) {
        vertical_move_prompt prompt;
        response.read( "vertical_prompt", prompt, true );
        REQUIRE( prompt.options.size() == 1 );
        const auto choice = prompt.options.front().selection;
        CHECK( prompt.origin == who.pos_abs() );
        CHECK( choice.choices.landing == here.get_abs( destination ) );
        fixture.run( who, fixture.request( who, "start", [&]( JsonOut & out ) {
            out.member( "kind", "vertical_move" );
            out.member( "vertical", choice );
            out.member( "mode", "walk" );
        } ) );
        CHECK( who.pos_bub() == destination );
        CHECK( who.get_moves() == 900 );
    }
}


TEST_CASE( "ledge_jump_intents_recheck_the_gap_and_use_only_the_requesting_player",
           "[mp_inventory_activity][vertical_movement_owned][ledge]" )
{
    reload_fixture fixture;
    npc &who = fixture.remote();
    bind_feedback_player( who, 'a', 701 );
    map &here = get_map();
    avatar &host = get_avatar();
    host.setpos( here, tripoint_bub_ms( 30, 30, 0 ) );
    host.set_str_base( 1 );
    who.set_str_base( 20 );
    const tripoint_bub_ms origin( 60, 60, 1 );
    const auto ledge = origin + tripoint::east;
    const auto landing = ledge + tripoint::east;
    here.ter_set( origin, ter_id( "t_floor" ) );
    here.ter_set( ledge, ter_id( "t_open_air" ) );
    here.ter_set( landing, ter_id( "t_floor" ) );
    who.setpos( here, origin, false );
    who.set_moves( 1000 );
    auto prompt = make_ledge_move_prompt( who, here, ledge );
    const auto jump = std::find_if( prompt.options.begin(),
    prompt.options.end(), []( const auto & entry ) {
        return entry.selection.action == "ledge_jump";
    } );
    REQUIRE( jump != prompt.options.end() );
    auto choice = jump->selection;
    bool accepted = false;
    bool authorized = true;
    SECTION( "native jump" ) {
        accepted = true;
    }
    SECTION( "unowned jump" ) {
        authorized = false;
    }
    SECTION( "landing disappeared" ) {
        here.ter_set( landing, ter_id( "t_open_air" ) );
    }
    SECTION( "landing is obstructed" ) {
        here.ter_set( landing, ter_id( "t_wall" ) );
    }
    SECTION( "client changed the landing" ) {
        choice.choices.landing = here.get_abs( landing + tripoint::east );
    }
    SECTION( "operator is too weak even when host is strong" ) {
        who.set_str_base( 1 );
        host.set_str_base( 40 );
    }
    const int host_moves = host.get_moves();
    const auto map_origin = here.get_abs_sub();
    const auto wire = fixture.request( who, "start", [&]( JsonOut & out ) {
        out.member( "kind", "vertical_move" );
        out.member( "vertical", choice );
        out.member( "mode", "walk" );
    } );
    fixture.run( who, wire, authorized );
    CHECK( who.pos_bub() == ( accepted ? landing : origin ) );
    const auto settled = who.pos_abs();
    fixture.run( who, wire, authorized );
    CHECK( who.pos_abs() == settled );
    CHECK( host.pos_bub() == tripoint_bub_ms( 30, 30, 0 ) );
    CHECK( host.get_moves() == host_moves );
    CHECK( here.get_abs_sub() == map_origin );
}


TEST_CASE( "ordinary_walking_cannot_replace_a_ledge_choice_with_danger_consent",
           "[mp_inventory_activity][vertical_movement_owned][ledge]" )
{
    reload_fixture fixture;
    npc &who = fixture.remote();
    bind_feedback_player( who, 'a', 701 );
    map &here = get_map();
    const tripoint_bub_ms origin( 60, 60, 1 );
    const auto ledge = origin + tripoint::east;
    here.ter_set( origin, ter_id( "t_floor" ) );
    here.ter_set( ledge, ter_id( "t_open_air" ) );
    here.ter_set( ledge + tripoint::below, ter_id( "t_floor" ) );
    who.setpos( here, origin, false );
    const auto hazards = g->get_dangerous_tile( who, ledge );
    REQUIRE( hazards == std::vector<std::string> { "ledge" } );
    walk_move_choices choice;
    choice.destination = here.get_abs( ledge );
    choice.allow_danger = true;
    fixture.run( who, fixture.request( who, "start", [&]( JsonOut & out ) {
        out.member( "kind", "walk" );
        out.member( "origin", who.pos_abs() );
        out.member( "direction", tripoint_rel_ms::east );
        out.member( "choices", choice );
        out.member( "mode", "walk" );
    } ) );
    CHECK( who.pos_bub() == origin );
}


TEST_CASE( "ledge_fall_requires_explicit_consent_and_runs_the_operators_native_gravity",
           "[mp_inventory_activity][vertical_movement_owned][ledge]" )
{
    reload_fixture fixture;
    npc &who = fixture.remote();
    bind_feedback_player( who, 'a', 701 );
    map &here = get_map();
    avatar &host = get_avatar();
    host.setpos( here, tripoint_bub_ms( 30, 30, 0 ) );
    const tripoint_bub_ms origin( 60, 60, 1 );
    const auto ledge = origin + tripoint::east;
    const auto bottom = ledge + tripoint::below;
    here.ter_set( origin, ter_id( "t_floor" ) );
    here.ter_set( ledge, ter_id( "t_open_air" ) );
    here.ter_set( bottom, ter_id( "t_floor" ) );
    who.setpos( here, origin, false );
    who.set_moves( 1000 );
    vertical_move_selection choice;
    choice.origin = who.pos_abs();
    choice.target = here.get_abs( ledge );
    choice.direction = -1;
    choice.action = "ledge_fall";
    const bool confirmed = GENERATE( false, true );
    choice.choices.allow_one_way = confirmed;
    const int host_moves = host.get_moves();
    const auto map_origin = here.get_abs_sub();
    const auto wire = fixture.request( who, "start", [&]( JsonOut & out ) {
        out.member( "kind", "vertical_move" );
        out.member( "vertical", choice );
        out.member( "mode", "walk" );
    } );
    fixture.run( who, wire );
    CHECK( who.pos_bub() == ( confirmed ? bottom : origin ) );
    if( confirmed ) {
        CHECK( who.get_moves() <= 800 ); // Fall choice plus native forced vertical movement.
    } else {
        CHECK( who.get_moves() == 1000 );
    }
    const int moves = who.get_moves();
    const int torso_hp = who.get_part_hp_cur( bodypart_id( "torso" ) );
    fixture.run( who, wire );
    CHECK( who.get_moves() == moves );
    CHECK( who.get_part_hp_cur( bodypart_id( "torso" ) ) == torso_hp );
    CHECK( host.get_moves() == host_moves );
    CHECK( host.pos_bub() == tripoint_bub_ms( 30, 30, 0 ) );
    CHECK( here.get_abs_sub() == map_origin );
}


TEST_CASE( "glide_choice_preview_does_not_try_to_escape_restraints",
           "[mp_inventory_activity][vertical_movement_owned][glide]" )
{
    reload_fixture fixture;
    npc &who = fixture.remote();
    bind_feedback_player( who, 'a', 701 );
    map &here = get_map();
    const tripoint_bub_ms origin( 60, 60, 1 );
    const auto ledge = origin + tripoint::east;
    here.ter_set( origin, ter_id( "t_floor" ) );
    here.ter_set( ledge, ter_id( "t_open_air" ) );
    here.ter_set( ledge + tripoint::below, ter_id( "t_floor" ) );
    who.setpos( here, origin, false );
    who.set_mutation( trait_id( "WINGS_BIRD" ) );
    REQUIRE( ccb::domains::character::can_glide( who ) );
    who.add_effect( efftype_id( "beartrap" ), 1_hours, bodypart_id( "leg_l" ), true );
    const auto rng_before = rng_get_engine();
    const int moves = who.get_moves();
    const int leg_hp = who.get_part_hp_cur( bodypart_id( "leg_l" ) );
    glide_activity_actor unused( who, here.get_abs( ledge ), 6, 5 );
    CHECK( unused.get_type() == activity_id( "ACT_GLIDE" ) );
    CHECK_FALSE( who.has_effect( efftype_id( "gliding" ) ) );
    const auto prompt = make_ledge_move_prompt( who, here, ledge );
    CHECK( std::any_of( prompt.options.begin(), prompt.options.end(), []( const auto & entry ) {
        return entry.selection.action == "ledge_glide";
    } ) );
    CHECK( rng_get_engine() == rng_before );
    CHECK( who.has_effect( efftype_id( "beartrap" ) ) );
    CHECK( who.get_moves() == moves );
    CHECK( who.get_part_hp_cur( bodypart_id( "leg_l" ) ) == leg_hp );
    CHECK( who.pos_bub() == origin );
}


TEST_CASE( "saved_glide_belongs_to_its_operator_and_cancel_cleans_only_that_flight",
           "[mp_inventory_activity][vertical_movement_owned][glide]" )
{
    reload_fixture fixture;
    npc &who = fixture.remote();
    bind_feedback_player( who, 'a', 701 );
    map &here = get_map();
    avatar &host = get_avatar();
    host.setpos( here, tripoint_bub_ms( 30, 30, 0 ) );
    const tripoint_bub_ms origin( 60, 60, 1 );
    here.ter_set( origin, ter_id( "t_floor" ) );
    for( int x = 61; x <= 67; ++x ) {
        here.ter_set( tripoint_bub_ms( x, 60, 1 ), ter_id( "t_open_air" ) );
        here.ter_set( tripoint_bub_ms( x, 60, 0 ), ter_id( "t_floor" ) );
    }
    who.setpos( here, origin, false );
    who.set_mutation( trait_id( "WINGS_BIRD" ) );
    REQUIRE( ccb::domains::character::can_glide( who ) );
    who.set_moves( 1000 );
    vertical_move_selection choice;
    choice.origin = who.pos_abs();
    choice.target = here.get_abs( origin + tripoint::east );
    choice.direction = -1;
    choice.action = "ledge_glide";
    fixture.run( who, fixture.request( who, "start", [&]( JsonOut & out ) {
        out.member( "kind", "vertical_move" );
        out.member( "vertical", choice );
        out.member( "mode", "walk" );
        out.member( "glide_distance", 100000 ); // Flight physics is derived on the server.
    } ) );
    REQUIRE( who.mind().activity.id() == activity_id( "ACT_GLIDE" ) );
    REQUIRE( who.has_effect( efftype_id( "gliding" ) ) );
    REQUIRE( who.pos_bub() == origin + tripoint::east );
    const auto map_origin = here.get_abs_sub();
    const int host_moves = host.get_moves();
    save_reload_activity( who );
    SECTION( "resume one tick then cancel" ) {
        fixture.run( who, fixture.request( who, "step" ) );
        REQUIRE( who.pos_bub() == origin + tripoint( 2, 0, 0 ) );
        const auto wire = fixture.request( who, "cancel" );
        fixture.run( who, wire );
        CHECK_FALSE( who.mind().activity );
        CHECK_FALSE( who.has_effect( efftype_id( "gliding" ) ) );
        CHECK( who.pos_bub() == origin + tripoint( 2, 0, -1 ) );
        const int settled_moves = who.get_moves();
        fixture.run( who, wire );
        CHECK( who.get_moves() == settled_moves );
    }
    SECTION( "a copied activity cannot operate another character" ) {
        host.mind().activity = who.mind().activity;
        host.add_effect( efftype_id( "gliding" ), 1_turns, true );
        host.mind().activity.actor->do_turn( host.mind().activity, host );
        CHECK_FALSE( host.mind().activity );
        CHECK( host.has_effect( efftype_id( "gliding" ) ) );
        CHECK( who.mind().activity.id() == activity_id( "ACT_GLIDE" ) );
        CHECK( who.pos_bub() == origin + tripoint::east );
    }
    SECTION( "relocation does not continue the old flight" ) {
        const tripoint_bub_ms relocated( 64, 62, 1 );
        here.ter_set( relocated, ter_id( "t_floor" ) );
        who.setpos( here, relocated, false );
        fixture.run( who, fixture.request( who, "step" ) );
        CHECK_FALSE( who.mind().activity );
        CHECK_FALSE( who.has_effect( efftype_id( "gliding" ) ) );
        CHECK( who.pos_bub() == relocated );
    }
    CHECK( host.pos_bub() == tripoint_bub_ms( 30, 30, 0 ) );
    CHECK( host.get_moves() == host_moves );
    CHECK( here.get_abs_sub() == map_origin );
}


TEST_CASE( "glide_start_callback_preserves_its_replacement_activity_and_removes_flight_effect",
           "[mp_inventory_activity][vertical_movement_owned][glide]" )
{
    reload_fixture fixture;
    npc &who = fixture.remote();
    bind_feedback_player( who, 'a', 701 );
    map &here = get_map();
    const tripoint_bub_ms origin( 60, 60, 1 );
    const auto ledge = origin + tripoint::east;
    const auto bottom = ledge + tripoint::below;
    here.ter_set( origin, ter_id( "t_floor" ) );
    here.ter_set( ledge, ter_id( "t_open_air" ) );
    here.ter_set( bottom, ter_id( "t_floor" ) );
    who.setpos( here, origin, false );
    who.set_mutation( trait_id( "WINGS_BIRD" ) );
    REQUIRE( ccb::domains::character::can_glide( who ) );
    who.set_moves( 1000 );
    class replace_on_start : public event_subscriber
    {
        public:
            using event_subscriber::notify;

            Character &owner;
            bool replaced = false;
            explicit replace_on_start( Character &owner ) : owner( owner ) {
                get_event_bus().subscribe( this );
            }
            void notify( const cata::event &event ) override {
                if( !replaced && event.type() == event_type::character_starts_activity &&
                    event.get<character_id>( "character" ) == owner.getID() ) {
                    replaced = true;
                    owner.assign_activity( wait_activity_actor( 4_seconds ) );
                }
            }
    } events( who );
    vertical_move_selection choice;
    choice.origin = who.pos_abs();
    choice.target = here.get_abs( ledge );
    choice.direction = -1;
    choice.action = "ledge_glide";
    fixture.run( who, fixture.request( who, "start", [&]( JsonOut & out ) {
        out.member( "kind", "vertical_move" );
        out.member( "vertical", choice );
        out.member( "mode", "walk" );
    } ) );
    REQUIRE( events.replaced );
    CHECK( who.mind().activity.id() == activity_id( "ACT_WAIT" ) );
    CHECK_FALSE( who.has_effect( efftype_id( "gliding" ) ) );
    CHECK( who.pos_bub() == bottom );
}


namespace
{
void finish_activity_now( Character &who )
{
    REQUIRE( who.mind().activity );
    player_activity &act = who.mind().activity;
    REQUIRE( act.actor );
    act.moves_left = 0;
    act.actor->finish( act, who );
}

void clear_tile_for_stair_drag( map &here, const tripoint_bub_ms &p, const ter_str_id &ter )
{
    here.ter_set( p, ter );
    here.furn_set( p, furn_str_id::NULL_ID() );
    here.i_clear( p );
}
} // namespace


TEST_CASE( "furniture_drag_up_stairs_moves_one_z_level_and_keeps_grab",
           "[vertical_movement_owned][grab_owned]" )
{
    reload_fixture fixture;
    map &here = get_map();
    const bool use_avatar = GENERATE( false, true );
    Character &who = use_avatar ? static_cast<Character &>( get_avatar() ) :
                     static_cast<Character &>( fixture.remote() );
    if( !use_avatar ) {
        bind_feedback_player( static_cast<npc &>( who ), 'a', 701 );
        get_avatar().setpos( here, tripoint_bub_ms( 30, 30, 0 ) );
    }
    const tripoint_bub_ms origin_init( 60, 60, 0 );
    const tripoint_bub_ms dest_init = origin_init + tripoint::above;
    const tripoint_bub_ms furn_src_init = origin_init + tripoint::north;
    const tripoint_bub_ms furn_dst_init = dest_init + tripoint::east;
    clear_tile_for_stair_drag( here, origin_init, ter_str_id( "t_stairs_up" ) );
    clear_tile_for_stair_drag( here, dest_init, ter_str_id( "t_stairs_down" ) );
    clear_tile_for_stair_drag( here, furn_src_init, ter_str_id( "t_floor" ) );
    clear_tile_for_stair_drag( here, furn_dst_init, ter_str_id( "t_floor" ) );
    clear_tile_for_stair_drag( here, furn_dst_init + tripoint::above, ter_str_id( "t_open_air" ) );

    const tripoint_abs_ms origin_abs = here.get_abs( origin_init );
    const tripoint_abs_ms dest_abs = here.get_abs( dest_init );
    const tripoint_abs_ms furn_src_abs = here.get_abs( furn_src_init );
    const tripoint_abs_ms furn_dst_abs = here.get_abs( furn_dst_init );

    here.furn_set( furn_src_init, furn_str_id( "f_crate_o" ) );
    here.add_item_or_charges( furn_src_init, item( itype_id( "test_rock" ) ) );
    who.setpos( here, origin_init, false );
    who.set_str_base( 50 );
    who.set_moves( 1000 );
    who.grab( object_type::FURNITURE, tripoint_rel_ms::north );
    REQUIRE( who.get_grab_type() == object_type::FURNITURE );

    vertical_move_choices choices;
    choices.landing = dest_abs;
    choices.drag_direction = tripoint_rel_ms::east;
    g->vertical_move( who, 1, false, false, &choices );

    REQUIRE( who.pos_abs() == dest_abs );
    REQUIRE( who.mind().activity );
    finish_activity_now( who );

    const tripoint_bub_ms furn_src = here.get_bub( furn_src_abs );
    const tripoint_bub_ms furn_dst = here.get_bub( furn_dst_abs );
    CHECK( who.pos_abs() == dest_abs );
    CHECK( here.furn( furn_dst ) == furn_str_id( "f_crate_o" ) );
    CHECK_FALSE( here.has_furn( furn_src ) );
    CHECK_FALSE( here.has_furn( furn_dst + tripoint::above ) );
    CHECK( here.i_at( furn_src ).empty() );
    REQUIRE( here.i_at( furn_dst ).size() == 1 );
    CHECK( here.i_at( furn_dst ).begin()->typeId() == itype_id( "test_rock" ) );
    CHECK( who.get_grab_type() == object_type::FURNITURE );
    CHECK( who.body_state().grab_point == tripoint_rel_ms::east );
    CHECK( ccb::domains::character::grab_matches( who, here ) );
    CHECK( who.pos_abs() != origin_abs );
}


TEST_CASE( "furniture_drag_down_and_offset_stairs_land_at_expected_tile",
           "[vertical_movement_owned][grab_owned]" )
{
    reload_fixture fixture;
    npc &who = fixture.remote();
    bind_feedback_player( who, 'a', 701 );
    map &here = get_map();
    get_avatar().setpos( here, tripoint_bub_ms( 30, 30, 0 ) );
    who.set_str_base( 50 );
    who.set_moves( 1000 );

    SECTION( "down stairs z=1 to z=0" ) {
        const tripoint_bub_ms origin( 60, 60, 1 );
        const tripoint_bub_ms dest( 60, 60, 0 );
        const tripoint_bub_ms furn_src = origin + tripoint::north;
        const tripoint_bub_ms furn_dst = dest + tripoint::south;
        clear_tile_for_stair_drag( here, origin, ter_str_id( "t_stairs_down" ) );
        clear_tile_for_stair_drag( here, dest, ter_str_id( "t_stairs_up" ) );
        clear_tile_for_stair_drag( here, furn_src, ter_str_id( "t_floor" ) );
        clear_tile_for_stair_drag( here, furn_dst, ter_str_id( "t_floor" ) );
        clear_tile_for_stair_drag( here, furn_dst + tripoint::below, ter_str_id( "t_rock" ) );
        here.furn_set( furn_src, furn_str_id( "f_chair" ) );
        who.setpos( here, origin, false );
        who.grab( object_type::FURNITURE, tripoint_rel_ms::north );

        vertical_move_choices choices;
        choices.landing = here.get_abs( dest );
        choices.drag_direction = tripoint_rel_ms::south;
        g->vertical_move( who, -1, false, false, &choices );
        REQUIRE( who.pos_bub() == dest );
        finish_activity_now( who );

        CHECK( here.furn( furn_dst ) == furn_str_id( "f_chair" ) );
        CHECK_FALSE( here.has_furn( furn_src ) );
        CHECK( who.get_grab_type() == object_type::FURNITURE );
        CHECK( who.body_state().grab_point == tripoint_rel_ms::south );
        CHECK( ccb::domains::character::grab_matches( who, here ) );
    }

    SECTION( "offset stairs preserve xy alignment" ) {
        const tripoint_bub_ms origin( 60, 60, 0 );
        const tripoint_bub_ms dest( 61, 59, 1 );
        const tripoint_bub_ms furn_src = origin + tripoint::north;
        const tripoint_bub_ms furn_dst = dest + tripoint::east;
        clear_tile_for_stair_drag( here, origin, ter_str_id( "t_stairs_up" ) );
        clear_tile_for_stair_drag( here, dest, ter_str_id( "t_stairs_down" ) );
        clear_tile_for_stair_drag( here, furn_src, ter_str_id( "t_floor" ) );
        clear_tile_for_stair_drag( here, furn_dst, ter_str_id( "t_floor" ) );
        clear_tile_for_stair_drag( here, furn_dst + tripoint::above, ter_str_id( "t_open_air" ) );
        here.furn_set( furn_src, furn_str_id( "f_chair" ) );
        who.setpos( here, origin, false );
        who.grab( object_type::FURNITURE, tripoint_rel_ms::north );

        vertical_move_choices choices;
        choices.landing = here.get_abs( dest );
        choices.drag_direction = tripoint_rel_ms::east;
        g->vertical_move( who, 1, false, false, &choices );
        REQUIRE( who.pos_bub() == dest );
        finish_activity_now( who );

        CHECK( here.furn( furn_dst ) == furn_str_id( "f_chair" ) );
        CHECK_FALSE( here.has_furn( furn_src ) );
        CHECK( who.get_grab_type() == object_type::FURNITURE );
        CHECK( who.body_state().grab_point == tripoint_rel_ms::east );
        CHECK( ccb::domains::character::grab_matches( who, here ) );
    }
}


TEST_CASE( "furniture_drag_stairs_releases_grab_on_blocked_or_invalid_direction",
           "[vertical_movement_owned][grab_owned]" )
{
    reload_fixture fixture;
    npc &who = fixture.remote();
    bind_feedback_player( who, 'a', 701 );
    map &here = get_map();
    get_avatar().setpos( here, tripoint_bub_ms( 30, 30, 0 ) );
    const tripoint_bub_ms origin( 60, 60, 0 );
    const tripoint_bub_ms dest = origin + tripoint::above;
    const tripoint_bub_ms furn_src = origin + tripoint::north;
    const tripoint_bub_ms furn_dst = dest + tripoint::east;
    clear_tile_for_stair_drag( here, origin, ter_str_id( "t_stairs_up" ) );
    clear_tile_for_stair_drag( here, dest, ter_str_id( "t_stairs_down" ) );
    clear_tile_for_stair_drag( here, furn_src, ter_str_id( "t_floor" ) );
    clear_tile_for_stair_drag( here, furn_dst, ter_str_id( "t_wall" ) );
    here.furn_set( furn_src, furn_str_id( "f_chair" ) );
    who.setpos( here, origin, false );
    who.set_str_base( 50 );
    who.set_moves( 1000 );
    who.grab( object_type::FURNITURE, tripoint_rel_ms::north );

    vertical_move_choices choices;
    choices.landing = here.get_abs( dest );

    SECTION( "blocked destination on upper floor" ) {
        choices.drag_direction = tripoint_rel_ms::east;
        g->vertical_move( who, 1, false, false, &choices );
        REQUIRE( who.pos_bub() == dest );
        finish_activity_now( who );
        CHECK( here.furn( furn_src ) == furn_str_id( "f_chair" ) );
        CHECK( who.get_grab_type() == object_type::NONE );
    }

    SECTION( "zero drag direction" ) {
        choices.drag_direction = tripoint_rel_ms::zero;
        g->vertical_move( who, 1, false, false, &choices );
        CHECK( who.pos_bub() == dest );
        CHECK_FALSE( who.mind().activity );
        CHECK( who.get_grab_type() == object_type::NONE );
    }

    SECTION( "cancelled drag direction" ) {
        choices.drag_direction = std::nullopt;
        g->vertical_move( who, 1, false, false, &choices );
        CHECK( who.pos_bub() == dest );
        CHECK_FALSE( who.mind().activity );
        CHECK( who.get_grab_type() == object_type::NONE );
    }
}


TEST_CASE( "vehicle_drag_up_stairs_moves_one_z_level_with_correct_length_offset",
           "[vertical_movement_owned][grab_owned][vehicle]" )
{
    vehicle_control_fixture fixture;
    npc &who = fixture.remote();
    bind_feedback_player( who, 'a', 701 );
    map &here = get_map();
    get_avatar().setpos( here, tripoint_bub_ms( 30, 30, 0 ) );
    const tripoint_bub_ms origin( 60, 60, 0 );
    const tripoint_bub_ms dest = origin + tripoint::above;
    const tripoint_bub_ms veh_src = origin + tripoint::north;
    clear_tile_for_stair_drag( here, origin, ter_str_id( "t_stairs_up" ) );
    clear_tile_for_stair_drag( here, dest, ter_str_id( "t_stairs_down" ) );
    clear_tile_for_stair_drag( here, veh_src, ter_str_id( "t_floor" ) );
    clear_tile_for_stair_drag( here, veh_src + tripoint::north, ter_str_id( "t_floor" ) );
    clear_tile_for_stair_drag( here, dest + tripoint::east, ter_str_id( "t_floor" ) );
    clear_tile_for_stair_drag( here, dest + tripoint::east + tripoint::above, ter_str_id( "t_open_air" ) );
    clear_tile_for_stair_drag( here, dest + tripoint::south, ter_str_id( "t_floor" ) );
    clear_tile_for_stair_drag( here, dest + tripoint( 0, 2, 0 ), ter_str_id( "t_floor" ) );
    clear_tile_for_stair_drag( here, dest + tripoint::south + tripoint::above, ter_str_id( "t_open_air" ) );

    who.setpos( here, origin, false );
    who.set_str_base( 50 );
    who.set_moves( 1000 );

    SECTION( "single-tile vehicle dragged east" ) {
        vehicle *veh = here.add_vehicle( vproto_id( "none" ), veh_src, 0_degrees, 0,
                                         veh_spawn_status::UNDAMAGED );
        REQUIRE( veh );
        veh->set_owner( who.get_faction_id() );
        REQUIRE( ccb::domains::vehicles::topology::install_part( *veh, here, point_rel_ms::zero,
                 vpart_id( "frame" ) ) >= 0 );
        veh->refresh();
        ccb::domains::maps::add_vehicle_to_cache( here, veh );
        who.grab( object_type::VEHICLE, tripoint_rel_ms::north );

        vertical_move_choices choices;
        choices.landing = here.get_abs( dest );
        choices.drag_direction = tripoint_rel_ms::east;
        g->vertical_move( who, 1, false, false, &choices );

        CHECK( who.pos_bub() == dest );
        CHECK( who.get_grab_type() == object_type::NONE );
        CHECK( here.veh_at( dest + tripoint::east ) );
        CHECK_FALSE( here.veh_at( dest + tripoint::east + tripoint::above ) );
    }

    SECTION( "two-tile vehicle dragged south clears player tile without double offset" ) {
        vehicle *veh = here.add_vehicle( vproto_id( "none" ), veh_src, 0_degrees, 0,
                                         veh_spawn_status::UNDAMAGED );
        REQUIRE( veh );
        veh->set_owner( who.get_faction_id() );
        REQUIRE( ccb::domains::vehicles::topology::install_part( *veh, here, point_rel_ms::zero,
                 vpart_id( "frame" ) ) >= 0 );
        REQUIRE( ccb::domains::vehicles::topology::install_part( *veh, here, point_rel_ms( 0, -1 ),
                 vpart_id( "frame" ) ) >= 0 );
        veh->refresh();
        ccb::domains::maps::add_vehicle_to_cache( here, veh );
        who.grab( object_type::VEHICLE, tripoint_rel_ms::north );

        vertical_move_choices choices;
        choices.landing = here.get_abs( dest );
        choices.drag_direction = tripoint_rel_ms::south;
        g->vertical_move( who, 1, false, false, &choices );

        CHECK( who.pos_bub() == dest );
        CHECK( who.get_grab_type() == object_type::NONE );
        CHECK_FALSE( here.veh_at( dest ) );
        CHECK( here.veh_at( dest + tripoint::south ) );
        CHECK( here.veh_at( dest + tripoint( 0, 2, 0 ) ) );
        CHECK_FALSE( here.veh_at( dest + tripoint::south + tripoint::above ) );
    }
}


TEST_CASE( "move_furniture_activity_actor_preserves_stairs_move_across_save",
           "[vertical_movement_owned][grab_owned]" )
{
    reload_fixture fixture;
    npc &who = fixture.remote();
    bind_feedback_player( who, 'a', 701 );
    map &here = get_map();
    get_avatar().setpos( here, tripoint_bub_ms( 30, 30, 0 ) );
    const tripoint_bub_ms origin( 60, 60, 1 );
    const tripoint_bub_ms furn_src( 60, 59, 0 );
    const tripoint_bub_ms furn_dst( 61, 60, 1 );
    clear_tile_for_stair_drag( here, origin, ter_str_id( "t_stairs_down" ) );
    clear_tile_for_stair_drag( here, furn_src, ter_str_id( "t_floor" ) );
    clear_tile_for_stair_drag( here, furn_dst, ter_str_id( "t_wall" ) );
    here.furn_set( furn_src, furn_str_id( "f_chair" ) );
    who.setpos( here, origin, false );
    who.grab( object_type::FURNITURE, tripoint_rel_ms( 0, -1, -1 ) );
    who.assign_activity( move_furniture_activity_actor( tripoint_rel_ms( 1, 1, 1 ), false,
                         std::nullopt, true ) );
    save_activity( who );
    finish_activity_now( who );
    CHECK( who.pos_bub() == origin );
    CHECK( here.furn( furn_src ) == furn_str_id( "f_chair" ) );
    CHECK( who.get_grab_type() == object_type::NONE );
}
