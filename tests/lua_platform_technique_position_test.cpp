#include "domains/character/char_combat_ops.h"
#include "domains/character/char_progression_social_ops.h"
#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM

#include <vector>
#include <memory>
#include "domains/map/point.h"
#include "domains/character/pimpl.h"
#include "item.h"
#include "domains/creatures/creature.h"
#include "domains/systems/calendar.h"
#include "domains/combat/bonuses.h"
#include <cstddef>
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
#include "domains/systems/type_id.h"

static const damage_type_id damage_bash( "bash" );

static const efftype_id effect_downed( "downed" );
static const efftype_id effect_martial_grapple( "martial_grapple" );

static const itype_id itype_i_staff( "i_staff" );
static const itype_id itype_test_weapon1( "test_weapon1" );

static const matec_id lua_position_authoring( "lua_position_authoring" );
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
static const matec_id test_active_strike( "test_active_strike" );

static const matype_id style_brawling( "style_brawling" );
static const matype_id test_style_ma1( "test_style_ma1" );

static const skill_id skill_unarmed( "unarmed" );

static const ter_str_id ter_t_pavement( "t_pavement" );
static const ter_str_id ter_t_reinforced_glass( "t_reinforced_glass" );
static const ter_str_id ter_t_window_domestic( "t_window_domestic" );

static const vproto_id vehicle_prototype_bicycle( "bicycle" );

static const weapon_category_id weapon_category_QUARTERSTAVES( "QUARTERSTAVES" );

TEST_CASE( "lua_platform_target_policy_rechecks_non_hostile_targets_before_costs",
           "[lua][platform][martial_arts][active_technique]" )
{
    namespace platform = cata::lua_platform;
    const std::string mode = GENERATE( "allow", "deny", "changed", "missing_runtime", "exception",
                                       "non_boolean" );
    CAPTURE( mode );
    clear_avatar();
    clear_map();
    avatar &attacker = get_avatar();
    const tripoint_bub_ms origin( 60, 60, 0 );
    attacker.setpos( get_map(), origin );
    attacker.set_wielded_item( item( itype_test_weapon1 ) );
    ccb::domains::character::set_all_skills( attacker,  5 );

    attacker.progression().martial_arts_data->add_martialart( test_style_ma1 );
    attacker.progression().martial_arts_data->set_style( test_style_ma1 );
    attacker.set_moves( 1000 );
    attacker.set_stamina( attacker.get_stamina_max() );
    monster &target = spawn_test_monster( "mon_zombie", origin + tripoint::east );
    target.friendly = -1;
    REQUIRE( target.attitude_to( attacker ) != Creature::Attitude::HOSTILE );
    const auto previous_runtimes = std::vector( platform::detail::active_runtime_values() );
    sol::state lua;
    sol::table ccb = lua.create_table();
    const auto runtime = platform::make_runtime( "technique-targets", 1, lua );
    const on_out_of_scope cleanup( [previous_runtimes, runtime]() {
        platform::rollback_runtime_content( runtime );
        platform::discard_runtime( runtime );
        platform::set_active_runtimes( previous_runtimes );
    } );
    platform::install_runtime_api( runtime, lua, ccb );
    lua["ccb"] = ccb;
    lua["mode"] = mode;
    const sol::protected_function_result call = lua.safe_script( R"lua(
target_calls = 0
reject = false
ccb.runtime.handler("available", function(context)
    if context.phase ~= "target" then return true end
    target_calls = target_calls + 1
    selected = context.target
    if mode == "exception" then return context.missing.field end
    if mode == "non_boolean" then return 1 end
    return not reject and mode ~= "deny" and selected.alive and selected.adjacent
end, 1)
local technique = ccb.content.Technique {
    id = "test_active_strike", name = "Target policy strike",
    manual_activation = true, melee_allowed = true, active_when = "available",
}
technique:attack_vector("vector_foot_sole")
ccb.content.replace(technique)
)lua", sol::script_pass_on_error );
    REQUIRE( call.valid() );
    std::string error;
    REQUIRE( platform::validate_runtime( runtime, true, error ) );
    REQUIRE( platform::apply_runtime_content( runtime, error ) );
    platform::set_active_runtimes( { runtime } );
    platform::runtime_world_ready( true );

    if( mode == "changed" ) {
        REQUIRE( test_active_strike->activation_allowed( attacker, "target", &target ) );
        lua["reject"] = true;
    }
    if( mode == "missing_runtime" ) {
        platform::set_active_runtimes( {} );
    }
    const int stamina = attacker.get_stamina();
    const int moves = attacker.get_moves();
    const int hitpoints = target.get_hp();
    REQUIRE_FALSE( debug_has_error_been_observed() );
    const bool executed = ccb::domains::character::use_active_technique( attacker,  target, test_active_strike );
    const bool diagnostic = mode == "exception" || mode == "non_boolean";
    CHECK( debug_has_error_been_observed() == diagnostic );
    if( diagnostic ) {
        debug_reset_error_observed();
    }
    CHECK( executed == ( mode == "allow" ) );
    if( mode != "missing_runtime" ) {
        CHECK( lua["target_calls"].get<int>() == ( mode == "changed" ? 2 : 1 ) );
        sol::table snapshot = lua["selected"];
        CHECK( snapshot["kind"].get<std::string>() == "monster" );
        CHECK_FALSE( snapshot["hostile"].get<bool>() );
        CHECK( snapshot["adjacent"].get<bool>() );
        CHECK_FALSE( snapshot["gripped"].get<bool>() );
        CHECK_FALSE( snapshot["own_grip"].get<bool>() );
        CHECK( snapshot["weight_kg"].get<double>() > 0 );
    }
    if( executed ) {
        CHECK( attacker.get_stamina() < stamina );
        CHECK( attacker.get_moves() < moves );
    } else {
        CHECK( attacker.get_stamina() == stamina );
        CHECK( attacker.get_moves() == moves );
        CHECK( target.get_hp() == hitpoints );
    }
}

TEST_CASE( "lua_technique_position_and_bonus_authoring_validates_and_rolls_back",
           "[lua][platform][martial_arts][content][position_technique]" )
{
    namespace platform = cata::lua_platform;
    const std::string mode = GENERATE( "valid", "damage_zero", "damage_nan", "damage_unknown",
                                       "move_negative", "accuracy_overflow", "category_unknown",
                                       "unregistered", "on_apply", "reach", "knockdown", "reserved" );
    CAPTURE( mode );
    sol::state lua;
    sol::table ccb = lua.create_table();
    const auto runtime = platform::make_runtime( "technique-position-authoring", 1, lua );
    const on_out_of_scope cleanup( [runtime]() {
        platform::rollback_runtime_content( runtime );
    } );
    platform::install_runtime_api( runtime, lua, ccb );
    lua["ccb"] = ccb;
    lua["mode"] = mode;
    const sol::protected_function_result call = lua.safe_script( R"lua(
ccb.runtime.handler("position", function() return { allowed = false } end, 1)
local technique = ccb.content.Technique {
    id = "lua_position_authoring", name = "Position authoring", manual_activation = true,
    melee_allowed = true, position_plan = mode == "unregistered" and "missing" or "position",
    reach_ok = mode == "reach", down_dur = mode == "knockdown" and 1 or 0,
}
technique:attack_vector("vector_null"):weapon_category(mode == "category_unknown" and "missing" or "MACES")
    :damage_multiplier(mode == "damage_unknown" and "missing" or "bash",
        mode == "damage_zero" and 0 or mode == "damage_nan" and 0/0 or 1.4)
    :move_cost_multiplier(mode == "move_negative" and -1 or 1.3)
    :accuracy_bonus(mode == "accuracy_overflow" and 21 or -1)
if mode == "on_apply" then technique:on_apply("position") end
if mode == "reserved" then technique:flag("LUA_POSITION_TECHNIQUE") end
ccb.content.add(technique)
)lua", sol::script_pass_on_error );
    const bool bad_number = mode == "damage_zero" || mode == "damage_nan" ||
                            mode == "move_negative" || mode == "accuracy_overflow";
    REQUIRE( call.valid() == !bad_number );
    if( bad_number ) {
        return;
    }
    std::string error;
    const bool valid = platform::validate_runtime( runtime, true, error );
    INFO( error );
    REQUIRE( valid == ( mode == "valid" ) );

    CHECK_FALSE( lua_position_authoring.is_valid() );
    if( valid ) {
        REQUIRE( platform::apply_runtime_content( runtime, error ) );
        REQUIRE( lua_position_authoring.is_valid() );
        CHECK( lua_position_authoring->targets_position() );
        CHECK( lua_position_authoring->move_cost_multiplier( get_avatar() ) == Approx( 1.3 ) );
        CHECK( lua_position_authoring->damage_multiplier( get_avatar(), damage_bash ) == Approx( 1.4 ) );
        CHECK( lua_position_authoring->bonuses.get_flat( get_avatar(), affected_stat::HIT ) == Approx( -1 ) );
        platform::rollback_runtime_content( runtime );
        CHECK_FALSE( lua_position_authoring.is_valid() );
    }
}

TEST_CASE( "lua_technique_position_and_bonuses_change_content_fingerprint",
           "[lua][platform][martial_arts][content][position_technique]" )
{
    namespace platform = cata::lua_platform;
    std::string baseline;
    for( const std::string mode : { "baseline", "plan", "category", "damage", "moves", "accuracy" } ) {
        CAPTURE( mode );
        sol::state lua;
        sol::table ccb = lua.create_table();
        const auto runtime = platform::make_runtime( "technique-position-fingerprint", 1, lua );
        const on_out_of_scope cleanup( [runtime]() {
            platform::rollback_runtime_content( runtime );
        } );
        platform::install_runtime_api( runtime, lua, ccb );
        lua["ccb"] = ccb;
        lua["mode"] = mode;
        const sol::protected_function_result call = lua.safe_script( R"lua(
ccb.runtime.handler("position", function() return { allowed = false } end, 1)
ccb.runtime.handler("other", function() return { allowed = false } end, 1)
local technique = ccb.content.Technique {
    id = "lua_position_fingerprint", name = "Position fingerprint", manual_activation = true,
    melee_allowed = true, position_plan = mode == "plan" and "other" or "position",
}
technique:attack_vector("vector_null")
    :weapon_category(mode == "category" and "BATONS" or "MACES")
    :damage_multiplier("bash", mode == "damage" and 1.5 or 1.4)
    :move_cost_multiplier(mode == "moves" and 1.2 or 1.3)
    :accuracy_bonus(mode == "accuracy" and 0 or -1)
ccb.content.add(technique)
)lua", sol::script_pass_on_error );
        REQUIRE( call.valid() );
        std::string error;
        REQUIRE( platform::validate_runtime( runtime, true, error ) );
        const std::string fingerprint = platform::runtime_fingerprint( runtime );
        CHECK_FALSE( fingerprint.empty() );
        if( mode == "baseline" ) {
            baseline = fingerprint;
        } else {
            CHECK( fingerprint != baseline );
        }
    }
}

TEST_CASE( "lua_core_position_techniques_execute_real_plans",
           "[lua][platform][core_content][martial_arts][position_technique]" )
{
    clear_avatar();
    clear_map();
    cata::lua_platform::runtime_world_ready( true );
    avatar &attacker = get_avatar();
    map &here = get_map();
    const tripoint_bub_ms origin( 60, 60, 0 );
    const tripoint_bub_ms position = origin + tripoint::east;
    attacker.setpos( here, origin );
    ccb::domains::character::set_all_skills( attacker,  5 );

    attacker.progression().martial_arts_data->add_martialart( style_brawling );
    attacker.progression().martial_arts_data->set_style( style_brawling );
    attacker.set_moves( 1000 );
    attacker.set_stamina( attacker.get_stamina_max() );

    REQUIRE( tec_rapid_window_break.is_valid() );
    REQUIRE( tec_shadow_combination.is_valid() );
    REQUIRE( tec_weapon_breach.is_valid() );
    REQUIRE( tec_rapid_window_break->targets_position() );
    SECTION( "ordinary_window_uses_native_bashing" ) {
        here.ter_set( position, ter_t_window_domestic );
        REQUIRE( ccb::domains::character::can_use_active_technique_at( attacker,  position, tec_rapid_window_break ) );
        const int stamina = attacker.get_stamina();
        REQUIRE( ccb::domains::character::use_active_technique( attacker,  position, tec_rapid_window_break ) );
        CHECK( here.ter( position ) != ter_t_window_domestic );
        CHECK( attacker.get_stamina() == stamina - 110 );
        CHECK( attacker.get_moves() == 930 );
        CHECK( ccb::domains::character::technique_cooldown_remaining( attacker,  tec_rapid_window_break ) == 3_turns );
    }
    SECTION( "reinforced_glass_is_not_force_destroyed" ) {
        here.ter_set( position, ter_t_reinforced_glass );
        const ter_id before = here.ter( position );
        if( ccb::domains::character::can_use_active_technique_at( attacker,  position, tec_rapid_window_break ) ) {
            REQUIRE( ccb::domains::character::use_active_technique( attacker,  position, tec_rapid_window_break ) );
        } else {
            CHECK_FALSE( ccb::domains::character::use_active_technique( attacker,  position, tec_rapid_window_break ) );
            CHECK( attacker.get_moves() == 1000 );
        }
        CHECK( here.ter( position ) == before );
    }
    SECTION( "empty_space_consumes_resources_but_not_terrain_or_experience" ) {
        here.ter_set( position, ter_t_pavement );
        const ter_id before = here.ter( position );
        const int experience = attacker.get_skill_level_object( skill_unarmed ).exercise();
        const int stamina = attacker.get_stamina();
        REQUIRE( ccb::domains::character::can_use_active_technique_at( attacker,  position, tec_shadow_combination ) );
        CHECK( attacker.get_moves() == 1000 );
        CHECK( attacker.get_stamina() == stamina );
        REQUIRE( ccb::domains::character::use_active_technique( attacker,  position, tec_shadow_combination ) );
        CHECK( attacker.get_moves() == 915 );
        CHECK( attacker.get_stamina() == stamina - 70 );
        CHECK( here.ter( position ) == before );
        CHECK( attacker.get_skill_level_object( skill_unarmed ).exercise() == experience );
    }
    SECTION( "wrong_terrain_and_weapon_fail_without_cost" ) {
        here.ter_set( position, ter_t_pavement );
        CHECK_FALSE( ccb::domains::character::use_active_technique( attacker,  position, tec_rapid_window_break ) );
        CHECK_FALSE( ccb::domains::character::use_active_technique( attacker,  position, tec_weapon_breach ) );
        CHECK( attacker.get_moves() == 1000 );
    }
    SECTION( "weapon_breach_requires_the_correct_weapon_and_charges_once" ) {
        attacker.set_wielded_item( item( itype_i_staff ) );
        here.ter_set( position, ter_t_window_domestic );
        const int stamina = attacker.get_stamina();
        REQUIRE( ccb::domains::character::can_use_active_technique_at( attacker,  position, tec_weapon_breach ) );
        CHECK( attacker.get_stamina() == stamina );
        REQUIRE( ccb::domains::character::use_active_technique( attacker,  position, tec_weapon_breach ) );
        CHECK( attacker.get_stamina() == stamina - 220 );
        CHECK( attacker.get_moves() == 850 );
        CHECK( here.ter( position ) != ter_t_window_domestic );
        CHECK_FALSE( ccb::domains::character::use_active_technique( attacker,  position, tec_weapon_breach ) );
        CHECK( attacker.get_moves() == 850 );
    }
    SECTION( "vehicle_positions_are_excluded" ) {
        REQUIRE( here.add_vehicle( vehicle_prototype_bicycle, position, 0_degrees ) );
        REQUIRE( here.veh_at( position ) );
        CHECK_FALSE( ccb::domains::character::can_use_active_technique_at( attacker,  position, tec_shadow_combination ) );
        CHECK_FALSE( ccb::domains::character::use_active_technique( attacker,  position, tec_shadow_combination ) );
        CHECK( attacker.get_moves() == 1000 );
    }
    SECTION( "occupied_positions_and_creature_overload_are_rejected" ) {
        monster &target = spawn_test_monster( "mon_zombie", position );
        target.friendly = -1;
        CHECK_FALSE( ccb::domains::character::can_use_active_technique_at( attacker,  position, tec_shadow_combination ) );
        CHECK_FALSE( ccb::domains::character::use_active_technique( attacker,  position, tec_shadow_combination ) );
        CHECK_FALSE( ccb::domains::character::use_active_technique( attacker,  target, tec_shadow_combination ) );
        CHECK_FALSE( ccb::domains::character::evaluate_technique( attacker,  tec_shadow_combination, target, attacker.used_weapon(),
                     false, false, false, false ) );
        CHECK( attacker.get_moves() == 1000 );
    }
}

TEST_CASE( "lua_core_combat_library_has_distinct_bonuses_and_target_rules",
           "[lua][platform][core_content][martial_arts][technique_library]" )
{
    clear_avatar();
    clear_map();
    cata::lua_platform::runtime_world_ready( true );
    avatar &attacker = get_avatar();
    attacker.setpos( get_map(), tripoint_bub_ms( 60, 60, 0 ) );
    ccb::domains::character::set_all_skills( attacker,  5 );
    attacker.set_stamina( attacker.get_stamina_max() );

    REQUIRE( tec_lua_boxing_double_jab.is_valid() );
    REQUIRE( tec_lua_boxing_cross.is_valid() );
    REQUIRE( tec_lua_boxing_opening_cross.is_valid() );
    REQUIRE( tec_lua_muay_clinch_knee.is_valid() );
    REQUIRE( tec_lua_staff_long_thrust.is_valid() );
    int library_count = 0;
    for( const ma_technique &technique : ma_technique::get_all() ) {
        if( technique.id.str().find( "tec_lua_" ) != 0 ) {
            continue;
        }
        CAPTURE( technique.id.str() );
        ++library_count;
        CHECK( technique.lua_platform_mod == "ccb" );
        CHECK_FALSE( technique.lua_platform_condition_handler.empty() );
        CHECK_FALSE( technique.attack_vectors.empty() );
        CHECK_FALSE( technique.reqs.min_skill.empty() );
        CHECK( technique.manual_activation != technique.crit_tec );
    }
    CHECK( library_count == 26 );
    CHECK( tec_lua_boxing_double_jab->repeat_min == 1 );
    CHECK( tec_lua_boxing_double_jab->repeat_max == 1 );
    CHECK( tec_lua_boxing_double_jab->damage_multiplier( attacker, damage_bash ) == Approx( 0.65 ) );
    CHECK( tec_lua_boxing_cross->damage_multiplier( attacker, damage_bash ) == Approx( 1.3 ) );
    CHECK( tec_lua_boxing_double_jab->move_cost_multiplier( attacker ) < tec_lua_boxing_cross->move_cost_multiplier( attacker ) );
    CHECK( tec_lua_boxing_double_jab->bonuses.get_flat( attacker, affected_stat::HIT ) == Approx( 1 ) );
    CHECK( tec_lua_staff_long_thrust->reqs.weapon_categories_allowed == std::vector<weapon_category_id> {
               weapon_category_QUARTERSTAVES
           } );
    CHECK( tec_lua_boxing_opening_cross->crit_tec );
    CHECK_FALSE( tec_lua_boxing_opening_cross->can_activate() );
    monster &target = spawn_test_monster( "mon_zombie", attacker.pos_bub() + tripoint::east );
    target.friendly = -1;
    CHECK( tec_lua_boxing_double_jab->activation_allowed( attacker, "target", &target ) );
    CHECK_FALSE( tec_lua_muay_clinch_knee->activation_allowed( attacker, "target", &target ) );
    target.add_effect( effect_source( &attacker ), effect_martial_grapple, 5_turns );
    CHECK( tec_lua_muay_clinch_knee->activation_allowed( attacker, "target", &target ) );

    REQUIRE( tec_lua_muay_push_kick.is_valid() );
    CHECK( tec_lua_muay_push_kick->activation_allowed( attacker, "target", &target ) );
    target.add_effect( effect_downed, 1_turns );
    CHECK_FALSE( tec_lua_muay_push_kick->activation_allowed( attacker, "target", &target ) );
    monster &flying = spawn_test_monster( "mon_manhack", attacker.pos_bub() + tripoint::west );
    CHECK_FALSE( tec_lua_muay_push_kick->activation_allowed( attacker, "target", &flying ) );
    monster &large = spawn_test_monster( "mon_zombie_hulk", attacker.pos_bub() + tripoint::north );
    CHECK_FALSE( tec_lua_muay_push_kick->activation_allowed( attacker, "target", &large ) );

    attacker.progression().martial_arts_data->add_martialart( style_brawling );
    attacker.progression().martial_arts_data->set_style( style_brawling );
    CHECK_FALSE( tec_lua_staff_long_thrust->is_valid_character( attacker ) );
    attacker.set_wielded_item( item( itype_i_staff ) );
    CHECK( tec_lua_staff_long_thrust->is_valid_character( attacker ) );
    attacker.set_wielded_item( item( itype_test_weapon1 ) );
    CHECK_FALSE( tec_lua_staff_long_thrust->is_valid_character( attacker ) );
    attacker.remove_weapon();
    CHECK( ccb::domains::character::evaluate_technique( attacker,  tec_lua_boxing_opening_cross, target, attacker.used_weapon(),
                                        true, false, false, false ) );
    CHECK_FALSE( ccb::domains::character::evaluate_technique( attacker,  tec_lua_boxing_opening_cross, target, attacker.used_weapon(),
                 false, false, false, false ) );
    CHECK_FALSE( ccb::domains::character::evaluate_technique( attacker,  tec_lua_boxing_opening_cross, target, attacker.used_weapon(),
                 true, false, false, true ) );
    attacker.set_stamina( 0 );
    CHECK_FALSE( tec_lua_boxing_double_jab->activation_allowed( attacker, "target", &target ) );
    CHECK_FALSE( ccb::domains::character::evaluate_technique( attacker,  tec_lua_boxing_opening_cross, target, attacker.used_weapon(),
                 true, false, false, false ) );
}

TEST_CASE( "lua_core_punch_combinations_resolve_as_single_attacks",
           "[lua][platform][core_content][martial_arts][technique_library]" )
{
    const bool double_jab = GENERATE( true, false );
    const matec_id technique = double_jab ? tec_lua_boxing_double_jab : tec_lua_wingchun_chain;
    CAPTURE( technique );
    clear_avatar();
    clear_map();
    cata::lua_platform::runtime_world_ready( true );
    avatar &attacker = get_avatar();
    attacker.setpos( get_map(), tripoint_bub_ms( 60, 60, 0 ) );
    REQUIRE( technique.is_valid() );
    CHECK( technique->repeat_min == 1 );
    CHECK( technique->repeat_max == 1 );
    monster &target = spawn_test_monster( "mon_zombie", attacker.pos_bub() + tripoint::east );
    damage_instance damage( damage_bash, 100.0f );
    int move_cost = 100;
    item_location weapon;
    ccb::domains::character::perform_technique( attacker,  *technique, target, damage, move_cost, weapon );
    CHECK( damage.type_damage( damage_bash ) == Approx( double_jab ? 65.0f : 50.0f ) );
    CHECK( damage.total_damage() == Approx( double_jab ? 65.0f : 50.0f ) );
    CHECK( move_cost == ( double_jab ? 85 : 80 ) );
}

TEST_CASE( "lua_position_plan_rejects_invalid_results_without_native_costs",
           "[lua][platform][martial_arts][position_technique]" )
{
    namespace platform = cata::lua_platform;
    const std::string mode = GENERATE( "allow", "deny", "exception", "missing", "boolean",
                                       "fraction", "negative", "overflow", "nan", "metatable", "zero_moves",
                                       "insufficient", "missing_runtime", "occupied", "self", "range", "zlevel", "changed" );
    CAPTURE( mode );
    clear_avatar();
    clear_map();
    avatar &attacker = get_avatar();
    map &here = get_map();
    const tripoint_bub_ms origin( 60, 60, 0 );
    attacker.setpos( here, origin );
    attacker.set_wielded_item( item( itype_test_weapon1 ) );
    ccb::domains::character::set_all_skills( attacker,  5 );

    attacker.progression().martial_arts_data->add_martialart( test_style_ma1 );
    attacker.progression().martial_arts_data->set_style( test_style_ma1 );
    attacker.set_moves( 1000 );
    attacker.set_stamina( mode == "insufficient" ? 1 : attacker.get_stamina_max() );
    const auto previous_runtimes = std::vector( platform::detail::active_runtime_values() );
    sol::state lua;
    sol::table ccb = lua.create_table();
    const auto runtime = platform::make_runtime( "technique-position", 1, lua );
    lua.open_libraries( sol::lib::base );
    const on_out_of_scope cleanup( [previous_runtimes, runtime]() {
        platform::rollback_runtime_content( runtime );
        platform::discard_runtime( runtime );
        platform::set_active_runtimes( previous_runtimes );
    } );
    platform::install_runtime_api( runtime, lua, ccb );
    lua["ccb"] = ccb;
    lua["mode"] = mode;
    const sol::protected_function_result call = lua.safe_script( R"lua(
ccb.runtime.handler("position", function(context)
    last_phase = context.phase
    if mode == "exception" then return context.missing.field end
    if mode == "boolean" then return true end
    if mode == "deny" then return { allowed = false } end
    if mode == "changed" and context.phase == "execute" then return { allowed = false } end
    local plan = { allowed = true, stamina_cost = 80, move_cost = 90, bash_power = 0 }
    if mode == "missing" then plan.bash_power = nil end
    if mode == "fraction" then plan.stamina_cost = 1.5 end
    if mode == "negative" then plan.bash_power = -1 end
    if mode == "overflow" then plan.move_cost = 1000001 end
    if mode == "nan" then plan.bash_power = 0/0 end
    if mode == "zero_moves" then plan.move_cost = 0 end
    if mode == "metatable" then
        return setmetatable({}, { __index = plan })
    end
    return plan
end, 1)
local technique = ccb.content.Technique {
    id = "test_active_strike", name = "Position test", manual_activation = true,
    melee_allowed = true, position_plan = "position", cooldown_turns = 3,
}
technique:attack_vector("vector_foot_sole")
ccb.content.replace(technique)
)lua", sol::script_pass_on_error );
    REQUIRE( call.valid() );
    std::string error;
    REQUIRE( platform::validate_runtime( runtime, true, error ) );
    REQUIRE( platform::apply_runtime_content( runtime, error ) );
    platform::set_active_runtimes( { runtime } );
    platform::runtime_world_ready( true );

    tripoint_bub_ms position = origin + tripoint::east;
    if( mode == "missing_runtime" ) {
        platform::set_active_runtimes( {} );
    } else if( mode == "occupied" ) {
        monster &target = spawn_test_monster( "mon_zombie", position );
        target.friendly = -1;
        CHECK_FALSE( ccb::domains::character::use_active_technique( attacker,  target, test_active_strike ) );
    } else if( mode == "self" ) {
        position = origin;
    } else if( mode == "range" ) {
        position = origin + tripoint( 2, 0, 0 );
    } else if( mode == "zlevel" ) {
        position = origin + tripoint( 1, 0, 1 );
    }
    const int stamina = attacker.get_stamina();
    const int moves = attacker.get_moves();
    const ter_id terrain = here.ter( position );
    if( mode == "changed" ) {
        REQUIRE( ccb::domains::character::can_use_active_technique_at( attacker,  position, test_active_strike ) );
        CHECK( lua["last_phase"].get<std::string>() == "target" );
        CHECK( attacker.get_moves() == moves );
        CHECK( attacker.get_stamina() == stamina );
    }
    REQUIRE_FALSE( debug_has_error_been_observed() );
    const bool executed = ccb::domains::character::use_active_technique( attacker,  position, test_active_strike );
    const bool diagnostic = mode == "exception" || mode == "boolean" || mode == "missing" ||
                            mode == "fraction" || mode == "negative" || mode == "overflow" ||
                            mode == "nan" || mode == "metatable" || mode == "zero_moves";
    CHECK( debug_has_error_been_observed() == diagnostic );
    if( diagnostic ) {
        debug_reset_error_observed();
    }
    CHECK( executed == ( mode == "allow" ) );
    CHECK( attacker.get_stamina() == stamina - ( executed ? 80 : 0 ) );
    CHECK( attacker.get_moves() == moves - ( executed ? 90 : 0 ) );
    CHECK( here.ter( position ) == terrain );
    CHECK( ccb::domains::character::technique_cooldown_remaining( attacker,  test_active_strike ) == ( executed ? 3_turns : 0_turns ) );
    if( executed ) {
        CHECK( lua["last_phase"].get<std::string>() == "execute" );
        CHECK_FALSE( ccb::domains::character::use_active_technique( attacker,  position, test_active_strike ) );
        CHECK( attacker.get_moves() == moves - 90 );
    }
}

#endif
