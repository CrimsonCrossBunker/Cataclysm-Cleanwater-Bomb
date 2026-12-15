#include <filesystem>
#include <functional>
#include <memory>
#include <optional>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

#include "activities/activity_actor.h"
#include "activities/activity_actor_definitions.h"
#include "avatar.h"
#include "domains/systems/calendar.h"
#include "cata_catch.h"
#include "domains/systems/cata_scope_helpers.h"
#include "domains/character/character.h"
#include "domains/character/character_id.h"
#include "domains/computer/computer.h"
#include "domains/systems/coordinates.h"
#include "domains/systems/debug.h"
#include "domains/systems/flexbuffer_json.h"
#include "game.h"
#include "domains/game/sim_world.h"
#include "item.h"
#include "domains/items/itype.h"
#include "domains/systems/json.h"
#include "domains/systems/json_loader.h"
#include "legacy_frontends/legacy_world_globals.h"
#include "domains/map/map.h"
#include "domains/map/map_helpers.h"
#include "domains/npc/npc.h"
#include "activities/player_activity.h"
#include "player_helpers.h"
#include "domains/map/point.h"
#include "domains/systems/ret_val.h"
#include "domains/systems/scenario.h"
#include "domains/character/stomach.h"
#include "domains/systems/type_id.h"
#include "domains/systems/units.h"
#include "domains/character/char_health_ops.h"
#include "domains/character/char_progression_social_ops.h"

#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM
    #include "domains/systems/path_info.h"
    #include "scripting/lua_platform/hook_registry.h"
    #include "scripting/lua_platform/lua_platform_character_tasks.h"
    #include "scripting/lua_platform/lua_platform_handle.h"
    #include "scripting/lua_platform/lua_platform_mapgen.h"
    #include "scripting/lua_platform/lua_platform_runtime.h"
    #include "scripting/lua_platform/lua_platform_runtime_internal.h"
    #include "scripting/lua_platform/lua_platform_sol.h"
    #include "scripting/lua_platform/rt_services/impl.h"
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
    ccb::domains::character::clear_turn_tasks( get_avatar() );
    on_out_of_scope reset_character( []() {
        ccb::domains::character::clear_turn_tasks( get_avatar() );
        // Clear sleep before resetting the character, which includes feeding them.
        get_avatar().clear_effects();
        clear_avatar();
    } );
    avatar &you = get_avatar();

    you.set_mutation( trait_THRESH_MARLOSS );
    item fruit( itype_mycus_fruit );
    REQUIRE( ccb::domains::character::can_eat( you,  fruit ).success() );
    you.mind().activity = player_activity( consume_activity_actor( fruit ) );

    // Exercise the real actor: synchronous sleep used to destroy it inside
    // consume(), before finish() could read reprompt_consume_menu.
    you.mind().activity.actor->finish( you.mind().activity, you );
    CHECK( you.mind().activity.is_null() );
    CHECK( you.has_trait( trait_THRESH_MYCUS ) );
    CHECK_FALSE( you.has_effect( effect_sleep ) );

    // Keep normal sleep processing from immediately waking the rested test avatar.
    you.add_effect( effect_narcosis, 1_turns );
    ccb::domains::character::process_turn_tasks( you );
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

    REQUIRE( ccb::domains::character::can_eat( you,  food ).success() );
    you.set_mutation( refusal_trait );
    CHECK( ccb::domains::character::can_eat( you,  food ).value() == INEDIBLE_MUTATION );
    CHECK_FALSE( ccb::domains::character::will_eat( you,  food ).success() );

    const int charges = food.charges;
    const int calories = you.metabolism().stomach.get_calories();
    const int morale = you.get_morale_level();
    CHECK( ccb::domains::character::consume( you,  food, /*force=*/true ) == trinary::NONE );
    CHECK( food.charges == charges );
    CHECK( you.metabolism().stomach.get_calories() == calories );
    CHECK( you.get_morale_level() == morale );
    CHECK( you.metabolism().addictions.empty() );

    // The restriction is on Marloss, not Mycus food.
    CHECK( ccb::domains::character::can_eat( you,  item( itype_mycus_fruit ) ).success() );
    standard_npc other( &g->runtime() );
    CHECK_FALSE( ccb::domains::character::can_eat( other,  food ).success() );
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
            if( rt && rt->hook_registry ) {
                rt->hook_registry->clear_lua_refs();
            }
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
    sol::state provider_lua;
    provider_lua.open_libraries();
    sol::state caller_lua;
    caller_lua.open_libraries();
    scoped_active_runtimes runtime_scope;
    clear_map_without_vision();
    clear_npcs();
    clear_avatar();
    const on_out_of_scope cleanup( []() {
        ccb::domains::character::clear_turn_tasks( get_avatar() );
        clear_npcs();
        clear_avatar();
    } );

    avatar &you = get_avatar();
    npc &partner = spawn_npc( you.pos_bub().xy() + point::east, "test_talker" );

    const std::filesystem::path datadir_lua =
        PATH_INFO::datadir_path().get_unrelative_path() / "lua";
    const std::filesystem::path data_lua_dir =
        std::filesystem::exists( datadir_lua )
        ? datadir_lua
        : ( std::filesystem::path( __FILE__ ).parent_path().parent_path() / "data" / "lua" );
    const std::string lua_search_pattern = ( data_lua_dir / "?.lua" ).generic_u8string();

    sol::table provider_ccb = provider_lua.create_table();
    const auto provider = cata::lua_platform::make_runtime(
                              "eoc_provider_test", 9101, provider_lua, {}, &g->runtime() );
    runtime_scope.owned.push_back( provider );
    cata::lua_platform::install_runtime_api( provider, provider_lua, provider_ccb );

    sol::table caller_ccb = caller_lua.create_table();
    const auto caller = cata::lua_platform::make_runtime(
                            "eoc_caller_test", 9102, caller_lua, {}, &g->runtime() );
    runtime_scope.owned.push_back( caller );
    cata::lua_platform::install_runtime_api( caller, caller_lua, caller_ccb );

    provider_lua["ccb"] = provider_ccb;
    provider_lua["package"]["loaded"]["ccb"] = provider_ccb;
    provider_lua["package"]["path"] =
        lua_search_pattern + ";" + provider_lua["package"]["path"].get<std::string>();

    caller_lua["ccb"] = caller_ccb;
    caller_lua["package"]["loaded"]["ccb"] = caller_ccb;
    caller_lua["package"]["path"] =
        lua_search_pattern + ";" + caller_lua["package"]["path"].get<std::string>();

    cata::lua_platform::set_active_runtimes( { provider, caller } );

    provider_lua.script( R"(
        local hooks = require("ccb_hooks")
        provider_calls = 0
        saw_u_calls = 0
        saw_npc_calls = 0
        hooks.define({
            id = "eoc_provider_test:test.provider_hook",
            kind = "action",
            params = {
                actor = "character?",
                target = "character?",
                count = "number?",
                label = "string?",
                removed = "string?",
                accept = "boolean?",
            },
            run = function(p)
                provider_calls = provider_calls + 1
                if p.actor ~= nil and p.actor:is_valid() then
                    saw_u_calls = saw_u_calls + 1
                end
                if p.target ~= nil and p.target:is_valid() then
                    saw_npc_calls = saw_npc_calls + 1
                end
                local out = {
                    count = (p.count or 0) + 3.0,
                    label = "out",
                }
                if type(p.accept) == "boolean" then
                    return p.accept, out
                end
                return true, out
            end,
        })
    )" );

    caller_lua.script( R"(
        local hooks = require("ccb_hooks")
        ok_default = false
        ok_false = true
        vars_count = 0
        vars_label = ""
        vars_removed_present = true
        missing_errored = false
        call_eoc_absent = false
        ccb.runtime.handler("run_eoc_caller", function(event)
            call_eoc_absent = (ccb.runtime.call_eoc == nil)
            local out1 = nil
            ok_default, out1 = hooks.call("eoc_provider_test:test.provider_hook", {
                actor = event.character,
                target = partner_handle,
                count = 2,
                label = "in",
                removed = "drop_me",
            })
            vars_count = out1.count
            vars_label = out1.label
            vars_removed_present = out1.removed ~= nil

            ok_false = hooks.call("eoc_provider_test:test.provider_hook", {
                actor = event.character,
                count = 10,
                label = "deny",
                accept = false,
            })

            local ok, _ = pcall(hooks.call, "eoc_provider_test:test.missing_hook", {})
            missing_errored = not ok
        end)
    )" );

    cata::lua_platform::runtime_world_ready( true );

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

    const sol::protected_function_result scheduled =
        caller_ccb["tasks"]["after_character_turn"]( you_handle, 0, "run_eoc_caller" );
    REQUIRE( scheduled.valid() );
    ccb::domains::character::process_turn_tasks( you );

    CHECK( provider_lua["provider_calls"].get<int>() == 2 );
    CHECK( provider_lua["saw_u_calls"].get<int>() == 2 );
    CHECK( provider_lua["saw_npc_calls"].get<int>() == 1 );
    CHECK( caller_lua["ok_default"].get<bool>() );
    CHECK_FALSE( caller_lua["ok_false"].get<bool>() );
    CHECK( caller_lua["vars_count"].get<double>() == 5.0 );
    CHECK( caller_lua["vars_label"].get<std::string>() == "out" );
    CHECK_FALSE( caller_lua["vars_removed_present"].get<bool>() );
    CHECK( caller_lua["missing_errored"].get<bool>() );
    CHECK( caller_lua["call_eoc_absent"].get<bool>() );
}

TEST_CASE( "lua_platform_character_and_avatar_turn_tasks_roundtrip",
           "[lua][platform][eoc_compat][tasks][save_roundtrip]" )
{
    const restore_on_out_of_scope restore_time( calendar::turn );
    sol::state lua;
    lua.open_libraries( sol::lib::base );
    scoped_active_runtimes runtime_scope;
    clear_map_without_vision();
    clear_avatar();
    ccb::domains::character::clear_turn_tasks( get_avatar() );
    const on_out_of_scope cleanup( []() {
        ccb::domains::character::clear_turn_tasks( get_avatar() );
        clear_avatar();
    } );

    avatar &you = get_avatar();
    sol::table ccb = lua.create_table();
    const auto runtime = cata::lua_platform::make_runtime(
                             "eoc_task_roundtrip_test", 9103, lua );
    runtime_scope.owned.push_back( runtime );
    cata::lua_platform::install_runtime_api( runtime, lua, ccb );
    cata::lua_platform::set_active_runtimes( { runtime } );
    cata::lua_platform::runtime_world_ready( true );

    lua["ccb"] = ccb;
    lua.script( R"(
        char_runs = 0
        followup_runs = 0
        avatar_runs = 0
        ccb.runtime.handler("char_tick", function(event)
            char_runs = char_runs + 1
            ccb.tasks.after_character_turn(event.character, 2, "char_followup")
        end)
        ccb.runtime.handler("char_followup", function()
            followup_runs = followup_runs + 1
        end)
        ccb.runtime.handler("avatar_tick", function()
            avatar_runs = avatar_runs + 1
        end)
    )" );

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
    CHECK( g->sim_world().lua_avatar_turn_tasks.size() == 1 );

    // Character lua_turn_tasks round-trip and omit retired C++ EOC keys.
    std::ostringstream char_buf;
    JsonOut char_out( char_buf );
    you.serialize( char_out );
    const std::string char_json = char_buf.str();
    CHECK( char_json.find( "\"lua_turn_tasks\"" ) != std::string::npos );
    CHECK( char_json.find( "\"queued_eocs\"" ) == std::string::npos );
    CHECK( char_json.find( "\"inactive_effect_on_condition_vector\"" ) == std::string::npos );

    avatar restored;
    CHECK_FALSE( cata::lua_platform::has_character_turn_task(
                     restored, "eoc_task_roundtrip_test", "char_tick" ) );
    restored.deserialize( json_loader::from_string( char_json ).get_object() );
    CHECK( cata::lua_platform::has_character_turn_task(
               restored, "eoc_task_roundtrip_test", "char_tick" ) );

    calendar::turn += 1_turns;
    ccb::domains::character::process_turn_tasks( you );
    CHECK( lua["char_runs"].get<int>() == 1 );
    CHECK( lua["followup_runs"].get<int>() == 0 );
    CHECK( lua["avatar_runs"].get<int>() == 0 );
    CHECK( cata::lua_platform::has_character_turn_task(
               you, "eoc_task_roundtrip_test", "char_followup" ) );

    calendar::turn += 2_turns;
    ccb::domains::character::process_turn_tasks( you );
    CHECK( lua["followup_runs"].get<int>() == 1 );
    CHECK( lua["avatar_runs"].get<int>() == 1 );

    REQUIRE( ccb["tasks"]["after_avatar_turn"]( 10, "avatar_tick" ).valid() );
    REQUIRE( ccb["tasks"]["after_character_turn"]( you_handle, 10, "char_tick" ).valid() );
    ccb::domains::character::clear_turn_tasks( you );
    CHECK( you.identity().lua_turn_tasks.empty() );
    CHECK( g->sim_world().lua_avatar_turn_tasks.empty() );
}

TEST_CASE( "lua_platform_retired_eoc_compatibility_stubs",
           "[lua][platform][eoc_compat][contract]" )
{
    sol::state lua;
    lua.open_libraries( sol::lib::base );
    scoped_active_runtimes runtime_scope;
    sol::table ccb = lua.create_table();
    const auto runtime = cata::lua_platform::make_runtime(
                             "eoc_compat_stubs_test", 9104, lua );
    runtime_scope.owned.push_back( runtime );
    cata::lua_platform::install_runtime_api( runtime, lua, ccb );
    cata::lua_platform::set_active_runtimes( { runtime } );
    cata::lua_platform::runtime_world_ready( true );

    lua["ccb"] = ccb;
    lua["services"] = ccb["services"];
    lua.script( R"(
        eoc_id_valid = true
        ma_eoc_total = -1
        bio_act_total = -1
        bio_proc_total = -1
        bio_deact_total = -1
        ccb.runtime.handler("check_stubs", function()
            eoc_id_valid = services.types.id("effect_on_condition", "EOC_ANY"):is_valid()
            local ma_def = services.martial_arts.technique_definition(services.types.id("martial_art_technique", "tec_karate_rapid"))
            ma_eoc_total = ma_def.eocs.total
            local bio_def = services.bionics.definition(services.types.id("bionic", "bio_flashlight"))
            bio_act_total = bio_def.activation_eocs.total
            bio_proc_total = bio_def.processing_eocs.total
            bio_deact_total = bio_def.deactivation_eocs.total
        end)
    )" );

    avatar &you = get_avatar();
    const cata::lua_platform::game_handle you_handle =
        cata::lua_platform::game_handle::from_creature(
            you, { "avatar", you.getID().get_value(), 0, 0, 0, {} },
            cata::lua_platform::detail::runtime_handle_identity( runtime ),
            cata::lua_platform::runtime_world_generation() );
    REQUIRE( ccb["tasks"]["after_character_turn"]( you_handle, 0, "check_stubs" ).valid() );
    ccb::domains::character::process_turn_tasks( you );
    ccb::domains::character::clear_turn_tasks( you );

    CHECK_FALSE( lua["eoc_id_valid"].get<bool>() );
    CHECK( lua["ma_eoc_total"].get<int>() == 0 );
    CHECK( lua["bio_act_total"].get<int>() == 0 );
    CHECK( lua["bio_proc_total"].get<int>() == 0 );
    CHECK( lua["bio_deact_total"].get<int>() == 0 );

    cata::lua_platform::test::platform_mapgen_callback_transaction_test_fixture fixture;
    platform_mapgen_transaction_report report;
    platform_mapgen_callback_transaction transaction( fixture.data, &report );
    REQUIRE( transaction.ready() );
    const tripoint_bub_ms pos =
        cata::lua_platform::test::platform_mapgen_callback_transaction_test_fixture::position();
    const auto ctx_ptr = std::shared_ptr<cata::lua_platform::script_mapgen_context>(
                             std::shared_ptr<void> {}, &fixture.context );
    const sol::table retired_eoc_computer = lua.script( R"(
        return {
            name = "Test Terminal",
            eocs = { "legacy_computer_eoc" },
        }
    )" );
    CHECK_THROWS_WITH(
        cata::lua_platform::rt_services_detail::apply_platform_mapgen_computer(
            *runtime, ctx_ptr, retired_eoc_computer, pos.x(), pos.y() ),
        Catch::Matchers::Contains( "access_handler" ) &&
        Catch::Matchers::Contains( "ccb_hooks" ) );
    const sol::table empty_eoc_computer = lua.script( R"(
        return {
            name = "Empty EOC Terminal",
            eocs = {},
        }
    )" );
    CHECK_NOTHROW(
        cata::lua_platform::rt_services_detail::apply_platform_mapgen_computer(
            *runtime, ctx_ptr, empty_eoc_computer, pos.x(), pos.y() ) );
}
#endif // CATA_ENABLE_LUA_PLATFORM

TEST_CASE( "legacy_eoc_save_keys_are_safely_ignored_d1",
           "[eoc_compat][save_roundtrip][refactor_safety]" )
{
    clear_map_without_vision();
    clear_avatar();
    avatar &you = get_avatar();
    set_scenario( scenario::generic() );

    // Character::deserialize ignores legacy EOC keys while preserving lua_turn_tasks.
    you.identity().lua_turn_tasks.push_back( { calendar::turn_zero + 42_turns, "legacy_test_mod", "kept_handler", {} } );
    std::ostringstream buf;
    JsonOut out( buf );
    you.serialize( out );
    std::string json = buf.str();
    const std::size_t close_brace = json.rfind( '}' );
    REQUIRE( close_brace != std::string::npos );
    json.insert(
        close_brace,
        R"(,"queued_effect_on_conditions":[{"eoc":"EOC_OLD","time":10}],"queued_eocs":[{"eoc":"EOC_OLD2","time":20}],"inactive_eocs":["EOC_INACTIVE"],"inactive_effect_on_condition_vector":["EOC_INACTIVE2"])" );

    avatar restored;
    const std::string char_diag = capture_debugmsg_during( [&]() {
        restored.deserialize( json_loader::from_string( json ).get_object() );
    } );
    CAPTURE( char_diag );
    CHECK( char_diag.empty() );
    REQUIRE( restored.identity().lua_turn_tasks.size() == 1 );
    CHECK( restored.identity().lua_turn_tasks.front().mod == "legacy_test_mod" );
    CHECK( restored.identity().lua_turn_tasks.front().handler == "kept_handler" );
    you.identity().lua_turn_tasks.clear();

    // Portable player state loads cleanly without legacy queued_effect_on_conditions.
    std::ostringstream state_buf;
    JsonOut state_out( state_buf );
    ccb::domains::character::store_player_state( you,  state_out );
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
    REQUIRE( backpack.type->use_methods.size() == 1 );
    const std::string &method = backpack.type->use_methods.begin()->first;
    CHECK( method.find( "test_heavy_debug_backpack_use" ) != std::string::npos );
    const std::string diag = capture_debugmsg_during( [&]() {
        you.invoke_item( &backpack, method );
    } );
    CAPTURE( diag );
    CHECK( diag.empty() );
}
#endif
