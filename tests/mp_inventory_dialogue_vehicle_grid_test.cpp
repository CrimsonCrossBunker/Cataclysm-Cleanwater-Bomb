#include "mp_inventory_test_helpers.h"

using namespace mp_inventory_test;


TEST_CASE( "kill_statistics_projection_is_private_and_changes_only_when_needed",
           "[multiplayer][mission]" )
{
    reload_fixture fixture;
    npc &remote = fixture.remote();
    npc &other = spawn_npc( point_bub_ms( 64, 62 ), "test_talker" );
    auto &first = bind_feedback_player( remote, 'a', 701 );
    auto &second = bind_feedback_player( other, 'b', 702 );
    const mtype_id killed( "mon_zombie" );
    ccb::domains::character::get_kill_statistics( get_avatar() ).reset( { { killed, 8 } }, {} );
    ccb::domains::character::get_kill_statistics( remote ).reset( { { killed, 2 } }, {} );
    ccb::domains::character::get_kill_statistics( other ).reset( { { killed, 5 } }, {} );
    remote.identity().kill_xp = 33;
    const auto read_count = []( const JsonObject & frame ) {
        const JsonObject tracker = frame.get_object( "kill_tracker" );
        tracker.allow_omitted_members();
        return tracker.get_object( "kills" ).get_int( "mon_zombie" );
    };
    const auto read_xp = []( const JsonObject & frame ) {
        const JsonObject turn = frame.get_object( "character_turn" );
        turn.allow_omitted_members();
        return turn.get_int( "kill_xp" );
    };
    const JsonObject first_frame = json_loader::from_string(
                                       cata_mp::serialize_remote_player_state( first ) ).get_object();
    first_frame.allow_omitted_members();
    CHECK( read_count( first_frame ) == 2 );
    CHECK( read_xp( first_frame ) == 33 );
    const JsonObject second_frame = json_loader::from_string(
                                        cata_mp::serialize_remote_player_state( second ) ).get_object();
    second_frame.allow_omitted_members();
    CHECK( read_count( second_frame ) == 5 );
    remote.identity().kill_xp = 34; // Other native effects can award XP without a kill.
    const JsonObject unchanged = json_loader::from_string(
                                     cata_mp::serialize_remote_player_state( first ) ).get_object();
    unchanged.allow_omitted_members();
    CHECK_FALSE( unchanged.has_member( "kill_tracker" ) );
    CHECK( read_xp( unchanged ) == 34 );
    ccb::domains::character::get_kill_statistics( remote ).record_monster( killed );
    const JsonObject changed = json_loader::from_string(
                                   cata_mp::serialize_remote_player_state( first ) ).get_object();
    changed.allow_omitted_members();
    CHECK( read_count( changed ) == 3 );
    const JsonObject other_unchanged = json_loader::from_string(
                                           cata_mp::serialize_remote_player_state( second ) ).get_object();
    other_unchanged.allow_omitted_members();
    CHECK_FALSE( other_unchanged.has_member( "kill_tracker" ) );
    CHECK( ccb::domains::character::get_kill_statistics( get_avatar() ).kill_count( killed ) == 8 );
}


TEST_CASE( "farming_requests_spend_the_operator_resources_and_reject_stale_or_replayed_choices",
           "[mp_inventory_activity][plant]" )
{
    reload_fixture fixture;
    npc &remote = fixture.remote();
    avatar &host = get_avatar();
    map &here = get_map();
    const tripoint_bub_ms plot = remote.pos_bub() + tripoint::east;
    const itype_id seed_type( "test_seed_eoc" );
    const itype_id clean_water( "water_clean" );
    const itype_id fertilizer_type( "fertilizer_commercial" );
    here.add_item( plot, item( seed_type ) );
    here.furn_set( plot, furn_str_id( "f_planter_seed" ) );
    item bottle( itype_id( "bottle_plastic" ) );
    REQUIRE( bottle.put_in( item( clean_water, calendar::turn, 2 ),
                            pocket_type::CONTAINER ).success() );
    remote.i_add( bottle );
    host.i_add( bottle );
    const auto choice = capture_farming_command( remote, here, here.get_abs( plot ),
        farming_action::water );
    REQUIRE( choice.seed );
    const auto encode = [&]( const farming_command & command ) {
        return fixture.request( remote, "start", [&]( JsonOut & out ) {
            out.member( "kind", "farming" );
            out.member( "farm", command );
        } );
    };
    remote.set_moves( 100 );
    SECTION( "accepted_request_and_duplicate" ) {
        const std::string request = encode( choice );
        fixture.run( remote, request );
        CHECK( remote.charges_of( clean_water ) == 1 );
        CHECK( host.charges_of( clean_water ) == 2 );
        REQUIRE( iexamine::get_seed_at( here, plot ) );
        const int watered = iexamine::get_plant_water( *iexamine::get_seed_at( here, plot ) );
        CHECK( watered > 0 );
        fixture.run( remote, request );
        CHECK( remote.charges_of( clean_water ) == 1 );
        CHECK( iexamine::get_plant_water( *iexamine::get_seed_at( here, plot ) ) == watered );
    }
    SECTION( "same_type_replacement_is_a_different_crop" ) {
        here.i_clear( plot );
        here.add_item( plot, item( seed_type ) );
        fixture.run( remote, encode( choice ) );
        CHECK( remote.charges_of( clean_water ) == 2 );
        CHECK( iexamine::get_plant_water( *iexamine::get_seed_at( here, plot ) ) == 0 );
    }
    SECTION( "unauthorized_request_is_inert" ) {
        fixture.run( remote, encode( choice ), false );
        CHECK( remote.charges_of( clean_water ) == 2 );
        CHECK( iexamine::get_plant_water( *iexamine::get_seed_at( here, plot ) ) == 0 );
    }
    SECTION( "fertilizing_starts_an_authoritative_activity_without_host_ui" ) {
        item fertilizer( fertilizer_type );
        fertilizer.charges = 2;
        remote.i_add( fertilizer );
        farming_command fertilize = choice;
        fertilize.action = farming_action::fertilize;
        fertilize.material = fertilizer_type;
        remote.set_moves( 100 );
        fixture.run( remote, encode( fertilize ) );
        REQUIRE( remote.mind().activity.id() == activity_id( "ACT_FERTILIZE_PLANT" ) );
        CHECK( remote.mind().activity.execution() == activity_execution::authoritative );
        CHECK_FALSE( host.mind().activity );
        remote.mind().activity.actor->finish( remote.mind().activity, remote );
        CHECK( remote.charges_of( fertilizer_type ) == 1 );
        CHECK( iexamine::is_plant_fertilized( *iexamine::get_seed_at( here, plot ) ) );
    }
}


TEST_CASE( "wild_plant_requests_create_owned_work_and_reject_replayed_or_stale_targets",
           "[mp_inventory_activity][plant][forage]" )
{
    reload_fixture fixture;
    npc &remote = fixture.remote();
    avatar &host = get_avatar();
    map &here = get_map();
    const tripoint_bub_ms plot = remote.pos_bub() + tripoint::east;
    here.ter_set( plot, ter_str_id( "t_underbrush" ) );
    const auto choice = capture_farming_command( remote, here, here.get_abs( plot ),
        farming_action::forage );
    const std::string request = fixture.request( remote, "start", [&]( JsonOut & out ) {
        out.member( "kind", "farming" );
        out.member( "farm", choice );
    } );
    SECTION( "request_creates_only_the_remote_activity_and_duplicate_does_not_restart_it" ) {
        fixture.run( remote, request );
        REQUIRE( remote.mind().activity.id() == activity_id( "ACT_FORAGE" ) );
        CHECK( remote.mind().activity.execution() == activity_execution::authoritative );
        CHECK_FALSE( host.mind().activity );
        const auto generation = remote.mind().activity.identity_generation();
        const auto random_before = rng_get_engine();
        fixture.run( remote, request );
        CHECK( remote.mind().activity.identity_generation() == generation );
        CHECK( rng_get_engine() == random_before );
        remote.mind().activity.actor->finish( remote.mind().activity, remote );
        CHECK( here.ter( plot ) != ter_str_id( "t_underbrush" ) );
        CHECK_FALSE( host.mind().activity );
    }
    SECTION( "changed_surface_is_rejected_before_any_work_or_random_draw" ) {
        here.ter_set( plot, ter_str_id( "t_dirt" ) );
        const auto random_before = rng_get_engine();
        fixture.run( remote, request );
        CHECK_FALSE( remote.mind().activity );
        CHECK( here.ter( plot ) == ter_str_id( "t_dirt" ) );
        CHECK( rng_get_engine() == random_before );
    }
    SECTION( "an_unauthorized_request_cannot_start_native_foraging" ) {
        fixture.run( remote, request, false );
        CHECK_FALSE( remote.mind().activity );
        CHECK_FALSE( host.mind().activity );
        CHECK( here.ter( plot ) == ter_str_id( "t_underbrush" ) );
    }
}


TEST_CASE( "special_vegetation_requests_settle_the_remote_choice_only_once",
           "[mp_inventory_activity][plant][ownership]" )
{
    reload_fixture fixture;
    npc &remote = fixture.remote();
    avatar &host = get_avatar();
    map &here = get_map();
    host.setpos( here, remote.pos_bub() + tripoint( 5, 0, 0 ) );
    const tripoint_bub_ms plot = remote.pos_bub() + tripoint::east;
    SECTION( "nectar_choice_transfers_effects_and_cost_without_picking_the_flower" ) {
        const trait_id proboscis( "PROBOSCIS" );
        remote.set_mutation( proboscis );
        remote.activate_mutation( proboscis );
        remote.set_hunger( 100 );
        REQUIRE( iexamine_helper::can_drink_nectar( remote ) );
        here.furn_set( plot, furn_str_id( "f_flower_marloss" ) );
        farming_command choice = capture_farming_command( remote, here, here.get_abs( plot ),
            farming_action::flower );
        choice.drink = true;
        choice.pick = false;
        remote.set_moves( 100 );
        const std::string request = fixture.request( remote, "start", [&]( JsonOut & out ) {
            out.member( "kind", "farming" );
            out.member( "farm", choice );
        } );
        fixture.run( remote, request );
        const efftype_id teleglow( "teleglow" );
        CHECK( remote.get_moves() == 100 - to_moves<int>( 30_seconds ) );
        CHECK( remote.get_effect_dur( teleglow ) == 10_minutes );
        CHECK_FALSE( host.has_effect( teleglow ) );
        CHECK( here.furn( plot ) == furn_str_id( "f_flower_marloss" ) );
        CHECK( here.i_at( remote.pos_bub() ).empty() );
        const int moves_after = remote.get_moves();
        const auto random_after = rng_get_engine();
        fixture.run( remote, request );
        CHECK( remote.get_moves() == moves_after );
        CHECK( rng_get_engine() == random_after );
    }
    SECTION( "fungal_flower_is_removed_before_native_spores_and_cannot_be_replayed" ) {
        here.furn_set( plot, furn_str_id( "f_flower_fungal" ) );
        const auto choice = capture_farming_command( remote, here, here.get_abs( plot ),
            farming_action::fungus );
        const std::string request = fixture.request( remote, "start", [&]( JsonOut & out ) {
            out.member( "kind", "farming" );
            out.member( "farm", choice );
        } );
        fixture.run( remote, request );
        CHECK_FALSE( here.has_furn( plot ) );
        CHECK( remote.get_moves() == 100 - to_moves<int>( 1_seconds ) / 2 );
        CHECK_FALSE( host.has_effect( efftype_id( "spores" ) ) );
        const auto random_after = rng_get_engine();
        fixture.run( remote, request );
        CHECK( rng_get_engine() == random_after );
        CHECK( remote.get_moves() == 100 - to_moves<int>( 1_seconds ) / 2 );
    }
}



TEST_CASE( "maple_requests_refresh_selected_supplies_and_sap_destination",
           "[mp_inventory_activity][plant][maple][ownership]" )
{
    reload_fixture fixture;
    npc &remote = fixture.remote();
    avatar &host = get_avatar();
    map &here = get_map();
    host.setpos( here, remote.pos_bub() + tripoint( 5, 0, 0 ) );
    const tripoint_bub_ms tree = remote.pos_bub() + tripoint::east;
    const tripoint_bub_ms supply = remote.pos_bub() + tripoint::west;
    const tripoint_bub_ms destination = remote.pos_bub() + tripoint::north;
    here.ter_set( tree, ter_str_id( "t_tree_maple_tapped" ) );
    ccb::domains::maps::add_item_unprocessed( here,  tree, item( itype_id( "tree_spile" ) ) );
    item &bottle = ccb::domains::maps::add_item_unprocessed( here,  supply, item( itype_id( "bottle_plastic" ) ) );
    item_location selected( map_cursor( get_map(), supply ), &bottle );
    auto choice = capture_farming_command( remote, here, here.get_abs( tree ),
                                           farming_action::maple_add_container );
    const auto before = inspect_maple_tree( here, here.get_abs( tree ) );
    REQUIRE( before.tap );
    choice.tap = capture_item_source( remote, before.tap );
    choice.container = capture_item_source( remote, selected );
    const int handling_cost = ccb::domains::character::item_handling_cost( remote,  *selected );
    const std::string add = fixture.request( remote, "start", [&]( JsonOut & out ) {
        out.member( "kind", "farming" );
        out.member( "farm", choice );
    } );
    fixture.run( remote, add );
    REQUIRE( here.i_at( supply ).empty() );
    auto installed = inspect_maple_tree( here, here.get_abs( tree ) );
    REQUIRE( installed.container );
    CHECK( remote.get_moves() == 100 - handling_cost );
    CHECK( std::find( fixture.reload.changed_tiles.begin(), fixture.reload.changed_tiles.end(),
                      here.get_abs( supply ) ) != fixture.reload.changed_tiles.end() );
    fixture.run( remote, add );
    CHECK( here.i_at( tree ).size() == 2 );
    CHECK( remote.get_moves() == 100 - handling_cost );

    // A second, freshly submitted selection cannot install another container.
    item &competitor = ccb::domains::maps::add_item_unprocessed( here,  supply, item( itype_id( "bottle_plastic" ) ) );
    item_location competing( map_cursor( get_map(), supply ), &competitor );
    choice.container = capture_item_source( remote, competing );
    remote.set_moves( 100 );
    fixture.run( remote, fixture.request( remote, "start", [&]( JsonOut & out ) {
        out.member( "kind", "farming" );
        out.member( "farm", choice );
    } ) );
    REQUIRE( competing );
    CHECK( remote.get_moves() == 100 );
    CHECK( here.i_at( tree ).size() == 2 );

    item sap( itype_id( "maple_sap" ), calendar::turn, 2 );
    REQUIRE( ccb::domains::items::fill_with( *(installed.container),  sap, 2, true ) == 2 );
    const auto filled = inspect_maple_tree( here, here.get_abs( tree ) );
    REQUIRE( filled.sap );
    item &receiver = ccb::domains::maps::add_item_unprocessed( here,  destination, item( itype_id( "bottle_plastic" ) ) );
    item_location receiver_location( map_cursor( get_map(), destination ), &receiver );
    choice.action = farming_action::maple_sap;
    choice.container = capture_item_source( remote, filled.container );
    unload_liquid_choice liquid;
    liquid.source = filled.sap->uid().get_value();
    liquid.kind = LD_ITEM;
    liquid.container = capture_item_source( remote, receiver_location );
    choice.sap_destination = liquid;
    const std::string collect = fixture.request( remote, "start", [&]( JsonOut & out ) {
        out.member( "kind", "farming" );
        out.member( "farm", choice );
    } );
    fixture.run( remote, collect );
    CHECK_FALSE( inspect_maple_tree( here, here.get_abs( tree ) ).sap );
    CHECK( receiver.charges_of( itype_id( "maple_sap" ) ) == 2 );
    CHECK( remote.get_moves() == 0 );
    CHECK( std::find( fixture.reload.changed_tiles.begin(), fixture.reload.changed_tiles.end(),
                      here.get_abs( destination ) ) != fixture.reload.changed_tiles.end() );
    fixture.run( remote, collect );
    CHECK( receiver.charges_of( itype_id( "maple_sap" ) ) == 2 );
    CHECK( remote.get_moves() == 0 );
}


TEST_CASE( "server_owned_dialogue_session_drives_mission_assignment_and_synchronizes_views",
           "[mp_inventory_activity][dialogue][mission]" )
{
    reload_fixture fixture;
    npc &remote = fixture.remote();
    avatar &host = get_avatar();
    map &here = get_map();
    ccb::domains::character::reset_all_missions( host );
    ccb::domains::character::reset_all_missions( remote );
    get_missions().clear_all();
    const on_out_of_scope cleanup_missions( [&]() {
        ccb::domains::character::reset_all_missions( remote );
        ccb::domains::character::reset_all_missions( host );
        get_missions().clear_all();
    } );

    npc &provider = spawn_npc( { 60, 61 }, "test_talker" );
    provider.setpos( here, remote.pos_bub() + tripoint::east );
    provider.set_hunger( 0 );
    provider.set_thirst( 0 );
    provider.set_sleepiness( 0 );
    provider.set_mutation( trait_id( "WEB_WEAVER" ) );
    provider.chatbin.first_topic = "TALK_MISSION_LIST";

    const mission_type_id test_mission_id( "TEST_MISSION_GENERIC_REWARD" );
    mission_type &definition = const_cast<mission_type &>( test_mission_id.obj() );
    const restore_on_out_of_scope restore_start( definition.start );
    const restore_on_out_of_scope restore_dialogue( definition.dialogue );
    definition.start = []( mission *, Character & ) {};
    definition.dialogue["offer"] = to_translation( "Please help me with this task." );
    definition.dialogue["accepted"] = to_translation( "Thank you for helping." );
    mission *task = get_missions().reserve_new( test_mission_id, provider.getID() );
    REQUIRE( task != nullptr );
    provider.chatbin.missions = { task };
    const uint64_t initial_generation = task->identity_generation();

    std::ostringstream npc_view_stream;
    JsonOut npc_view_out( npc_view_stream );
    std::string cached_appearance;
    cata_mp::write_npc_view( npc_view_out, provider, remote, cached_appearance );
    const JsonValue parsed_npc = json_loader::from_string( npc_view_stream.str() );
    auto &replica_ptr = g->multiplayer_session().client_npc_views[provider.getID()];
    replica_ptr = std::make_unique<cata_mp::npc_view>();
    cata_mp::npc_view &replica_entry = *replica_ptr;
    replica_entry.host_id = provider.getID();
    cata_mp::apply_npc_view( parsed_npc.get_object(), replica_entry );
    npc *replica_actor = replica_entry.actor.retained( g->npc_lifetimes() );
    REQUIRE( replica_actor != nullptr );
    CHECK_FALSE( cata_mp::is_player_proxy( *replica_actor ) );
    CHECK( cata_mp::host_npc_identity( *replica_actor ) == provider.getID() );
    cata_mp::remove_npc_view( replica_entry );
    g->multiplayer_session().client_npc_views.clear();

    const std::string start_req = fixture.request( remote, "start", [&]( JsonOut & out ) {
        out.member( "kind", "dialogue" );
        out.member( "target_npc", provider.getID().get_value() );
        out.member( "target", provider.pos_abs() );
    } );
    const std::string start_reply = fixture.run( remote, start_req );
    REQUIRE( fixture.reload.dialogue_session != nullptr );
    JsonValue start_val = json_loader::from_string( start_reply );
    JsonObject start_obj = start_val.get_object();
    start_obj.allow_omitted_members();
    const std::string activity_id = start_obj.get_string( "activity" );
    CHECK( activity_id == "dialogue:1" );
    REQUIRE( start_obj.has_object( "dialogue_prompt" ) );
    cata_mp::dialogue_view_prompt prompt1;
    start_obj.read( "dialogue_prompt", prompt1, true );
    CHECK( prompt1.session_id == 1 );
    CHECK( prompt1.response_revision > 0 );
    REQUIRE_FALSE( prompt1.options.empty() );
    CHECK( prompt1.options.front().text == "Tell me about it." );
    CHECK( prompt1.options.front().selectable );

    const std::string opinion_req = fixture.request( remote, "choose", [&]( JsonOut & out ) {
        out.member( "dialogue_session", static_cast<int64_t>( prompt1.session_id ) );
        out.member( "response_revision", static_cast<int64_t>( prompt1.response_revision ) );
        out.member( "special_action", "CHECK_OPINION" );
    }, activity_id );
    const std::string opinion_reply = fixture.run( remote, opinion_req );
    REQUIRE( fixture.reload.dialogue_session != nullptr );
    JsonValue opinion_val = json_loader::from_string( opinion_reply );
    JsonObject opinion_obj = opinion_val.get_object();
    opinion_obj.allow_omitted_members();
    cata_mp::dialogue_view_prompt opinion_prompt;
    opinion_obj.read( "dialogue_prompt", opinion_prompt, true );
    CHECK( opinion_prompt.response_revision > prompt1.response_revision );
    REQUIRE_FALSE( opinion_prompt.options.empty() );

    const std::string back_req = fixture.request( remote, "choose", [&]( JsonOut & out ) {
        out.member( "dialogue_session", static_cast<int64_t>( opinion_prompt.session_id ) );
        out.member( "response_revision", static_cast<int64_t>( opinion_prompt.response_revision ) );
        out.member( "response_index", 0 );
    }, activity_id );
    const std::string back_reply = fixture.run( remote, back_req );
    JsonValue back_val = json_loader::from_string( back_reply );
    JsonObject back_obj = back_val.get_object();
    back_obj.allow_omitted_members();
    cata_mp::dialogue_view_prompt list_prompt;
    back_obj.read( "dialogue_prompt", list_prompt, true );
    REQUIRE_FALSE( list_prompt.options.empty() );
    CHECK( list_prompt.options.front().text == "Tell me about it." );

    const std::string offer_req = fixture.request( remote, "choose", [&]( JsonOut & out ) {
        out.member( "dialogue_session", static_cast<int64_t>( list_prompt.session_id ) );
        out.member( "response_revision", static_cast<int64_t>( list_prompt.response_revision ) );
        out.member( "response_index", 0 );
    }, activity_id );
    const std::string offer_reply = fixture.run( remote, offer_req );
    JsonValue offer_val = json_loader::from_string( offer_reply );
    JsonObject offer_obj = offer_val.get_object();
    offer_obj.allow_omitted_members();
    cata_mp::dialogue_view_prompt offer_prompt;
    offer_obj.read( "dialogue_prompt", offer_prompt, true );
    REQUIRE_FALSE( offer_prompt.options.empty() );
    CHECK( offer_prompt.options.front().text == "I'll do it!" );

    const std::string accept_req = fixture.request( remote, "choose", [&]( JsonOut & out ) {
        out.member( "dialogue_session", static_cast<int64_t>( offer_prompt.session_id ) );
        out.member( "response_revision", static_cast<int64_t>( offer_prompt.response_revision ) );
        out.member( "response_index", 0 );
    }, activity_id );
    const std::string accept_reply = fixture.run( remote, accept_req );
    CHECK( task->get_assigned_player_id() == remote.getID() );
    CHECK( remote.get_active_missions() == std::vector<mission *> { task } );
    CHECK( host.get_active_missions().empty() );

    JsonValue accept_val = json_loader::from_string( accept_reply );
    JsonObject accept_obj = accept_val.get_object();
    accept_obj.allow_omitted_members();
    REQUIRE( accept_obj.has_object( "missions" ) );
    cata_mp::apply_mission_view( accept_obj.get_object( "missions" ), host );
    CHECK( host.get_active_missions() == std::vector<mission *> { task } );
    CHECK( task->identity_generation() == initial_generation );

    cata_mp::dialogue_view_prompt accepted_prompt;
    accept_obj.read( "dialogue_prompt", accepted_prompt, true );
    const auto done_it = std::find_if( accepted_prompt.options.begin(), accepted_prompt.options.end(),
    []( const cata_mp::dialogue_view_option & opt ) {
        return opt.quit_candidate;
    } );
    REQUIRE( done_it != accepted_prompt.options.end() );
    const int done_index = static_cast<int>( std::distance( accepted_prompt.options.begin(),
        done_it ) );
    const std::string done_req = fixture.request( remote, "choose", [&]( JsonOut & out ) {
        out.member( "dialogue_session", static_cast<int64_t>( accepted_prompt.session_id ) );
        out.member( "response_revision", static_cast<int64_t>( accepted_prompt.response_revision ) );
        out.member( "response_index", done_index );
    }, activity_id );
    const std::string done_reply = fixture.run( remote, done_req );
    CHECK( fixture.reload.dialogue_session == nullptr );
    JsonValue done_val = json_loader::from_string( done_reply );
    JsonObject done_obj = done_val.get_object();
    done_obj.allow_omitted_members();
    CHECK( done_obj.get_string( "activity" ).empty() );
    CHECK_FALSE( done_obj.has_object( "dialogue_prompt" ) );
}


TEST_CASE( "server_owned_dialogue_trade_requotes_before_moving_stock",
           "[mp_inventory_activity][dialogue][trade]" )
{
    reload_fixture fixture;
    npc &remote = fixture.remote();
    const auto control = g->player_controls().claim(
                             cata_mp::player_id( std::string( 32, 'b' ) ), remote );
    REQUIRE( control.get() == &remote );
    REQUIRE( remote.wear_item( item( itype_id( "debug_backpack" ) ), false ) );
    map &here = get_map();
    npc &merchant = spawn_npc( { 61, 60 }, "test_npc_trader" );
    merchant.setpos( here, remote.pos_bub() + tripoint::east );
    merchant.set_hunger( 0 );
    merchant.set_thirst( 0 );
    merchant.set_sleepiness( 0 );
    merchant.set_mutation( trait_id( "WEB_WEAVER" ) );
    merchant.chatbin.first_topic = "TALK_TEST_FACTION_TRUST";
    merchant.op_of_u.owed = 84;
    merchant.opinion_of( remote.getID() ).owed = 5000;
    remote.set_value( "bool_test_tools_access", "yes" );
    const tripoint_bub_ms stock_tile = merchant.pos_bub();
    const tripoint_abs_ms stock_position = here.get_abs( stock_tile );
    REQUIRE( get_zone_manager().add( "Test shop stock", zone_type_id( "LOOT_UNSORTED" ),
            merchant.get_fac_id(), false, true, stock_position, stock_position ) );
    merchant.shop_restock();

    const itype_id hammer( "hammer" );
    item stock( hammer );
    stock.set_owner( merchant );
    item &listed = here.add_item_or_charges( stock_tile, stock );
    REQUIRE_FALSE( listed.is_null() );
    const int64_t stock_id = listed.uid().get_value();
    item_location source( map_cursor( get_map(), here.get_abs( stock_tile ) ), &listed );
    const int old_count = source->count();

    const auto read_prompt = []( const std::string & reply ) {
        const JsonValue parsed = json_loader::from_string( reply );
        JsonObject result = parsed.get_object();
        result.allow_omitted_members();
        cata_mp::dialogue_view_prompt prompt;
        REQUIRE( result.read( "dialogue_prompt", prompt, true ) );
        return prompt;
    };
    const auto dialogue = read_prompt( fixture.run( remote, fixture.request( remote, "start",
    [&]( JsonOut & out ) {
        out.member( "kind", "dialogue" );
        out.member( "target_npc", merchant.getID().get_value() );
    } ) ) );
    const auto option = std::find_if( dialogue.options.begin(), dialogue.options.end(),
    []( const cata_mp::dialogue_view_option & entry ) {
        return entry.text == "Start trade.";
    } );
    REQUIRE( option != dialogue.options.end() );
    REQUIRE( option->selectable );
    const auto submit = [&]( const std::function<void( JsonOut & )> &fields ) {
        return fixture.run( remote, fixture.request( remote, "choose", [&]( JsonOut & out ) {
            out.member( "dialogue_session", static_cast<int64_t>( dialogue.session_id ) );
            out.member( "response_revision", static_cast<int64_t>( dialogue.response_revision ) );
            fields( out );
        }, "dialogue:" + std::to_string( dialogue.session_id ) ) );
    };
    const auto opened = read_prompt( submit( [&]( JsonOut & out ) {
        out.member( "response_index", std::distance( dialogue.options.begin(), option ) );
    } ) );
    REQUIRE( opened.trade );
    CHECK( opened.options.empty() );
    const auto send_trade = [&]( const cata_mp::npc_trade_choice & choice ) {
        return submit( [&]( JsonOut & out ) {
            out.member( "npc_trade", choice );
        } );
    };
    auto browse = opened.trade;
    const auto shows_stock = [&]( const cata_mp::npc_trade_row & row ) {
        return row.uid == stock_id && !row.sale;
    };
    while( std::none_of( browse->rows.begin(), browse->rows.end(), shows_stock ) &&
           browse->next_page ) {
        auto page = read_prompt( send_trade( { browse->id, browse->revision, "next" } ) );
        REQUIRE( page.trade );
        REQUIRE( page.trade->revision > browse->revision );
        browse = page.trade;
    }
    REQUIRE( std::any_of( browse->rows.begin(), browse->rows.end(), shows_stock ) );
    const auto forged = read_prompt( send_trade( { browse->id, browse->revision, "adjust", -1, 1 } ) );
    REQUIRE( forged.trade );
    CHECK( forged.trade->selected == 0 );
    CHECK( forged.trade->revision == browse->revision );

    const auto basket = read_prompt( send_trade( { browse->id, browse->revision, "adjust", stock_id, 1 } ) );
    REQUIRE( basket.trade );
    CHECK( basket.trade->selected == 1 );
    const auto review = read_prompt( send_trade( { basket.trade->id, basket.trade->revision, "review" } ) );
    REQUIRE( review.trade );
    REQUIRE( review.trade->reviewing );
    REQUIRE( review.trade->rows.size() == 1 );
    const cata_mp::npc_trade_choice confirm{ review.trade->id, review.trade->revision, "confirm" };
    merchant.opinion_of( remote.getID() ).owed += 1;
    const auto stale = read_prompt( send_trade( confirm ) );
    REQUIRE( stale.trade );
    CHECK_FALSE( stale.trade->reviewing );
    REQUIRE( source );
    CHECK( source->count() == old_count );
    CHECK_FALSE( remote.has_amount( hammer, 1 ) );
    const auto updated = read_prompt( send_trade( { stale.trade->id, stale.trade->revision, "review" } ) );
    REQUIRE( updated.trade );
    REQUIRE( updated.trade->reviewing );
    const auto rejected = read_prompt( send_trade( { updated.trade->id + 1,
        updated.trade->revision, "confirm" } ) );
    REQUIRE( rejected.trade );
    CHECK( rejected.trade->reviewing );
    CHECK_FALSE( remote.has_amount( hammer, 1 ) );

    const cata_mp::npc_trade_choice accepted{ updated.trade->id, updated.trade->revision, "confirm" };
    send_trade( accepted );
    CHECK( fixture.reload.dialogue_session == nullptr );
    CHECK( remote.has_amount( hammer, 1 ) );
    CHECK( merchant.opinion_of( remote.getID() ).owed == updated.trade->owed_after );
    CHECK( merchant.op_of_u.owed == 84 );
    CHECK_FALSE( get_avatar().has_amount( hammer, 1 ) );
    CHECK( std::find( fixture.reload.changed_tiles.begin(), fixture.reload.changed_tiles.end(),
                      here.get_abs( stock_tile ) ) != fixture.reload.changed_tiles.end() );
    send_trade( accepted );
    CHECK( remote.amount_of( hammer ) == 1 );
    CHECK( merchant.opinion_of( remote.getID() ).owed == updated.trade->owed_after );
}


TEST_CASE( "server_owned_training_charges_once_after_accepting_payment",
           "[mp_inventory_activity][dialogue][trade][training]" )
{
    reload_fixture fixture;
    npc &remote = fixture.remote();
    const auto control = g->player_controls().claim(
                             cata_mp::player_id( std::string( 32, 'c' ) ), remote );
    REQUIRE( control.get() == &remote );
    npc &teacher = spawn_npc( { 61, 60 }, "test_npc_trader" );
    teacher.setpos( get_map(), remote.pos_bub() + tripoint::east );
    teacher.set_hunger( 0 );
    teacher.set_thirst( 0 );
    teacher.set_sleepiness( 0 );
    teacher.set_mutation( trait_id( "WEB_WEAVER" ) );
    teacher.chatbin.first_topic = "TALK_TRAIN";
    const skill_id driving( "driving" );
    const skill_id legacy_course( "speech" );
    teacher.chatbin.store_chosen_training( legacy_course, matype_id(), spell_id(), proficiency_id() );
    teacher.set_skill_level( driving, 5 );
    remote.set_skill_level( driving, 0 );
    teacher.op_of_u.owed = 9000;
    teacher.opinion_of( remote.getID() ).owed = 250;
    remote.identity().cash = 5000;
    const int cost = calc_skill_training_cost_char( teacher, remote, driving );
    REQUIRE( cost > 250 );
    remote.set_wielded_item( item( itype_id( "9mm" ), calendar::turn, 100 ) );
    item_location tender = remote.get_wielded_item();
    REQUIRE( tender );
    tender->set_owner( remote );
    const int tender_quantity = tender->count();
    const int proceeds = npc_trading::trading_price( teacher, remote, { tender, tender_quantity } );
    REQUIRE( proceeds >= cost - 250 );

    const auto read_prompt = []( const std::string & reply ) {
        const JsonValue parsed = json_loader::from_string( reply );
        JsonObject result = parsed.get_object();
        result.allow_omitted_members();
        cata_mp::dialogue_view_prompt prompt;
        REQUIRE( result.read( "dialogue_prompt", prompt, true ) );
        return prompt;
    };
    const auto submit = [&]( const cata_mp::dialogue_view_prompt & prompt,
    const std::function<void( JsonOut & )> &fields ) {
        return fixture.run( remote, fixture.request( remote, "choose", [&]( JsonOut & out ) {
            out.member( "dialogue_session", static_cast<int64_t>( prompt.session_id ) );
            out.member( "response_revision", static_cast<int64_t>( prompt.response_revision ) );
            fields( out );
        }, "dialogue:" + std::to_string( prompt.session_id ) ) );
    };
    const auto choose = [&]( const cata_mp::dialogue_view_prompt & prompt, const std::string & text ) {
        const auto found = std::find_if( prompt.options.begin(), prompt.options.end(),
        [&]( const cata_mp::dialogue_view_option & entry ) {
            return entry.selectable && entry.text.find( text ) != std::string::npos;
        } );
        REQUIRE( found != prompt.options.end() );
        return read_prompt( submit( prompt, [&]( JsonOut & out ) {
            out.member( "response_index", static_cast<int>( found - prompt.options.begin() ) );
        } ) );
    };
    const auto offered = read_prompt( fixture.run( remote, fixture.request( remote, "start",
    [&]( JsonOut & out ) {
        out.member( "kind", "dialogue" );
        out.member( "target_npc", teacher.getID().get_value() );
    } ) ) );
    auto training = choose( offered, driving->name() );
    if( std::none_of( training.options.begin(), training.options.end(),
    []( const cata_mp::dialogue_view_option & entry ) {
    return entry.selectable && entry.text == "Sounds good.";
} ) ) {
        training = choose( training, "No, we'll be okay here." );
    }
    const auto payment = choose( training, "Sounds good." );
    REQUIRE( payment.trade );
    CHECK( payment.trade->service_cost == cost );
    CHECK_FALSE( remote.mind().activity );
    CHECK_FALSE( teacher.mind().activity );
    CHECK( remote.identity().cash == 5000 );
    CHECK( teacher.chatbin.skill == legacy_course );
    CHECK( teacher.opinion_of( remote.getID() ).owed == 250 );

    const auto send_trade = [&]( const cata_mp::dialogue_view_prompt & prompt,
    const std::string & action, int64_t uid = 0, int quantity = 0 ) {
        REQUIRE( prompt.trade );
        return submit( prompt, [&]( JsonOut & out ) {
            out.member( "npc_trade", cata_mp::npc_trade_choice{ prompt.trade->id,
                    prompt.trade->revision, action, uid, quantity } );
        } );
    };
    const auto sale = read_prompt( send_trade( payment, "side" ) );
    const auto basket = read_prompt( send_trade( sale, "adjust", tender->uid().get_value(),
        tender_quantity ) );
    const auto reviewed = read_prompt( send_trade( basket, "review" ) );
    REQUIRE( reviewed.trade );
    REQUIRE( reviewed.trade->reviewing );
    CHECK( reviewed.trade->balance == 250 + proceeds - cost );
    CHECK( reviewed.trade->bank_change == 0 );

    SECTION( "confirmed_payment_starts_both_native_activities" ) {
        send_trade( reviewed, "confirm" );
        CHECK( fixture.reload.dialogue_session == nullptr );
        CHECK( remote.mind().activity.id() == activity_id( "ACT_TRAIN" ) );
        CHECK( remote.mind().activity.execution() == activity_execution::authoritative );
        CHECK( teacher.mind().activity.id() == activity_id( "ACT_TRAIN" ) );
        send_trade( reviewed, "confirm" );
        CHECK_FALSE( tender );
        CHECK( remote.identity().cash == 5000 );
        CHECK( teacher.opinion_of( remote.getID() ).owed == reviewed.trade->owed_after );
    }
    SECTION( "cancelled_payment_leaves_training_and_balances_unchanged" ) {
        send_trade( reviewed, "close" );
        CHECK( fixture.reload.dialogue_session == nullptr );
        CHECK_FALSE( remote.mind().activity );
        CHECK_FALSE( teacher.mind().activity );
        REQUIRE( tender );
        CHECK( tender->count() == tender_quantity );
        CHECK( remote.identity().cash == 5000 );
        CHECK( teacher.opinion_of( remote.getID() ).owed == 250 );
    }
    SECTION( "course_changed_after_the_quote_leaves_training_and_balances_unchanged" ) {
        remote.set_skill_level( driving, 5 );
        const auto stale = read_prompt( send_trade( reviewed, "confirm" ) );
        REQUIRE( stale.trade );
        CHECK_FALSE( stale.trade->reviewing );
        CHECK_FALSE( remote.mind().activity );
        CHECK_FALSE( teacher.mind().activity );
        REQUIRE( tender );
        CHECK( tender->count() == tender_quantity );
        CHECK( remote.identity().cash == 5000 );
        CHECK( teacher.opinion_of( remote.getID() ).owed == 250 );
    }
    CHECK( teacher.op_of_u.owed == 9000 );
    CHECK_FALSE( get_avatar().mind().activity );
}


TEST_CASE( "server_owned_seminar_enrolls_only_current_followers_and_charges_the_initiator",
           "[mp_inventory_activity][dialogue][training]" )
{
    reload_fixture fixture;
    npc &remote = fixture.remote();
    const auto control = g->player_controls().claim(
                             cata_mp::player_id( std::string( 32, 'd' ) ), remote );
    REQUIRE( control.get() == &remote );
    npc &teacher = spawn_npc( { 61, 60 }, "test_npc_trader" );
    teacher.set_hunger( 0 );
    teacher.set_thirst( 0 );
    teacher.set_sleepiness( 0 );
    teacher.set_mutation( trait_id( "WEB_WEAVER" ) );
    teacher.chatbin.first_topic = "TALK_TRAIN_SEMINAR";
    npc &follower = spawn_npc( { 62, 60 }, "test_talker" );
    npc &peer = spawn_npc( { 62, 61 }, "test_talker" );
    const auto peer_control = g->player_controls().claim(
                                  cata_mp::player_id( std::string( 32, 'e' ) ), peer );
    REQUIRE( peer_control.get() == &peer );
    for( npc *candidate : {
             &follower, &peer
         } ) {
        candidate->set_fac( faction_id( "your_followers" ) );
        candidate->set_attitude( NPCATT_FOLLOW );
        g->add_npc_follower( candidate->getID() );
    }
    const on_out_of_scope cleanup_roster( [&]() {
        g->remove_npc_follower( follower.getID() );
        g->remove_npc_follower( peer.getID() );
    } );
    const skill_id driving( "driving" );
    teacher.set_skill_level( driving, 5 );
    remote.set_skill_level( driving, 0 );
    follower.set_skill_level( driving, 0 );
    peer.set_skill_level( driving, 0 );
    teacher.op_of_u.owed = 17000;
    teacher.opinion_of( follower.getID() ).owed = 23000;
    const int cost = calc_skill_training_cost_char( teacher, follower, driving );
    REQUIRE( cost > 0 );
    teacher.opinion_of( remote.getID() ).owed = cost + 9000;

    // Enter the real native enrollment effect without requiring an overmap safe-space fixture.
    const auto *loaded = get_talk_topic( "TALK_TRAIN_SEMINAR_START" );
    REQUIRE( loaded );
    auto &topic = *const_cast<json_talk_topic *>( loaded );
    const restore_on_out_of_scope restore_topic( topic );
    const JsonValue response = json_loader::from_string(
                                   R"({"responses":[{"text":"Enroll participants.","topic":"TALK_DONE","effect":"start_training_seminar"}]})" );
    topic.load( response.get_object(), "test" );

    const auto read_prompt = []( const std::string & reply ) {
        const JsonValue parsed = json_loader::from_string( reply );
        JsonObject result = parsed.get_object();
        result.allow_omitted_members();
        cata_mp::dialogue_view_prompt prompt;
        REQUIRE( result.read( "dialogue_prompt", prompt, true ) );
        return prompt;
    };
    const auto submit = [&]( const cata_mp::dialogue_view_prompt & prompt,
    const std::function<void( JsonOut & )> &fields ) {
        return fixture.run( remote, fixture.request( remote, "choose", [&]( JsonOut & out ) {
            out.member( "dialogue_session", static_cast<int64_t>( prompt.session_id ) );
            out.member( "response_revision", static_cast<int64_t>( prompt.response_revision ) );
            fields( out );
        }, "dialogue:" + std::to_string( prompt.session_id ) ) );
    };
    const auto choose = [&]( const cata_mp::dialogue_view_prompt & prompt, const std::string & text ) {
        const auto found = std::find_if( prompt.options.begin(), prompt.options.end(),
        [&]( const cata_mp::dialogue_view_option & entry ) {
            return entry.selectable && entry.text.find( text ) != std::string::npos;
        } );
        REQUIRE( found != prompt.options.end() );
        return read_prompt( submit( prompt, [&]( JsonOut & out ) {
            out.member( "response_index", static_cast<int>( found - prompt.options.begin() ) );
        } ) );
    };
    const auto courses = read_prompt( fixture.run( remote, fixture.request( remote, "start",
    [&]( JsonOut & out ) {
        out.member( "kind", "dialogue" );
        out.member( "target_npc", teacher.getID().get_value() );
    } ) ) );
    const auto enrollment = choose( choose( courses, driving->name() ), "Enroll participants." );
    REQUIRE( enrollment.seminar );
    const auto offers = []( const cata_mp::npc_seminar_prompt & prompt, character_id id ) {
        return std::any_of( prompt.candidates.begin(), prompt.candidates.end(),
        [id]( const auto & entry ) {
            return entry.first == id;
        } );
    };
    CHECK( offers( *enrollment.seminar, remote.getID() ) );
    CHECK( offers( *enrollment.seminar, follower.getID() ) );
    CHECK_FALSE( offers( *enrollment.seminar, peer.getID() ) );
    const auto enroll = [&]( const cata_mp::dialogue_view_prompt & prompt,
    const std::vector<character_id> &students ) {
        REQUIRE( prompt.seminar );
        return submit( prompt, [&]( JsonOut & out ) {
            out.member( "npc_seminar" );
            out.start_object();
            out.member( "id", prompt.seminar->id );
            out.member( "participants", students );
            out.end_object();
        } );
    };
    const auto rejected = read_prompt( enroll( enrollment, { peer.getID() } ) );
    REQUIRE( rejected.seminar );
    CHECK( rejected.seminar->id > enrollment.seminar->id );
    CHECK_FALSE( teacher.mind().activity );
    CHECK_FALSE( peer.mind().activity );

    SECTION( "follower only is charged to the speaker" ) {
        enroll( rejected, { follower.getID() } );
        CHECK( fixture.reload.dialogue_session == nullptr );
        CHECK( teacher.mind().activity.id() == activity_id( "ACT_TRAIN" ) );
        CHECK( follower.mind().activity.id() == activity_id( "ACT_TRAIN" ) );
        CHECK_FALSE( remote.mind().activity );
        enroll( rejected, { follower.getID() } );
        CHECK( teacher.opinion_of( remote.getID() ).owed == 9000 );
    }
    SECTION( "a follower removed while payment is open cannot start training" ) {
        teacher.opinion_of( remote.getID() ).owed = cost - 1;
        teacher.opinion_of( remote.getID() ).trust = 100;
        const auto payment = read_prompt( enroll( rejected, { follower.getID() } ) );
        REQUIRE( payment.trade );
        CHECK( payment.trade->service_cost == cost );
        const auto trade_choice = [&]( const cata_mp::dialogue_view_prompt & prompt,
        const std::string & action ) {
            REQUIRE( prompt.trade );
            return submit( prompt, [&]( JsonOut & out ) {
                out.member( "npc_trade", cata_mp::npc_trade_choice{ prompt.trade->id,
                        prompt.trade->revision, action } );
            } );
        };
        const auto review = read_prompt( trade_choice( payment, "review" ) );
        REQUIRE( review.trade );
        REQUIRE( review.trade->reviewing );
        g->remove_npc_follower( follower.getID() );
        const auto expired = read_prompt( trade_choice( review, "confirm" ) );
        REQUIRE( expired.trade );
        CHECK_FALSE( expired.trade->reviewing );
        CHECK_FALSE( teacher.mind().activity );
        CHECK_FALSE( follower.mind().activity );
        CHECK( teacher.opinion_of( remote.getID() ).owed == cost - 1 );
    }
    CHECK_FALSE( peer.mind().activity );
    CHECK_FALSE( get_avatar().mind().activity );
    CHECK( teacher.op_of_u.owed == 17000 );
    CHECK( teacher.opinion_of( follower.getID() ).owed == 23000 );
}


TEST_CASE( "server_owned_item_offer_validates_the_source_and_armor_confirmation",
           "[mp_inventory_activity][dialogue][offer]" )
{
    reload_fixture fixture;
    npc &remote = fixture.remote();
    const auto control = g->player_controls().claim(
                             cata_mp::player_id( std::string( 32, 'f' ) ), remote );
    REQUIRE( control.get() == &remote );
    npc &recipient = spawn_npc( { 61, 60 }, "test_talker" );
    clear_character( recipient, true );
    recipient.setpos( get_map(), remote.pos_bub() + tripoint::east );
    recipient.set_hunger( 0 );
    recipient.set_thirst( 0 );
    recipient.set_sleepiness( 0 );
    recipient.set_mutation( trait_id( "WEB_WEAVER" ) );
    recipient.chatbin.first_topic = "TALK_FRIEND";
    REQUIRE( recipient.wear_item( item( itype_id( "debug_backpack" ) ), false ) );

    const auto read_prompt = []( const std::string & reply ) {
        const JsonValue parsed = json_loader::from_string( reply );
        JsonObject result = parsed.get_object();
        result.allow_omitted_members();
        cata_mp::dialogue_view_prompt prompt;
        REQUIRE( result.read( "dialogue_prompt", prompt, true ) );
        return prompt;
    };
    const auto submit = [&]( const cata_mp::dialogue_view_prompt & prompt,
    const std::function<void( JsonOut & )> &fields ) {
        return read_prompt( fixture.run( remote, fixture.request( remote, "choose",
        [&]( JsonOut & out ) {
            out.member( "dialogue_session", static_cast<int64_t>( prompt.session_id ) );
            out.member( "response_revision", static_cast<int64_t>( prompt.response_revision ) );
            fields( out );
        }, "dialogue:" + std::to_string( prompt.session_id ) ) ) );
    };
    const auto opened = read_prompt( fixture.run( remote, fixture.request( remote, "start",
    [&]( JsonOut & out ) {
        out.member( "kind", "dialogue" );
        out.member( "target_npc", recipient.getID().get_value() );
    } ) ) );
    const auto choose_response = [&]( const cata_mp::dialogue_view_prompt & prompt,
    const std::string & text ) {
        const auto option = std::find_if( prompt.options.begin(), prompt.options.end(),
        [&]( const cata_mp::dialogue_view_option & entry ) {
            return entry.selectable && entry.text == text;
        } );
        REQUIRE( option != prompt.options.end() );
        return submit( prompt, [&]( JsonOut & out ) {
            out.member( "response_index", static_cast<int>( option - prompt.options.begin() ) );
        } );
    };
    const auto orders = choose_response( opened, "There's something I want you to do." );
    const auto select = [&]( const cata_mp::dialogue_view_prompt & prompt,
    const std::function<void( JsonOut & )> &fields ) {
        REQUIRE( prompt.item_offer );
        return submit( prompt, [&]( JsonOut & out ) {
            out.member( "npc_item_offer" );
            out.start_object();
            out.member( "id", prompt.item_offer->id );
            fields( out );
            out.end_object();
        } );
    };

    SECTION( "carrying uses the exact remote item and consumes the selection once" ) {
        const itype_id rock( "rock" );
        remote.set_wielded_item( item( rock ) );
        const item_location offered = remote.get_wielded_item();
        const auto prompt = choose_response( orders, "Hold on to this item." );
        const item_source source = capture_item_source( remote, offered );
        const auto give = [&]( JsonOut & out ) {
            out.member( "source", source );
        };
        const int before = recipient.amount_of( rock );
        const auto result = select( prompt, give );
        CHECK_FALSE( result.item_offer );
        CHECK_FALSE( offered );
        CHECK( recipient.amount_of( rock ) == before + 1 );
        remote.set_moves( 100 );
        select( prompt, give );
        CHECK( recipient.amount_of( rock ) == before + 1 );
    }
    SECTION( "replacement is confirmed against the current wardrobe" ) {
        const bool changed = GENERATE( false, true );
        const itype_id helmet( "lc_lighthelm_close" );
        const auto worn = recipient.wear_item( item( helmet ), false );
        REQUIRE( worn );
        item_location original( recipient, & **worn );
        recipient.set_wielded_item( item( itype_id( "knife_huge" ) ) );
        remote.set_wielded_item( item( helmet ) );
        const item_location offered = remote.get_wielded_item();
        REQUIRE( recipient.can_wear( *offered, true ).success() );
        REQUIRE_FALSE( recipient.can_wear( *offered ).success() );
        const auto prompt = choose_response( orders, "I want you to use this item." );
        const auto confirmation = select( prompt, [&]( JsonOut & out ) {
            out.member( "source", capture_item_source( remote, offered ) );
        } );
        REQUIRE( confirmation.item_offer );
        CHECK_FALSE( confirmation.item_offer->replacement_question.empty() );
        CHECK( offered );
        CHECK( original );
        if( changed ) {
            original->set_damage( original->damage() + 1 );
        }
        const auto result = select( confirmation, []( JsonOut & out ) {
            out.member( "replace_armor", true );
        } );
        CHECK_FALSE( result.item_offer );
        if( changed ) {
            CHECK( offered );
            CHECK( original );
            CHECK( result.challenge == "The equipment changed before you could hand it over." );
        } else {
            CHECK_FALSE( offered );
            CHECK_FALSE( original );
            CHECK( recipient.amount_worn( helmet ) == 1 );
        }
    }
}


TEST_CASE( "server_owned_dialogue_rejects_stale_revisions_debug_bypass_and_proxy_targets",
           "[mp_inventory_activity][dialogue][security]" )
{
    reload_fixture fixture;
    npc &remote = fixture.remote();
    map &here = get_map();

    npc &proxy_peer = spawn_npc( { 60, 61 }, "test_talker" );
    proxy_peer.set_value( "mp_proxy", std::string( "1" ) );
    proxy_peer.setpos( here, remote.pos_bub() + tripoint::east );

    fixture.run( remote, fixture.request( remote, "start", [&]( JsonOut & out ) {
        out.member( "kind", "dialogue" );
        out.member( "target_npc", proxy_peer.getID().get_value() );
    } ) );
    CHECK( fixture.reload.dialogue_session == nullptr );

    npc &provider = spawn_npc( { 60, 62 }, "test_talker" );
    provider.setpos( here, remote.pos_bub() + tripoint::north );
    provider.set_hunger( 0 );
    provider.set_thirst( 0 );
    provider.set_sleepiness( 0 );
    provider.set_mutation( trait_id( "WEB_WEAVER" ) );
    provider.chatbin.first_topic = "TALK_TEST_SHOW_ALWAYS";

    fixture.run( remote, fixture.request( remote, "start", [&]( JsonOut & out ) {
        out.member( "kind", "dialogue" );
        out.member( "target_npc", provider.getID().get_value() );
        out.member( "debug_topic", "TALK_DONE" );
    } ) );
    CHECK( fixture.reload.dialogue_session == nullptr );

    const std::string start_reply = fixture.run( remote, fixture.request( remote, "start",
    [&]( JsonOut & out ) {
        out.member( "kind", "dialogue" );
        out.member( "target_npc", provider.getID().get_value() );
    } ) );
    REQUIRE( fixture.reload.dialogue_session != nullptr );
    JsonValue start_val = json_loader::from_string( start_reply );
    JsonObject start_obj = start_val.get_object();
    start_obj.allow_omitted_members();
    const std::string activity_id = start_obj.get_string( "activity" );
    cata_mp::dialogue_view_prompt prompt;
    start_obj.read( "dialogue_prompt", prompt, true );
    REQUIRE( prompt.options.size() >= 2 );
    CHECK_FALSE( prompt.options[0].selectable );
    CHECK( prompt.options[1].selectable );

    const auto read_revision = []( const std::string & reply ) {
        JsonValue val = json_loader::from_string( reply );
        JsonObject obj = val.get_object();
        obj.allow_omitted_members();
        cata_mp::dialogue_view_prompt next;
        obj.read( "dialogue_prompt", next, true );
        return next.response_revision;
    };

    const auto rng_before = rng_get_engine();
    const std::string unselectable_reply = fixture.run( remote,
    fixture.request( remote, "choose", [&]( JsonOut & out ) {
        out.member( "dialogue_session", static_cast<int64_t>( prompt.session_id ) );
        out.member( "response_revision", static_cast<int64_t>( prompt.response_revision ) );
        out.member( "response_index", 0 );
    }, activity_id ) );
    REQUIRE( fixture.reload.dialogue_session != nullptr );
    CHECK( read_revision( unselectable_reply ) == prompt.response_revision );
    CHECK( rng_get_engine() == rng_before );

    const std::string bypass_reply = fixture.run( remote,
    fixture.request( remote, "choose", [&]( JsonOut & out ) {
        out.member( "dialogue_session", static_cast<int64_t>( prompt.session_id ) );
        out.member( "response_revision", static_cast<int64_t>( prompt.response_revision ) );
        out.member( "response_index", 0 );
        out.member( "debug_allow_unavailable", true );
    }, activity_id ) );
    REQUIRE( fixture.reload.dialogue_session != nullptr );
    CHECK( read_revision( bypass_reply ) == prompt.response_revision );

    const std::string stale_reply = fixture.run( remote,
    fixture.request( remote, "choose", [&]( JsonOut & out ) {
        out.member( "dialogue_session", static_cast<int64_t>( prompt.session_id ) );
        out.member( "response_revision", static_cast<int64_t>( prompt.response_revision + 99 ) );
        out.member( "response_index", 1 );
    }, activity_id ) );
    REQUIRE( fixture.reload.dialogue_session != nullptr );
    CHECK( read_revision( stale_reply ) == prompt.response_revision );

    SECTION( "cancel_without_moves" ) {
        remote.set_moves( 0 );
        const std::string cancel_reply = fixture.run( remote,
            fixture.request( remote, "cancel", {}, activity_id ) );
        CHECK( fixture.reload.dialogue_session == nullptr );
        JsonValue cancel_val = json_loader::from_string( cancel_reply );
        JsonObject cancel_obj = cancel_val.get_object();
        cancel_obj.allow_omitted_members();
        CHECK( cancel_obj.get_string( "activity" ).empty() );
    }
    SECTION( "target_out_of_reach_ends_the_conversation" ) {
        provider.setpos( here, remote.pos_bub() + tripoint::east * ( SEEX * 2 + 1 ) );
        const auto before_choice = rng_get_engine();
        fixture.run( remote, fixture.request( remote, "choose", [&]( JsonOut & out ) {
            out.member( "dialogue_session", static_cast<int64_t>( prompt.session_id ) );
            out.member( "response_revision", static_cast<int64_t>( prompt.response_revision ) );
            out.member( "response_index", 1 );
        }, activity_id ) );
        CHECK( fixture.reload.dialogue_session == nullptr );
        CHECK( rng_get_engine() == before_choice );
    }
}


TEST_CASE( "radio_dialogue_requires_the_requesting_players_contact_and_radio",
           "[mp_inventory_activity][dialogue][security]" )
{
    reload_fixture fixture;
    npc &remote = fixture.remote();
    map &here = get_map();
    npc &provider = spawn_npc( { 60, 61 }, "test_talker" );
    provider.setpos( here, remote.pos_bub() + tripoint::east * ( SEEX * 2 + 1 ) );
    provider.set_hunger( 0 );
    provider.set_thirst( 0 );
    provider.set_sleepiness( 0 );
    provider.set_mutation( trait_id( "WEB_WEAVER" ) );
    provider.chatbin.talk_radio = "TALK_TEST_SHOW_ALWAYS";
    provider.faction_representative = true;
    g->remove_npc_follower( provider.getID() );
    get_avatar().identity().faction_representatives.insert( provider.getID() );

    const itype_id radio( "two_way_radio" );
    provider.i_add( item( radio ) );
    const auto call = [&]() {
        remote.set_moves( 100 );
        const JsonObject reply = json_loader::from_string( fixture.run( remote, fixture.request( remote, "start",
        [&]( JsonOut & out ) {
            out.member( "kind", "dialogue" );
            out.member( "target_npc", provider.getID().get_value() );
            out.member( "radio_contact", true );
            out.member( "is_computer", true );
            out.member( "remote_name", "forged" );
        } ) ) ).get_object();
        reply.allow_omitted_members();
        return reply;
    };

    remote.identity().faction_representatives.insert( provider.getID() );
    CHECK_FALSE( call().has_object( "dialogue_prompt" ) );
    remote.identity().faction_representatives.clear();
    remote.i_add( item( radio ) );
    const JsonObject denied = call();
    CHECK_FALSE( denied.has_object( "dialogue_prompt" ) );
    CHECK( denied.get_array( "radio_contacts" ).empty() );

    remote.identity().faction_representatives.insert( provider.getID() );
    const JsonObject reply = call();
    cata_mp::dialogue_view_prompt prompt;
    REQUIRE( reply.read( "dialogue_prompt", prompt ) );
    CHECK_FALSE( prompt.is_computer );
    CHECK( prompt.remote_name == provider.chatbin.talk_radio );
    std::vector<cata_mp::radio_contact_view> roster;
    cata_mp::apply_radio_contacts( reply.get_array( "radio_contacts" ), roster );
    REQUIRE( roster.size() == 1 );
    CHECK( roster.front().host_id == provider.getID() );

    remote.identity().faction_representatives.clear();
    const JsonObject disconnected = json_loader::from_string( fixture.run( remote,
    fixture.request( remote, "choose", [&]( JsonOut & out ) {
        out.member( "dialogue_session", static_cast<int64_t>( prompt.session_id ) );
        out.member( "response_revision", static_cast<int64_t>( prompt.response_revision ) );
        out.member( "response_index", 1 );
    }, reply.get_string( "activity" ) ) ) ).get_object();
    disconnected.allow_omitted_members();
    CHECK_FALSE( disconnected.has_object( "dialogue_prompt" ) );
    CHECK( fixture.reload.dialogue_session == nullptr );
}


TEST_CASE( "owned_wear_queue_keeps_operator_and_item_identity_across_save",
           "[mp_inventory_activity][equipment]" )
{
    reload_fixture fixture;
    map &here = get_map();
    npc &who = fixture.remote();
    const itype_id shirt_type( "tshirt" );
    const itype_id pants_type( "pants" );
    who.set_wielded_item( item( shirt_type ) );
    const auto place_pants = [&]() {
        item &pants = here.add_item_or_charges( who.pos_bub(), item( pants_type ) );
        return item_location( map_cursor( get_map(), who.pos_bub() ), &pants );
    };
    item_location pants = place_pants();
    const auto shirt_intent = cata_mp::make_equipment_intent( who, who.get_wielded_item(), "wear" );
    const auto pants_intent = cata_mp::make_equipment_intent( who, pants, "wear" );
    const auto start = [&]( const std::vector<cata_mp::equipment_intent> &selection ) {
        fixture.run( who, fixture.request( who, "start", [&]( JsonOut & out ) {
            out.member( "kind", "wear" );
            out.member( "equipment", selection );
        } ) );
    };
    start( { pants_intent, pants_intent } );
    CHECK_FALSE( who.mind().activity );
    start( { pants_intent, shirt_intent } );
    REQUIRE( cata_mp::owns_inventory_activity( who ) );
    who.set_moves( 1 );
    fixture.run( who, fixture.request( who, "step" ) );
    CHECK( who.amount_worn( shirt_type ) == 1 );
    CHECK_FALSE( who.get_wielded_item() );
    REQUIRE( who.mind().activity );
    CHECK( who.amount_worn( pants_type ) == 0 );

    save_reload_activity( who );
    const bool replace_pants = GENERATE( false, true );
    item_location replacement;
    if( replace_pants ) {
        here.i_rem( who.pos_bub(), pants.get_item() );
        replacement = place_pants();
    }
    who.set_moves( 1000 );
    const std::string step = fixture.request( who, "step" );
    fixture.run( who, step );
    CHECK_FALSE( who.mind().activity );
    CHECK_FALSE( pants );
    CHECK( static_cast<bool>( replacement ) == replace_pants );
    CHECK( who.amount_worn( pants_type ) == ( replace_pants ? 0 : 1 ) );
    fixture.run( who, step );
    CHECK( who.amount_worn( pants_type ) == ( replace_pants ? 0 : 1 ) );
    CHECK( get_avatar().amount_worn( shirt_type ) == 0 );
}


TEST_CASE( "owned_smash_uses_host_strength_and_keeps_confirmed_work_at_its_origin",
           "[mp_inventory_activity][smash_owned]" )
{
    reload_fixture fixture;
    map &here = get_map();
    npc &who = fixture.remote();
    bind_feedback_player( who, 'a', 701 );
    const tripoint_abs_ms origin = who.pos_abs();
    const tripoint_bub_ms position = who.pos_bub() + tripoint::east;
    const tripoint_abs_ms target = here.get_abs( position );
    const ter_str_id terrain( "test_t_bash_persist" );
    here.ter_set( position, terrain );
    const auto rng = rng_get_engine();
    fixture.run( who, smash_request( fixture, who, origin, target + tripoint_rel_ms::east ) );
    fixture.run( who, smash_request( fixture, who, origin + tripoint_rel_ms::east, target ) );
    CHECK( who.get_moves() == 100 );
    CHECK( ccb::domains::maps::get_map_damage( here,  position ) == 0 );
    CHECK( rng_get_engine() == rng );

    SECTION( "client cannot give a weak actor enough strength to break the terrain" ) {
        who.set_str_base( 1 );
        who.reset_stats();
        const int stamina = who.get_stamina();
        const auto start = smash_request( fixture, who, origin, target );
        fixture.run( who, start );
        CHECK( who.get_moves() < 100 );
        CHECK( who.get_stamina() < stamina );
        CHECK( ccb::domains::maps::get_map_damage( here,  position ) == 0 );
        CHECK( here.ter( position ) == terrain );
        CHECK_FALSE( who.mind().activity );
        const int moves = who.get_moves();
        fixture.run( who, start );
        CHECK( who.get_moves() == moves );
    }

    SECTION( "continuous smashing waits for confirmation and survives serialization" ) {
        who.set_str_base( 12 );
        who.reset_stats();
        who.set_wielded_item( item( itype_id( "bat" ) ) );
        fixture.run( who, smash_request( fixture, who, origin, target ) );
        REQUIRE( who.mind().activity.id() == activity_id( "ACT_BASH" ) );
        REQUIRE( here.ter( position ) == terrain );
        const int initial_damage = ccb::domains::maps::get_map_damage( here,  position );
        REQUIRE( initial_damage > 0 );
        save_reload_activity( who );
        who.set_moves( 100 );
        fixture.run( who, fixture.request( who, "step" ) );
        CHECK( ccb::domains::maps::get_map_damage( here,  position ) == initial_damage );
        fixture.run( who, fixture.request( who, "choose", []( JsonOut & out ) {
            out.member( "confirm", true );
        } ) );
        CHECK( ccb::domains::maps::get_map_damage( here,  position ) == initial_damage );
        const std::string change = GENERATE( "none", "move", "replace" );
        const ter_str_id floor( "t_floor" );
        if( change == "move" ) {
            who.setpos( here, who.pos_bub() + tripoint::west );
        } else if( change == "replace" ) {
            here.ter_set( position, floor );
        }
        const int damage_before_step = ccb::domains::maps::get_map_damage( here,  position );
        fixture.run( who, fixture.request( who, "step" ) );
        if( change != "none" ) {
            CHECK( here.ter( position ) == ( change == "move" ? terrain : floor ) );
            CHECK( ccb::domains::maps::get_map_damage( here,  position ) == damage_before_step );
            CHECK_FALSE( who.mind().activity );
        } else {
            CHECK( ( here.ter( position ) != terrain ||
                     ccb::domains::maps::get_map_damage( here,  position ) > initial_damage ) );
        }
    }
}


TEST_CASE( "owned_smash_pulps_the_original_corpse_instead_of_bashing_the_ground",
           "[mp_inventory_activity][smash_owned]" )
{
    reload_fixture fixture;
    map &here = get_map();
    npc &who = fixture.remote();
    bind_feedback_player( who, 'a', 701 );
    who.set_str_base( 20 );
    who.reset_stats();
    who.set_wielded_item( item( itype_id( "hammer_sledge" ) ) );
    const tripoint_bub_ms position = who.pos_bub() + tripoint::east;
    const ter_str_id terrain( "test_t_bash_persist" );
    here.ter_set( position, terrain );
    const auto place_corpse = [&]() {
        item corpse = item::make_corpse( mtype_id( "mon_zombie" ), calendar::turn );
        return here.add_item_or_charges_ret_loc( position, std::move( corpse ) );
    };
    item_location corpse = place_corpse();
    REQUIRE( corpse );
    REQUIRE( ccb::domains::items::can_revive( *(corpse) ) );
    const int damage = corpse->damage();
    fixture.run( who, smash_request( fixture, who, who.pos_abs(), here.get_abs( position ) ) );
    REQUIRE( who.mind().activity.id() == activity_id( "ACT_PULP" ) );
    CHECK( ccb::domains::maps::get_map_damage( here,  position ) == 0 );
    CHECK( corpse->damage() == damage );
    save_reload_activity( who );

    const bool replace = GENERATE( false, true );
    item_location replacement;
    if( replace ) {
        here.i_rem( position, corpse.get_item() );
        replacement = place_corpse();
        REQUIRE( replacement );
    }
    who.set_moves( 100 );
    const std::string errors = capture_debugmsg_during( [&]() {
        fixture.run( who, fixture.request( who, "step" ) );
    } );
    CHECK( errors == ( replace ?
                       "item_location lost its target item during a save/load cycle" : "" ) );
    if( replace ) {
        CHECK_FALSE( corpse );
        CHECK( replacement->damage() == damage );
        CHECK_FALSE( who.mind().activity );
    } else {
        CHECK( corpse->damage() > damage );
    }
    CHECK( here.ter( position ) == terrain );
    CHECK( ccb::domains::maps::get_map_damage( here,  position ) == 0 );
    CHECK_FALSE( get_avatar().mind().activity );
}


TEST_CASE( "ground_food_is_harvested_and_consumed_by_the_requesting_actor",
           "[mp_inventory_activity][ground_food_owned]" )
{
    consumption_fixture fixture;
    map &here = get_map();
    npc &who = fixture.remote();
    const tripoint_bub_ms position = who.pos_bub();
    const ter_str_id long_grass( "t_grass_long" );
    const ter_str_id grass( "t_grass" );
    const ter_str_id grazed( "t_grass_grazed" );
    const ter_str_id tall_grass( "t_grass_tall" );
    here.ter_set( position, long_grass );
    const auto selection = ground_food_target::capture( here, position );
    const auto start = [&]( const ground_food_target & target ) {
        return fixture.request( who, "start", [&]( JsonOut & out ) {
            out.member( "kind", "consume_ground" );
            out.member( "ground", target );
            out.member( "allow_consequences", true );
            out.member( "item_type", "meat_cooked" );
        } );
    };
    const auto host_stomach = get_avatar().metabolism().stomach.contains();
    const auto empty = who.metabolism().stomach.contains();
    consumption_events consumed;

    fixture.run( who, start( selection ) );
    CHECK_FALSE( who.mind().activity );
    CHECK( here.ter( position ) == long_grass );
    CHECK( who.metabolism().stomach.contains() == empty );

    const trait_id grazer( "GRAZER" );
    who.set_mutation( grazer );
    who.activate_mutation( grazer );
    REQUIRE( who.has_active_mutation( grazer ) );

    auto wrong_tile = selection;
    wrong_tile.position += tripoint_rel_ms::east;
    fixture.run( who, start( wrong_tile ) );
    CHECK_FALSE( who.mind().activity );
    CHECK( here.ter( position ) == long_grass );

    here.ter_set( position, tall_grass );
    fixture.run( who, start( selection ) );
    CHECK_FALSE( who.mind().activity );
    CHECK( here.ter( position ) == tall_grass );
    here.ter_set( position, long_grass );
    const std::string harvest = start( selection );
    fixture.run( who, harvest );
    REQUIRE( who.mind().activity.id() == activity_id( "ACT_CONSUME" ) );
    CHECK( here.ter( position ) == grass );
    CHECK( who.metabolism().stomach.contains() == empty );
    save_reload_activity( who );

    const bool replace = GENERATE( false, true );
    if( replace ) {
        here.ter_set( position, tall_grass );
    }
    who.mind().activity.moves_left = 1;
    who.set_moves( 100 );
    const auto step = fixture.request( who, "step" );
    fixture.run( who, step );
    CHECK( who.metabolism().stomach.contains() > empty );
    CHECK( get_avatar().metabolism().stomach.contains() == host_stomach );
    CHECK( consumed.actors == std::vector<character_id> { who.getID() } );
    CHECK( here.ter( position ) == ( replace ? tall_grass : grazed ) );
    CHECK( static_cast<bool>( who.mind().activity ) == !replace );
    fixture.run( who, step );
    fixture.run( who, harvest );
    CHECK( consumed.actors == std::vector<character_id> { who.getID() } );
    CHECK( here.ter( position ) == ( replace ? tall_grass : grazed ) );
}


TEST_CASE( "owned_vehicle_refill_preserves_the_selected_tank_and_liquid_through_save",
           "[mp_inventory_activity][vehicle_work_owned]" )
{
    vehicle_control_fixture fixture;
    map &here = get_map();
    npc &who = fixture.remote();
    bind_feedback_player( who, 'a', 701 );
    const tripoint_bub_ms position = who.pos_bub() + tripoint::south;
    vehicle *target = here.add_vehicle( vproto_id( "none" ), position, 0_degrees, 0,
                                        veh_spawn_status::UNDAMAGED );
    REQUIRE( target );
    target->set_owner( who );
    REQUIRE( ccb::domains::vehicles::topology::install_part( *(target),  here, point_rel_ms::zero, vpart_id( "frame" ) ) >= 0 );
    const vpart_id tank_type( "tank_test" );
    const int tank_index = ccb::domains::vehicles::topology::install_part( *(target),  here, point_rel_ms::zero, tank_type );
    REQUIRE( tank_index >= 0 );
    ccb::domains::maps::add_vehicle_to_cache( here,  target );

    const itype_id gasoline( "gasoline" );
    item fuel( gasoline, calendar::turn, 100 );
    item bottle( itype_id( "test_watertight_open_sealed_container_1L" ) );
    REQUIRE( ccb::domains::items::fill_with( bottle,  fuel, 100 ) == 100 );
    who.set_wielded_item( bottle );
    item_location container = who.get_wielded_item();
    item_location original( container, &container->only_item() );
    REQUIRE( original );

    vehicle_work_selection selection;
    selection.action = VEHICLE_REFILL;
    selection.origin = who.pos_abs();
    selection.position = target->abs_part_pos( tank_index );
    selection.mount = target->part( tank_index ).mount_pos3();
    selection.vehicle_uid = target->uid().get_value();
    selection.part_uid = target->part( tank_index ).get_base().uid().get_value();
    selection.owner = target->get_owner();
    selection.part_type = tank_type;
    selection.refill = capture_item_source( who, original );
    auto wrong_part = selection;
    ++wrong_part.part_uid;
    fixture.run( who, vehicle_work_request( fixture, who, wrong_part ) );
    CHECK_FALSE( who.mind().activity );
    CHECK( who.get_moves() == 100 );
    CHECK( original->charges == 100 );

    const auto request = vehicle_work_request( fixture, who, selection );
    fixture.run( who, request );
    REQUIRE( who.mind().activity.id() == activity_id( "ACT_VEHICLE" ) );
    CHECK( who.get_moves() == 0 );
    CHECK( target->part( tank_index ).ammo_remaining() == 0 );
    save_reload_activity( who );

    const bool replace = GENERATE( false, true );
    if( replace ) {
        original.remove_item();
        item new_fuel( gasoline, calendar::turn, 100 );
        REQUIRE( ccb::domains::items::fill_with( *(container),  new_fuel, 100 ) == 100 );
    }
    who.set_moves( 100 );
    const auto step = fixture.request( who, "step" );
    fixture.run( who, step );
    CHECK_FALSE( who.mind().activity );
    CHECK( target->part( tank_index ).ammo_remaining() == ( replace ? 0 : 100 ) );
    CHECK( container->empty() == !replace );
    fixture.run( who, step );
    fixture.run( who, request );
    CHECK( target->part( tank_index ).ammo_remaining() == ( replace ? 0 : 100 ) );
    CHECK( container->empty() == !replace );
    CHECK_FALSE( get_avatar().mind().activity );
}


TEST_CASE( "owned_vehicle_install_rechecks_native_requirements_and_times_work_on_host",
           "[mp_inventory_activity][vehicle_work_owned]" )
{
    const restore_on_out_of_scope restore_turn( calendar::turn );
    const int deck = GENERATE( 0, 1 );
    CAPTURE( deck );
    vehicle_control_fixture fixture;
    map &here = get_map();
    npc &who = fixture.remote();
    bind_feedback_player( who, 'a', 701 );
    const tripoint_bub_ms position = who.pos_bub() + tripoint::south;
    vehicle *target = here.add_vehicle( vproto_id( "none" ), position, 0_degrees, 0,
                                        veh_spawn_status::UNDAMAGED );
    REQUIRE( target );
    target->set_owner( who );
    const vpart_id frame( "frame" );
    REQUIRE( ccb::domains::vehicles::topology::install_part( *(target),  here, point_rel_ms::zero, frame ) >= 0 );
    if( deck != 0 ) {
        REQUIRE( ccb::domains::vehicles::topology::install_part( *(target),  here, tripoint_rel_ms::above, frame ) >= 0 );
        const tripoint_bub_ms upstairs = who.pos_bub() + tripoint::above;
        here.ter_set( upstairs, ter_id( "t_floor" ) );
        who.setpos( here, upstairs, false );
    }
    ccb::domains::maps::add_vehicle_to_cache( here,  target );

    vehicle_work_selection selection;
    selection.action = VEHICLE_INSTALL;
    selection.origin = who.pos_abs();
    selection.mount = tripoint_rel_ms( 1, 0, deck );
    selection.position = ccb::domains::vehicles::topology::mount_to_tripoint_abs( *(target),  selection.mount );
    here.ter_set( here.get_bub( selection.position ), ter_id( "t_floor" ) );
    selection.vehicle_uid = target->uid().get_value();
    selection.owner = target->get_owner();
    selection.part_type = frame;
    const int part_count = target->part_count_real();
    set_time_to_day();
    REQUIRE( who.fine_detail_vision_mod() <= 4 );

    fixture.run( who, vehicle_work_request( fixture, who, selection ) );
    CHECK_FALSE( who.mind().activity );
    CHECK( who.get_moves() == 100 );
    CHECK( target->part_count_real() == part_count );

    who.set_mutation( trait_id( "DEBUG_HS" ) );
    auto wrong_deck = selection;
    wrong_deck.mount.z() = 1 - deck;
    fixture.run( who, vehicle_work_request( fixture, who, wrong_deck ) );
    CHECK_FALSE( who.mind().activity );
    CHECK( target->part_count_real() == part_count );
    REQUIRE( validate_vehicle_work( who, here, *target, selection, nullptr,
                                    item_location() ) );
    fixture.run( who, vehicle_work_request( fixture, who, selection ) );
    REQUIRE( who.mind().activity.id() == activity_id( "ACT_VEHICLE" ) );
    CHECK( who.mind().activity.moves_left == to_moves<int>( 1_seconds ) );
    CHECK( target->part_count_real() == part_count );
    who.mind().activity.moves_left = 1;
    who.set_moves( 100 );
    fixture.run( who, fixture.request( who, "step" ) );
    CHECK_FALSE( who.mind().activity );
    CHECK( target->part_count_real() == part_count + 1 );
    CHECK_FALSE( target->parts_at_relative( selection.mount, false ).empty() );
    CHECK( target->parts_at_relative( wrong_deck.mount, false ).empty() );

    const vpart_id board( "board" );
    const int index = ccb::domains::vehicles::topology::install_part( *(target),  here, selection.mount, board );
    REQUIRE( index >= 0 );
    const std::string old_variant = target->part( index ).variant;
    selection.action = VEHICLE_SHAPE;
    selection.part_type = board;
    selection.part_uid = target->part( index ).get_base().uid().get_value();
    selection.variant = "unknown_variant";
    who.set_moves( 100 );
    fixture.run( who, vehicle_work_request( fixture, who, selection ) );
    CHECK_FALSE( who.mind().activity );
    CHECK( target->part( index ).variant == old_variant );
    selection.variant = old_variant == "horizontal" ? "vertical" : "horizontal";
    REQUIRE( board.obj().variants.count( selection.variant ) == 1 );
    fixture.run( who, vehicle_work_request( fixture, who, selection ) );
    REQUIRE( who.mind().activity.id() == activity_id( "ACT_VEHICLE" ) );
    who.set_moves( 100 );
    fixture.run( who, fixture.request( who, "step" ) );
    CHECK( target->part( index ).variant == selection.variant );
    CHECK( fixture.reload.refresh_vehicle_snapshots == std::vector<int64_t> { selection.vehicle_uid } );
}


TEST_CASE( "vehicle_management_changes_only_the_authenticated_vehicle_and_actor_inventory",
           "[mp_inventory_activity][vehicle_management_owned]" )
{
    vehicle_control_fixture fixture;
    map &here = get_map();
    npc &who = fixture.remote();
    bind_feedback_player( who, 'a', 701 );
    const tripoint_bub_ms position = who.pos_bub() + tripoint::east;
    vehicle *target = here.add_vehicle( vproto_id( "none" ), position, 0_degrees, 0,
                                        veh_spawn_status::UNDAMAGED );
    REQUIRE( target );
    target->set_owner( who );
    const int frame = ccb::domains::vehicles::topology::install_part( *(target),  here, point_rel_ms::zero, vpart_id( "frame" ) );
    REQUIRE( frame >= 0 );
    ccb::domains::maps::add_vehicle_to_cache( here,  target );

    vehicle_control_selection request;
    request.action = "management";
    request.vehicle_id = target->uid().get_value();
    request.position = here.get_abs( position );
    request.management.emplace();
    request.management->origin = who.pos_abs();
    request.management->owner = target->get_owner();
    const auto execute = [&]() {
        fixture.run( who, control_request( fixture, who, request ) );
    };

    SECTION( "a stale owner or an absent part cannot change metadata" ) {
        const std::string before = target->name;
        request.management->operation = "rename";
        request.management->text = "Supply truck";
        request.management->owner = faction_id::NULL_ID();
        REQUIRE( target->has_owner() );
        execute();
        CHECK( target->name == before );
        CHECK( fixture.reload.refresh_vehicle_snapshots.empty() );
        request.management->owner = target->get_owner();
        execute();
        CHECK( target->name == "Supply truck" );
        CHECK( fixture.reload.refresh_vehicle_snapshots == std::vector<int64_t> { request.vehicle_id } );

        request.management->operation = "relabel";
        request.management->text = "Manifest";
        request.management->part_id = target->part( frame ).get_base().uid().get_value() + 1;
        execute();
        CHECK_FALSE( vpart_position( *target, frame ).get_label() );
        --request.management->part_id;
        execute();
        CHECK( vpart_position( *target, frame ).get_label() == std::optional<std::string>( "Manifest" ) );
        CHECK( fixture.reload.refresh_vehicle_snapshots == std::vector<int64_t> { request.vehicle_id } );
    }

    SECTION( "solid fuel is taken once and delivered to the requesting actor" ) {
        const int bunker = ccb::domains::vehicles::topology::install_part( *(target),  here, point_rel_ms::zero, vpart_id( "fuel_bunker" ) );
        REQUIRE( bunker >= 0 );
        const itype_id fuel( "charcoal" );
        REQUIRE( target->part( bunker ).ammo_set( fuel, 50 ) == 50 );
        REQUIRE( who.wear_item( item( itype_id( "backpack" ) ), false ) );
        request.management->operation = "unload_fuel";
        request.management->fuel = fuel;
        target->velocity = 200;
        execute();
        CHECK( target->part( bunker ).ammo_remaining() == 50 );
        CHECK( who.charges_of( fuel ) == 0 );
        target->velocity = 0;

        const std::string packet = control_request( fixture, who, request );
        fixture.run( who, packet );
        CHECK( target->part( bunker ).ammo_remaining() == 0 );
        CHECK( who.charges_of( fuel ) == 50 );
        CHECK( get_avatar().charges_of( fuel ) == 0 );
        fixture.run( who, packet );
        execute();
        CHECK( who.charges_of( fuel ) == 50 );
    }
}


TEST_CASE( "owned_appliance_plug_checks_both_ports_and_applies_the_native_grid_operation",
           "[mp_inventory_activity][appliance_connection_owned]" )
{
    vehicle_control_fixture fixture;
    map &here = get_map();
    npc &who = fixture.remote();
    bind_feedback_player( who, 'a', 701 );
    const bool merge = GENERATE( false, true );
    const tripoint_bub_ms origin = who.pos_bub();
    vehicle *source = make_unconnected_appliance( who, here, origin + tripoint::east, merge );
    vehicle *destination = make_unconnected_appliance( who, here,
        origin + ( merge ? tripoint::south : tripoint::west ), merge );
    const appliance_connection_selection selection{ who.pos_abs(), cable_part_endpoint( *source ),
            cable_part_endpoint( *destination ) };
    const auto request = [&]( const appliance_connection_selection & choice ) {
        return fixture.request( who, "start", [&]( JsonOut & out ) {
            out.member( "kind", "plug_appliance" );
            out.member( "connection", choice );
        } );
    };

    auto forged = selection;
    ++forged.destination.part_id;
    fixture.run( who, request( forged ) );
    forged = selection;
    forged.source.owner = faction_id::NULL_ID();
    fixture.run( who, request( forged ) );
    forged = selection;
    forged.destination = selection.source;
    fixture.run( who, request( forged ) );
    CHECK( fixture.reload.refresh_vehicle_snapshots.empty() );
    REQUIRE( source->part_count_real() == 1 );
    REQUIRE( destination->part_count_real() == 1 );
    CHECK( who.get_moves() == 100 );

    safe_reference<item> laid_cable;
    if( merge ) {
        item cable( itype_id( "jumper_cable_heavy" ) );
        REQUIRE( ccb::domains::items::link_to( cable,  *destination, destination->part( 0 ).mount,
                                link_state::vehicle_battery ).success() );
        laid_cable = here.add_item_or_charges( origin + tripoint::north,
                                               std::move( cable ) ).get_safe_reference();
        REQUIRE( laid_cable );
    }

    who.grab( object_type::VEHICLE, selection.destination.position - who.pos_abs() );
    const std::string start = request( selection );
    fixture.run( who, start );
    const std::vector<int64_t> endpoints{ selection.source.vehicle_id, selection.destination.vehicle_id };
    CHECK( fixture.reload.refresh_vehicle_snapshots == endpoints );
    CHECK( fixture.reload.refresh_observers );
    REQUIRE( source->part_count_real() == 2 );
    if( merge ) {
        CHECK( who.get_grab_type() == object_type::NONE );
        CHECK_FALSE( vehicle::find_vehicle_by_uid( here, selection.destination.vehicle_id ) );
        CHECK( source->part( 1 ).get_base().uid().get_value() == selection.destination.part_id );
        REQUIRE( laid_cable );
        REQUIRE( ccb::domains::items::has_link_data( *(laid_cable) ) );
        CHECK( ccb::domains::items::link( *(laid_cable) ).t_veh.get() == source );
        CHECK( ccb::domains::items::link( *(laid_cable) ).t_abs_pos == source->pos_abs() );
        CHECK( ccb::domains::items::link( *(laid_cable) ).t_mount == source->part( 1 ).mount_pos3() );
        CHECK( ccb::domains::items::link( *(laid_cable) ).t_part_uid == selection.destination.part_id );
    } else {
        REQUIRE( destination->part_count_real() == 2 );
        CHECK( source->part( 1 ).info().has_flag( VPFLAG_POWER_TRANSFER ) );
        CHECK( destination->part( 1 ).info().has_flag( VPFLAG_POWER_TRANSFER ) );
        CHECK( source->part( 1 ).target.first == selection.destination.position );
        CHECK( destination->part( 1 ).target.first == selection.source.position );
    }

    const int moves_after = who.get_moves();
    fixture.run( who, start );
    fixture.run( who, request( selection ) );
    CHECK( source->part_count_real() == 2 );
    CHECK( who.get_moves() == moves_after );
    CHECK( who.amount_of( itype_id( "power_cord" ) ) == 0 );
    CHECK( get_avatar().amount_of( itype_id( "power_cord" ) ) == 0 );
    if( !merge ) {
        CHECK( destination->part_count_real() == 2 );
    }
}


TEST_CASE( "owned_handheld_cable_keeps_the_first_port_and_spends_only_the_original_spool",
           "[mp_inventory_activity][cable_connection_owned]" )
{
    appliance_fixture fixture;
    map &here = get_map();
    npc &who = fixture.remote();
    bind_feedback_player( who, 'a', 701 );
    vehicle &first = *make_unconnected_appliance( who, here, who.pos_bub() + tripoint::east );
    vehicle &second = *make_unconnected_appliance( who, here, who.pos_bub() + tripoint::west );
    const itype_id cord( "jumper_cable_heavy" );
    who.set_wielded_item( item( cord ) );
    item_location spool = who.get_wielded_item();
    REQUIRE( spool );
    const item_source identity = capture_item_source( who, spool );
    REQUIRE_FALSE( identity.path.empty() );
    const auto request = [&]( const cable_link_selection & choice, const item_source & source ) {
        return cable_use_request( fixture, who, cord, source, choice );
    };

    cable_link_selection selection;
    selection.origin = who.pos_abs();
    selection.to_ports = false;
    selection.destination = cable_part_endpoint( first );
    auto wrong_spool = identity;
    ++wrong_spool.path.front();
    fixture.run( who, request( selection, wrong_spool ) );
    CHECK( ccb::domains::items::has_no_links( *(spool) ) );
    fixture.run( who, request( selection, identity ) );
    REQUIRE( spool );
    REQUIRE( ccb::domains::items::has_link_data( *(spool) ) );
    CHECK( ccb::domains::items::link( *(spool) ).target == link_state::vehicle_battery );
    CHECK( ccb::domains::items::link( *(spool) ).t_part_uid == selection.destination->part_id );
    CHECK( first.part_count_real() == 1 );
    CHECK( second.part_count_real() == 1 );

    std::ostringstream saved;
    JsonOut out( saved );
    ccb::domains::character::store_carried_items( who,  out );
    const JsonValue saved_items = json_loader::from_string( saved.str() );
    const auto rng = rng_get_engine();
    ccb::domains::character::load_carried_items( who,  saved_items.get_object() );
    CHECK( rng_get_engine() == rng );
    spool = who.get_wielded_item();
    REQUIRE( spool );
    REQUIRE( spool->uid().get_value() == identity.path.back() );
    REQUIRE( ccb::domains::items::has_link_data( *(spool) ) );
    REQUIRE( ccb::domains::items::link( *(spool) ).t_part_uid == selection.destination->part_id );

    selection.expected_source = ccb::domains::items::link( *(spool) ).source;
    selection.expected_target = ccb::domains::items::link( *(spool) ).target;
    selection.expected_part = ccb::domains::items::link( *(spool) ).t_part_uid;
    selection.first = selection.destination;
    selection.destination = cable_part_endpoint( second );
    who.set_moves( 100 );

    SECTION( "the saved first endpoint must still match" ) {
        auto wrong_first = selection;
        ++wrong_first.first->part_id;
        fixture.run( who, request( wrong_first, identity ) );
        CHECK( ccb::domains::items::link( *(spool) ).t_part_uid == selection.expected_part );
        CHECK( first.part_count_real() == 1 );
        CHECK( second.part_count_real() == 1 );

        first.part( 0 ).last_disconnected = calendar::turn;
        fixture.run( who, request( selection, identity ) );
        CHECK( who.amount_of( cord ) == 1 );
        CHECK( first.part_count_real() == 1 );
        CHECK( second.part_count_real() == 1 );
    }
    SECTION( "completion consumes one spool even when the request is repeated" ) {
        const std::string finish = request( selection, identity );
        fixture.run( who, finish );
        REQUIRE( who.amount_of( cord ) == 0 );
        REQUIRE( first.part_count_real() == 2 );
        REQUIRE( second.part_count_real() == 2 );
        CHECK( first.part( 1 ).target.first == second.abs_part_pos( 0 ) );
        CHECK( second.part( 1 ).target.first == first.abs_part_pos( 0 ) );
        fixture.run( who, finish );
        who.set_moves( 100 );
        fixture.run( who, request( selection, identity ) );
        CHECK( first.part_count_real() == 2 );
        CHECK( second.part_count_real() == 2 );
    }
    SECTION( "a long disconnected spool reels on the host and resumes after save" ) {
        selection.action = "detach";
        selection.destination.reset();
        ccb::domains::items::link( *(spool) ).length = 9;
        fixture.run( who, request( selection, identity ) );
        REQUIRE( who.mind().activity.id() == activity_id( "ACT_REEL_CABLE" ) );
        CHECK( who.mind().activity.moves_left == 600 );
        CHECK( ccb::domains::items::link_has_state( *(spool),  link_state::needs_reeling ) );
        save_reload_activity( who );
        who.mind().activity.moves_left = 1;
        who.set_moves( 100 );
        fixture.run( who, fixture.request( who, "step" ) );
        CHECK_FALSE( who.mind().activity );
        CHECK( who.amount_of( cord ) == 1 );
        CHECK( ccb::domains::items::has_no_links( *(spool) ) );
        CHECK( first.part_count_real() == 1 );
        CHECK( second.part_count_real() == 1 );
    }
    CHECK( get_avatar().amount_of( cord ) == 0 );
    CHECK_FALSE( get_avatar().mind().activity );
}


TEST_CASE( "owned_tow_cable_uses_two_current_parts_and_the_selected_towing_direction",
           "[mp_inventory_activity][cable_connection_owned]" )
{
    appliance_fixture fixture;
    map &here = get_map();
    npc &who = fixture.remote();
    bind_feedback_player( who, 'a', 701 );
    const auto frame = [&]( const tripoint_bub_ms & pos ) {
        vehicle *veh = here.add_vehicle( vproto_id( "none" ), pos, 0_degrees, 0,
                                         veh_spawn_status::UNDAMAGED );
        REQUIRE( veh );
        REQUIRE( ccb::domains::vehicles::topology::install_part( *(veh),  here, point_rel_ms::zero, vpart_id( "frame" ) ) == 0 );
        veh->set_owner( who );
        ccb::domains::maps::add_vehicle_to_cache( here,  veh );
        return veh;
    };
    vehicle *tower = frame( who.pos_bub() + tripoint::east );
    vehicle *towed = frame( who.pos_bub() + tripoint::west );
    const itype_id cord( "hd_tow_cable" );
    who.set_wielded_item( item( cord ) );
    item_location spool = who.get_wielded_item();
    const item_source identity = capture_item_source( who, spool );
    cable_link_selection selection;
    selection.origin = who.pos_abs();
    selection.action = "tow";
    selection.to_towing = true;
    selection.destination = cable_part_endpoint( *tower );
    fixture.run( who, cable_use_request( fixture, who, cord, identity, selection ) );
    REQUIRE( spool );
    REQUIRE( ccb::domains::items::link_has_states( *(spool),  link_state::vehicle_tow, link_state::no_link ) );
    CHECK( ccb::domains::items::link( *(spool) ).t_part_uid == selection.destination->part_id );
    CHECK_FALSE( tower->is_towing() );

    selection.expected_source = ccb::domains::items::link( *(spool) ).source;
    selection.expected_target = ccb::domains::items::link( *(spool) ).target;
    selection.expected_part = ccb::domains::items::link( *(spool) ).t_part_uid;
    selection.first = selection.destination;
    selection.destination = cable_part_endpoint( *towed );
    who.set_moves( 100 );
    fixture.run( who, cable_use_request( fixture, who, cord, identity, selection ) );
    CHECK( who.amount_of( cord ) == 1 );
    CHECK_FALSE( tower->is_towing() );
    CHECK_FALSE( towed->is_towed() );

    selection.to_towing = false;
    const std::string connect = cable_use_request( fixture, who, cord, identity, selection );
    fixture.run( who, connect );
    REQUIRE( tower->tow_data.get_towed() == towed );
    CHECK( towed->tow_data.get_towed_by() == tower );
    CHECK( who.amount_of( cord ) == 0 );
    fixture.run( who, connect );
    CHECK( tower->part_count_real() == 2 );
    CHECK( towed->part_count_real() == 2 );
}


TEST_CASE( "owned_bionic_supply_draws_from_the_selected_ups",
           "[mp_inventory_activity][cable_connection_owned]" )
{
    appliance_fixture fixture;
    npc &who = fixture.remote();
    bind_feedback_player( who, 'a', 701 );
    REQUIRE( who.wear_item( item( itype_id( "backpack" ) ), false ) );
    who.add_bionic( bionic_id( "bio_cable" ) );
    REQUIRE( ccb::domains::character::get_remote_fueled_bionic( who ) == bionic_id( "bio_cable" ) );

    item ups( itype_id( "UPS_off" ) );
    item battery( ccb::domains::items::magazine_default( ups ) );
    battery.ammo_set( battery.ammo_default(), 50 );
    REQUIRE( ups.put_in( battery, pocket_type::MAGAZINE_WELL ).success() );
    REQUIRE( ups.ammo_remaining() > 0 );
    item_location other = who.i_add( ups );
    REQUIRE( other );
    other->set_var( "cable", "plugged_in" );
    item_location device = who.i_add( ups );
    REQUIRE( device );
    const itype_id cord( "jumper_cable" );
    who.set_wielded_item( item( cord ) );
    const item_location spool = who.get_wielded_item();
    const item_source identity = capture_item_source( who, spool );

    cable_link_selection selection;
    selection.origin = who.pos_abs();
    selection.action = "ups";
    selection.device = capture_item_source( who, device );
    who.set_moves( 100 );
    fixture.run( who, cable_use_request( fixture, who, cord, identity, selection ) );
    REQUIRE( ccb::domains::items::link_has_states( *(spool),  link_state::ups, link_state::no_link ) );
    CHECK( ccb::domains::items::link( *(spool) ).s_item_uid == device->uid().get_value() );
    CHECK( ccb::domains::character::get_cable_ups( who ).empty() );

    selection.action = "bionic";
    selection.device.reset();
    selection.expected_source = ccb::domains::items::link( *(spool) ).source;
    selection.expected_device = ccb::domains::items::link( *(spool) ).s_item_uid;
    who.set_moves( 100 );
    fixture.run( who, cable_use_request( fixture, who, cord, identity, selection ) );
    REQUIRE( ccb::domains::items::link_has_states( *(spool),  link_state::ups, link_state::bio_cable ) );
    const std::vector<item *> supplies = ccb::domains::character::get_cable_ups( who );
    REQUIRE( supplies.size() == 1 );
    CHECK( supplies.front() == device.get_item() );
    CHECK( other->ammo_remaining() == 50 );
}


TEST_CASE( "owned_cable_extension_moves_the_chosen_spool_once_and_recovers_it_on_removal",
           "[mp_inventory_activity][cable_connection_owned]" )
{
    appliance_fixture fixture;
    map &here = get_map();
    npc &who = fixture.remote();
    bind_feedback_player( who, 'a', 701 );
    REQUIRE( who.wear_item( item( itype_id( "backpack" ) ), false ) );
    const itype_id small( "jumper_cable" );
    const itype_id long_cord( "jumper_cable_heavy" );
    const item_location receiver = who.i_add( item( long_cord ) );
    REQUIRE( receiver );
    who.set_wielded_item( item( small ) );
    const item_location spool = who.get_wielded_item();
    const item_source identity = capture_item_source( who, spool );
    const item_source receiver_id = capture_item_source( who, receiver );
    cable_link_selection selection;
    selection.origin = who.pos_abs();
    selection.action = "extend";
    selection.device = identity;
    who.set_moves( 100 );
    fixture.run( who, cable_use_request( fixture, who, small, identity, selection ) );
    CHECK( ccb::domains::items::cables( *(receiver) ).empty() );
    CHECK( resolve_item_source( who, here, identity ) == spool );

    selection.device = receiver_id;
    const std::string extend = cable_use_request( fixture, who, small, identity, selection );
    fixture.run( who, extend );
    REQUIRE( ccb::domains::items::cables( *(receiver) ).size() == 1 );
    CHECK( ccb::domains::items::cables( *(receiver) ).front()->typeId() == small );
    CHECK_FALSE( resolve_item_source( who, here, identity ) );
    CHECK( ccb::domains::items::max_link_length( *(receiver) ) == 24 );
    fixture.run( who, extend );
    CHECK( ccb::domains::items::cables( *(receiver) ).size() == 1 );

    selection.action = "remove_extensions";
    selection.device.reset();
    who.set_moves( 100 );
    fixture.run( who, cable_use_request( fixture, who, long_cord, receiver_id, selection ) );
    CHECK( ccb::domains::items::cables( *(receiver) ).empty() );
    CHECK( who.amount_of( small ) == 1 );
    CHECK( who.amount_of( long_cord ) == 1 );
}


TEST_CASE( "owned_vehicle_siphon_uses_the_original_liquid_and_a_live_hose_after_save",
           "[mp_inventory_activity][vehicle_siphon_owned]" )
{
    vehicle_control_fixture fixture;
    map &here = get_map();
    npc &who = fixture.remote();
    bind_feedback_player( who, 'a', 701 );
    REQUIRE( who.wear_item( item( itype_id( "backpack" ) ), false ) );
    const tripoint_bub_ms position = who.pos_bub() + tripoint::east;
    vehicle *target = here.add_vehicle( vproto_id( "none" ), position, 0_degrees, 0,
                                        veh_spawn_status::UNDAMAGED );
    REQUIRE( target );
    target->set_owner( who );
    REQUIRE( ccb::domains::vehicles::topology::install_part( *(target),  here, point_rel_ms::zero, vpart_id( "frame" ) ) >= 0 );
    const int tank = ccb::domains::vehicles::topology::install_part( *(target),  here, point_rel_ms::zero, vpart_id( "tank_test" ) );
    REQUIRE( tank >= 0 );
    const itype_id gasoline( "gasoline" );
    REQUIRE( target->part( tank ).ammo_set( gasoline, 300 ) == 300 );
    ccb::domains::maps::add_vehicle_to_cache( here,  target );

    const item_location bottle = who.i_add( item( itype_id( "bottle_plastic" ), calendar::turn ) );
    REQUIRE( bottle );
    const item &original = target->part( tank ).get_base().only_item();
    const int serving = std::min( 300, std::max( 1, ccb::domains::items::charges_per_volume( original,  250_ml ) ) );
    vehicle_control_selection choice;
    choice.action = "siphon";
    choice.vehicle_id = target->uid().get_value();
    choice.position = here.get_abs( position );
    choice.water.emplace();
    choice.water->operation = "siphon";
    choice.water->tank = target->part( tank ).get_base().uid().get_value();
    choice.water->liquid = original.uid().get_value();
    choice.water->destination.emplace();
    choice.water->destination->kind = LD_ITEM;
    choice.water->destination->source = choice.water->liquid;
    choice.water->destination->container = capture_item_source( who, bottle );

    fixture.run( who, control_request( fixture, who, choice ) );
    CHECK_FALSE( who.mind().activity );
    CHECK( target->part( tank ).ammo_remaining() == 300 );
    item_location hose = who.i_add( item( itype_id( "hose" ), calendar::turn ) );
    REQUIRE( hose );
    who.invalidate_crafting_inventory();
    fixture.run( who, control_request( fixture, who, choice ) );
    REQUIRE( who.mind().activity.id() == activity_id( "ACT_FILL_LIQUID" ) );
    CHECK( bottle->empty() );
    save_reload_activity( who );

    const std::string change = GENERATE( "none", "hose", "liquid" );
    if( change == "hose" ) {
        hose.remove_item();
        who.invalidate_crafting_inventory();
    } else if( change == "liquid" ) {
        target->part( tank ).ammo_unset();
        REQUIRE( target->part( tank ).ammo_set( gasoline, 300 ) == 300 );
    }
    const auto step = fixture.request( who, "step" );
    fixture.run( who, step );
    if( change == "none" ) {
        REQUIRE_FALSE( bottle->empty() );
        CHECK( bottle->only_item().charges == serving );
        CHECK( target->part( tank ).ammo_remaining() == 300 - serving );
        fixture.run( who, step );
        CHECK( bottle->only_item().charges == serving );
        CHECK( target->part( tank ).ammo_remaining() == 300 - serving );
    } else {
        CHECK_FALSE( who.mind().activity );
        CHECK( bottle->empty() );
        CHECK( target->part( tank ).ammo_remaining() == 300 );
    }
}


TEST_CASE( "owned_vehicle_siphon_drinks_once_from_the_selected_tank_after_save",
           "[mp_inventory_activity][vehicle_siphon_owned]" )
{
    vehicle_control_fixture fixture;
    map &here = get_map();
    npc &who = fixture.remote();
    bind_feedback_player( who, 'a', 701 );
    who.set_thirst( 100 );
    const auto origin = who.pos_bub( here );
    const auto position = origin + tripoint::east;
    vehicle *target = here.add_vehicle( vproto_id( "none" ), position, 0_degrees, 0,
                                        veh_spawn_status::UNDAMAGED );
    REQUIRE( target );
    target->set_owner( who );
    REQUIRE( ccb::domains::vehicles::topology::install_part( *(target),  here, point_rel_ms::zero, vpart_id( "frame" ) ) >= 0 );
    REQUIRE( ccb::domains::vehicles::topology::install_part( *(target),  here, point_rel_ms::zero, vpart_id( "tank_test" ) ) >= 0 );
    const itype_id clean_water( "water_clean" );
    const int tank = test_water_tank( *target, clean_water );
    ccb::domains::maps::add_vehicle_to_cache( here,  target );

    auto choice = control_choice( who, *target, "siphon" );
    choice.position = here.get_abs( position );
    choice.water.emplace();
    choice.water->operation = "siphon_drink";
    choice.water->tank = target->part( tank ).get_base().uid().get_value();
    choice.water->liquid = target->part( tank ).get_base().only_item().uid().get_value();
    fixture.run( who, control_request( fixture, who, choice ) );
    CHECK_FALSE( who.mind().activity );

    item_location hose( map_cursor( get_map(), origin ), &here.add_item( origin, item( itype_id( "hose" ) ) ) );
    auto wrong_liquid = choice;
    wrong_liquid.water->liquid = choice.water->tank;
    fixture.run( who, control_request( fixture, who, wrong_liquid ) );
    CHECK_FALSE( who.mind().activity );

    fixture.run( who, control_request( fixture, who, choice ) );
    REQUIRE( who.mind().activity.id() == activity_id( "ACT_CONSUME" ) );
    CHECK( target->part( tank ).ammo_remaining() == 4 );
    save_reload_activity( who );

    const std::string change = GENERATE( "none", "hose", "liquid", "owner" );
    if( change == "hose" ) {
        hose.remove_item();
    } else if( change == "liquid" ) {
        target->part( tank ).ammo_unset();
        REQUIRE( target->part( tank ).ammo_set( clean_water, 4 ) == 4 );
    } else if( change == "owner" ) {
        target->set_owner( faction_id::NULL_ID() );
    }

    const std::string before = needs_state( who );
    const std::string host = needs_state( get_avatar() );
    const auto completed = finish_consumption( who, &fixture );
    const int remaining = change == "none" ? 3 : 4;
    CHECK( target->part( tank ).ammo_remaining() == remaining );
    CHECK( needs_state( get_avatar() ) == host );
    const std::string after = needs_state( who );
    CHECK( ( after != before ) == ( change == "none" ) );
    fixture.run( who, completed.request );
    CHECK( target->part( tank ).ammo_remaining() == remaining );
    CHECK( needs_state( who ) == after );
}


TEST_CASE( "replicated_tank_deltas_keep_liquid_identity_for_the_next_sip",
           "[mp_inventory_activity][vehicle_siphon_owned]" )
{
    vehicle_control_fixture fixture;
    npc &who = fixture.remote();
    map &here = get_map();
    const auto position = who.pos_bub( here ) + tripoint::east;
    vehicle *target = here.add_vehicle( vproto_id( "none" ), position, 0_degrees, 0,
                                        veh_spawn_status::UNDAMAGED );
    REQUIRE( target );
    REQUIRE( ccb::domains::vehicles::topology::install_part( *(target),  here, point_rel_ms::zero, vpart_id( "frame" ) ) >= 0 );
    const int tank = ccb::domains::vehicles::topology::install_part( *(target),  here, point_rel_ms::zero, vpart_id( "tank_test" ) );
    REQUIRE( tank >= 0 );
    REQUIRE( test_water_tank( *target ) == tank );
    target->refresh();
    ccb::domains::maps::add_vehicle_to_cache( here,  target );
    target->ensure_uid();
    const int64_t vehicle_uid = target->uid().get_value();
    const int64_t liquid_uid = target->part( tank ).get_base().only_item().uid().get_value();
    const auto absolute = here.get_abs( position );
    const auto row = [&]( const std::string & payload ) {
        return R"({"type":"vehicle_step","vehicles":[{"nid":1,"uid":)" + std::to_string( vehicle_uid ) +
               R"(,"x":)" + std::to_string( absolute.x() ) + R"(,"y":)" + std::to_string( absolute.y() ) +
               R"(,"z":)" + std::to_string( absolute.z() ) + payload + "}]}";
    };
    const auto full = row( R"(,"snapshot":)" + serialize( *target ) );
    here.destroy_vehicle( target );
    cata_mp::set_client_mode( true );
    const auto original_rng = rng_get_engine();
    REQUIRE( cata_mp::client_apply_message( full ) );
    const auto at = here.veh_at( position );
    REQUIRE( at );
    const auto update = [&]( int64_t uid, int amount ) {
        return row( R"(,"parts":[{"i":)" + std::to_string( tank ) +
                    R"(,"fuel_type":"water_clean","liquid_uid":)" + std::to_string( uid ) +
                    R"(,"fuel_amt":)" + std::to_string( amount ) + "}]" );
    };
    REQUIRE( cata_mp::client_apply_message( update( liquid_uid, 3 ) ) );
    REQUIRE( cata_mp::client_apply_message( update( 0, 2 ) ) );
    const vehicle_part &tank_replica = at->vehicle().part( tank );
    CHECK( tank_replica.ammo_remaining() == 3 );
    CHECK( tank_replica.get_base().only_item().uid().get_value() == liquid_uid );
    CHECK( rng_get_engine() == original_rng );
}


TEST_CASE( "owned_vehicle_mending_requires_the_selected_fault_part_and_resources",
           "[mp_inventory_activity][vehicle_mending_owned]" )
{
    vehicle_control_fixture fixture;
    set_time_to_day();
    map &here = get_map();
    npc &who = fixture.remote();
    bind_feedback_player( who, 'a', 701 );
    vehicle *veh = here.add_vehicle( vproto_id( "none" ), who.pos_bub() + tripoint::south, 0_degrees,
                                     0, veh_spawn_status::UNDAMAGED );
    REQUIRE( veh );
    veh->set_owner( who );
    REQUIRE( ccb::domains::vehicles::topology::install_part( *(veh),  here, point_rel_ms::zero, vpart_id( "frame" ) ) >= 0 );
    const vpart_id engine( "engine_v6" );
    int part = ccb::domains::vehicles::topology::install_part( *(veh),  here, point_rel_ms::zero, engine );
    REQUIRE( part >= 0 );
    ccb::domains::maps::add_vehicle_to_cache( here,  veh );
    const fault_id fault( "fault_engine_belt_drive" );
    const fault_fix_id fix( "mend_fault_engine_belt_drive_replace" );
    const itype_id belt( "drivebelt" );
    const skill_id mechanics( "mechanics" );
    item_location target = veh->part_base( part );
    REQUIRE( ccb::domains::items::set_fault( *(target),  fault, true, nullptr, true ) );
    const item_repair::mending_selection selection{ item_repair::capture_target( who, target ),
            fault, fix };
    REQUIRE( selection.target.source.kind == "vehicle_part" );
    const auto start = [&]( const item_repair::mending_selection & choice ) {
        who.set_moves( 100 );
        return fixture.run( who, fixture.request( who, "start", [&]( JsonOut & out ) {
            out.member( "kind", "mend_fault" );
            out.member( "mend", choice );
            out.member( "duration", 0 );
        } ) );
    };

    who.i_add( item( itype_id( "wrench" ) ) );
    who.set_skill_level( mechanics, 2 );
    start( selection );
    CHECK_FALSE( who.mind().activity );
    item_location spare = who.i_add( item( belt ) );
    REQUIRE( spare );
    who.set_skill_level( mechanics, 0 );
    who.set_knowledge_level( mechanics, 0 );
    start( selection );
    REQUIRE_FALSE( who.mind().activity );

    who.set_skill_level( mechanics, 2 );
    item_repair::mending_selection forged = selection;
    forged.fix = fault_fix_id( "mend_fault_fail_to_feed_manual_feed" );
    start( forged );
    CHECK_FALSE( who.mind().activity );
    forged = selection;
    forged.debug_toggle = true;
    forged.expected_fault = true;
    start( forged );
    CHECK_FALSE( who.mind().activity );
    REQUIRE( ccb::domains::items::has_fault( *(target),  fault ) );
    REQUIRE( who.has_amount( belt, 1 ) );

    start( selection );
    REQUIRE( who.mind().activity.id() == activity_id( "ACT_MEND_ITEM" ) );
    CHECK( who.mind().activity.execution() == activity_execution::authoritative );
    CHECK( who.mind().activity.moves_left == to_moves<int>( 5_minutes ) );
    save_reload_activity( who );
    bool success = false;
    bool has_belt = true;
    SECTION( "same part and resources" ) {
        success = true;
        has_belt = false;
    }
    SECTION( "replacement part at the original mount" ) {
        ccb::domains::vehicles::topology::remove_part( *(veh),  veh->part( part ) );
        REQUIRE( veh->part( part ).removed );
        ccb::domains::vehicles::topology::part_removal_cleanup( *(veh),  here );
        part = ccb::domains::vehicles::topology::install_part( *(veh),  here, point_rel_ms::zero, engine );
        REQUIRE( part >= 0 );
        ccb::domains::maps::add_vehicle_to_cache( here,  veh );
        target = veh->part_base( part );
        REQUIRE( ccb::domains::items::set_fault( *(target),  fault, true, nullptr, true ) );
    }
    SECTION( "belt removed before completion" ) {
        spare.remove_item();
        has_belt = false;
    }
    who.mind().activity.moves_left = 1;
    who.set_moves( 100 );
    const std::string step = fixture.request( who, "step" );
    fixture.run( who, step );
    REQUIRE_FALSE( who.mind().activity );
    CHECK( ccb::domains::items::has_fault( *(target),  fault ) == !success );
    CHECK( who.has_amount( belt, 1 ) == has_belt );
    fixture.run( who, step );
    CHECK( ccb::domains::items::has_fault( *(target),  fault ) == !success );
    CHECK( who.has_amount( belt, 1 ) == has_belt );
    CHECK_FALSE( get_avatar().mind().activity );
}
