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

static const mtype_id mon_zombie( "mon_zombie" );

TEST_CASE( "lua_platform_open_dialogue_rejection_is_not_completion",
           "[lua][platform][npc][dialogue]" )
{
    const std::vector<std::string> topics = get_all_talk_topic_ids();
    REQUIRE_FALSE( topics.empty() );
    platform_npc_dialogue_fixture fixture;
    fixture.target.set_attitude( NPCATT_KILL );

    const sol::protected_function_result result = fixture.open_dialogue()(
                fixture.target_handle, fixture.speaker_handle, topics.front() );
    REQUIRE( result.valid() );
    const sol::table envelope = result.get<sol::table>();
    REQUIRE( envelope["ok"].get<bool>() );
    const sol::table value = envelope["value"].get<sol::table>();
    CHECK( value["status"].get<std::string>() == "rejected" );
    CHECK_FALSE( value["started"].get<bool>() );
    CHECK_FALSE( value["completed"].get<bool>() );
    CHECK_FALSE( value["session"].valid() );
}
TEST_CASE( "lua_platform_open_dialogue_rejects_stale_participants_and_generations",
           "[lua][platform][npc][dialogue]" )
{
    const std::vector<std::string> topics = get_all_talk_topic_ids();
    REQUIRE_FALSE( topics.empty() );
    const std::string &topic = topics.front();

    SECTION( "NPC native identity" ) {
        platform_npc_dialogue_fixture fixture;
        ccb::domains::character::setID( fixture.target,  character_id( 1275 ), true );
        const sol::protected_function_result result = fixture.open_dialogue()(
                    fixture.target_handle, fixture.speaker_handle, topic );
        REQUIRE( result.valid() );
        const sol::table envelope = result.get<sol::table>();
        CHECK_FALSE( envelope["ok"].get<bool>() );
        CHECK( envelope["error"].get<sol::table>()["code"].get<std::string>() ==
               "stale_identity" );
    }

    SECTION( "avatar native identity" ) {
        platform_npc_dialogue_fixture fixture;
        ccb::domains::character::setID( fixture.speaker,  character_id( 1276 ), true );
        const sol::protected_function_result result = fixture.open_dialogue()(
                    fixture.target_handle, fixture.speaker_handle, topic );
        REQUIRE( result.valid() );
        const sol::table envelope = result.get<sol::table>();
        CHECK_FALSE( envelope["ok"].get<bool>() );
        CHECK( envelope["error"].get<sol::table>()["code"].get<std::string>() ==
               "stale_avatar_identity" );
    }

    SECTION( "runtime owner" ) {
        platform_npc_dialogue_fixture fixture;
        fixture.active_runtime = fixture.other_runtime;
        const sol::protected_function_result result = fixture.open_dialogue()(
                    fixture.target_handle, fixture.speaker_handle, topic );
        REQUIRE( result.valid() );
        const sol::table envelope = result.get<sol::table>();
        CHECK_FALSE( envelope["ok"].get<bool>() );
        CHECK( envelope["error"].get<sol::table>()["code"].get<std::string>() ==
               "stale_runtime" );
    }

    SECTION( "runtime generation" ) {
        platform_npc_dialogue_fixture fixture;
        fixture.active_runtime = fixture.newer_runtime;
        const sol::protected_function_result result = fixture.open_dialogue()(
                    fixture.target_handle, fixture.speaker_handle, topic );
        REQUIRE( result.valid() );
        const sol::table envelope = result.get<sol::table>();
        CHECK_FALSE( envelope["ok"].get<bool>() );
        CHECK( envelope["error"].get<sol::table>()["code"].get<std::string>() ==
               "stale_runtime" );
    }

    SECTION( "world generation" ) {
        platform_npc_dialogue_fixture fixture;
        ++fixture.active_world;
        const sol::protected_function_result result = fixture.open_dialogue()(
                    fixture.target_handle, fixture.speaker_handle, topic );
        REQUIRE( result.valid() );
        const sol::table envelope = result.get<sol::table>();
        CHECK_FALSE( envelope["ok"].get<bool>() );
        CHECK( envelope["error"].get<sol::table>()["code"].get<std::string>() ==
               "stale_world" );
    }
}
TEST_CASE( "lua_platform_dialogue_sessions_invalidate_topics_and_participants",
           "[lua][platform]" )
{
    monster participant{ mon_zombie };
    participant.bind_world( &g->runtime() );
    participant.set_hp( 1 );
    dialogue conversation(
        std::make_unique<talker_monster>( &participant ),
        std::make_unique<talker_topic>() );
    const cata::lua_platform::game_handle_runtime_owner_ptr runtime_owner =
        cata::lua_platform::make_game_handle_runtime_owner();
    runtime_owner->set_world_runtime( &g->runtime() );
    const cata::lua_platform::game_handle_runtime runtime( runtime_owner, 1 );
    const std::size_t world_generation = 1;

    const cata::lua_platform::dialogue::dialogue_session_ptr session =
        cata::lua_platform::dialogue::begin_session(
            conversation, runtime, world_generation );
    const cata::lua_platform::dialogue::dialogue_session_ptr topic_session =
        cata::lua_platform::dialogue::session_for(
            conversation, "TALK_ONE", runtime, world_generation );
    REQUIRE( topic_session == session );
    CHECK( topic_session->active_for( "TALK_ONE" ) );
    CHECK( topic_session->speaker_snapshot().present );
    CHECK( topic_session->speaker_snapshot().entity );
    CHECK( topic_session->speaker_snapshot().kind == "monster" );

    const cata::lua_platform::dialogue::dialogue_session_ptr replacement_session =
        cata::lua_platform::dialogue::session_for(
            conversation, "TALK_TWO", runtime, world_generation );
    REQUIRE( replacement_session != topic_session );
    CHECK( replacement_session->generation() != topic_session->generation() );
    CHECK_FALSE( topic_session->active_for( "TALK_ONE" ) );
    CHECK_FALSE( topic_session->active() );
    CHECK( replacement_session->active_for( "TALK_TWO" ) );

    participant.set_hp( 0 );
    CHECK_FALSE( replacement_session->active_for( "TALK_TWO" ) );

    cata::lua_platform::dialogue::end_session( conversation );
    CHECK_FALSE( topic_session->active() );
}
TEST_CASE( "lua_platform_dialogue_response_callbacks_reject_stale_topics",
           "[lua][platform][dialogue]" )
{
    cata::lua_platform::dialogue::clear_response_callbacks();
    monster participant{ mon_zombie };
    participant.bind_world( &g->runtime() );
    participant.set_hp( 1 );
    dialogue conversation(
        std::make_unique<talker_monster>( &participant ),
        std::make_unique<talker_topic>() );
    const cata::lua_platform::game_handle_runtime_owner_ptr runtime_owner =
        cata::lua_platform::make_game_handle_runtime_owner();
    runtime_owner->set_world_runtime( &g->runtime() );
    const cata::lua_platform::game_handle_runtime runtime( runtime_owner, 1 );
    const std::size_t world_generation = 1;
    cata::lua_platform::dialogue::begin_session(
        conversation, runtime, world_generation );
    const cata::lua_platform::dialogue::dialogue_session_ptr first_session =
        cata::lua_platform::dialogue::session_for(
            conversation, "TALK_ONE", runtime, world_generation );
    std::size_t callback_calls = 0;
    const std::uint64_t replaced_callback =
        cata::lua_platform::dialogue::register_response_callback(
            cata::lua_platform::dialogue::response_callback_origin::platform,
    [&]( dialogue &, const talk_topic &, bool ) {
        ++callback_calls;
        return talk_topic( "CALLBACK_RAN" );
    }, first_session, "TALK_ONE" );

    const cata::lua_platform::dialogue::dialogue_session_ptr second_session =
        cata::lua_platform::dialogue::session_for(
            conversation, "TALK_TWO", runtime, world_generation );
    const talk_topic fallback( "FALLBACK" );
    const talk_topic after_topic_replacement =
        cata::lua_platform::dialogue::apply_response_callback(
            conversation, replaced_callback, fallback, true );
    CHECK( after_topic_replacement.id == fallback.id );
    CHECK( callback_calls == 0 );
    CHECK( second_session->active_for( "TALK_TWO" ) );

    const std::uint64_t ended_callback =
        cata::lua_platform::dialogue::register_response_callback(
            cata::lua_platform::dialogue::response_callback_origin::platform,
    [&]( dialogue &, const talk_topic &, bool ) {
        ++callback_calls;
        return talk_topic( "CALLBACK_RAN" );
    }, second_session, "TALK_TWO" );
    cata::lua_platform::dialogue::end_session( conversation );
    const talk_topic after_dialogue_end =
        cata::lua_platform::dialogue::apply_response_callback(
            conversation, ended_callback, fallback, true );
    CHECK( after_dialogue_end.id == fallback.id );
    CHECK( callback_calls == 0 );
    cata::lua_platform::dialogue::clear_response_callbacks();
}
TEST_CASE( "lua_platform_dialogue_choices_are_owned_by_each_conversation",
           "[lua][platform][dialogue][ownership]" )
{
    namespace callbacks = cata::lua_platform::dialogue;
    callbacks::clear_response_callbacks();
    const on_out_of_scope cleanup( []() {
        callbacks::clear_response_callbacks();
    } );
    monster participant{ mon_zombie };
    participant.bind_world( &g->runtime() );
    participant.set_hp( 1 );
    dialogue first( std::make_unique<talker_monster>( &participant ),
                    std::make_unique<talker_topic>() );
    dialogue second( std::make_unique<talker_monster>( &participant ),
                     std::make_unique<talker_topic>() );
    const auto owner = cata::lua_platform::make_game_handle_runtime_owner();
    owner->set_world_runtime( &g->runtime() );
    const cata::lua_platform::game_handle_runtime runtime( owner, 1 );
    callbacks::begin_session( first, runtime, 1 );
    callbacks::begin_session( second, runtime, 1 );
    const auto first_session = callbacks::session_for( first, "TALK_DONE", runtime, 1 );
    const auto second_session = callbacks::session_for( second, "TALK_DONE", runtime, 1 );
    auto first_payload = std::make_shared<int>( 0 );
    const std::weak_ptr<int> released_payload = first_payload;
    const auto first_id = callbacks::register_response_callback(
                              callbacks::response_callback_origin::platform,
    [first_payload]( dialogue &, const talk_topic & fallback, bool ) {
        ++*first_payload;
        return fallback;
    }, first_session, "TALK_DONE" );
    first_payload.reset();
    int second_calls = 0;
    int second_actions = 0;
    const auto second_id = callbacks::register_response_callback(
                               callbacks::response_callback_origin::platform,
    [&]( dialogue &, const talk_topic &, bool ) {
        ++second_calls;
        return talk_topic( "SECOND_PLAYER" );
    }, second_session, "TALK_DONE" );
    const auto second_action = callbacks::register_response_action_callback(
                                   callbacks::response_callback_origin::platform,
    [&]( dialogue &, bool ) {
        ++second_actions;
    }, second_session, "TALK_DONE" );
    const talk_topic fallback( "FALLBACK" );
    CHECK( callbacks::apply_response_callback( first, second_id, fallback, true ).id == "FALLBACK" );
    callbacks::apply_response_action_callback( first, second_action, true );
    CHECK( second_calls == 0 );
    CHECK( second_actions == 0 );

    SECTION( "refresh_does_not_erase_other_players_choices" ) {
        first.gen_responses( talk_topic( "TALK_DONE" ) );
    }
    SECTION( "close_releases_only_own_callbacks" ) {
        callbacks::end_session( first );
    }
    SECTION( "topic_change_releases_obsolete_callbacks" ) {
        callbacks::session_for( first, "TALK_NONE", runtime, 1 );
    }
    CHECK( released_payload.expired() );
    CHECK( callbacks::apply_response_callback( first, first_id, fallback, true ).id == "FALLBACK" );
    CHECK( callbacks::apply_response_callback( second, second_id, fallback,
            true ).id == "SECOND_PLAYER" );
    callbacks::apply_response_action_callback( second, second_action, true );
    CHECK( second_calls == 1 );
    CHECK( second_actions == 1 );
    CHECK( callbacks::apply_response_callback( second, second_id, fallback, true ).id == "FALLBACK" );
    callbacks::apply_response_action_callback( second, second_action, true );
    CHECK( second_calls == 1 );
    CHECK( second_actions == 1 );
}
TEST_CASE( "lua_platform_dialogue_response_action_registry_rejects_stale_sessions",
           "[lua][platform][dialogue]" )
{
    cata::lua_platform::dialogue::clear_response_callbacks();
    npc speaker;
    speaker.bind_world( &g->runtime() );
    speaker.normalize();
    ccb::domains::character::setID( speaker,  character_id( 1220 ), true );
    npc interlocutor;
    interlocutor.bind_world( &g->runtime() );
    interlocutor.normalize();
    ccb::domains::character::setID( interlocutor,  character_id( 1221 ), true );
    dialogue conversation(
        std::make_unique<talker_npc>( &speaker ),
        std::make_unique<talker_npc>( &interlocutor ) );
    const cata::lua_platform::game_handle_runtime_owner_ptr runtime_owner =
        cata::lua_platform::make_game_handle_runtime_owner();
    runtime_owner->set_world_runtime( &g->runtime() );
    const cata::lua_platform::game_handle_runtime runtime( runtime_owner, 1 );
    constexpr std::size_t world_generation = 1;
    cata::lua_platform::dialogue::begin_session(
        conversation, runtime, world_generation );
    const cata::lua_platform::dialogue::dialogue_session_ptr first_session =
        cata::lua_platform::dialogue::session_for(
            conversation, "TALK_ACTION_ONE", runtime, world_generation );
    int callback_calls = 0;
    const std::uint64_t stale_action =
        cata::lua_platform::dialogue::register_response_action_callback(
            cata::lua_platform::dialogue::response_callback_origin::platform,
    [&callback_calls]( dialogue &, bool ) {
        ++callback_calls;
    }, first_session, "TALK_ACTION_ONE" );

    cata::lua_platform::dialogue::session_for(
        conversation, "TALK_ACTION_TWO", runtime, world_generation );
    cata::lua_platform::dialogue::apply_response_action_callback(
        conversation, stale_action, true );
    CHECK( callback_calls == 0 );

    const cata::lua_platform::dialogue::dialogue_session_ptr current_session =
        cata::lua_platform::dialogue::session_for(
            conversation, "TALK_ACTION_TWO", runtime, world_generation );
    const std::uint64_t retired_action =
        cata::lua_platform::dialogue::register_response_action_callback(
            cata::lua_platform::dialogue::response_callback_origin::platform,
    [&callback_calls]( dialogue &, bool ) {
        ++callback_calls;
    }, current_session, "TALK_ACTION_TWO" );
    cata::lua_platform::dialogue::retire_sessions_for_world( world_generation );
    cata::lua_platform::dialogue::apply_response_action_callback(
        conversation, retired_action, true );
    CHECK( callback_calls == 0 );

    cata::lua_platform::dialogue::begin_session(
        conversation, runtime, world_generation );
    const cata::lua_platform::dialogue::dialogue_session_ptr replacement_session =
        cata::lua_platform::dialogue::session_for(
            conversation, "TALK_ACTION_TWO", runtime, world_generation );
    const std::uint64_t cleared_action =
        cata::lua_platform::dialogue::register_response_action_callback(
            cata::lua_platform::dialogue::response_callback_origin::platform,
    [&callback_calls]( dialogue &, bool ) {
        ++callback_calls;
    }, replacement_session, "TALK_ACTION_TWO" );
    cata::lua_platform::dialogue::clear_response_callbacks(
        cata::lua_platform::dialogue::response_callback_origin::platform );
    cata::lua_platform::dialogue::apply_response_action_callback(
        conversation, cleared_action, false );
    CHECK( callback_calls == 0 );
    cata::lua_platform::dialogue::end_session( conversation );
}

#endif // CATA_ENABLE_LUA_PLATFORM
