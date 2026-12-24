#include "mp_inventory_test_helpers.h"
#include "domains/character/char_movement_ops.h"

using namespace mp_inventory_test;


TEST_CASE( "personal_zone_queries_keep_each_operator_origin_and_scope_independent",
           "[mp_inventory_activity][zone_sort_owned]" )
{
    reload_fixture fixture;
    npc &first = fixture.remote();
    first.setpos( get_map(), tripoint_bub_ms( 60, 58, 0 ) );
    npc &second = fixture.remote();
    bind_feedback_player( first, 'a', 701 );
    bind_feedback_player( second, 'b', 702 );
    zone_manager &zones = get_zone_manager();
    zones.clear();
    const on_out_of_scope cleanup( [&]() {
        zones.clear();
    } );
    const faction_id fac = first.get_faction_id();
    REQUIRE( second.get_faction_id() == fac );
    const zone_type_id type( "LOOT_UNSORTED" );
    const tripoint_rel_ms first_offset( 1, 0, 0 );
    const tripoint_rel_ms second_offset( 2, 0, 0 );
    REQUIRE( zones.add( "First personal", type, fac, false, true, first_offset, first_offset,
                        nullptr, first.getID() ) );
    REQUIRE( zones.add( "Second personal", type, fac, false, true, second_offset, second_offset,
                        nullptr, second.getID() ) );
    const tripoint_abs_ms shared = first.pos_abs() + tripoint( 3, 0, 0 );
    REQUIRE( zones.add( "Shared static", type, fac, false, true, shared, shared,
                        nullptr, true, nullptr, false ) );
    auto first_query = zone_query_context::for_character( first, first.pos_abs(),
                       zone_scope::personal_only );
    auto second_query = zone_query_context::for_character( second, second.pos_abs(),
                        zone_scope::personal_only );
    std::ostringstream saved;
    JsonOut saved_out( saved );
    zones.get_zones( fac ).front().get().serialize( saved_out );
    zone_data restored;
    restored.deserialize( json_loader::from_string( saved.str() ).get_object() );
    CHECK( restored.get_personal_owner() == first.getID() );
    CHECK( restored.matches_query( first_query ) );
    CHECK_FALSE( restored.matches_query( second_query ) );
    const auto first_points = zones.get_near( type, first.pos_abs(), 20, nullptr, fac, &first_query );
    const auto second_points = zones.get_near( type, second.pos_abs(), 20, nullptr, fac,
                               &second_query );
    CHECK( first_points == std::unordered_set<tripoint_abs_ms> { first.pos_abs() + first_offset } );
    CHECK( second_points == std::unordered_set<tripoint_abs_ms> { second.pos_abs() + second_offset } );
    first_query.scope = zone_scope::static_only;
    CHECK( zones.get_near( type, first.pos_abs(), 20, nullptr, fac, &first_query ) ==
           std::unordered_set<tripoint_abs_ms> { shared } );
    // A separate operator can recache or move without shifting this job.
    second.setpos( get_map(), tripoint_bub_ms( 62, 62, 0 ) );
    zones.cache_data();
    CHECK( zones.get_near( type, second.pos_abs(), 20, nullptr, fac, &second_query ) == second_points );
    for( const zone_data &zone : zones.get_zones( fac ) ) {
        CHECK( zone.get_enabled() );
        CHECK_FALSE( zone.get_temporarily_disabled() );
    }
}


TEST_CASE( "owned_zone_sort_keeps_personal_anchor_and_scope_across_save_and_travel",
           "[mp_inventory_activity][zone_sort_owned]" )
{
    reload_fixture fixture;
    npc &who = fixture.remote();
    bind_feedback_player( who, 'a', 701 );
    zone_manager &zones = get_zone_manager();
    zones.clear();
    const on_out_of_scope cleanup( [&]() {
        zones.clear();
    } );
    const tripoint_abs_ms origin = who.pos_abs();
    const tripoint_rel_ms offset( 1, 0, 0 );
    REQUIRE( zones.add( "Mine", zone_type_id( "LOOT_UNSORTED" ), who.get_faction_id(),
                        false, true, offset, offset, nullptr, who.getID() ) );
    const auto request = fixture.request( who, "start", []( JsonOut & out ) {
        out.member( "kind", "zone_sort" );
        out.member( "scope", static_cast<int>( zone_scope::personal_only ) );
    } );
    fixture.run( who, request );
    REQUIRE( who.mind().activity.id() == activity_id( "ACT_MOVE_LOOT" ) );
    auto *actor = dynamic_cast<zone_sort_activity_actor *>( who.mind().activity.actor.get() );
    REQUIRE( actor );
    actor->stage_init( who.mind().activity, who );
    const auto identity = who.mind().activity.identity_generation();
    fixture.run( who, request );
    CHECK( who.mind().activity.identity_generation() == identity );
    save_reload_activity( who );
    who.setpos( get_map(), tripoint_bub_ms( 63, 60, 0 ) );
    actor = dynamic_cast<zone_sort_activity_actor *>( who.mind().activity.actor.get() );
    REQUIRE( actor );
    actor->stage_init( who.mind().activity, who );
    CHECK( actor->get_coord_set() == std::unordered_set<tripoint_abs_ms> { origin + offset } );
    CHECK( who.mind().activity.execution() == activity_execution::authoritative );
    CHECK_FALSE( get_avatar().mind().activity );
}


TEST_CASE( "owned_zone_sort_moves_items_once_without_toggling_other_players_zones",
           "[mp_inventory_activity][zone_sort_owned]" )
{
    reload_fixture fixture;
    map &here = get_map();
    npc &who = fixture.remote();
    bind_feedback_player( who, 'a', 701 );
    get_avatar().setpos( here, tripoint_bub_ms( 90, 90, 0 ) );
    zone_manager &zones = get_zone_manager();
    zones.clear();
    const on_out_of_scope cleanup( [&]() {
        zones.clear();
    } );
    const tripoint_abs_ms source = who.pos_abs() + tripoint( 1, 0, 0 );
    const tripoint_abs_ms destination = who.pos_abs() + tripoint( 0, 1, 0 );
    const faction_id fac = who.get_faction_id();
    REQUIRE( zones.add( "Input", zone_type_id( "LOOT_UNSORTED" ), fac, false, true, source, source,
                        nullptr, true, nullptr, false ) );
    REQUIRE( zones.add( "Output", zone_type_id( "LOOT_DEFAULT" ), fac, false, true, destination,
                        destination,
                        nullptr, true, nullptr, false ) );
    const tripoint_rel_ms personal( 1, 0, 0 );
    REQUIRE( zones.add( "Host", zone_type_id( "LOOT_UNSORTED" ), fac, false, true, personal, personal,
                        nullptr, get_avatar().getID() ) );
    here.add_item_or_charges( here.get_bub( source ), item( itype_id( "rock" ) ) );
    const int host_moves = get_avatar().get_moves();
    const auto start = fixture.request( who, "start", []( JsonOut & out ) {
        out.member( "kind", "zone_sort" );
        out.member( "scope", static_cast<int>( zone_scope::static_only ) );
    } );
    fixture.run( who, start );
    REQUIRE( who.mind().activity );
    for( int step = 0; step < 20 && who.mind().activity; ++step ) {
        who.set_moves( 1000 );
        fixture.run( who, fixture.request( who, "step" ) );
    }
    CHECK_FALSE( who.mind().activity );
    CHECK( here.i_at( here.get_bub( source ) ).empty() );
    REQUIRE( here.i_at( here.get_bub( destination ) ).size() == 1 );
    CHECK( here.i_at( here.get_bub( destination ) ).begin()->typeId() == itype_id( "rock" ) );
    fixture.run( who, start );
    CHECK_FALSE( who.mind().activity );
    CHECK( here.i_at( here.get_bub( destination ) ).size() == 1 );
    CHECK( get_avatar().get_moves() == host_moves );
    for( const zone_data &zone : zones.get_zones( fac ) ) {
        CHECK( zone.get_enabled() );
        CHECK_FALSE( zone.get_temporarily_disabled() );
    }
}


TEST_CASE( "remote_sorting_uses_its_held_cart_without_sorting_transport_cargo",
           "[mp_inventory_activity][zone_sort_owned][grab_owned][vehicle]" )
{
    reload_fixture fixture;
    map &here = get_map();
    npc &who = fixture.remote();
    bind_feedback_player( who, 'a', 701 );
    get_avatar().setpos( here, tripoint_bub_ms( 90, 90, 0 ) );
    zone_manager &zones = get_zone_manager();
    zones.clear();
    const on_out_of_scope cleanup( [&]() {
        zones.clear();
    } );
    const auto source = who.pos_bub() + tripoint::east;
    const auto destination = who.pos_bub() + tripoint::south;
    vehicle *cart = here.add_vehicle( vproto_id( "test_shopping_cart" ), source, 0_degrees, 0,
                                      veh_spawn_status::UNDAMAGED );
    REQUIRE( cart );
    cart->set_owner( who.get_faction_id() );
    const auto cargo = here.veh_at( source ).cargo();
    REQUIRE( cargo );
    REQUIRE( cart->add_item( here, cargo->part(), item( itype_id( "test_apple" ) ) ) );
    here.add_item_or_charges( source, item( itype_id( "test_apple" ) ) );
    who.grab( object_type::VEHICLE, tripoint_rel_ms::east );
    REQUIRE( zone_sorting::grabbed_cart( who, here ) == cart );
    const auto fac = who.get_faction_id();
    REQUIRE( zones.add( "Ground input", zone_type_id( "LOOT_UNSORTED" ), fac, false, true,
                        here.get_abs( source ), here.get_abs( source ), nullptr, true, nullptr, false ) );
    REQUIRE( zones.add( "Output", zone_type_id( "LOOT_DEFAULT" ), fac, false, true,
                        here.get_abs( destination ), here.get_abs( destination ), nullptr, false ) );
    fixture.run( who, fixture.request( who, "start", []( JsonOut & out ) {
        out.member( "kind", "zone_sort" );
        out.member( "scope", static_cast<int>( zone_scope::static_only ) );
    } ) );
    for( int step = 0; step < 20 && who.mind().activity; ++step ) {
        who.set_moves( 1000 );
        fixture.run( who, fixture.request( who, "step" ) );
    }
    CHECK_FALSE( who.mind().activity );
    CHECK( here.i_at( source ).empty() );
    CHECK( here.i_at( destination ).size() == 1 );
    CHECK( cargo->items().size() == 1 );
    CHECK( ccb::domains::character::validate_grab( who,  here ) );
}


TEST_CASE( "saved_cart_sorting_batch_requires_the_same_operator_and_live_hold",
           "[mp_inventory_activity][zone_sort_owned][grab_owned][vehicle]" )
{
    reload_fixture fixture;
    map &here = get_map();
    npc &who = fixture.remote();
    npc &other = fixture.remote();
    other.setpos( here, tripoint_bub_ms( 90, 89, 0 ) );
    bind_feedback_player( who, 'a', 701 );
    get_avatar().setpos( here, tripoint_bub_ms( 90, 90, 0 ) );
    who.set_str_base( 50 );
    zone_manager &zones = get_zone_manager();
    zones.clear();
    const on_out_of_scope cleanup( [&]() {
        zones.clear();
    } );
    const auto source = who.pos_bub() + tripoint::east;
    const auto destination = who.pos_bub() + tripoint( 5, 0, 0 );
    vehicle *cart = here.add_vehicle( vproto_id( "test_shopping_cart" ), source, 0_degrees, 0,
                                      veh_spawn_status::UNDAMAGED );
    REQUIRE( cart );
    cart->set_owner( who.get_faction_id() );
    const auto cargo = here.veh_at( source ).cargo();
    REQUIRE( cargo );
    const int64_t cargo_id = cargo->part().get_base().uid().get_value();
    const int64_t cart_id = cart->uid().get_value();
    REQUIRE( cart->add_item( here, cargo->part(), item( itype_id( "test_apple" ) ) ) );
    who.grab( object_type::VEHICLE, tripoint_rel_ms::east );
    const auto fac = who.get_faction_id();
    REQUIRE( zones.add( "Cart input", zone_type_id( "LOOT_UNSORTED" ), fac, false, true,
                        here.get_abs( source ), here.get_abs( source ), nullptr, true ) );
    REQUIRE( zones.add( "Output", zone_type_id( "LOOT_DEFAULT" ), fac, false, true,
                        here.get_abs( destination ), here.get_abs( destination ), nullptr, false ) );
    fixture.run( who, fixture.request( who, "start", []( JsonOut & out ) {
        out.member( "kind", "zone_sort" );
        out.member( "scope", static_cast<int>( zone_scope::static_only ) );
    } ) );
    auto *actor = dynamic_cast<zone_sort_activity_actor *>( who.mind().activity.actor.get() );
    REQUIRE( actor );
    actor->stage_init( who.mind().activity, who );
    REQUIRE( actor->stage_think( who.mind().activity, who ) );
    who.set_moves( 1 );
    actor->stage_do( who.mind().activity, who );
    REQUIRE( who.get_moves() <= 0 );
    REQUIRE( cargo->items().size() == 1 );
    REQUIRE( activity_helpers::activity_item_owned_by( ( *cargo->items().begin() ), who ) );
    REQUIRE( here.i_at( destination ).empty() );
    save_reload_activity( who );
    bool deliver = true;
    vehicle *replacement = nullptr;
    tripoint_bub_ms live_hold = source;
    SECTION( "same saved batch" ) {}
    SECTION( "another body receives the old activity" ) {
        npc other;
        ccb::domains::character::setID( other,  g->assign_npc_id() );
        REQUIRE( other.getID() != who.getID() );
        other.mind().activity = who.mind().activity;
        other.mind().activity.actor->do_turn( other.mind().activity, other );
        REQUIRE_FALSE( other.mind().activity );
        CHECK( cargo->items().size() == 1 );
        CHECK( here.i_at( destination ).empty() );
        CHECK( activity_helpers::activity_item_owned_by( ( *cargo->items().begin() ), who ) );
    }
    SECTION( "cart replaced at the old handhold" ) {
        deliver = false;
        ccb::domains::vehicles::topology::precalc_mounts( *( cart ),  1, 0_degrees, point_rel_ms::zero );
        REQUIRE( ccb::domains::maps::displace_vehicle( here,  *cart, tripoint_rel_ms( 10, 0, 0 ) ) );
        live_hold += tripoint( 10, 0, 0 );
        replacement = here.add_vehicle( vproto_id( "test_shopping_cart" ), source, 0_degrees, 0,
                                        veh_spawn_status::UNDAMAGED );
        REQUIRE( replacement );
        replacement->set_owner( fac );
        const auto new_cargo = here.veh_at( source ).cargo();
        REQUIRE( new_cargo );
        REQUIRE( replacement->add_item( here, new_cargo->part(), item( itype_id( "test_apple" ) ) ) );
        zones.cache_vzones();
    }
    SECTION( "cancel releases the batch claim without moving cargo" ) {
        deliver = false;
        who.cancel_activity();
    }
    SECTION( "the held cart already contains the batch at its destination" ) {
        deliver = false; // Finish in the cargo, without creating a ground copy.
        REQUIRE( ccb::domains::character::grab_matches( who,  here ) );
        ccb::domains::vehicles::topology::precalc_mounts( *( cart ),  1, cart->face.dir(),
                ccb::domains::vehicles::kinematics::pivot_point( *( cart ),  here ) );
        REQUIRE( ccb::domains::maps::displace_vehicle( here,  *cart, tripoint_rel_ms( 4, 0, 0 ) ) );
        live_hold = destination;
        who.setpos( here, destination + tripoint::west, false );
        ccb::domains::character::rebind_grab( who,  here, destination );
        REQUIRE( ccb::domains::character::grab_matches( who,  here ) );
        zones.cache_vzones();
    }
    if( who.mind().activity ) {
        who.set_moves( 1000 );
        who.mind().activity.actor->do_turn( who.mind().activity, who );
    }
    CHECK( here.i_at( destination ).size() == ( deliver ? 1 : 0 ) );
    const auto live_cargo = here.veh_at( live_hold ).cargo();
    REQUIRE( live_cargo );
    REQUIRE( live_cargo->vehicle().uid().get_value() == cart_id );
    REQUIRE( live_cargo->part().get_base().uid().get_value() == cargo_id );
    const vehicle_stack cart_items = live_cargo->items();
    REQUIRE( cart_items.size() == ( deliver ? 0 : 1 ) );
    if( !deliver ) {
        CHECK_FALSE( cart_items.begin()->has_var( "activity_var" ) );
    } else {
        REQUIRE_FALSE( here.i_at( destination ).empty() );
        CHECK_FALSE( here.i_at( destination ).begin()->has_var( "activity_var" ) );
    }
    if( replacement ) {
        REQUIRE( here.veh_at( source ).cargo() );
        CHECK( here.veh_at( source ).cargo()->items().size() == 1 );
    }
}


TEST_CASE( "saved_vehicle_item_locations_follow_identity_after_a_cart_moves",
           "[mp_inventory_activity][zone_sort_owned][vehicle][item_location]" )
{
    reload_fixture fixture;
    map &here = get_map();
    const tripoint_bub_ms source( 65, 60, 0 );
    vehicle *cart = here.add_vehicle( vproto_id( "test_shopping_cart" ), source, 0_degrees, 0,
                                      veh_spawn_status::UNDAMAGED );
    REQUIRE( cart );
    const auto cargo = here.veh_at( source ).cargo();
    REQUIRE( cargo );
    const auto added = cart->add_item( here, cargo->part(), item( itype_id( "test_apple" ) ) );
    REQUIRE( added );
    item_location location( vehicle_cursor( *cart, cargo->part_index() ), & **added );
    std::ostringstream stream;
    JsonOut out( stream );
    location.serialize( out );
    bool exists = true;
    SECTION( "the old cell now contains a different cart" ) {
        ccb::domains::vehicles::topology::precalc_mounts( *( cart ),  1, 0_degrees, point_rel_ms::zero );
        REQUIRE( ccb::domains::maps::displace_vehicle( here,  *cart, tripoint_rel_ms( 3, 0, 0 ) ) );
        REQUIRE( here.add_vehicle( vproto_id( "test_shopping_cart" ), source, 0_degrees, 0,
                                   veh_spawn_status::UNDAMAGED ) );
    }
    SECTION( "the original vehicle was removed" ) {
        exists = false;
        here.destroy_vehicle( cart );
        REQUIRE( here.add_vehicle( vproto_id( "test_shopping_cart" ), source, 0_degrees, 0,
                                   veh_spawn_status::UNDAMAGED ) );
    }
    location.deserialize( json_loader::from_string( stream.str() ).get_object(), &g->runtime() );
    CHECK( static_cast<bool>( location ) == exists );
    if( exists ) {
        REQUIRE( location.veh_cursor() );
        CHECK( &location.veh_cursor()->veh == cart );
        CHECK( location.pos_bub( here ) == source + tripoint( 3, 0, 0 ) );
    }
}


TEST_CASE( "sorting_route_cache_reacts_to_map_changes_without_moving_the_operator",
           "[zone_sort_owned][pathfinding]" )
{
    reload_fixture fixture;
    npc &who = fixture.remote();
    map &here = get_map();
    const auto origin = who.pos_bub();
    const auto target = origin + tripoint( 4, 0, 0 );
    REQUIRE( zone_sorting::route_length( who, target ) != INT_MAX );
    for( int x = -1; x <= 1; ++x ) {
        for( int y = -1; y <= 1; ++y ) {
            if( x != 0 || y != 0 ) {
                here.ter_set( origin + tripoint( x, y, 0 ), ter_id( "t_wall" ) );
            }
        }
    }
    CHECK( zone_sorting::route_length( who, target ) == INT_MAX );
}


TEST_CASE( "sorting_map_transfer_keeps_the_unplaced_part_of_a_stack",
           "[mp_inventory_activity][zone_sort_owned][charges]" )
{
    reload_fixture fixture;
    npc &who = fixture.remote();
    map &here = get_map();
    const auto source_pos = who.pos_bub() + tripoint::east;
    const auto destination = who.pos_bub() + tripoint::south;
    item ammunition( itype_id( "556" ), calendar::turn, 20 );
    const int capacity = ccb::domains::items::charges_per_volume( ammunition,
                         ccb::domains::maps::free_volume( here,  destination ), true );
    REQUIRE( capacity > 20 );
    int reserved_space = 10;
    SECTION( "only part of the source fits" ) {}
    SECTION( "none of the source fits" ) {
        reserved_space = 0;
    }
    item filler( ammunition );
    filler.charges = capacity - reserved_space;
    here.add_item( destination, filler );
    // Individual stacks round up to whole milliliters, so the filler can
    // leave room for fewer charges than subtracting their counts suggests.
    const int room = ccb::domains::items::charges_per_volume( ammunition,
                     ccb::domains::maps::free_volume( here,  destination ), true );
    CHECK( room < ammunition.charges );
    CHECK( ( room > 0 ) == ( reserved_space > 0 ) );
    item_location source( map_cursor( get_map(), source_pos ), &here.add_item( source_pos,
                          ammunition ) );
    REQUIRE( source );
    const int placed = ccb::domains::maps::transfer_item_or_charges( here,  destination, source,
                       *source, who );
    CHECK( placed == room );
    REQUIRE( source );
    CHECK( source->charges == 20 - room );
    int destination_count = 0;
    for( const item &entry : here.i_at( destination ) ) {
        REQUIRE( entry.typeId() == itype_id( "556" ) );
        destination_count += entry.charges;
    }
    CHECK( destination_count + source->charges == filler.charges + 20 );
    CHECK( ccb::domains::maps::stored_volume( here,
            destination ) <= ccb::domains::maps::max_volume( here,  destination ) );
}


TEST_CASE( "sorting_drop_callbacks_cannot_commit_a_replaced_or_modified_source",
           "[mp_inventory_activity][zone_sort_owned][charges]" )
{
    reload_fixture fixture;
    npc &who = fixture.remote();
    map &here = get_map();
    const auto source_pos = who.pos_bub() + tripoint::east;
    const auto destination = who.pos_bub() + tripoint::south;
    item_location source( map_cursor( get_map(), source_pos ),
                          &here.add_item( source_pos, item( itype_id( "556" ), calendar::turn, 20 ) ) );
    int expected = 0;
    bool original_survives = true;
    SECTION( "consumption reports the pre-callback quantity even without an output item" ) {
        who.set_value( "sorting_drop_mode", "consume" );
        expected = 20;
        original_survives = false;
    }
    SECTION( "same-type replacement keeps its own identity" ) {
        who.set_value( "sorting_drop_mode", "replace" );
        original_survives = false;
    }
    SECTION( "changed source payload is not overwritten by an earlier copy" ) {
        who.set_value( "sorting_drop_mode", "modify" );
    }
    SECTION( "map context changes stop insertion" ) {
        who.set_value( "sorting_drop_mode", "context" );
    }
    itype &type = *const_cast<itype *>( item::find_type( itype_id( "556" ) ) );
    const restore_on_out_of_scope restore_drop( type.drop_action );
    type.drop_action = use_function( "sorting_source_change", []( Character * actor, item * value,
    const tripoint_bub_ms & ) -> std::optional<int> {
        map &here = get_map();
        const auto source = actor->pos_bub() + tripoint::east;
        const std::string mode = actor->get_value( "sorting_drop_mode" ).str();
        if( mode == "consume" )
        {
            value->charges = 0;
            return 1;
        }
        if( mode == "replace" )
        {
            here.i_clear( source );
            here.add_item( source, item( itype_id( "556" ), calendar::turn, 20 ) );
        } else if( mode == "modify" )
        {
            here.i_at( source ).begin()->set_var( "sorting_callback_change", "retained" );
        } else
        {
            map_meddler::set_abs_sub( here, here.get_abs_sub() );
        }
        return std::nullopt;
    } );
    CHECK( ccb::domains::maps::transfer_item_or_charges( here,  destination, source, *source,
            who ) == expected );
    CHECK( static_cast<bool>( source ) == original_survives );
    CHECK( here.i_at( destination ).empty() );
    if( expected == 0 ) {
        REQUIRE( here.i_at( source_pos ).size() == 1 );
        CHECK( here.i_at( source_pos ).begin()->charges == 20 );
        if( who.get_value( "sorting_drop_mode" ).str() == "modify" ) {
            CHECK( here.i_at( source_pos ).begin()->get_var( "sorting_callback_change", "" ) == "retained" );
        }
    } else {
        CHECK( here.i_at( source_pos ).empty() );
    }
}


TEST_CASE( "sorting_settles_a_drop_before_leaving_a_callback_replacement_activity",
           "[mp_inventory_activity][zone_sort_owned][vehicle]" )
{
    reload_fixture fixture;
    npc &who = fixture.remote();
    bind_feedback_player( who, 'a', 701 );
    map &here = get_map();
    avatar &host = get_avatar();
    host.setpos( here, tripoint_bub_ms( 90, 90, 0 ) );
    zone_manager &zones = get_zone_manager();
    zones.clear();
    const on_out_of_scope cleanup( [&]() {
        zones.clear();
    } );
    const bool consumed = GENERATE( false, true );
    const bool restart_sorting = GENERATE( false, true );
    who.set_value( "sorting_drop_restart", restart_sorting ? "yes" : "no" );
    who.set_value( "sorting_drop_consumed", consumed ? "yes" : "no" );
    const auto source = who.pos_bub() + tripoint::east;
    auto destination = who.pos_bub() + tripoint::south;
    vehicle *cart = nullptr;
    item_location original;
    SECTION( "adjacent ground transfer" ) {
        original = item_location( map_cursor( get_map(), source ), &here.add_item( source,
                                  item( itype_id( "rock" ) ) ) );
    }
    SECTION( "saved pending cargo transfer" ) {
        destination = who.pos_bub() + tripoint( 5, 0, 0 );
        cart = here.add_vehicle( vproto_id( "test_shopping_cart" ), source, 0_degrees, 0,
                                 veh_spawn_status::UNDAMAGED );
        REQUIRE( cart );
        cart->set_owner( who.get_faction_id() );
        const auto cargo = here.veh_at( source ).cargo();
        REQUIRE( cargo );
        const auto added = cart->add_item( here, cargo->part(), item( itype_id( "rock" ) ) );
        REQUIRE( added );
        original = item_location( vehicle_cursor( *cart, cargo->part_index() ), & **added );
        who.grab( object_type::VEHICLE, tripoint_rel_ms::east );
    }
    const auto faction = who.get_faction_id();
    REQUIRE( zones.add( "Input", zone_type_id( "LOOT_UNSORTED" ), faction, false, true,
                        here.get_abs( source ), here.get_abs( source ), nullptr, true ) );
    REQUIRE( zones.add( "Output", zone_type_id( "LOOT_DEFAULT" ), faction, false, true,
                        here.get_abs( destination ), here.get_abs( destination ), nullptr, true ) );
    fixture.run( who, fixture.request( who, "start", []( JsonOut & out ) {
        out.member( "kind", "zone_sort" );
        out.member( "scope", static_cast<int>( zone_scope::static_only ) );
    } ) );
    auto *actor = dynamic_cast<zone_sort_activity_actor *>( who.mind().activity.actor.get() );
    REQUIRE( actor );
    actor->stage_init( who.mind().activity, who );
    REQUIRE( actor->stage_think( who.mind().activity, who ) );
    if( cart ) {
        who.set_moves( 1 );
        actor->stage_do( who.mind().activity, who );
        REQUIRE( original );
        REQUIRE( activity_helpers::activity_item_owned_by( *original, who ) );
        save_reload_activity( who );
    }
    itype &type = *const_cast<itype *>( item::find_type( itype_id( "rock" ) ) );
    const restore_on_out_of_scope restore_drop( type.drop_action );
    type.drop_action = use_function( "sorting_activity_replacement", []( Character * actor, item *,
    const tripoint_bub_ms & ) -> std::optional<int> {
        actor->set_value( "sorting_drop_seen", "yes" );
        actor->cancel_activity();
        if( actor->get_value( "sorting_drop_restart" ).str() == "yes" )
        {
            actor->assign_activity( zone_sort_activity_actor( zone_scope::static_only ) );
        } else
        {
            actor->assign_activity( player_activity( activity_id( "ACT_WAIT" ), 100 ) );
        }
        return actor->get_value( "sorting_drop_consumed" ).str() == "yes" ?
        std::make_optional( 1 ) : std::nullopt;
    } );
    const int host_moves = host.get_moves();
    who.set_moves( 1000 );
    REQUIRE( who.mind().activity.actor );
    who.mind().activity.actor->do_turn( who.mind().activity, who );
    CHECK( who.get_value( "sorting_drop_seen" ).str() == "yes" );
    CHECK( who.mind().activity.id() == activity_id( restart_sorting ? "ACT_MOVE_LOOT" : "ACT_WAIT" ) );
    CHECK( who.get_moves() < 1000 );
    CHECK( host.get_moves() == host_moves );
    CHECK_FALSE( original );
    CHECK( here.i_at( source ).empty() );
    if( cart ) {
        REQUIRE( here.veh_at( source ).cargo() );
        CHECK( here.veh_at( source ).cargo()->items().empty() );
    }
    CHECK( here.i_at( destination ).size() == ( consumed ? 0 : 1 ) );
    if( !consumed ) {
        CHECK_FALSE( here.i_at( destination ).begin()->has_var( "activity_var" ) );
    }
}


TEST_CASE( "sorting_auto_wield_commits_its_source_before_acquisition_events",
           "[mp_inventory_activity][zone_sort_owned][wield]" )
{
    reload_fixture fixture;
    npc &who = fixture.remote();
    bind_feedback_player( who, 'a', 701 );
    map &here = get_map();
    get_avatar().setpos( here, tripoint_bub_ms( 90, 90, 0 ) );
    zone_manager &zones = get_zone_manager();
    zones.clear();
    const on_out_of_scope cleanup( [&]() {
        zones.clear();
    } );
    const bool replace_weapon = GENERATE( false, true );
    const auto source = who.pos_bub() + tripoint::east;
    const auto destination = who.pos_bub() + tripoint( 5, 0, 0 );
    here.add_item( source, item( itype_id( "rock" ) ) );
    REQUIRE_FALSE( who.has_weapon() );
    const auto faction = who.get_faction_id();
    REQUIRE( zones.add( "Input", zone_type_id( "LOOT_UNSORTED" ), faction, false, true,
                        here.get_abs( source ), here.get_abs( source ), nullptr, true ) );
    REQUIRE( zones.add( "Output", zone_type_id( "LOOT_DEFAULT" ), faction, false, true,
                        here.get_abs( destination ), here.get_abs( destination ), nullptr, true ) );
    fixture.run( who, fixture.request( who, "start", []( JsonOut & out ) {
        out.member( "kind", "zone_sort" );
        out.member( "scope", static_cast<int>( zone_scope::static_only ) );
    } ) );
    class replace_on_wield : public event_subscriber
    {
        public:
            using event_subscriber::notify;

            Character &who;
            tripoint_bub_ms source;
            bool replace_weapon;
            bool fired = false;
            replace_on_wield( Character &who, tripoint_bub_ms source, bool replace_weapon ) :
                who( who ), source( source ), replace_weapon( replace_weapon ) {
                get_event_bus().subscribe( this );
            }
            void notify( const cata::event &event ) override {
                if( fired || event.type() != event_type::character_wields_item ||
                    event.get<character_id>( "character" ) != who.getID() ) {
                    return;
                }
                fired = true;
                CHECK( get_map().i_at( source ).empty() );
                who.cancel_activity();
                who.assign_activity( player_activity( activity_id( "ACT_WAIT" ), 100 ) );
                if( replace_weapon ) {
                    who.set_wielded_item( item( itype_id( "stick" ) ) );
                }
            }
    } events( who, source, replace_weapon );
    who.set_moves( 1000 );
    REQUIRE( who.mind().activity.actor );
    who.mind().activity.actor->do_turn( who.mind().activity, who );
    REQUIRE( events.fired );
    CHECK( who.mind().activity.id() == activity_id( "ACT_WAIT" ) );
    CHECK( here.i_at( source ).empty() );
    CHECK( here.i_at( destination ).empty() );
    const item_location wielded = who.get_wielded_item();
    REQUIRE( wielded );
    CHECK( wielded->typeId() == itype_id( replace_weapon ? "stick" : "rock" ) );
    CHECK_FALSE( wielded->has_var( "activity_var" ) );
}


TEST_CASE( "zone_identity_survives_save_and_does_not_consume_gameplay_rng",
           "[mp_inventory_activity][zone_edit_owned]" )
{
    reload_fixture fixture;
    const auto rng_before = rng_get_engine();
    zone_data zone( "Saved zone", zone_type_id( "LOOT_UNSORTED" ), your_fac, false, true,
                    get_avatar().pos_abs(), get_avatar().pos_abs() );
    REQUIRE( zone_data::valid_identity( zone.get_identity() ) );
    const std::string identity = zone.get_identity();
    std::ostringstream stream;
    JsonOut out( stream );
    zone.serialize( out );
    zone_data restored;
    restored.deserialize( json_loader::from_string( stream.str() ).get_object() );
    CHECK( restored.get_identity() == identity );
    CHECK( restored.make_edit_draft().get_identity() == identity );
    CHECK( rng_get_engine() == rng_before );

    // Old files did not have identities. Loading grants one without changing the layout.
    restored.deserialize( json_loader::from_string(
                              R"({"name":"Legacy","type":"LOOT_UNSORTED","start":[1,2,0],"end":[3,4,0]})" ).get_object() );
    CHECK( zone_data::valid_identity( restored.get_identity() ) );
    CHECK( restored.get_identity() != identity );
    CHECK( restored.get_start_point() == tripoint_abs_ms( 1, 2, 0 ) );
    CHECK( restored.get_end_point() == tripoint_abs_ms( 3, 4, 0 ) );
    CHECK( rng_get_engine() == rng_before );
}


TEST_CASE( "zone_edit_draft_does_not_mutate_world_options_or_cache",
           "[mp_inventory_activity][zone_edit_owned]" )
{
    reload_fixture fixture;
    npc &who = fixture.remote();
    bind_feedback_player( who, 'a', 701 );
    zone_manager &manager = get_zone_manager();
    manager.clear();
    const on_out_of_scope cleanup( [&]() {
        manager.clear();
    } );
    const auto options = make_shared_fast<loot_options>();
    options->set_mark( "rock" );
    const tripoint_abs_ms position = who.pos_abs() + tripoint( 1, 0, 0 );
    zone_data *live = manager.add( "Original", zone_type_id( "LOOT_CUSTOM" ), who.get_faction_id(),
                                   false, true, position, position, options, true, nullptr, false );
    REQUIRE( live );
    const zone_edit_definition original = zone_edit_definition::capture( *live );
    const auto original_points = manager.get_near( zone_type_id( "LOOT_CUSTOM" ), position, 5,
                                 nullptr, who.get_faction_id() );
    {
        zone_edit_session editor( who, manager );
        REQUIRE( editor.finish().empty() );
        const auto drafts = editor.get_zones();
        REQUIRE( drafts.size() == 1 );
        zone_data &draft = drafts.front().get();
        CHECK( draft.get_identity() == live->get_identity() );
        REQUIRE( draft.set_name( manager, "Changed" ) );
        draft.set_enabled( manager, false );
        dynamic_cast<loot_options &>( draft.options() ).set_mark( "stick" );
        draft.set_position( manager, std::make_pair( position + tripoint( 2, 0, 0 ),
                            position + tripoint( 2, 0, 0 ) ) );
        draft.toggle_display( manager );
        const zone_edit_batch batch = editor.finish();
        REQUIRE( batch.changes.size() == 1 );
        REQUIRE( batch.changes.front().before );
        REQUIRE( batch.changes.front().after );
        CHECK( *batch.changes.front().before == original );
        CHECK( batch.changes.front().after->name == "Changed" );
        CHECK( batch.changes.front().after->displayed );
        CHECK( zone_edit_definition::capture( *live ) == original );
    }
    // Cancelling only destroys the draft; no temporary zone file or world rollback is needed.
    CHECK( zone_edit_definition::capture( *live ) == original );
    CHECK( manager.get_near( zone_type_id( "LOOT_CUSTOM" ), position, 5,
                             nullptr, who.get_faction_id() ) == original_points );
    CHECK( dynamic_cast<const loot_options &>( live->options() ).get_mark() == "rock" );
}


TEST_CASE( "zone_edit_session_keeps_owners_and_originals_for_combined_submit",
           "[mp_inventory_activity][zone_edit_owned]" )
{
    reload_fixture fixture;
    npc &first = fixture.remote();
    npc &second = fixture.remote();
    bind_feedback_player( first, 'a', 701 );
    bind_feedback_player( second, 'b', 702 );
    zone_manager &manager = get_zone_manager();
    manager.clear();
    const on_out_of_scope cleanup( [&]() {
        manager.clear();
    } );
    const zone_type_id type( "LOOT_UNSORTED" );
    const faction_id fac = first.get_faction_id();
    const tripoint_rel_ms offset( 1, 0, 0 );
    REQUIRE( manager.add( "First", type, fac, false, true, offset, offset, nullptr, first.getID() ) );
    REQUIRE( manager.add( "Second", type, fac, false, true, offset, offset, nullptr, second.getID() ) );
    const tripoint_abs_ms position = first.pos_abs();
    REQUIRE( manager.add( "Shared", type, fac, false, true, position, position,
                          nullptr, true, nullptr, false ) );
    zone_edit_session editor( first, manager );
    auto drafts = editor.get_zones();
    REQUIRE( drafts.size() == 2 );
    CHECK( drafts.front().get().get_name() == "First" );
    const std::string first_id = drafts.front().get().get_identity();
    const std::string shared_id = drafts.back().get().get_identity();
    REQUIRE( editor.swap( drafts.front(), drafts.back() ) );
    REQUIRE( drafts.front().get().set_name( manager, "Renamed shared" ) );
    const zone_edit_batch reordered = editor.finish();
    CHECK( reordered.expected_order == std::vector<std::string> { first_id, shared_id } );
    CHECK( reordered.order == std::vector<std::string> { shared_id, first_id } );
    REQUIRE( reordered.changes.size() == 1 );
    REQUIRE( reordered.changes.front().before );
    CHECK( reordered.changes.front().before->name == "Shared" );

    // A second editor cannot replace the expected state captured by the first editor.
    for( zone_data &live : manager.get_zones( fac ) ) {
        if( live.get_identity() == shared_id ) {
            REQUIRE( live.set_name( manager, "Another player's edit" ) );
        }
    }
    CHECK( editor.finish().changes.front().before->name == "Shared" );
    REQUIRE( editor.remove( drafts.back() ) );
    zone_data added( "New personal", type, fac, false, true, offset, offset );
    zone_data &new_draft = editor.add( added );
    CHECK( new_draft.get_identity() != added.get_identity() );
    CHECK( new_draft.get_personal_owner() == first.getID() );
    const zone_edit_batch batch = editor.finish();
    REQUIRE( batch.changes.size() == 3 );
    std::ostringstream stream;
    JsonOut out( stream );
    batch.serialize( out );
    zone_edit_batch decoded;
    decoded.deserialize( json_loader::from_string( stream.str() ).get_object() );
    CHECK( decoded.expected_order == batch.expected_order );
    CHECK( decoded.order == batch.order );
    REQUIRE( decoded.changes.size() == batch.changes.size() );
    for( size_t i = 0; i < batch.changes.size(); ++i ) {
        CHECK( decoded.changes[i].identity == batch.changes[i].identity );
        CHECK( decoded.changes[i].before == batch.changes[i].before );
        CHECK( decoded.changes[i].after == batch.changes[i].after );
    }
    CHECK( manager.size() == 3 );
}


TEST_CASE( "detached_vehicle_zone_can_be_edited_without_a_live_vehicle_handle",
           "[mp_inventory_activity][zone_edit_owned]" )
{
    reload_fixture fixture;
    zone_data original( "Vehicle", zone_type_id( "LOOT_UNSORTED" ), your_fac, false, true,
                        get_avatar().pos_abs(), get_avatar().pos_abs() );
    original.set_is_vehicle( true );
    zone_data draft = original.make_edit_draft();
    zone_manager &manager = get_zone_manager();
    CHECK( draft.set_name( manager, "Edited vehicle" ) );
    draft.set_enabled( manager, false );
    CHECK( original.get_enabled() );
    CHECK( original.get_name() == "Vehicle" );
    CHECK( draft.get_identity() == original.get_identity() );
}


TEST_CASE( "zone_edit_authority_applies_a_combined_draft_and_preserves_other_owners",
           "[mp_inventory_activity][zone_edit_owned]" )
{
    reload_fixture fixture;
    npc &who = fixture.remote();
    npc &other = fixture.remote();
    bind_feedback_player( who, 'a', 701 );
    bind_feedback_player( other, 'b', 702 );
    zone_manager &manager = get_zone_manager();
    manager.clear();
    const on_out_of_scope cleanup( [&]() {
        manager.clear();
    } );
    const zone_type_id type( "LOOT_UNSORTED" );
    const tripoint_rel_ms offset( 1, 0, 0 );
    const faction_id fac = who.get_faction_id();
    REQUIRE( manager.add( "Mine", type, fac, false, true, offset, offset, nullptr, who.getID() ) );
    const std::string owned_id = manager.get_zones( fac ).back().get().get_identity();
    REQUIRE( manager.add( "Theirs", type, fac, false, true, offset, offset, nullptr, other.getID() ) );
    const std::string other_id = manager.get_zones( fac ).back().get().get_identity();
    REQUIRE( manager.add( "Shared", type, fac, false, true, who.pos_abs(), who.pos_abs(),
                          nullptr, true, nullptr, false ) );
    const std::string shared_id = manager.get_zones( fac ).back().get().get_identity();
    zone_edit_session editor( who, manager );
    auto drafts = editor.get_zones();
    REQUIRE( drafts.size() == 2 );
    REQUIRE( drafts.front().get().set_name( manager, "Renamed mine" ) );
    REQUIRE( editor.remove( drafts.back() ) );
    zone_data layout( "New shared", type, fac, false, true,
                      who.pos_abs() + tripoint( 2, 0, 0 ), who.pos_abs() + tripoint( 2, 0, 0 ) );
    const std::string creation_token = editor.add( layout ).get_identity();
    drafts = editor.get_zones();
    REQUIRE( editor.swap( drafts.front(), drafts.back() ) );
    const auto rng_before = rng_get_engine();
    const zone_edit_batch batch = editor.finish();
    REQUIRE( zone_edit_session::apply( who, manager, batch ) );
    CHECK( rng_get_engine() == rng_before );
    auto live = manager.get_zones( fac );
    REQUIRE( live.size() == 3 );
    CHECK( live[0].get().get_name() == "New shared" );
    CHECK( live[0].get().get_identity() != creation_token );
    CHECK( live[1].get().get_identity() == other_id );
    CHECK( live[1].get().get_name() == "Theirs" );
    CHECK( live[2].get().get_identity() == owned_id );
    CHECK( live[2].get().get_name() == "Renamed mine" );
    CHECK( live[2].get().get_personal_owner() == who.getID() );
    CHECK( std::none_of( live.begin(), live.end(), [&]( const zone_manager::ref_zone_data & entry ) {
        return entry.get().get_identity() == shared_id;
    } ) );
    CHECK_FALSE( zone_edit_session::apply( who, manager, batch ) );
    CHECK( manager.size() == 3 );
}


TEST_CASE( "zone_edit_rejects_conflicts_and_invalid_choices_before_any_mutation",
           "[mp_inventory_activity][zone_edit_owned]" )
{
    reload_fixture fixture;
    npc &who = fixture.remote();
    npc &other = fixture.remote();
    bind_feedback_player( who, 'a', 701 );
    bind_feedback_player( other, 'b', 702 );
    zone_manager &manager = get_zone_manager();
    manager.clear();
    const on_out_of_scope cleanup( [&]() {
        manager.clear();
    } );
    const zone_type_id type( "LOOT_UNSORTED" );
    const faction_id fac = who.get_faction_id();
    const tripoint_rel_ms offset( 1, 0, 0 );
    REQUIRE( manager.add( "Mine", type, fac, false, true, offset, offset, nullptr, who.getID() ) );
    REQUIRE( manager.add( "Shared", type, fac, false, true, who.pos_abs(), who.pos_abs(),
                          nullptr, true, nullptr, false ) );
    REQUIRE( manager.add( "Theirs", type, fac, false, true, offset, offset, nullptr, other.getID() ) );
    zone_edit_session editor( who, manager );
    auto drafts = editor.get_zones();
    REQUIRE( drafts.size() == 2 );
    REQUIRE( drafts.front().get().set_name( manager, "First valid edit" ) );
    REQUIRE( drafts.back().get().set_name( manager, "Second edit" ) );
    zone_edit_batch batch = editor.finish();
    REQUIRE( batch.changes.size() == 2 );
    auto live = manager.get_zones( fac );
    SECTION( "stale shared zone" ) {
        REQUIRE( live[1].get().set_name( manager, "Concurrent edit" ) );
    }
    SECTION( "foreign personal zone even in local debug mode" ) {
        batch.changes.back().identity = live[2].get().get_identity();
        batch.changes.back().before = zone_edit_definition::capture( live[2] );
        batch.changes.back().after = batch.changes.back().before;
        batch.changes.back().after->name = "Stolen";
        restore_on_out_of_scope restore_debug( debug_mode );
        debug_mode = true;
        CHECK_FALSE( zone_edit_session::apply( who, manager, batch ) );
        CHECK( live.front().get().get_name() == "Mine" );
        return;
    }
    SECTION( "overflowing geometry" ) {
        batch.changes.back().after->start.x = std::numeric_limits<int>::min();
        batch.changes.back().after->end.x = std::numeric_limits<int>::max();
    }
    SECTION( "invalid native option blob" ) {
        batch.changes.back().after->options = R"({"personal_owner":1234})";
    }
    SECTION( "forged faction" ) {
        batch.faction = faction_id( "hells_raiders" );
    }
    SECTION( "duplicate identity" ) {
        batch.changes.back().identity = batch.changes.front().identity;
    }
    SECTION( "foreign zone inserted into order" ) {
        batch.order.push_back( live[2].get().get_identity() );
    }
    CHECK_FALSE( zone_edit_session::apply( who, manager, batch ) );
    CHECK( live.front().get().get_name() == "Mine" );
    CHECK( live.back().get().get_name() == "Theirs" );
    CHECK( manager.size() == 3 );
}


TEST_CASE( "zone_editor_projection_and_request_replay_keep_world_authority",
           "[mp_inventory_activity][zone_edit_owned]" )
{
    reload_fixture fixture;
    npc &who = fixture.remote();
    npc &other = fixture.remote();
    bind_feedback_player( who, 'a', 701 );
    bind_feedback_player( other, 'b', 702 );
    zone_manager &manager = get_zone_manager();
    manager.clear();
    const on_out_of_scope cleanup( [&]() {
        manager.clear();
    } );
    const zone_type_id type( "LOOT_UNSORTED" );
    const faction_id fac = who.get_faction_id();
    const tripoint_rel_ms offset( 1, 0, 0 );
    REQUIRE( manager.add( "Mine", type, fac, false, true, offset, offset, nullptr, who.getID() ) );
    REQUIRE( manager.add( "Theirs", type, fac, false, true, offset, offset, nullptr, other.getID() ) );
    const std::string query = fixture.request( who, "start", []( JsonOut & out ) {
        out.member( "kind", "zone_query" );
    } );
    const auto rng_before = rng_get_engine();
    const JsonObject response = json_loader::from_string( fixture.run( who, query ) ).get_object();
    response.allow_omitted_members();
    REQUIRE( response.has_object( "zone_editor" ) );
    auto editor = zone_edit_session::read_view( who, response.get_object( "zone_editor" ) );
    REQUIRE( editor );
    REQUIRE( editor->get_zones().size() == 1 );
    CHECK( editor->finish().empty() );
    REQUIRE( editor->get_zones().front().get().set_name( manager, "Edited from server view" ) );
    CHECK( manager.get_zones( fac ).front().get().get_name() == "Mine" );
    CHECK( rng_get_engine() == rng_before );
    const std::string edit = fixture.request( who, "start", [&]( JsonOut & out ) {
        out.member( "kind", "zone_edit" );
        out.member( "zones", editor->finish() );
    } );
    fixture.run( who, edit );
    CHECK( manager.get_zones( fac ).front().get().get_name() == "Edited from server view" );
    CHECK( fixture.reload.refresh_observers );
    REQUIRE( manager.get_zones( fac ).front().get().set_name( manager, "After request" ) );
    fixture.run( who, edit );
    CHECK_FALSE( fixture.reload.refresh_observers );
    CHECK( manager.get_zones( fac ).front().get().get_name() == "After request" );
    CHECK( manager.get_zones( fac ).back().get().get_personal_owner() == other.getID() );
    CHECK( rng_get_engine() == rng_before );
}


TEST_CASE( "vehicle_zone_edits_resolve_exact_cargo_and_do_not_replay_creation",
           "[mp_inventory_activity][zone_edit_owned]" )
{
    vehicle_control_fixture fixture;
    npc &who = fixture.remote();
    bind_feedback_player( who, 'a', 701 );
    map &here = get_map();
    vehicle &car = owned_test_vehicle( who, tripoint_bub_ms( 60, 60, 0 ) );
    zone_manager &manager = get_zone_manager();
    manager.clear();
    const on_out_of_scope cleanup( [&]() {
        manager.clear();
    } );
    int cargo_index = -1;
    for( const vpart_reference &part : car.get_avail_parts( "CARGO" ) ) {
        cargo_index = part.part_index();
        break;
    }
    REQUIRE( cargo_index >= 0 );
    const int64_t part_id = car.part( cargo_index ).get_base().uid().get_value();
    const tripoint_abs_ms location = car.abs_part_pos( cargo_index );
    zone_data layout( "Cargo", zone_type_id( "LOOT_UNSORTED" ), who.get_faction_id(), false, true,
                      location, location );
    zone_edit_session creator( who, manager );
    creator.add( layout, car.uid().get_value(), part_id );
    const std::string create = fixture.request( who, "start", [&]( JsonOut & out ) {
        out.member( "kind", "zone_edit" );
        out.member( "zones", creator.finish() );
    } );
    fixture.run( who, create );
    REQUIRE( car.loot_zones.size() == 1 );
    CHECK( manager.size() == 0 );
    fixture.run( who, create );
    CHECK( car.loot_zones.size() == 1 );
    zone_edit_session editor( who, manager );
    auto drafts = editor.get_zones();
    REQUIRE( drafts.size() == 1 );
    REQUIRE( drafts.front().get().set_name( manager, "Renamed cargo" ) );
    const zone_edit_batch batch = editor.finish();
    REQUIRE( batch.changes.front().before );
    CHECK( batch.changes.front().before->vehicle == car.uid().get_value() );
    CHECK( batch.changes.front().before->part == part_id );
    SECTION( "exact cargo accepted" ) {
        REQUIRE( zone_edit_session::apply( who, manager, batch ) );
        REQUIRE( car.loot_zones.size() == 1 );
        CHECK( car.loot_zones.begin()->second.get_name() == "Renamed cargo" );
    }
    SECTION( "same-position replacement rejected" ) {
        const vpart_id part_type = car.part( cargo_index ).info().id;
        const point_rel_ms mount = car.part( cargo_index ).mount;
        ccb::domains::vehicles::topology::remove_part( car,  car.part( cargo_index ) );
        const int replacement = ccb::domains::vehicles::topology::install_part( car,  here, mount,
                                part_type );
        REQUIRE( replacement >= 0 );
        REQUIRE( car.part( replacement ).get_base().uid().get_value() != part_id );
        CHECK_FALSE( zone_edit_session::apply( who, manager, batch ) );
        for( const auto &zone : car.loot_zones ) {
            CHECK( zone.second.get_name() != "Renamed cargo" );
        }
    }
    SECTION( "owner changed" ) {
        car.set_owner( faction_id( "no_faction" ) );
        CHECK_FALSE( zone_edit_session::apply( who, manager, batch ) );
        CHECK( car.loot_zones.begin()->second.get_name() == "Cargo" );
    }
}


TEST_CASE( "zone_work_scan_cache_belongs_to_one_job_and_observes_zone_edits",
           "[mp_inventory_activity][zone_work_owned]" )
{
    reload_fixture fixture;
    npc &who = fixture.remote();
    bind_feedback_player( who, 'a', 701 );
    zone_manager &manager = get_zone_manager();
    manager.clear();
    const on_out_of_scope cleanup( [&]() {
        manager.clear();
    } );
    const auto position = who.pos_abs();
    REQUIRE( manager.add( "Work", zone_type_id( "MOPPING" ), who.get_faction_id(), false, true,
                          position, position, nullptr, true, nullptr, false ) );
    const auto scan = [&]() {
        auto *actor = dynamic_cast<counted_zone_scan *>( who.mind().activity.actor.get() );
        REQUIRE( actor );
        who.set_moves( 100 );
        actor->simulate_turn( who.mind().activity, who, false );
    };
    counted_zone_scan first;
    who.mind().activity = player_activity( first );
    scan();
    CHECK( *first.scans == 1 );
    player_activity continuation = who.mind().activity;
    who.mind().activity = continuation;
    scan();
    CHECK( *first.scans == 1 );

    // Same operator, activity type and position, but a separate work order.
    counted_zone_scan second;
    who.mind().activity = player_activity( second );
    scan();
    CHECK( *second.scans == 1 );
    auto zones = manager.get_zones( who.get_faction_id() );
    REQUIRE( zones.size() == 1 );
    zones.front().get().set_enabled( manager, false );
    scan();
    CHECK( *second.scans == 2 );
    CHECK( *first.scans == 1 );
    zones.front().get().set_enabled( manager, true );
    scan();
    CHECK( *second.scans == 3 );
}


TEST_CASE( "zone_fetch_preserves_parent_origin_and_runtime_requirements_across_save",
           "[mp_inventory_activity][zone_work_owned]" )
{
    reload_fixture fixture;
    map &here = get_map();
    npc &who = fixture.remote();
    bind_feedback_player( who, 'a', 701 );
    zone_manager &manager = get_zone_manager();
    manager.clear();
    const on_out_of_scope cleanup( [&]() {
        manager.clear();
    } );
    const tripoint_abs_ms origin = who.pos_abs();
    const tripoint_rel_ms offset( 10, 0, 0 );
    const tripoint_abs_ms source = origin + offset;
    const tripoint_abs_ms destination = origin + tripoint( 0, 1, 0 );
    REQUIRE( manager.add( "Materials", zone_type_id( "LOOT_DEFAULT" ), who.get_faction_id(),
                          false, true, offset, offset, nullptr, who.getID() ) );
    here.add_item_or_charges( here.get_bub( source ), item( itype_id( "rock" ) ) );
    who.assign_activity( multi_build_construction_activity_actor() );
    who.mind().activity.set_execution( activity_execution::authoritative );
    save_reload_activity( who );
    who.setpos( here, here.get_bub( origin + tripoint( 0, 2, 0 ) ) );
    const requirement_data requirements( {}, {}, { { item_comp( itype_id( "rock" ), 1 ) } } );
    const requirement_id requirement = multi_activity_actor::hash_and_cache_requirement_data(
                                           requirements );
    who.assign_activity( fetch_required_activity_actor( requirement, do_activity_reason::NO_COMPONENTS,
                         destination, origin ) );
    REQUIRE( who.mind().backlog.size() == 1 );
    REQUIRE( who.mind().backlog.front().id() == activity_id( "ACT_MULTIPLE_CONSTRUCTION" ) );
    CHECK( active_zone_query( who ).origin == origin );
    save_reload_activity( who );
    auto *actor = dynamic_cast<fetch_required_activity_actor *>( who.mind().activity.actor.get() );
    REQUIRE( actor );
    CHECK( actor->query_for( who ).origin == origin );
    CHECK( actor->multi_activity_locations( who ) == std::unordered_set<tripoint_abs_ms> { source } );
    // Travel and a global recache must not move the personal material source.
    who.setpos( here, here.get_bub( source + tripoint( -1, 0, 0 ) ) );
    manager.cache_data();
    REQUIRE( actor->fetch_activity( who, here.get_bub( source ),
                                    activity_id( "ACT_FETCH_REQUIRED" ) ) );
    CHECK( here.i_at( here.get_bub( source ) ).empty() );
    REQUIRE( here.i_at( here.get_bub( destination ) ).size() == 1 );
    CHECK( here.i_at( here.get_bub( destination ) ).begin()->typeId() == itype_id( "rock" ) );
    CHECK( who.job.fetch_history.empty() );

    // Old actor payloads lacked requirements. The parent can recompute them.
    JsonValue legacy = json_loader::from_string( "{}" );
    auto old_actor = fetch_required_activity_actor::deserialize( legacy );
    const auto *old_fetch = dynamic_cast<fetch_required_activity_actor *>( old_actor.get() );
    REQUIRE( old_fetch );
    CHECK_FALSE( old_fetch->fetch_activity_valid( who ) );
}


TEST_CASE( "zone_action_query_and_dispatch_use_the_actual_owner_and_do_not_replay",
           "[mp_inventory_activity][zone_work_owned]" )
{
    reload_fixture fixture;
    npc &who = fixture.remote();
    npc &other = fixture.remote();
    bind_feedback_player( who, 'a', 701 );
    bind_feedback_player( other, 'b', 702 );
    zone_manager &manager = get_zone_manager();
    manager.clear();
    const on_out_of_scope cleanup( [&]() {
        manager.clear();
    } );
    const tripoint_rel_ms offset( 1, 0, 0 );
    const zone_type_id type( "MOPPING" );
    REQUIRE( manager.add( "Other", type, who.get_faction_id(), false, true,
                          offset, offset, nullptr, other.getID() ) );
    CHECK_FALSE( start_owned_zone_work( who, "mop" ) );
    REQUIRE( manager.add( "Mine", type, who.get_faction_id(), false, true,
                          offset, offset, nullptr, who.getID() ) );
    const int host_moves = get_avatar().get_moves();
    const auto query = fixture.request( who, "start", []( JsonOut & out ) {
        out.member( "kind", "zone_query" );
        out.member( "zone_actions", true );
    } );
    const JsonObject response = json_loader::from_string( fixture.run( who, query ) ).get_object();
    response.allow_omitted_members();
    REQUIRE( response.get_bool( "zone_actions" ) );
    auto menu = zone_edit_session::read_view( who, response.get_object( "zone_editor" ) );
    REQUIRE( menu );
    REQUIRE( menu->get_zones().size() == 1 );
    CHECK( menu->has_near( type, who.pos_abs(), MAX_VIEW_DISTANCE ) );
    CHECK_FALSE( who.mind().activity );
    CHECK_FALSE( start_owned_zone_work( who, "unknown action" ) );
    const auto request = fixture.request( who, "start", []( JsonOut & out ) {
        out.member( "kind", "zone_work" );
        out.member( "zone_action", "mop" );
    } );
    fixture.run( who, request );
    REQUIRE( who.mind().activity.id() == activity_id( "ACT_MULTIPLE_MOP" ) );
    const auto identity = who.mind().activity.identity_generation();
    fixture.run( who, request );
    CHECK( who.mind().activity.identity_generation() == identity );
    CHECK( who.mind().activity.execution() == activity_execution::authoritative );
    CHECK_FALSE( other.mind().activity );
    CHECK_FALSE( get_avatar().mind().activity );
    CHECK( get_avatar().get_moves() == host_moves );
}


TEST_CASE( "zone_unload_rechecks_owner_and_zone_after_planning",
           "[mp_inventory_activity][zone_work_owned]" )
{
    reload_fixture fixture;
    map &here = get_map();
    npc &who = fixture.remote();
    npc &other = fixture.remote();
    bind_feedback_player( who, 'a', 701 );
    bind_feedback_player( other, 'b', 702 );
    zone_manager &manager = get_zone_manager();
    manager.clear();
    const on_out_of_scope cleanup( [&]() {
        manager.clear();
    } );
    auto options = make_shared_fast<unload_options>();
    options->deserialize( json_loader::from_string(
                              R"({"mark":"","mods":false,"molle":false,"sparse_only":false,"sparse_threshold":20,"always_unload":true})" ).get_object() );
    const tripoint_rel_ms mine( 1, 0, 0 );
    const tripoint_rel_ms theirs( 0, 1, 0 );
    const auto origin = who.pos_abs();
    const zone_type_id type( "UNLOAD_ALL" );
    REQUIRE( manager.add( "Mine", type, who.get_faction_id(), false, true,
                          mine, mine, options, who.getID() ) );
    REQUIRE( manager.add( "Other", type, who.get_faction_id(), false, true,
                          theirs, theirs, options, other.getID() ) );
    item bag( itype_id( "backpack" ) );
    REQUIRE( bag.put_in( item( itype_id( "rock" ) ), pocket_type::CONTAINER ).success() );
    const item_location owned = here.add_item_or_charges_ret_loc( here.get_bub( origin + mine ), bag );
    const item_location foreign = here.add_item_or_charges_ret_loc( here.get_bub( origin + theirs ),
                                  bag );
    REQUIRE( owned );
    REQUIRE( foreign );
    REQUIRE( start_owned_zone_work( who, "unload" ) );
    save_reload_activity( who );
    auto *actor = dynamic_cast<unload_loot_activity_actor *>( who.mind().activity.actor.get() );
    REQUIRE( actor );
    actor->stage_init( who.mind().activity, who );
    REQUIRE( actor->stage_think( who.mind().activity, who ) );
    bool enabled = true;
    SECTION( "unloads only the operator personal zone" ) {}
    SECTION( "disabled between planning and execution" ) {
        manager.get_zones( who.get_faction_id() ).front().get().set_enabled( manager, false );
        enabled = false;
    }
    actor->stage_do( who.mind().activity, who );
    CHECK( owned->all_items_top( pocket_type::CONTAINER ).empty() == enabled );
    CHECK( foreign->all_items_top( pocket_type::CONTAINER ).size() == 1 );
}


TEST_CASE( "local_zone_construction_completion_resumes_the_original_work_order",
           "[mp_inventory_activity][zone_work_owned][construction_owned]" )
{
    reload_fixture fixture;
    avatar &who = get_avatar();
    map &here = get_map();
    who.setpos( here, tripoint_bub_ms( 60, 60, 0 ) );
    const auto origin = who.pos_abs();
    who.assign_activity( multi_build_construction_activity_actor() );
    who.setpos( here, tripoint_bub_ms( 61, 60, 0 ) );
    const tripoint_bub_ms target( 61, 61, 0 );
    here.ter_set( target, ter_str_id( "t_dirt" ) );
    partial_con site;
    site.id = construction_str_id( "constr_wall_half" ).id();
    ccb::domains::maps::partial_con_set( here,  target, site );
    who.assign_activity( build_construction_activity_actor( here.get_abs( target ) ) );
    REQUIRE( who.mind().backlog.size() == 1 );
    auto *building = dynamic_cast<build_construction_activity_actor *>
                     ( who.mind().activity.actor.get() );
    REQUIRE( building );
    building->complete_construction( who.mind().activity, who );
    CHECK_FALSE( ccb::domains::maps::partial_con_at( here,  target ) );
    CHECK( here.ter( target ) == ter_str_id( "t_wall_half" ) );
    // This is the same resume performed by player_activity after completion.
    ccb::domains::character::resume_backlog_activity( who );
    const auto *parent = dynamic_cast<const multi_build_construction_activity_actor *>(
                             who.mind().activity.actor.get() );
    REQUIRE( parent );
    CHECK( parent->query_for( who ).origin == origin );
    CHECK( who.mind().backlog.empty() );
}


TEST_CASE( "vehicle_work_keeps_exact_vehicle_and_part_identity_across_save_and_removal",
           "[mp_inventory_activity][zone_work_owned][vehicle]" )
{
    vehicle_control_fixture fixture;
    map &here = get_map();
    npc &who = fixture.remote();
    bind_feedback_player( who, 'a', 701 );
    const auto position = who.pos_bub() + tripoint::south;
    const vpart_id tank_type( "tank_test" );
    const auto create_vehicle = [&]() {
        vehicle *result = here.add_vehicle( vproto_id( "none" ), position, 0_degrees, 0,
                                            veh_spawn_status::UNDAMAGED );
        REQUIRE( result );
        result->set_owner( who.get_faction_id() );
        REQUIRE( ccb::domains::vehicles::topology::install_part( *( result ),  here, point_rel_ms::zero,
                 vpart_id( "frame" ) ) >= 0 );
        REQUIRE( ccb::domains::vehicles::topology::install_part( *( result ),  here, point_rel_ms( 1, 0 ),
                 vpart_id( "frame" ) ) >= 0 );
        REQUIRE( ccb::domains::vehicles::topology::install_part( *( result ),  here, point_rel_ms::zero,
                 tank_type ) >= 0 );
        REQUIRE( ccb::domains::vehicles::topology::install_part( *( result ),  here, point_rel_ms( 1, 0 ),
                 tank_type ) >= 0 );
        result->refresh();
        ccb::domains::maps::add_vehicle_to_cache( here,  result );
        return result;
    };
    vehicle *target = create_vehicle();
    const int original_index = target->part_count() - 1;
    const int64_t original_part = target->part( original_index ).get_base().uid().get_value();
    item fuel( itype_id( "gasoline" ), calendar::turn, 100 );
    item container( itype_id( "test_watertight_open_sealed_container_1L" ) );
    REQUIRE( ccb::domains::items::fill_with( container,  fuel, 100 ) == 100 );
    const item_location source = here.add_item_or_charges_ret_loc( who.pos_bub(), container );
    who.assign_activity( vehicle_activity_actor( VEHICLE_REFILL, 1_seconds, target,
                         target->abs_part_pos( original_index ), tripoint_rel_ms::zero, original_index,
                         tank_type, source ) );
    who.mind().activity.set_execution( activity_execution::authoritative );
    save_reload_activity( who );
    bool should_refill = false;
    SECTION( "earlier_part_removed_and_indexes_compacted" ) {
        ccb::domains::vehicles::topology::remove_part( *( target ),  target->part( original_index - 1 ) );
        ccb::domains::vehicles::topology::part_removal_cleanup( *( target ),  here );
        should_refill = true;
    }
    SECTION( "selected_part_replaced_with_same_type" ) {
        ccb::domains::vehicles::topology::remove_part( *( target ),  target->part( original_index ) );
        ccb::domains::vehicles::topology::part_removal_cleanup( *( target ),  here );
        REQUIRE( ccb::domains::vehicles::topology::install_part( *( target ),  here, point_rel_ms( 1, 0 ),
                 tank_type ) >= 0 );
        target->refresh();
        ccb::domains::maps::add_vehicle_to_cache( here,  target );
    }
    SECTION( "vehicle_replaced_at_same_position" ) {
        here.destroy_vehicle( target );
        target = create_vehicle();
    }
    auto *work = dynamic_cast<vehicle_activity_actor *>( who.mind().activity.actor.get() );
    REQUIRE( work );
    const auto selected = work->target_part_index( *target );
    CHECK( selected.has_value() == should_refill );
    if( selected ) {
        CHECK( *selected != original_index );
        CHECK( target->part( *selected ).get_base().uid().get_value() == original_part );
    }
    work->complete_vehicle( who.mind().activity, who );
    int stored_fuel = 0;
    for( const vpart_reference &part : target->get_all_parts() ) {
        if( part.part().info().id == tank_type ) {
            stored_fuel += part.part().ammo_remaining();
        }
    }
    CHECK( stored_fuel == ( should_refill ? 100 : 0 ) );
    REQUIRE( source );
    if( should_refill ) {
        CHECK( source->empty() );
    } else {
        CHECK_FALSE( who.mind().activity );
        CHECK( source->only_item().charges == 100 );
    }
}


TEST_CASE( "vehicle_work_saved_operator_cannot_be_reassigned_to_another_player",
           "[mp_inventory_activity][zone_work_owned][vehicle]" )
{
    vehicle_control_fixture fixture;
    npc &who = fixture.remote();
    npc &other = fixture.remote();
    bind_feedback_player( who, 'a', 701 );
    bind_feedback_player( other, 'b', 702 );
    vehicle &target = owned_test_vehicle( who, tripoint_bub_ms( 60, 60, 0 ) );
    const int index = 0;
    who.assign_activity( vehicle_activity_actor( VEHICLE_REPAIR, 1_seconds, &target,
                         target.abs_part_pos( index ), tripoint_rel_ms::zero, index,
                         target.part( index ).info().id ) );
    who.mind().activity.set_execution( activity_execution::authoritative );
    save_reload_activity( who );
    player_activity stolen = who.mind().activity;
    other.assign_activity( stolen );
    CHECK_FALSE( other.mind().activity );
    CHECK( who.mind().activity.id() == activity_id( "ACT_VEHICLE" ) );
}


TEST_CASE( "batch_butchery_skips_a_disappeared_corpse_before_initializing_it",
           "[mp_inventory_activity][zone_work_owned][butchery]" )
{
    reload_fixture fixture;
    npc &who = fixture.remote();
    bind_feedback_player( who, 'a', 701 );
    map &here = get_map();
    item_location remaining = here.add_item_or_charges_ret_loc( who.pos_bub(),
                              item::make_corpse( mtype_id( "mon_zombie" ), calendar::turn ) );
    item_location vanished = here.add_item_or_charges_ret_loc( who.pos_bub() + tripoint::east,
                             item::make_corpse( mtype_id( "mon_zombie" ), calendar::turn ) );
    butchery_data continuing( remaining, butcher_type::QUICK );
    continuing.progress = 1_seconds;
    continuing.time_to_butcher = 10_seconds;
    std::vector<butchery_data> corpses{ continuing, butchery_data( vanished, butcher_type::QUICK ) };
    who.assign_activity( butchery_activity_actor( corpses ) );
    who.mind().activity.set_execution( activity_execution::authoritative );
    vanished.remove_item();
    auto *actor = dynamic_cast<butchery_activity_actor *>( who.mind().activity.actor.get() );
    REQUIRE( actor );
    actor->do_turn( who.mind().activity, who );
    REQUIRE( who.mind().activity );
    CHECK( who.mind().activity.moves_left == 1 );
    actor->do_turn( who.mind().activity, who );
    CHECK( who.mind().activity.moves_left == to_moves<int>( 8_seconds ) );
    CHECK( remaining );
    CHECK_FALSE( get_avatar().mind().activity );
}


TEST_CASE( "zone_item_claims_distinguish_same_named_players_and_survive_renaming",
           "[mp_inventory_activity][zone_work_owned]" )
{
    reload_fixture fixture;
    npc &first = fixture.remote();
    npc &second = fixture.remote();
    bind_feedback_player( first, 'a', 701 );
    bind_feedback_player( second, 'b', 702 );
    first.identity().name = second.identity().name = "Damon";
    map &here = get_map();
    const auto at = first.pos_bub() + tripoint::east;
    item_location corpse = here.add_item_or_charges_ret_loc( at,
                           item::make_corpse( mtype_id( "mon_zombie" ), calendar::turn ) );
    activity_helpers::reserve_activity_item( first, corpse );
    multi_butchery_activity_actor planner;
    CHECK( planner.multi_activity_can_do( second, at ).reason == do_activity_reason::NO_COMPONENTS );
    CHECK( planner.multi_activity_can_do( first, at ).reason == do_activity_reason::NEEDS_BUTCHERING );
    std::ostringstream stream;
    JsonOut out( stream );
    corpse->serialize( out );
    item restored;
    restored.deserialize( json_loader::from_string( stream.str() ).get_object() );
    CHECK( activity_helpers::activity_item_owned_by( restored, first ) );
    CHECK_FALSE( activity_helpers::activity_item_owned_by( restored, second ) );
    first.identity().name = "Renamed Damon";
    // A stale handle in someone else's cleanup list must not release this claim.
    second.inventory_state().may_activity_occupancy_after_end_items_loc.push_back( corpse );
    activity_helpers::clean_may_activity_occupancy_items_var( second );
    CHECK( activity_helpers::activity_item_owned_by( *corpse, first ) );
    activity_helpers::clean_may_activity_occupancy_items_var_if_is_avatar_and_no_activity_now( first );
    CHECK_FALSE( corpse->has_var( "activity_owner_id" ) );
    CHECK_FALSE( corpse->has_var( "activity_var" ) );
    CHECK( planner.multi_activity_can_do( second, at ).reason == do_activity_reason::NEEDS_BUTCHERING );
    // Compatibility with a legacy name-only save; re-reserving upgrades the mark.
    corpse->set_var( "activity_var", second.identity().name );
    activity_helpers::reserve_activity_item( second, corpse );
    CHECK( corpse->has_var( "activity_owner_id" ) );
    CHECK( activity_helpers::activity_item_owned_by( *corpse, second ) );
}


TEST_CASE( "different_players_reserved_materials_do_not_merge_into_one_stack",
           "[mp_inventory_activity][zone_work_owned]" )
{
    reload_fixture fixture;
    npc &first = fixture.remote();
    npc &second = fixture.remote();
    first.identity().name = second.identity().name = "Damon";
    item first_material( itype_id( "nail" ), calendar::turn, 20 );
    item second_material = first_material;
    activity_helpers::mark_activity_item( first_material, first );
    activity_helpers::mark_activity_item( second_material, second );
    map &here = get_map();
    const auto position = first.pos_bub() + tripoint::east;
    item_location first_stack = here.add_item_or_charges_ret_loc( position, first_material );
    item_location second_stack = here.add_item_or_charges_ret_loc( position, second_material );
    REQUIRE( first_stack );
    REQUIRE( second_stack );
    REQUIRE( here.i_at( position ).size() == 2 );
    CHECK( first_stack->charges == 20 );
    CHECK( second_stack->charges == 20 );
    activity_helpers::clear_activity_item( *first_stack );
    activity_helpers::clear_activity_item( *second_stack );
    CHECK( first_stack->stacks_with( *second_stack ) );
}


TEST_CASE( "remote_book_discovery_survives_save_and_authoritative_projection",
           "[multiplayer][mp_read_owned][reading]" )
{
    reload_fixture fixture;
    npc &who = fixture.remote();
    bind_feedback_player( who, 'a', 701 );
    const item book( itype_id( "test_textbook_fabrication" ) );
    REQUIRE_FALSE( who.has_identified( book.typeId() ) );
    who.identify( book );
    REQUIRE( who.has_identified( book.typeId() ) );
    CHECK_FALSE( get_avatar().has_identified( book.typeId() ) );

    SECTION( "saved character retains discovery without relying on the NPC default" ) {
        std::ostringstream saved;
        JsonOut out( saved );
        who.serialize( out );
        npc restored;
        restored.bind_world( &g->runtime() );
        restored.deserialize( json_loader::from_string( saved.str() ).get_object() );
        CHECK( restored.Character::has_identified( book.typeId() ) );
        CHECK_FALSE( restored.Character::has_identified( itype_id( "child_book" ) ) );
    }
    SECTION( "full player projection replaces stale local discovery" ) {
        get_avatar().identify( item( itype_id( "child_book" ) ) );
        std::ostringstream saved;
        JsonOut out( saved );
        ccb::domains::character::store_player_state( who,  out );
        const auto before = rng_get_engine();
        get_avatar().load_player_state( json_loader::from_string( saved.str() ).get_object() );
        CHECK( get_avatar().has_identified( book.typeId() ) );
        CHECK_FALSE( get_avatar().has_identified( itype_id( "child_book" ) ) );
        CHECK( rng_get_engine() == before );
    }
    SECTION( "ordinary AI NPCs keep their existing book knowledge" ) {
        npc ai;
        CHECK( ai.has_identified( book.typeId() ) );
        ai.identify( book );
        CHECK_FALSE( ai.Character::has_identified( book.typeId() ) );
    }
}


TEST_CASE( "owned_reading_skims_then_learns_for_the_remote_player_only",
           "[multiplayer][mp_read_owned][reading]" )
{
    reload_fixture fixture;
    npc &who = fixture.remote();
    bind_feedback_player( who, 'a', 701 );
    who.i_add( item( itype_id( "test_lamp" ) ) );
    item_location book = who.i_add( item( itype_id( "test_textbook_fabrication" ) ) );
    const skill_id skill( "fabrication" );
    who.set_knowledge_level( skill, 0 );
    const int host_level = get_avatar().get_knowledge_level( skill );
    const auto start = [&]() {
        who.set_moves( 100 );
        fixture.run( who, fixture.request( who, "start", [&]( JsonOut & out ) {
            out.member( "kind", "read" );
            out.member( "book", cata_mp::capture_item_source( who, book ) );
        } ) );
        REQUIRE( who.mind().activity.id() == activity_id( "ACT_READ" ) );
        REQUIRE( cata_mp::owns_inventory_activity( who ) );
    };
    start();
    who.mind().activity.actor->finish( who.mind().activity, who );
    CHECK_FALSE( who.mind().activity );
    CHECK( who.has_identified( book->typeId() ) );
    CHECK( who.get_knowledge_level( skill ) == 0 );
    CHECK_FALSE( get_avatar().has_identified( book->typeId() ) );

    const auto before = who.get_skill_level_object( skill ).knowledgeExperience();
    start();
    who.mind().activity.actor->finish( who.mind().activity, who );
    CHECK_FALSE( who.mind().activity );
    CHECK( ( who.get_knowledge_level( skill ) > 0 ||
             who.get_skill_level_object( skill ).knowledgeExperience() > before ) );
    CHECK( get_avatar().get_knowledge_level( skill ) == host_level );

    std::ostringstream knowledge;
    JsonOut out( knowledge );
    ccb::domains::character::store_practice_state( who,  out, true );
    const auto rng = rng_get_engine();
    ccb::domains::character::load_practice_state( get_avatar(),
            json_loader::from_string( knowledge.str() ).get_object() );
    CHECK( get_avatar().has_identified( book->typeId() ) );
    CHECK( get_avatar().progression().book_chapters == who.progression().book_chapters );
    CHECK( get_avatar().get_skill_level_object( skill ).knowledgeExperience() ==
           who.get_skill_level_object( skill ).knowledgeExperience() );
    CHECK( rng_get_engine() == rng );
}


TEST_CASE( "owned_reading_rejects_stale_sources_and_unrelated_learners",
           "[multiplayer][mp_read_owned][reading]" )
{
    reload_fixture fixture;
    npc &who = fixture.remote();
    bind_feedback_player( who, 'a', 701 );
    who.i_add( item( itype_id( "test_lamp" ) ) );
    item_location book = who.i_add( item( itype_id( "test_textbook_fabrication" ) ) );
    who.identify( *book );
    const auto source = cata_mp::capture_item_source( who, book );
    bool continuous = false;
    SECTION( "book removed after selection" ) {
        book.remove_item();
    }
    SECTION( "book reserved by another player" ) {
        activity_helpers::mark_activity_item( *book, get_avatar() );
    }
    SECTION( "selected learner is not participating" ) {
        continuous = true;
    }
    const auto before = rng_get_engine();
    const int moves = who.get_moves();
    fixture.run( who, fixture.request( who, "start", [&]( JsonOut & out ) {
        out.member( "kind", "read" );
        out.member( "book", source );
        out.member( "continuous", continuous );
        out.member( "learner", -99 );
    } ) );
    CHECK_FALSE( who.mind().activity );
    CHECK( who.get_moves() == moves );
    CHECK( rng_get_engine() == before );
}


TEST_CASE( "read_completion_stops_when_a_read_event_removes_the_book",
           "[multiplayer][mp_read_owned][reading]" )
{
    reload_fixture fixture;
    npc &who = fixture.remote();
    bind_feedback_player( who, 'a', 701 );
    item_location book = who.i_add( item( itype_id( "test_textbook_fabrication" ) ) );
    const itype_id id = book->typeId();
    item_location ereader;
    who.assign_activity( read_activity_actor( 1_minutes, book, ereader ) );
    REQUIRE( who.mind().activity );
    class remove_book_on_read : public event_subscriber
    {
        public:
            using event_subscriber::notify;

            item_location target;
            character_id owner;
            remove_book_on_read( item_location target, character_id owner ) : target( target ), owner( owner ) {
                get_event_bus().subscribe( this );
            }
            void notify( const cata::event &event ) override {
                if( event.type() == event_type::reads_book &&
                    event.get<character_id>( "character" ) == owner && target ) {
                    target.remove_item();
                }
            }
    } remove( book, who.getID() );
    who.mind().activity.actor->finish( who.mind().activity, who );
    CHECK_FALSE( who.mind().activity );
    CHECK_FALSE( who.has_identified( id ) );
    CHECK_FALSE( get_avatar().has_identified( id ) );
}


TEST_CASE( "study_preferences_keep_same_named_players_separate_after_rename_and_save",
           "[zone_work_owned][mp_read_owned]" )
{
    reload_fixture fixture;
    npc &who = fixture.remote();
    npc &other = fixture.remote();
    bind_feedback_player( who, 'a', 701 );
    bind_feedback_player( other, 'b', 702 );
    who.identity().name = other.identity().name = "Reader";
    study_zone_options options;
    options.deserialize( json_loader::from_string(
                             R"({"npc_skill_preferences":{"Reader":["cooking"]}})" ).get_object() );
    REQUIRE( options.get_skill_preferences( who ) );
    CHECK( options.get_skill_preferences( who )->count( skill_id( "cooking" ) ) == 1 );
    options.set_skill_preferences( who, { skill_id( "fabrication" ) } );
    options.set_skill_preferences( other, {} );
    who.identity().name = "Renamed reader";
    std::ostringstream stream;
    JsonOut out( stream );
    out.start_object();
    options.serialize( out );
    out.end_object();
    study_zone_options restored;
    restored.deserialize( json_loader::from_string( stream.str() ).get_object() );
    REQUIRE( restored.get_skill_preferences( who ) );
    CHECK( *restored.get_skill_preferences( who ) == std::set<skill_id> { skill_id( "fabrication" ) } );
    REQUIRE( restored.get_skill_preferences( other ) );
    CHECK( restored.get_skill_preferences( other )->empty() );
}


TEST_CASE( "owned_study_rechecks_preferences_and_zone_before_starting_a_child",
           "[zone_work_owned][mp_read_owned]" )
{
    reload_fixture fixture;
    npc &who = fixture.remote();
    bind_feedback_player( who, 'a', 701 );
    who.i_add( item( itype_id( "test_lamp" ) ) );
    map &here = get_map();
    zone_manager &manager = get_zone_manager();
    manager.clear();
    const on_out_of_scope cleanup( [&]() {
        manager.clear();
    } );
    auto options = make_shared_fast<study_zone_options>();
    options->set_skill_preferences( who, { skill_id( "fabrication" ) } );
    const auto position = who.pos_abs();
    REQUIRE( manager.add( "Study", zone_type_id( "STUDY_ZONE" ), who.get_faction_id(), false, true,
                          position, position, options, true, nullptr, false ) );
    const item_location book = here.add_item_or_charges_ret_loc( who.pos_bub(),
                               item( itype_id( "test_textbook_fabrication" ) ) );
    who.set_moves( 100 );
    REQUIRE( start_owned_zone_work( who, "study" ) );
    auto *planner = dynamic_cast<multi_study_activity_actor *>( who.mind().activity.actor.get() );
    REQUIRE( planner );
    const activity_reason_info reason = planner->multi_activity_can_do( who, who.pos_bub() );
    REQUIRE( reason.reason == do_activity_reason::NEEDS_BOOK_TO_LEARN );
    bool start_child = true;
    SECTION( "native child keeps authority and original work order" ) {}
    SECTION( "zone disabled after selection" ) {
        manager.get_zones( who.get_faction_id() ).front().get().set_enabled( manager, false );
        start_child = false;
    }
    SECTION( "skill deselected after selection" ) {
        options->set_skill_preferences( who, {} );
        start_child = false;
    }
    CHECK( planner->multi_activity_do( who, reason, position, who.pos_bub() ) == !start_child );
    if( start_child ) {
        REQUIRE( who.mind().activity.id() == activity_id( "ACT_READ" ) );
        CHECK( who.mind().activity.execution() == activity_execution::authoritative );
        REQUIRE_FALSE( who.mind().backlog.empty() );
        CHECK( who.mind().backlog.front().id() == activity_id( "ACT_MULTIPLE_STUDY" ) );
        who.mind().activity.actor->finish( who.mind().activity, who );
        CHECK( who.has_identified( book->typeId() ) );
        CHECK_FALSE( get_avatar().has_identified( book->typeId() ) );
    } else {
        CHECK( who.mind().activity.id() == activity_id( "ACT_MULTIPLE_STUDY" ) );
        CHECK_FALSE( who.has_identified( book->typeId() ) );
    }
}


TEST_CASE( "automatic_study_uses_the_selected_ebook_reader_battery",
           "[zone_work_owned][mp_read_owned][reading]" )
{
    reload_fixture fixture;
    npc &who = fixture.remote();
    bind_feedback_player( who, 'a', 701 );
    who.i_add( item( itype_id( "test_lamp" ) ) );
    zone_manager &manager = get_zone_manager();
    manager.clear();
    const on_out_of_scope cleanup( [&]() {
        manager.clear();
    } );
    auto options = make_shared_fast<study_zone_options>();
    const auto position = who.pos_abs();
    REQUIRE( manager.add( "Study", zone_type_id( "STUDY_ZONE" ), who.get_faction_id(), false, true,
                          position, position, options, true, nullptr, false ) );
    item device( itype_id( "test_ebook_reader" ) );
    item battery( itype_id( "test_battery_disposable" ) );
    battery.ammo_set( battery.ammo_default(), 100 );
    REQUIRE( device.put_in( battery, pocket_type::MAGAZINE_WELL ).success() );
    REQUIRE( device.put_in( item( itype_id( "test_textbook_fabrication" ) ),
                            pocket_type::E_FILE_STORAGE ).success() );
    const item_location ereader = get_map().add_item_or_charges_ret_loc( who.pos_bub(), device );
    who.set_moves( 100 );
    REQUIRE( start_owned_zone_work( who, "study" ) );
    auto *planner = dynamic_cast<multi_study_activity_actor *>( who.mind().activity.actor.get() );
    REQUIRE( planner );
    const activity_reason_info reason = planner->multi_activity_can_do( who, who.pos_bub() );
    REQUIRE( reason.reason == do_activity_reason::NEEDS_BOOK_TO_LEARN );
    REQUIRE_FALSE( planner->multi_activity_do( who, reason, position, who.pos_bub() ) );
    REQUIRE( who.mind().activity.id() == activity_id( "ACT_READ" ) );
    CHECK( ereader->ammo_remaining() == 99 );
    who.mind().activity.actor->finish( who.mind().activity, who );
    CHECK( who.has_identified( itype_id( "test_textbook_fabrication" ) ) );
}


TEST_CASE( "zone_item_movement_cost_uses_the_operator_capacity",
           "[zone_work_owned][multiplayer]" )
{
    reload_fixture fixture;
    npc &who = fixture.remote();
    const item load( itype_id( "rock" ) );
    const tripoint_bub_ms source = who.pos_bub();
    const tripoint_bub_ms destination = source + tripoint( 5, 0, 0 );
    const int empty_capacity = activity_helpers::move_cost( who, load, source, destination );
    get_avatar().inventory_state().worn.wear_item( get_avatar(), item( itype_id( "backpack" ) ), false,
            false );
    CHECK( activity_helpers::move_cost( who, load, source, destination ) == empty_capacity );
    who.inventory_state().worn.wear_item( who, item( itype_id( "backpack" ) ), false, false );
    CHECK( activity_helpers::move_cost( who, load, source, destination ) < empty_capacity );
}
