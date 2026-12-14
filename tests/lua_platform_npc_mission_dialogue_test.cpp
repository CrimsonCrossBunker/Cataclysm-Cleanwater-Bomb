#include "lua_platform_npc_mission_helpers.h"
#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM
#include "scripting/lua_platform/lua_platform_dialogue.h"

#include <cstddef>
#include <optional>

static const mission_type_id mission_TEST_MISSION_GENERIC_REWARD( "TEST_MISSION_GENERIC_REWARD" );
static const mission_type_id mission_TEST_MISSION_GOAL_CONDITION1( "TEST_MISSION_GOAL_CONDITION1" );
static const npc_template_id npc_template_test_talker( "test_talker" );

TEST_CASE( "lua_platform_npc_mission_dialogue_predicates_and_stale_missions",
           "[lua][platform][missions][npc]" )
{
    lua_npc_mission_test_fixture fx( npc_template_test_talker );
    npc *provider = fx.provider;

    mission *owned_for_dialogue = get_missions().reserve_new(
                                      mission_TEST_MISSION_GOAL_CONDITION1,
                                      provider->getID() );
    REQUIRE( owned_for_dialogue != nullptr );
    owned_for_dialogue->set_assigned_player_id( fx.owner.getID() );
    mission *second_owned_for_dialogue = get_missions().reserve_new(
            mission_TEST_MISSION_GOAL_CONDITION1,
            provider->getID() );
    REQUIRE( second_owned_for_dialogue != nullptr );
    second_owned_for_dialogue->set_assigned_player_id( fx.owner.getID() );
    mission *owned_by_other = get_missions().reserve_new(
                                  mission_TEST_MISSION_GOAL_CONDITION1,
                                  provider->getID() );
    REQUIRE( owned_by_other != nullptr );
    owned_by_other->set_assigned_player_id( fx.wrong_owner.getID() );
    provider->chatbin.missions_assigned = {
        owned_for_dialogue, second_owned_for_dialogue, owned_by_other
    };

    mission *available_for_dialogue = get_missions().reserve_new(
                                          mission_TEST_MISSION_GOAL_CONDITION1, provider->getID() );
    mission *second_available_for_dialogue = get_missions().reserve_new(
            mission_TEST_MISSION_GOAL_CONDITION1, provider->getID() );
    dialogue mission_dialogue(
        get_talker_for( fx.owner ), get_talker_for( *provider ) );
    if( g != nullptr ) {
        mission_dialogue.bind_world( &g->runtime() );
    }
    mission_dialogue.missions_assigned = {
        owned_for_dialogue, second_owned_for_dialogue
    };
    const talk_predicate no_available_mission =
        dialogue_data::available_missions( true, 0, 0 );
    const talk_predicate one_available_mission =
        dialogue_data::available_missions( true, 1, 1 );
    const talk_predicate many_available_missions =
        dialogue_data::available_missions( true, 2, std::nullopt );
    const auto check_available_count = [&]( const std::size_t expected ) {
        const std::size_t native_count =
            mission_dialogue.const_actor( true )->available_missions().size();
        CHECK( native_count == expected );
        CHECK( static_cast<std::size_t>(
                   fx.integer_from( fx.available_count( fx.provider_handle ) ) ) ==
               native_count );
        CHECK( no_available_mission( mission_dialogue ) == ( native_count == 0 ) );
        CHECK( one_available_mission( mission_dialogue ) == ( native_count == 1 ) );
        CHECK( many_available_missions( mission_dialogue ) == ( native_count >= 2 ) );
    };
    provider->chatbin.missions.clear();
    check_available_count( 0 );
    provider->chatbin.missions.push_back( available_for_dialogue );
    check_available_count( 1 );
    provider->chatbin.missions.push_back( second_available_for_dialogue );
    check_available_count( 2 );
    provider->chatbin.missions.clear();

    using dialogue_context = cata::lua_platform::dialogue::context;
    const cata::lua_platform::dialogue::dialogue_session_ptr mission_session =
        cata::lua_platform::dialogue::begin_session(
            mission_dialogue, fx.runtime, fx.active_world );
    REQUIRE( mission_session != nullptr );
    const cata::lua_platform::dialogue::dialogue_session_ptr topic_session =
        cata::lua_platform::dialogue::session_for(
            mission_dialogue, "TALK_MISSION_INQUIRE", fx.runtime, fx.active_world );
    REQUIRE( topic_session == mission_session );
    dialogue_context mission_context(
        nullptr, mission_dialogue, "TALK_MISSION_INQUIRE", false,
        "dialogue context is stale", {}, topic_session, fx.runtime, fx.active_world );
    REQUIRE( mission_context.valid() );
    fx.lua.open_libraries( sol::lib::base );
    sol::table platform_api = fx.lua.create_table();
    cata::lua_platform::detail::install_runtime_dialogue_presentation_api(
        {}, fx.lua, platform_api );
    fx.lua["mission_dialogue_context"] = &mission_context;

    const talk_predicate no_assigned_mission =
        dialogue_data::assigned_missions( 0, 0 );
    const talk_predicate one_assigned_mission =
        dialogue_data::assigned_missions( 1, 1 );
    const talk_predicate many_assigned_missions =
        dialogue_data::assigned_missions( 2, std::nullopt );
    const auto check_assigned_count = [&]( const std::size_t expected ) {
        CHECK( mission_context.assigned_mission_count() == expected );
        const sol::protected_function_result lua_count = fx.lua.safe_script(
                    "return mission_dialogue_context:assigned_mission_count()" );
        REQUIRE( lua_count.valid() );
        CHECK( lua_count.get<std::size_t>() == expected );
        CHECK( no_assigned_mission( mission_dialogue ) == ( expected == 0 ) );
        CHECK( one_assigned_mission( mission_dialogue ) == ( expected == 1 ) );
        CHECK( many_assigned_missions( mission_dialogue ) == ( expected >= 2 ) );
    };
    check_assigned_count( 2 );

    // A live provider query follows chatbin storage. The response callback
    // reads the alpha-filtered vector already captured by this dialogue.
    provider->chatbin.missions_assigned.erase(
        provider->chatbin.missions_assigned.begin() + 1 );
    CHECK( fx.value_from( fx.assigned_for_owner( fx.provider_handle, fx.owner_handle ) )
           ["total"].get<int>() == 1 );
    check_assigned_count( 2 );

    mission_dialogue.missions_assigned.resize( 1 );
    check_assigned_count( 1 );
    mission_dialogue.missions_assigned.clear();
    check_assigned_count( 0 );
    cata::lua_platform::dialogue::end_session( mission_dialogue );
    CHECK_THROWS( mission_context.assigned_mission_count() );
    const sol::protected_function_result stale_lua_count = fx.lua.safe_script(
                "return mission_dialogue_context:assigned_mission_count()", sol::script_pass_on_error );
    CHECK_FALSE( stale_lua_count.valid() );

    provider->chatbin.missions_assigned = {
        owned_for_dialogue, second_owned_for_dialogue, owned_by_other
    };
    provider->chatbin.mission_selected = owned_by_other;
    CHECK( fx.value_from( fx.state( fx.provider_handle ) )["selected"].get<sol::table>()
           ["uid"].get<int>() == owned_by_other->get_id() );
    avatar &current_avatar = get_avatar();
    dialogue selected_mission_dialogue(
        get_talker_for( fx.wrong_owner ), get_talker_for( *provider ) );
    if( g != nullptr ) {
        selected_mission_dialogue.bind_world( &g->runtime() );
    }
    const talk_predicate mission_complete =
        dialogue_data::actor_state( "mission_complete", true );
    const talk_predicate mission_incomplete =
        dialogue_data::actor_state( "mission_incomplete", true );
    const talk_predicate mission_failed =
        dialogue_data::actor_state( "mission_failed", true );
    const auto selected_has_goal_condition = []( const bool is_npc ) -> talk_predicate {
        return [is_npc]( const const_dialogue &d ) {
            const mission *m = d.const_actor( is_npc )->selected_mission();
            return m != nullptr && m->get_type().goal == MGOAL_CONDITION;
        };
    };
    const talk_predicate npc_mission_goal = selected_has_goal_condition( true );
    const auto compare_selected_status = [&]( const char *predicate,
    const talk_predicate &native_condition ) {
        CHECK( native_condition( selected_mission_dialogue ) ==
               fx.boolean_from( fx.selected_condition(
                                    fx.provider_handle, fx.wrong_owner_handle,
                                    predicate ) ) );
    };
    const auto check_selected_conditions = [&]() {
        selected_mission_dialogue.actor( true )->select_mission(
            provider->chatbin.mission_selected );
        compare_selected_status( "complete", mission_complete );
        compare_selected_status( "incomplete", mission_incomplete );
        compare_selected_status( "failed", mission_failed );
        const bool api_goal = fx.boolean_from(
                                  fx.selected_has_goal( fx.provider_handle, "MGOAL_CONDITION" ) );
        CHECK( npc_mission_goal( selected_mission_dialogue ) == api_goal );
    };
    check_selected_conditions();

    // Compare the native status selectors after lifecycle transitions as
    // well as while the beta's selected mission is still reserved.
    const auto make_selected_for_owner = [&]( const mission_type_id & type ) {
        mission *selected = get_missions().reserve_new( type, provider->getID() );
        REQUIRE( selected != nullptr );
        selected->set_assigned_player_id( character_id() );
        if( selected->get_assigned_player_id() == current_avatar.getID() ) {
            selected->set_assigned_player_id( character_id( -2 ) );
        }
        provider->chatbin.missions_assigned.push_back( selected );
        provider->chatbin.mission_selected = selected;
        selected->assign( fx.wrong_owner );
        return selected;
    };
    mission *successful_for_dialogue = make_selected_for_owner(
                                           mission_TEST_MISSION_GOAL_CONDITION1 );
    successful_for_dialogue->wrap_up( fx.wrong_owner );
    check_selected_conditions();
    CHECK( mission_complete( selected_mission_dialogue ) );
    CHECK_FALSE( mission_failed( selected_mission_dialogue ) );
    CHECK( npc_mission_goal( selected_mission_dialogue ) );
    mission *failed_for_dialogue = make_selected_for_owner(
                                       mission_TEST_MISSION_GOAL_CONDITION1 );
    failed_for_dialogue->fail( fx.wrong_owner );
    check_selected_conditions();
    CHECK( mission_failed( selected_mission_dialogue ) );
    CHECK( npc_mission_goal( selected_mission_dialogue ) );

    const talk_predicate alpha_no_available_mission =
        dialogue_data::available_missions( false, 0, 0 );
    const talk_predicate alpha_one_available_mission =
        dialogue_data::available_missions( false, 1, 1 );
    const talk_predicate alpha_many_available_missions =
        dialogue_data::available_missions( false, 2, std::nullopt );
    const talk_predicate alpha_mission_complete =
        dialogue_data::actor_state( "mission_complete", false );
    const talk_predicate alpha_mission_incomplete =
        dialogue_data::actor_state( "mission_incomplete", false );
    const talk_predicate alpha_mission_failed =
        dialogue_data::actor_state( "mission_failed", false );
    const talk_predicate alpha_mission_goal = selected_has_goal_condition( false );

    // Alpha is normally the avatar in TALK. The native avatar talker inherits
    // empty available/selected mission results, even while beta has missions.
    provider->chatbin.missions = { owned_for_dialogue, second_owned_for_dialogue };
    CHECK( alpha_no_available_mission( selected_mission_dialogue ) );
    CHECK_FALSE( alpha_one_available_mission( selected_mission_dialogue ) );
    CHECK_FALSE( alpha_many_available_missions( selected_mission_dialogue ) );
    CHECK_FALSE( alpha_mission_complete( selected_mission_dialogue ) );
    CHECK_FALSE( alpha_mission_incomplete( selected_mission_dialogue ) );
    CHECK_FALSE( alpha_mission_failed( selected_mission_dialogue ) );
    CHECK_FALSE( alpha_mission_goal( selected_mission_dialogue ) );
    provider->chatbin.missions.clear();

    // The same native alpha selectors inspect the selected NPC when that is
    // the actual talker. Typed NPC services preserve this actor-slot choice.
    dialogue npc_alpha_mission_dialogue(
        get_talker_for( *provider ), get_talker_for( fx.wrong_owner ) );
    if( g != nullptr ) {
        npc_alpha_mission_dialogue.bind_world( &g->runtime() );
    }
    npc_alpha_mission_dialogue.actor( false )->select_mission(
        provider->chatbin.mission_selected );
    const auto check_alpha_available_count = [&]( const std::size_t expected ) {
        const std::size_t native_count =
            npc_alpha_mission_dialogue.const_actor( false )->available_missions().size();
        CHECK( native_count == expected );
        CHECK( static_cast<std::size_t>(
                   fx.integer_from( fx.available_count( fx.provider_handle ) ) ) ==
               native_count );
        CHECK( alpha_no_available_mission( npc_alpha_mission_dialogue ) ==
               ( native_count == 0 ) );
        CHECK( alpha_one_available_mission( npc_alpha_mission_dialogue ) ==
               ( native_count == 1 ) );
        CHECK( alpha_many_available_missions( npc_alpha_mission_dialogue ) ==
               ( native_count >= 2 ) );
    };
    provider->chatbin.missions.clear();
    check_alpha_available_count( 0 );
    provider->chatbin.missions.push_back( available_for_dialogue );
    check_alpha_available_count( 1 );
    provider->chatbin.missions.push_back( second_available_for_dialogue );
    check_alpha_available_count( 2 );
    provider->chatbin.missions.clear();

    const auto compare_alpha_selected_status = [&]( const char *predicate,
    const talk_predicate &native_condition ) {
        CHECK( native_condition( npc_alpha_mission_dialogue ) ==
               fx.boolean_from( fx.selected_condition(
                                    fx.provider_handle, fx.wrong_owner_handle,
                                    predicate ) ) );
    };
    compare_alpha_selected_status( "complete", alpha_mission_complete );
    compare_alpha_selected_status( "incomplete", alpha_mission_incomplete );
    compare_alpha_selected_status( "failed", alpha_mission_failed );
    CHECK( alpha_mission_goal( npc_alpha_mission_dialogue ) ==
           fx.boolean_from( fx.selected_has_goal(
                                fx.provider_handle, "MGOAL_CONDITION" ) ) );

    provider->chatbin.mission_selected = nullptr;
    provider->chatbin.missions_assigned.clear();

    mission *retired = get_missions().reserve_new(
                           mission_TEST_MISSION_GOAL_CONDITION1,
                           provider->getID() );
    REQUIRE( retired != nullptr );
    const cata::lua_platform::mission_token retired_token(
        retired->get_id(), retired->identity_generation(), fx.runtime,
        fx.active_world );
    REQUIRE( get_missions().remove_unassigned( retired->get_id() ) );
    CHECK( fx.error_code( fx.select( fx.provider_handle, retired_token ) ) ==
           "missing_mission" );
    provider->chatbin.missions.push_back( retired );
    CHECK( fx.integer_from( fx.available_count( fx.provider_handle ) ) == 0 );
    sol::table stale_available_state = fx.value_from( fx.state( fx.provider_handle ) );
    CHECK( stale_available_state["available"].get<sol::table>()["total"].get<int>() == 0 );
    provider->chatbin.missions.clear();

    provider->chatbin.missions.push_back( nullptr );
    CHECK( fx.integer_from( fx.available_count( fx.provider_handle ) ) == 0 );
    sol::table null_available_state = fx.value_from( fx.state( fx.provider_handle ) );
    CHECK( null_available_state["available"].get<sol::table>()["total"].get<int>() == 0 );
    provider->chatbin.missions.clear();

    provider->chatbin.mission_selected = retired;
    sol::table stale_state = fx.value_from( fx.state( fx.provider_handle ) );
    CHECK_FALSE( stale_state["selected"].valid() );
    CHECK( stale_state["selected_stale"].get<bool>() );
    for( const char *predicate : {
             "complete", "incomplete", "failed"
         } ) {
        CHECK_FALSE( fx.boolean_from( fx.selected_condition(
                                          fx.provider_handle, fx.owner_handle, predicate ) ) );
    }
    CHECK_FALSE( fx.boolean_from( fx.selected_has_goal(
                                      fx.provider_handle, "MGOAL_CONDITION" ) ) );
    CHECK( fx.error_code( fx.selected_has_generic_rewards( fx.provider_handle ) ) ==
           "stale_mission" );
    provider->chatbin.mission_selected = nullptr;

    mission *foreign = get_missions().reserve_new(
                           mission_TEST_MISSION_GENERIC_REWARD,
                           fx.wrong_provider.getID() );
    REQUIRE( foreign != nullptr );
    const cata::lua_platform::mission_token foreign_token(
        foreign->get_id(), foreign->identity_generation(), fx.runtime,
        fx.active_world );
    foreign->fail();
    provider->chatbin.mission_selected = foreign;
    sol::table invalid_state = fx.value_from( fx.state( fx.provider_handle ) );
    CHECK_FALSE( invalid_state["selected"].valid() );
    CHECK( invalid_state["selected_invalid"].get<bool>() );
    CHECK_FALSE( fx.boolean_from( fx.selected_condition(
                                      fx.provider_handle, fx.owner_handle, "complete" ) ) );
    CHECK( fx.boolean_from( fx.selected_condition(
                                fx.provider_handle, fx.owner_handle, "incomplete" ) ) );
    CHECK( fx.boolean_from( fx.selected_condition(
                                fx.provider_handle, fx.owner_handle, "failed" ) ) );
    CHECK( fx.boolean_from( fx.selected_has_goal(
                                fx.provider_handle, "MGOAL_CONDITION" ) ) );
    CHECK( fx.boolean_from( fx.selected_has_generic_rewards( fx.provider_handle ) ) );
    CHECK( capture_debugmsg_during( [&]() {
        fx.compare_selected_generic_rewards();
    } ) == "mission_has_generic_rewards: mission_selected == nullptr" );
    provider->chatbin.missions.push_back( foreign );
    CHECK( fx.error_code( fx.select( fx.provider_handle, foreign_token ) ) ==
           "not_provided_here" );
    sol::table filtered_state = fx.value_from( fx.state( fx.provider_handle ) );
    CHECK( filtered_state["available"].get<sol::table>()["total"].get<int>() == 0 );
    CHECK( filtered_state["available"].get<sol::table>()["returned"].get<int>() == 0 );
    CHECK( fx.integer_from( fx.available_count( fx.provider_handle ) ) == 0 );
    provider->chatbin.missions.clear();
    provider->chatbin.mission_selected = nullptr;
    REQUIRE( get_missions().remove_unassigned( foreign->get_id() ) );

    cata::lua_platform::retire_npc_handle_identity( *provider );
    CHECK( fx.error_code( fx.state( fx.provider_handle ) ) == "stale_identity" );
}

#endif // CATA_ENABLE_LUA_PLATFORM
