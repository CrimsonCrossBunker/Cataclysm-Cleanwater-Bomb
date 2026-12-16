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

TEST_CASE( "lua_platform_dialogue_participants_keep_exact_npc_identity",
           "[lua][platform][dialogue][npc]" )
{
    npc speaker;
    speaker.bind_world( &g->runtime() );
    speaker.normalize();
    ccb::domains::character::setID( speaker,  character_id( 1210 ), true );
    npc interlocutor;
    interlocutor.bind_world( &g->runtime() );
    interlocutor.normalize();
    ccb::domains::character::setID( interlocutor,  character_id( 1211 ), true );
    dialogue conversation(
        std::make_unique<talker_npc>( &speaker ),
        std::make_unique<talker_npc>( &interlocutor ) );
    const cata::lua_platform::game_handle_runtime_owner_ptr runtime_owner =
        cata::lua_platform::make_game_handle_runtime_owner();
    runtime_owner->set_world_runtime( &g->runtime() );
    const cata::lua_platform::game_handle_runtime runtime( runtime_owner, 1 );
    const std::size_t world_generation = 1;
    const cata::lua_platform::dialogue::dialogue_session_ptr session =
        cata::lua_platform::dialogue::begin_session(
            conversation, runtime, world_generation );

    REQUIRE( session->speaker_snapshot().entity );
    REQUIRE( session->interlocutor_snapshot().entity );
    CHECK( session->speaker_snapshot().kind == "npc" );
    CHECK( session->interlocutor_snapshot().kind == "npc" );
    REQUIRE( session->speaker_snapshot().stable_id );
    REQUIRE( session->interlocutor_snapshot().stable_id );
    CHECK( *session->speaker_snapshot().stable_id == 1210 );
    CHECK( *session->interlocutor_snapshot().stable_id == 1211 );
    CHECK( session->participants_live() );

    cata::lua_platform::dialogue::end_session( conversation );
    CHECK_FALSE( session->participants_live() );
}
TEST_CASE( "lua_platform_dialogue_detached_participants_are_snapshots",
           "[lua][platform]" )
{
    dialogue conversation(
        std::make_unique<talker_topic>(), std::make_unique<talker_topic>() );
    const cata::lua_platform::game_handle_runtime_owner_ptr runtime_owner =
        cata::lua_platform::make_game_handle_runtime_owner();
    const cata::lua_platform::game_handle_runtime runtime( runtime_owner, 1 );
    const std::size_t world_generation = 1;
    const cata::lua_platform::dialogue::dialogue_session_ptr session =
        cata::lua_platform::dialogue::begin_session(
            conversation, runtime, world_generation );

    CHECK( session->speaker_snapshot().present );
    CHECK_FALSE( session->speaker_snapshot().entity );
    CHECK( session->speaker_snapshot().kind == "topic" );
    CHECK( session->participants_live() );

    cata::lua_platform::dialogue::end_session( conversation );
    CHECK_FALSE( session->participants_live() );
}
TEST_CASE( "lua_platform_dialogue_sessions_reject_stale_identity_without_dereference",
           "[lua][platform][dialogue]" )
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
    const cata::lua_platform::game_handle_runtime_owner_ptr foreign_owner =
        cata::lua_platform::make_game_handle_runtime_owner();
    foreign_owner->set_world_runtime( &g->runtime() );
    const cata::lua_platform::game_handle_runtime runtime( runtime_owner, 7 );
    const cata::lua_platform::game_handle_runtime newer_runtime( runtime_owner, 8 );
    const cata::lua_platform::game_handle_runtime foreign_runtime( foreign_owner, 7 );
    const std::size_t world_generation = 4;
    const std::size_t newer_world_generation = 5;
    const cata::lua_platform::dialogue::dialogue_session_ptr session =
        cata::lua_platform::dialogue::begin_session(
            conversation, runtime, world_generation );
    const cata::lua_platform::dialogue::dialogue_session_ptr topic_session =
        cata::lua_platform::dialogue::session_for(
            conversation, "TALK_ONE", runtime, world_generation );
    REQUIRE( topic_session == session );
    CHECK( session->active_for( "TALK_ONE", runtime, world_generation,
                                &conversation ) );

    const std::optional<cata::lua_platform::game_handle_error> foreign_error =
        session->validation_error( &conversation, foreign_runtime, world_generation );
    REQUIRE( foreign_error );
    CHECK( foreign_error->code == "stale_runtime" );
    const std::optional<cata::lua_platform::game_handle_error> generation_error =
        session->validation_error( &conversation, newer_runtime, world_generation );
    REQUIRE( generation_error );
    CHECK( generation_error->code == "stale_runtime" );
    const std::optional<cata::lua_platform::game_handle_error> world_error =
        session->validation_error( &conversation, runtime, newer_world_generation );
    REQUIRE( world_error );
    CHECK( world_error->code == "stale_world" );

    dialogue different_conversation(
        std::make_unique<talker_topic>(), std::make_unique<talker_topic>() );
    const std::optional<cata::lua_platform::game_handle_error> native_error =
        session->validation_error( &different_conversation, runtime, world_generation );
    REQUIRE( native_error );
    CHECK( native_error->code == "destroyed" );

    using dialogue_context = cata::lua_platform::dialogue::context;
    dialogue_context context( nullptr, conversation, "TALK_ONE", false,
                              "dialogue context is stale", {}, session,
                              runtime, world_generation );
    CHECK( context.valid() );
    CHECK_FALSE( context.validation_error() );

    dialogue_context foreign_context( nullptr, conversation, "TALK_ONE", false,
                                      "dialogue context is stale", {}, session,
                                      foreign_runtime, world_generation );
    CHECK_FALSE( foreign_context.valid() );
    REQUIRE( foreign_context.validation_error() );
    CHECK( foreign_context.validation_error()->code == "stale_runtime" );

    dialogue_context wrong_world_context( nullptr, conversation, "TALK_ONE", false,
                                          "dialogue context is stale", {}, session,
                                          runtime, newer_world_generation );
    CHECK_FALSE( wrong_world_context.valid() );
    REQUIRE( wrong_world_context.validation_error() );
    CHECK( wrong_world_context.validation_error()->code == "stale_world" );

    dialogue_context wrong_native_context( nullptr, different_conversation, "TALK_ONE",
                                           false, "dialogue context is stale", {}, session,
                                           runtime, world_generation );
    CHECK_FALSE( wrong_native_context.valid() );
    REQUIRE( wrong_native_context.validation_error() );
    CHECK( wrong_native_context.validation_error()->code == "destroyed" );

    runtime_owner->retire();
    CHECK_FALSE( context.valid() );
    REQUIRE( context.validation_error() );
    CHECK( context.validation_error()->code == "stale_runtime" );
}
TEST_CASE( "lua_platform_dialogue_session_scope_and_teardown_retirement",
           "[lua][platform][dialogue]" )
{
    const cata::lua_platform::game_handle_runtime_owner_ptr first_owner =
        cata::lua_platform::make_game_handle_runtime_owner();
    const cata::lua_platform::game_handle_runtime_owner_ptr second_owner =
        cata::lua_platform::make_game_handle_runtime_owner();
    const cata::lua_platform::game_handle_runtime first_runtime( first_owner, 11 );
    const cata::lua_platform::game_handle_runtime second_runtime( second_owner, 11 );
    const std::size_t world_generation = 9;
    cata::lua_platform::dialogue::dialogue_session_ptr stale_after_scope;
    std::unique_ptr<cata::lua_platform::dialogue::context> stale_context;

    {
        dialogue conversation(
            std::make_unique<talker_topic>(), std::make_unique<talker_topic>() );
        stale_after_scope = cata::lua_platform::dialogue::begin_session(
                                conversation, first_runtime, world_generation );
        const cata::lua_platform::dialogue::dialogue_session_ptr second_session =
            cata::lua_platform::dialogue::session_for(
                conversation, "TALK_ONE", second_runtime, world_generation );
        REQUIRE( stale_after_scope != second_session );
        CHECK( stale_after_scope->active() );
        CHECK( second_session->active() );

        stale_context = std::make_unique<cata::lua_platform::dialogue::context>(
                            nullptr, conversation, "TALK_ONE", false,
                            "dialogue context is stale",
                            cata::lua_platform::dialogue::context::actor_converter{}, second_session,
                            second_runtime, world_generation );
        CHECK( stale_context->valid() );

        cata::lua_platform::dialogue::retire_sessions_for_runtime( first_runtime );
        CHECK_FALSE( stale_after_scope->active() );
        CHECK( second_session->active() );

        cata::lua_platform::dialogue::retire_sessions_for_world( world_generation );
        CHECK_FALSE( second_session->active() );
        CHECK_FALSE( stale_context->valid() );
        REQUIRE( stale_context->validation_error() );
        CHECK( stale_context->validation_error()->code == "destroyed" );
    }

    REQUIRE( stale_after_scope );
    CHECK_FALSE( stale_after_scope->active() );
    CHECK_FALSE( stale_context->valid() );
    REQUIRE( stale_context->validation_error() );
    CHECK( stale_context->validation_error()->code == "destroyed" );
}
TEST_CASE( "lua_platform_npc_identity_generation_bump_retires_dialogue_sessions",
           "[lua][platform][dialogue][npc]" )
{
    const cata::lua_platform::game_handle_runtime_owner_ptr owner =
        cata::lua_platform::make_game_handle_runtime_owner();
    const cata::lua_platform::game_handle_runtime runtime( owner, 12 );
    const std::size_t previous_world_generation =
        cata::lua_platform::runtime_world_generation();
    dialogue conversation(
        std::make_unique<talker_topic>(), std::make_unique<talker_topic>() );
    cata::lua_platform::dialogue::dialogue_session_ptr session =
        cata::lua_platform::dialogue::begin_session(
            conversation, runtime, previous_world_generation );
    session = cata::lua_platform::dialogue::session_for(
                  conversation, "TALK_IDENTITY_BUMP", runtime,
                  previous_world_generation );
    cata::lua_platform::dialogue::context context(
        nullptr, conversation, "TALK_IDENTITY_BUMP", false,
        "dialogue context is stale", {}, session, runtime,
        previous_world_generation );
    REQUIRE( session );
    CHECK( context.valid() );

    cata::lua_platform::runtime_npc_identity_changed();

    CHECK( cata::lua_platform::runtime_world_generation() !=
           previous_world_generation );
    CHECK_FALSE( session->active() );
    CHECK_FALSE( context.valid() );
    REQUIRE( context.validation_error() );
    CHECK( context.validation_error()->code == "destroyed" );
}
TEST_CASE( "lua_platform_dialogue_move_retires_source_and_target_sessions",
           "[lua][platform][dialogue]" )
{
    const cata::lua_platform::game_handle_runtime_owner_ptr owner =
        cata::lua_platform::make_game_handle_runtime_owner();
    const cata::lua_platform::game_handle_runtime runtime( owner, 13 );
    const std::size_t world_generation = 31;

    SECTION( "move construction" ) {
        dialogue source(
            std::make_unique<talker_topic>(), std::make_unique<talker_topic>() );
        source.done = true;
        source.topic_stack.emplace_back( "TALK_MOVE_SOURCE" );
        source.responses.emplace_back();
        source.response_condition_exists.push_back( true );
        source.response_condition_eval.push_back( false );
        source.reason = "move source";
        source.by_radio = true;
        source.debug_conditionals = false;
        source.debug_effects = false;
        source.debug_ignore_conditionals = true;
        cata::lua_platform::dialogue::dialogue_session_ptr source_session =
            cata::lua_platform::dialogue::begin_session(
                source, runtime, world_generation );
        source_session = cata::lua_platform::dialogue::session_for(
                             source, "TALK_MOVE_SOURCE", runtime, world_generation );
        cata::lua_platform::dialogue::context source_context(
            nullptr, source, "TALK_MOVE_SOURCE", false,
            "dialogue context is stale", {}, source_session,
            runtime, world_generation );
        REQUIRE( source_context.valid() );

        dialogue moved( std::move( source ) );

        CHECK_FALSE( source_session->active() );
        CHECK_FALSE( source_context.valid() );
        REQUIRE( source_context.validation_error() );
        CHECK( source_context.validation_error()->code == "destroyed" );
        CHECK( moved.done );
        REQUIRE( moved.topic_stack.size() == 1 );
        CHECK( moved.topic_stack.front().id == "TALK_MOVE_SOURCE" );
        CHECK( moved.responses.size() == 1 );
        CHECK( moved.response_condition_exists == std::vector<bool> { true } );
        CHECK( moved.response_condition_eval == std::vector<bool> { false } );
        CHECK( moved.reason == "move source" );
        CHECK( moved.by_radio );
        CHECK_FALSE( moved.debug_conditionals );
        CHECK_FALSE( moved.debug_effects );
        CHECK( moved.debug_ignore_conditionals );
        CHECK( moved.has_actor( false ) );
        CHECK( moved.has_actor( true ) );

        cata::lua_platform::dialogue::dialogue_session_ptr moved_session =
            cata::lua_platform::dialogue::begin_session(
                moved, runtime, world_generation );
        moved_session = cata::lua_platform::dialogue::session_for(
                            moved, "TALK_MOVE_SOURCE", runtime, world_generation );
        CHECK( moved_session->active_for(
                   "TALK_MOVE_SOURCE", runtime, world_generation, &moved ) );
    }

    SECTION( "move assignment" ) {
        dialogue source(
            std::make_unique<talker_topic>(), std::make_unique<talker_topic>() );
        source.topic_stack.emplace_back( "TALK_MOVE_ASSIGN" );
        source.reason = "assigned source";
        dialogue target(
            std::make_unique<talker_topic>(), std::make_unique<talker_topic>() );

        cata::lua_platform::dialogue::dialogue_session_ptr source_session =
            cata::lua_platform::dialogue::begin_session(
                source, runtime, world_generation );
        source_session = cata::lua_platform::dialogue::session_for(
                             source, "TALK_MOVE_ASSIGN", runtime, world_generation );
        cata::lua_platform::dialogue::context source_context(
            nullptr, source, "TALK_MOVE_ASSIGN", false,
            "dialogue context is stale", {}, source_session,
            runtime, world_generation );
        cata::lua_platform::dialogue::dialogue_session_ptr target_session =
            cata::lua_platform::dialogue::begin_session(
                target, runtime, world_generation );
        target_session = cata::lua_platform::dialogue::session_for(
                             target, "TALK_MOVE_TARGET", runtime, world_generation );
        cata::lua_platform::dialogue::context target_context(
            nullptr, target, "TALK_MOVE_TARGET", false,
            "dialogue context is stale", {}, target_session,
            runtime, world_generation );
        REQUIRE( source_context.valid() );
        REQUIRE( target_context.valid() );

        target = std::move( source );

        CHECK_FALSE( source_session->active() );
        CHECK_FALSE( target_session->active() );
        CHECK_FALSE( source_context.valid() );
        CHECK_FALSE( target_context.valid() );
        REQUIRE( source_context.validation_error() );
        REQUIRE( target_context.validation_error() );
        CHECK( source_context.validation_error()->code == "destroyed" );
        CHECK( target_context.validation_error()->code == "destroyed" );
        REQUIRE( target.topic_stack.size() == 1 );
        CHECK( target.topic_stack.front().id == "TALK_MOVE_ASSIGN" );
        CHECK( target.reason == "assigned source" );
        CHECK( target.has_actor( false ) );
        CHECK( target.has_actor( true ) );

        cata::lua_platform::dialogue::dialogue_session_ptr moved_session =
            cata::lua_platform::dialogue::begin_session(
                target, runtime, world_generation );
        moved_session = cata::lua_platform::dialogue::session_for(
                            target, "TALK_MOVE_ASSIGN", runtime, world_generation );
        CHECK( moved_session->active_for(
                   "TALK_MOVE_ASSIGN", runtime, world_generation, &target ) );
    }
}

#endif // CATA_ENABLE_LUA_PLATFORM
