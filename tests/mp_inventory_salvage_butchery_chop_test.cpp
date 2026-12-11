#include "mp_inventory_test_helpers.h"

using namespace mp_inventory_test;


TEST_CASE( "owned_salvage_consumes_only_the_selected_item_and_publishes_yield_once",
           "[mp_inventory_activity][salvage_owned]" )
{
    reload_fixture fixture;
    npc &who = fixture.remote();
    bind_feedback_player( who, 'a', 701 );
    map &here = get_map();
    get_avatar().setpos( here, tripoint_bub_ms( 30, 30, 0 ), false );
    const int host_moves = get_avatar().get_moves();
    who.set_skill_level( skill_id( "fabrication" ), 10 );
    who.set_dex_base( 12 );
    REQUIRE( who.wear_item( item( itype_id( "backpack" ) ), false ).has_value() );
    who.set_wielded_item( item( itype_id( "knife_huge" ) ) );
    item_location tool = who.get_wielded_item();
    auto position = who.pos_bub() + tripoint::east;
    item_location original;
    SECTION( "ground" ) {
        original = item_location( map_cursor( get_map(), position ), &here.add_item( position,
            item( itype_id( "blanket" ) ) ) );
    }
    SECTION( "carried" ) {
        position = who.pos_bub();
        original = who.i_add( item( itype_id( "blanket" ) ) );
        REQUIRE( original.held_by( who ) );
    }
    SECTION( "vehicle_cargo" ) {
        vehicle *cart = here.add_vehicle( vproto_id( "test_shopping_cart" ), position, 0_degrees, 0,
                                          veh_spawn_status::UNDAMAGED );
        REQUIRE( cart );
        cart->set_owner( who.get_faction_id() );
        const auto cargo = here.veh_at( position ).cargo();
        REQUIRE( cargo );
        const auto added = cart->add_item( here, cargo->part(), item( itype_id( "blanket" ) ) );
        REQUIRE( added );
        original = item_location( vehicle_cursor( *cart, cargo->part_index() ), & **added );
    }
    REQUIRE( original );
    const auto expected = salvage_actor::salvage_results( original, 1.0, calendar::turn );
    REQUIRE_FALSE( expected.empty() );
    salvage_selection selection;
    selection.target = capture_item_source( who, original );
    selection.type = original->typeId();
    who.set_moves( 10000 );
    const std::string request = salvage_request( fixture, who, tool, selection );
    fixture.run( who, request );
    CHECK_FALSE( original );
    const int moves = who.get_moves();
    const auto rng = rng_get_engine();
    fixture.run( who, request );
    CHECK( who.get_moves() == moves );
    CHECK( rng_get_engine() == rng );
    for( const auto &[type, amount] : expected ) {
        CHECK( salvage_count( &who, here, position, type ) == amount );
    }
    CHECK( who.has_item( *tool ) );
    CHECK( get_avatar().get_moves() == host_moves );
    CHECK_FALSE( get_avatar().mind().activity );
}


TEST_CASE( "owned_salvage_rejects_a_changed_source_or_unconfirmed_equipment",
           "[mp_inventory_activity][salvage_owned]" )
{
    reload_fixture fixture;
    npc &who = fixture.remote();
    bind_feedback_player( who, 'a', 701 );
    map &here = get_map();
    get_avatar().setpos( here, tripoint_bub_ms( 30, 30, 0 ), false );
    REQUIRE( who.wear_item( item( itype_id( "backpack" ) ), false ).has_value() );
    item_location tool = who.i_add( item( itype_id( "knife_huge" ) ) );
    REQUIRE( tool.held_by( who ) );
    const auto position = who.pos_bub() + tripoint::east;
    item_location original( map_cursor( get_map(), position ), &here.add_item( position,
            item( itype_id( "blanket" ) ) ) );
    salvage_selection selection;
    selection.target = capture_item_source( who, original );
    selection.type = original->typeId();
    SECTION( "same_type_replacement" ) {
        original.remove_item();
        original = item_location( map_cursor( get_map(), position ), &here.add_item( position,
            item( itype_id( "blanket" ) ) ) );
    }
    SECTION( "transformed_original" ) {
        original->convert( itype_id( "tshirt" ) );
    }
    SECTION( "out_of_reach" ) {
        who.setpos( here, who.pos_bub() + tripoint( 0, 4, 0 ), false );
    }
    SECTION( "equipped_without_confirmation" ) {
        original.remove_item();
        who.set_wielded_item( item( itype_id( "blanket" ) ) );
        original = who.get_wielded_item();
        selection.target = capture_item_source( who, original );
    }
    who.set_moves( 10000 );
    fixture.run( who, salvage_request( fixture, who, tool, selection ) );
    CHECK( original );
    CHECK_FALSE( who.mind().activity );
    CHECK( who.has_item( *tool ) );
}


TEST_CASE( "salvage_yield_survives_a_wield_event_replacing_or_retiring_the_operator",
           "[mp_inventory_activity][salvage_owned]" )
{
    reload_fixture fixture;
    npc &who = fixture.remote();
    bind_feedback_player( who, 'a', 701 );
    map &here = get_map();
    get_avatar().setpos( here, tripoint_bub_ms( 30, 30, 0 ), false );
    who.set_skill_level( skill_id( "fabrication" ), 10 );
    who.set_dex_base( 12 );
    REQUIRE( who.wear_item( item( itype_id( "backpack" ) ), false ).has_value() );
    item_location tool = who.i_add( item( itype_id( "knife_huge" ) ) );
    REQUIRE( tool.held_by( who ) );
    who.set_wielded_item( item( itype_id( "blanket" ) ) );
    const auto original = who.get_wielded_item();
    const auto expected = salvage_actor::salvage_results( original, 1.0, calendar::turn );
    const auto position = who.pos_bub();
    const bool retire = GENERATE( false, true );
    class on_unwield : public event_subscriber
    {
        public:
            using event_subscriber::notify;

            Character &who;
            bool retire;
            bool fired = false;
            on_unwield( Character &who, bool retire ) : who( who ), retire( retire ) {
                get_event_bus().subscribe( this );
            }
            void notify( const cata::event &event ) override {
                if( !fired && event.type() == event_type::character_wields_item &&
                    event.get<character_id>( "character" ) == who.getID() && !who.has_weapon() ) {
                    fired = true;
                    if( retire ) {
                        g->remove_npc( who.getID() );
                    } else {
                        who.assign_activity( player_activity( activity_id( "ACT_WAIT" ), 100 ) );
                    }
                }
            }
    } events( who, retire );
    salvage_selection selection;
    selection.target = capture_item_source( who, original );
    selection.type = original->typeId();
    selection.allow_equipped = true;
    who.set_moves( 10000 );
    fixture.run( who, salvage_request( fixture, who, tool, selection ) );
    REQUIRE( events.fired );
    for( const auto &[type, amount] : expected ) {
        CHECK( salvage_count( nullptr, here, position, type ) == amount );
    }
    if( !retire ) {
        CHECK_FALSE( who.has_weapon() );
        CHECK( who.mind().activity.id() == activity_id( "ACT_WAIT" ) );
    }
    CHECK_FALSE( get_avatar().mind().activity );
}


TEST_CASE( "salvage_drop_callbacks_leave_the_complete_yield_after_replacing_work",
           "[mp_inventory_activity][salvage_owned]" )
{
    reload_fixture fixture;
    npc &who = fixture.remote();
    bind_feedback_player( who, 'a', 701 );
    map &here = get_map();
    get_avatar().setpos( here, tripoint_bub_ms( 30, 30, 0 ), false );
    who.set_skill_level( skill_id( "fabrication" ), 10 );
    who.set_dex_base( 12 );
    who.set_wielded_item( item( itype_id( "knife_huge" ) ) );
    item_location tool = who.get_wielded_item();
    const auto position = who.pos_bub() + tripoint::east;
    item_location original( map_cursor( get_map(), position ), &here.add_item( position,
            item( itype_id( "blanket" ) ) ) );
    const auto expected = salvage_actor::salvage_results( original, 1.0, calendar::turn );
    const auto chosen = std::find_if( expected.begin(), expected.end(), []( const auto & entry ) {
        return entry.second > 0;
    } );
    REQUIRE( chosen != expected.end() );
    itype &material = *const_cast<itype *>( item::find_type( chosen->first ) );
    const restore_on_out_of_scope restore_drop( material.drop_action );
    material.drop_action = use_function( "salvage_drop_interruption", []( Character * actor, item *,
    const tripoint_bub_ms & where ) -> std::optional<int> {
for( const item &it : get_map().i_at( where ) )
    {
        CHECK( it.typeId() != itype_id( "blanket" ) );
        }
        actor->set_value( "salvage_drop_seen", "yes" );
        actor->assign_activity( player_activity( activity_id( "ACT_WAIT" ), 100 ) );
        return std::nullopt;
    } );
    salvage_selection selection;
    selection.target = capture_item_source( who, original );
    selection.type = original->typeId();
    who.set_moves( 10000 );
    const std::string request = salvage_request( fixture, who, tool, selection );
    fixture.run( who, request );
    CHECK_FALSE( original );
    CHECK( who.get_value( "salvage_drop_seen" ).str() == "yes" );
    CHECK( who.mind().activity.id() == activity_id( "ACT_WAIT" ) );
    fixture.run( who, request );
    for( const auto &[type, amount] : expected ) {
        CHECK( salvage_count( &who, here, position, type ) == amount );
    }
    CHECK_FALSE( get_avatar().mind().activity );
}


TEST_CASE( "bulk_salvage_saves_the_original_queue_and_pays_each_cut_once",
           "[mp_inventory_activity][salvage_owned]" )
{
    reload_fixture fixture;
    powered_salvage_tool powered;
    npc &who = fixture.remote();
    bind_feedback_player( who, 'a', 701 );
    map &here = get_map();
    get_avatar().setpos( here, tripoint_bub_ms( 30, 30, 0 ), false );
    const int host_moves = get_avatar().get_moves();
    who.set_skill_level( skill_id( "fabrication" ), 10 );
    who.set_dex_base( 12 );
    who.set_wielded_item( item( itype_id( "lighter" ) ) );
    item_location tool = who.get_wielded_item();
    tool->ammo_set( itype_id( "butane" ), 100 );
    const auto position = who.pos_bub();
    item_location first( map_cursor( get_map(), position ), &here.add_item( position,
            item( itype_id( "blanket" ) ) ) );
    item_location second( map_cursor( get_map(), position ), &here.add_item( position,
            item( itype_id( "blanket" ) ) ) );
    const auto expected = salvage_actor::salvage_results( first, 1.0, calendar::turn );
    const std::string start = salvage_batch_request( fixture, who, tool,
    { select_salvage( who, first ), select_salvage( who, second ) } );
    fixture.run( who, start );
    REQUIRE( who.mind().activity.id() == activity_id( "ACT_LONGSALVAGE" ) );
    CHECK( first );
    CHECK( second );
    CHECK( tool->ammo_remaining() == 100 );
    fixture.run( who, start );
    item_location later( map_cursor( get_map(), position ), &here.add_item( position,
            item( itype_id( "blanket" ) ) ) );
    save_reload_activity( who );
    const std::string first_step = fixture.request( who, "step" );
    fixture.run( who, first_step );
    CHECK_FALSE( first );
    CHECK( second );
    CHECK( later );
    CHECK( tool->ammo_remaining() == 99 );
    const int moves = who.get_moves();
    const auto rng = rng_get_engine();
    fixture.run( who, first_step );
    CHECK( who.get_moves() == moves );
    CHECK( rng_get_engine() == rng );
    CHECK( tool->ammo_remaining() == 99 );
    save_reload_activity( who );
    who.set_moves( 100 );
    fixture.run( who, fixture.request( who, "step" ) );
    CHECK_FALSE( second );
    CHECK( later );
    CHECK_FALSE( who.mind().activity );
    CHECK( tool->ammo_remaining() == 98 );
    for( const auto &[type, count] : expected ) {
        CHECK( salvage_count( &who, here, position, type ) == count * 2 );
    }
    CHECK( get_avatar().get_moves() == host_moves );
    CHECK_FALSE( get_avatar().mind().activity );
}


TEST_CASE( "bulk_salvage_cancels_without_redirecting_the_tool_or_sources",
           "[mp_inventory_activity][salvage_owned]" )
{
    reload_fixture fixture;
    powered_salvage_tool powered;
    npc &who = fixture.remote();
    bind_feedback_player( who, 'a', 701 );
    map &here = get_map();
    who.set_wielded_item( item( itype_id( "lighter" ) ) );
    item_location tool = who.get_wielded_item();
    tool->ammo_set( itype_id( "butane" ), 100 );
    const auto position = who.pos_bub();
    item_location first( map_cursor( get_map(), position ), &here.add_item( position,
            item( itype_id( "blanket" ) ) ) );
    item_location second( map_cursor( get_map(), position ), &here.add_item( position,
            item( itype_id( "blanket" ) ) ) );
    fixture.run( who, salvage_batch_request( fixture, who, tool,
    { select_salvage( who, first ), select_salvage( who, second ) } ) );
    REQUIRE( who.mind().activity.id() == activity_id( "ACT_LONGSALVAGE" ) );
    save_reload_activity( who );
    bool copied = false;
    SECTION( "same_slot_tool_replacement" ) {
        tool.remove_item();
        who.set_wielded_item( item( itype_id( "lighter" ) ) );
        tool = who.get_wielded_item();
        tool->ammo_set( itype_id( "butane" ), 100 );
    }
    SECTION( "source_replacement" ) {
        first.remove_item();
        first = item_location( map_cursor( get_map(), position ), &here.add_item( position,
            item( itype_id( "blanket" ) ) ) );
    }
    SECTION( "operator_left_work_tile" ) {
        who.setpos( here, position + tripoint::east, false );
    }
    SECTION( "cancel_keeps_pending_sources" ) {
        fixture.run( who, fixture.request( who, "cancel" ) );
    }
    SECTION( "legacy_inventory_index_is_not_a_tool_identity" ) {
        JsonValue old = json_loader::from_string( R"({"index":-1})" );
        who.mind().activity.actor = longsalvage_activity_actor::deserialize( old );
    }
    SECTION( "copied_activity_cannot_use_another_body" ) {
        npc &other = spawn_npc( { 61, 60 }, "test_talker" );
        clear_character( other, true );
        other.setpos( here, position, false );
        other.set_moves( 100 );
        other.mind().activity = who.mind().activity;
        other.mind().activity.actor->do_turn( other.mind().activity, other );
        CHECK_FALSE( other.mind().activity );
        CHECK( who.mind().activity.id() == activity_id( "ACT_LONGSALVAGE" ) );
        copied = true;
    }
    if( !copied ) {
        who.set_moves( 100 );
        fixture.run( who, fixture.request( who, "step" ) );
        CHECK_FALSE( who.mind().activity );
    }
    CHECK( first );
    CHECK( second );
    CHECK( tool->ammo_remaining() == 100 );
}


TEST_CASE( "bulk_salvage_keeps_remaining_items_when_a_drop_callback_replaces_work",
           "[mp_inventory_activity][salvage_owned]" )
{
    reload_fixture fixture;
    powered_salvage_tool powered;
    npc &who = fixture.remote();
    bind_feedback_player( who, 'a', 701 );
    map &here = get_map();
    who.set_skill_level( skill_id( "fabrication" ), 10 );
    who.set_dex_base( 12 );
    who.set_wielded_item( item( itype_id( "lighter" ) ) );
    item_location tool = who.get_wielded_item();
    tool->ammo_set( itype_id( "butane" ), 100 );
    const auto position = who.pos_bub();
    item_location first( map_cursor( get_map(), position ), &here.add_item( position,
            item( itype_id( "blanket" ) ) ) );
    item_location second( map_cursor( get_map(), position ), &here.add_item( position,
            item( itype_id( "blanket" ) ) ) );
    const auto expected = salvage_actor::salvage_results( first, 1.0, calendar::turn );
    const auto chosen = std::find_if( expected.begin(), expected.end(), []( const auto & entry ) {
        return entry.second > 0;
    } );
    REQUIRE( chosen != expected.end() );
    itype &material = *const_cast<itype *>( item::find_type( chosen->first ) );
    const restore_on_out_of_scope restore_drop( material.drop_action );
    bool replaced_tool = false;
    SECTION( "successor_activity_keeps_one_tool_charge" ) {}
    SECTION( "removed_tool_does_not_charge_the_replacement" ) {
        who.set_value( "replace_salvage_tool", "yes" );
        replaced_tool = true;
    }
    material.drop_action = use_function( "bulk_salvage_interruption", []( Character * actor, item *,
    const tripoint_bub_ms & ) -> std::optional<int> {
        if( actor->get_value( "replace_salvage_tool" ).str() == "yes" )
        {
            item_location old = actor->get_wielded_item();
            old.remove_item();
            actor->set_wielded_item( item( itype_id( "lighter" ) ) );
            actor->get_wielded_item()->ammo_set( itype_id( "butane" ), 100 );
        }
        actor->assign_activity( player_activity( activity_id( "ACT_WAIT" ), 100 ) );
        return std::nullopt;
    } );
    fixture.run( who, salvage_batch_request( fixture, who, tool,
    { select_salvage( who, first ), select_salvage( who, second ) } ) );
    REQUIRE( who.mind().activity.id() == activity_id( "ACT_LONGSALVAGE" ) );
    const std::string step = fixture.request( who, "step" );
    fixture.run( who, step );
    fixture.run( who, step );
    CHECK_FALSE( first );
    CHECK( second );
    CHECK( who.mind().activity.id() == activity_id( "ACT_WAIT" ) );
    CHECK( who.get_wielded_item()->ammo_remaining() == ( replaced_tool ? 100 : 99 ) );
    for( const auto &[type, count] : expected ) {
        CHECK( salvage_count( &who, here, position, type ) == count );
    }
}


TEST_CASE( "client_bulk_salvage_sends_choices_without_cutting_or_spending_charges",
           "[mp_inventory_activity][salvage_owned]" )
{
    reload_fixture fixture;
    powered_salvage_tool powered;
    avatar &who = get_avatar();
    map &here = get_map();
    who.set_wielded_item( item( itype_id( "lighter" ) ) );
    item_location tool = who.get_wielded_item();
    tool->ammo_set( itype_id( "butane" ), 100 );
    const auto position = who.pos_bub();
    item_location target( map_cursor( get_map(), position ), &here.add_item( position,
            item( itype_id( "blanket" ) ) ) );
    item_activation_choices choices;
    choices.salvage_batch = { select_salvage( who, target ) };
    cata_mp::set_client_mode( true );
    who.set_moves( 100 );
    const auto rng = rng_get_engine();
    std::string method = "salvage";
    REQUIRE( cata_mp::client_activate_item( tool, method, std::nullopt, &choices ) );
    CHECK( cata_mp::inventory_activity_view( who.mind().activity ) );
    CHECK( target );
    CHECK( tool->ammo_remaining() == 100 );
    CHECK( rng_get_engine() == rng );
}


TEST_CASE( "owned_butchery_reserves_and_processes_only_its_operators_corpse",
           "[mp_inventory_activity][butchery_owned]" )
{
    reload_fixture fixture;
    npc &who = fixture.remote();
    bind_feedback_player( who, 'a', 701 );
    map &here = get_map();
    get_avatar().setpos( here, tripoint_bub_ms( 30, 30, 0 ), false );
    const int host_moves = get_avatar().get_moves();
    who.set_wielded_item( item( itype_id( "knife_huge" ) ) );
    item_location corpse = here.add_item_or_charges_ret_loc( who.pos_bub(),
        item::make_corpse( mtype_id( "mon_zombie" ), calendar::turn ) );
    const auto selection = select_butchery( who, corpse );
    const std::string start = butchery_request( fixture, who, { selection } );
    fixture.run( who, start );
    REQUIRE( who.mind().activity.id() == activity_id( "ACT_DISMEMBER" ) );
    CHECK( activity_helpers::activity_item_owned_by( *corpse, who ) );
    const auto generation = who.mind().activity.identity_generation();
    fixture.run( who, start );
    CHECK( who.mind().activity.identity_generation() == generation );
    save_reload_activity( who );
    npc &other = spawn_npc( { 61, 60 }, "test_talker" );
    clear_character( other, true );
    other.setpos( here, who.pos_bub(), false );
    other.set_moves( 100 );
    other.set_wielded_item( item( itype_id( "knife_huge" ) ) );
    CHECK_FALSE( start_owned_butchery( other, { select_butchery( other, corpse ) } ) );
    CHECK_FALSE( other.mind().activity );
    std::string last;
    for( int turn = 0; who.mind().activity && turn < 500; ++turn ) {
        who.set_moves( 100 );
        last = fixture.request( who, "step" );
        fixture.run( who, last );
    }
    CHECK_FALSE( who.mind().activity );
    CHECK_FALSE( corpse );
    const auto rng = rng_get_engine();
    const int moves = who.get_moves();
    fixture.run( who, last );
    CHECK( rng_get_engine() == rng );
    CHECK( who.get_moves() == moves );
    CHECK( get_avatar().get_moves() == host_moves );
    CHECK_FALSE( get_avatar().mind().activity );
}


TEST_CASE( "owned_butchery_rejects_stale_or_forged_selections_before_mutation",
           "[mp_inventory_activity][butchery_owned]" )
{
    reload_fixture fixture;
    npc &who = fixture.remote();
    bind_feedback_player( who, 'a', 701 );
    map &here = get_map();
    who.set_wielded_item( item( itype_id( "knife_huge" ) ) );
    item_location corpse = here.add_item_or_charges_ret_loc( who.pos_bub(),
        item::make_corpse( mtype_id( "mon_zombie" ), calendar::turn ) );
    std::vector<butchery_selection> selected{ select_butchery( who, corpse ) };
    SECTION( "replaced_original" ) {
        corpse.remove_item();
        corpse = here.add_item_or_charges_ret_loc( who.pos_bub(),
            item::make_corpse( mtype_id( "mon_zombie" ), calendar::turn ) );
    }
    SECTION( "wrong_monster_type" ) {
        selected.front().type = mtype_id( "mon_deer" );
    }
    SECTION( "invalid_action" ) {
        selected.front().action = static_cast<butcher_type>( -1 );
    }
    SECTION( "duplicate_corpse" ) {
        selected.push_back( selected.front() );
    }
    SECTION( "out_of_reach" ) {
        who.setpos( here, who.pos_bub() + tripoint( 4, 0, 0 ), false );
    }
    const auto rng = rng_get_engine();
    const int moves = who.get_moves();
    fixture.run( who, butchery_request( fixture, who, selected ) );
    CHECK_FALSE( who.mind().activity );
    CHECK( corpse );
    CHECK_FALSE( activity_helpers::activity_item_owned_by( *corpse, who ) );
    CHECK( rng_get_engine() == rng );
    CHECK( who.get_moves() == moves );
}


TEST_CASE( "saved_butchery_stops_for_wrong_body_location_or_corpse_and_releases_claims",
           "[mp_inventory_activity][butchery_owned]" )
{
    reload_fixture fixture;
    npc &who = fixture.remote();
    bind_feedback_player( who, 'a', 701 );
    map &here = get_map();
    who.set_wielded_item( item( itype_id( "knife_huge" ) ) );
    item_location corpse = here.add_item_or_charges_ret_loc( who.pos_bub(),
        item::make_corpse( mtype_id( "mon_zombie" ), calendar::turn ) );
    fixture.run( who, butchery_request( fixture, who, { select_butchery( who, corpse ) } ) );
    REQUIRE( who.mind().activity );
    save_reload_activity( who );
    bool copied = false;
    SECTION( "operator_moved" ) {
        who.setpos( here, who.pos_bub() + tripoint::east, false );
    }
    SECTION( "corpse_changed_in_place" ) {
        ccb::domains::items::set_mtype( *(corpse),  &mtype_id( "mon_deer" ).obj() );
    }
    SECTION( "cancel_before_initialization" ) {
        fixture.run( who, fixture.request( who, "cancel" ) );
    }
    SECTION( "cancel_after_source_disappeared" ) {
        corpse.remove_item();
        CHECK( capture_debugmsg_during( [&]() {
            fixture.run( who, fixture.request( who, "cancel" ) );
        } ) == "item_location lost its target item during a save/load cycle" );
    }
    SECTION( "activity_copied_to_another_body" ) {
        npc &other = spawn_npc( { 61, 60 }, "test_talker" );
        clear_character( other, true );
        other.setpos( here, who.pos_bub(), false );
        other.mind().activity = who.mind().activity;
        other.mind().activity.actor->do_turn( other.mind().activity, other );
        CHECK_FALSE( other.mind().activity );
        CHECK( who.mind().activity );
        CHECK( activity_helpers::activity_item_owned_by( *corpse, who ) );
        copied = true;
    }
    if( !copied ) {
        who.set_moves( 100 );
        fixture.run( who, fixture.request( who, "step" ) );
        CHECK_FALSE( who.mind().activity );
        if( corpse ) {
            CHECK_FALSE( activity_helpers::activity_item_owned_by( *corpse, who ) );
            CHECK( corpse->is_corpse() );
        }
    }
}


TEST_CASE( "client_butchery_choice_does_not_start_native_work_or_claim_a_corpse",
           "[mp_inventory_activity][butchery_owned]" )
{
    reload_fixture fixture;
    avatar &who = get_avatar();
    map &here = get_map();
    who.set_wielded_item( item( itype_id( "knife_huge" ) ) );
    item_location corpse = here.add_item_or_charges_ret_loc( who.pos_bub(),
        item::make_corpse( mtype_id( "mon_zombie" ), calendar::turn ) );
    cata_mp::set_client_mode( true );
    who.set_moves( 100 );
    const auto rng = rng_get_engine();
    std::vector<butchery_selection> choices;
    REQUIRE( query_butchery_selection( who, { corpse }, butcher_type::DISMEMBER, choices ) );
    REQUIRE( cata_mp::client_start_butchery( choices ) );
    CHECK( cata_mp::inventory_activity_view( who.mind().activity ) );
    CHECK( corpse );
    CHECK_FALSE( activity_helpers::activity_item_owned_by( *corpse, who ) );
    CHECK( rng_get_engine() == rng );
}


TEST_CASE( "harvest_drop_interruption_keeps_the_complete_yield_and_consumes_the_original_once",
           "[mp_inventory_activity][butchery_owned]" )
{
    reload_fixture fixture;
    npc &who = fixture.remote();
    bind_feedback_player( who, 'a', 701 );
    map &here = get_map();
    who.set_wielded_item( item( itype_id( "knife_huge" ) ) );
    who.set_skill_level( skill_id( "survival" ), 10 );
    who.set_dex_base( 12 );
    for( const char *id : {
             "prof_butchering_basic", "prof_butchering_adv",
             "prof_skinning_basic", "prof_skinning_adv"
         } ) {
        who.add_proficiency( proficiency_id( id ) );
    }
    const auto position = who.pos_bub();
    const auto prepare = [&]() {
        item_location corpse = here.add_item_or_charges_ret_loc( position,
            item::make_corpse( mtype_id( "mon_deer" ), calendar::turn ) );
        butchery_data work( corpse, butcher_type::QUICK );
        butchery_activity_actor calculation( work );
        calculation.calculate_butchery_data( who, work );
        return work;
    };
    butchery_data baseline = prepare();
    const auto rng = rng_get_engine();
    destroy_the_carcass( baseline, who );
    REQUIRE_FALSE( baseline.corpse );
    std::map<itype_id, int> expected;
    for( const item &value : here.i_at( position ) ) {
        expected[value.typeId()] += value.count();
    }
    REQUIRE_FALSE( expected.empty() );
    const itype_id chosen = expected.begin()->first;
    here.i_clear( position );
    butchery_data work = prepare();
    itype &material = *const_cast<itype *>( item::find_type( chosen ) );
    const restore_on_out_of_scope restore_drop( material.drop_action );
    bool retired = false;
    SECTION( "replacement_activity" ) {}
    SECTION( "retired_operator" ) {
        who.set_value( "retire_harvester", "yes" );
        retired = true;
    }
    material.drop_action = use_function( "harvest_source_settled", []( Character * actor, item *,
    const tripoint_bub_ms & pos ) -> std::optional<int> {
        REQUIRE( actor );
        CHECK( actor->is_npc() );
for( const item &value : get_map().i_at( pos ) )
    {
        CHECK_FALSE( value.is_corpse() );
        }
        if( actor->get_value( "retire_harvester" ).str() == "yes" )
    {
        g->remove_npc( actor->getID() );
        } else
        {
            actor->assign_activity( player_activity( activity_id( "ACT_WAIT" ), 100 ) );
        }
        return std::nullopt;
    } );
    rng_get_engine() = rng;
    destroy_the_carcass( work, who );
    CHECK_FALSE( work.corpse );
    std::map<itype_id, int> actual;
    for( const item &value : here.i_at( position ) ) {
        actual[value.typeId()] += value.count();
    }
    CHECK( actual == expected );
    if( !retired ) {
        CHECK( who.mind().activity.id() == activity_id( "ACT_WAIT" ) );
    }
    CHECK_FALSE( get_avatar().mind().activity );
}


TEST_CASE( "bleeding_marks_the_original_and_returns_real_saved_blood_sources",
           "[mp_inventory_activity][butchery_owned]" )
{
    reload_fixture fixture;
    npc &who = fixture.remote();
    map &here = get_map();
    who.set_wielded_item( item( itype_id( "knife_huge" ) ) );
    who.set_skill_level( skill_id( "survival" ), 10 );
    who.set_dex_base( 12 );
    item_location corpse = here.add_item_or_charges_ret_loc( who.pos_bub(),
        item::make_corpse( mtype_id( "mon_deer" ), calendar::turn ) );
    REQUIRE( corpse );
    ccb::domains::items::set_item_temperature( *(corpse),  20_C );
    butchery_data work( corpse, butcher_type::BLEED );
    butchery_activity_actor calculation( work );
    calculation.calculate_butchery_data( who, work );
    const auto blood = destroy_the_carcass( work, who );
    REQUIRE( corpse );
    CHECK( corpse->has_flag( flag_id( "BLED" ) ) );
    REQUIRE_FALSE( blood.empty() );
    int amount = 0;
    for( const item_location &liquid : blood ) {
        REQUIRE( liquid );
        CHECK( liquid.where() == item_location::type::map );
        CHECK( liquid->made_of( phase_id::LIQUID ) );
        amount += liquid->charges;
    }
    const auto rng = rng_get_engine();
    CHECK( destroy_the_carcass( work, who ).empty() );
    CHECK( rng_get_engine() == rng );
    int remaining = 0;
    for( const item_location &liquid : blood ) {
        REQUIRE( liquid );
        remaining += liquid->charges;
    }
    CHECK( remaining == amount );
}


TEST_CASE( "unprocessed_result_publication_defers_item_processing_until_native_placement",
           "[mp_inventory_activity][butchery_owned][salvage_owned]" )
{
    reload_fixture fixture;
    avatar &who = get_avatar();
    map &here = get_map();
    itype &type = *const_cast<itype *>( item::find_type( itype_id( "meat" ) ) );
    const restore_on_out_of_scope restore_countdown( type.countdown_action );
    type.countdown_action = use_function( "result_processing_probe", []( Character *, item *,
    const tripoint_bub_ms & ) -> std::optional<int> {
        get_avatar().set_value( "processed_result", "yes" );
        return std::nullopt;
    } );
    item result( itype_id( "meat" ), calendar::turn );
    result.active = true;
    result.countdown_point = calendar::turn;
    const auto pos = who.pos_bub();
    item_location staged( map_cursor( get_map(), pos ), &ccb::domains::maps::add_item_unprocessed( here,  pos, result ) );
    REQUIRE( staged );
    CHECK( who.get_value( "processed_result" ).is_empty() );
    item_location placed;
    CHECK( ccb::domains::maps::transfer_item_or_charges( here,  pos, staged, item( *staged ), who, 1, true, &placed ) > 0 );
    CHECK( who.get_value( "processed_result" ).str() == "yes" );
    CHECK_FALSE( staged );
    CHECK( placed );
}


TEST_CASE( "owned_bleeding_saves_real_liquid_and_revalidates_partial_destination_choices",
           "[mp_inventory_activity][butchery_owned]" )
{
    reload_fixture fixture;
    npc &who = fixture.remote();
    bind_feedback_player( who, 'a', 701 );
    map &here = get_map();
    who.set_wielded_item( item( itype_id( "knife_huge" ) ) );
    who.set_skill_level( skill_id( "survival" ), 10 );
    who.set_dex_base( 12 );
    const auto position = who.pos_bub();
    REQUIRE( here.furn_set( position + tripoint::east, furn_str_id( "f_butcher_rack" ) ) );
    who.invalidate_crafting_inventory();
    item_location corpse = here.add_item_or_charges_ret_loc( position,
        item::make_corpse( mtype_id( "mon_deer" ), calendar::turn ) );
    REQUIRE( corpse );
    ccb::domains::items::set_item_temperature( *(corpse),  20_C );
    // Resume the native saved progress at completion; no timing shortcut in production.
    corpse->set_var( butcher_progress_var( butcher_type::BLEED ), 1.0 );
    fixture.run( who, butchery_request( fixture, who,
    { select_butchery( who, corpse, butcher_type::BLEED ) } ) );
    REQUIRE( who.mind().activity );
    who.set_moves( 100 );
    const std::string response = fixture.run( who, fixture.request( who, "step" ) );
    REQUIRE( who.mind().activity );
    auto *actor = dynamic_cast<butchery_activity_actor *>( who.mind().activity.actor.get() );
    REQUIRE( actor );
    const item *preview = actor->pending_liquid( who );
    REQUIRE( preview );
    const int initial = preview->charges;
    const itype_id blood_type = preview->typeId();
    const int64_t original_id = preview->uid().get_value();
    CHECK( corpse->has_flag( flag_id( "BLED" ) ) );
    const JsonValue wire = json_loader::from_string( response );
    const JsonObject view = wire.get_object();
    view.allow_omitted_members();
    CHECK( view.get_int64( "liquid_source_uid" ) == original_id );
    save_reload_activity( who );
    actor = dynamic_cast<butchery_activity_actor *>( who.mind().activity.actor.get() );
    REQUIRE( actor );
    REQUIRE( actor->pending_liquid( who ) );
    CHECK( actor->pending_liquid( who )->uid().get_value() == original_id );
    const auto remaining_on_ground = [&]() {
        int count = 0;
        for( const item &value : here.i_at( position ) ) {
            if( value.typeId() == blood_type ) {
                count += value.charges;
            }
        }
        return count;
    };
    REQUIRE( remaining_on_ground() == initial );
    unload_liquid_choice choice;
    choice.source = original_id;
    choice.kind = LD_ITEM;
    item_location bottle( map_cursor( get_map(), position ),
                          &here.add_item( position, item( itype_id( "bottle_plastic" ) ) ) );
    choice.container = capture_item_source( who, bottle );
    who.set_moves( 100 );
    SECTION( "partial_fill_save_then_cancel_preserves_every_charge" ) {
        const int capacity = ccb::domains::items::get_remaining_capacity_for_liquid( *(bottle),  *actor->pending_liquid( who ),
            true );
        REQUIRE( capacity > 0 );
        REQUIRE( capacity < initial );
        const std::string choose = fixture.request( who, "choose", [&]( JsonOut & out ) {
            out.member( "liquid", choice );
        } );
        fixture.run( who, choose );
        const int moves = who.get_moves();
        CHECK( moves < 100 );
        REQUIRE_FALSE( bottle->empty() );
        CHECK( bottle->only_item().charges == capacity );
        CHECK( remaining_on_ground() == initial - capacity );
        fixture.run( who, choose );
        CHECK( who.get_moves() == moves );
        CHECK( bottle->only_item().charges == capacity );
        save_reload_activity( who );
        who.set_moves( 100 );
        // A fresh request carrying the old source identity must also be harmless.
        item_location second_bottle( map_cursor( get_map(), position ),
                                     &here.add_item( position, item( itype_id( "bottle_plastic" ) ) ) );
        choice.container = capture_item_source( who, second_bottle );
        fixture.run( who, fixture.request( who, "choose", [&]( JsonOut & out ) {
            out.member( "liquid", choice );
        } ) );
        CHECK( who.get_moves() == 100 );
        CHECK( second_bottle->empty() );
        who.set_moves( 0 );
        fixture.run( who, fixture.request( who, "cancel" ) );
        CHECK_FALSE( who.mind().activity );
        CHECK( remaining_on_ground() + bottle->only_item().charges == initial );
    }
    SECTION( "wrong_identity_or_other_players_container_cannot_receive_blood" ) {
        const bool foreign = GENERATE( false, true );
        if( foreign ) {
            get_avatar().set_wielded_item( item( itype_id( "bottle_plastic" ) ) );
            choice.container = capture_item_source( get_avatar(), get_avatar().get_wielded_item() );
        } else {
            ++choice.source;
        }
        fixture.run( who, fixture.request( who, "choose", [&]( JsonOut & out ) {
            out.member( "liquid", choice );
        } ) );
        CHECK( bottle->empty() );
        CHECK( remaining_on_ground() == initial );
        CHECK( who.get_moves() == 100 );
    }
    SECTION( "copied_activity_cannot_choose_for_another_body" ) {
        npc &other = spawn_npc( { 61, 60 }, "test_talker" );
        clear_character( other, true );
        other.setpos( here, position, false );
        other.mind().activity = who.mind().activity;
        auto *copy = dynamic_cast<butchery_activity_actor *>( other.mind().activity.actor.get() );
        REQUIRE( copy );
        CHECK_FALSE( copy->apply_liquid_choice( other, choice, false ) );
        CHECK_FALSE( copy->pending_liquid( other ) );
        CHECK( remaining_on_ground() == initial );
        CHECK( bottle->empty() );
    }
    SECTION( "moved_source_is_not_replaced_by_a_same_type_stack" ) {
        item_location source( map_cursor( get_map(), position ), const_cast<item *>( actor->pending_liquid( who ) ) );
        item replacement( *source );
        source.remove_item();
        ccb::domains::maps::add_item_unprocessed( here,  position, std::move( replacement ), true );
        fixture.run( who, fixture.request( who, "choose", [&]( JsonOut & out ) {
            out.member( "liquid", choice );
        } ) );
        fixture.run( who, fixture.request( who, "step" ) );
        CHECK_FALSE( who.mind().activity );
        CHECK( remaining_on_ground() == initial );
        CHECK( bottle->empty() );
    }
    CHECK_FALSE( get_avatar().mind().activity );
}


TEST_CASE( "owned_disassembly_saves_original_queue_and_preparation_without_host_interaction",
           "[mp_inventory_activity][disassembly_owned]" )
{
    reload_fixture fixture;
    set_time( calendar::turn_zero + 12_hours );
    npc &who = fixture.remote();
    bind_feedback_player( who, 'a', 701 );
    item_location first = disassembly_original( who );
    item_location second = disassembly_original( who );
    const int64_t first_id = first->uid().get_value();
    const int64_t second_id = second->uid().get_value();
    const auto first_choice = capture_disassembly( who, first, 1 );
    const auto second_choice = capture_disassembly( who, second, 1 );
    const std::string start = disassembly_request( fixture, who, { first_choice, second_choice } );
    const std::string response = fixture.run( who, start );
    REQUIRE( who.mind().activity.id() == activity_id( "ACT_DISASSEMBLE" ) );
    const auto generation = who.mind().activity.identity_generation();
    fixture.run( who, start );
    CHECK( who.mind().activity.identity_generation() == generation );
    CHECK( first );
    CHECK( second );
    CHECK( activity_helpers::activity_item_owned_by( *first, who ) );
    CHECK_FALSE( activity_helpers::activity_item_owned_by( *second, who ) );
    const JsonValue value = json_loader::from_string( response );
    const JsonObject state = value.get_object();
    state.allow_omitted_members();
    CHECK( state.has_object( "disassembly_prompt" ) );
    save_reload_activity( who );
    auto *actor = dynamic_cast<disassemble_activity_actor *>( who.mind().activity.actor.get() );
    REQUIRE( actor );
    REQUIRE( actor->pending_preparation( who ) );
    CHECK( actor->pending_preparation( who )->source.path.back() == first_id );
    disassembly_preparation preparation;
    preparation.source = first_id;
    preparation.placement = craft_placement::work_on_ground;
    const std::string choose = fixture.request( who, "choose", [&]( JsonOut & out ) {
        out.member( "disassembly_choice", preparation );
    } );
    who.set_moves( 100 );
    REQUIRE( validate_disassembly_preparation( who, first_choice, preparation ) );
    fixture.run( who, choose );
    REQUIRE( actor->target );
    const int64_t work_id = actor->target->uid().get_value();
    CHECK_FALSE( first );
    CHECK( second );
    CHECK( actor->target->typeId() == itype_id( "disassembly" ) );
    fixture.run( who, choose );
    CHECK( actor->target->uid().get_value() == work_id );
    save_reload_activity( who );
    actor = dynamic_cast<disassemble_activity_actor *>( who.mind().activity.actor.get() );
    REQUIRE( actor );
    REQUIRE( actor->target );
    // Resume a saved completed counter through the real native settlement path.
    actor->target->item_counter = 10000000;
    who.set_moves( 100 );
    fixture.run( who, fixture.request( who, "step" ) );
    REQUIRE( who.mind().activity );
    actor = dynamic_cast<disassemble_activity_actor *>( who.mind().activity.actor.get() );
    REQUIRE( actor );
    REQUIRE( actor->pending_preparation( who ) );
    CHECK( actor->pending_preparation( who )->source.path.back() == second_id );
    CHECK( activity_helpers::activity_item_owned_by( *second, who ) );
    who.set_moves( 0 );
    fixture.run( who, fixture.request( who, "cancel" ) );
    CHECK_FALSE( who.mind().activity );
    CHECK( second );
    CHECK_FALSE( activity_helpers::activity_item_owned_by( *second, who ) );
    CHECK_FALSE( get_avatar().mind().activity );
}


TEST_CASE( "owned_disassembly_rejects_forged_originals_and_preparation_before_consuming_them",
           "[mp_inventory_activity][disassembly_owned]" )
{
    reload_fixture fixture;
    set_time( calendar::turn_zero + 12_hours );
    npc &who = fixture.remote();
    bind_feedback_player( who, 'a', 701 );
    item_location original = disassembly_original( who );
    auto selected = capture_disassembly( who, original, 1 );
    const std::string failure = GENERATE( "quantity", "type", "recipe", "favorite", "duplicate",
                                          "tool_payload", "placement", "source_identity" );
    CAPTURE( failure );
    bool prepare = false;
    if( failure == "quantity" ) {
        selected.quantity = 2;
    } else if( failure == "type" ) {
        selected.type = itype_id( "test_knotted_string_ball" );
    } else if( failure == "recipe" ) {
        selected.recipe = recipe_id::NULL_ID();
    } else if( failure == "favorite" ) {
        original->is_favorite = true;
    } else if( failure != "duplicate" ) {
        prepare = true;
    }
    fixture.run( who, disassembly_request( fixture, who, failure == "duplicate" ?
                                           std::vector<disassembly_selection> { selected, selected } : std::vector<disassembly_selection> { selected } ) );
    if( prepare ) {
        REQUIRE( who.mind().activity );
        disassembly_preparation choice;
        choice.source = original->uid().get_value();
        choice.placement = craft_placement::work_on_ground;
        if( failure == "tool_payload" ) {
            comp_selection<tool_comp> tool;
            tool.comp.type = itype_id( "test_multitool" );
            tool.comp.count = -1;
            choice.tools.push_back( tool );
        } else if( failure == "placement" ) {
            choice.placement = static_cast<craft_placement>( 999 );
        } else {
            ++choice.source;
        }
        fixture.run( who, fixture.request( who, "choose", [&]( JsonOut & out ) {
            out.member( "disassembly_choice", choice );
        } ) );
        const auto *actor = dynamic_cast<disassemble_activity_actor *>( who.mind().activity.actor.get() );
        REQUIRE( actor );
        CHECK_FALSE( actor->target );
    } else {
        CHECK_FALSE( who.mind().activity );
    }
    CHECK( original );
    CHECK( who.get_moves() == 100 );
    CHECK_FALSE( get_avatar().mind().activity );
}


TEST_CASE( "saved_disassembly_claims_belong_to_one_operator_and_release_after_displacement",
           "[mp_inventory_activity][disassembly_owned]" )
{
    reload_fixture fixture;
    set_time( calendar::turn_zero + 12_hours );
    npc &who = fixture.remote();
    bind_feedback_player( who, 'a', 701 );
    item_location original = disassembly_original( who );
    fixture.run( who, disassembly_request( fixture, who, { capture_disassembly( who, original, 1 ) } ) );
    REQUIRE( who.mind().activity );
    save_reload_activity( who );
    SECTION( "another_body_cannot_prepare_or_cancel_the_owners_claim" ) {
        npc &other = spawn_npc( { 61, 60 }, "test_talker" );
        clear_character( other, true );
        other.setpos( get_map(), who.pos_bub(), false );
        other.mind().activity = who.mind().activity;
        auto *copy = dynamic_cast<disassemble_activity_actor *>( other.mind().activity.actor.get() );
        REQUIRE( copy );
        disassembly_preparation choice;
        choice.source = original->uid().get_value();
        choice.placement = craft_placement::work_on_ground;
        CHECK_FALSE( copy->apply_preparation( other, choice ) );
        other.mind().activity.actor->do_turn( other.mind().activity, other );
        CHECK_FALSE( other.mind().activity );
        CHECK( activity_helpers::activity_item_owned_by( *original, who ) );
        CHECK( who.mind().activity );
    }
    SECTION( "moving_beyond_interaction_range_releases_the_original_claim" ) {
        who.setpos( get_map(), who.pos_bub() + tripoint( 4, 0, 0 ), false );
        fixture.run( who, fixture.request( who, "step" ) );
        CHECK_FALSE( who.mind().activity );
        CHECK_FALSE( activity_helpers::activity_item_owned_by( *original, who ) );
    }
    CHECK( original );
}


TEST_CASE( "client_disassembly_selects_without_wielding_consuming_or_claiming",
           "[mp_inventory_activity][disassembly_owned]" )
{
    reload_fixture fixture;
    set_time( calendar::turn_zero + 12_hours );
    avatar &who = get_avatar();
    item_location original = disassembly_original( who );
    cata_mp::set_client_mode( true );
    who.set_moves( 100 );
    const auto rng = rng_get_engine();
    REQUIRE( ccb::domains::character::disassemble( who,  original, false, true ) );
    CHECK( original );
    CHECK( cata_mp::inventory_activity_view( who.mind().activity ) );
    CHECK_FALSE( activity_helpers::activity_item_owned_by( *original, who ) );
    CHECK_FALSE( who.has_weapon() );
    CHECK( who.get_moves() == 0 );
    CHECK( g->multiplayer_session().client_inventory_activity.pending_request > 0 );
    CHECK( rng_get_engine() == rng );
}


TEST_CASE( "disassembly_publishes_workpiece_and_removed_mod_before_unwield_callbacks",
           "[mp_inventory_activity][disassembly_owned]" )
{
    reload_fixture fixture;
    set_time( calendar::turn_zero + 12_hours );
    npc &who = fixture.remote();
    bind_feedback_player( who, 'a', 701 );
    map &here = get_map();
    const auto position = who.pos_bub();
    who.set_wielded_item( item( itype_id( "test_rag_bundle" ) ) );
    item_location original = who.get_wielded_item();
    original->set_flag( flag_id( "RADIO_MOD" ) );
    const auto selection = capture_disassembly( who, original, 1 );
    fixture.run( who, disassembly_request( fixture, who, { selection } ) );
    REQUIRE( who.mind().activity );
    const bool retire = GENERATE( false, true );
    class on_unwield : public event_subscriber
    {
        public:
            using event_subscriber::notify;

            Character &who;
            bool retire;
            bool fired = false;
            on_unwield( Character &who, bool retire ) : who( who ), retire( retire ) {
                get_event_bus().subscribe( this );
            }
            void notify( const cata::event &event ) override {
                if( !fired && event.type() == event_type::character_wields_item &&
                    event.get<character_id>( "character" ) == who.getID() && !who.has_weapon() ) {
                    fired = true;
                    CHECK( salvage_count( nullptr, get_map(), who.pos_bub(), itype_id( "disassembly" ) ) == 1 );
                    CHECK( salvage_count( nullptr, get_map(), who.pos_bub(), itype_id( "radio_mod" ) ) == 1 );
                    if( retire ) {
                        g->remove_npc( who.getID() );
                    } else {
                        who.assign_activity( player_activity( activity_id( "ACT_WAIT" ), 100 ) );
                    }
                }
            }
    } events( who, retire );
    disassembly_preparation choice;
    choice.source = original->uid().get_value();
    choice.placement = craft_placement::work_on_ground;
    fixture.run( who, fixture.request( who, "choose", [&]( JsonOut & out ) {
        out.member( "disassembly_choice", choice );
    } ) );
    REQUIRE( events.fired );
    CHECK( salvage_count( nullptr, here, position, itype_id( "disassembly" ) ) == 1 );
    CHECK( salvage_count( nullptr, here, position, itype_id( "radio_mod" ) ) == 1 );
    for( const item &value : here.i_at( position ) ) {
        CHECK_FALSE( value.has_var( "activity_owner_id" ) );
        if( value.typeId() == itype_id( "disassembly" ) ) {
            CHECK_FALSE( value.components.only_item().has_flag( flag_id( "RADIO_MOD" ) ) );
        }
    }
    if( !retire ) {
        CHECK_FALSE( who.has_weapon() );
        CHECK( who.mind().activity.id() == activity_id( "ACT_WAIT" ) );
    }
    CHECK_FALSE( get_avatar().mind().activity );
}


TEST_CASE( "disassembly_drop_interruption_keeps_complete_native_yield_after_source_debit",
           "[mp_inventory_activity][disassembly_owned]" )
{
    reload_fixture fixture;
    set_time( calendar::turn_zero + 12_hours );
    npc &who = fixture.remote();
    bind_feedback_player( who, 'a', 701 );
    map &here = get_map();
    const auto position = who.pos_bub();
    item_location original = disassembly_original( who );
    item_location work = prepare_disassembly_work( fixture, who, original );
    work->item_counter = 10000000;
    itype &cotton = *const_cast<itype *>( item::find_type( itype_id( "cotton_patchwork" ) ) );
    const restore_on_out_of_scope restore_drop( cotton.drop_action );
    const bool retire = GENERATE( false, true );
    if( retire ) {
        who.set_value( "retire_disassembly", "yes" );
    }
    cotton.drop_action = use_function( "settled_disassembly", []( Character * actor, item *,
    const tripoint_bub_ms & position ) -> std::optional<int> {
        REQUIRE( actor );
        CHECK( actor->is_npc() );
        CHECK( salvage_count( nullptr, get_map(), position, itype_id( "disassembly" ) ) == 0 );
        CHECK( salvage_count( nullptr, get_map(), position, itype_id( "cotton_patchwork" ) ) == 100 );
        CHECK( salvage_count( nullptr, get_map(), position, itype_id( "string_36" ) ) == 1 );
        get_avatar().set_value( "disassembly_drop_callback", "yes" );
        if( actor->get_value( "retire_disassembly" ).str() == "yes" )
    {
        g->remove_npc( actor->getID() );
        } else
        {
            actor->assign_activity( player_activity( activity_id( "ACT_WAIT" ), 100 ) );
        }
        return std::nullopt;
    } );
    who.set_moves( 100 );
    fixture.run( who, fixture.request( who, "step" ) );
    CHECK( get_avatar().get_value( "disassembly_drop_callback" ).str() == "yes" );
    CHECK_FALSE( work );
    CHECK( salvage_count( nullptr, here, position, itype_id( "cotton_patchwork" ) ) == 100 );
    CHECK( salvage_count( nullptr, here, position, itype_id( "string_36" ) ) == 1 );
    if( !retire ) {
        CHECK( who.mind().activity.id() == activity_id( "ACT_WAIT" ) );
    }
    CHECK_FALSE( get_avatar().mind().activity );
}


TEST_CASE( "disassembly_liquid_components_save_and_fill_once_with_remainder_on_cancel",
           "[mp_inventory_activity][disassembly_owned]" )
{
    reload_fixture fixture;
    set_time( calendar::turn_zero + 12_hours );
    npc &who = fixture.remote();
    bind_feedback_player( who, 'a', 701 );
    map &here = get_map();
    const auto position = who.pos_bub();
    item_location original = disassembly_original( who );
    item water( itype_id( "water_clean" ), calendar::turn );
    water.charges = 8;
    original->components.add( water );
    item cotton( itype_id( "cotton_patchwork" ), calendar::turn );
    cotton.charges = 3;
    original->components.add( cotton );
    item_location work = prepare_disassembly_work( fixture, who, original );
    work->item_counter = 10000000;
    who.set_moves( 100 );
    const std::string finish = fixture.request( who, "step" );
    const std::string response = fixture.run( who, finish );
    REQUIRE_FALSE( work );
    fixture.run( who, finish );
    REQUIRE( who.mind().activity );
    auto *actor = dynamic_cast<disassemble_activity_actor *>( who.mind().activity.actor.get() );
    REQUIRE( actor );
    REQUIRE( actor->pending_liquid( who ) );
    const int64_t source = actor->pending_liquid( who )->uid().get_value();
    CHECK( actor->pending_liquid( who )->charges == 8 );
    const JsonValue value = json_loader::from_string( response );
    const JsonObject view = value.get_object();
    view.allow_omitted_members();
    CHECK( view.get_int64( "liquid_source_uid" ) == source );
    CHECK( salvage_count( nullptr, here, position, itype_id( "cotton_patchwork" ) ) == 3 );
    save_reload_activity( who );
    item_location bottle( map_cursor( get_map(), position ),
                          &here.add_item( position, item( itype_id( "bottle_plastic" ) ) ) );
    unload_liquid_choice choice;
    choice.source = source;
    choice.kind = LD_ITEM;
    choice.container = capture_item_source( who, bottle );
    who.set_moves( 100 );
    const std::string fill = fixture.request( who, "choose", [&]( JsonOut & out ) {
        out.member( "liquid", choice );
    } );
    fixture.run( who, fill );
    REQUIRE_FALSE( bottle->empty() );
    const int filled = bottle->only_item().charges;
    REQUIRE( filled > 0 );
    REQUIRE( filled < 8 );
    fixture.run( who, fill );
    CHECK( bottle->only_item().charges == filled );
    CHECK( salvage_count( nullptr, here, position, itype_id( "water_clean" ) ) == 8 - filled );
    save_reload_activity( who );
    who.set_moves( 0 );
    fixture.run( who, fixture.request( who, "cancel" ) );
    CHECK_FALSE( who.mind().activity );
    CHECK( salvage_count( nullptr, here, position, itype_id( "water_clean" ) ) + filled == 8 );
    CHECK_FALSE( get_avatar().mind().activity );
}


TEST_CASE( "remote_tree_chopping_waits_for_saved_owner_direction_then_finishes_once",
           "[mp_inventory_activity][chopping_owned]" )
{
    reload_fixture fixture;
    map &here = get_map();
    npc &who = fixture.remote();
    bind_feedback_player( who, 'a', 701 );
    auto tool = chopping_tool( who );
    const tripoint_bub_ms position( 61, 60, 0 );
    here.ter_set( position, ter_str_id( "t_tree" ) );
    const int host_moves = get_avatar().get_moves();
    fixture.run( who, chopping_request( fixture, who, tool, true, position ) );
    REQUIRE( who.mind().activity.id() == activity_id( "ACT_CHOP_TREE" ) );
    CHECK( who.mind().activity.moves_total == chopping_work_moves( who, *tool ) );
    save_reload_activity( who );
    who.mind().activity.moves_left = 1;
    who.set_moves( 1000 );
    const std::string pending = fixture.run( who, fixture.request( who, "step" ) );
    REQUIRE( who.mind().activity );
    const auto *tree = dynamic_cast<const chop_tree_activity_actor *>( who.mind().activity.actor.get() );
    REQUIRE( tree );
    CHECK( tree->pending_direction() );
    CHECK_FALSE( tree->ready_to_finish() );
    const JsonObject pending_view = json_loader::from_string( pending ).get_object();
    pending_view.allow_omitted_members();
    CHECK( pending_view.get_bool( "tree_direction_prompt" ) );
    CHECK( here.ter( position ) == ter_str_id( "t_tree" ) );
    save_reload_activity( who );
    const int moves = who.get_moves();
    for( const auto &direction : {
             tripoint_rel_ms::zero, tripoint_rel_ms( 2, 0, 0 ), tripoint_rel_ms( 1, 0, 1 ),
             tripoint_rel_ms( std::numeric_limits<int>::min(), 0, 0 )
         } ) {
        fixture.run( who, fixture.request( who, "choose", [&]( JsonOut & out ) {
            out.member( "tree_direction", direction );
        } ) );
        CHECK( who.mind().activity );
        CHECK( who.get_moves() == moves );
        CHECK( here.ter( position ) == ter_str_id( "t_tree" ) );
    }
    class tree_events : public event_subscriber
    {
            character_id owner;
        public:
            using event_subscriber::notify;

            int cuts = 0;
            explicit tree_events( const Character &who ) : owner( who.getID() ) {
                get_event_bus().subscribe( this );
            }
            void notify( const cata::event &event ) override {
                if( event.type() == event_type::cuts_tree ) {
                    CHECK( event.get<character_id>( "character" ) == owner );
                    ++cuts;
                }
            }
    } events( who );
    const std::string choice = fixture.request( who, "choose", [&]( JsonOut & out ) {
        out.member( "tree_direction", tripoint_rel_ms( 1, 0, 0 ) );
    } );
    fixture.run( who, choice );
    CHECK_FALSE( who.mind().activity );
    CHECK( events.cuts == 1 );
    CHECK( here.ter( position ) == ter_str_id( "t_stump" ) );
    who.assign_activity( player_activity( activity_id( "ACT_WAIT" ), 100 ) );
    fixture.run( who, choice );
    CHECK( events.cuts == 1 );
    CHECK( who.mind().activity.id() == activity_id( "ACT_WAIT" ) );
    CHECK( get_avatar().get_moves() == host_moves );
    CHECK_FALSE( get_avatar().mind().activity );
}


TEST_CASE( "saved_chopping_cancels_on_changed_surface_tool_operator_or_origin",
           "[mp_inventory_activity][chopping_owned]" )
{
    reload_fixture fixture;
    map &here = get_map();
    npc &who = fixture.remote();
    const bool tree = GENERATE( false, true );
    const std::string change = GENERATE( "surface", "tool", "operator", "origin" );
    auto tool = chopping_tool( who );
    const tripoint_bub_ms position( 61, 60, 0 );
    here.ter_set( position, ter_str_id( tree ? "t_tree" : "t_trunk" ) );
    fixture.run( who, chopping_request( fixture, who, tool, tree, position ) );
    REQUIRE( who.mind().activity );
    save_reload_activity( who );
    if( change == "surface" ) {
        here.ter_set( position, ter_str_id( "t_dirt" ) );
    } else if( change == "tool" ) {
        who.set_wielded_item( item( itype_id( "ax" ) ) );
    } else if( change == "origin" ) {
        who.setpos( here, tripoint_bub_ms( 60, 61, 0 ) );
    }
    who.mind().activity.moves_left = 0;
    who.set_moves( 100 );
    if( change == "operator" ) {
        avatar &other = get_avatar();
        other.setpos( here, who.pos_bub() );
        other.mind().activity = who.mind().activity;
        other.set_moves( 100 );
        other.mind().activity.do_turn( other );
        CHECK_FALSE( other.mind().activity );
        CHECK( who.mind().activity );
    } else {
        fixture.run( who, fixture.request( who, "step" ) );
        CHECK_FALSE( who.mind().activity );
    }
    CHECK( here.ter( position ) == ter_str_id( change == "surface" ? "t_dirt" :
            tree ? "t_tree" : "t_trunk" ) );
    CHECK( salvage_count( nullptr, here, position, itype_id( "log" ) ) == 0 );
}


TEST_CASE( "chopping_logs_publishes_native_yield_before_interrupted_drop_and_cannot_replay",
           "[mp_inventory_activity][chopping_owned]" )
{
    reload_fixture fixture;
    map &here = get_map();
    npc &who = fixture.remote();
    const bool retire = GENERATE( false, true );
    auto tool = chopping_tool( who );
    const tripoint_bub_ms position( 61, 60, 0 );
    here.ter_set( position, ter_str_id( "t_trunk" ) );
    fixture.run( who, chopping_request( fixture, who, tool, false, position ) );
    REQUIRE( who.mind().activity.id() == activity_id( "ACT_CHOP_LOGS" ) );
    save_reload_activity( who );
    who.set_value( "retire_chopper", retire ? "yes" : "no" );
    itype &log = *const_cast<itype *>( item::find_type( itype_id( "log" ) ) );
    const restore_on_out_of_scope restore_drop( log.drop_action );
    log.drop_action = use_function( "settled_chopping", []( Character * actor, item *,
    const tripoint_bub_ms & position ) -> std::optional<int> {
        REQUIRE( actor );
        CHECK( actor->is_npc() );
        CHECK( get_map().ter( position ) == ter_str_id( "t_dirt" ) );
        const int logs = salvage_count( nullptr, get_map(), position, itype_id( "log" ) );
        CHECK( logs >= 2 );
        CHECK( logs <= 3 );
        get_avatar().set_value( "chopping_drop_callback", std::to_string( logs ) );
        if( actor->get_value( "retire_chopper" ).str() == "yes" )
    {
        g->remove_npc( actor->getID() );
        } else
        {
            actor->assign_activity( player_activity( activity_id( "ACT_WAIT" ), 100 ) );
        }
        return std::nullopt;
    } );
    who.mind().activity.moves_left = 1;
    who.set_moves( 1000 );
    const std::string step = fixture.request( who, "step" );
    fixture.run( who, step );
    const int logs = salvage_count( nullptr, here, position, itype_id( "log" ) );
    CHECK( logs >= 2 );
    CHECK( logs <= 3 );
    CHECK( get_avatar().get_value( "chopping_drop_callback" ).str() == std::to_string( logs ) );
    CHECK( here.ter( position ) == ter_str_id( "t_dirt" ) );
    if( !retire ) {
        fixture.run( who, step );
        CHECK( salvage_count( nullptr, here, position, itype_id( "log" ) ) == logs );
        CHECK( who.mind().activity.id() == activity_id( "ACT_WAIT" ) );
    }
}


TEST_CASE( "zone_chopping_keeps_automatic_direction_and_client_entry_only_sends_selection",
           "[mp_inventory_activity][chopping_owned]" )
{
    reload_fixture fixture;
    map &here = get_map();
    const tripoint_bub_ms position( 61, 60, 0 );
    here.ter_set( position, ter_str_id( "t_tree" ) );
    SECTION( "automatic work uses the actual remote operator" ) {
        npc &who = fixture.remote();
        bind_feedback_player( who, 'a', 701 );
        auto tool = chopping_tool( who );
        REQUIRE( start_chopping_work( who, tool, here.get_abs( position ), true ) );
        who.mind().activity.moves_left = 1;
        who.set_moves( 1000 );
        fixture.run( who, fixture.request( who, "step" ) );
        CHECK_FALSE( who.mind().activity );
        CHECK( here.ter( position ) == ter_str_id( "t_stump" ) );
    }
    SECTION( "frontend does not cut or consume time" ) {
        avatar &who = get_avatar();
        who.setpos( here, tripoint_bub_ms( 60, 60, 0 ) );
        auto tool = chopping_tool( who );
        const auto rng = rng_get_engine();
        cata_mp::set_client_mode( true );
        std::string method = "CHOP_TREE";
        REQUIRE( cata_mp::client_activate_item( tool, method, here.get_abs( position ) ) );
        CHECK( here.ter( position ) == ter_str_id( "t_tree" ) );
        CHECK( who.get_moves() == 0 );
        CHECK( cata_mp::is_client_waiting_for_ack() );
        CHECK( rng_get_engine() == rng );
        CHECK( who.mind().activity.execution() == activity_execution::presentation );
        cata_mp::set_client_mode( false );
    }
}


TEST_CASE( "plank_work_spends_only_the_selected_log_once_and_retains_native_cancellation_cost",
           "[mp_inventory_activity][chopping_owned]" )
{
    reload_fixture fixture;
    npc &who = fixture.remote();
    auto tool = chopping_tool( who );
    item_location first = plank_log( who );
    item_location selected = plank_log( who );
    const lumber_selection choice{ capture_item_source( who, selected ), false };
    const int host_moves = get_avatar().get_moves();
    const std::string start = plank_request( fixture, who, tool, choice );
    fixture.run( who, start );
    REQUIRE( who.mind().activity.id() == activity_id( "ACT_CHOP_PLANKS" ) );
    CHECK( who.mind().activity.moves_total == to_moves<int>( 20_minutes ) );
    CHECK( first );
    CHECK_FALSE( selected );
    fixture.run( who, start );
    CHECK( first );
    save_reload_activity( who );
    who.set_moves( 0 );
    const std::string cancel = fixture.request( who, "cancel" );
    fixture.run( who, cancel );
    fixture.run( who, cancel );
    CHECK_FALSE( who.mind().activity );
    CHECK( salvage_count( nullptr, get_map(), who.pos_bub(), itype_id( "log" ) ) == 1 );
    CHECK( salvage_count( nullptr, get_map(), who.pos_bub(), itype_id( "2x4" ) ) == 0 );
    CHECK( get_avatar().get_moves() == host_moves );
}


TEST_CASE( "plank_choices_and_saved_work_do_not_adopt_another_source_or_operator",
           "[mp_inventory_activity][chopping_owned]" )
{
    reload_fixture fixture;
    map &here = get_map();
    npc &who = fixture.remote();
    auto tool = chopping_tool( who );
    const item_location log = plank_log( who );
    lumber_selection choice{ capture_item_source( who, log ), false };
    SECTION( "a missing log is rejected without spending the nearby one" ) {
        choice.log.path.back() += 1000000;
        fixture.run( who, plank_request( fixture, who, tool, choice ) );
        CHECK_FALSE( who.mind().activity );
        CHECK( log );
    }
    SECTION( "another character's log cannot be submitted as the operator's" ) {
        avatar &other = get_avatar();
        other.set_wielded_item( item( itype_id( "log" ) ) );
        const auto foreign = other.get_wielded_item();
        choice.log = capture_item_source( other, foreign );
        fixture.run( who, plank_request( fixture, who, tool, choice ) );
        CHECK_FALSE( who.mind().activity );
        CHECK( foreign );
        CHECK( log );
    }
    SECTION( "unrelated choices cannot be smuggled into lumber activation" ) {
        item_activation_choices selected;
        selected.lumber = choice;
        selected.radio = 1;
        CHECK_FALSE( execute_owned_item_activation( who, tool, "LUMBER", who.pos_abs(), false,
                false, selected ) );
        CHECK( log );
    }
    SECTION( "saved work cancels on source or owner displacement" ) {
        fixture.run( who, plank_request( fixture, who, tool, choice ) );
        REQUIRE( who.mind().activity );
        save_reload_activity( who );
        const std::string changed = GENERATE( "tool", "origin", "operator" );
        who.mind().activity.moves_left = 0;
        who.set_moves( 100 );
        if( changed == "operator" ) {
            avatar &other = get_avatar();
            other.setpos( here, who.pos_bub() );
            other.mind().activity = who.mind().activity;
            other.set_moves( 100 );
            other.mind().activity.do_turn( other );
            CHECK_FALSE( other.mind().activity );
            CHECK( who.mind().activity );
        } else {
            if( changed == "tool" ) {
                who.set_wielded_item( item( itype_id( "ax" ) ) );
            } else {
                who.setpos( here, who.pos_bub() + point::east );
            }
            fixture.run( who, fixture.request( who, "step" ) );
            CHECK_FALSE( who.mind().activity );
        }
        CHECK( salvage_count( nullptr, here, tripoint_bub_ms( 60, 60, 0 ), itype_id( "2x4" ) ) == 0 );
    }
}


TEST_CASE( "plank_completion_keeps_native_yields_when_drop_callbacks_replace_or_retire_the_operator",
           "[mp_inventory_activity][chopping_owned]" )
{
    reload_fixture fixture;
    map &here = get_map();
    npc &who = fixture.remote();
    const bool retire = GENERATE( false, true );
    auto tool = chopping_tool( who );
    const auto log = plank_log( who );
    fixture.run( who, plank_request( fixture, who, tool,
    { capture_item_source( who, log ), false } ) );
    REQUIRE( who.mind().activity );
    save_reload_activity( who );
    const auto position = who.pos_bub();
    const auto before_roll = rng_get_engine();
    int planks = normal_roll( 2 + who.get_skill_level( skill_id( "fabrication" ) ), 1 );
    const int waste = 10 - planks;
    const int scraps = rng( waste, waste * 3 );
    planks = std::max( 0, std::min( planks, 10 ) );
    rng_get_engine() = before_roll;
    get_avatar().set_value( "expected_planks", std::to_string( planks ) );
    get_avatar().set_value( "expected_splinters", std::to_string( std::max( 0, scraps ) ) );
    who.set_value( "retire_plank_worker", retire ? "yes" : "no" );
    itype &plank = *const_cast<itype *>( item::find_type( itype_id( "2x4" ) ) );
    itype &splinter = *const_cast<itype *>( item::find_type( itype_id( "splinter" ) ) );
    const restore_on_out_of_scope restore_plank( plank.drop_action );
    const restore_on_out_of_scope restore_splinter( splinter.drop_action );
    const use_function drop( "settled_planks", []( Character * actor, item *,
    const tripoint_bub_ms & position ) -> std::optional<int> {
        REQUIRE( actor );
        CHECK( salvage_count( nullptr, get_map(), position, itype_id( "log" ) ) == 0 );
        CHECK( std::to_string( salvage_count( nullptr, get_map(), position, itype_id( "2x4" ) ) ) ==
               get_avatar().get_value( "expected_planks" ).str() );
        CHECK( std::to_string( salvage_count( nullptr, get_map(), position, itype_id( "splinter" ) ) ) ==
               get_avatar().get_value( "expected_splinters" ).str() );
        get_avatar().set_value( "plank_drop_callback", "yes" );
        if( actor->get_value( "retire_plank_worker" ).str() == "yes" )
        {
            g->remove_npc( actor->getID() );
        } else
        {
            actor->assign_activity( player_activity( activity_id( "ACT_WAIT" ), 100 ) );
        }
        return std::nullopt;
    } );
    plank.drop_action = drop;
    splinter.drop_action = drop;
    // Invoke completion directly so the comparison uses the native yield rolls,
    // without unrelated turn processing consuming RNG before those two rolls.
    who.mind().activity.actor->finish( who.mind().activity, who );
    CHECK( get_avatar().get_value( "plank_drop_callback" ).str() == "yes" );
    CHECK( salvage_count( nullptr, here, position, itype_id( "2x4" ) ) == planks );
    CHECK( salvage_count( nullptr, here, position, itype_id( "splinter" ) ) == std::max( 0, scraps ) );
    if( !retire ) {
        CHECK( who.mind().activity.id() == activity_id( "ACT_WAIT" ) );
    }
}


TEST_CASE( "plank_native_entry_and_client_selection_share_the_original_ground_log_preference",
           "[mp_inventory_activity][chopping_owned]" )
{
    reload_fixture fixture;
    avatar &who = get_avatar();
    auto tool = chopping_tool( who );
    const auto log = plank_log( who );
    SECTION( "native tool activation starts paid work without another material menu" ) {
        who.invoke_item( tool.get_item(), "LUMBER" );
        REQUIRE( who.mind().activity.id() == activity_id( "ACT_CHOP_PLANKS" ) );
        CHECK_FALSE( log );
        who.mind().activity.moves_left = 1;
        who.set_moves( 1000 );
        who.mind().activity.do_turn( who );
        CHECK_FALSE( who.mind().activity );
        CHECK( salvage_count( nullptr, get_map(), who.pos_bub(), itype_id( "log" ) ) == 0 );
    }
    SECTION( "client sends the material identity without spending it" ) {
        const auto before = rng_get_engine();
        cata_mp::set_client_mode( true );
        std::string method = "LUMBER";
        REQUIRE( cata_mp::client_activate_item( tool, method ) );
        CHECK( log );
        CHECK( who.get_moves() == 0 );
        CHECK( cata_mp::is_client_waiting_for_ack() );
        CHECK( rng_get_engine() == before );
        CHECK( who.mind().activity.execution() == activity_execution::presentation );
        cata_mp::set_client_mode( false );
    }
    SECTION( "already-paid old saves can finish without spending another log" ) {
        JsonValue data = json_loader::from_string( R"({"moves":100})" );
        auto actor = chop_planks_activity_actor::deserialize( data );
        player_activity old( *actor );
        old.placement = who.pos_abs();
        who.assign_activity( old );
        REQUIRE( who.mind().activity );
        who.mind().activity.moves_left = 1;
        who.set_moves( 1000 );
        who.mind().activity.do_turn( who );
        CHECK_FALSE( who.mind().activity );
        CHECK( log );
    }
}


TEST_CASE( "plank_start_does_not_overwrite_an_activity_created_by_consuming_the_wielded_log",
           "[mp_inventory_activity][chopping_owned]" )
{
    reload_fixture fixture;
    npc &who = fixture.remote();
    REQUIRE( who.wear_item( item( itype_id( "debug_backpack" ) ), false ) );
    who.set_wielded_item( item( itype_id( "log" ) ) );
    const item_location log = who.get_wielded_item();
    item_location tool = who.i_add( item( itype_id( "ax" ) ), true, nullptr, nullptr, false, false );
    REQUIRE( tool );
    REQUIRE( tool.held_by( who ) );
    REQUIRE( log );
    REQUIRE( who.get_wielded_item() == log );
    who.set_moves( 100 );
    class replace_on_unwield : public event_subscriber
    {
            Character &owner;
        public:
            using event_subscriber::notify;

            bool called = false;
            explicit replace_on_unwield( Character &who ) : owner( who ) {
                get_event_bus().subscribe( this );
            }
            void notify( const cata::event &event ) override {
                if( event.type() == event_type::character_wields_item &&
                    event.get<character_id>( "character" ) == owner.getID() &&
                    !owner.get_wielded_item() ) {
                    called = true;
                    owner.assign_activity( player_activity( activity_id( "ACT_WAIT" ), 100 ) );
                }
            }
    } events( who );
    const std::string start = plank_request( fixture, who, tool,
    { capture_item_source( who, log ), false } );
    fixture.run( who, start );
    CHECK( events.called );
    CHECK_FALSE( log );
    CHECK( tool );
    CHECK( who.mind().activity.id() == activity_id( "ACT_WAIT" ) );
    fixture.run( who, start );
    CHECK( who.mind().activity.id() == activity_id( "ACT_WAIT" ) );
    CHECK( salvage_count( nullptr, get_map(), who.pos_bub(), itype_id( "2x4" ) ) == 0 );
}


TEST_CASE( "tilling_uses_the_requesting_operator_and_original_ground_after_save",
           "[mp_inventory_activity][tilling_owned]" )
{
    reload_fixture fixture;
    map &here = get_map();
    npc &who = fixture.remote();
    who.set_wielded_item( item( itype_id( "shovel" ) ) );
    const auto tool = who.get_wielded_item();
    const bool greenhouse = GENERATE( false, true );
    const tripoint_bub_ms position( 61, 60, 0 );
    here.ter_set( position, ter_str_id( greenhouse ? "t_greenhouse" : "t_dirt" ) );
    const int host_moves = get_avatar().get_moves();
    const auto request = fixture.request( who, "start", [&]( JsonOut & out ) {
        out.member( "kind", "item_use" );
        out.member( "source", capture_item_source( who, tool ) );
        out.member( "item_type", tool->typeId() );
        out.member( "method", "MAKEMOUND" );
        out.member( "target", here.get_abs( position ) );
    } );
    fixture.run( who, request );
    REQUIRE( who.mind().activity.id() == activity_id( "ACT_CHURN" ) );
    CHECK( who.mind().activity.moves_total == 18000 );
    save_reload_activity( who );
    SECTION( "complete and replay" ) {
        who.mind().activity.moves_left = 1;
        who.set_moves( 1000 );
        const auto step = fixture.request( who, "step" );
        fixture.run( who, step );
        CHECK_FALSE( who.mind().activity );
        CHECK( here.ter( position ) == ter_str_id( greenhouse ? "t_greenhouse_tilled" : "t_dirtmound" ) );
        here.ter_set( position, ter_str_id( "t_pavement" ) );
        fixture.run( who, step );
        CHECK( here.ter( position ) == ter_str_id( "t_pavement" ) );
    }
    SECTION( "replaced ground is not overwritten by completed work" ) {
        here.ter_set( position, ter_str_id( "t_pavement" ) );
        who.mind().activity.moves_left = 0;
        who.set_moves( 100 );
        fixture.run( who, fixture.request( who, "step" ) );
        CHECK_FALSE( who.mind().activity );
        CHECK( here.ter( position ) == ter_str_id( "t_pavement" ) );
    }
    CHECK( get_avatar().get_moves() == host_moves );
    CHECK_FALSE( get_avatar().mind().activity );
}


TEST_CASE( "automatic_tilling_rechecks_native_capability_and_client_tilling_only_sends_a_target",
           "[mp_inventory_activity][tilling_owned]" )
{
    reload_fixture fixture;
    map &here = get_map();
    const tripoint_bub_ms position( 61, 60, 0 );
    here.ter_set( position, ter_str_id( "t_dirt" ) );
    SECTION( "automated work retains the native tool-independent DIG capability check" ) {
        npc &who = fixture.remote();
        who.set_wielded_item( item( itype_id( "shovel" ) ) );
        REQUIRE( start_tilling_work( who, item_location(), here.get_abs( position ), true ) );
        save_reload_activity( who );
        const bool lose_quality = GENERATE( false, true );
        if( lose_quality ) {
            who.set_wielded_item( item( itype_id( "rock" ) ) );
        }
        who.mind().activity.moves_left = 1;
        who.set_moves( 100 );
        fixture.run( who, fixture.request( who, "step" ) );
        CHECK_FALSE( who.mind().activity );
        CHECK( here.ter( position ) == ter_str_id( lose_quality ? "t_dirt" : "t_dirtmound" ) );
    }
    SECTION( "frontend neither changes soil nor starts native work" ) {
        avatar &who = get_avatar();
        who.setpos( here, tripoint_bub_ms( 60, 60, 0 ) );
        who.set_wielded_item( item( itype_id( "shovel" ) ) );
        who.set_moves( 100 );
        const auto tool = who.get_wielded_item();
        const auto rng = rng_get_engine();
        cata_mp::set_client_mode( true );
        std::string method = "MAKEMOUND";
        REQUIRE( cata_mp::client_activate_item( tool, method, here.get_abs( position ) ) );
        CHECK( here.ter( position ) == ter_str_id( "t_dirt" ) );
        CHECK( who.get_moves() == 0 );
        const auto pending = g->multiplayer_session().client_inventory_activity.pending_request;
        REQUIRE( pending > 0 );
        REQUIRE( cata_mp::client_activate_item( tool, method, here.get_abs( position ) ) );
        CHECK( g->multiplayer_session().client_inventory_activity.pending_request == pending );
        CHECK( rng_get_engine() == rng );
        CHECK( who.mind().activity.execution() == activity_execution::presentation );
        cata_mp::set_client_mode( false );
    }
}
