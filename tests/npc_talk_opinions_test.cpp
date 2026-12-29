#include "npc_talk_test_helpers.h"
#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM
    #include "domains/systems/debug.h"
    #include "scripting/lua_platform/lua_platform_runtime_internal.h"
#endif

static const itype_id itype_bottle_glass( "bottle_glass" );
static const itype_id itype_broken_yrax_triakis( "broken_yrax_triakis" );
static const itype_id itype_debug_backpack( "debug_backpack" );
static const itype_id itype_test_rock( "test_rock" );

static const mission_type_id mission_TEST_MISSION_FIND_ITEM( "TEST_MISSION_FIND_ITEM" );
static const mission_type_id mission_TEST_MISSION_GOAL_CONDITION1( "TEST_MISSION_GOAL_CONDITION1" );

static const mtype_id mon_zombie( "mon_zombie" );

TEST_CASE( "test_topic_item_mutator", "[npc_talk]" )
{
    dialogue d;
    prep_test( d );
    Character &player_character = get_avatar();
    clear_avatar();
    global_variables &globvars = get_globals();
    globvars.clear_global_values();

    player_character.inventory_state().inv->add_item( item( itype_bottle_glass ) );
    CHECK( player_character.has_amount( itype_bottle_glass, 1 ) );
    d.add_topic( "TALK_TEST_TOPIC_ITEM_MUTATOR" );
    gen_response_lines( d, 2 );
    talk_response &chosen = d.responses[0];
    CHECK( chosen.text == "This is a repeated item bottle_glass test response" );
    d.add_topic( chosen.success.next_topic );
    gen_dynamic_line( d );
    gen_response_lines( d, 1 );
    chosen = d.responses[0];
    chosen.success.apply( d );
    CHECK( globvars.get_global_value( "key1" ) == "bottle_glass" );
}

TEST_CASE( "dialogue_opinions_belong_to_the_interlocutor", "[npc_talk][multiplayer]" )
{
    dialogue host_dialogue;
    npc &provider = prep_test( host_dialogue );
    provider.op_of_u = npc_opinion();
    host_dialogue.actor( true )->set_npc_trust( 12 );
    host_dialogue.actor( true )->add_debt( 900 );

    npc remote;
    remote.bind_world( provider.world() );
    remote.normalize();
    ccb::domains::character::setID( remote,  character_id( 700001 ) );
    REQUIRE( remote.getID() != get_avatar().getID() );
    dialogue remote_dialogue( get_talker_for( remote ), get_talker_for( provider ) );
    REQUIRE( remote_dialogue.const_actor( true )->get_npc_trust() == 0 );
    REQUIRE( remote_dialogue.const_actor( true )->debt() == 0 );
    remote_dialogue.actor( true )->set_npc_trust( -4 );
    remote_dialogue.actor( true )->set_npc_fear( 8 );
    remote_dialogue.actor( true )->add_debt( 200 );
    remote_dialogue.actor( true )->add_sold( 50 );

    // Switching back and forth must not retarget existing wrappers or clones.
    host_dialogue.actor( true )->add_debt( 100 );
    const const_dialogue condition( static_cast<const const_dialogue &>( remote_dialogue ) );
    dialogue copied( remote_dialogue );
    dialogue moved( std::move( copied ) );
    moved.actor( true )->add_debt( 25 );
    CHECK( condition.const_actor( true )->debt() == 225 );
    CHECK( remote_dialogue.const_actor( true )->debt() == 225 );
    CHECK( host_dialogue.const_actor( true )->debt() == 1000 );
    CHECK( host_dialogue.const_actor( true )->get_npc_trust() == 12 );
    CHECK( provider.op_of_u.owed == 1000 );
    CHECK( provider.op_of_u.sold == 0 );
    CHECK( condition.const_actor( true )->sold() == 50 );

    // Reversed roles use the same relationship, including const-only contexts.
    dialogue reverse( get_talker_for( provider ), get_talker_for( remote ) );
    CHECK( reverse.const_actor( false )->get_npc_fear() == 8 );
    const const_dialogue readonly( get_talker_for( remote )->const_clone(),
                                   get_talker_for( provider )->const_clone() );
    CHECK( readonly.const_actor( true )->get_npc_trust() == -4 );
}

TEST_CASE( "event_eoc_with_monster_and_fake_shooter_preserves_npc_opinions",
           "[npc_talk][eoc][npc_opinion_event]" )
{
    dialogue setup;
    prep_test( setup );
    monster target( mon_zombie );
    standard_npc shooter( &g->runtime(), "temporary monster shooter" );
    shooter.set_fake( true );
    shooter.personality.aggression = 0;
    shooter.personality.bravery = 0;
    dialogue event_dialogue( get_talker_for( target ), get_talker_for( shooter ) );
    REQUIRE( mission_dialogue::participants_live( event_dialogue ) );
    REQUIRE( event_dialogue.const_actor( false )->get_const_character() == nullptr );

    std::ostringstream before;
    JsonOut before_json( before );
    shooter.serialize( before_json );
    int applications = 0;
    talk_effect_t effect;
    effect.set_effect( talk_effect_fun_t( [&applications, &target, &shooter]( dialogue & d ) {
        CHECK( d.actor( false )->get_monster() == &target );
        CHECK( d.actor( true )->get_npc() == &shooter );
        ++applications;
    } ) );

    // Even the default zero opinion used to assert after applying the effect.
    effect.apply( event_dialogue );
    effect.opinion.trust = 7;
    effect.apply( event_dialogue );
    CHECK( applications == 2 );
    std::ostringstream after;
    JsonOut after_json( after );
    shooter.serialize( after_json );
    CHECK( ( before.str() == after.str() ) );
}

TEST_CASE( "npc_opinion_writes_require_a_live_character_interlocutor",
           "[npc_talk][npc_opinion_event]" )
{
    dialogue setup;
    npc &provider = prep_test( setup );
    provider.op_of_u.trust = 19;
    provider.op_of_u.owed = 123;
    monster target( mon_zombie );
    npc speaker;
    speaker.bind_world( provider.world() );
    speaker.normalize();
    ccb::domains::character::setID( speaker,  character_id( 700091 ) );
    dialogue d;
    SECTION( "monster has no character identity" ) {
        d = dialogue( get_talker_for( target ), get_talker_for( provider ) );
    }
    SECTION( "character identity changed after binding" ) {
        d = dialogue( get_talker_for( speaker ), get_talker_for( provider ) );
        ccb::domains::character::setID( speaker,  character_id( 700092 ), true );
    }
    std::ostringstream before;
    JsonOut before_json( before );
    provider.serialize( before_json );
    // Snapshot the shared engine to check that the writes do not advance it.
    // NOLINTNEXTLINE(cata-determinism)
    const std::string rng_before = gameplay_rng_state();
    talker &receiver = *d.actor( true );
    receiver.set_npc_trust( 3 );
    receiver.set_npc_fear( 4 );
    receiver.set_npc_value( 5 );
    receiver.set_npc_anger( 6 );
    receiver.add_debt( 100 );
    receiver.add_sold( 200 );
    npc_opinion delta;
    delta.trust = 10;
    delta.owed = 20;
    receiver.add_opinion( delta );
    CHECK( receiver.get_npc_trust() == 0 );
    CHECK( receiver.get_npc_fear() == 0 );
    CHECK( receiver.get_npc_value() == 0 );
    CHECK( receiver.get_npc_anger() == 0 );
    CHECK( receiver.debt() == 0 );
    CHECK( receiver.sold() == 0 );
    std::ostringstream after;
    JsonOut after_json( after );
    provider.serialize( after_json );
    CHECK( ( before.str() == after.str() ) );
    CHECK( gameplay_rng_state() == rng_before );
}

TEST_CASE( "dialogue_trials_and_hostility_use_the_same_player_opinion", "[npc_talk][multiplayer]" )
{
    dialogue host_dialogue;
    npc &provider = prep_test( host_dialogue );
    provider.op_of_u = npc_opinion();
    provider.personality.aggression = 0;
    provider.op_of_u.trust = 10;
    provider.op_of_u.fear = 20;
    provider.op_of_u.anger = 25;
    npc remote;
    remote.bind_world( provider.world() );
    remote.normalize();
    ccb::domains::character::setID( remote,  character_id( 700001 ) );
    dialogue remote_dialogue( get_talker_for( remote ), get_talker_for( provider ) );
    talker &remote_provider = *remote_dialogue.actor( true );
    remote_provider.set_npc_trust( -2 );
    remote_provider.set_npc_fear( 0 );
    remote_provider.set_npc_anger( 25 );

    CHECK_FALSE( host_dialogue.const_actor( true )->turned_hostile() );
    CHECK( remote_provider.turned_hostile() );
    CHECK_FALSE( host_dialogue.const_actor( true )->check_hostile_response( 1 ) );
    CHECK( remote_provider.check_hostile_response( 1 ) );
    CHECK( host_dialogue.const_actor( true )->trial_chance_mod( "lie" ) -
           remote_provider.trial_chance_mod( "lie" ) == 36 );
    CHECK( remote_provider.parse_mod( "TRUST", 3 ) == -6 );
    CHECK( remote_provider.parse_mod( "FEAR", 2 ) == 0 );
    CHECK( remote_provider.opinion_text() == provider.opinion_text( remote.getID() ) );

    // Looking at an unknown participant does not allocate a saved relationship
    // or advance gameplay randomness.
    std::ostringstream before;
    JsonOut before_json( before );
    provider.serialize( before_json );
    const std::string rng_before = gameplay_rng_state();
    const npc &readonly = provider;
    CHECK( readonly.opinion_of( character_id( 700002 ) ).trust == 0 );
    std::ostringstream after;
    JsonOut after_json( after );
    provider.serialize( after_json );
    CHECK( after.str() == before.str() );
    CHECK( gameplay_rng_state() == rng_before );
}

TEST_CASE( "npc_opinions_keep_their_owners_across_save_and_reload",
           "[npc_talk][save][multiplayer]" )
{
    dialogue d;
    npc &provider = prep_test( d );
    const character_id host = get_avatar().getID();
    const character_id remote( 700001 );
    provider.op_of_u = npc_opinion();
    provider.op_of_u.trust = 14;
    provider.op_of_u.owed = 500;
    provider.opinion_of( remote ).trust = -3;
    provider.opinion_of( remote ).owed = 80;
    provider.opinion_of( remote ).sold = 150;
    std::ostringstream encoded;
    JsonOut out( encoded );
    provider.serialize( out );

    npc restored;
    restored.bind_world( provider.world() );
    restored.deserialize( json_loader::from_string( encoded.str() ).get_object() );
    CHECK( restored.opinion_of( host ).trust == 14 );
    CHECK( restored.opinion_of( remote ).trust == -3 );
    CHECK( restored.opinion_of( remote ).owed == 80 );
    CHECK( restored.opinion_of( remote ).sold == 150 );

    // Client replicas may have a different local avatar. The saved legacy slot
    // must remain the host's relationship, not silently become the client's.
    const on_out_of_scope restore_player_id( [host]() {
        ccb::domains::character::setID( get_avatar(),  host, true );
    } );
    ccb::domains::character::setID( get_avatar(),  remote, true );
    npc replica;
    replica.bind_world( provider.world() );
    replica.deserialize( json_loader::from_string( encoded.str() ).get_object() );
    const int replica_host_debt = replica.opinion_of( host ).owed;
    const int replica_remote_debt = replica.opinion_of( remote ).owed;
    ccb::domains::character::setID( get_avatar(),  host, true );
    CHECK( replica_host_debt == 500 );
    CHECK( replica_remote_debt == 80 );

    // Loading another save into the same object must discard stale entries.
    restored.opinion_of( character_id( 700002 ) ).trust = 99;
    // Character loading expects an unassigned identity.
    ccb::domains::character::setID( restored,  character_id(), true );
    restored.deserialize( json_loader::from_string( encoded.str() ).get_object() );
    CHECK( std::as_const( restored ).opinion_of( character_id( 700002 ) ).trust == 0 );
}

TEST_CASE( "legacy_npc_opinion_is_not_inherited_by_the_first_remote_speaker",
           "[npc_talk][save][multiplayer]" )
{
    dialogue d;
    npc &provider = prep_test( d );
    provider.op_of_u = npc_opinion();
    provider.op_of_u.trust = 9;
    provider.op_of_u.owed = 300;
    std::ostringstream encoded;
    JsonOut out( encoded );
    provider.serialize( out );
    // Keep the native save representation, dropping only the newly added keys.
    std::ostringstream legacy;
    JsonOut legacy_json( legacy );
    legacy_json.start_object();
    std::istringstream input( encoded.str() );
    TextJsonIn source( input );
    source.start_object();
    while( !source.end_object() ) {
        const std::string name = source.get_member_name();
        const int start = source.tell();
        source.skip_value();
        std::string value = source.substr( start, source.tell() - start );
        value.erase( value.find_last_not_of( std::string{ ' ', '\t', '\r', '\n', ',' } ) + 1 );
        if( name != "op_of_u_owner" && name != "opinions" ) {
            legacy_json.member( name );
            legacy << value;
            legacy_json.set_need_separator();
        }
    }
    legacy_json.end_object();
    npc restored;
    restored.bind_world( &g->runtime() );
    restored.deserialize( json_loader::from_string( legacy.str() ).get_object() );
    npc remote;
    remote.bind_world( &g->runtime() );
    remote.normalize();
    ccb::domains::character::setID( remote,  character_id( 700001 ) );
    dialogue remote_dialogue( get_talker_for( remote ), get_talker_for( restored ) );
    CHECK( remote_dialogue.const_actor( true )->debt() == 0 );
    remote_dialogue.actor( true )->add_debt( 20 );
    dialogue host_dialogue( get_talker_for( get_avatar() ), get_talker_for( restored ) );
    CHECK( host_dialogue.const_actor( true )->debt() == 300 );
    CHECK( host_dialogue.const_actor( true )->get_npc_trust() == 9 );
    CHECK( remote_dialogue.const_actor( true )->debt() == 20 );
}

TEST_CASE( "interleaved_dialogues_isolate_selected_missions_and_preserve_clones",
           "[npc_talk][mission][multiplayer]" )
{
    clear_avatar();
    clear_map();
    avatar &host = get_avatar();
    ccb::domains::character::reset_all_missions( host );
    get_missions().clear_all();
    npc &provider = create_test_talker();
    npc &remote = spawn_npc( point_bub_ms( 26, 25 ), "test_talker" );
    clear_character( remote, true );
    const on_out_of_scope cleanup( [&]() {
        ccb::domains::character::reset_all_missions( host );
        ccb::domains::character::reset_all_missions( remote );
        get_missions().clear_all();
        clear_npcs();
    } );

    mission *host_available = get_missions().reserve_new(
                                  mission_TEST_MISSION_FIND_ITEM, provider.getID() );
    mission *remote_available = get_missions().reserve_new(
                                    mission_TEST_MISSION_GOAL_CONDITION1, provider.getID() );
    REQUIRE( host_available != nullptr );
    REQUIRE( remote_available != nullptr );
    provider.chatbin.missions = { host_available, remote_available };

    dialogue host_dialogue( get_talker_for( host ), get_talker_for( provider ) );
    dialogue remote_dialogue( get_talker_for( remote ), get_talker_for( provider ) );
    CHECK( host_dialogue.const_actor( true )->selected_mission() == nullptr );
    CHECK( remote_dialogue.const_actor( true )->selected_mission() == nullptr );

    host_dialogue.actor( true )->select_mission( host_available );
    remote_dialogue.actor( true )->select_mission( remote_available );
    CHECK( host_dialogue.const_actor( true )->selected_mission() == host_available );
    CHECK( remote_dialogue.const_actor( true )->selected_mission() == remote_available );

    const_dialogue host_const_copy( static_cast<const const_dialogue &>( host_dialogue ) );
    dialogue remote_copy( remote_dialogue );
    CHECK( host_const_copy.const_actor( true )->selected_mission() == host_available );
    CHECK( remote_copy.const_actor( true )->selected_mission() == remote_available );
    CHECK( remote_copy.actor( true )->selected_mission() == remote_available );

    dialogue third_session( get_talker_for( host ), get_talker_for( provider ) );
    CHECK( third_session.const_actor( true )->selected_mission() == nullptr );

    talk_effect_t assign_effect(
        json_loader::from_string( R"({"effect":"assign_mission"})" ).get_object(),
        "effect", "test" );
    assign_effect.apply( remote_dialogue );
    CHECK( remote_available->get_assigned_player_id() == remote.getID() );
    CHECK( remote.get_active_missions() == std::vector<mission *> { remote_available } );
    CHECK( host.get_active_missions().empty() );
    CHECK( host_dialogue.const_actor( true )->selected_mission() == host_available );
    CHECK( host_dialogue.const_actor( true )->assigned_missions().empty() );
    CHECK( remote_dialogue.const_actor( true )->assigned_missions() ==
           std::vector<mission *> { remote_available } );

    assign_effect.apply( host_dialogue );
    CHECK( host_available->get_assigned_player_id() == host.getID() );
    CHECK( host.get_active_missions() == std::vector<mission *> { host_available } );
    CHECK( host_dialogue.const_actor( true )->assigned_missions() ==
           std::vector<mission *> { host_available } );
    CHECK( remote_dialogue.const_actor( true )->assigned_missions() ==
           std::vector<mission *> { remote_available } );

    item rock( itype_test_rock );
    REQUIRE( remote.wield( rock ) );
    REQUIRE( remote.has_amount( itype_test_rock, 1 ) );
    const talk_predicate cond_complete = dialogue_data::actor_state( "mission_complete", true );
    const talk_predicate cond_incomplete = dialogue_data::actor_state( "mission_incomplete", true );
    const talk_predicate cond_has_remote =
        dialogue_data::has_mission( str_or_var( "TEST_MISSION_GOAL_CONDITION1" ) );
    CHECK( cond_complete( remote_dialogue ) );
    CHECK_FALSE( cond_incomplete( remote_dialogue ) );
    CHECK( cond_has_remote( remote_dialogue ) );
    CHECK_FALSE( cond_complete( host_dialogue ) );
    CHECK( cond_incomplete( host_dialogue ) );
    CHECK_FALSE( cond_has_remote( host_dialogue ) );

    const int host_value_before = provider.opinion_of( host.getID() ).value;
    const int remote_value_before = provider.opinion_of( remote.getID() ).value;
    talk_effect_t success_effect(
        json_loader::from_string( R"({"effect":"mission_success"})" ).get_object(),
        "effect", "test" );
    success_effect.apply( remote_dialogue );
    CHECK( remote_available->has_succeeded() );
    CHECK( host_available->in_progress() );
    CHECK( provider.opinion_of( remote.getID() ).value > remote_value_before );
    CHECK( provider.opinion_of( host.getID() ).value == host_value_before );
}

#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM
TEST_CASE( "dialogue_npc_credit_reward_handlers_add_owed_without_lua_error",
           "[npc_talk][lua][dialogue]" )
{
    dialogue d;
    npc &merchant = prep_test( d );
    merchant.op_of_u = npc_opinion();
    d.add_topic( "TALK_EXODII_MERCHANT_mission_1_complete" );

    const std::string exodii_errors = capture_debugmsg_during( [&]() {
        cata::lua_platform::detail::invoke_ordered_dialogue_action(
            "ccb", "dlg_act_exodii_merchant_mission_1_complete", d );
    } );
    CHECK( exodii_errors.empty() );
    CHECK( merchant.op_of_u.owed == 50000 );

    const std::string refugee_errors = capture_debugmsg_during( [&]() {
        cata::lua_platform::detail::invoke_ordered_dialogue_action(
            "ccb", "dlg_act_free_merchants_merchant_exodii_mission_meet_free_merchants_6", d );
    } );
    CHECK( refugee_errors.empty() );
    CHECK( merchant.op_of_u.owed == 60000 );

    avatar &you = get_avatar();
    REQUIRE( you.wear_item( item( itype_debug_backpack ) ) );
    REQUIRE( you.i_add( item( itype_broken_yrax_triakis ) ) );
    REQUIRE( you.has_amount( itype_broken_yrax_triakis, 1 ) );
    merchant.op_of_u.owed = -100000;
    const std::string robofac_errors = capture_debugmsg_during( [&]() {
        cata::lua_platform::detail::invoke_ordered_dialogue_action(
            "ccb", "dlg_act_robofac_intercom_sell_yrax_toys_robofac_intercom_sell_broken_4", d );
    } );
    CHECK( robofac_errors.empty() );
    CHECK( merchant.op_of_u.owed == -99000 );
}
#endif // CATA_ENABLE_LUA_PLATFORM

