#include "domains/character/char_progression_social_ops.h"
#include "domains/character/player_session_state.h"
#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM

#include "domains/systems/debug.h"
#include "domains/character/bodypart.h"
#include "domains/systems/cata_scope_helpers.h"
#include "domains/character/character_id.h"
#include "domains/systems/coordinates.h"
#include "domains/dialogue/dialogue_chatbin.h"
#include "domains/dialogue/dialogue_helpers.h"
#include "legacy_frontends/menus/dialogue_win.h"
#include "domains/character/effect.h"
#include "domains/systems/enums.h"
#include "domains/systems/flexbuffer_json.h"
#include "legacy_frontends/game.h"
#include "domains/systems/input_enums.h"
#include "domains/items/inventory.h"
#include "scripting/lua_platform/lua_platform_bindings_values.h"
#include "scripting/lua_platform/lua_platform_handle.h"
#include "scripting/lua_platform/lua_platform_hooks.h"
#include "scripting/lua_platform/lua_platform_npcs.h"
#include "scripting/lua_platform/lua_platform_runtime.h"
#include "domains/map/map_helpers.h"
#include "domains/creatures/monster.h"
#include "domains/npc/npc.h"
#include "domains/npc/npc_opinion.h"
#include "domains/character/pimpl.h"
#include "domains/map/point.h"
#include "domains/systems/rng.h"
#include "domains/dialogue/talker_character.h"
#include "domains/dialogue/talker_npc.h"
#include "domains/dialogue/talker_topic.h"
#include "domains/systems/units.h"
#include <cstddef>
#include <cstdint>
#include <functional>
#include <initializer_list>
#include <memory>
#include <optional>
#include <set>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "avatar.h"
#include "domains/systems/calendar.h"
#include "cata_catch.h"
#include "domains/computer/computer.h"
#include "domains/dialogue/dialogue.h"
#include "domains/dialogue/dialogue_predicates.h"
#include "domains/npc/faction.h"
#include "item.h"
#include "domains/items/item_location.h"
#include "domains/systems/math_parser_diag_value.h"
#include "domains/systems/json_loader.h"
#include "legacy_frontends/legacy_world_globals.h"
#include "scripting/lua_platform/lua_platform_dialogue.h"
#include "scripting/lua_platform/lua_platform_runtime_internal.h"
#include "scripting/lua_platform/lua_platform_sol.h"
#include "lua_platform_test_support.h"
#include "domains/map/map.h"
#include "domains/missions/mission.h"
#include "domains/creatures/mtype.h"
#include "domains/npc/npctalk.h"
#include "domains/dialogue/talker.h"
#include "talker_avatar.h"
#include "domains/dialogue/talker_furniture.h"
#include "domains/dialogue/talker_item.h"
#include "domains/dialogue/talker_monster.h"
#include "domains/dialogue/talker_vehicle.h"
#include "domains/systems/translation.h"
#include "domains/systems/type_id.h"

static const faction_id faction_tacoma_commune( "tacoma_commune" );
static const mission_type_id mission_TEST_MISSION_GENERIC_REWARD( "TEST_MISSION_GENERIC_REWARD" );
static const mission_type_id mission_TEST_MISSION_GOAL_CONDITION1( "TEST_MISSION_GOAL_CONDITION1" );

TEST_CASE( "lua_platform_dialogue_clear_mission_matches_native_talk_effect",
           "[lua][platform][dialogue][missions][semantic]" )
{
    cata::lua_platform::clear_active_runtimes();
    get_missions().clear_all();
    struct mission_cleanup {
        ~mission_cleanup() {
            get_missions().clear_all();
        }
    } cleanup;

    avatar native_speaker;
    native_speaker.bind_world( &g->runtime() );
    native_speaker.normalize();
    ccb::domains::character::setID( native_speaker,  character_id( 1560 ), true );
    avatar platform_speaker;
    platform_speaker.bind_world( &g->runtime() );
    platform_speaker.normalize();
    ccb::domains::character::setID( platform_speaker,  character_id( 1561 ), true );
    npc native_interlocutor;
    native_interlocutor.bind_world( &g->runtime() );
    native_interlocutor.normalize();
    ccb::domains::character::setID( native_interlocutor,  character_id( 1562 ), true );
    npc platform_interlocutor;
    platform_interlocutor.bind_world( &g->runtime() );
    platform_interlocutor.normalize();
    ccb::domains::character::setID( platform_interlocutor,  character_id( 1563 ), true );
    cata::lua_platform::register_npc_handle_identity( native_interlocutor );
    cata::lua_platform::register_npc_handle_identity( platform_interlocutor );
    on_out_of_scope retire_npc_identities( [&]() {
        cata::lua_platform::retire_npc_handle_identity( native_interlocutor );
        cata::lua_platform::retire_npc_handle_identity( platform_interlocutor );
    } );

    mission *const native_first = get_missions().reserve_new(
                                      mission_TEST_MISSION_GOAL_CONDITION1, native_interlocutor.getID() );
    mission *const native_selected = get_missions().reserve_new(
                                         mission_TEST_MISSION_GOAL_CONDITION1, native_interlocutor.getID() );
    mission *const platform_first = get_missions().reserve_new(
                                        mission_TEST_MISSION_GOAL_CONDITION1, platform_interlocutor.getID() );
    mission *const platform_selected = get_missions().reserve_new(
                                           mission_TEST_MISSION_GOAL_CONDITION1, platform_interlocutor.getID() );
    REQUIRE( native_first != nullptr );
    REQUIRE( native_selected != nullptr );
    REQUIRE( platform_first != nullptr );
    REQUIRE( platform_selected != nullptr );
    native_first->set_assigned_player_id( native_speaker.getID() );
    native_selected->set_assigned_player_id( native_speaker.getID() );
    platform_first->set_assigned_player_id( platform_speaker.getID() );
    platform_selected->set_assigned_player_id( platform_speaker.getID() );
    CHECK_FALSE( native_selected->has_follow_up() );
    CHECK_FALSE( platform_selected->has_follow_up() );
    native_interlocutor.chatbin.missions_assigned = { native_first, native_selected };
    platform_interlocutor.chatbin.missions_assigned = {
        platform_first, platform_selected
    };

    dialogue native_conversation(
        get_talker_for( native_speaker ), get_talker_for( native_interlocutor ) );
    native_conversation.actor( true )->select_mission( native_selected );
    const JsonValue native_effect_json = json_loader::from_string(
            R"({"effect":"clear_mission"})" );
    talk_effect_t native_effect(
        native_effect_json.get_object(), "effect", "dialogue_clear_mission_test" );
    native_effect.apply( native_conversation );

    sol::state owner_lua;
    sol::table ccb = owner_lua.create_table();
    const std::shared_ptr<cata::lua_platform::runtime> owner_runtime =
        cata::lua_platform::make_runtime( "dialogue_clear_mission", 93, owner_lua, {}, &g->runtime() );
    on_out_of_scope runtime_cleanup( []() {
        cata::lua_platform::clear_active_runtimes();
    } );
    cata::lua_platform::install_runtime_api( owner_runtime, owner_lua, ccb );
    owner_lua["ccb"] = ccb;
    owner_lua.script( R"(
        function clear_native_selected_mission(context, trial_success)
            if not trial_success or not context:valid() then return end
            saved_clear_mission_context = context
            context:clear_selected_mission()
        end
        function clear_mission_context_is_valid()
            return saved_clear_mission_context:valid()
        end
        function reuse_clear_mission_context()
            saved_clear_mission_context:clear_selected_mission()
        end
    )" );
    sol::table response = owner_lua.create_table();
    response["text"] = "Clear selected mission";
    response["on_action"] = owner_lua["clear_native_selected_mission"];
    sol::table responses = owner_lua.create_table();
    responses[1] = response;
    sol::table descriptor = owner_lua.create_table();
    descriptor["id"] = "TALK_CCB_CLEAR_MISSION";
    descriptor["dynamic_line"] = "Clear mission semantic test";
    descriptor["responses"] = responses;
    const sol::protected_function_result registration =
        ccb["dialogue"]["register_topic"]( descriptor );
    REQUIRE( registration.valid() );

    cata::lua_platform::set_active_runtimes( { owner_runtime } );
    cata::lua_platform::runtime_world_ready( true, &g->runtime() );
    const cata::lua_platform::game_handle_runtime runtime_identity =
        cata::lua_platform::detail::runtime_handle_identity( owner_runtime );
    const std::size_t world_generation =
        cata::lua_platform::runtime_world_generation();
    dialogue platform_conversation(
        get_talker_for( platform_speaker ), get_talker_for( platform_interlocutor ) );
    platform_conversation.actor( true )->select_mission( platform_selected );
    const cata::lua_platform::dialogue::dialogue_session_ptr session =
        cata::lua_platform::dialogue::begin_session(
            platform_conversation, runtime_identity, world_generation );
    platform_conversation.gen_responses( talk_topic( "TALK_CCB_CLEAR_MISSION" ) );
    REQUIRE( platform_conversation.responses.size() == 1 );

    cata::lua_platform::dialogue::context outside_action(
        owner_lua.lua_state(), platform_conversation, "TALK_CCB_CLEAR_MISSION", true,
        "dialogue context is stale", {}, session, runtime_identity,
        world_generation );
    CHECK_THROWS( outside_action.clear_selected_mission() );
    CHECK( platform_conversation.const_actor( true )->selected_mission() == platform_selected );
    platform_conversation.responses.front().success.apply( platform_conversation );

    CHECK( native_interlocutor.chatbin.missions_assigned ==
           std::vector<mission *>( { native_first } ) );
    CHECK( native_conversation.const_actor( true )->selected_mission() == native_first );
    CHECK( platform_interlocutor.chatbin.missions_assigned ==
           std::vector<mission *>( { platform_first } ) );
    CHECK( platform_conversation.const_actor( true )->selected_mission() == platform_first );
    CHECK( native_interlocutor.chatbin.missions.empty() );
    CHECK( platform_interlocutor.chatbin.missions.empty() );
    const sol::protected_function context_valid =
        owner_lua["clear_mission_context_is_valid"];
    const sol::protected_function_result stale_context = context_valid();
    REQUIRE( stale_context.valid() );
    CHECK_FALSE( stale_context.get<bool>() );
    const sol::protected_function reuse_context =
        owner_lua["reuse_clear_mission_context"];
    CHECK_FALSE( reuse_context().valid() );
    cata::lua_platform::dialogue::end_session( platform_conversation );
}
TEST_CASE( "lua_platform_dialogue_mission_success_matches_native_talk_effect",
           "[lua][platform][dialogue][missions][semantic]" )
{
    cata::lua_platform::clear_active_runtimes();
    avatar &owner = get_avatar();
    ccb::domains::character::reset_all_missions( owner );
    get_missions().clear_all();
    struct mission_success_cleanup {
        avatar &owner;
        ~mission_success_cleanup() {
            cata::lua_platform::clear_active_runtimes();
            ccb::domains::character::reset_all_missions( owner );
            get_missions().clear_all();
        }
    } cleanup{ owner };

    npc native_interlocutor;
    native_interlocutor.bind_world( &g->runtime() );
    native_interlocutor.normalize();
    ccb::domains::character::setID( native_interlocutor,  character_id( 1564 ), true );
    native_interlocutor.set_fac( faction_tacoma_commune );
    native_interlocutor.op_of_u.value = 4;
    native_interlocutor.op_of_u.anger = 2;
    npc platform_interlocutor;
    platform_interlocutor.bind_world( &g->runtime() );
    platform_interlocutor.normalize();
    ccb::domains::character::setID( platform_interlocutor,  character_id( 1565 ), true );
    platform_interlocutor.set_fac( faction_tacoma_commune );
    platform_interlocutor.op_of_u.value = 4;
    platform_interlocutor.op_of_u.anger = 2;
    cata::lua_platform::register_npc_handle_identity( native_interlocutor );
    cata::lua_platform::register_npc_handle_identity( platform_interlocutor );
    on_out_of_scope retire_npc_identities( [&]() {
        cata::lua_platform::retire_npc_handle_identity( native_interlocutor );
        cata::lua_platform::retire_npc_handle_identity( platform_interlocutor );
    } );

    faction *const shared_faction = native_interlocutor.get_faction();
    REQUIRE( shared_faction != nullptr );
    REQUIRE( platform_interlocutor.get_faction() == shared_faction );
    mission *const native_mission = get_missions().reserve_new(
                                        mission_TEST_MISSION_GENERIC_REWARD, native_interlocutor.getID() );
    mission *const platform_mission = get_missions().reserve_new(
                                          mission_TEST_MISSION_GENERIC_REWARD, platform_interlocutor.getID() );
    REQUIRE( native_mission != nullptr );
    REQUIRE( platform_mission != nullptr );
    native_mission->set_assigned_player_id( owner.getID() );
    platform_mission->set_assigned_player_id( owner.getID() );
    ccb::domains::character::on_mission_assignment( owner,  *native_mission );
    ccb::domains::character::on_mission_assignment( owner,  *platform_mission );
    native_interlocutor.chatbin.missions_assigned = { native_mission };
    platform_interlocutor.chatbin.missions_assigned = { platform_mission };

    dialogue native_conversation(
        get_talker_for( owner ), get_talker_for( native_interlocutor ) );
    native_conversation.actor( true )->select_mission( native_mission );
    const JsonValue native_effect_json = json_loader::from_string(
            R"({"effect":"mission_success"})" );
    talk_effect_t native_effect(
        native_effect_json.get_object(), "effect", "dialogue_mission_success_test" );
    const int native_value_before = native_interlocutor.op_of_u.value;
    const int native_anger_before = native_interlocutor.op_of_u.anger;
    const int faction_likes_before = shared_faction->likes_u;
    const int faction_respects_before = shared_faction->respects_u;
    const int faction_trust_before = shared_faction->trusts_u;
    const int faction_power_before = shared_faction->power;
    on_out_of_scope restore_faction( [&]() {
        shared_faction->likes_u = faction_likes_before;
        shared_faction->respects_u = faction_respects_before;
        shared_faction->trusts_u = faction_trust_before;
        shared_faction->power = faction_power_before;
    } );
    native_effect.apply( native_conversation );
    CHECK( native_mission->is_complete( owner.getID() ) );
    const int native_value_delta =
        native_interlocutor.op_of_u.value - native_value_before;
    const int native_anger_delta =
        native_interlocutor.op_of_u.anger - native_anger_before;
    const int native_faction_likes_delta = shared_faction->likes_u - faction_likes_before;
    const int native_faction_respects_delta =
        shared_faction->respects_u - faction_respects_before;
    const int native_faction_trust_delta =
        shared_faction->trusts_u - faction_trust_before;
    const int native_faction_power_delta = shared_faction->power - faction_power_before;
    CHECK( native_value_delta > 0 );
    CHECK( native_anger_delta == -1 );
    CHECK( native_faction_likes_delta > 0 );
    CHECK( native_faction_respects_delta == native_faction_likes_delta );
    CHECK( native_faction_trust_delta == native_faction_likes_delta );
    CHECK( native_faction_power_delta == native_faction_likes_delta );

    sol::state owner_lua;
    sol::table ccb = owner_lua.create_table();
    const std::shared_ptr<cata::lua_platform::runtime> owner_runtime =
        cata::lua_platform::make_runtime( "dialogue_mission_success", 94, owner_lua, {}, &g->runtime() );
    // Retire the runtime while its borrowed Lua state and participants are still alive.
    on_out_of_scope runtime_cleanup( []() {
        cata::lua_platform::clear_active_runtimes();
    } );
    cata::lua_platform::install_runtime_api( owner_runtime, owner_lua, ccb );
    owner_lua["ccb"] = ccb;
    owner_lua.script( R"(
        function succeed_native_selected_mission(context, trial_success)
            if not trial_success or not context:valid() then return end
            saved_mission_success_context = context
            context:succeed_selected_mission()
        end
        function mission_success_context_is_valid()
            return saved_mission_success_context:valid()
        end
        function reuse_mission_success_context()
            saved_mission_success_context:succeed_selected_mission()
        end
    )" );
    sol::table response = owner_lua.create_table();
    response["text"] = "Mission complete";
    response["on_action"] = owner_lua["succeed_native_selected_mission"];
    sol::table responses = owner_lua.create_table();
    responses[1] = response;
    sol::table descriptor = owner_lua.create_table();
    descriptor["id"] = "TALK_CCB_MISSION_SUCCESS";
    descriptor["dynamic_line"] = "Mission success semantic test";
    descriptor["responses"] = responses;
    const sol::protected_function_result registration =
        ccb["dialogue"]["register_topic"]( descriptor );
    REQUIRE( registration.valid() );

    cata::lua_platform::set_active_runtimes( { owner_runtime } );
    cata::lua_platform::runtime_world_ready( true, &g->runtime() );
    const cata::lua_platform::game_handle_runtime runtime_identity =
        cata::lua_platform::detail::runtime_handle_identity( owner_runtime );
    const std::size_t world_generation =
        cata::lua_platform::runtime_world_generation();
    dialogue platform_conversation(
        get_talker_for( owner ), get_talker_for( platform_interlocutor ) );
    platform_conversation.actor( true )->select_mission( platform_mission );
    const cata::lua_platform::dialogue::dialogue_session_ptr session =
        cata::lua_platform::dialogue::begin_session(
            platform_conversation, runtime_identity, world_generation );
    platform_conversation.gen_responses( talk_topic( "TALK_CCB_MISSION_SUCCESS" ) );
    REQUIRE( platform_conversation.responses.size() == 1 );

    const int platform_value_before = platform_interlocutor.op_of_u.value;
    const int platform_anger_before = platform_interlocutor.op_of_u.anger;
    const int platform_likes_before = shared_faction->likes_u;
    const int platform_respects_before = shared_faction->respects_u;
    const int platform_trust_before = shared_faction->trusts_u;
    const int platform_power_before = shared_faction->power;
    cata::lua_platform::dialogue::context outside_action(
        owner_lua.lua_state(), platform_conversation,
        "TALK_CCB_MISSION_SUCCESS", true, "dialogue context is stale", {},
        session, runtime_identity, world_generation );
    CHECK_THROWS( outside_action.succeed_selected_mission() );
    CHECK_FALSE( platform_mission->is_complete( owner.getID() ) );
    CHECK( platform_interlocutor.op_of_u.value == platform_value_before );
    platform_conversation.responses.front().success.apply( platform_conversation );

    CHECK( platform_mission->is_complete( owner.getID() ) );
    CHECK( platform_interlocutor.op_of_u.value - platform_value_before ==
           native_value_delta );
    CHECK( platform_interlocutor.op_of_u.anger - platform_anger_before ==
           native_anger_delta );
    CHECK( shared_faction->likes_u - platform_likes_before ==
           native_faction_likes_delta );
    CHECK( shared_faction->respects_u - platform_respects_before ==
           native_faction_respects_delta );
    CHECK( shared_faction->trusts_u - platform_trust_before ==
           native_faction_trust_delta );
    CHECK( shared_faction->power - platform_power_before ==
           native_faction_power_delta );
    const sol::protected_function context_valid =
        owner_lua["mission_success_context_is_valid"];
    const sol::protected_function_result stale_context = context_valid();
    REQUIRE( stale_context.valid() );
    CHECK_FALSE( stale_context.get<bool>() );
    const sol::protected_function reuse_context =
        owner_lua["reuse_mission_success_context"];
    CHECK_FALSE( reuse_context().valid() );
    cata::lua_platform::dialogue::end_session( platform_conversation );
}
TEST_CASE( "lua_platform_dialogue_mission_failure_sequence_matches_native_talk_effect",
           "[lua][platform][dialogue][missions][semantic]" )
{
    cata::lua_platform::clear_active_runtimes();
    avatar &owner = get_avatar();
    ccb::domains::character::reset_all_missions( owner );
    get_missions().clear_all();
    struct mission_failure_cleanup {
        avatar &owner;
        ~mission_failure_cleanup() {
            cata::lua_platform::clear_active_runtimes();
            ccb::domains::character::reset_all_missions( owner );
            get_missions().clear_all();
        }
    } cleanup{ owner };

    npc native_interlocutor;
    native_interlocutor.bind_world( &g->runtime() );
    native_interlocutor.normalize();
    ccb::domains::character::setID( native_interlocutor,  character_id( 1570 ), true );
    native_interlocutor.op_of_u.trust = 3;
    native_interlocutor.op_of_u.value = 4;
    native_interlocutor.op_of_u.anger = 2;
    native_interlocutor.chatbin.first_topic = "TALK_BEFORE_FAILURE";
    npc platform_interlocutor;
    platform_interlocutor.bind_world( &g->runtime() );
    platform_interlocutor.normalize();
    ccb::domains::character::setID( platform_interlocutor,  character_id( 1571 ), true );
    platform_interlocutor.op_of_u.trust = 3;
    platform_interlocutor.op_of_u.value = 4;
    platform_interlocutor.op_of_u.anger = 2;
    platform_interlocutor.chatbin.first_topic = "TALK_BEFORE_FAILURE";
    cata::lua_platform::register_npc_handle_identity( native_interlocutor );
    cata::lua_platform::register_npc_handle_identity( platform_interlocutor );
    on_out_of_scope retire_npc_identities( [&]() {
        cata::lua_platform::retire_npc_handle_identity( native_interlocutor );
        cata::lua_platform::retire_npc_handle_identity( platform_interlocutor );
    } );

    mission *const native_mission = get_missions().reserve_new(
                                        mission_TEST_MISSION_GENERIC_REWARD, native_interlocutor.getID() );
    mission *const platform_mission = get_missions().reserve_new(
                                          mission_TEST_MISSION_GENERIC_REWARD, platform_interlocutor.getID() );
    REQUIRE( native_mission != nullptr );
    REQUIRE( platform_mission != nullptr );
    native_mission->set_assigned_player_id( owner.getID() );
    platform_mission->set_assigned_player_id( owner.getID() );
    ccb::domains::character::on_mission_assignment( owner,  *native_mission );
    ccb::domains::character::on_mission_assignment( owner,  *platform_mission );
    native_interlocutor.chatbin.missions_assigned = { native_mission };
    platform_interlocutor.chatbin.missions_assigned = { platform_mission };

    dialogue native_conversation(
        get_talker_for( owner ), get_talker_for( native_interlocutor ) );
    native_conversation.actor( true )->select_mission( native_mission );
    const JsonValue native_failure_json = json_loader::from_string(
            R"({"effect":"mission_failure"})" );
    talk_effect_t native_failure(
        native_failure_json.get_object(), "effect", "dialogue_mission_failure_test" );
    native_failure.apply( native_conversation );
    CHECK( native_mission->has_failed() );
    CHECK( native_interlocutor.op_of_u.trust == 2 );
    CHECK( native_interlocutor.op_of_u.value == 3 );
    CHECK( native_interlocutor.op_of_u.anger == 3 );
    CHECK( native_interlocutor.chatbin.missions_assigned ==
           std::vector<mission *>( { native_mission } ) );
    CHECK( native_conversation.const_actor( true )->selected_mission() == native_mission );

    const JsonValue native_clear_json = json_loader::from_string(
                                            R"({"effect":"clear_mission"})" );
    talk_effect_t native_clear(
        native_clear_json.get_object(), "effect", "dialogue_mission_failure_test" );
    native_clear.apply( native_conversation );
    CHECK( native_interlocutor.chatbin.missions_assigned.empty() );
    CHECK( native_conversation.const_actor( true )->selected_mission() == nullptr );
    CHECK( native_interlocutor.chatbin.first_topic == "TALK_BEFORE_FAILURE" );

    const JsonValue native_end_json = json_loader::from_string(
                                          R"({"effect":"end_conversation"})" );
    talk_effect_t native_end(
        native_end_json.get_object(), "effect", "dialogue_mission_failure_test" );
    native_end.apply( native_conversation );
    CHECK( native_interlocutor.chatbin.first_topic == "TALK_DONE" );

    sol::state owner_lua;
    sol::table ccb = owner_lua.create_table();
    const std::shared_ptr<cata::lua_platform::runtime> owner_runtime =
        cata::lua_platform::make_runtime( "dialogue_mission_failure", 95, owner_lua, {}, &g->runtime() );
    // Retire the runtime while its borrowed Lua state and participants are still alive.
    on_out_of_scope runtime_cleanup( []() {
        cata::lua_platform::clear_active_runtimes();
    } );
    cata::lua_platform::install_runtime_api( owner_runtime, owner_lua, ccb );
    owner_lua["ccb"] = ccb;
    owner_lua.script( R"(
        function fail_clear_end_selected_mission(context, trial_success)
            if not trial_success or not context:valid() then return end
            saved_mission_failure_context = context
            context:fail_selected_mission()
            context:clear_selected_mission()
            context:end_interlocutor_conversation()
        end
        function mission_failure_context_is_valid()
            return saved_mission_failure_context:valid()
        end
        function reuse_mission_failure_context()
            saved_mission_failure_context:end_interlocutor_conversation()
        end
    )" );
    sol::table response = owner_lua.create_table();
    response["text"] = "I'm sorry";
    response["topic"] = "TALK_DONE";
    response["on_action"] = owner_lua["fail_clear_end_selected_mission"];
    sol::table responses = owner_lua.create_table();
    responses[1] = response;
    sol::table descriptor = owner_lua.create_table();
    descriptor["id"] = "TALK_CCB_MISSION_FAILURE";
    descriptor["dynamic_line"] = "Mission failure semantic test";
    descriptor["responses"] = responses;
    const sol::protected_function_result registration =
        ccb["dialogue"]["register_topic"]( descriptor );
    REQUIRE( registration.valid() );

    cata::lua_platform::set_active_runtimes( { owner_runtime } );
    cata::lua_platform::runtime_world_ready( true, &g->runtime() );
    const cata::lua_platform::game_handle_runtime runtime_identity =
        cata::lua_platform::detail::runtime_handle_identity( owner_runtime );
    const std::size_t world_generation =
        cata::lua_platform::runtime_world_generation();
    dialogue platform_conversation(
        get_talker_for( owner ), get_talker_for( platform_interlocutor ) );
    platform_conversation.actor( true )->select_mission( platform_mission );
    const cata::lua_platform::dialogue::dialogue_session_ptr session =
        cata::lua_platform::dialogue::begin_session(
            platform_conversation, runtime_identity, world_generation );
    platform_conversation.gen_responses( talk_topic( "TALK_CCB_MISSION_FAILURE" ) );
    REQUIRE( platform_conversation.responses.size() == 1 );
    CHECK( platform_interlocutor.chatbin.first_topic == "TALK_BEFORE_FAILURE" );

    cata::lua_platform::dialogue::context outside_action(
        owner_lua.lua_state(), platform_conversation, "TALK_CCB_MISSION_FAILURE", true,
        "dialogue context is stale", {}, session, runtime_identity,
        world_generation );
    CHECK_THROWS( outside_action.fail_selected_mission() );
    CHECK_FALSE( platform_mission->has_failed() );
    CHECK( platform_conversation.const_actor( true )->selected_mission() == platform_mission );
    platform_conversation.responses.front().success.apply( platform_conversation );

    CHECK( platform_mission->has_failed() );
    CHECK( platform_interlocutor.op_of_u.trust == 2 );
    CHECK( platform_interlocutor.op_of_u.value == 3 );
    CHECK( platform_interlocutor.op_of_u.anger == 3 );
    CHECK( platform_interlocutor.chatbin.missions_assigned.empty() );
    CHECK( platform_conversation.const_actor( true )->selected_mission() == nullptr );
    CHECK( platform_interlocutor.chatbin.first_topic == "TALK_DONE" );
    const sol::protected_function context_valid =
        owner_lua["mission_failure_context_is_valid"];
    const sol::protected_function_result stale_context = context_valid();
    REQUIRE( stale_context.valid() );
    CHECK_FALSE( stale_context.get<bool>() );
    const sol::protected_function reuse_context =
        owner_lua["reuse_mission_failure_context"];
    CHECK_FALSE( reuse_context().valid() );
    cata::lua_platform::dialogue::end_session( platform_conversation );
}

#endif // CATA_ENABLE_LUA_PLATFORM
