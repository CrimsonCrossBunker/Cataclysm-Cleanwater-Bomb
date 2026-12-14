#include "lua_platform_effects_test_helpers.h"
#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM

static const efftype_id effect_pet( "pet" );
static const faction_id faction_your_followers( "your_followers" );

TEST_CASE( "lua_platform_finish_dialogue_matches_native_topic_change",
           "[lua][platform][npc][semantic]" )
{
    effect_fixture fixture;
    npc native;
    if( g != nullptr ) {
        native.bind_world( &g->runtime() );
    }
    native.normalize();
    native.chatbin.first_topic = "TALK_TEST";
    fixture.other.chatbin.first_topic = "TALK_TEST";
    native.set_attitude( NPCATT_FOLLOW );
    fixture.other.set_attitude( NPCATT_FOLLOW );
    talk_function::end_conversation( native );
    sol::table npcs = fixture.lua.create_table();
    cata::lua_platform::install_npc_domain_services(
    npcs, [&]() {
        return fixture.runtime;
    },
    [&]() {
        return fixture.world;
    }, []() {}, []() {} );
    sol::protected_function finish = npcs["dialogue"]["finish"];
    for( const bool first : {
             true, false
         } ) {
        sol::protected_function_result call = finish( fixture.handle( true ) );
        REQUIRE( call.valid() );
        sol::table result = call;
        REQUIRE( result["ok"].get<bool>() );
        sol::table value = result["value"];
        CHECK( value["changed"].get<bool>() == first );
        CHECK( value["topic_after"].get<std::string>() == "TALK_DONE" );
        CHECK( fixture.other.chatbin.first_topic == native.chatbin.first_topic );
        CHECK( fixture.other.get_attitude() == native.get_attitude() );
        CHECK( fixture.other.get_attitude() == NPCATT_FOLLOW );
    }
}


TEST_CASE( "lua_platform_combat_insult_matches_native_topic_and_attitude",
           "[lua][platform][npc][semantic]" )
{
    effect_fixture fixture;
    npc native;
    if( g != nullptr ) {
        native.bind_world( &g->runtime() );
    }
    native.normalize();
    native.chatbin.first_topic = "TALK_TEST";
    fixture.other.chatbin.first_topic = "TALK_TEST";
    talk_function::insult_combat( native );
    sol::table npcs = fixture.lua.create_table();
    cata::lua_platform::install_npc_domain_services(
    npcs, [&]() {
        return fixture.runtime;
    },
    [&]() {
        return fixture.world;
    }, []() {}, []() {} );
    sol::protected_function provoke = npcs["dialogue"]["provoke_combat"];
    sol::protected_function_result call = provoke( fixture.handle( true ) );
    REQUIRE( call.valid() );
    sol::table result = call;
    REQUIRE( result["ok"].get<bool>() );
    CHECK( fixture.other.chatbin.first_topic == native.chatbin.first_topic );
    CHECK( fixture.other.chatbin.first_topic == "TALK_DONE" );
    CHECK( fixture.other.get_attitude() == native.get_attitude() );
    CHECK( fixture.other.get_attitude() == NPCATT_KILL );
}


TEST_CASE( "lua_platform_stop_following_and_neutral_match_native_state",
           "[lua][platform][npc][semantic]" )
{
    const bool allied = GENERATE( false, true );
    effect_fixture fixture;
    npc native;
    if( g != nullptr ) {
        native.bind_world( &g->runtime() );
    }
    const auto prepare = [allied]( npc & worker ) {
        worker.normalize();
        if( allied ) {
            worker.set_fac( faction_your_followers );
        }
        worker.set_attitude( NPCATT_FOLLOW );
        worker.chatbin.first_topic = "TALK_TEST";
        worker.chatbin.talk_stranger_neutral = "TALK_STRANGER_NEUTRAL";
    };
    prepare( native );
    prepare( fixture.other );
    REQUIRE( fixture.other.is_player_ally() == allied );
    cata::lua_platform::install_npc_api(
    fixture.services, [&]() {
        return fixture.runtime;
    },
    [&]() {
        return fixture.world;
    }, []() {}, []() {}, []() {} );
    for( const std::string operation : {
             "stop_temporary_following", "make_neutral"
         } ) {
        native.identity().name = "Test follower";
        fixture.other.identity().name = "Test follower";
        Messages::clear_messages();
        if( operation == "stop_temporary_following" ) {
            talk_function::stop_following( native );
        } else {
            talk_function::stranger_neutral( native );
        }
        const auto expected_messages = Messages::recent_messages( 10 );
        Messages::clear_messages();
        sol::protected_function run = fixture.services["npcs"][operation];
        sol::protected_function_result call = run( fixture.handle( true ) );
        REQUIRE( call.valid() );
        sol::table result = call;
        REQUIRE( result["ok"].get<bool>() );
        CHECK( Messages::recent_messages( 10 ) == expected_messages );
        CHECK( expected_messages.size() ==
               ( operation == "stop_temporary_following" && allied ? 0 : 1 ) );
        Messages::clear_messages();
        CHECK( fixture.other.get_attitude() == native.get_attitude() );
        CHECK( fixture.other.chatbin.first_topic == native.chatbin.first_topic );
    }
}


TEST_CASE( "lua_platform_confrontation_preserves_native_messages_and_patience",
           "[lua][platform][npc][semantic]" )
{
    effect_fixture fixture;
    npc native;
    if( g != nullptr ) {
        native.bind_world( &g->runtime() );
    }
    native.normalize();
    native.identity().name = fixture.other.identity().name = "Test confrontation";
    native.personality.aggression = fixture.other.personality.aggression = 7;
    native.patience = fixture.other.patience = 99;
    cata::lua_platform::install_npc_api(
    fixture.services, [&]() {
        return fixture.runtime;
    },
    [&]() {
        return fixture.world;
    }, []() {}, []() {}, []() {} );
    const std::vector<std::pair<std::string, void ( * )( npc & )>> operations = {
        { "start_fleeing", talk_function::flee },
        { "start_mugging", talk_function::start_mugging },
        { "warn_player_departure", talk_function::player_leaving }
    };
    for( const auto &operation : operations ) {
        Messages::clear_messages();
        operation.second( native );
        const auto expected_messages = Messages::recent_messages( 10 );
        Messages::clear_messages();
        sol::protected_function run = fixture.services["npcs"][operation.first];
        sol::protected_function_result call = run( fixture.handle( true ) );
        REQUIRE( call.valid() );
        sol::table result = call;
        REQUIRE( result["ok"].get<bool>() );
        CHECK( fixture.other.get_attitude() == native.get_attitude() );
        CHECK( fixture.other.patience == native.patience );
        CHECK( Messages::recent_messages( 10 ) == expected_messages );
        Messages::clear_messages();
    }
    CHECK( fixture.other.patience == 8 );
}

TEST_CASE( "lua_platform_stop_guard_matches_allied_and_independent_state",
           "[lua][platform][npc][semantic]" )
{
    const bool allied = GENERATE( false, true );
    effect_fixture fixture;
    npc native;
    if( g != nullptr ) {
        native.bind_world( &g->runtime() );
    }
    const auto prepare = [allied]( npc & worker ) {
        worker.normalize();
        worker.identity().name = "Test guard";
        if( allied ) {
            worker.set_fac( faction_your_followers );
        }
        worker.set_mission( allied ? NPC_MISSION_GUARD_ALLY : NPC_MISSION_GUARD );
        worker.set_attitude( NPCATT_NULL );
        worker.chatbin.first_topic = "TALK_TEST";
        worker.chatbin.talk_friend = "TALK_FRIEND";
        worker.goal = tripoint_abs_omt( 12, 13, 0 );
        worker.set_guard_pos( tripoint_abs_ms( 14, 15, 0 ) );
        worker.set_committed_goal( "guard_test" );
    };
    prepare( native );
    prepare( fixture.other );
    REQUIRE( fixture.other.is_player_ally() == allied );
    cata::lua_platform::install_npc_api(
    fixture.services, [&]() {
        return fixture.runtime;
    },
    [&]() {
        return fixture.world;
    }, []() {}, []() {}, []() {} );
    Messages::clear_messages();
    talk_function::stop_guard( native );
    const auto expected_messages = Messages::recent_messages( 10 );
    Messages::clear_messages();
    sol::protected_function stop = fixture.services["npcs"]["set_guarding"];
    sol::protected_function_result call = stop( fixture.handle( true ), false );
    REQUIRE( call.valid() );
    sol::table result = call;
    REQUIRE( result["ok"].get<bool>() );
    CHECK( fixture.other.get_attitude() == native.get_attitude() );
    CHECK( fixture.other.get_attitude() == ( allied ? NPCATT_FOLLOW : NPCATT_NULL ) );
    CHECK( fixture.other.mission == native.mission );
    CHECK( fixture.other.get_previous_mission() == native.get_previous_mission() );
    CHECK( fixture.other.chatbin.first_topic == native.chatbin.first_topic );
    CHECK( fixture.other.goal == native.goal );
    CHECK( fixture.other.get_guard_post() == native.get_guard_post() );
    CHECK( fixture.other.get_ai_guard_pos() == native.get_ai_guard_pos() );
    CHECK( fixture.other.get_committed_goal() == native.get_committed_goal() );
    CHECK( Messages::recent_messages( 10 ) == expected_messages );
    CHECK( expected_messages.size() == ( allied ? 1 : 0 ) );
    Messages::clear_messages();
}

TEST_CASE( "lua_platform_gratitude_matches_native_attitude_topic_and_bounds",
           "[lua][platform][npc][semantic]" )
{
    const npc_attitude attitude = GENERATE( NPCATT_NULL, NPCATT_FOLLOW, NPCATT_MUG,
                                            NPCATT_WAIT_FOR_LEAVE, NPCATT_FLEE, NPCATT_KILL,
                                            NPCATT_FLEE_TEMP );
    const int aggression = GENERATE( NPC_PERSONALITY_MIN, 0, NPC_PERSONALITY_MAX );
    const bool friend_topic = GENERATE( false, true );
    effect_fixture fixture;
    npc native;
    if( g != nullptr ) {
        native.bind_world( &g->runtime() );
    }
    const auto prepare = [&]( npc & worker ) {
        worker.normalize();
        worker.set_attitude( attitude );
        worker.personality.aggression = aggression;
        worker.chatbin.talk_friend = "TALK_FRIEND";
        worker.chatbin.talk_stranger_friendly = "TALK_STRANGER_FRIENDLY";
        worker.chatbin.first_topic = friend_topic ? "TALK_FRIEND" : "TALK_TEST";
    };
    prepare( native );
    prepare( fixture.other );
    talk_function::npc_thankful( native );
    cata::lua_platform::install_npc_api(
    fixture.services, [&]() {
        return fixture.runtime;
    },
    [&]() {
        return fixture.world;
    }, []() {}, []() {}, []() {} );
    sol::protected_function run = fixture.services["npcs"]["make_thankful"];
    sol::protected_function_result call = run( fixture.handle( true ) );
    REQUIRE( call.valid() );
    sol::table result = call;
    REQUIRE( result["ok"].get<bool>() );
    CHECK( fixture.other.get_attitude() == native.get_attitude() );
    CHECK( fixture.other.chatbin.first_topic == native.chatbin.first_topic );
    CHECK( fixture.other.personality.aggression == native.personality.aggression );
    CHECK( fixture.other.personality.aggression >= NPC_PERSONALITY_MIN );
}

TEST_CASE( "lua_platform_control_rejection_preserves_identity_and_handles",
           "[lua][platform][npc][semantic]" )
{
    effect_fixture fixture;
    REQUIRE_FALSE( fixture.other.is_player_ally() );
    const character_id avatar_id = fixture.player.getID();
    const character_id npc_id = fixture.other.getID();
    const npc_attitude attitude = fixture.other.get_attitude();
    const faction_id faction = fixture.other.get_fac_id();
    int invalidations = 0;
    cata::lua_platform::install_npc_api(
    fixture.services, [&]() {
        return fixture.runtime;
    },
    [&]() {
        return fixture.world;
    }, []() {}, []() {}, [&]() {
        ++invalidations;
    } );
    sol::protected_function take = fixture.services["npcs"]["take_control"];
    for( const bool wrong_owner : {
             false, true
         } ) {
        const cata::lua_platform::game_handle npc_handle = fixture.handle( true );
        const cata::lua_platform::game_handle owner_handle = fixture.handle( wrong_owner );
        sol::protected_function_result call = take(
                npc_handle, owner_handle );
        REQUIRE( call.valid() );
        sol::table result = call;
        REQUIRE_FALSE( result["ok"].get<bool>() );
        sol::table error = result["error"];
        CHECK( error["code"].get<std::string>() ==
               ( wrong_owner ? "wrong_subtype" : "not_an_ally" ) );
    }
    sol::protected_function menu = fixture.services["npcs"]["open_control_menu"];
    sol::protected_function_result call = menu( fixture.handle( true ) );
    REQUIRE( call.valid() );
    sol::table result = call;
    REQUIRE_FALSE( result["ok"].get<bool>() );
    sol::table error = result["error"];
    CHECK( error["code"].get<std::string>() == "wrong_subtype" );
    CHECK( invalidations == 0 );
    CHECK( fixture.player.getID() == avatar_id );
    CHECK( fixture.other.getID() == npc_id );
    CHECK( fixture.other.get_attitude() == attitude );
    CHECK( fixture.other.get_fac_id() == faction );
}

TEST_CASE( "lua_platform_purchased_pet_matches_native_spawn_and_disposition",
           "[lua][platform][npc][semantic]" )
{
    const std::string species = GENERATE( "mon_chicken", "mon_horse", "mon_cow" );
    clear_map();
    effect_fixture fixture;
    fixture.other.spawn_at_precise( get_map().get_abs( tripoint_bub_ms( 60, 60, 0 ) ) );
    rng_set_engine_seed( 58163 );
    if( species == "mon_chicken" ) {
        talk_function::buy_chicken( fixture.other );
    } else if( species == "mon_horse" ) {
        talk_function::buy_horse( fixture.other );
    } else {
        talk_function::buy_cow( fixture.other );
    }
    std::vector<monster *> native_pets;
    for( monster &entry : g->all_monsters() ) {
        native_pets.push_back( &entry );
    }
    REQUIRE( native_pets.size() == 1 );
    const tripoint_abs_ms expected_position = native_pets.front()->pos_abs();
    const int expected_friendly = native_pets.front()->friendly;
    const time_duration expected_duration = native_pets.front()->get_effect_dur( effect_pet );
    const bool expected_permanent = native_pets.front()->get_effect( effect_pet ).is_permanent();
    dialogue native_dialogue( get_talker_for( fixture.other ),
                              get_talker_for( *native_pets.front() ) );
    if( g != nullptr ) {
        native_dialogue.bind_world( &g->runtime() );
    }
    REQUIRE( native_pets.front()->has_effect( effect_pet ) );
    dialogue_action::remove_effects(
        true, { str_or_var( std::string( "pet" ) ) },
        str_or_var( std::string( "bp_null" ) ) )( native_dialogue );
    CHECK_FALSE( native_pets.front()->has_effect( effect_pet ) );
    g->clear_zombies();
    cata::lua_platform::install_game_world_service_api(
    fixture.services, [&]() {
        return fixture.runtime;
    }, [&]() {
        return fixture.world;
    }, []() {}, []() {}, []() {}, []() {
        return true;
    } );
    cata::lua_platform::install_creature_api(
    fixture.services, [&]() {
        return fixture.runtime;
    }, [&]() {
        return fixture.world;
    }, []() {}, []() {} );
    sol::protected_function spawn = fixture.services["spawns"]["monster"];
    const cata::lua_platform::script_tripoint_coord position =
        cata::lua_platform::script_tripoint_coord::from_native(
            coords::origin::abs, coords::scale::map_square,
            fixture.other.pos_abs().raw() );
    rng_set_engine_seed( 58163 );
    sol::protected_function_result call = spawn(
            cata::lua_platform::script_game_id( "monster", species ), position, 1, false );
    REQUIRE( call.valid() );
    sol::table result = call;
    REQUIRE( result["ok"].get<bool>() );
    sol::table value = result["value"];
    const cata::lua_platform::game_handle handle =
        value["handle"].get<cata::lua_platform::game_handle>();
    sol::protected_function friendly = fixture.services["monsters"]["set_friendly"];
    sol::protected_function_result friend_call = friendly( handle, true );
    REQUIRE( friend_call.valid() );
    sol::table friend_result = friend_call;
    REQUIRE( friend_result["ok"].get<bool>() );
    sol::table options = fixture.lua.create_table();
    options["permanent"] = true;
    sol::protected_function add = fixture.services["effects"]["add"];
    sol::protected_function_result effect_call = add(
                handle, cata::lua_platform::script_game_id( "effect", "pet" ),
                cata::lua_platform::script_time_duration::from_native( 1_turns ), options );
    REQUIRE( effect_call.valid() );
    sol::table effect_result = effect_call;
    REQUIRE( effect_result["ok"].get<bool>() );
    std::optional<cata::lua_platform::game_handle_error> error;
    monster *actual = cata::lua_platform::resolve_exact_monster(
                          handle, fixture.runtime, fixture.world, error );
    REQUIRE( actual != nullptr );
    CHECK( actual->type->id.str() == species );
    CHECK( actual->pos_abs() == expected_position );
    CHECK( actual->friendly == expected_friendly );
    CHECK( actual->get_effect_dur( effect_pet ) == expected_duration );
    CHECK( actual->get_effect( effect_pet ).is_permanent() == expected_permanent );
    // Compare native npc_lose_effect on a beta-Monster above with a fresh,
    // equivalent Platform-spawned Monster; don't remove twice from one target.
    sol::protected_function remove = fixture.services["effects"]["remove"];
    sol::protected_function_result remove_call = remove(
                handle, cata::lua_platform::script_game_id( "effect", "pet" ), sol::lua_nil );
    REQUIRE( remove_call.valid() );
    sol::table remove_result = remove_call;
    REQUIRE( remove_result["ok"].get<bool>() );
    CHECK( remove_result["value"].get<bool>() );
    CHECK_FALSE( actual->has_effect( effect_pet ) );
    g->clear_zombies();
}


#endif // CATA_ENABLE_LUA_PLATFORM
