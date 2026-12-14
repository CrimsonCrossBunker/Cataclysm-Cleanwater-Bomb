#include "domains/character/char_progression_social_ops.h"
#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM
#include <algorithm>
#include "domains/systems/calendar.h"
#include "domains/systems/cata_scope_helpers.h"
#include <cctype>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <initializer_list>
#include <istream>
#include <limits>
#include "scripting/lua_platform/lua_platform_loader.h"
#include "scripting/lua_platform/lua_platform_runtime.h"
#include <memory>
#include "domains/npc/npc.h"
#include <optional>
#include <sstream>
#include <stdexcept>
#include <string>
#include <string_view>
#include "domains/systems/type_id.h"
#include <utility>
#include <variant>
#include <vector>

#include "cata_catch.h"
#include "scripting/lua_platform/lua_platform_state.h"
#include "domains/systems/messages.h"
#include "domains/systems/debug.h"
#include "scripting/lua_platform/lua_platform_runtime_internal.h"
#include "avatar.h"
#include "domains/character/character_id.h"
#include "legacy_frontends/legacy_world_globals.h"
#include "scripting/lua_platform/lua_platform_handle.h"
#include "lua_platform_test_support.h"
#include "domains/items/item_group.h"
#include "domains/items/itype.h"
#include "domains/creatures/mounted_charge.h"
#include "domains/systems/flexbuffer_cache.h"
#include "domains/systems/flexbuffer_json.h"
#include "domains/systems/json.h"
#include "domains/systems/json_loader.h"
#include "domains/map/point.h"
#include "domains/systems/profession.h"
#include "domains/character/bodypart.h"
#include "domains/items/flag.h"
#include "scripting/lua_platform/lua_platform_bindings_values.h"
#include "scripting/lua_platform/lua_platform_registry.h"
#include "domains/dialogue/dialogue_predicates.h"
#include "domains/dialogue/dialogue.h"
#include "domains/character/character_martial_arts.h"
#include "domains/character/martialarts.h"
#include "domains/character/pimpl.h"
#include "scripting/lua_platform/lua_platform_vitamins.h"
#include "domains/character/vitamin.h"
#include "scripting/lua_platform/lua_platform_sol.h"


namespace merged_lua_platform_sound_test
{

static const efftype_id effect_sleep( "sleep" );

TEST_CASE( "lua_platform_audible_sound_reports_the_native_hearing_gate",
           "[lua][platform][sound][semantic]" )
{
    namespace platform = cata::lua_platform;
    platform::clear_active_runtimes();
    sol::state lua;
    lua.open_libraries( sol::lib::base );
    sol::table ccb = lua.create_table();
    const std::shared_ptr<platform::runtime> owner = platform::make_runtime(
            "lua_platform_sound_test", 6107, lua );
    const on_out_of_scope clear_runtimes( []() {
        platform::clear_active_runtimes();
    } );
    platform::install_runtime_api( owner, lua, ccb );
    platform::set_active_runtimes( { owner } );
    owner->world_is_ready = true;
    lua["ccb"] = ccb;

    avatar &player = get_avatar();
    const bool already_sleeping = player.has_effect( effect_sleep );
    if( !already_sleeping ) {
        player.add_effect( effect_sleep, 10_turns );
    }
    const on_out_of_scope restore_sleep( [&player, already_sleeping]() {
        if( !already_sleeping ) {
            player.remove_effect( effect_sleep );
        }
    } );

    platform::detail::callback_scope active_callback( *owner );
    const sol::protected_function_result result = lua.safe_script( R"(
        local played = ccb.services.sound.play_if_audible(
            "bionics", "sound_test", 20)
        assert(played == false)
        assert(not pcall(ccb.services.sound.play_if_audible,
            "bionics", "sound_test", 129))
    )", sol::script_pass_on_error );
    if( !result.valid() ) {
        const sol::error error = result;
        INFO( error.what() );
    }
    REQUIRE( result.valid() );

    const sol::protected_function_result emit_result = lua.safe_script( R"(
        local snapshot = ccb.services.characters.snapshot(
            ccb.services.characters.avatar())
        assert(snapshot.ok)
        ccb.services.sound.emit(
            snapshot.value.creature.position, 0, "background",
            ccb.services.translate("A faint sound."), false)
        assert(not pcall(ccb.services.sound.emit,
            snapshot.value.creature.position, 1001, "background", "too loud", false))
    )", sol::script_pass_on_error );
    if( !emit_result.valid() ) {
        const sol::error error = emit_result;
        INFO( error.what() );
    }
    REQUIRE( emit_result.valid() );
}

} // namespace merged_lua_platform_sound_test

namespace merged_lua_platform_state_keys_test
{

TEST_CASE( "lua_platform_state_keys_are_paged_and_owner_scoped",
           "[lua][platform][state]" )
{
    namespace platform = cata::lua_platform;
    platform::shutdown();
    const platform_lua_test_directory first;
    const platform_lua_test_directory second;
    const on_out_of_scope cleanup( []() {
        platform::shutdown();
    } );
    first.write( std::filesystem::u8path( "main.lua" ), R"lua(
local ccb = require("ccb")
assert(not pcall(ccb.state.world.keys))
ccb.runtime.handler("initialize", function()
    ccb.state.world.set("zeta", 3)
    ccb.state.world.set("alpha", "kept private")
    ccb.state.world.set("middle", true)
    ccb.state.character.set("character_only", 1)
end)
ccb.runtime.on("world_ready", "initialize")
)lua" );
    second.write( std::filesystem::u8path( "main.lua" ), R"lua(
local ccb = require("ccb")
ccb.runtime.handler("initialize", function()
    ccb.state.world.set("other_mod_only", 99)
end)
ccb.runtime.on("world_ready", "initialize")
)lua" );
    std::string error;
    REQUIRE( platform::prepare_mods( {
        { "state-keys-first", first.root, first.root / std::filesystem::u8path( "main.lua" ) },
        { "state-keys-second", second.root, second.root / std::filesystem::u8path( "main.lua" ) }
    }, error ) );
    REQUIRE( platform::apply_prepared_content( error ) );
    REQUIRE( platform::validate_finalized_prepared_content( error ) );
    platform::commit_prepared_mods();
    platform::runtime_world_ready( true );
    const std::shared_ptr<platform::runtime> owner = platform::detail::find_active_runtime(
            "state-keys-first" );
    REQUIRE( owner );
    const auto run = [&owner]( const std::string_view source ) {
        const sol::protected_function_result result = owner->lua->safe_script(
                source, sol::script_pass_on_error );
        if( !result.valid() ) {
            const sol::error failure = result;
            INFO( failure.what() );
            REQUIRE( result.valid() );
        }
    };
    run( R"lua(
local ccb = require("ccb")
local page = ccb.state.world.keys(nil, 2)
assert(page.total == 3 and page.matched == 3 and page.returned == 2 and page.limit == 2)
assert(page.items[1] == "alpha" and page.items[2] == "middle")
assert(page.truncated and page.next_after == "middle")
assert(page.values == nil)
local tail = ccb.state.world.keys(page.next_after, 2)
assert(tail.total == 3 and tail.matched == 1 and tail.returned == 1)
assert(tail.items[1] == "zeta" and not tail.truncated and tail.next_after == nil)
assert(ccb.state.world.keys("nonexistent").items[1] == "zeta")
assert(ccb.state.world.keys("zzzz").returned == 0)
assert(ccb.state.world.keys().limit == 20)
assert(ccb.state.character.keys().items[1] == "character_only")
page.items[1] = "modified snapshot"
assert(ccb.state.world.get("alpha") == "kept private")
assert(ccb.state.world.keys(nil, 1).items[1] == "alpha")
assert(not pcall(ccb.state.world.keys, nil, 0))
assert(not pcall(ccb.state.world.keys, nil, 201))
ccb.state.world.set("binary\0key", 1)
local binary_page = ccb.state.world.keys("alpha", 1)
assert(binary_page.items[1] == "binary\0key")
assert(ccb.state.world.keys(binary_page.next_after, 1).items[1] == "middle")
ccb.state.world.set("middle", nil)
assert(ccb.state.world.keys().total == 3)
ccb.state.world.set("中文", 1)
assert(ccb.state.world.keys("zeta", 1).items[1] == "中文")
saved_keys = ccb.state.world.keys
)lua" );
    platform::clear_active_runtimes();
    run( "assert(not pcall(saved_keys))" );
}

} // namespace merged_lua_platform_state_keys_test

namespace merged_lua_platform_string_comparison_test
{

TEST_CASE( "lua_platform_string_comparison_native_short_circuit_contract",
           "[lua][platform][string_comparison][semantic]" )
{
    avatar player;
    npc partner;
    player.normalize();
    partner.normalize();
    player.set_value( "comparison", "alpha" );
    partner.set_value( "comparison", "alpha" );
    player.set_value( "nonstring", 42.0 );
    dialogue context( get_talker_for( player ), get_talker_for( partner ) );
    str_or_var u_comp;
    u_comp.val = var_info( var_type::u, "comparison" );
    str_or_var n_comp;
    n_comp.val = var_info( var_type::npc, "comparison" );
    str_or_var u_bad;
    u_bad.val = var_info( var_type::u, "nonstring" );
    const talk_predicate short_circuit_any =
        dialogue_data::any_equal( { u_comp, n_comp, u_bad } );
    // Evaluating u_bad logs a Type mismatch diagnostic; matching the first pair stops early.
    bool result = false;
    const std::string diagnostic = capture_debugmsg_during( [&]() {
        result = short_circuit_any( context );
    } );
    CHECK( result );
    CHECK( diagnostic.empty() );
    CHECK_FALSE( dialogue_data::any_equal( {} )( context ) );
    CHECK_FALSE( dialogue_data::any_equal( { str_or_var( "only" ) } )( context ) );
    CHECK_FALSE( dialogue_data::any_equal( { str_or_var( "a" ), str_or_var( "b" ), str_or_var( "c" ) } )( context ) );
    CHECK( dialogue_data::any_equal( { str_or_var( "a" ), str_or_var( "b" ), str_or_var( "a" ) } )( context ) );
}

} // namespace merged_lua_platform_string_comparison_test

namespace merged_lua_platform_technique_cooldown_test
{

static const matec_id test_active_cooldown_strike( "test_active_cooldown_strike" );

TEST_CASE( "lua_platform_technique_cooldown_validates_results_and_preserves_native_fallback",
           "[lua][platform][active_technique][cooldown]" )
{
    namespace platform = cata::lua_platform;
    const auto previous = platform::detail::active_runtimes;
    sol::state lua;
    lua.open_libraries( sol::lib::base, sol::lib::math );
    const auto owner = platform::make_runtime( "cooldown-test", 9011, lua );
    sol::table ccb = lua.create_table();
    platform::install_runtime_api( owner, lua, ccb );
    lua["ccb"] = ccb;
    platform::set_active_runtimes( { owner } );
    owner->world_is_ready = true;
    const on_out_of_scope cleanup( [&previous]() {
        platform::set_active_runtimes( previous );
        debug_reset_error_observed();
    } );
    avatar character;
    character.normalize();
    ccb::domains::character::setID( character,  character_id( 9012 ), true );
    ma_technique technique;
    technique.id = test_active_cooldown_strike;
    technique.cooldown = 8_seconds;
    technique.lua_platform_mod = "cooldown-test";
    technique.lua_platform_cooldown_handler = "unavailable";
    CHECK( technique.activation_cooldown( character ) == 8_seconds );

    const std::vector<std::string> results = {
        "context.base_cooldown_seconds / 2", "0.1", "0", "86400",
        "nil", "true", "'4'", "-1", "86401", "0/0", "math.huge", "2, 3", "error('test failure')"
    };
    for( std::size_t index = 0; index < results.size(); ++index ) {
        INFO( results[index] );
        const std::string handler = "duration_" + std::to_string( index );
        const sol::protected_function_result registered = lua.safe_script(
                "ccb.runtime.handler('" + handler + "', function(context) "
                "assert(context.technique_id == 'test_active_cooldown_strike') "
                "assert(context.character ~= nil) "
                "assert(context.weapon_id == '') "
                "assert(context.base_cooldown_seconds == 8) "
                "return " + results[index] + " end)", sol::script_pass_on_error );
        REQUIRE( registered.valid() );
        technique.lua_platform_cooldown_handler = handler;
        const std::vector<time_duration> expected = { 4_seconds, 1_seconds, 0_seconds, 1_days };
        CHECK( technique.activation_cooldown( character ) ==
               ( index < expected.size() ? expected[index] : 8_seconds ) );
        CHECK( owner->callback_depth == 0 );
    }
    owner->world_is_ready = false;
    CHECK( technique.activation_cooldown( character ) == 8_seconds );
}

TEST_CASE( "lua_platform_technique_state_is_a_detached_read_only_cooldown_snapshot",
           "[lua][platform][active_technique][cooldown]" )
{
    namespace platform = cata::lua_platform;
    const auto previous = platform::detail::active_runtimes;
    sol::state lua;
    const auto owner = platform::make_runtime( "cooldown-state", 9013, lua );
    sol::table ccb = lua.create_table();
    platform::install_runtime_api( owner, lua, ccb );
    platform::set_active_runtimes( { owner } );
    owner->world_is_ready = true;
    const on_out_of_scope cleanup( [&previous]() {
        platform::set_active_runtimes( previous );
    } );
    avatar character;
    character.normalize();
    ccb::domains::character::setID( character,  character_id( 9014 ), true );
    const matec_id &technique = test_active_cooldown_strike;
    character.progression().martial_arts_data->start_technique_cooldown( technique, 8_seconds, calendar::turn );
    const platform::game_handle handle = platform::game_handle::from_creature(
            character, { "avatar", character.getID().get_value(), 0, 0, 0, {} },
            platform::detail::runtime_handle_identity( owner ), platform::runtime_world_generation() );
    sol::protected_function get_state = ccb["services"]["martial_arts"]["technique_state"];
    const platform::script_game_id id( "martial_art_technique", technique.str() );
    sol::protected_function_result call = get_state( handle, id );
    REQUIRE( call.valid() );
    sol::table result = call;
    REQUIRE( result["ok"].get<bool>() );
    sol::table snapshot = result["value"];
    CHECK( snapshot["remaining_seconds"].get<double>() == 8.0 );
    CHECK( snapshot["base_cooldown_seconds"].get<double>() == 8.0 );
    snapshot["remaining_seconds"] = 0;
    CHECK( character.progression().martial_arts_data->technique_cooldown_remaining( technique, calendar::turn ) == 8_seconds );
    call = get_state( handle, platform::script_game_id( "item", "rock" ) );
    CHECK_FALSE( call.valid() );
}

} // namespace merged_lua_platform_technique_cooldown_test

namespace merged_lua_platform_vitamin_definitions_test
{

TEST_CASE( "lua_platform_vitamin_definition_order", "[lua][vitamins]" )
{
    sol::state lua;
    sol::table services = lua.create_table();
    auto owner = cata::lua_platform::make_game_handle_runtime_owner();
    cata::lua_platform::game_handle_runtime runtime{ owner, 1 };
    cata::lua_platform::install_value_type_api( lua, services, []() {} );
    cata::lua_platform::install_vitamin_api( services, [runtime]() {
        return runtime;
    }, []() {
        return std::size_t{ 1 };
    }, []() {}, []() {} );
    sol::protected_function definitions = services["vitamins"]["definitions"];
    CHECK( vitamin_id( "blood" )->rate() == -6_seconds );
    CHECK( vitamin_id( "redcells" )->rate() == -12_seconds );
    const auto chelator = vitamin_id( "mutagen_chelator" )->decays_into();
    REQUIRE_FALSE( chelator.empty() );
    CHECK( chelator.front().first == vitamin_id( "mutagen" ) );
    CHECK( chelator.front().second == -2 );
    const auto &native = vitamin::all();
    REQUIRE( native.size() > 2 );
    std::vector<std::string> sorted;
    for( const vitamin &definition : native ) {
        sorted.push_back( definition.get_id().str() );
    }
    std::sort( sorted.begin(), sorted.end() );
    for( const std::string &order : {
             std::string( "native" ), std::string( "id" ), std::string()
         } ) {
        sol::table options = lua.create_table();
        if( !order.empty() ) {
            options["order"] = order;
        }
        options["offset"] = 1;
        options["limit"] = 2;
        sol::protected_function_result call = definitions( options );
        REQUIRE( call.valid() );
        sol::table page = call;
        sol::table items = page["items"];
        REQUIRE( items.size() == 2 );
        for( std::size_t index = 1; index <= 2; ++index ) {
            sol::table item = items[index];
            const std::string expected = order == "native" ? native[index].get_id().str() : sorted[index];
            CHECK( item["id"].get<cata::lua_platform::script_game_id>().value() == expected );
        }
    }
    const auto lower = []( std::string text ) {
        std::transform( text.begin(), text.end(), text.begin(), []( unsigned char ch ) {
            return static_cast<char>( std::tolower( ch ) );
        } );
        return text;
    };
    const std::string query = "a";
    std::vector<std::string> expected_filtered;
    for( const vitamin &definition : native ) {
        if( lower( definition.get_id().str() ).find( query ) != std::string::npos ||
            lower( definition.name() ).find( query ) != std::string::npos ) {
            expected_filtered.push_back( definition.get_id().str() );
        }
    }
    REQUIRE_FALSE( expected_filtered.empty() );
    for( std::size_t offset = 0; offset < expected_filtered.size(); ++offset ) {
        sol::table options = lua.create_table();
        options["order"] = "native";
        options["query"] = query;
        options["offset"] = offset;
        options["limit"] = 1;
        sol::protected_function_result call = definitions( options );
        REQUIRE( call.valid() );
        sol::table page = call;
        CHECK( page["total"].get<std::size_t>() == expected_filtered.size() );
        sol::table item = page["items"][1];
        CHECK( item["id"].get<cata::lua_platform::script_game_id>().value() == expected_filtered[offset] );
    }
    sol::table invalid = lua.create_table();
    invalid["order"] = "invalid";
    CHECK_FALSE( definitions( invalid ).valid() );
    invalid["order"] = false;
    CHECK_FALSE( definitions( invalid ).valid() );
}

} // namespace merged_lua_platform_vitamin_definitions_test

#endif // CATA_ENABLE_LUA_PLATFORM
