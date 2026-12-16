#include "domains/character/char_combat_ops.h"
#include "domains/character/char_progression_social_ops.h"
#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM

#include <vector>
#include <set>
#include <memory>
#include "domains/systems/units.h"
#include "domains/map/point.h"
#include "domains/character/pimpl.h"
#include "item.h"
#include "domains/creatures/creature.h"
#include "domains/systems/coordinates.h"
#include "domains/systems/calendar.h"
#include "domains/combat/bonuses.h"
#include <cstddef>
#include <cstdint>
#include <functional>
#include <initializer_list>
#include <string>

#include "cata_catch.h"
#include "avatar.h"
#include "domains/systems/cata_scope_helpers.h"
#include "domains/character/character_martial_arts.h"
#include "domains/systems/debug.h"
#include "domains/combat/damage.h"
#include "domains/character/effect.h"
#include "domains/character/effect_source.h"
#include "domains/items/item_location.h"
#include "legacy_frontends/legacy_world_globals.h"
#include "scripting/lua_platform/lua_platform_bindings_values.h"
#include "scripting/lua_platform/lua_platform_handle.h"
#include "scripting/lua_platform/lua_platform_martial_arts.h"
#include "scripting/lua_platform/lua_platform_runtime.h"
#include "scripting/lua_platform/lua_platform_runtime_internal.h"
#include "scripting/lua_platform/lua_platform_sol.h"
#include "domains/character/martialarts.h"
#include "domains/map/map.h"
#include "domains/map/map_helpers.h"
#include "map_helpers_tests.h"
#include "domains/creatures/monster.h"
#include "player_helpers.h"
#include "domains/character/skill.h"
#include "domains/systems/translation.h"
#include "domains/systems/type_id.h"

static const efftype_id effect_martial_grapple( "martial_grapple" );

static const matec_id RAPID( "RAPID" );
static const matec_id lua_cooldown_validation( "lua_cooldown_validation" );
static const matec_id lua_local_strike( "lua_local_strike" );
static const matec_id lua_position_authoring( "lua_position_authoring" );
static const matec_id lua_style_grip( "lua_style_grip" );
static const matec_id tec_grapple_hold( "tec_grapple_hold" );
static const matec_id tec_lua_boxing_cross( "tec_lua_boxing_cross" );
static const matec_id tec_lua_boxing_double_jab( "tec_lua_boxing_double_jab" );
static const matec_id tec_lua_boxing_opening_cross( "tec_lua_boxing_opening_cross" );
static const matec_id tec_lua_muay_clinch_knee( "tec_lua_muay_clinch_knee" );
static const matec_id tec_lua_muay_push_kick( "tec_lua_muay_push_kick" );
static const matec_id tec_lua_staff_long_thrust( "tec_lua_staff_long_thrust" );
static const matec_id tec_lua_wingchun_chain( "tec_lua_wingchun_chain" );
static const matec_id tec_rapid_window_break( "tec_rapid_window_break" );
static const matec_id tec_shadow_combination( "tec_shadow_combination" );
static const matec_id tec_weapon_breach( "tec_weapon_breach" );
static const matec_id tech_base_headbutt( "tech_base_headbutt" );
static const matec_id test_active_strike( "test_active_strike" );
static const matec_id test_manual_cooldown_strike( "test_manual_cooldown_strike" );

static const matype_id lua_local_style( "lua_local_style" );
static const matype_id style_brawling( "style_brawling" );
static const matype_id style_judo( "style_judo" );
static const matype_id test_style_ma1( "test_style_ma1" );

TEST_CASE( "lua_platform_technique_short_description_matches_native_string_mutator",
           "[lua][platform][martial_arts][semantic]" )
{
    REQUIRE( tech_base_headbutt.is_valid() );
    const std::string expected = tech_base_headbutt->description.translated();
    REQUIRE_FALSE( expected.empty() );
    REQUIRE( expected != tech_base_headbutt->get_description() );

    sol::state lua;
    sol::table services = lua.create_table();
    cata::lua_platform::install_value_type_api( lua, services, []() {} );
    const cata::lua_platform::game_handle_runtime_owner_ptr owner =
        cata::lua_platform::make_game_handle_runtime_owner();
    const cata::lua_platform::game_handle_runtime generation{ owner, 1 };
    cata::lua_platform::install_martial_art_api(
    services, [generation]() {
        return generation;
    }, []() {
        return std::size_t( 1 );
    }, []() {}, []() {} );
    sol::protected_function get = services["martial_arts"]["technique_definition"];
    sol::protected_function_result call = get(
            cata::lua_platform::script_game_id( "martial_art_technique", tech_base_headbutt.str() ) );
    REQUIRE( call.valid() );
    sol::table snapshot = call;
    CHECK( snapshot["flavor_description"].get<std::string>() == expected );
    CHECK( snapshot["description"].get<std::string>() == tech_base_headbutt->get_description() );
    CHECK( snapshot["name"].get<std::string>() == tech_base_headbutt->name.translated() );
    CHECK( snapshot["manual_activation"].get<bool>() );
    CHECK( snapshot["cooldown_turns"].get<int>() == 0 );

    call = get( cata::lua_platform::script_game_id( "martial_art_technique",
                "test_manual_cooldown_strike" ) );
    REQUIRE( call.valid() );
    snapshot = call;
    CHECK( snapshot["cooldown_turns"].get<int>() == 10 );

    REQUIRE( RAPID.is_valid() );
    call = get( cata::lua_platform::script_game_id( "martial_art_technique", RAPID.str() ) );
    REQUIRE( call.valid() );
    snapshot = call;
    CHECK( snapshot["manual_activation"].get<bool>() );

    call = get( cata::lua_platform::script_game_id( "martial_art_technique",
                "tec_bojutsu_frontstrike" ) );
    REQUIRE( call.valid() );
    snapshot = call;
    CHECK_FALSE( snapshot["manual_activation"].get<bool>() );

    call = get( cata::lua_platform::script_game_id( "martial_art_technique", "PENETRATE" ) );
    REQUIRE( call.valid() );
    snapshot = call;
    CHECK_FALSE( snapshot["manual_activation"].get<bool>() );
}

TEST_CASE( "lua_platform_technique_cooldown_authoring_validates_ranges",
           "[lua][platform][martial_arts][cooldown][content]" )
{
    namespace platform = cata::lua_platform;
    const bool manual_activation = GENERATE( false, true );
    const std::int64_t cooldown = GENERATE( std::int64_t( -1 ), std::int64_t( 0 ),
                                            std::int64_t( 10 ),
                                            std::int64_t( 86400 ),
                                            std::int64_t( 86400 ) + 1 );
    CAPTURE( manual_activation, cooldown );
    sol::state lua;
    sol::table ccb = lua.create_table();
    const auto runtime = platform::make_runtime( "technique-cooldown", 1, lua );
    const on_out_of_scope cleanup( [runtime]() {
        platform::rollback_runtime_content( runtime );
    } );
    platform::install_runtime_api( runtime, lua, ccb );
    lua["ccb"] = ccb;
    lua["manual_activation"] = manual_activation;
    lua["cooldown"] = cooldown;
    const sol::protected_function_result call = lua.safe_script( R"lua(
local technique = ccb.content.Technique {
    id = "lua_cooldown_validation", name = "Cooldown validation",
    manual_activation = manual_activation, cooldown_turns = cooldown,
}
technique:attack_vector("vector_null")
ccb.content.add(technique)
)lua", sol::script_pass_on_error );
    REQUIRE( call.valid() );
    std::string error;
    const bool valid = platform::validate_runtime( runtime, true, error );
    INFO( error );
    const bool expected = cooldown >= 0 && cooldown <= 86400 &&
                          ( cooldown == 0 || manual_activation );
    CHECK( valid == expected );
    if( valid ) {
        REQUIRE( platform::apply_runtime_content( runtime, error ) );

        REQUIRE( lua_cooldown_validation.is_valid() );
        CHECK( lua_cooldown_validation->cooldown == time_duration::from_turns( cooldown ) );
        platform::rollback_runtime_content( runtime );
        CHECK_FALSE( lua_cooldown_validation.is_valid() );
    } else {
        CHECK_FALSE( error.empty() );
    }
}

TEST_CASE( "lua_platform_technique_cooldown_replacement_restores_native_definition",
           "[lua][platform][martial_arts][cooldown][content]" )
{
    namespace platform = cata::lua_platform;
    const bool explicit_cooldown = GENERATE( false, true );

    REQUIRE( test_manual_cooldown_strike.is_valid() );
    const time_duration original_cooldown = test_manual_cooldown_strike->cooldown;
    REQUIRE( original_cooldown == 10_seconds );
    sol::state lua;
    sol::table ccb = lua.create_table();
    const auto runtime = platform::make_runtime( "technique-cooldown-replacement", 1, lua );
    const on_out_of_scope cleanup( [runtime]() {
        platform::rollback_runtime_content( runtime );
    } );
    platform::install_runtime_api( runtime, lua, ccb );
    lua["ccb"] = ccb;
    if( explicit_cooldown ) {
        lua["cooldown"] = 17;
    }
    const sol::protected_function_result call = lua.safe_script( R"lua(
local technique = ccb.content.Technique {
    id = "test_manual_cooldown_strike", name = "Replacement cooldown",
    manual_activation = true, cooldown_turns = cooldown,
}
technique:attack_vector("vector_null")
ccb.content.replace(technique)
)lua", sol::script_pass_on_error );
    REQUIRE( call.valid() );
    std::string error;
    INFO( error );
    REQUIRE( platform::validate_runtime( runtime, true, error ) );
    REQUIRE( platform::apply_runtime_content( runtime, error ) );
    CHECK( test_manual_cooldown_strike->cooldown == ( explicit_cooldown ? 17_seconds : 0_turns ) );
    platform::rollback_runtime_content( runtime );
    REQUIRE( test_manual_cooldown_strike.is_valid() );
    CHECK( test_manual_cooldown_strike->cooldown == original_cooldown );
}

TEST_CASE( "lua_platform_technique_cooldown_changes_content_fingerprint",
           "[lua][platform][martial_arts][cooldown][content]" )
{
    namespace platform = cata::lua_platform;
    std::string previous_fingerprint;
    for( const int cooldown : { 0, 10 } ) {
        sol::state lua;
        sol::table ccb = lua.create_table();
        const auto runtime = platform::make_runtime( "technique-cooldown-fingerprint", 1, lua );
        const on_out_of_scope cleanup( [runtime]() {
            platform::rollback_runtime_content( runtime );
        } );
        platform::install_runtime_api( runtime, lua, ccb );
        lua["ccb"] = ccb;
        lua["cooldown"] = cooldown;
        const sol::protected_function_result call = lua.safe_script( R"lua(
local technique = ccb.content.Technique {
    id = "lua_cooldown_fingerprint", name = "Cooldown fingerprint",
    manual_activation = true, cooldown_turns = cooldown,
}
technique:attack_vector("vector_null")
ccb.content.add(technique)
)lua", sol::script_pass_on_error );
        REQUIRE( call.valid() );
        std::string error;
        INFO( error );
        REQUIRE( platform::validate_runtime( runtime, true, error ) );
        const std::string fingerprint = platform::runtime_fingerprint( runtime );
        CHECK_FALSE( fingerprint.empty() );
        if( !previous_fingerprint.empty() ) {
            CHECK( fingerprint != previous_fingerprint );
        }
        previous_fingerprint = fingerprint;
    }
}

TEST_CASE( "lua_platform_grapple_authoring_validates_and_rolls_back",
           "[lua][platform][martial_arts][grappling][content]" )
{
    namespace platform = cata::lua_platform;
    const std::string fields = GENERATE( std::string(),
                                         std::string( "grapple_action = 'invalid'," ),
                                         std::string( "manual_activation = false," ),
                                         std::string( "crit_tec = true," ),
                                         std::string( "strictly_unarmed = false," ),
                                         std::string( "reach_ok = true," ),
                                         std::string( "grapple_power = 0," ),
                                         std::string( "grapple_power = 2147483648," ),
                                         std::string( "grapple_stamina = -1," ),
                                         std::string( "grapple_cooldown_turns = 0," ),
                                         std::string( "grapple_cooldown_turns = 2147483648," ),
                                         std::string( "grapple_plan = 'missing'," ) );
    CAPTURE( fields );

    REQUIRE( tec_grapple_hold.is_valid() );
    const ma_technique original = ma_technique( tec_grapple_hold.obj() );
    sol::state lua;
    sol::table ccb = lua.create_table();
    const auto runtime = platform::make_runtime( "grapple-authoring", 1, lua );
    const on_out_of_scope cleanup( [runtime]() {
        platform::rollback_runtime_content( runtime );
    } );
    platform::install_runtime_api( runtime, lua, ccb );
    lua["ccb"] = ccb;
    const sol::protected_function_result call = lua.safe_script( R"lua(
ccb.runtime.handler("plan", function(context) return {allowed = false} end, 1)
local technique = ccb.content.Technique {
    id = "tec_grapple_hold", name = "Lua grip",
    manual_activation = true, unarmed_allowed = true, strictly_unarmed = true,
    grapple_action = "hold", grapple_power = 110, grapple_stamina = 5,
    grapple_cooldown_turns = 2, grapple_plan = "plan",
)lua" + fields + R"lua(
}
technique:attack_vector("vector_punch")
ccb.content.replace(technique)
)lua", sol::script_pass_on_error );
    REQUIRE( call.valid() );
    std::string error;
    const bool valid = platform::validate_runtime( runtime, true, error );
    INFO( error );
    REQUIRE( valid == fields.empty() );
    if( valid ) {
        REQUIRE( platform::apply_runtime_content( runtime, error ) );
        CHECK( tec_grapple_hold->grapple_action == "hold" );
        CHECK( tec_grapple_hold->grapple_power == 110 );
        CHECK( tec_grapple_hold->grapple_stamina == 5 );
        CHECK( tec_grapple_hold->grapple_cooldown == 2_seconds );
        CHECK( tec_grapple_hold->lua_platform_grapple_handler == "plan" );
        platform::rollback_runtime_content( runtime );
        CHECK( tec_grapple_hold->grapple_power == original.grapple_power );
        CHECK( tec_grapple_hold->lua_platform_grapple_handler == original.lua_platform_grapple_handler );
        CHECK( tec_grapple_hold->lua_platform_mod == original.lua_platform_mod );
    }
}

TEST_CASE( "lua_platform_grapple_execution_uses_plan_without_double_charging",
           "[lua][platform][martial_arts][grappling][active_technique]" )
{
    namespace platform = cata::lua_platform;
    const std::string mode = GENERATE( "ok", "reject", "missing_runtime", "exception",
                                       "missing_field", "fractional_cost", "negative_cost", "overflow", "nan_damage",
                                       "non_table", "string_allowed", "string_cost", "zero_duration", "infinite_damage" );
    CAPTURE( mode );
    clear_avatar();
    clear_map();
    avatar &attacker = get_avatar();
    const tripoint_bub_ms origin( 60, 60, 0 );
    attacker.setpos( get_map(), origin );
    ccb::domains::character::set_all_skills( attacker,  5 );
    attacker.remove_weapon();

    attacker.progression().martial_arts_data->add_martialart( style_judo );
    attacker.progression().martial_arts_data->set_style( style_judo );
    attacker.set_moves( 1000 );
    attacker.set_stamina( attacker.get_stamina_max() );
    monster &target = spawn_test_monster( "mon_zombie", origin + tripoint::east );

    const auto previous_runtimes = std::vector( platform::detail::active_runtime_values() );
    sol::state lua;
    sol::table ccb = lua.create_table();
    const auto runtime = platform::make_runtime( "grapple-execution", 1, lua );
    const on_out_of_scope cleanup( [previous_runtimes, runtime]() {
        platform::rollback_runtime_content( runtime );
        platform::discard_runtime( runtime );
        platform::set_active_runtimes( previous_runtimes );
    } );
    platform::install_runtime_api( runtime, lua, ccb );
    lua["ccb"] = ccb;
    lua["mode"] = mode;
    const sol::protected_function_result call = lua.safe_script( R"lua(
calls = 0
ccb.runtime.handler("plan", function(context)
    calls = calls + 1
    payload = context
    local plan = {allowed = true, stamina_cost = 17, move_cost = 123, duration_turns = 7, damage = 0}
    if mode == "reject" then return {allowed = false} end
    if mode == "exception" then return context.missing.field end
    if mode == "non_table" then return true end
    if mode == "string_allowed" then plan.allowed = "true" end
    if mode == "string_cost" then plan.stamina_cost = "17" end
    if mode == "zero_duration" then plan.duration_turns = 0 end
    if mode == "infinite_damage" then plan.damage = 1 / 0 end
    if mode == "missing_field" then plan.move_cost = nil end
    if mode == "fractional_cost" then plan.move_cost = 1.5 end
    if mode == "negative_cost" then plan.stamina_cost = -1 end
    if mode == "overflow" then plan.duration_turns = 2147483648 end
    if mode == "nan_damage" then plan.damage = 0 / 0 end
    return plan
end, 1)
local technique = ccb.content.Technique {
    id = "tec_grapple_hold", name = "Scripted grip",
    manual_activation = true, unarmed_allowed = true, strictly_unarmed = true,
    grapple_action = "hold", grapple_power = 100, grapple_stamina = 5,
    grapple_cooldown_turns = 2, grapple_plan = "plan",
}
technique:attack_vector("vector_punch")
ccb.content.replace(technique)
)lua", sol::script_pass_on_error );
    REQUIRE( call.valid() );
    std::string error;
    INFO( error );
    REQUIRE( platform::validate_runtime( runtime, true, error ) );
    REQUIRE( platform::apply_runtime_content( runtime, error ) );
    platform::set_active_runtimes( { runtime } );
    platform::runtime_world_ready( true );
    if( mode == "missing_runtime" ) {
        platform::set_active_runtimes( {} );
    }
    const int stamina = attacker.get_stamina();
    const int moves = attacker.get_moves();
    const int hitpoints = target.get_hp();

    REQUIRE_FALSE( debug_has_error_been_observed() );
    const bool executed = ccb::domains::character::use_active_technique( attacker,  target, tec_grapple_hold );
    const bool expected_diagnostic = mode != "ok" && mode != "reject" && mode != "missing_runtime";
    CHECK( debug_has_error_been_observed() == expected_diagnostic );
    if( expected_diagnostic ) {
        debug_reset_error_observed();
    }
    CHECK( executed == ( mode == "ok" ) );
    CHECK( lua["calls"].get<int>() == ( mode == "missing_runtime" ? 0 : 1 ) );
    CHECK( target.get_hp() == hitpoints );
    if( executed ) {
        CHECK( attacker.get_stamina() == stamina - 17 );
        CHECK( attacker.get_moves() == moves - 123 );
        REQUIRE( target.has_effect( effect_martial_grapple ) );
        CHECK( target.get_effect( effect_martial_grapple ).get_duration() == 7_seconds );
        CHECK( attacker.has_effect( tec_grapple_hold->grapple_cooldown_effect() ) );
        sol::table payload = lua["payload"];
        CHECK( payload["technique_id"].get<std::string>() == tec_grapple_hold.str() );
        CHECK( payload["strength"].get<int>() == attacker.get_str() );
        CHECK( payload["unarmed_skill"].get<double>() == Approx( 5.0 ) );
        CHECK( payload["target_weight_kg"].get<double>() > 0.0 );
    } else {
        CHECK( attacker.get_stamina() == stamina );
        CHECK( attacker.get_moves() == moves );
        CHECK_FALSE( target.has_effect( effect_martial_grapple ) );
        CHECK_FALSE( attacker.has_effect( tec_grapple_hold->grapple_cooldown_effect() ) );
    }
}

TEST_CASE( "lua_platform_technique_style_additions_preserve_and_rollback_native_styles",
           "[lua][platform][martial_arts][content]" )
{
    namespace platform = cata::lua_platform;
    const bool invalid_style = GENERATE( false, true );

    const martialart original = martialart( *style_brawling );
    sol::state lua;
    sol::table ccb = lua.create_table();
    const auto runtime = platform::make_runtime( "technique-styles", 1, lua );
    const on_out_of_scope cleanup( [runtime]() {
        platform::rollback_runtime_content( runtime );
    } );
    platform::install_runtime_api( runtime, lua, ccb );
    lua["ccb"] = ccb;
    lua["style_id"] = invalid_style ? "missing_lua_style" : style_brawling.str();
    const sol::protected_function_result call = lua.safe_script( R"lua(
local technique = ccb.content.Technique { id = "lua_style_grip", name = "Style grip" }
technique:attack_vector("vector_punch")
technique:style(style_id):style(style_id)
ccb.content.add(technique)
local local_style = ccb.content.MartialArt { id = "lua_local_style", name = "Local style" }
ccb.content.add(local_style)
local second = ccb.content.Technique { id = "lua_local_strike", name = "Local strike" }
second:attack_vector("vector_punch"):style("lua_local_style")
ccb.content.add(second)
)lua", sol::script_pass_on_error );
    REQUIRE( call.valid() );
    std::string error;
    const bool valid = platform::validate_runtime( runtime, true, error );
    INFO( error );
    REQUIRE( valid == !invalid_style );
    if( !valid ) {
        CHECK( style_brawling->techniques == original.techniques );
        return;
    }
    REQUIRE( platform::apply_runtime_content( runtime, error ) );
    CHECK( style_brawling->techniques.size() == original.techniques.size() + 1 );
    CHECK( style_brawling->techniques.count( lua_style_grip ) == 1 );
    CHECK( style_brawling->static_buffs == original.static_buffs );
    CHECK( style_brawling->onpause_buffs == original.onpause_buffs );
    CHECK( style_brawling->allow_all_weapons == original.allow_all_weapons );
    CHECK( lua_local_style->techniques.count( lua_local_strike ) == 1 );
    platform::rollback_runtime_content( runtime );
    CHECK( style_brawling->techniques == original.techniques );
    CHECK( style_brawling->static_buffs == original.static_buffs );
    CHECK_FALSE( lua_style_grip.is_valid() );
    CHECK_FALSE( lua_local_style.is_valid() );
}

#endif
