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

TEST_CASE( "lua_platform_open_dialogue_reports_synchronous_native_outcomes",
           "[lua][platform][npc][dialogue]" )
{
    sol::state lua;
    sol::state_view state( lua.lua_state() );

    const sol::table not_started =
        cata::lua_platform::detail::make_npc_dialogue_result(
            state, static_cast<int>( avatar_talk_to_result::not_started ) );
    REQUIRE( not_started["ok"].get<bool>() );
    const sol::table not_started_value =
        not_started["value"].get<sol::table>();
    CHECK( not_started_value["status"].get<std::string>() == "not_started" );
    CHECK_FALSE( not_started_value["started"].get<bool>() );
    CHECK_FALSE( not_started_value["completed"].get<bool>() );
    CHECK_FALSE( not_started_value["session"].valid() );

    avatar speaker;
    speaker.bind_world( &g->runtime() );
    speaker.normalize();
    ccb::domains::character::setID( speaker,  character_id( 1273 ), true );
    npc refusing_npc;
    refusing_npc.bind_world( &g->runtime() );
    refusing_npc.normalize();
    ccb::domains::character::setID( refusing_npc,  character_id( 1274 ), true );
    refusing_npc.set_attitude( NPCATT_KILL );
    const avatar_talk_to_result rejected_native = ccb::domains::character::talk_to(
                speaker, get_talker_for( refusing_npc ), false, false, false,
                "TALK_EXPLICIT_TEST", std::string(), false );
    REQUIRE( rejected_native == avatar_talk_to_result::rejected );
    const sol::table rejected =
        cata::lua_platform::detail::make_npc_dialogue_result(
            state, static_cast<int>( rejected_native ) );
    const sol::table rejected_value =
        rejected["value"].get<sol::table>();
    CHECK( rejected_value["status"].get<std::string>() == "rejected" );
    CHECK_FALSE( rejected_value["started"].get<bool>() );
    CHECK_FALSE( rejected_value["completed"].get<bool>() );

    CHECK( ccb::domains::character::talk_to( speaker, std::unique_ptr<talker>() ) ==
           avatar_talk_to_result::not_started );

    const cata::lua_platform::game_handle_runtime_owner_ptr owner =
        cata::lua_platform::make_game_handle_runtime_owner();
    owner->set_world_runtime( &g->runtime() );
    const cata::lua_platform::game_handle_runtime runtime( owner, 73 );
    dialogue conversation(
        std::make_unique<talker_topic>(), std::make_unique<talker_topic>() );
    const cata::lua_platform::dialogue::dialogue_session_ptr session =
        cata::lua_platform::dialogue::begin_session(
            conversation, runtime, 18 );
    REQUIRE( session->active() );
    cata::lua_platform::dialogue::end_session( conversation );
    REQUIRE_FALSE( session->active() );

    const sol::table completed =
        cata::lua_platform::detail::make_npc_dialogue_result(
            state, static_cast<int>( avatar_talk_to_result::completed ) );
    REQUIRE( completed["ok"].get<bool>() );
    const sol::table completed_value =
        completed["value"].get<sol::table>();
    CHECK( completed_value["status"].get<std::string>() == "completed" );
    CHECK( completed_value["started"].get<bool>() );
    CHECK( completed_value["completed"].get<bool>() );
    std::set<std::string> completed_fields;
    for( const auto &entry : completed_value ) {
        REQUIRE( entry.first.is<std::string>() );
        completed_fields.insert( entry.first.as<std::string>() );
    }
    CHECK( completed_fields == std::set<std::string> {
        "completed", "started", "status"
    } );
}
TEST_CASE( "lua_platform_open_dialogue_requires_exact_handles_and_topic",
           "[lua][platform][npc][dialogue][contract]" )
{
    platform_npc_dialogue_fixture fixture;
    const sol::protected_function open = fixture.open_dialogue();

    const sol::protected_function_result empty_topic =
        open( fixture.target_handle, fixture.speaker_handle, "" );
    CHECK_FALSE( empty_topic.valid() );

    const sol::protected_function_result non_string_topic =
        open( fixture.target_handle, fixture.speaker_handle, 123 );
    CHECK_FALSE( non_string_topic.valid() );

    const sol::protected_function_result illegal_topic =
        open( fixture.target_handle, fixture.speaker_handle, "TALK\nINVALID" );
    CHECK_FALSE( illegal_topic.valid() );

    const sol::protected_function_result unknown_topic =
        open( fixture.target_handle, fixture.speaker_handle,
              "TALK_CCB_PLATFORM_UNKNOWN" );
    CHECK_FALSE( unknown_topic.valid() );

    const sol::protected_function_result missing_avatar =
        open( fixture.target_handle, "TALK_CCB_PLATFORM_UNKNOWN" );
    CHECK_FALSE( missing_avatar.valid() );
    const sol::protected_function_result no_participants =
        open( "TALK_CCB_PLATFORM_UNKNOWN" );
    CHECK_FALSE( no_participants.valid() );

    fixture.target.set_attitude( NPCATT_KILL );
    const sol::protected_function_result omitted_topic =
        open( fixture.target_handle, fixture.speaker_handle );
    REQUIRE( omitted_topic.valid() );
    const sol::table omitted_table = omitted_topic.get<sol::table>();
    CHECK( omitted_table["ok"].get<bool>() );
    CHECK( omitted_table["value"].get<sol::table>()["status"].get<std::string>() ==
           "rejected" );

    const sol::table npcs = fixture.services["npcs"];
    CHECK_FALSE( npcs["open_current_dialogue"].valid() );
    CHECK_FALSE( npcs["open_nearby_dialogue"].valid() );
    CHECK( fixture.services["dialogue"].get_type() == sol::type::none );
}
TEST_CASE( "lua_platform_open_dialogue_scopes_platform_topics_to_calling_runtime",
           "[lua][platform][npc][dialogue][runtime]" )
{
    cata::lua_platform::clear_active_runtimes();
    on_out_of_scope cleanup( []() {
        cata::lua_platform::clear_active_runtimes();
    } );

    sol::state owner_lua;
    sol::table owner_ccb = owner_lua.create_table();
    const std::shared_ptr<cata::lua_platform::runtime> owner_runtime =
        cata::lua_platform::make_runtime(
            "dialogue_topic_owner", 81, owner_lua, {}, &g->runtime() );
    on_out_of_scope runtime_cleanup( []() {
        cata::lua_platform::clear_active_runtimes();
    } );
    cata::lua_platform::install_runtime_api(
        owner_runtime, owner_lua, owner_ccb );

    const sol::table dialogue_api = owner_ccb["dialogue"];
    const sol::protected_function register_topic =
        dialogue_api["register_topic"];
    sol::table descriptor = owner_lua.create_table();
    descriptor["id"] = "TALK_CCB_DECLARATIVE_OWNER";
    descriptor["dynamic_line"] = "Registered Platform topic";
    descriptor["responses"] = owner_lua.create_table();
    const sol::protected_function_result declarative_registration =
        register_topic( descriptor );
    REQUIRE( declarative_registration.valid() );

    const sol::table runtime_api = owner_ccb["runtime"];
    owner_lua.set_function( "ccb_test_dialogue_handler", []() {} );
    const sol::protected_function register_handler = runtime_api["handler"];
    const sol::object handler_callback =
        owner_lua["ccb_test_dialogue_handler"];
    const sol::protected_function_result handler_registration =
        register_handler(
            "ccb_test_dialogue_handler", handler_callback );
    REQUIRE( handler_registration.valid() );
    const sol::protected_function register_handler_topic =
        runtime_api["dialogue_topic"];
    const sol::protected_function_result handler_topic_registration =
        register_handler_topic(
            "TALK_CCB_HANDLER_OWNER", "ccb_test_dialogue_handler" );
    REQUIRE( handler_topic_registration.valid() );

    cata::lua_platform::set_active_runtimes( { owner_runtime } );
    const cata::lua_platform::game_handle_runtime owner_identity =
        cata::lua_platform::detail::runtime_handle_identity( owner_runtime );
    const std::size_t world_generation =
        cata::lua_platform::runtime_world_generation();
    REQUIRE( cata::lua_platform::detail::runtime_has_dialogue_topic(
                 "TALK_CCB_DECLARATIVE_OWNER", owner_identity,
                 world_generation ) );
    REQUIRE( cata::lua_platform::detail::runtime_has_dialogue_topic(
                 "TALK_CCB_HANDLER_OWNER", owner_identity,
                 world_generation ) );
    CHECK_FALSE( cata::lua_platform::detail::runtime_has_dialogue_topic(
                     "TALK_CCB_UNKNOWN_OWNER", owner_identity,
                     world_generation ) );
    CHECK_FALSE( cata::lua_platform::detail::runtime_has_dialogue_topic(
                     "TALK_CCB_DECLARATIVE_OWNER", owner_identity,
                     world_generation + 1 ) );

    platform_registered_dialogue_call_fixture owner_call(
        owner_identity, world_generation, 1281 );
    const sol::protected_function owner_open = owner_call.open_dialogue();
    for( const std::string &topic : {
             std::string( "TALK_CCB_DECLARATIVE_OWNER" ),
             std::string( "TALK_CCB_HANDLER_OWNER" )
         } ) {
        const sol::protected_function_result result = owner_open(
                    owner_call.target_handle, owner_call.speaker_handle, topic );
        REQUIRE( result.valid() );
        const sol::table envelope = result.get<sol::table>();
        REQUIRE( envelope["ok"].get<bool>() );
        const sol::table value = envelope["value"].get<sol::table>();
        CHECK( value["status"].get<std::string>() == "rejected" );
        CHECK_FALSE( value["completed"].get<bool>() );
    }

    const std::vector<std::string> native_topics = get_all_talk_topic_ids();
    REQUIRE_FALSE( native_topics.empty() );
    const sol::protected_function_result native_result = owner_open(
                owner_call.target_handle, owner_call.speaker_handle,
                native_topics.front() );
    REQUIRE( native_result.valid() );
    REQUIRE( native_result.get<sol::table>()["ok"].get<bool>() );

    const sol::protected_function_result unknown_result = owner_open(
                owner_call.target_handle, owner_call.speaker_handle,
                "TALK_CCB_UNKNOWN_OWNER" );
    CHECK_FALSE( unknown_result.valid() );

    sol::state foreign_lua;
    const std::shared_ptr<cata::lua_platform::runtime> foreign_runtime =
        cata::lua_platform::make_runtime(
            "dialogue_topic_foreign", 81, foreign_lua, {}, &g->runtime() );
    on_out_of_scope foreign_runtime_cleanup( []() {
        cata::lua_platform::clear_active_runtimes();
    } );
    cata::lua_platform::set_active_runtimes( {
        owner_runtime, foreign_runtime
    } );
    const cata::lua_platform::game_handle_runtime foreign_identity =
        cata::lua_platform::detail::runtime_handle_identity( foreign_runtime );
    CHECK_FALSE( cata::lua_platform::detail::runtime_has_dialogue_topic(
                     "TALK_CCB_DECLARATIVE_OWNER", foreign_identity,
                     world_generation ) );
    platform_registered_dialogue_call_fixture foreign_call(
        foreign_identity, world_generation, 1283 );
    const sol::protected_function_result foreign_result =
        foreign_call.open_dialogue()(
            foreign_call.target_handle, foreign_call.speaker_handle,
            "TALK_CCB_DECLARATIVE_OWNER" );
    CHECK_FALSE( foreign_result.valid() );

    cata::lua_platform::set_active_runtimes( { foreign_runtime } );
    CHECK_FALSE( cata::lua_platform::detail::runtime_has_dialogue_topic(
                     "TALK_CCB_DECLARATIVE_OWNER", owner_identity,
                     world_generation ) );
    const sol::protected_function_result stale_runtime_result = owner_open(
                owner_call.target_handle, owner_call.speaker_handle,
                "TALK_CCB_DECLARATIVE_OWNER" );
    CHECK_FALSE( stale_runtime_result.valid() );
}
TEST_CASE( "lua_platform_dialogue_deferred_translation_and_text_condition_timing",
           "[lua][platform][npc][dialogue][translation]" )
{
    sol::state lua;
    lua.open_libraries( sol::lib::base );
    const cata::lua_platform::dialogue::response_descriptor_options options = {
        "dialogue", "response descriptor", "has", true,
        []( const std::string_view text, const std::string_view field )
        {
            cata::lua_platform::dialogue::require_text( text, "dialogue", field );
        },
        []( const std::string_view id )
        {
            return cata::lua_platform::dialogue::valid_topic_id( id );
        },
        []( const sol::protected_function & )
        {
            return std::uint64_t{ 1 };
        },
        { "false_text", "false_text_translation", "text_condition" }
    };

    const std::string response_text = "Choose this response.";
    sol::table response_descriptor = lua.create_table();
    response_descriptor["text"] = response_text;
    sol::table response_translation = lua.create_table();
    response_translation["context"] = "player response";
    response_descriptor["text_translation"] = response_translation;
    const talk_response platform_response =
        cata::lua_platform::dialogue::response_from_table(
            response_descriptor, options );
    const JsonValue native_response_json = json_loader::from_string(
            R"({"text":{"ctxt":"player response","str":"Choose this response."}})" );
    const talk_response native_response( native_response_json.get_object(),
                                         "dialogue_deferred_translation_test" );
    CHECK( platform_response.truetext == native_response.truetext );

    sol::table contextless_descriptor = lua.create_table();
    contextless_descriptor["text"] = response_text;
    contextless_descriptor["text_translation"] = lua.create_table();
    const talk_response contextless_response =
        cata::lua_platform::dialogue::response_from_table(
            contextless_descriptor, options );
    const JsonValue native_contextless_json = json_loader::from_string(
                R"({"text":"Choose this response."})" );
    const talk_response native_contextless_response(
        native_contextless_json.get_object(), "dialogue_deferred_translation_test" );
    CHECK( contextless_response.truetext == native_contextless_response.truetext );

    sol::table literal_descriptor = lua.create_table();
    literal_descriptor["text"] = "Keep this literal.";
    const talk_response literal_response =
        cata::lua_platform::dialogue::response_from_table(
            literal_descriptor, options );
    CHECK( literal_response.truetext == no_translation( "Keep this literal." ) );

    sol::table false_response_descriptor = lua.create_table();
    sol::table false_response_translation = lua.create_table();
    false_response_translation["context"] = "conditional response";
    false_response_descriptor["false_text_translation"] = false_response_translation;
    const std::string false_response_text = "Try a different answer.";
    const translation platform_false_text =
        cata::lua_platform::dialogue::deferred_translation_from_descriptor(
            false_response_descriptor, "false_text_translation",
            false_response_text, "dialogue" );
    const JsonValue native_false_response_json = json_loader::from_string(
                R"({"truefalsetext":{"true":"Keep this response.","false":{"ctxt":"conditional response","str":"Try a different answer."}}})" );
    const talk_response native_false_response( native_false_response_json.get_object(),
            "dialogue_deferred_translation_test" );
    CHECK( platform_false_text == native_false_response.falsetext );
    CHECK( cata::lua_platform::dialogue::deferred_translation_from_descriptor(
               lua.create_table(), "false_text_translation", false_response_text,
               "dialogue" ) == no_translation( false_response_text ) );

    const std::string dynamic_line_text = "A line spoken by the NPC.";
    sol::table line_descriptor = lua.create_table();
    sol::table line_translation = lua.create_table();
    line_translation["context"] = "npc dialogue line";
    line_descriptor["dynamic_line_translation"] = line_translation;
    const translation platform_line =
        cata::lua_platform::dialogue::deferred_translation_from_descriptor(
            line_descriptor, "dynamic_line_translation", dynamic_line_text, "dialogue" );
    const JsonValue native_line_json = json_loader::from_string(
                                           R"({"dynamic_line":{"ctxt":"npc dialogue line","str":"A line spoken by the NPC."}})" );
    translation native_line;
    native_line.deserialize( native_line_json.get_object().get_object( "dynamic_line" ) );
    CHECK( platform_line == native_line );

    cata::lua_platform::clear_active_runtimes();
    on_out_of_scope cleanup_runtimes( []() {
        cata::lua_platform::clear_active_runtimes();
    } );
    sol::table ccb = lua.create_table();
    const std::shared_ptr<cata::lua_platform::runtime> owner_runtime =
        cata::lua_platform::make_runtime( "dialogue_translation", 145, lua, {}, &g->runtime() );
    cata::lua_platform::install_runtime_api( owner_runtime, lua, ccb );
    lua["ccb"] = ccb;
    const sol::protected_function_result condition_setup = lua.safe_script( R"(
        dialogue_text_condition_calls = 0
        dialogue_text_condition_result = false
        dialogue_text_condition_invalid = false
        dialogue_text_condition = function(context)
            dialogue_text_condition_calls = dialogue_text_condition_calls + 1
            if dialogue_text_condition_invalid then error("invalid text condition") end
            return dialogue_text_condition_result
        end
    )", sol::script_pass_on_error );
    REQUIRE( condition_setup.valid() );

    sol::table runtime_normal_response = lua.create_table();
    runtime_normal_response["text"] = response_text;
    runtime_normal_response["text_translation"] = response_translation;
    sol::table runtime_false_response = lua.create_table();
    runtime_false_response["text"] = "Keep this response.";
    runtime_false_response["text_condition"] = lua["dialogue_text_condition"];
    runtime_false_response["false_text"] = false_response_text;
    runtime_false_response["false_text_translation"] = false_response_translation;
    sol::table runtime_responses = lua.create_table();
    runtime_responses[1] = runtime_normal_response;
    runtime_responses[2] = runtime_false_response;
    sol::table runtime_topic = lua.create_table();
    runtime_topic["id"] = "TALK_CCB_DIALOGUE_TRANSLATION";
    runtime_topic["dynamic_line"] = dynamic_line_text;
    runtime_topic["dynamic_line_translation"] = line_translation;
    runtime_topic["responses"] = runtime_responses;
    const sol::protected_function_result registration =
        ccb["dialogue"]["register_topic"]( runtime_topic );
    REQUIRE( registration.valid() );
    const sol::protected_function_result composed_registration = lua.safe_script( R"(
        ccb.dialogue.register_topic({
            id = "TALK_CCB_DIALOGUE_TRANSLATION_COMPOSED",
            dynamic_line = function(context)
                return ccb.services.translate("First dialogue fragment.") ..
                    ccb.services.translate(" second fragment.", "dialogue fragment")
            end,
            responses = {}
        })
    )", sol::script_pass_on_error );
    if( !composed_registration.valid() ) {
        const sol::error error = composed_registration;
        INFO( error.what() );
    }
    REQUIRE( composed_registration.valid() );

    cata::lua_platform::set_active_runtimes( { owner_runtime } );
    cata::lua_platform::runtime_world_ready( true, &g->runtime() );
    npc speaker;
    speaker.bind_world( &g->runtime() );
    speaker.normalize();
    ccb::domains::character::setID( speaker,  character_id( 1572 ), true );
    npc interlocutor;
    interlocutor.bind_world( &g->runtime() );
    interlocutor.normalize();
    ccb::domains::character::setID( interlocutor,  character_id( 1573 ), true );
    dialogue conversation(
        get_talker_for( speaker ), get_talker_for( interlocutor ) );
    const cata::lua_platform::game_handle_runtime runtime_identity =
        cata::lua_platform::detail::runtime_handle_identity( owner_runtime );
    const std::size_t world_generation =
        cata::lua_platform::runtime_world_generation();
    cata::lua_platform::dialogue::begin_session(
        conversation, runtime_identity, world_generation );
    on_out_of_scope cleanup_dialogue( [&conversation]() {
        cata::lua_platform::dialogue::end_session( conversation );
    } );
    const std::optional<std::string> rendered_line =
        cata::lua_platform::platform_dialogue_dynamic_line(
            conversation, talk_topic( "TALK_CCB_DIALOGUE_TRANSLATION" ) );
    REQUIRE( rendered_line );
    CHECK( *rendered_line == native_line.translated() );
    const JsonValue native_composed_json = json_loader::from_string( R"({
        "dynamic_line": {
            "concatenate": [
                "First dialogue fragment.",
                {"ctxt":"dialogue fragment","str":" second fragment."}
            ]
        }
    })" );
    const dynamic_line_t native_composed_line = dynamic_line_t::from_member(
                native_composed_json.get_object(), "dynamic_line" );
    const std::optional<std::string> rendered_composed_line =
        cata::lua_platform::platform_dialogue_dynamic_line(
            conversation, talk_topic( "TALK_CCB_DIALOGUE_TRANSLATION_COMPOSED" ) );
    REQUIRE( rendered_composed_line );
    CHECK( *rendered_composed_line == native_composed_line( conversation ) );
    conversation.gen_responses( talk_topic( "TALK_CCB_DIALOGUE_TRANSLATION" ) );
    REQUIRE( conversation.responses.size() == 2 );
    CHECK( conversation.responses[0].truetext == native_response.truetext );
    CHECK( conversation.responses[1].falsetext == native_false_response.falsetext );
    CHECK( lua["dialogue_text_condition_calls"].get<int>() == 0 );
    lua["dialogue_text_condition_result"] = true;
    const dialogue_option_line true_option = conversation.responses[1].create_option_line(
                                      conversation, "" );
    CHECK( true_option.text == "Keep this response." );
    CHECK( lua["dialogue_text_condition_calls"].get<int>() == 1 );
    lua["dialogue_text_condition_result"] = false;
    const dialogue_option_line false_option = conversation.responses[1].create_option_line(
                                       conversation, "" );
    CHECK( false_option.text == false_response_text );
    CHECK( lua["dialogue_text_condition_calls"].get<int>() == 2 );
    lua["dialogue_text_condition_invalid"] = true;
    REQUIRE_FALSE( debug_has_error_been_observed() );
    const dialogue_option_line failed_condition_option = conversation.responses[1].create_option_line(
                conversation, "" );
    CHECK( debug_has_error_been_observed() );
    debug_reset_error_observed();
    CHECK( failed_condition_option.text == false_response_text );
    CHECK( lua["dialogue_text_condition_calls"].get<int>() == 3 );
    cata::lua_platform::set_active_runtimes( {} );
    const dialogue_option_line stale_session_option = conversation.responses[1].create_option_line(
            conversation, "" );
    CHECK( stale_session_option.text == false_response_text );
    CHECK( lua["dialogue_text_condition_calls"].get<int>() == 3 );

    sol::table wrong_context_type = lua.create_table();
    wrong_context_type["context"] = 7;
    sol::table wrong_context_descriptor = lua.create_table();
    wrong_context_descriptor["text_translation"] = wrong_context_type;
    CHECK_THROWS_AS( cata::lua_platform::dialogue::deferred_translation_from_descriptor(
                         wrong_context_descriptor, "text_translation", response_text,
                         "dialogue" ), std::invalid_argument );

    sol::table nul_context = lua.create_table();
    nul_context["context"] = std::string( "bad\0context", 11 );
    sol::table nul_context_descriptor = lua.create_table();
    nul_context_descriptor["text_translation"] = nul_context;
    CHECK_THROWS_AS( cata::lua_platform::dialogue::deferred_translation_from_descriptor(
                         nul_context_descriptor, "text_translation", response_text,
                         "dialogue" ), std::invalid_argument );
}

#endif // CATA_ENABLE_LUA_PLATFORM
