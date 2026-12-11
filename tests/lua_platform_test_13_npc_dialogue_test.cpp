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
#include "domains/dialogue/condition.h"
#include "domains/dialogue/dialogue.h"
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

static const efftype_id effect_bleed( "bleed" );
static const efftype_id effect_pacified( "pacified" );
static const efftype_id effect_pet( "pet" );
static const efftype_id effect_sold_pet( "sold_pet" );
static const faction_id faction_tacoma_commune( "tacoma_commune" );
static const itype_id itype_debug_backpack( "debug_backpack" );
static const itype_id itype_rock( "rock" );
static const itype_id itype_test_rock( "test_rock" );
static const mission_type_id mission_TEST_MISSION_GENERIC_REWARD( "TEST_MISSION_GENERIC_REWARD" );
static const mission_type_id mission_TEST_MISSION_GOAL_CONDITION1( "TEST_MISSION_GOAL_CONDITION1" );
static const mtype_id mon_dog( "mon_dog" );
static const mtype_id mon_zombie( "mon_zombie" );
static const ter_str_id ter_t_floor( "t_floor" );
static const ter_str_id ter_t_wall( "t_wall" );
static const trait_id trait_SPIRITUAL( "SPIRITUAL" );

class vehicle;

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

TEST_CASE( "lua_platform_exact_creature_subtypes_fail_closed", "[lua][platform]" )
{
    const cata::lua_platform::game_handle_runtime_owner_ptr owner =
        cata::lua_platform::make_game_handle_runtime_owner();
    owner->set_world_runtime( &g->runtime() );
    const cata::lua_platform::game_handle_runtime runtime( owner, 6 );
    monster value;
    value.bind_world( &g->runtime() );
    value.set_hp( 1 );
    const cata::lua_platform::game_handle handle =
        cata::lua_platform::game_handle::from_creature(
            value, { "monster", 0, 0, 0, 0, {} }, runtime, 2 );

    std::optional<cata::lua_platform::game_handle_error> error;
    CHECK( handle.subtype_name() == "monster" );
    CHECK( cata::lua_platform::resolve_exact_monster(
               handle, runtime, 2, error ) == &value );
    CHECK_FALSE( error );
    CHECK( cata::lua_platform::resolve_exact_character(
               handle, runtime, 2, error ) == nullptr );
    REQUIRE( error );
    CHECK( error->code == "wrong_subtype" );
    CHECK( cata::lua_platform::resolve_exact_npc(
               handle, runtime, 2, error ) == nullptr );
    REQUIRE( error );
    CHECK( error->code == "wrong_subtype" );

    value.set_hp( 0 );
    CHECK( cata::lua_platform::resolve_exact_monster(
               handle, runtime, 2, error ) == nullptr );
    REQUIRE( error );
    CHECK( error->code == "dead" );
}

TEST_CASE( "lua_platform_npc_and_avatar_handles_require_exact_subtypes", "[lua][platform]" )
{
    const cata::lua_platform::game_handle_runtime_owner_ptr owner =
        cata::lua_platform::make_game_handle_runtime_owner();
    owner->set_world_runtime( &g->runtime() );
    const cata::lua_platform::game_handle_runtime runtime( owner, 47 );
    monster value;
    value.bind_world( &g->runtime() );
    value.set_hp( 1 );

    const cata::lua_platform::game_handle npc_labeled_monster =
        cata::lua_platform::game_handle::from_creature(
            value, { "npc", 1, 0, 0, 0, {} }, runtime, 5 );
    std::optional<cata::lua_platform::game_handle_error> error;
    CHECK( cata::lua_platform::resolve_exact_npc(
               npc_labeled_monster, runtime, 5, error ) == nullptr );
    REQUIRE( error );
    CHECK( error->code == "wrong_subtype" );

    const cata::lua_platform::game_handle avatar_labeled_monster =
        cata::lua_platform::game_handle::from_creature(
            value, { "avatar", 1, 0, 0, 0, {} }, runtime, 5 );
    CHECK( cata::lua_platform::resolve_exact_avatar(
               avatar_labeled_monster, runtime, 5, error ) == nullptr );
    REQUIRE( error );
    CHECK( error->code == "wrong_subtype" );
}

TEST_CASE( "lua_platform_npc_identity_generation_rejects_id_replacement",
           "[lua][platform][npc]" )
{
    const cata::lua_platform::game_handle_runtime_owner_ptr owner =
        cata::lua_platform::make_game_handle_runtime_owner();
    owner->set_world_runtime( &g->runtime() );
    const cata::lua_platform::game_handle_runtime runtime( owner, 48 );
    npc original;
    original.bind_world( &g->runtime() );
    original.normalize();
    ccb::domains::character::setID( original,  character_id( 1201 ), true );
    const cata::lua_platform::game_handle original_handle =
        cata::lua_platform::game_handle::from_creature(
            original, { "npc", 1201, 0, 0, 0, {} }, runtime, 6 );

    std::optional<cata::lua_platform::game_handle_error> error;
    REQUIRE( cata::lua_platform::resolve_exact_npc(
                 original_handle, runtime, 6, error ) == &original );
    CHECK_FALSE( error );

    ccb::domains::character::setID( original,  character_id( 1202 ), true );
    CHECK( cata::lua_platform::resolve_exact_npc(
               original_handle, runtime, 6, error ) == nullptr );
    REQUIRE( error );
    CHECK( error->code == "stale_identity" );
}

TEST_CASE( "lua_platform_npc_identity_generation_rejects_same_id_replacement",
           "[lua][platform][npc]" )
{
    const cata::lua_platform::game_handle_runtime_owner_ptr owner =
        cata::lua_platform::make_game_handle_runtime_owner();
    owner->set_world_runtime( &g->runtime() );
    const cata::lua_platform::game_handle_runtime runtime( owner, 49 );
    npc original;
    original.bind_world( &g->runtime() );
    original.normalize();
    ccb::domains::character::setID( original,  character_id( 1203 ), true );
    const cata::lua_platform::game_handle original_handle =
        cata::lua_platform::game_handle::from_creature(
            original, { "npc", 1203, 0, 0, 0, {} }, runtime, 7 );

    npc replacement;
    replacement.bind_world( &g->runtime() );
    replacement.normalize();
    ccb::domains::character::setID( replacement,  character_id( 1203 ), true );
    const cata::lua_platform::game_handle replacement_handle =
        cata::lua_platform::game_handle::from_creature(
            replacement, { "npc", 1203, 0, 0, 0, {} }, runtime, 7 );

    std::optional<cata::lua_platform::game_handle_error> error;
    CHECK( cata::lua_platform::resolve_exact_npc(
               original_handle, runtime, 7, error ) == nullptr );
    REQUIRE( error );
    CHECK( error->code == "stale_identity" );
    CHECK( cata::lua_platform::resolve_exact_npc(
               replacement_handle, runtime, 7, error ) == &replacement );
    CHECK_FALSE( error );
}

TEST_CASE( "lua_platform_npc_unload_reload_and_death_fail_closed",
           "[lua][platform][npc]" )
{
    const cata::lua_platform::game_handle_runtime_owner_ptr owner =
        cata::lua_platform::make_game_handle_runtime_owner();
    owner->set_world_runtime( &g->runtime() );
    const cata::lua_platform::game_handle_runtime runtime( owner, 50 );
    npc value;
    value.bind_world( &g->runtime() );
    value.normalize();
    ccb::domains::character::setID( value,  character_id( 1204 ), true );
    cata::lua_platform::register_npc_handle_identity( value );
    const cata::lua_platform::game_handle before_unload =
        cata::lua_platform::game_handle::from_creature(
            value, { "npc", 1204, 0, 0, 0, {} }, runtime, 8 );

    const auto native_before = g->npc_lifetimes().acquire( value );
    value.on_unload();
    CHECK_FALSE( native_before.resolve( g->npc_lifetimes() ) );
    std::optional<cata::lua_platform::game_handle_error> error;
    CHECK( cata::lua_platform::resolve_exact_npc(
               before_unload, runtime, 8, error ) == nullptr );
    REQUIRE( error );
    CHECK( error->code == "stale_identity" );

    cata::lua_platform::register_npc_handle_identity( value );
    const cata::lua_platform::game_handle after_reload =
        cata::lua_platform::game_handle::from_creature(
            value, { "npc", 1204, 0, 0, 0, {} }, runtime, 8 );
    CHECK( cata::lua_platform::resolve_exact_npc(
               after_reload, runtime, 8, error ) == &value );
    CHECK_FALSE( error );

    value.set_part_hp_cur( bodypart_id( "torso" ), 0 );
    REQUIRE( value.is_dead_state() );
    CHECK( cata::lua_platform::resolve_exact_npc(
               after_reload, runtime, 8, error ) == nullptr );
    REQUIRE( error );
    CHECK( error->code == "dead" );
    cata::lua_platform::retire_npc_handle_identity( value );
}

TEST_CASE( "lua_platform_npc_handles_share_the_native_world_lifetime",
           "[lua][platform][npc][npc_lifetime]" )
{
    const auto owner = cata::lua_platform::make_game_handle_runtime_owner();
    owner->set_world_runtime( &g->runtime() );
    const cata::lua_platform::game_handle_runtime runtime( owner, 51 );
    npc value;
    value.bind_world( &g->runtime() );
    value.normalize();
    ccb::domains::character::setID( value,  character_id( 12100 ), true );
    auto &world = g->npc_lifetimes();
    const auto native_before = world.acquire( value );
    const auto lua_before = cata::lua_platform::game_handle::from_creature(
                                value, { "npc", 12100, 0, 0, 0, {} }, runtime, 9 );
    REQUIRE( native_before.resolve( world ) == &value );
    std::optional<cata::lua_platform::game_handle_error> error;
    REQUIRE( cata::lua_platform::resolve_exact_npc( lua_before, runtime, 9, error ) == &value );

    // Keep the Lua runtime and native object alive, as with an in-place load.
    // World ownership alone must invalidate the earlier incarnation.
    world.reset();
    const auto native_after = world.acquire( value );
    const auto lua_after = cata::lua_platform::game_handle::from_creature(
                               value, { "npc", 12100, 0, 0, 0, {} }, runtime, 9 );
    CHECK_FALSE( native_before.resolve( world ) );
    CHECK_FALSE( cata::lua_platform::resolve_exact_npc( lua_before, runtime, 9, error ) );
    REQUIRE( error );
    CHECK( error->code == "stale_identity" );
    CHECK( native_after.resolve( world ) == &value );
    CHECK( cata::lua_platform::resolve_exact_npc( lua_after, runtime, 9, error ) == &value );
    CHECK_FALSE( error );
    cata::lua_platform::retire_npc_handle_identity( value );
    CHECK_FALSE( native_after.resolve( world ) );
}

TEST_CASE( "lua_platform_npc_handles_reject_stale_owner_world_and_runtime",
           "[lua][platform][npc]" )
{
    const cata::lua_platform::game_handle_runtime_owner_ptr owner =
        cata::lua_platform::make_game_handle_runtime_owner();
    owner->set_world_runtime( &g->runtime() );
    const cata::lua_platform::game_handle_runtime_owner_ptr other_owner =
        cata::lua_platform::make_game_handle_runtime_owner();
    other_owner->set_world_runtime( &g->runtime() );
    const cata::lua_platform::game_handle_runtime runtime( owner, 51 );
    const cata::lua_platform::game_handle_runtime other_runtime( other_owner, 51 );
    const cata::lua_platform::game_handle_runtime newer_runtime( owner, 52 );
    npc value;
    value.bind_world( &g->runtime() );
    value.normalize();
    ccb::domains::character::setID( value,  character_id( 1205 ), true );
    const cata::lua_platform::game_handle handle =
        cata::lua_platform::game_handle::from_creature(
            value, { "npc", 1205, 0, 0, 0, {} }, runtime, 9 );

    std::optional<cata::lua_platform::game_handle_error> error;
    CHECK( cata::lua_platform::resolve_exact_npc(
               handle, runtime, 10, error ) == nullptr );
    REQUIRE( error );
    CHECK( error->code == "stale_world" );
    CHECK( cata::lua_platform::resolve_exact_npc(
               handle, other_runtime, 9, error ) == nullptr );
    REQUIRE( error );
    CHECK( error->code == "stale_runtime" );
    CHECK( cata::lua_platform::resolve_exact_npc(
               handle, newer_runtime, 9, error ) == nullptr );
    REQUIRE( error );
    CHECK( error->code == "stale_runtime" );
}

TEST_CASE( "lua_platform_npc_write_gate_precedes_exact_resolution",
           "[lua][platform][npc]" )
{
    const cata::lua_platform::game_handle_runtime_owner_ptr owner =
        cata::lua_platform::make_game_handle_runtime_owner();
    owner->set_world_runtime( &g->runtime() );
    const cata::lua_platform::game_handle_runtime runtime( owner, 53 );
    const auto current_runtime = [&]() {
        return runtime;
    };
    const auto current_world = []() {
        return std::size_t( 10 );
    };
    npc target;
    target.bind_world( &g->runtime() );
    target.normalize();
    ccb::domains::character::setID( target,  character_id( 1206 ), true );
    avatar explicit_owner;
    explicit_owner.bind_world( &g->runtime() );
    explicit_owner.normalize();
    ccb::domains::character::setID( explicit_owner,  character_id( 1207 ), true );
    const cata::lua_platform::game_handle target_handle =
        cata::lua_platform::game_handle::from_creature(
            target, { "npc", 1206, 0, 0, 0, {} }, runtime, 10 );
    const cata::lua_platform::game_handle owner_handle =
        cata::lua_platform::game_handle::from_creature(
            explicit_owner, { "avatar", 1207, 0, 0, 0, {} }, runtime, 10 );

    bool write_gate_called = false;
    sol::state lua;
    sol::table services = lua.create_table();
    cata::lua_platform::install_game_handle_api(
    lua, services, current_runtime, current_world, []() {} );
    cata::lua_platform::install_npc_api(
    services, current_runtime, current_world, []() {},
    [&]() {
        write_gate_called = true;
        owner->retire();
    }, []() {} );

    const sol::table npc_services = services["npcs"];
    const sol::protected_function set_radio =
        npc_services["set_radio_representative"];
    const sol::protected_function_result result =
        set_radio( target_handle, owner_handle, true );
    REQUIRE( result.valid() );
    CHECK( write_gate_called );
    const sol::table envelope = result.get<sol::table>();
    CHECK_FALSE( envelope["ok"].get<bool>() );
    CHECK( envelope["error"].get<sol::table>()["code"].get<std::string>() ==
           "stale_runtime" );
}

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

    const sol::protected_function_result missing_topic =
        open( fixture.target_handle, fixture.speaker_handle );
    CHECK_FALSE( missing_topic.valid() );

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
    talk_effect_t native_effect;
    native_effect.parse_sub_effect(
        json_loader::from_string(
            R"({"u_spawn_item":"bottle_plastic"})" ).get_object(),
        "dialogue_item_grant_semantic_test" );
    for( const talk_effect_fun_t &operation : native_effect.effects ) {
        operation( native_conversation );
    }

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
    const conditional_t native_can_buy( json_loader::from_string(
                                            R"({"not":{"npc_has_effect":"sold_pet"}})" ).get_object() );
    CHECK( native_can_buy( native_conversation ) );
    talk_effect_t native_purchase;
    native_purchase.parse_sub_effect(
        json_loader::from_string(
            R"({"u_buy_monster":"mon_dog","cost":5000,"pacified":true})" ).get_object(),
        "dialogue_pet_purchase_semantic_test" );
    native_purchase.parse_sub_effect(
        json_loader::from_string(
            R"({"npc_add_effect":"sold_pet","duration":"24 hours"})" ).get_object(),
        "dialogue_pet_purchase_semantic_test" );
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
    talk_effect_t ordered_effects;
    ordered_effects.parse_sub_effect(
        json_loader::from_string(
            R"({"u_buy_monster":"mon_dog","cost":5000,"pacified":true})" ).get_object(),
        "dialogue_pet_purchase_failure_tail_test" );
    ordered_effects.parse_sub_effect(
        json_loader::from_string(
            R"({"npc_add_effect":"sold_pet","duration":"24 hours"})" ).get_object(),
        "dialogue_pet_purchase_failure_tail_test" );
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
    const conditional_t native_condition( json_loader::from_string(
            R"({"npc_has_effect":"bleed"})" ).get_object() );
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
        CHECK( conditional_t( interlocutor_slot ? "npc_exists" : "u_exists" )(
                   conversation ) );
        CHECK( conditional_t( interlocutor_slot ? "has_beta" : "has_alpha" )(
                   conversation ) );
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

        const std::string prefix = interlocutor_slot ? "npc_is_" : "u_is_";
        const auto native_matches = [&]( const std::string & kind_name,
        const bool expected ) {
            const conditional_t native_condition( prefix + kind_name );
            const bool native_result = native_condition( conversation );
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
    CHECK_FALSE( conditional_t( "has_beta" )( missing_interlocutor ) );
    CHECK_FALSE( conditional_t( "npc_exists" )( missing_interlocutor ) );
    CHECK( conditional_t( "has_alpha" )( missing_interlocutor ) );
    CHECK( conditional_t( "u_exists" )( missing_interlocutor ) );
    cata::lua_platform::dialogue::end_session( missing_interlocutor );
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

    const bool native_safe_space =
        conditional_t( "at_safe_space" )( conversation );
    CHECK( conditional_t( "npc_at_safe_space" )( conversation ) == native_safe_space );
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
        conditional_t( "at_safe_space" )( non_character_conversation );
    CHECK( owner_lua["observed_safe_space_beta_kind"].get<std::string>() !=
           "creature" );
    CHECK( owner_lua["observed_safe_space_beta_subtype"].get<std::string>().empty() );
    CHECK( owner_lua["observed_safe_space_value"].get<bool>() ==
           native_non_character_safe_space );
    CHECK( non_character_conversation.responses.size() ==
           ( native_non_character_safe_space ? 1U : 0U ) );
    cata::lua_platform::dialogue::end_session( non_character_conversation );
}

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
              "condition": { "u_has_trait": "SPIRITUAL" },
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
                "condition": { "u_has_trait": "SPIRITUAL" },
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
