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
#include "domains/systems/overmapbuffer.h"

static const efftype_id effect_bleed( "bleed" );
static const itype_id itype_rock( "rock" );
static const mtype_id mon_zombie( "mon_zombie" );
static const ter_str_id ter_t_floor( "t_floor" );

class vehicle;

TEST_CASE( "lua_platform_dialogue_effect_condition_uses_native_reason_body_part",
           "[lua][platform][dialogue][effects][semantic]" )
{
    cata::lua_platform::clear_active_runtimes();
    clear_map_without_vision();
    on_out_of_scope cleanup( []() {
        cata::lua_platform::clear_active_runtimes();
        clear_map_without_vision();
    } );
    map &here = get_map();
    avatar buyer;
    buyer.bind_world( &g->runtime() );
    buyer.normalize();
    ccb::domains::character::setID( buyer,  character_id( 1576 ), true );
    buyer.setpos( here, tripoint_bub_ms( 60, 60, 0 ) );
    npc seller;
    seller.bind_world( &g->runtime() );
    seller.normalize();
    ccb::domains::character::setID( seller,  character_id( 1577 ), true );
    seller.spawn_at_precise( here.get_abs( tripoint_bub_ms( 61, 60, 0 ) ) );
    seller.add_effect( effect_bleed, 10_turns,
                       bodypart_id( "arm_l" ), false, 1 );
    cata::lua_platform::register_npc_handle_identity( seller );
    on_out_of_scope retire_seller_identity( [&]() {
        cata::lua_platform::retire_npc_handle_identity( seller );
    } );

    sol::state lua;
    const std::shared_ptr<cata::lua_platform::runtime> owner_runtime =
        cata::lua_platform::make_runtime( "dialogue_effect_condition", 94, lua, {}, &g->runtime() );
    on_out_of_scope runtime_cleanup( []() {
        cata::lua_platform::clear_active_runtimes();
    } );
    cata::lua_platform::set_active_runtimes( { owner_runtime } );
    cata::lua_platform::runtime_world_ready( true, &g->runtime() );
    const cata::lua_platform::game_handle_runtime runtime_identity =
        cata::lua_platform::detail::runtime_handle_identity( owner_runtime );
    const std::size_t world_generation =
        cata::lua_platform::runtime_world_generation();
    dialogue conversation( get_talker_for( buyer ), get_talker_for( seller ) );
    const cata::lua_platform::dialogue::dialogue_session_ptr session =
        cata::lua_platform::dialogue::begin_session(
            conversation, runtime_identity, world_generation );
    const cata::lua_platform::dialogue::dialogue_session_ptr topic_session =
        cata::lua_platform::dialogue::session_for(
            conversation, "TALK_CCB_EFFECT_CONDITION", runtime_identity,
            world_generation );
    REQUIRE( topic_session == session );
    cata::lua_platform::dialogue::context context(
        lua.lua_state(), conversation, "TALK_CCB_EFFECT_CONDITION", false,
        "dialogue context is stale", {}, topic_session, runtime_identity,
        world_generation );
    const talk_predicate native_condition = dialogue_data::has_effect(
        str_or_var( std::string( "bleed" ) ), dbl_or_var( 0.0 ),
        str_or_var( std::string() ), true );
    const cata::lua_platform::script_game_id bleed_id( "effect", "bleed" );
    for( const auto &[reason, expected] : std::vector<std::pair<std::string, bool>> {
    { "arm_l", true }, { "leg_l", false },
    { "unknown_dialogue_reason", false }, { "", false }
} ) {
        conversation.reason = reason;
        bool native_result = false;
        const std::string native_diagnostic = capture_debugmsg_during( [&]() {
            native_result = native_condition( conversation );
        } );
        CHECK( native_result == expected );
        bool platform_result = false;
        const std::string platform_diagnostic = capture_debugmsg_during( [&]() {
            platform_result = context.has_interlocutor_effect( bleed_id );
        } );
        CHECK( platform_result == expected );
        if( reason != "unknown_dialogue_reason" ) {
            CHECK( native_diagnostic.empty() );
            CHECK( platform_diagnostic.empty() );
        } else {
            CHECK( native_diagnostic.find( "invalid body part id" ) != std::string::npos );
            CHECK( ( platform_diagnostic.empty() ||
                     platform_diagnostic.find( "invalid body part id" ) != std::string::npos ) );
        }
    }
    cata::lua_platform::dialogue::end_session( conversation );
}
TEST_CASE( "lua_platform_dialogue_kind_conditions_match_native_context_identities",
           "[lua][platform][dialogue][conditions][semantic]" )
{
    clear_map_without_vision();
    cata::lua_platform::clear_active_runtimes();
    sol::state lua;
    lua.open_libraries( sol::lib::base );
    sol::table ccb = lua.create_table();
    const std::shared_ptr<cata::lua_platform::runtime> runtime_owner =
        cata::lua_platform::make_runtime( "dialogue_kind_conditions", 95, lua, {}, &g->runtime() );
    on_out_of_scope cleanup( []() {
        cata::lua_platform::clear_active_runtimes();
        cata::lua_platform::dialogue::retire_all_sessions();
        clear_map_without_vision();
    } );
    cata::lua_platform::install_runtime_api( runtime_owner, lua, ccb );
    lua["ccb"] = ccb;
    cata::lua_platform::set_active_runtimes( { runtime_owner } );
    cata::lua_platform::runtime_world_ready( true, &g->runtime() );
    const cata::lua_platform::game_handle_runtime runtime =
        cata::lua_platform::detail::runtime_handle_identity( runtime_owner );
    const std::size_t world_generation =
        cata::lua_platform::runtime_world_generation();

    const sol::protected_function_result predicate_setup = lua.safe_script( R"(
        local identity = {
            u_is_avatar = { "speaker", "creature", { "avatar" } },
            u_is_npc = { "speaker", "creature", { "npc" } },
            u_is_character = { "speaker", "creature", { "avatar", "character", "npc" } },
            u_is_monster = { "speaker", "creature", { "monster" } },
            u_is_item = { "speaker", "item", {} },
            u_is_furniture = { "speaker", "computer", {} },
            u_is_vehicle = { "speaker", "vehicle", {} },
            npc_is_avatar = { "interlocutor", "creature", { "avatar" } },
            npc_is_npc = { "interlocutor", "creature", { "npc" } },
            npc_is_character = { "interlocutor", "creature", { "avatar", "character", "npc" } },
            npc_is_monster = { "interlocutor", "creature", { "monster" } },
            npc_is_item = { "interlocutor", "item", {} },
            npc_is_furniture = { "interlocutor", "computer", {} },
            npc_is_vehicle = { "interlocutor", "vehicle", {} },
        }
        return function(context, condition)
            if not context:valid() then return false end
            local expected = identity[condition]
            if expected == nil then return false end
            local actor = context[expected[1]](context)
            if actor == nil or actor.kind ~= expected[2] then return false end
            if #expected[3] == 0 then return true end
            for _, subtype in ipairs(expected[3]) do
                if actor.subtype == subtype then return true end
            end
            return false
        end
    )", sol::script_pass_on_error );
    REQUIRE( predicate_setup.valid() );
    const sol::protected_function lua_identity_matches =
        predicate_setup.get<sol::protected_function>();

    map &here = get_map();
    avatar speaker;
    speaker.bind_world( &g->runtime() );
    speaker.normalize();
    ccb::domains::character::setID( speaker,  character_id( 1580 ), true );
    speaker.setpos( here, tripoint_bub_ms( 60, 60, 0 ) );
    npc interlocutor;
    interlocutor.bind_world( &g->runtime() );
    interlocutor.normalize();
    ccb::domains::character::setID( interlocutor,  character_id( 1581 ), true );
    interlocutor.spawn_at_precise( here.get_abs( tripoint_bub_ms( 61, 60, 0 ) ) );
    monster creature( mon_zombie );
    creature.bind_world( &g->runtime() );
    creature.set_hp( 1 );
    avatar item_owner;
    item_owner.bind_world( &g->runtime() );
    item_owner.normalize();
    ccb::domains::character::setID( item_owner,  character_id( 1582 ), true );
    item_owner.setpos( here, tripoint_bub_ms( 62, 60, 0 ) );
    item &native_item = item_owner.inventory_state().inv->add_item(
                            item( itype_rock, calendar::turn_zero ),
                            false, false, false );
    item_location native_item_location( item_owner, &native_item );
    REQUIRE( native_item_location );
    computer terminal( "Platform identity test", 0, here,
                       tripoint_bub_ms( 63, 60, 0 ) );
    const tripoint_bub_ms vehicle_pos( 64, 60, 0 );
    here.ter_set( vehicle_pos, ter_t_floor.id() );
    vehicle *native_vehicle = here.add_vehicle(
                                  vehicle_prototype_test_shopping_cart, vehicle_pos,
                                  0_degrees, 0, veh_spawn_status::UNDAMAGED );
    REQUIRE( native_vehicle != nullptr );

    const std::string topic = "TALK_CCB_NATIVE_KIND_TEST";
    using dialogue_context = cata::lua_platform::dialogue::context;
    const dialogue_context::actor_converter convert_actor =
    [&runtime_owner]( const cata::lua_platform::native_callback_talker & actor ) {
        return cata::lua_platform::detail::platform_callback_talker_to_lua(
                   *runtime_owner, actor );
    };
    const auto check_slot = [&]( dialogue & conversation, const bool interlocutor_slot,
    const std::string & expected_kind ) {
        cata::lua_platform::dialogue::dialogue_session_ptr session =
            cata::lua_platform::dialogue::begin_session(
                conversation, runtime, world_generation );
        REQUIRE( session );
        session =
            cata::lua_platform::dialogue::session_for(
                conversation, topic, runtime, world_generation );
        REQUIRE( session );
        dialogue_context context( lua.lua_state(), conversation, topic, false,
                                  "dialogue context is stale", convert_actor, session,
                                  runtime, world_generation );
        REQUIRE( context.valid() );
        cata::lua_platform::detail::callback_scope callback( *runtime_owner );
        CHECK( context.has_speaker() == conversation.has_alpha );
        CHECK( context.has_interlocutor() == conversation.has_beta );
        CHECK( ( interlocutor_slot ? conversation.has_beta : conversation.has_alpha ) );
        CHECK( dialogue_data::conversation_state( "has_speaker" )( conversation ) ==
               conversation.has_alpha );
        const cata::lua_platform::native_callback_talker &snapshot =
            interlocutor_slot ? session->interlocutor_snapshot() :
            session->speaker_snapshot();
        REQUIRE( snapshot.present );
        CHECK( snapshot.kind == expected_kind );

        const sol::object lua_actor = interlocutor_slot ?
                                      context.interlocutor() : context.speaker();
        REQUIRE( lua_actor.get_type() != sol::type::nil );
        if( expected_kind == "computer" ) {
            REQUIRE( lua_actor.is<sol::table>() );
            CHECK( lua_actor.as<sol::table>()["kind"].get<std::string>() == "computer" );
        } else {
            REQUIRE( lua_actor.is<cata::lua_platform::game_handle>() );
            const cata::lua_platform::game_handle &handle =
                lua_actor.as<cata::lua_platform::game_handle>();
            const std::string expected_handle_kind =
                expected_kind == "avatar" || expected_kind == "npc" ||
                expected_kind == "monster" ? "creature" : expected_kind;
            CHECK( handle.kind_name() == expected_handle_kind );
            CHECK( handle.subtype_name() == expected_kind );
        }

        const auto eval_native_kind = [&]( const std::string & kind_name ) -> bool {
            if( kind_name == "avatar" ) {
                return dialogue_data::actor_state( "is_avatar", interlocutor_slot )( conversation );
            }
            if( kind_name == "npc" ) {
                return dialogue_data::actor_state( "is_npc", interlocutor_slot )( conversation );
            }
            if( kind_name == "character" ) {
                return dialogue_data::actor_state( "is_character", interlocutor_slot )( conversation );
            }
            const const_talker *const actor = conversation.const_actor( interlocutor_slot );
            if( actor == nullptr ) {
                return false;
            }
            if( kind_name == "monster" ) {
                return actor->get_const_monster() != nullptr;
            }
            if( kind_name == "item" ) {
                return actor->get_const_item() != nullptr;
            }
            if( kind_name == "furniture" ) {
                return actor->get_const_computer() != nullptr;
            }
            if( kind_name == "vehicle" ) {
                return actor->get_const_vehicle() != nullptr;
            }
            return false;
        };
        const std::string prefix = interlocutor_slot ? "npc_is_" : "u_is_";
        const auto native_matches = [&]( const std::string & kind_name,
        const bool expected ) {
            const bool native_result = eval_native_kind( kind_name );
            const sol::protected_function_result lua_result =
                lua_identity_matches( &context, prefix + kind_name );
            REQUIRE( lua_result.valid() );
            CHECK( lua_result.get<bool>() == native_result );
            CHECK( native_result == expected );
        };
        native_matches( "avatar", expected_kind == "avatar" );
        native_matches( "npc", expected_kind == "npc" );
        native_matches( "character",
                        expected_kind == "avatar" || expected_kind == "npc" );
        native_matches( "monster", expected_kind == "monster" );
        native_matches( "item", expected_kind == "item" );
        native_matches( "furniture", expected_kind == "computer" );
        native_matches( "vehicle", expected_kind == "vehicle" );
        cata::lua_platform::dialogue::end_session( conversation );
    };

    dialogue avatar_npc( get_talker_for( speaker ), get_talker_for( interlocutor ) );
    check_slot( avatar_npc, false, "avatar" );
    check_slot( avatar_npc, true, "npc" );

    dialogue npc_avatar( get_talker_for( interlocutor ), get_talker_for( speaker ) );
    check_slot( npc_avatar, false, "npc" );
    check_slot( npc_avatar, true, "avatar" );

    dialogue monster_computer(
        std::make_unique<talker_monster>( &creature ),
        std::make_unique<talker_furniture>( &terminal ) );
    check_slot( monster_computer, false, "monster" );
    check_slot( monster_computer, true, "computer" );

    dialogue avatar_monster(
        get_talker_for( speaker ),
        std::make_unique<talker_monster>( &creature ) );
    check_slot( avatar_monster, false, "avatar" );
    check_slot( avatar_monster, true, "monster" );

    dialogue computer_npc(
        std::make_unique<talker_furniture>( &terminal ),
        get_talker_for( interlocutor ) );
    check_slot( computer_npc, false, "computer" );
    check_slot( computer_npc, true, "npc" );

    dialogue item_avatar(
        std::make_unique<talker_item>( &native_item_location ),
        get_talker_for( speaker ) );
    check_slot( item_avatar, false, "item" );
    check_slot( item_avatar, true, "avatar" );

    dialogue avatar_item(
        get_talker_for( speaker ),
        std::make_unique<talker_item>( &native_item_location ) );
    check_slot( avatar_item, false, "avatar" );
    check_slot( avatar_item, true, "item" );

    dialogue vehicle_avatar(
        std::make_unique<talker_vehicle>( native_vehicle ),
        get_talker_for( speaker ) );
    check_slot( vehicle_avatar, false, "vehicle" );
    check_slot( vehicle_avatar, true, "avatar" );

    dialogue avatar_vehicle(
        get_talker_for( speaker ),
        std::make_unique<talker_vehicle>( native_vehicle ) );
    check_slot( avatar_vehicle, false, "avatar" );
    check_slot( avatar_vehicle, true, "vehicle" );

    dialogue missing_interlocutor(
        get_talker_for( speaker ), std::unique_ptr<talker>() );
    cata::lua_platform::dialogue::dialogue_session_ptr missing_session =
        cata::lua_platform::dialogue::begin_session(
            missing_interlocutor, runtime, world_generation );
    REQUIRE( missing_session );
    missing_session =
        cata::lua_platform::dialogue::session_for(
            missing_interlocutor, topic, runtime, world_generation );
    REQUIRE( missing_session );
    dialogue_context missing_context(
        lua.lua_state(), missing_interlocutor, topic, false,
        "dialogue context is stale", convert_actor, missing_session, runtime,
        world_generation );
    REQUIRE( missing_context.valid() );
    CHECK( missing_context.has_speaker() );
    CHECK_FALSE( missing_context.has_interlocutor() );
    CHECK_FALSE( missing_interlocutor.has_beta );
    CHECK( missing_interlocutor.has_alpha );
    CHECK( dialogue_data::conversation_state( "has_speaker" )( missing_interlocutor ) );
    cata::lua_platform::dialogue::end_session( missing_interlocutor );
}
TEST_CASE( "lua_platform_dialogue_safe_space_query_matches_native_beta_condition",
           "[lua][platform][dialogue][runtime][semantic]" )
{
    cata::lua_platform::clear_active_runtimes();
    sol::state owner_lua;
    sol::table ccb = owner_lua.create_table();
    const std::shared_ptr<cata::lua_platform::runtime> owner_runtime =
        cata::lua_platform::make_runtime( "dialogue_safe_space", 84, owner_lua, {}, &g->runtime() );
    const on_out_of_scope cleanup( []() {
        cata::lua_platform::clear_active_runtimes();
    } );
    cata::lua_platform::install_runtime_api( owner_runtime, owner_lua, ccb );
    owner_lua["services"] = ccb["services"];
    owner_lua.script( R"(
        observed_safe_space_context_valid = false
        observed_safe_space_beta_kind = ""
        observed_safe_space_beta_subtype = ""
        observed_safe_space_value = false
        function dialogue_safe_space_condition(context)
            if not context:valid() then return false end
            observed_safe_space_context_valid = true
            local beta = context:interlocutor()
            if beta == nil then return false end
            if beta.kind == "creature" and not beta:is_valid() then return false end
            observed_safe_space_beta_kind = beta.kind
            observed_safe_space_beta_subtype = beta.subtype or ""
            observed_safe_space_value = context:interlocutor_at_safe_space()
            return observed_safe_space_value
        end
    )" );

    sol::table response = owner_lua.create_table();
    response["text"] = "Only available in a safe space";
    response["condition"] = owner_lua["dialogue_safe_space_condition"];
    sol::table responses = owner_lua.create_table();
    responses[1] = response;
    sol::table descriptor = owner_lua.create_table();
    descriptor["id"] = "TALK_CCB_SAFE_SPACE_QUERY";
    descriptor["dynamic_line"] = "Safe-space beta query test";
    descriptor["responses"] = responses;
    const sol::table dialogue_api = ccb["dialogue"];
    const sol::protected_function register_topic = dialogue_api["register_topic"];
    const sol::protected_function_result registered =
        register_topic( descriptor );
    REQUIRE( registered.valid() );

    avatar speaker;
    speaker.bind_world( &g->runtime() );
    speaker.normalize();
    ccb::domains::character::setID( speaker,  character_id( 1384 ), true );
    npc interlocutor;
    interlocutor.bind_world( &g->runtime() );
    interlocutor.normalize();
    ccb::domains::character::setID( interlocutor,  character_id( 1385 ), true );
    cata::lua_platform::register_npc_handle_identity( interlocutor );
    const on_out_of_scope retire_interlocutor( [&]() {
        cata::lua_platform::retire_npc_handle_identity( interlocutor );
    } );

    cata::lua_platform::set_active_runtimes( { owner_runtime } );
    cata::lua_platform::runtime_world_ready( true, &g->runtime() );
    dialogue conversation( get_talker_for( speaker ), get_talker_for( interlocutor ) );
    const cata::lua_platform::game_handle_runtime runtime_identity =
        cata::lua_platform::detail::runtime_handle_identity( owner_runtime );
    const std::size_t world_generation =
        cata::lua_platform::runtime_world_generation();
    cata::lua_platform::dialogue::begin_session(
        conversation, runtime_identity, world_generation );
    conversation.gen_responses( talk_topic( "TALK_CCB_SAFE_SPACE_QUERY" ) );

    overmapbuffer *const overmaps = g != nullptr ? g->runtime().overmaps() : nullptr;
    const auto is_dialogue_actor_safe = [&]( const dialogue & conv, const bool is_npc ) -> bool {
        const bool has_actor = is_npc ? conv.has_beta : conv.has_alpha;
        const const_talker *const actor = has_actor ? conv.const_actor( is_npc ) : nullptr;
        return overmaps != nullptr && actor != nullptr &&
               overmaps->is_safe( actor->pos_abs_omt() ) && actor->is_safe();
    };
    const bool native_safe_space = is_dialogue_actor_safe( conversation, true );
    CHECK( is_dialogue_actor_safe( conversation, false ) == native_safe_space );
    CHECK( owner_lua["observed_safe_space_context_valid"].get<bool>() );
    CHECK( owner_lua["observed_safe_space_beta_kind"].get<std::string>() ==
           "creature" );
    CHECK( owner_lua["observed_safe_space_beta_subtype"].get<std::string>() ==
           "npc" );
    CHECK( owner_lua["observed_safe_space_value"].get<bool>() ==
           native_safe_space );
    CHECK( conversation.responses.size() == ( native_safe_space ? 1U : 0U ) );
    cata::lua_platform::dialogue::end_session( conversation );

    dialogue non_character_conversation(
        std::make_unique<talker_topic>(), std::make_unique<talker_topic>() );
    non_character_conversation.bind_world( &g->runtime() );
    cata::lua_platform::dialogue::begin_session(
        non_character_conversation, runtime_identity, world_generation );
    non_character_conversation.gen_responses(
        talk_topic( "TALK_CCB_SAFE_SPACE_QUERY" ) );
    const bool native_non_character_safe_space =
        is_dialogue_actor_safe( non_character_conversation, true );
    CHECK( owner_lua["observed_safe_space_beta_kind"].get<std::string>() !=
           "creature" );
    CHECK( owner_lua["observed_safe_space_beta_subtype"].get<std::string>().empty() );
    CHECK( owner_lua["observed_safe_space_value"].get<bool>() ==
           native_non_character_safe_space );
    CHECK( non_character_conversation.responses.size() ==
           ( native_non_character_safe_space ? 1U : 0U ) );
    cata::lua_platform::dialogue::end_session( non_character_conversation );
}

#endif // CATA_ENABLE_LUA_PLATFORM
