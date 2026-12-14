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

TEST_CASE( "lua_platform_native_conversation_lifecycle_is_reusable_without_a_menu",
           "[lua][platform][dialogue][ownership]" )
{
    clear_avatar();
    cata::lua_platform::clear_active_runtimes();
    sol::state owner_lua;
    owner_lua.open_libraries( sol::lib::base );
    sol::table ccb = owner_lua.create_table();
    const auto runtime = cata::lua_platform::make_runtime( "dialogue_lifecycle", 303, owner_lua, {}, &g->runtime() );
    const on_out_of_scope cleanup( []() {
        cata::lua_platform::clear_active_runtimes();
    } );
    cata::lua_platform::install_runtime_api( runtime, owner_lua, ccb );
    owner_lua["ccb"] = ccb;
    npc first_speaker;
    first_speaker.bind_world( &g->runtime() );
    first_speaker.normalize();
    ccb::domains::character::setID( first_speaker,  character_id( 87435 ), true );
    npc second_speaker;
    second_speaker.bind_world( &g->runtime() );
    second_speaker.normalize();
    ccb::domains::character::setID( second_speaker,  character_id( 87436 ), true );
    auto provider = std::make_unique<npc>();
    provider->bind_world( &g->runtime() );
    provider->normalize();
    ccb::domains::character::setID( *(provider),  character_id( 87437 ), true );
    bool remove_provider_on_enter = false;
    int entries = 0;
    int later_entries = 0;
    owner_lua.set_function( "native_enter", [&]() {
        ++entries;
        rng( 1, 100 );
        if( remove_provider_on_enter ) {
            provider.reset();
        }
    } );
    owner_lua.set_function( "native_later_enter", [&]() {
        ++later_entries;
    } );
    const auto setup = owner_lua.safe_script( R"(
        ccb.dialogue.register_topic({
            id = "TALK_CCB_NATIVE_LIFECYCLE",
            dynamic_line = "A shared native conversation.",
            speaker_effects = {
                function(context)
                    context:set("entered", (context:get("entered") or 0) + 1)
                    native_enter()
                end,
                function(context) native_later_enter() end
            },
            responses = {
                {
                    text = "Finish this conversation.",
                    topic = "TALK_DONE",
                    on_action = function(context)
                        context:set("chosen", "yes")
                    end
                }
            }
        })
    )", sol::script_pass_on_error );
    REQUIRE( setup.valid() );
    cata::lua_platform::set_active_runtimes( { runtime } );
    cata::lua_platform::runtime_world_ready( true, &g->runtime() );
    dialogue first( get_talker_for( first_speaker ), get_talker_for( *provider ) );
    dialogue second( get_talker_for( second_speaker ), get_talker_for( *provider ) );
    REQUIRE( first.begin_conversation( false, "TALK_CCB_NATIVE_LIFECYCLE", true ) ==
             dialogue_start_result::started );
    REQUIRE( second.begin_conversation( false, "TALK_CCB_NATIVE_LIFECYCLE", true ) ==
             dialogue_start_result::started );
    SECTION( "retirement_in_speaker_effect_stops_remaining_callbacks" ) {
        remove_provider_on_enter = true;
        CHECK_FALSE( first.prepare_topic() );
        CHECK( first.done );
        CHECK_FALSE( first.prepare_topic() );
        CHECK( entries == 1 );
        CHECK( later_entries == 0 );
        CHECK_FALSE( second.prepare_topic() );
    }
    SECTION( "two_players_enter_choose_and_close_independently" ) {
        const auto before = rng_get_engine();
        REQUIRE( first.prepare_topic() );
        CHECK( rng_get_engine() != before );
        CHECK( first.get_value( "entered" ).dbl() == 1 );
        const auto first_revision = first.response_revision();
        const auto after_enter = rng_get_engine();
        REQUIRE( first.prepare_topic() );
        CHECK( first.response_revision() == first_revision );
        CHECK( rng_get_engine() == after_enter );
        CHECK( entries == 1 );
        CHECK( later_entries == 1 );
        REQUIRE( second.prepare_topic() );
        CHECK( second.get_value( "entered" ).dbl() == 1 );
        CHECK( entries == 2 );
        CHECK( later_entries == 2 );
        auto next = first.select_response( 0, first_revision );
        REQUIRE( next );
        CHECK( first.get_value( "chosen" ).str() == "yes" );
        CHECK( second.maybe_get_value( "chosen" ) == nullptr );
        REQUIRE( first.advance_conversation( *next ) );
        first.finish_conversation();
        CHECK_FALSE( first.select_response( 0, first_revision ) );
        next = second.select_response( 0, second.response_revision() );
        REQUIRE( next );
        CHECK( second.get_value( "chosen" ).str() == "yes" );
        REQUIRE( second.advance_conversation( *next ) );
    }
    first.finish_conversation();
    second.finish_conversation();
    CHECK_FALSE( first.prepare_topic() );
    CHECK_FALSE( second.prepare_topic() );
}
TEST_CASE( "lua_platform_declarative_response_action_runs_before_opinion_and_on_select",
           "[lua][platform][dialogue][runtime]" )
{
    cata::lua_platform::clear_active_runtimes();
    sol::state owner_lua;
    owner_lua.open_libraries( sol::lib::base );
    sol::table ccb = owner_lua.create_table();
    const std::shared_ptr<cata::lua_platform::runtime> owner_runtime =
        cata::lua_platform::make_runtime( "dialogue_action_stage", 83, owner_lua, {}, &g->runtime() );
    on_out_of_scope cleanup( []() {
        cata::lua_platform::clear_active_runtimes();
    } );
    cata::lua_platform::install_runtime_api( owner_runtime, owner_lua, ccb );

    npc speaker;
    speaker.bind_world( &g->runtime() );
    speaker.normalize();
    ccb::domains::character::setID( speaker,  character_id( 1222 ), true );
    npc interlocutor;
    interlocutor.bind_world( &g->runtime() );
    interlocutor.normalize();
    ccb::domains::character::setID( interlocutor,  character_id( 1223 ), true );
    interlocutor.opinion_of( speaker.getID() ).anger =
        interlocutor.hostile_anger_level( speaker.getID() ) - 1;
    CHECK_FALSE( interlocutor.turned_hostile( speaker.getID() ) );
    owner_lua.set_function( "native_interlocutor_trust", [&speaker, &interlocutor]() {
        return interlocutor.opinion_of( speaker.getID() ).trust;
    } );
    owner_lua.set_function( "native_interlocutor_hostile", [&speaker, &interlocutor]() {
        return interlocutor.turned_hostile( speaker.getID() );
    } );
    owner_lua.script( R"(
        action_events = {}
        function action_stage_callback(context, trial_success)
            action_events[#action_events + 1] = {
                trial_success = trial_success,
                topic = context:topic(),
                trust = native_interlocutor_trust(),
                hostile = native_interlocutor_hostile(),
                valid = context:valid()
            }
            action_context = context
            return "TALK_ACTION_RETURN_MUST_BE_IGNORED"
        end
        function select_stage_callback(context, trial_success, fallback_topic)
            select_stage_trust = native_interlocutor_trust()
            select_stage_hostile = native_interlocutor_hostile()
            return "TALK_SELECTED_AFTER_ACTION"
        end
        function action_context_is_valid()
            return action_context:valid()
        end
        function error_action_stage_callback(context)
            failing_action_context = context
            error("expected action-stage callback failure")
        end
        function failing_action_context_is_valid()
            return failing_action_context:valid()
        end
    )" );

    sol::table response_one = owner_lua.create_table();
    response_one["text"] = "Run successful action";
    response_one["on_action"] = owner_lua["action_stage_callback"];
    response_one["on_select"] = owner_lua["select_stage_callback"];
    sol::table success_opinion = owner_lua.create_table();
    success_opinion["trust"] = 7;
    success_opinion["anger"] = 2;
    response_one["success_opinion"] = success_opinion;
    sol::table response_two = owner_lua.create_table();
    response_two["text"] = "Run failed action";
    response_two["on_action"] = owner_lua["action_stage_callback"];
    sol::table response_three = owner_lua.create_table();
    response_three["text"] = "Run a failing action callback";
    response_three["on_action"] = owner_lua["error_action_stage_callback"];
    sol::table response_four = owner_lua.create_table();
    response_four["text"] = "Run action before runtime shutdown";
    response_four["on_action"] = owner_lua["action_stage_callback"];
    sol::table responses = owner_lua.create_table();
    responses[1] = response_one;
    responses[2] = response_two;
    responses[3] = response_three;
    responses[4] = response_four;
    sol::table topic = owner_lua.create_table();
    topic["id"] = "TALK_CCB_ACTION_STAGE";
    topic["dynamic_line"] = "Action stage test";
    topic["responses"] = responses;
    const sol::table dialogue_api = ccb["dialogue"];
    const sol::protected_function register_topic = dialogue_api["register_topic"];
    const sol::protected_function_result registered =
        register_topic( topic );
    REQUIRE( registered.valid() );

    cata::lua_platform::set_active_runtimes( { owner_runtime } );
    cata::lua_platform::runtime_world_ready( true, &g->runtime() );
    dialogue conversation(
        std::make_unique<talker_npc>( &speaker ),
        std::make_unique<talker_npc>( &interlocutor ) );
    const cata::lua_platform::game_handle_runtime runtime_identity =
        cata::lua_platform::detail::runtime_handle_identity( owner_runtime );
    const std::size_t world_generation =
        cata::lua_platform::runtime_world_generation();
    cata::lua_platform::dialogue::begin_session(
        conversation, runtime_identity, world_generation );
    conversation.gen_responses( talk_topic( "TALK_CCB_ACTION_STAGE" ) );
    REQUIRE( conversation.responses.size() == 4 );

    talk_response &success_response = conversation.responses[0];
    REQUIRE( success_response.lua_response_id.has_value() );
    CHECK( success_response.success.opinion.trust == 7 );
    CHECK( success_response.success.opinion.anger == 2 );

    talk_response &failure_response = conversation.responses[1];
    CHECK_FALSE( failure_response.lua_response_id.has_value() );
    const talk_topic failure_topic = failure_response.failure.apply( conversation );
    CHECK( failure_topic.id == "TALK_NONE" );

    talk_response &failing_response = conversation.responses[2];
    CHECK_FALSE( failing_response.lua_response_id.has_value() );
    REQUIRE_FALSE( debug_has_error_been_observed() );
    const talk_topic failure_callback_topic = failing_response.failure.apply( conversation );
    CHECK( debug_has_error_been_observed() );
    debug_reset_error_observed();
    CHECK( failure_callback_topic.id == "TALK_NONE" );

    const talk_topic native_success_topic = success_response.success.apply( conversation );
    CHECK( native_success_topic.id == "TALK_DONE" );
    CHECK( interlocutor.opinion_of( speaker.getID() ).trust == 7 );
    CHECK( interlocutor.turned_hostile( speaker.getID() ) );
    const talk_topic selected_topic =
        cata::lua_platform::dialogue::apply_response_callback(
            conversation, *success_response.lua_response_id,
            native_success_topic, true );
    CHECK( selected_topic.id == "TALK_SELECTED_AFTER_ACTION" );
    const talk_topic duplicate_branch_topic = success_response.failure.apply( conversation );
    CHECK( duplicate_branch_topic.id == "TALK_DONE" );

    talk_response &runtime_response = conversation.responses[3];
    CHECK_FALSE( runtime_response.lua_response_id.has_value() );
    cata::lua_platform::clear_active_runtimes();
    const talk_topic after_runtime_shutdown = runtime_response.success.apply( conversation );
    CHECK( after_runtime_shutdown.id == "TALK_DONE" );

    const sol::table action_events = owner_lua["action_events"];
    REQUIRE( action_events.size() == 2 );
    const sol::table failure_event = action_events.get<sol::table>( 1 );
    CHECK_FALSE( failure_event["trial_success"].get<bool>() );
    CHECK( failure_event["topic"].get<std::string>() == "TALK_CCB_ACTION_STAGE" );
    CHECK( failure_event["trust"].get<int>() == 0 );
    CHECK_FALSE( failure_event["hostile"].get<bool>() );
    CHECK( failure_event["valid"].get<bool>() );
    const sol::table success_event = action_events.get<sol::table>( 2 );
    CHECK( success_event["trial_success"].get<bool>() );
    CHECK( success_event["topic"].get<std::string>() == "TALK_CCB_ACTION_STAGE" );
    CHECK( success_event["trust"].get<int>() == 0 );
    CHECK_FALSE( success_event["hostile"].get<bool>() );
    CHECK( success_event["valid"].get<bool>() );
    CHECK( owner_lua["select_stage_trust"].get<int>() == 7 );
    CHECK( owner_lua["select_stage_hostile"].get<bool>() );
    const sol::protected_function context_valid = owner_lua["action_context_is_valid"];
    const sol::protected_function_result stale_context = context_valid();
    REQUIRE( stale_context.valid() );
    CHECK_FALSE( stale_context.get<bool>() );
    const sol::protected_function failing_context_valid =
        owner_lua["failing_action_context_is_valid"];
    const sol::protected_function_result invalidated_failure_context =
        failing_context_valid();
    REQUIRE( invalidated_failure_context.valid() );
    CHECK_FALSE( invalidated_failure_context.get<bool>() );
    cata::lua_platform::dialogue::end_session( conversation );
}

#endif // CATA_ENABLE_LUA_PLATFORM
