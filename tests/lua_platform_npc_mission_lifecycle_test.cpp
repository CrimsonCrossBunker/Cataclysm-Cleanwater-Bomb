#include "lua_platform_npc_mission_helpers.h"
#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM
#include "domains/systems/flexbuffer_json.h"
#include "domains/systems/json.h"
#include "domains/systems/json_loader.h"
#include "domains/npc/npctalk.h"

#include <sstream>

static const mission_type_id mission_TEST_MISSION_GOAL_CONDITION1( "TEST_MISSION_GOAL_CONDITION1" );
static const npc_template_id npc_template_test_talker( "test_talker" );

TEST_CASE( "lua_platform_npc_mission_provider_lifecycle_is_generation_safe",
           "[lua][platform][missions][npc]" )
{
    lua_npc_mission_test_fixture fx( npc_template_test_talker );
    npc *provider = fx.provider;

    CHECK( fx.value_from( fx.npc_snapshot( fx.provider_handle ) )
           ["assigned_missions_value"].get<int>() == 0 );
    sol::table initial_state = fx.value_from( fx.state( fx.provider_handle ) );
    CHECK( initial_state["provider_id"].get<int>() == fx.provider_id.get_value() );
    CHECK( initial_state["available"].get<sol::table>()["returned"].get<int>() == 0 );
    CHECK( initial_state["assigned"].get<sol::table>()["returned"].get<int>() == 0 );
    CHECK( fx.integer_from( fx.available_count( fx.provider_handle ) ) == 0 );
    CHECK_FALSE( fx.boolean_from( fx.has_active_mission( fx.owner_handle, fx.mission_id ) ) );
    for( const char *predicate : {
             "complete", "incomplete", "failed"
         } ) {
        CHECK_FALSE( fx.boolean_from( fx.selected_condition(
                                          fx.provider_handle, fx.owner_handle, predicate ) ) );
    }
    CHECK_FALSE( fx.boolean_from( fx.selected_has_goal(
                                      fx.provider_handle, "MGOAL_CONDITION" ) ) );
    CHECK_FALSE( fx.boolean_from( fx.selected_has_goal(
                                      fx.provider_handle, "NOT_A_MISSION_GOAL" ) ) );
    CHECK( fx.boolean_from( fx.selected_has_generic_rewards( fx.provider_handle ) ) );
    CHECK( fx.error_code( fx.selected_condition(
                              fx.provider_handle, fx.owner_handle, "unknown" ) ) ==
           "invalid_predicate" );
    sol::table initial_owner_missions = fx.value_from(
                                            fx.assigned_for_owner( fx.provider_handle, fx.owner_handle ) );
    CHECK( initial_owner_missions["total"].get<int>() == 0 );

    sol::table offer_value = fx.value_from( fx.offer( fx.provider_handle, fx.mission_id ) );
    const cata::lua_platform::mission_token offered_token =
        offer_value["mission"].get<sol::table>()["token"].get<cata::lua_platform::mission_token>();
    CHECK( provider->chatbin.missions.size() == 1 );
    CHECK( fx.integer_from( fx.available_count( fx.provider_handle ) ) == 1 );

    fx.active_runtime = fx.other_runtime;
    CHECK( fx.error_code( fx.select( fx.provider_handle, offered_token ) ) == "stale_runtime" );
    fx.active_runtime = fx.runtime;
    fx.active_world = 25;
    CHECK( fx.error_code( fx.select( fx.provider_handle, offered_token ) ) == "stale_world" );
    fx.active_world = 24;
    CHECK( fx.error_code( fx.select( fx.wrong_provider_handle, offered_token ) ) ==
           "not_provided_here" );
    CHECK( provider->chatbin.mission_selected == nullptr );

    fx.value_from( fx.select( fx.provider_handle, offered_token ) );
    CHECK( provider->chatbin.mission_selected != nullptr );
    CHECK( provider->chatbin.mission_selected->in_progress() == false );
    CHECK( fx.boolean_from( fx.selected_has_goal( fx.provider_handle, "MGOAL_CONDITION" ) ) );
    CHECK_FALSE( fx.boolean_from( fx.selected_has_goal( fx.provider_handle, "MGOAL_ASSASSINATE" ) ) );
    CHECK( fx.error_code( fx.selected_has_goal( fx.provider_handle, "NOT_A_MISSION_GOAL" ) ) ==
           "invalid_mission_goal" );
    CHECK( fx.boolean_from( fx.selected_has_generic_rewards( fx.provider_handle ) ) );
    // Native mission_has_generic_rewards reads beta's current selected
    // mission; compare the live mission result against the typed query.
    fx.compare_selected_generic_rewards();
    CHECK( fx.error_code( fx.add_assigned(
                              fx.provider_handle, fx.stale_owner_handle, fx.mission_id ) ) ==
           "stale_runtime" );
    CHECK( fx.error_code( fx.selected_condition(
                              fx.provider_handle, fx.stale_owner_handle, "failed" ) ) ==
           "stale_runtime" );
    CHECK( provider->chatbin.missions.size() == 1 );
    CHECK( provider->chatbin.missions_assigned.empty() );

    fx.value_from( fx.assign_selected( fx.provider_handle, fx.owner_handle ) );
    CHECK( provider->chatbin.missions.empty() );
    CHECK( provider->chatbin.missions_assigned.size() == 1 );
    CHECK( fx.integer_from( fx.available_count( fx.provider_handle ) ) == 0 );
    CHECK( fx.owner.get_active_missions().size() == 1 );
    CHECK( fx.boolean_from( fx.has_active_mission( fx.owner_handle, fx.mission_id ) ) );
    sol::table one_owner_assignment = fx.value_from(
                                          fx.assigned_for_owner( fx.provider_handle, fx.owner_handle ) );
    CHECK( one_owner_assignment["total"].get<int>() == 1 );
    CHECK( fx.value_from( fx.npc_snapshot( fx.provider_handle ) )
           ["assigned_missions_value"].get<int>() == 125 );
    const int opinion_before_rejection = provider->op_of_u.value;
    CHECK( fx.error_code( fx.succeed_selected(
                              fx.provider_handle, fx.wrong_owner_handle, true ) ) ==
           "wrong_assignee" );
    CHECK( provider->op_of_u.value == opinion_before_rejection );
    CHECK( fx.error_code( fx.assign_selected( fx.provider_handle, fx.owner_handle ) ) ==
           "not_available" );
    CHECK( provider->chatbin.missions_assigned.size() == 1 );

    const int opinion_value_before_goal_rejection = provider->op_of_u.value;
    CHECK( fx.error_code( fx.succeed_selected(
                              fx.provider_handle, fx.owner_handle, false ) ) ==
           "goal_incomplete" );
    CHECK( provider->op_of_u.value == opinion_value_before_goal_rejection );
    CHECK( provider->chatbin.mission_selected->in_progress() );
    CHECK( fx.error_code( fx.clear_selected( fx.provider_handle, fx.owner_handle ) ) ==
           "not_finished" );
    CHECK( provider->chatbin.missions_assigned.size() == 1 );
    CHECK( fx.owner.get_active_missions().size() == 1 );
    sol::table active_selected_state = fx.value_from( fx.state( fx.provider_handle ) );
    CHECK( active_selected_state["selected"].get<sol::table>()["status"].get<std::string>() ==
           "active" );
    CHECK_FALSE( fx.boolean_from( fx.selected_condition(
                                      fx.provider_handle, fx.owner_handle, "complete" ) ) );
    CHECK( fx.boolean_from( fx.selected_condition(
                                fx.provider_handle, fx.owner_handle, "incomplete" ) ) );
    CHECK_FALSE( fx.boolean_from( fx.selected_condition(
                                      fx.provider_handle, fx.owner_handle, "failed" ) ) );

    sol::table success_value = fx.value_from(
                                   fx.succeed_selected( fx.provider_handle, fx.owner_handle, true ) );
    CHECK( success_value["action"].get<std::string>() == "success" );
    CHECK_FALSE( provider->chatbin.mission_selected->in_progress() );
    sol::table successful_selected_state = fx.value_from( fx.state( fx.provider_handle ) );
    CHECK( successful_selected_state["selected"].get<sol::table>()["status"].get<std::string>() ==
           "success" );
    CHECK( fx.boolean_from( fx.selected_condition(
                                fx.provider_handle, fx.owner_handle, "complete" ) ) );
    CHECK_FALSE( fx.boolean_from( fx.selected_condition(
                                      fx.provider_handle, fx.owner_handle, "incomplete" ) ) );
    CHECK_FALSE( fx.boolean_from( fx.selected_condition(
                                      fx.provider_handle, fx.owner_handle, "failed" ) ) );
    CHECK( fx.value_from( fx.npc_snapshot( fx.provider_handle ) )
           ["assigned_missions_value"].get<int>() == 125 );
    CHECK( fx.error_code( fx.succeed_selected(
                              fx.provider_handle, fx.owner_handle, true ) ) == "not_active" );

    const int owed_before_reward = provider->op_of_u.owed;
    sol::table reward_value = fx.value_from(
                                  fx.claim_selected_reward( fx.provider_handle, fx.owner_handle ) );
    CHECK( reward_value["action"].get<std::string>() == "reward" );
    CHECK( reward_value["owed_delta"].get<int>() == 125 );
    CHECK( provider->op_of_u.owed == owed_before_reward + 125 );
    CHECK( provider->chatbin.mission_selected->generic_reward_claimed() );
    CHECK( reward_value["after"].get<sol::table>()
           ["selected"].get<sol::table>()["generic_reward_claimed"].get<bool>() );
    const int owed_after_reward = provider->op_of_u.owed;
    CHECK( fx.error_code( fx.claim_selected_reward(
                              fx.provider_handle, fx.owner_handle ) ) == "already_claimed" );
    CHECK( provider->op_of_u.owed == owed_after_reward );

    std::ostringstream saved_mission;
    JsonOut mission_json( saved_mission );
    provider->chatbin.mission_selected->serialize( mission_json );
    JsonObject saved_mission_object = json_loader::from_string( saved_mission.str() );
    mission loaded_mission;
    loaded_mission.deserialize( saved_mission_object );
    REQUIRE( loaded_mission.generic_reward_claimed() );
    ccb::domains::character::reset_all_missions( fx.owner );
    provider->chatbin.missions.clear();
    provider->chatbin.missions_assigned.clear();
    provider->chatbin.mission_selected = nullptr;
    get_missions().clear_all();
    get_missions().add_existing( loaded_mission );
    mission *reloaded_mission = get_missions().find( loaded_mission.get_id(), true );
    REQUIRE( reloaded_mission != nullptr );
    provider->chatbin.missions_assigned.push_back( reloaded_mission );
    provider->chatbin.mission_selected = reloaded_mission;
    CHECK( fx.error_code( fx.claim_selected_reward(
                              fx.provider_handle, fx.owner_handle ) ) == "already_claimed" );
    CHECK( provider->op_of_u.owed == owed_after_reward );
    fx.value_from( fx.clear_selected( fx.provider_handle, fx.owner_handle ) );
    CHECK( fx.value_from( fx.npc_snapshot( fx.provider_handle ) )
           ["assigned_missions_value"].get<int>() == 0 );
    CHECK( provider->chatbin.missions_assigned.empty() );
    CHECK( provider->chatbin.mission_selected == nullptr );

    sol::table no_generic_value = fx.value_from(
                                      fx.add_assigned(
                                          fx.provider_handle, fx.owner_handle,
                                          fx.no_generic_mission_id ) );
    const cata::lua_platform::mission_token no_generic_token =
        no_generic_value["mission"].get<sol::table>()
        ["token"].get<cata::lua_platform::mission_token>();
    fx.value_from( fx.select( fx.provider_handle, no_generic_token ) );
    CHECK_FALSE( fx.boolean_from( fx.selected_has_generic_rewards( fx.provider_handle ) ) );
    fx.compare_selected_generic_rewards();
    fx.value_from( fx.succeed_selected( fx.provider_handle, fx.owner_handle, true ) );
    const int owed_before_no_generic = provider->op_of_u.owed;
    CHECK( fx.error_code( fx.claim_selected_reward(
                              fx.provider_handle, fx.owner_handle ) ) == "no_generic_reward" );
    CHECK( provider->op_of_u.owed == owed_before_no_generic );
    CHECK_FALSE( provider->chatbin.mission_selected->generic_reward_claimed() );
    fx.value_from( fx.clear_selected( fx.provider_handle, fx.owner_handle ) );

    sol::table add_value = fx.value_from(
                               fx.add_assigned(
                                   fx.provider_handle, fx.owner_handle, fx.mission_id ) );
    const cata::lua_platform::mission_token added_token =
        add_value["mission"].get<sol::table>()
        ["token"].get<cata::lua_platform::mission_token>();
    CHECK( provider->chatbin.missions.empty() );
    CHECK( provider->chatbin.missions_assigned.size() == 1 );
    fx.value_from( fx.select( fx.provider_handle, added_token ) );
    sol::table failure_value = fx.value_from(
                                   fx.fail_selected( fx.provider_handle, fx.owner_handle ) );
    CHECK( failure_value["action"].get<std::string>() == "failure" );
    CHECK( fx.error_code( fx.fail_selected(
                              fx.provider_handle, fx.owner_handle ) ) == "not_active" );
    CHECK( provider->chatbin.missions_assigned.size() == 1 );
    sol::table failed_selected_state = fx.value_from( fx.state( fx.provider_handle ) );
    CHECK( failed_selected_state["selected"].get<sol::table>()["status"].get<std::string>() ==
           "failure" );
    CHECK_FALSE( fx.boolean_from( fx.selected_condition(
                                      fx.provider_handle, fx.owner_handle, "complete" ) ) );
    CHECK( fx.boolean_from( fx.selected_condition(
                                fx.provider_handle, fx.owner_handle, "incomplete" ) ) );
    CHECK( fx.boolean_from( fx.selected_condition(
                                fx.provider_handle, fx.owner_handle, "failed" ) ) );
    fx.value_from( fx.clear_selected( fx.provider_handle, fx.owner_handle ) );
    CHECK( provider->chatbin.missions_assigned.empty() );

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
    CHECK( fx.value_from( fx.state( fx.provider_handle ) )["assigned"].get<sol::table>()
           ["total"].get<int>() == 3 );
    sol::table filtered_owner_missions = fx.value_from(
                                             fx.assigned_for_owner( fx.provider_handle, fx.owner_handle ) );
    CHECK( filtered_owner_missions["total"].get<int>() == 2 );
    CHECK( filtered_owner_missions["items"].get<sol::table>()[1].get<sol::table>()
           ["uid"].get<int>() == owned_for_dialogue->get_id() );
    CHECK( fx.value_from( fx.assigned_for_owner(
                              fx.provider_handle, fx.wrong_owner_handle ) )
           ["total"].get<int>() == 1 );
}

#endif // CATA_ENABLE_LUA_PLATFORM
