#include <functional>
#include <memory>
#include <optional>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

#include "activity_actor.h"
#include "activity_actor_definitions.h"
#include "avatar.h"
#include "calendar.h"
#include "cata_catch.h"
#include "cata_scope_helpers.h"
#include "character.h"
#include "character_id.h"
#include "computer.h"
#include "coordinates.h"
#include "debug.h"
#include "flexbuffer_json.h"
#include "game.h"
#include "item.h"
#include "json.h"
#include "json_loader.h"
#include "map.h"
#include "map_helpers.h"
#include "npc.h"
#include "player_activity.h"
#include "player_helpers.h"
#include "point.h"
#include "ret_val.h"
#include "stomach.h"
#include "type_id.h"
#include "units.h"

#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM
    #include "lua_platform_character_tasks.h"
    #include "lua_platform_handle.h"
    #include "lua_platform_mapgen.h"
    #include "lua_platform_runtime.h"
    #include "lua_platform_runtime_internal.h"
    #include "lua_platform_sol.h"
    #include "lua_platform_test_map_support.h"
#endif

static const efftype_id effect_narcosis( "narcosis" );
static const efftype_id effect_sleep( "sleep" );

static const itype_id itype_marloss_berry( "marloss_berry" );
static const itype_id itype_marloss_gel( "marloss_gel" );
static const itype_id itype_marloss_seed( "marloss_seed" );
static const itype_id itype_mycus_fruit( "mycus_fruit" );
static const itype_id itype_test_heavy_debug_backpack( "test_heavy_debug_backpack" );
static const itype_id itype_wine_marloss( "wine_marloss" );

static const trait_id trait_MARLOSS_AVOID( "MARLOSS_AVOID" );
static const trait_id trait_THRESH_MARLOSS( "THRESH_MARLOSS" );
static const trait_id trait_THRESH_MYCUS( "THRESH_MYCUS" );

TEST_CASE( "mycus_consumption_activity_finishes_before_sleep", "[marloss]" )
{
    clear_avatar();
    clear_map_without_vision();
#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM
    cata::lua_platform::runtime_world_ready( true );
#endif
    get_avatar().clear_turn_tasks();
    on_out_of_scope reset_character( []() {
        get_avatar().clear_turn_tasks();
        // Clear sleep before resetting the character, which includes feeding them.
        get_avatar().clear_effects();
        clear_avatar();
    } );
    avatar &you = get_avatar();

    you.set_mutation( trait_THRESH_MARLOSS );
    item fruit( itype_mycus_fruit );
    REQUIRE( you.can_eat( fruit ).success() );
    you.activity = player_activity( consume_activity_actor( fruit ) );

    // Exercise the real actor: synchronous sleep used to destroy it inside
    // consume(), before finish() could read reprompt_consume_menu.
    you.activity.actor->finish( you.activity, you );
    CHECK( you.activity.is_null() );
    CHECK( you.has_trait( trait_THRESH_MYCUS ) );
    CHECK_FALSE( you.has_effect( effect_sleep ) );

    // Keep normal sleep processing from immediately waking the rested test avatar.
    you.add_effect( effect_narcosis, 1_turns );
    you.process_turn_tasks();
    CHECK( you.get_effect_dur( effect_sleep ) == 5_hours - you.get_int() * 1_minutes );
}

TEST_CASE( "marloss_refusal_prevents_consumption", "[marloss][can_eat]" )
{
    avatar you;
    you.set_body();
    const itype_id food_id = GENERATE( itype_marloss_berry, itype_marloss_seed,
                                       itype_marloss_gel, itype_wine_marloss );
    const trait_id refusal_trait = GENERATE( trait_MARLOSS_AVOID, trait_THRESH_MYCUS );
    item food( food_id );
    CAPTURE( food_id, refusal_trait );

    REQUIRE( you.can_eat( food ).success() );
    you.set_mutation( refusal_trait );
    CHECK( you.can_eat( food ).value() == INEDIBLE_MUTATION );
    CHECK_FALSE( you.will_eat( food ).success() );

    const int charges = food.charges;
    const int calories = you.stomach.get_calories();
    const int morale = you.get_morale_level();
    CHECK( you.consume( food, /*force=*/true ) == trinary::NONE );
    CHECK( food.charges == charges );
    CHECK( you.stomach.get_calories() == calories );
    CHECK( you.get_morale_level() == morale );
    CHECK( you.addictions.empty() );

    // The restriction is on Marloss, not Mycus food.
    CHECK( you.can_eat( item( itype_mycus_fruit ) ).success() );
    standard_npc other;
    CHECK_FALSE( other.can_eat( food ).success() );
}

#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM
namespace
{
struct scoped_active_runtimes {
    std::vector<std::shared_ptr<cata::lua_platform::runtime>> previous;
    std::vector<std::shared_ptr<cata::lua_platform::runtime>> owned;

    scoped_active_runtimes() {
        const auto &active = cata::lua_platform::detail::active_runtime_values();
        previous.assign( active.begin(), active.end() );
    }

    ~scoped_active_runtimes() {
        for( const auto &rt : owned ) {
            cata::lua_platform::discard_runtime( rt );
        }
        cata::lua_platform::set_active_runtimes( previous );
    }
};
} // namespace

TEST_CASE( "lua_platform_eoc_call_and_vars_dispatch",
           "[lua][platform][eoc_compat][refactor_safety]" )
{
    const restore_on_out_of_scope restore_time( calendar::turn );
    scoped_active_runtimes runtime_scope;
    clear_map_without_vision();
    clear_npcs();
    clear_avatar();
    const on_out_of_scope cleanup( []() {
        get_avatar().clear_turn_tasks();
        clear_npcs();
        clear_avatar();
    } );

    avatar &you = get_avatar();
    npc &partner = spawn_npc( you.pos_bub().xy() + point::east, "test_talker" );

    sol::state provider_lua;
    sol::table provider_ccb = provider_lua.create_table();
    const auto provider = cata::lua_platform::make_runtime(
                              "eoc_provider_test", 9101, provider_lua );
    runtime_scope.owned.push_back( provider );
    cata::lua_platform::install_runtime_api( provider, provider_lua, provider_ccb );

    sol::state caller_lua;
    sol::table caller_ccb = caller_lua.create_table();
    const auto caller = cata::lua_platform::make_runtime(
                            "eoc_caller_test", 9102, caller_lua );
    runtime_scope.owned.push_back( caller );
    cata::lua_platform::install_runtime_api( caller, caller_lua, caller_ccb );

    cata::lua_platform::set_active_runtimes( { provider, caller } );
    cata::lua_platform::runtime_world_ready( true );

    provider_lua.script( R"(
        provider_calls = 0
        saw_u = false
        saw_npc = false
    )" );
    provider_ccb["runtime"]["handler"](
    "test_provider_eoc", [&provider_lua]( const sol::table & payload ) -> sol::object {
        provider_lua["provider_calls"] = provider_lua["provider_calls"].get<int>() + 1;
        const sol::object u_obj = payload["u"];
        const sol::object npc_obj = payload["npc"];
        provider_lua["saw_u"] = u_obj.valid() && u_obj.get_type() != sol::type::nil;
        provider_lua["saw_npc"] = npc_obj.valid() && npc_obj.get_type() != sol::type::nil;
        sol::table vars = payload["vars"];
        vars["count"] = vars["count"].get<double>() + 3.0;
        vars["label"] = "out";
        vars["removed"] = sol::lua_nil;
        const sol::object accept = vars["accept"];
        if( accept.valid() && accept.get_type() == sol::type::boolean )
        {
            return sol::make_object( provider_lua, accept.as<bool>() );
        }
        return sol::make_object( provider_lua, sol::lua_nil );
    } );

    const auto caller_identity = cata::lua_platform::detail::runtime_handle_identity( caller );
    const std::size_t world_generation = cata::lua_platform::runtime_world_generation();
    const cata::lua_platform::game_handle you_handle =
        cata::lua_platform::game_handle::from_creature(
            you, { "avatar", you.getID().get_value(), 0, 0, 0, {} },
            caller_identity, world_generation );
    const cata::lua_platform::game_handle npc_handle =
        cata::lua_platform::game_handle::from_creature(
            partner, { "npc", partner.getID().get_value(), 0, 0, 0, {} },
            caller_identity, world_generation );
    caller_lua["partner_handle"] = npc_handle;

    caller_lua.script( R"(
        ok_default = false
        ok_false = true
        vars_count = 0
        vars_label = ""
        vars_removed_present = true
        missing_errored = false
    )" );
    caller_ccb["runtime"]["handler"](
    "run_eoc_caller", [&caller_lua, &caller_ccb]( const sol::table & event ) {
        sol::table vars1 = caller_lua.create_table();
        vars1["count"] = 2;
        vars1["label"] = "in";
        vars1["removed"] = "drop_me";
        sol::table opts1 = caller_lua.create_table();
        opts1["u"] = event["character"];
        opts1["npc"] = caller_lua["partner_handle"];
        opts1["vars"] = vars1;
        caller_lua["ok_default"] =
            caller_ccb["runtime"]["call_eoc"]( "test_provider_eoc", opts1 ).get<bool>();
        caller_lua["vars_count"] = vars1["count"].get<double>();
        caller_lua["vars_label"] = vars1["label"].get<std::string>();
        const sol::object removed_obj = vars1["removed"];
        caller_lua["vars_removed_present"] =
            removed_obj.valid() && removed_obj.get_type() != sol::type::nil;

        sol::table vars2 = caller_lua.create_table();
        vars2["count"] = 10;
        vars2["label"] = "deny";
        vars2["accept"] = false;
        sol::table opts2 = caller_lua.create_table();
        opts2["u"] = event["character"];
        opts2["vars"] = vars2;
        caller_lua["ok_false"] =
            caller_ccb["runtime"]["call_eoc"]( "test_provider_eoc", opts2 ).get<bool>();

        const sol::protected_function_result missing =
            caller_ccb["runtime"]["call_eoc"]( "nonexistent_eoc_handler" );
        caller_lua["missing_errored"] = !missing.valid();
    } );

    const sol::protected_function_result scheduled =
        caller_ccb["tasks"]["after_character_turn"]( you_handle, 0, "run_eoc_caller" );
    REQUIRE( scheduled.valid() );
    you.process_turn_tasks();

    CHECK( provider_lua["provider_calls"].get<int>() == 2 );
    CHECK( provider_lua["saw_u"].get<bool>() );
    CHECK( provider_lua["saw_npc"].get<bool>() );
    CHECK( caller_lua["ok_default"].get<bool>() );
    CHECK_FALSE( caller_lua["ok_false"].get<bool>() );
    CHECK( caller_lua["vars_count"].get<double>() == 5.0 );
    CHECK( caller_lua["vars_label"].get<std::string>() == "out" );
    CHECK_FALSE( caller_lua["vars_removed_present"].get<bool>() );
    CHECK( caller_lua["missing_errored"].get<bool>() );
}

TEST_CASE( "lua_platform_character_and_avatar_turn_tasks_roundtrip",
           "[lua][platform][eoc_compat][tasks][save_roundtrip]" )
{
    const restore_on_out_of_scope restore_time( calendar::turn );
    scoped_active_runtimes runtime_scope;
    clear_map_without_vision();
    clear_avatar();
    const on_out_of_scope cleanup( []() {
        get_avatar().clear_turn_tasks();
        clear_avatar();
    } );

    avatar &you = get_avatar();
    sol::state lua;
    sol::table ccb = lua.create_table();
    const auto runtime = cata::lua_platform::make_runtime(
                             "eoc_task_roundtrip_test", 9103, lua );
    runtime_scope.owned.push_back( runtime );
    cata::lua_platform::install_runtime_api( runtime, lua, ccb );
    cata::lua_platform::set_active_runtimes( { runtime } );
    cata::lua_platform::runtime_world_ready( true );

    lua.script( R"(
        char_runs = 0
        followup_runs = 0
        avatar_runs = 0
    )" );
    ccb["runtime"]["handler"]( "char_tick", [&lua, &ccb]( const sol::table & event ) {
        lua["char_runs"] = lua["char_runs"].get<int>() + 1;
        ccb["tasks"]["after_character_turn"]( event["character"], 2, "char_followup" );
    } );
    ccb["runtime"]["handler"]( "char_followup", [&lua]( const sol::table & ) {
        lua["followup_runs"] = lua["followup_runs"].get<int>() + 1;
    } );
    ccb["runtime"]["handler"]( "avatar_tick", [&lua]( const sol::table & ) {
        lua["avatar_runs"] = lua["avatar_runs"].get<int>() + 1;
    } );

    const cata::lua_platform::game_handle you_handle =
        cata::lua_platform::game_handle::from_creature(
            you, { "avatar", you.getID().get_value(), 0, 0, 0, {} },
            cata::lua_platform::detail::runtime_handle_identity( runtime ),
            cata::lua_platform::runtime_world_generation() );

    REQUIRE( ccb["tasks"]["after_character_turn"]( you_handle, 1, "char_tick" ).valid() );
    REQUIRE( ccb["tasks"]["ensure_avatar_turn"]( 3, "avatar_tick" ).valid() );
    REQUIRE( ccb["tasks"]["ensure_avatar_turn"]( 5, "avatar_tick" ).valid() );
    CHECK( ccb["tasks"]["has_character_turn"]( you_handle, "char_tick" ).get<bool>() );
    CHECK( ccb["tasks"]["has_avatar_turn"]( "avatar_tick" ).get<bool>() );
    CHECK( g->lua_avatar_turn_tasks.size() == 1 );

    // Character lua_turn_tasks round-trip and omit retired C++ EOC keys.
    std::ostringstream char_buf;
    JsonOut char_out( char_buf );
    you.serialize( char_out );
    const std::string char_json = char_buf.str();
    CHECK( char_json.find( "\"lua_turn_tasks\"" ) != std::string::npos );
    CHECK( char_json.find( "\"queued_eocs\"" ) == std::string::npos );
    CHECK( char_json.find( "\"inactive_effect_on_condition_vector\"" ) == std::string::npos );

    you.lua_turn_tasks.clear();
    CHECK_FALSE( cata::lua_platform::has_character_turn_task(
                     you, "eoc_task_roundtrip_test", "char_tick" ) );
    you.deserialize( json_loader::from_string( char_json ).get_object() );
    CHECK( cata::lua_platform::has_character_turn_task(
               you, "eoc_task_roundtrip_test", "char_tick" ) );

    calendar::turn += 1_turns;
    you.process_turn_tasks();
    CHECK( lua["char_runs"].get<int>() == 1 );
    CHECK( lua["followup_runs"].get<int>() == 0 );
    CHECK( lua["avatar_runs"].get<int>() == 0 );
    CHECK( cata::lua_platform::has_character_turn_task(
               you, "eoc_task_roundtrip_test", "char_followup" ) );

    calendar::turn += 2_turns;
    you.process_turn_tasks();
    CHECK( lua["followup_runs"].get<int>() == 1 );
    CHECK( lua["avatar_runs"].get<int>() == 1 );

    REQUIRE( ccb["tasks"]["after_avatar_turn"]( 10, "avatar_tick" ).valid() );
    REQUIRE( ccb["tasks"]["after_character_turn"]( you_handle, 10, "char_tick" ).valid() );
    you.clear_turn_tasks();
    CHECK( you.lua_turn_tasks.empty() );
    CHECK( g->lua_avatar_turn_tasks.empty() );
}

TEST_CASE( "lua_platform_retired_eoc_compatibility_stubs",
           "[lua][platform][eoc_compat][contract]" )
{
    scoped_active_runtimes runtime_scope;
    sol::state lua;
    sol::table ccb = lua.create_table();
    const auto runtime = cata::lua_platform::make_runtime(
                             "eoc_compat_stubs_test", 9104, lua );
    runtime_scope.owned.push_back( runtime );
    cata::lua_platform::install_runtime_api( runtime, lua, ccb );
    cata::lua_platform::set_active_runtimes( { runtime } );
    cata::lua_platform::runtime_world_ready( true );

    lua["services"] = ccb["services"];
    ccb["runtime"]["handler"]( "check_stubs", [&lua]( const sol::table & ) {
        lua.script( R"(
            eoc_id_valid = services.types.id("effect_on_condition", "EOC_ANY"):is_valid()
            ma_def = services.martial_arts.definition(services.types.id("martial_art", "style_karate"))
            ma_eoc_total = ma_def.eocs.total
            bio_def = services.bionics.definition(services.types.id("bionic", "bio_flashlight"))
            bio_act_total = bio_def.activation_eocs.total
            bio_proc_total = bio_def.processing_eocs.total
            bio_deact_total = bio_def.deactivation_eocs.total
        )" );
    } );

    avatar &you = get_avatar();
    const cata::lua_platform::game_handle you_handle =
        cata::lua_platform::game_handle::from_creature(
            you, { "avatar", you.getID().get_value(), 0, 0, 0, {} },
            cata::lua_platform::detail::runtime_handle_identity( runtime ),
            cata::lua_platform::runtime_world_generation() );
    REQUIRE( ccb["tasks"]["after_character_turn"]( you_handle, 0, "check_stubs" ).valid() );
    you.process_turn_tasks();
    you.clear_turn_tasks();

    CHECK_FALSE( lua["eoc_id_valid"].get<bool>() );
    CHECK( lua["ma_eoc_total"].get<int>() == 0 );
    CHECK( lua["bio_act_total"].get<int>() == 0 );
    CHECK( lua["bio_proc_total"].get<int>() == 0 );
    CHECK( lua["bio_deact_total"].get<int>() == 0 );

    cata::lua_platform::test::platform_mapgen_callback_transaction_test_fixture fixture;
    cata::lua_platform::test::platform_mapgen_transaction_report report;
    cata::lua_platform::test::platform_mapgen_callback_transaction transaction( fixture.data, &report );
    REQUIRE( transaction.ready() );
    const tripoint_bub_ms pos =
        cata::lua_platform::test::platform_mapgen_callback_transaction_test_fixture::position();
    CHECK_NOTHROW( fixture.context.add_computer_eoc( pos.x(), pos.y(), "legacy_computer_eoc" ) );
    CHECK_THROWS( fixture.context.add_computer_eoc( pos.x(), pos.y(), "" ) );
}
#endif // CATA_ENABLE_LUA_PLATFORM

TEST_CASE( "legacy_eoc_save_keys_are_safely_ignored_d1",
           "[eoc_compat][save_roundtrip][refactor_safety]" )
{
    clear_map_without_vision();
    clear_avatar();
    avatar &you = get_avatar();

    // Character::deserialize ignores legacy EOC keys while preserving lua_turn_tasks.
    you.lua_turn_tasks.push_back( { calendar::turn_zero + 42_turns, "legacy_test_mod", "kept_handler", {} } );
    std::ostringstream buf;
    JsonOut out( buf );
    you.serialize( out );
    std::string json = buf.str();
    const std::size_t close_brace = json.rfind( '}' );
    REQUIRE( close_brace != std::string::npos );
    json.insert(
        close_brace,
        R"(,"queued_effect_on_conditions":[{"eoc":"EOC_OLD","time":10}],"queued_eocs":[{"eoc":"EOC_OLD2","time":20}],"inactive_eocs":["EOC_INACTIVE"],"inactive_effect_on_condition_vector":["EOC_INACTIVE2"])" );

    const std::string char_diag = capture_debugmsg_during( [&]() {
        you.lua_turn_tasks.clear();
        you.deserialize( json_loader::from_string( json ).get_object() );
    } );
    CHECK( char_diag.empty() );
    REQUIRE( you.lua_turn_tasks.size() == 1 );
    CHECK( you.lua_turn_tasks.front().mod == "legacy_test_mod" );
    CHECK( you.lua_turn_tasks.front().handler == "kept_handler" );
    you.lua_turn_tasks.clear();

    // Portable player state loads cleanly without legacy queued_effect_on_conditions.
    std::ostringstream state_buf;
    JsonOut state_out( state_buf );
    you.store_player_state( state_out );
    CHECK( state_buf.str().find( "\"queued_effect_on_conditions\"" ) == std::string::npos );
    const std::string state_diag = capture_debugmsg_during( [&]() {
        you.load_player_state( json_loader::from_string( state_buf.str() ).get_object() );
    } );
    CHECK( state_diag.empty() );

    // Legacy computer eoc migration sets dialogue_on_access = true.
    computer comp( "Legacy Science Terminal", 0, get_map(), you.pos_bub() );
    comp.deserialize( json_loader::from_string(
                          R"({"name":"Legacy Science Terminal","security":0,"eocs":["eoc_mission_science_rep_computer"]})" ) );
    CHECK( comp.dialogue_on_access );
    std::ostringstream comp_buf;
    JsonOut comp_out( comp_buf );
    comp.serialize( comp_out );
    CHECK( comp_buf.str().find( "\"dialogue_on_access\":true" ) != std::string::npos );
    CHECK( comp_buf.str().find( "\"eocs\"" ) == std::string::npos );
}

#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM
TEST_CASE( "test_data_lua_eoc_hook_executes", "[lua][platform][eoc_compat]" )
{
    clear_map_without_vision();
    clear_avatar();
    cata::lua_platform::runtime_world_ready( true );
    avatar &you = get_avatar();
    item backpack( itype_test_heavy_debug_backpack );
    const std::string diag = capture_debugmsg_during( [&]() {
        you.invoke_item( &backpack, "effect_on_conditions" );
    } );
    CHECK( diag.empty() );
}
#endif
