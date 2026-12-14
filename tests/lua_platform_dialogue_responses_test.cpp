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
#include "domains/dialogue/talk_topic.h"

static const itype_id itype_test_rock( "test_rock" );
static const trait_id trait_SPIRITUAL( "SPIRITUAL" );

namespace
{
class platform_item_offer_test_talker : public talker_npc
{
    public:
        platform_item_offer_test_talker( npc *const subject,
                                         std::vector<std::string> results ) :
            talker_character_const( subject ), talker_npc_const( subject ),
            talker_character( subject ), talker_npc( subject ), subject_( subject ),
            results_( std::move( results ) ) {}

        std::string give_item_to( const bool use_item ) override {
            use_item_calls.push_back( use_item );
            trust_before_call.push_back( subject_->op_of_u.trust );
            return results_.at( use_item_calls.size() - 1 );
        }

        std::vector<bool> use_item_calls;
        std::vector<int> trust_before_call;

    private:
        npc *subject_;
        std::vector<std::string> results_;
};
} // namespace

TEST_CASE( "lua_platform_dialogue_item_offer_delegates_native_reason_and_order",
           "[lua][platform][dialogue][npc]" )
{
    // Native f_npc_gets_item assigns the exact beta give_item_to result.  Inject
    // that virtual result here so acceptance, refusal, and cancellation are
    // deterministic without opening the real titled item menu.
    cata::lua_platform::clear_active_runtimes();
    sol::state owner_lua;
    sol::table ccb = owner_lua.create_table();
    const std::shared_ptr<cata::lua_platform::runtime> owner_runtime =
        cata::lua_platform::make_runtime( "dialogue_item_offer", 91, owner_lua, {}, &g->runtime() );
    // Retire the runtime while its borrowed Lua state and participants are still alive.
    on_out_of_scope runtime_cleanup( []() {
        cata::lua_platform::clear_active_runtimes();
    } );
    cata::lua_platform::install_runtime_api( owner_runtime, owner_lua, ccb );
    owner_lua.script( R"(
        item_offer_events = {}
        function item_offer_action(context, trial_success)
            local call = #item_offer_events + 1
            local use_item = call == 2
            local result = context:offer_item_to_interlocutor(use_item)
            item_offer_events[call] = {
                use_item = use_item,
                result = result,
                reason = context:reason(),
                trial_success = trial_success
            }
        end
    )" );

    sol::table responses = owner_lua.create_table();
    for( int index = 1; index <= 3; ++index ) {
        sol::table response = owner_lua.create_table();
        response["text"] = "Offer item outcome " + std::to_string( index );
        response["on_action"] = owner_lua["item_offer_action"];
        responses[index] = response;
    }
    sol::table descriptor = owner_lua.create_table();
    descriptor["id"] = "TALK_CCB_ITEM_OFFER_TEST";
    descriptor["dynamic_line"] = "Item offer contract test";
    descriptor["responses"] = responses;
    const sol::table dialogue_api = ccb["dialogue"];
    const sol::protected_function register_topic = dialogue_api["register_topic"];
    const sol::protected_function_result registered =
        register_topic( descriptor );
    REQUIRE( registered.valid() );

    npc speaker;
    speaker.bind_world( &g->runtime() );
    speaker.normalize();
    ccb::domains::character::setID( speaker,  character_id( 1331 ), true );
    npc interlocutor;
    interlocutor.bind_world( &g->runtime() );
    interlocutor.normalize();
    ccb::domains::character::setID( interlocutor,  character_id( 1332 ), true );
    auto injected_interlocutor = std::make_unique<platform_item_offer_test_talker>(
                                     &interlocutor,
                                     std::vector<std::string> { "accepted", "refused", "cancelled" } );
    platform_item_offer_test_talker *const injected_interlocutor_ptr =
        injected_interlocutor.get();

    cata::lua_platform::set_active_runtimes( { owner_runtime } );
    cata::lua_platform::runtime_world_ready( true, &g->runtime() );
    dialogue conversation( std::make_unique<talker_npc>( &speaker ),
                           std::move( injected_interlocutor ) );
    const cata::lua_platform::game_handle_runtime runtime_identity =
        cata::lua_platform::detail::runtime_handle_identity( owner_runtime );
    const std::size_t world_generation =
        cata::lua_platform::runtime_world_generation();
    const cata::lua_platform::dialogue::dialogue_session_ptr session =
        cata::lua_platform::dialogue::begin_session(
            conversation, runtime_identity, world_generation );
    conversation.gen_responses( talk_topic( "TALK_CCB_ITEM_OFFER_TEST" ) );
    REQUIRE( conversation.responses.size() == 3 );

    const std::vector<std::string> expected_reasons = {
        "accepted", "refused", "cancelled"
    };
    for( std::size_t index = 0; index < conversation.responses.size(); ++index ) {
        talk_response &response = conversation.responses[index];
        response.success.opinion.trust = 1;
        const int trust_before_action = interlocutor.op_of_u.trust;
        response.success.apply( conversation );
        REQUIRE( injected_interlocutor_ptr->trust_before_call.size() >=
                 index + 1 );
        CHECK( injected_interlocutor_ptr->trust_before_call[index] ==
               trust_before_action );
        CHECK( conversation.reason == expected_reasons[index] );
    }

    REQUIRE( injected_interlocutor_ptr->use_item_calls.size() == 3 );
    CHECK_FALSE( injected_interlocutor_ptr->use_item_calls[0] );
    CHECK( injected_interlocutor_ptr->use_item_calls[1] );
    CHECK_FALSE( injected_interlocutor_ptr->use_item_calls[2] );
    const sol::table action_events = owner_lua["item_offer_events"];
    REQUIRE( action_events.size() == expected_reasons.size() );
    for( std::size_t index = 0; index < expected_reasons.size(); ++index ) {
        const sol::table event = action_events.get<sol::table>( index + 1 );
        CHECK( event["result"].get<std::string>() == expected_reasons[index] );
        CHECK( event["reason"].get<std::string>() == expected_reasons[index] );
        CHECK( event["trial_success"].get<bool>() );
    }

    using dialogue_context = cata::lua_platform::dialogue::context;
    dialogue_context outside_action(
        owner_lua.lua_state(), conversation, "TALK_CCB_ITEM_OFFER_TEST", true,
        "dialogue context is stale", {}, session, runtime_identity,
        world_generation );
    CHECK_THROWS( outside_action.offer_item_to_interlocutor( false ) );
    CHECK( injected_interlocutor_ptr->use_item_calls.size() == 3 );

    dialogue non_npc_beta( std::make_unique<talker_topic>(),
                           std::make_unique<talker_topic>() );
    cata::lua_platform::dialogue::dialogue_session_ptr non_npc_session =
        cata::lua_platform::dialogue::begin_session(
            non_npc_beta, runtime_identity, world_generation );
    non_npc_session = cata::lua_platform::dialogue::session_for(
                          non_npc_beta, "TALK_CCB_ITEM_OFFER_TEST", runtime_identity,
                          world_generation );
    dialogue_context non_npc_context(
        owner_lua.lua_state(), non_npc_beta, "TALK_CCB_ITEM_OFFER_TEST", true,
        "dialogue context is stale", {}, non_npc_session, runtime_identity,
        world_generation, true );
    const std::string native_base_reason =
        non_npc_beta.actor( true )->give_item_to( false );
    CHECK( non_npc_context.offer_item_to_interlocutor( false ) == native_base_reason );
    CHECK( non_npc_beta.reason == native_base_reason );

    dialogue missing_beta( std::make_unique<talker_topic>(), nullptr );
    cata::lua_platform::dialogue::dialogue_session_ptr missing_beta_session =
        cata::lua_platform::dialogue::begin_session(
            missing_beta, runtime_identity, world_generation );
    missing_beta_session = cata::lua_platform::dialogue::session_for(
                               missing_beta, "TALK_CCB_ITEM_OFFER_TEST", runtime_identity,
                               world_generation );
    dialogue_context missing_beta_context(
        owner_lua.lua_state(), missing_beta, "TALK_CCB_ITEM_OFFER_TEST", true,
        "dialogue context is stale", {}, missing_beta_session, runtime_identity,
        world_generation, true );
    CHECK_THROWS( missing_beta_context.offer_item_to_interlocutor( false ) );
    cata::lua_platform::dialogue::end_session( non_npc_beta );
    cata::lua_platform::dialogue::end_session( missing_beta );
    cata::lua_platform::dialogue::end_session( conversation );
}
TEST_CASE( "lua_platform_dialogue_debug_shows_failed_switch_responses_like_native",
           "[lua][platform][dialogue][runtime][semantic]" )
{
    cata::lua_platform::clear_active_runtimes();

    avatar speaker;
    speaker.bind_world( &g->runtime() );
    speaker.normalize();
    ccb::domains::character::setID( speaker,  character_id( 1570 ), true );
    REQUIRE_FALSE( speaker.has_trait( trait_SPIRITUAL ) );
    speaker.i_add( item( itype_test_rock, calendar::turn ) );
    REQUIRE( speaker.has_amount( itype_test_rock, 1 ) );
    npc interlocutor;
    interlocutor.bind_world( &g->runtime() );
    interlocutor.normalize();
    ccb::domains::character::setID( interlocutor,  character_id( 1571 ), true );

    const JsonValue false_switch_json = json_loader::from_string(
                                            R"({
              "text": "False switch",
              "switch": true
            })" );
    const JsonValue default_switch_json = json_loader::from_string(
            R"({
              "text": "Fallback",
              "switch": true,
              "default": true
            })" );
    const JsonValue repeat_json = json_loader::from_string(
                                      R"({
              "for_item": "test_rock",
              "response": { "text": "Repeat item", "switch": true }
            })" );
    const JsonValue false_repeat_json = json_loader::from_string(
                                            R"({
              "for_item": "test_rock",
              "response": {
                "text": "Hidden repeat",
                "show_always": true,
                "failure_explanation": "Unavailable"
              }
            })" );
    json_talk_response native_false_switch(
        false_switch_json.get_object(), "dialogue_debug_condition_test" );
    json_talk_response native_default_switch(
        default_switch_json.get_object(), "dialogue_debug_condition_test" );
    json_talk_repeat_response native_repeat(
        repeat_json.get_object(), "dialogue_debug_condition_test" );
    json_talk_repeat_response native_false_repeat(
        false_repeat_json.get_object(), "dialogue_debug_condition_test" );
    talk_response_rules spiritual_only_rule;
    spiritual_only_rule.condition = dialogue_data::has_trait(
        str_or_var( std::string( "SPIRITUAL" ) ), false );
    native_false_switch.set_rules( spiritual_only_rule );
    native_false_repeat.response.set_rules( spiritual_only_rule );
    const auto generate_native = [&]( dialogue & conversation, bool & switch_done ) {
        switch_done = false;
        std::vector<bool> switch_claims;
        for( json_talk_response *const response : {
                 &native_false_switch, &native_default_switch
             } ) {
            const bool claims_switch = response->gen_responses( conversation, switch_done );
            switch_claims.push_back( claims_switch );
            if( claims_switch ) {
                switch_done = true;
            }
        }
        return switch_claims;
    };

    dialogue native_normal(
        get_talker_for( speaker ), get_talker_for( interlocutor ) );
    bool native_normal_switch_done = false;
    const std::vector<bool> native_normal_claims = generate_native(
                native_normal, native_normal_switch_done );
    REQUIRE( native_normal_claims.size() == 2 );
    CHECK_FALSE( native_normal_claims[0] );
    CHECK_FALSE( native_normal_claims[1] );
    CHECK_FALSE( native_normal_switch_done );
    CHECK( native_repeat.response.gen_repeat_response(
               native_normal, itype_test_rock, native_normal_switch_done ) );
    CHECK_FALSE( native_false_repeat.response.gen_repeat_response(
                     native_normal, itype_test_rock, native_normal_switch_done ) );
    REQUIRE( native_normal.responses.size() == 2 );
    CHECK( native_normal.responses[0].truetext.translated() == "Repeat item" );
    CHECK( native_normal.responses[1].truetext.translated() == "Fallback" );

    dialogue native_debug(
        get_talker_for( speaker ), get_talker_for( interlocutor ) );
    native_debug.debug_ignore_conditionals = true;
    bool native_debug_switch_done = false;
    const std::vector<bool> native_debug_claims = generate_native(
                native_debug, native_debug_switch_done );
    REQUIRE( native_debug_claims.size() == 2 );
    CHECK( native_debug_switch_done );
    CHECK_FALSE( native_repeat.response.gen_repeat_response(
                     native_debug, itype_test_rock, native_debug_switch_done ) );
    CHECK_FALSE( native_false_repeat.response.gen_repeat_response(
                     native_debug, itype_test_rock, native_debug_switch_done ) );
    REQUIRE( native_debug.responses.size() == 2 );
    CHECK( native_debug.responses[0].truetext.translated() == "False switch" );
    CHECK( native_debug.responses[1].truetext.translated() == "Fallback" );
    CHECK( native_debug.responses[0].ignore_conditionals );
    CHECK_FALSE( native_debug.responses[1].ignore_conditionals );
    CHECK( native_debug_claims[0] );
    CHECK_FALSE( native_debug_claims[1] );

    sol::state owner_lua;
    sol::table ccb = owner_lua.create_table();
    const std::shared_ptr<cata::lua_platform::runtime> owner_runtime =
        cata::lua_platform::make_runtime( "dialogue_debug_conditions", 96, owner_lua, {}, &g->runtime() );
    // Retire the runtime while its borrowed Lua state and participants are still alive.
    on_out_of_scope runtime_cleanup( []() {
        cata::lua_platform::clear_active_runtimes();
    } );
    cata::lua_platform::install_runtime_api( owner_runtime, owner_lua, ccb );
    owner_lua["ccb"] = ccb;
    sol::table false_switch = owner_lua.create_table();
    false_switch["text"] = "False switch";
    false_switch["condition"] = false;
    false_switch["switch"] = true;
    sol::table default_switch = owner_lua.create_table();
    default_switch["text"] = "Fallback";
    default_switch["switch"] = true;
    default_switch["default"] = true;
    sol::table responses = owner_lua.create_table();
    responses[1] = false_switch;
    responses[2] = default_switch;
    sol::table repeat_response = owner_lua.create_table();
    repeat_response["text"] = "Repeat item";
    repeat_response["switch"] = true;
    sol::table repeat_descriptor = owner_lua.create_table();
    repeat_descriptor["item"] = "test_rock";
    repeat_descriptor["response"] = repeat_response;
    sol::table repeat_responses = owner_lua.create_table();
    repeat_responses[1] = repeat_descriptor;
    sol::table false_repeat_response = owner_lua.create_table();
    false_repeat_response["text"] = "Hidden repeat";
    false_repeat_response["condition"] = false;
    false_repeat_response["show_always"] = true;
    false_repeat_response["failure_explanation"] = "Unavailable";
    sol::table false_repeat_descriptor = owner_lua.create_table();
    false_repeat_descriptor["item"] = "test_rock";
    false_repeat_descriptor["response"] = false_repeat_response;
    repeat_responses[2] = false_repeat_descriptor;
    sol::table descriptor = owner_lua.create_table();
    descriptor["id"] = "TALK_CCB_DEBUG_CONDITION";
    descriptor["dynamic_line"] = "Debug condition parity test";
    descriptor["responses"] = responses;
    descriptor["repeat_responses"] = repeat_responses;
    const sol::protected_function_result registration =
        ccb["dialogue"]["register_topic"]( descriptor );
    REQUIRE( registration.valid() );

    cata::lua_platform::set_active_runtimes( { owner_runtime } );
    cata::lua_platform::runtime_world_ready( true, &g->runtime() );
    const cata::lua_platform::game_handle_runtime runtime_identity =
        cata::lua_platform::detail::runtime_handle_identity( owner_runtime );
    const std::size_t world_generation =
        cata::lua_platform::runtime_world_generation();
    const auto generate_platform = [&]( dialogue & conversation ) {
        const cata::lua_platform::dialogue::dialogue_session_ptr session =
            cata::lua_platform::dialogue::begin_session(
                conversation, runtime_identity, world_generation );
        conversation.gen_responses( talk_topic( "TALK_CCB_DEBUG_CONDITION" ) );
        return session;
    };

    dialogue platform_normal(
        get_talker_for( speaker ), get_talker_for( interlocutor ) );
    const cata::lua_platform::dialogue::dialogue_session_ptr normal_session =
        generate_platform( platform_normal );
    REQUIRE( normal_session );
    REQUIRE( platform_normal.responses.size() == 2 );
    CHECK( platform_normal.responses[0].truetext.translated() == "Repeat item" );
    CHECK( platform_normal.responses[1].truetext.translated() == "Fallback" );
    CHECK( platform_normal.response_condition_eval == native_normal.response_condition_eval );
    cata::lua_platform::dialogue::end_session( platform_normal );

    dialogue platform_debug(
        get_talker_for( speaker ), get_talker_for( interlocutor ) );
    platform_debug.debug_ignore_conditionals = true;
    const cata::lua_platform::dialogue::dialogue_session_ptr debug_session =
        generate_platform( platform_debug );
    REQUIRE( debug_session );
    REQUIRE( platform_debug.responses.size() == 2 );
    CHECK( platform_debug.responses[0].truetext.translated() == "False switch" );
    CHECK( platform_debug.responses[1].truetext.translated() == "Fallback" );
    CHECK( platform_debug.responses[0].ignore_conditionals );
    CHECK_FALSE( platform_debug.responses[1].ignore_conditionals );
    CHECK( platform_debug.response_condition_eval == native_debug.response_condition_eval );
    cata::lua_platform::dialogue::end_session( platform_debug );
}

#endif // CATA_ENABLE_LUA_PLATFORM
