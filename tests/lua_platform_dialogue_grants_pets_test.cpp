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
#include "domains/dialogue/dialogue_internal.h"

static const efftype_id effect_pacified( "pacified" );
static const efftype_id effect_pet( "pet" );
static const efftype_id effect_sold_pet( "sold_pet" );
static const itype_id itype_debug_backpack( "debug_backpack" );
static const mtype_id mon_dog( "mon_dog" );
static const ter_str_id ter_t_floor( "t_floor" );
static const ter_str_id ter_t_wall( "t_wall" );

namespace
{
class platform_dialogue_silent_npc_talker : public talker_npc
{
    public:
        explicit platform_dialogue_silent_npc_talker( npc *const subject ) :
            talker_character_const( subject ), talker_npc_const( subject ),
            talker_character( subject ), talker_npc( subject ) {}

        std::string disp_name() const override {
            return {};
        }
};

class platform_dialogue_reject_pet_purchase_talker : public talker_character
{
    public:
        explicit platform_dialogue_reject_pet_purchase_talker( Character *subject ) :
            talker_character_const( subject ),
            talker_character( subject ) {}

        bool buy_monster( talker &seller, const mtype_id &, int, int, bool,
                          const translation & ) override {
            ++purchase_calls;
            sold_pet_was_present_before_purchase = seller.has_effect(
                    effect_sold_pet, bodypart_str_id::NULL_ID() );
            return false;
        }

        int purchase_calls = 0;
        bool sold_pet_was_present_before_purchase = false;
};
} // namespace

TEST_CASE( "lua_platform_dialogue_item_grant_matches_native_talk_effect",
           "[lua][platform][dialogue][items][semantic]" )
{
    cata::lua_platform::clear_active_runtimes();
    clear_map_without_vision();
    on_out_of_scope cleanup( []() {
        cata::lua_platform::clear_active_runtimes();
        clear_map_without_vision();
    } );

    map &here = get_map();
    avatar native_speaker;
    native_speaker.bind_world( &g->runtime() );
    native_speaker.normalize();
    ccb::domains::character::setID( native_speaker,  character_id( 1550 ), true );
    native_speaker.setpos( here, tripoint_bub_ms( 60, 60, 0 ) );
    avatar platform_speaker;
    platform_speaker.bind_world( &g->runtime() );
    platform_speaker.normalize();
    ccb::domains::character::setID( platform_speaker,  character_id( 1551 ), true );
    platform_speaker.setpos( here, tripoint_bub_ms( 65, 60, 0 ) );
    REQUIRE( native_speaker.wear_item( item( itype_debug_backpack ), false ).has_value() );
    REQUIRE( platform_speaker.wear_item( item( itype_debug_backpack ), false ).has_value() );
    npc native_interlocutor;
    native_interlocutor.bind_world( &g->runtime() );
    native_interlocutor.normalize();
    ccb::domains::character::setID( native_interlocutor,  character_id( 1552 ), true );
    native_interlocutor.spawn_at_precise( here.get_abs( tripoint_bub_ms( 61, 60, 0 ) ) );
    npc platform_interlocutor;
    platform_interlocutor.bind_world( &g->runtime() );
    platform_interlocutor.normalize();
    ccb::domains::character::setID( platform_interlocutor,  character_id( 1553 ), true );
    platform_interlocutor.spawn_at_precise( here.get_abs( tripoint_bub_ms( 66, 60, 0 ) ) );
    cata::lua_platform::register_npc_handle_identity( native_interlocutor );
    cata::lua_platform::register_npc_handle_identity( platform_interlocutor );
    on_out_of_scope retire_npc_identities( [&]() {
        cata::lua_platform::retire_npc_handle_identity( native_interlocutor );
        cata::lua_platform::retire_npc_handle_identity( platform_interlocutor );
    } );

    constexpr std::string_view topic_id = "TALK_CCB_ITEM_GRANT";
    constexpr std::string_view item_id = "bottle_plastic";
    const itype_id native_item_type{ std::string( item_id ) };
    REQUIRE( native_item_type.is_valid() );
    REQUIRE_FALSE( item::count_by_charges( native_item_type ) );

    dialogue native_conversation(
        get_talker_for( native_speaker ),
        std::make_unique<platform_dialogue_silent_npc_talker>(
            &native_interlocutor ) );
    ccb::internal::dialogue_split::receive_item(
        native_item_type, 1, itype_id(), native_conversation, false, {} );

    sol::state owner_lua;
    sol::table ccb = owner_lua.create_table();
    const std::shared_ptr<cata::lua_platform::runtime> owner_runtime =
        cata::lua_platform::make_runtime( "dialogue_item_grant", 92, owner_lua, {}, &g->runtime() );
    on_out_of_scope runtime_cleanup( []() {
        cata::lua_platform::clear_active_runtimes();
    } );
    cata::lua_platform::install_runtime_api( owner_runtime, owner_lua, ccb );
    owner_lua["ccb"] = ccb;
    owner_lua.script( R"(
        local services = ccb.services
        function grant_native_item(context, trial_success)
            if not trial_success or not context:valid() then return end
            saved_item_grant_context = context
            context:grant_item_to_speaker(services.types.id("item", "bottle_plastic"))
        end
        function item_grant_context_is_valid()
            return saved_item_grant_context:valid()
        end
        function reuse_item_grant_context()
            saved_item_grant_context:grant_item_to_speaker(
                services.types.id("item", "bottle_plastic"))
        end
    )" );
    sol::table response = owner_lua.create_table();
    response["text"] = "Receive a plastic bottle";
    response["on_action"] = owner_lua["grant_native_item"];
    sol::table responses = owner_lua.create_table();
    responses[1] = response;
    sol::table descriptor = owner_lua.create_table();
    descriptor["id"] = std::string( topic_id );
    descriptor["dynamic_line"] = "Item grant semantic test";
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
        get_talker_for( platform_speaker ),
        std::make_unique<platform_dialogue_silent_npc_talker>(
            &platform_interlocutor ) );
    const cata::lua_platform::dialogue::dialogue_session_ptr session =
        cata::lua_platform::dialogue::begin_session(
            platform_conversation, runtime_identity, world_generation );
    platform_conversation.gen_responses( talk_topic( std::string( topic_id ) ) );
    REQUIRE( platform_conversation.responses.size() == 1 );

    cata::lua_platform::dialogue::context outside_action(
        owner_lua.lua_state(), platform_conversation, std::string( topic_id ), true,
        "dialogue context is stale", {}, session, runtime_identity,
        world_generation );
    CHECK_THROWS( outside_action.grant_item_to_speaker(
                      cata::lua_platform::script_game_id(
                          "item", std::string( item_id ) ) ) );
    CHECK_FALSE( platform_speaker.has_amount( native_item_type, 1 ) );

    platform_conversation.responses.front().success.apply( platform_conversation );
    CHECK( native_speaker.has_amount( native_item_type, 1 ) );
    CHECK( platform_speaker.has_amount( native_item_type, 1 ) );
    CHECK_FALSE( native_interlocutor.has_amount( native_item_type, 1 ) );
    CHECK_FALSE( platform_interlocutor.has_amount( native_item_type, 1 ) );
    const sol::protected_function context_valid =
        owner_lua["item_grant_context_is_valid"];
    const sol::protected_function_result stale_context = context_valid();
    REQUIRE( stale_context.valid() );
    CHECK_FALSE( stale_context.get<bool>() );
    const sol::protected_function reuse_context =
        owner_lua["reuse_item_grant_context"];
    const sol::protected_function_result rejected_reuse = reuse_context();
    CHECK_FALSE( rejected_reuse.valid() );
    cata::lua_platform::dialogue::end_session( platform_conversation );
}
TEST_CASE( "lua_platform_dialogue_purchase_pet_matches_native_talk_effect",
           "[lua][platform][dialogue][pets][semantic]" )
{
    cata::lua_platform::clear_active_runtimes();
    clear_map_without_vision();
    on_out_of_scope cleanup( []() {
        cata::lua_platform::clear_active_runtimes();
        g->clear_zombies();
        clear_map_without_vision();
    } );

    map &here = get_map();
    avatar native_buyer;
    native_buyer.bind_world( &g->runtime() );
    native_buyer.normalize();
    ccb::domains::character::setID( native_buyer,  character_id( 1570 ), true );
    native_buyer.setpos( here, tripoint_bub_ms( 60, 60, 0 ) );
    npc native_seller;
    native_seller.bind_world( &g->runtime() );
    native_seller.normalize();
    ccb::domains::character::setID( native_seller,  character_id( 1571 ), true );
    native_seller.spawn_at_precise( here.get_abs( tripoint_bub_ms( 61, 60, 0 ) ) );
    avatar platform_buyer;
    platform_buyer.bind_world( &g->runtime() );
    platform_buyer.normalize();
    ccb::domains::character::setID( platform_buyer,  character_id( 1572 ), true );
    platform_buyer.setpos( here, tripoint_bub_ms( 60, 60, 0 ) );
    npc platform_seller;
    platform_seller.bind_world( &g->runtime() );
    platform_seller.normalize();
    ccb::domains::character::setID( platform_seller,  character_id( 1573 ), true );
    platform_seller.spawn_at_precise( here.get_abs( tripoint_bub_ms( 61, 60, 0 ) ) );
    cata::lua_platform::register_npc_handle_identity( platform_seller );
    on_out_of_scope retire_platform_seller( [&]() {
        cata::lua_platform::retire_npc_handle_identity( platform_seller );
    } );

    REQUIRE( mon_dog.is_valid() );
    REQUIRE( effect_pet.is_valid() );
    REQUIRE( effect_pacified.is_valid() );
    REQUIRE( effect_sold_pet.is_valid() );
    native_seller.opinion_of( native_buyer.getID() ).owed = 5000;
    platform_seller.opinion_of( platform_buyer.getID() ).owed = 5000;

    dialogue native_conversation(
        get_talker_for( native_buyer ), get_talker_for( native_seller ) );
    const talk_predicate native_can_buy =
    [has_sold = dialogue_data::has_effect(
                    str_or_var( std::string( "sold_pet" ) ), dbl_or_var( 0.0 ),
                    str_or_var( std::string( "bp_null" ) ), true )]( const const_dialogue & d ) {
        return !has_sold( d );
    };
    CHECK( native_can_buy( native_conversation ) );
    const auto native_purchase_pet = dialogue_action::purchase_pet(
        str_or_var( std::string( "mon_dog" ) ), dbl_or_var( 5000.0 ),
        dbl_or_var( 1.0 ), true, translation_or_var( no_translation( "" ) ) );
    const auto native_mark_sold = dialogue_action::add_effect(
        true, str_or_var( std::string( "sold_pet" ) ),
        duration_or_var( 24_hours ), str_or_var( std::string( "bp_null" ) ),
        false, false, dbl_or_var( 1.0 ) );
    talk_effect_t native_purchase;
    native_purchase.set_effect( talk_effect_fun_t( [native_purchase_pet]( dialogue & d ) {
        native_purchase_pet( d );
    } ) );
    native_purchase.set_effect( talk_effect_fun_t( [native_mark_sold]( dialogue & d ) {
        native_mark_sold( d );
    } ) );
    rng_set_engine_seed( 58163 );
    native_purchase.apply( native_conversation );

    std::vector<monster *> native_pets;
    for( monster &entry : g->all_monsters() ) {
        if( entry.type->id == mon_dog ) {
            native_pets.push_back( &entry );
        }
    }
    REQUIRE( native_pets.size() == 1 );
    const tripoint_bub_ms expected_position = native_pets.front()->pos_bub();
    const int expected_friendly = native_pets.front()->friendly;
    const bool expected_pet_permanent =
        native_pets.front()->get_effect( effect_pet ).is_permanent();
    const bool expected_pacified_permanent =
        native_pets.front()->get_effect( effect_pacified ).is_permanent();
    CHECK( native_pets.front()->friendly == -1 );
    CHECK( native_pets.front()->has_effect( effect_pet ) );
    CHECK( native_pets.front()->get_effect( effect_pet ).is_permanent() );
    CHECK( native_pets.front()->has_effect( effect_pacified ) );
    CHECK( native_pets.front()->get_effect( effect_pacified ).is_permanent() );
    CHECK( native_pets.front()->unique_name.empty() );
    CHECK( native_seller.opinion_of( native_buyer.getID() ).owed == 0 );
    CHECK( native_seller.has_effect( effect_sold_pet ) );
    CHECK( native_seller.get_effect_dur( effect_sold_pet ) == 24_hours );
    CHECK_FALSE( native_can_buy( native_conversation ) );

    g->clear_zombies();
    sol::state owner_lua;
    sol::table ccb = owner_lua.create_table();
    const std::shared_ptr<cata::lua_platform::runtime> owner_runtime =
        cata::lua_platform::make_runtime( "dialogue_pet_purchase", 93, owner_lua, {}, &g->runtime() );
    on_out_of_scope runtime_cleanup( []() {
        cata::lua_platform::clear_active_runtimes();
    } );
    cata::lua_platform::install_runtime_api( owner_runtime, owner_lua, ccb );
    owner_lua["ccb"] = ccb;
    owner_lua.script( R"(
        local services = ccb.services
        function can_buy_pet(context)
            return not context:has_interlocutor_effect(
                services.types.id("effect", "sold_pet"))
        end
        function purchase_pet_action(context, trial_success)
            if not trial_success or not context:valid() then return end
            purchase_result = context:purchase_pet(
                services.types.id("monster", "mon_dog"),
                { cost = 5000, pacified = true })
            local marked = services.effects.add(
                context:interlocutor(),
                services.types.id("effect", "sold_pet"),
                services.time.duration(86400, "turn"))
            if not marked.ok then error(marked.error.code) end
        end
    )" );
    sol::table response = owner_lua.create_table();
    response["text"] = "I'll have a dog.";
    response["condition"] = owner_lua["can_buy_pet"];
    response["on_action"] = owner_lua["purchase_pet_action"];
    sol::table responses = owner_lua.create_table();
    responses[1] = response;
    sol::table descriptor = owner_lua.create_table();
    descriptor["id"] = "TALK_CCB_PET_PURCHASE";
    descriptor["dynamic_line"] = "Choose a shelter pet.";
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
        get_talker_for( platform_buyer ),
        std::make_unique<platform_dialogue_silent_npc_talker>( &platform_seller ) );
    const cata::lua_platform::dialogue::dialogue_session_ptr session =
        cata::lua_platform::dialogue::begin_session(
            platform_conversation, runtime_identity, world_generation );
    platform_conversation.gen_responses(
        talk_topic( "TALK_CCB_PET_PURCHASE" ) );
    REQUIRE( platform_conversation.responses.size() == 1 );
    REQUIRE( platform_conversation.response_condition_eval.size() == 1 );
    CHECK( platform_conversation.response_condition_eval.front() );

    rng_set_engine_seed( 58163 );
    platform_conversation.responses.front().success.apply( platform_conversation );
    REQUIRE( owner_lua["purchase_result"].valid() );
    CHECK( owner_lua["purchase_result"].get<bool>() );
    CHECK( platform_seller.opinion_of( platform_buyer.getID() ).owed == 0 );
    CHECK( platform_seller.has_effect( effect_sold_pet ) );
    CHECK( platform_seller.get_effect_dur( effect_sold_pet ) == 24_hours );

    std::vector<monster *> platform_pets;
    for( monster &entry : g->all_monsters() ) {
        if( entry.type->id == mon_dog ) {
            platform_pets.push_back( &entry );
        }
    }
    REQUIRE( platform_pets.size() == 1 );
    CHECK( platform_pets.front()->pos_bub() == expected_position );
    CHECK( platform_pets.front()->friendly == expected_friendly );
    CHECK( platform_pets.front()->has_effect( effect_pet ) );
    CHECK( platform_pets.front()->get_effect( effect_pet ).is_permanent() ==
           expected_pet_permanent );
    CHECK( platform_pets.front()->has_effect( effect_pacified ) );
    CHECK( platform_pets.front()->get_effect( effect_pacified ).is_permanent() ==
           expected_pacified_permanent );
    CHECK( platform_pets.front()->unique_name.empty() );
    cata::lua_platform::dialogue::end_session( platform_conversation );
}
TEST_CASE( "lua_platform_dialogue_pet_purchase_false_result_keeps_native_effect_tail",
           "[lua][platform][dialogue][pets][semantic]" )
{
    clear_map_without_vision();
    on_out_of_scope cleanup( []() {
        g->clear_zombies();
        clear_map_without_vision();
    } );
    map &here = get_map();
    avatar buyer;
    buyer.bind_world( &g->runtime() );
    buyer.normalize();
    ccb::domains::character::setID( buyer,  character_id( 1574 ), true );
    buyer.setpos( here, tripoint_bub_ms( 60, 60, 0 ) );
    npc seller;
    seller.bind_world( &g->runtime() );
    seller.normalize();
    ccb::domains::character::setID( seller,  character_id( 1575 ), true );
    seller.spawn_at_precise( here.get_abs( tripoint_bub_ms( 61, 60, 0 ) ) );

    auto rejecting_buyer = std::make_unique<platform_dialogue_reject_pet_purchase_talker>(
                               &buyer );
    platform_dialogue_reject_pet_purchase_talker *const buyer_talker =
        rejecting_buyer.get();
    dialogue conversation(
        std::move( rejecting_buyer ), get_talker_for( seller ) );
    const auto purchase_step = dialogue_action::purchase_pet(
        str_or_var( std::string( "mon_dog" ) ), dbl_or_var( 5000.0 ),
        dbl_or_var( 1.0 ), true, translation_or_var( no_translation( "" ) ) );
    const auto mark_sold_step = dialogue_action::add_effect(
        true, str_or_var( std::string( "sold_pet" ) ),
        duration_or_var( 24_hours ), str_or_var( std::string( "bp_null" ) ),
        false, false, dbl_or_var( 1.0 ) );
    talk_effect_t ordered_effects;
    ordered_effects.set_effect( talk_effect_fun_t( [purchase_step]( dialogue & d ) {
        purchase_step( d );
    } ) );
    ordered_effects.set_effect( talk_effect_fun_t( [mark_sold_step]( dialogue & d ) {
        mark_sold_step( d );
    } ) );
    ordered_effects.apply( conversation );

    CHECK( buyer_talker->purchase_calls == 1 );
    CHECK_FALSE( buyer_talker->sold_pet_was_present_before_purchase );
    CHECK( seller.has_effect( effect_sold_pet ) );
    CHECK( seller.get_effect_dur( effect_sold_pet ) == 24_hours );
}
TEST_CASE( "lua_platform_dialogue_pet_purchase_keeps_partial_placement_success",
           "[lua][platform][dialogue][pets][semantic]" )
{
    clear_map_without_vision();
    g->clear_zombies();
    on_out_of_scope cleanup( []() {
        g->clear_zombies();
        clear_map_without_vision();
    } );
    map &here = get_map();
    const tripoint_bub_ms center( 60, 60, 0 );
    const tripoint_bub_ms only_open = center + tripoint_rel_ms( 1, 0, 0 );
    REQUIRE( ter_t_wall.is_valid() );
    REQUIRE( ter_t_floor.is_valid() );
    for( int x = center.x() - 3; x <= center.x() + 3; ++x ) {
        for( int y = center.y() - 3; y <= center.y() + 3; ++y ) {
            here.ter_set( tripoint_bub_ms( x, y, center.z() ), ter_t_wall );
        }
    }
    here.ter_set( only_open, ter_t_floor );
    avatar buyer;
    buyer.bind_world( &g->runtime() );
    buyer.normalize();
    buyer.setpos( here, center );
    npc seller;
    seller.bind_world( &g->runtime() );
    seller.normalize();
    talker_avatar native_buyer( &buyer );
    talker_npc native_seller( &seller );

    const bool result = native_buyer.buy_monster(
                            native_seller, mon_dog, 0, 2, true,
                            no_translation( "" ) );
    CHECK( result );
    std::vector<monster *> placed;
    for( monster &entry : g->all_monsters() ) {
        placed.push_back( &entry );
    }
    REQUIRE( placed.size() == 1 );
    CHECK( placed.front()->type->id == mon_dog );
    CHECK( placed.front()->friendly == -1 );
    CHECK( placed.front()->has_effect( effect_pet ) );
    CHECK( placed.front()->has_effect( effect_pacified ) );
    CHECK( placed.front()->unique_name.empty() );
}
TEST_CASE( "lua_platform_dialogue_pet_purchase_requires_interlocutor",
           "[lua][platform][dialogue][pets][contract]" )
{
    cata::lua_platform::clear_active_runtimes();
    on_out_of_scope cleanup( []() {
        cata::lua_platform::clear_active_runtimes();
    } );
    sol::state lua;
    const std::shared_ptr<cata::lua_platform::runtime> owner_runtime =
        cata::lua_platform::make_runtime( "dialogue_pet_purchase_no_beta", 95, lua, {}, &g->runtime() );
    on_out_of_scope runtime_cleanup( []() {
        cata::lua_platform::clear_active_runtimes();
    } );
    cata::lua_platform::set_active_runtimes( { owner_runtime } );
    cata::lua_platform::runtime_world_ready( true, &g->runtime() );
    const cata::lua_platform::game_handle_runtime runtime_identity =
        cata::lua_platform::detail::runtime_handle_identity( owner_runtime );
    const std::size_t world_generation =
        cata::lua_platform::runtime_world_generation();
    dialogue no_interlocutor(
        std::make_unique<talker_topic>(), std::unique_ptr<talker>() );
    const cata::lua_platform::dialogue::dialogue_session_ptr session =
        cata::lua_platform::dialogue::begin_session(
            no_interlocutor, runtime_identity, world_generation );
    const cata::lua_platform::dialogue::dialogue_session_ptr topic_session =
        cata::lua_platform::dialogue::session_for(
            no_interlocutor, "TALK_CCB_NO_INTERLOCUTOR", runtime_identity,
            world_generation );
    cata::lua_platform::dialogue::context action_context(
        lua.lua_state(), no_interlocutor, "TALK_CCB_NO_INTERLOCUTOR", true,
        "dialogue context is stale", {}, topic_session, runtime_identity,
        world_generation, true );
    sol::optional<sol::table> no_options;
    CHECK( action_context.valid() );
    CHECK_FALSE( no_interlocutor.has_beta );
    CHECK_THROWS( action_context.purchase_pet(
                      cata::lua_platform::script_game_id( "monster", "mon_dog" ),
                      no_options ) );
    cata::lua_platform::dialogue::end_session( no_interlocutor );
}

#endif // CATA_ENABLE_LUA_PLATFORM
