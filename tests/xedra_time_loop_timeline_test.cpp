#include <sstream>
#include <string>

#include "cata_catch.h"
#include "legacy_frontends/avatar.h"
#include "domains/character/bodypart.h"
#include "domains/character/char_progression_social_ops.h"
#include "domains/character/char_thermal_wounds_ops.h"
#include "domains/character/character_id.h"
#include "domains/character/effect.h"
#include "domains/character/wound.h"
#include "domains/combat/damage.h"
#include "domains/map/map_helpers.h"
#include "domains/savegame/savegame.h"
#include "domains/systems/calendar.h"
#include "domains/systems/cata_scope_helpers.h"
#include "domains/systems/json.h"
#include "domains/systems/json_loader.h"
#include "domains/systems/math_parser_diag_value.h"
#include "domains/systems/type_id.h"
#include "legacy_frontends/legacy_world_globals.h"
#include "lua_native_hook_test_helpers.h"
#include "options_helpers.h"
#include "player_helpers.h"

#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM

static const damage_type_id damage_heat( "heat" );
static const efftype_id effect_lucid_dream( "effect_lucid_dream" );
static const efftype_id effect_onfire( "onfire" );
static const efftype_id effect_xedra_chronomancer_stable_timeloop(
    "effect_xedra_chronomancer_stable_timeloop" );
static const efftype_id effect_xedra_time_loop( "effect_xedra_time_loop" );
static const wound_type_id wound_thermal_blister( "thermal_blister" );
static const wound_type_id wound_thermal_burn( "thermal_burn" );

namespace
{
void set_legacy_last_damage( Character &who )
{
    who.set_value( "xedra_last_damage_taken", diag_value( 10 ) );
    who.set_value( "xedra_last_pain_taken", diag_value( 30 ) );
    who.set_value( "xedra_last_damage_taken_bodypart", diag_value( body_part_torso.str() ) );
}

dealt_damage_instance deal_one_heat_hit( Character &who, const bodypart_id &part, int heat )
{
    who.add_effect( effect_onfire, 1_turns, part, false, 1, false, true );
    const dealt_damage_instance dealt = who.deal_damage( nullptr, part,
                                        damage_instance( damage_heat, heat ) );
    who.remove_effect( effect_onfire );
    return dealt;
}
} // namespace

TEST_CASE( "xedra_time_loop_rewinds_heat_damage_without_retaining_new_burns",
           "[.][mods][xedra_evolved]" )
{
    INFO( "Requires --mods xedra_evolved" );
    REQUIRE( effect_xedra_time_loop.is_valid() );
    cata::lua_platform::runtime_world_ready( true );
    clear_avatar();
    clear_map_without_vision();
    avatar &u = get_avatar();
    const restore_on_out_of_scope restore_turn( calendar::turn );
    const on_out_of_scope cleanup( [&u] {
        u.clear_effects();
        cata::lua_platform::runtime_world_ready( true );
    } );
    const override_option always_wound( "WOUND_CHANCE", "1" );

    ccb::domains::character::apply_thermal_burn( u, body_part_arm_l, false );
    u.update_wounds( 2_minutes );
    const bodypart &injured_arm = *u.get_part( body_part_arm_l );
    const bodypart &other_arm = *u.get_part( body_part_arm_r );
    REQUIRE( injured_arm.has_wound( wound_thermal_blister ) );
    u.set_part_hp_cur( body_part_arm_l, injured_arm.get_hp_cur() - 10 );
    const int hp_left = injured_arm.get_hp_cur();
    const int hp_right = other_arm.get_hp_cur();
    u.set_all_parts_temp_cur( BODYTEMP_NORM );
    u.set_pain( 7 );
    u.set_thirst( 15 );
    const int original_total_pain = u.get_pain();
    REQUIRE( original_total_pain > 7 );

    u.add_effect( effect_xedra_time_loop, 20_seconds );
    REQUIRE( u.has_effect( effect_xedra_time_loop ) );
    for( int rewind = 0; rewind < 2; ++rewind ) {
        CAPTURE( rewind );
        const dealt_damage_instance left = deal_one_heat_hit( u, body_part_hand_l, 15 );
        const dealt_damage_instance right = deal_one_heat_hit( u, body_part_hand_r, 15 );
        REQUIRE( left.type_damage( damage_heat ) == 15 );
        REQUIRE( right.type_damage( damage_heat ) == 15 );
        CHECK( injured_arm.get_hp_cur() == hp_left - 15 );
        CHECK( other_arm.get_hp_cur() == hp_right - 15 );
        CHECK( u.get_part_temp_cur( body_part_hand_r ) == BODYTEMP_NORM );
        u.set_pain( 21 );
        u.set_thirst( 40 );

        for( int turn = 0; turn < 5; ++turn ) {
            calendar::turn += 1_turns;
            u.process_turn();
        }
        cata::lua_platform::runtime_process_tasks();

        CHECK( injured_arm.get_hp_cur() == hp_left );
        CHECK( other_arm.get_hp_cur() == hp_right );
        CHECK( u.Creature::get_pain() == 7 );
        CHECK( u.get_pain() == original_total_pain );
        CHECK( u.get_thirst() == 15 );
        CHECK_FALSE( other_arm.has_wounds() );
        REQUIRE( injured_arm.get_wounds().size() == 1 );
        CHECK( injured_arm.has_wound( wound_thermal_blister ) );
        CHECK( injured_arm.get_wounds().front().get_healing_progress() == 2_minutes );
    }

    u.set_pain( 25 );
    REQUIRE( u.remove_effect( effect_xedra_time_loop ) );
    CHECK( u.Creature::get_pain() == 7 );
    calendar::turn += 1_turns;
    u.process_turn();
    REQUIRE( injured_arm.has_wound( wound_thermal_blister ) );
    CHECK( injured_arm.get_wounds().front().get_healing_progress() == 2_minutes + 1_turns );
    ccb::domains::character::apply_thermal_burn( u, body_part_arm_r, true );
    CHECK( other_arm.has_wound( wound_thermal_burn ) );

    calendar::turn += 1_turns;
    u.add_effect( effect_xedra_time_loop, 20_seconds );
    REQUIRE( u.has_effect( effect_xedra_time_loop ) );
    u.set_pain( 25 );
    calendar::turn += 3_turns;
    cata::lua_platform::runtime_process_tasks();
    CHECK( u.Creature::get_pain() == 25 );
    calendar::turn += 2_turns;
    cata::lua_platform::runtime_process_tasks();
    CHECK( u.Creature::get_pain() == 7 );
    REQUIRE( u.remove_effect( effect_xedra_time_loop ) );
}

TEST_CASE( "xedra_overlapping_time_loops_restore_separate_latest_hits",
           "[.][mods][xedra_evolved]" )
{
    INFO( "Requires --mods xedra_evolved" );
    REQUIRE( effect_xedra_time_loop.is_valid() );
    REQUIRE( effect_xedra_chronomancer_stable_timeloop.is_valid() );
    REQUIRE( lua_native_hook_test_helpers::has_native_hook( "xedra:chronomancer.damage_reversal" ) );
    cata::lua_platform::runtime_world_ready( true );
    clear_avatar();
    clear_map_without_vision();
    avatar &u = get_avatar();
    const restore_on_out_of_scope restore_turn( calendar::turn );
    const on_out_of_scope cleanup( [&u] {
        u.clear_effects();
        cata::lua_platform::runtime_world_ready( true );
    } );
    const override_option always_wound( "WOUND_CHANCE", "1" );
    const bodypart &left = *u.get_part( body_part_arm_l );
    const bodypart &right = *u.get_part( body_part_arm_r );
    const int left_hp = left.get_hp_cur();
    const int right_hp = right.get_hp_cur();

    REQUIRE( ccb::domains::character::apply_thermal_burn( u, body_part_hand_l, false ) );
    u.update_wounds( 2_minutes );
    REQUIRE( deal_one_heat_hit( u, body_part_hand_l, 15 ).type_damage( damage_heat ) == 15 );
    u.add_effect( effect_xedra_chronomancer_stable_timeloop, 1_hours );
    REQUIRE( u.has_effect( effect_xedra_chronomancer_stable_timeloop ) );

    REQUIRE( deal_one_heat_hit( u, body_part_hand_r, 8 ).type_damage( damage_heat ) == 8 );
    u.add_effect( effect_xedra_time_loop, 20_seconds );
    REQUIRE( u.has_effect( effect_xedra_time_loop ) );
    REQUIRE( u.remove_effect( effect_xedra_chronomancer_stable_timeloop ) );
    CHECK_FALSE( right.has_wounds() );
    CHECK( right.get_hp_cur() == right_hp );

    REQUIRE( lua_native_hook_test_helpers::call_native_hook(
                 "xedra:chronomancer.damage_reversal", u ) );
    CHECK( left.has_wound( wound_thermal_blister ) );
    CHECK( left.get_wounds().front().get_healing_progress() == 2_minutes );
    CHECK( left.get_hp_cur() == left_hp );

    calendar::turn += 5_seconds;
    cata::lua_platform::runtime_process_tasks();
    REQUIRE( u.maybe_get_value( "thermal_snapshot:xedra_time_loop" ) );
    CHECK( left.has_wound( wound_thermal_burn ) );
    CHECK( left.get_hp_cur() == left_hp - 15 );
    CHECK( right.has_wound( wound_thermal_blister ) );
    CHECK( right.get_hp_cur() == right_hp - 8 );
    REQUIRE( lua_native_hook_test_helpers::call_native_hook(
                 "xedra:chronomancer.damage_reversal", u ) );
    CHECK( left.has_wound( wound_thermal_burn ) );
    CHECK( left.get_hp_cur() == left_hp - 15 );
    CHECK_FALSE( right.has_wounds() );
    CHECK( right.get_hp_cur() == right_hp );

    REQUIRE( u.remove_effect( effect_xedra_time_loop ) );
    CHECK_FALSE( u.maybe_get_value( "thermal_snapshot:xedra_time_loop" ) );
    CHECK_FALSE( u.maybe_get_value( "thermal_snapshot:xedra_stable_timeloop" ) );
    CHECK( right.has_wound( wound_thermal_blister ) );
    CHECK( right.get_hp_cur() == right_hp - 8 );
    REQUIRE( lua_native_hook_test_helpers::call_native_hook(
                 "xedra:chronomancer.damage_reversal", u ) );
    CHECK_FALSE( right.has_wounds() );
    CHECK( right.get_hp_cur() == right_hp );
}

TEST_CASE( "xedra_time_loop_does_not_heal_rewound_damage_again",
           "[.][mods][xedra_evolved]" )
{
    INFO( "Requires --mods xedra_evolved" );
    REQUIRE( effect_xedra_time_loop.is_valid() );
    REQUIRE( lua_native_hook_test_helpers::has_native_hook( "xedra:chronomancer.damage_reversal" ) );
    cata::lua_platform::runtime_world_ready( true );
    clear_avatar();
    clear_map_without_vision();
    avatar &u = get_avatar();
    const restore_on_out_of_scope restore_turn( calendar::turn );
    const on_out_of_scope cleanup( [&u] {
        u.clear_effects();
        cata::lua_platform::runtime_world_ready( true );
    } );
    ccb::domains::character::forget_recent_damage( u );
    const bodypart &torso = *u.get_part( body_part_torso );
    const bodypart &arm = *u.get_part( body_part_arm_l );
    const int hp = torso.get_hp_cur() - 20;
    u.set_part_hp_cur( body_part_torso, hp );
    u.set_pain( 7 );
    REQUIRE( ccb::domains::character::apply_thermal_burn( u, body_part_arm_l, false ) );

    u.add_effect( effect_xedra_time_loop, 20_seconds );
    REQUIRE( u.has_effect( effect_xedra_time_loop ) );
    const bool old_save = GENERATE( false, true );
    if( old_save ) {
        u.remove_value( "thermal_snapshot:xedra_time_loop" );
        u.remove_value( "xedra_time_loop_next_rewind" );
    }
    u.get_part( body_part_arm_l )->update_wounds( 1_minutes );
    u.set_part_hp_cur( body_part_torso, hp - 10 );
    u.set_pain( 37 );
    ccb::domains::character::record_scripted_damage( u, body_part_torso, 10, 30 );
    set_legacy_last_damage( u );

    calendar::turn += 5_seconds;
    cata::lua_platform::runtime_process_tasks();
    CHECK( torso.get_hp_cur() == hp );
    CHECK( u.Creature::get_pain() == 7 );
    REQUIRE( arm.has_wound( wound_thermal_blister ) );
    CHECK( arm.get_wounds().front().get_healing_progress() == ( old_save ? 1_minutes : 0_turns ) );

    REQUIRE( lua_native_hook_test_helpers::call_native_hook(
                 "xedra:chronomancer.damage_reversal", u, nullptr, {
                     { "last_damage", "10" },
                     { "last_damage_pain", "30" },
                     { "last_damage_bodypart", body_part_torso.str() }
                 } ) );
    CHECK( torso.get_hp_cur() == hp );
    CHECK( u.Creature::get_pain() == 7 );
    CHECK_FALSE( u.maybe_get_value( "xedra_last_damage_taken" ) );
    REQUIRE( u.remove_effect( effect_xedra_time_loop ) );
}

TEST_CASE( "xedra_new_timelines_rewind_to_their_own_legacy_hit",
           "[.][mods][xedra_evolved]" )
{
    INFO( "Requires --mods xedra_evolved" );
    REQUIRE( effect_xedra_chronomancer_stable_timeloop.is_valid() );
    REQUIRE( effect_xedra_time_loop.is_valid() );
    REQUIRE( effect_lucid_dream.is_valid() );
    REQUIRE( lua_native_hook_test_helpers::has_native_hook( "xedra:chronomancer.damage_reversal" ) );
    cata::lua_platform::runtime_world_ready( true );
    clear_avatar();
    clear_map_without_vision();
    avatar &u = get_avatar();
    const restore_on_out_of_scope restore_turn( calendar::turn );
    const restore_on_out_of_scope restore_version( savegame_loading_version );
    savegame_loading_version = savegame_version;
    const on_out_of_scope cleanup( [&u] {
        u.clear_effects();
        cata::lua_platform::runtime_world_ready( true );
    } );
    ccb::domains::character::forget_recent_damage( u );
    u.set_all_parts_hp_cur( 24 );
    u.set_pain( 35 );
    set_legacy_last_damage( u );
    std::ostringstream saved;
    JsonOut out( saved );
    u.serialize( out );
    u.clear_values();
    ccb::domains::character::setID( u, character_id(), true );
    u.deserialize( json_loader::from_string( saved.str() ).get_object() );
    REQUIRE_FALSE( ccb::domains::character::take_recent_damage( u ) );
    REQUIRE( u.maybe_get_value( "xedra_last_damage_taken" ) );

    const int hp = u.get_part_hp_cur( body_part_torso );
    u.add_effect( effect_xedra_chronomancer_stable_timeloop, 1_hours );
    REQUIRE( u.has_effect( effect_xedra_chronomancer_stable_timeloop ) );
    REQUIRE( lua_native_hook_test_helpers::call_native_hook(
                 "xedra:chronomancer.damage_reversal", u ) );
    REQUIRE( u.get_part_hp_cur( body_part_torso ) == hp + 10 );
    REQUIRE( u.Creature::get_pain() == 5 );

    u.set_part_hp_cur( body_part_arm_l, hp - 2 );
    u.set_pain( 12 );
    u.set_value( "xedra_last_damage_taken", diag_value( 6 ) );
    u.set_value( "xedra_last_pain_taken", diag_value( 7 ) );
    u.set_value( "xedra_last_damage_taken_bodypart", diag_value( body_part_arm_l.str() ) );
    const efftype_id inner( GENERATE( effect_xedra_time_loop, effect_lucid_dream ) );
    const int rewound_hp = hp - 2;
    u.add_effect( inner, 20_seconds );
    REQUIRE( u.has_effect( inner ) );
    REQUIRE( lua_native_hook_test_helpers::call_native_hook(
                 "xedra:chronomancer.damage_reversal", u ) );
    REQUIRE( u.get_part_hp_cur( body_part_arm_l ) == hp + 4 );

    REQUIRE( u.remove_effect( effect_xedra_chronomancer_stable_timeloop ) );
    CHECK( u.get_part_hp_cur( body_part_torso ) == hp );
    CHECK( u.Creature::get_pain() == 35 );
    REQUIRE( lua_native_hook_test_helpers::call_native_hook(
                 "xedra:chronomancer.damage_reversal", u ) );
    CHECK( u.get_part_hp_cur( body_part_torso ) == hp + 10 );
    CHECK( u.Creature::get_pain() == 5 );

    if( inner == effect_xedra_time_loop ) {
        calendar::turn += 5_seconds;
        cata::lua_platform::runtime_process_tasks();
        CHECK( u.get_part_hp_cur( body_part_arm_l ) == hp - 2 );
        CHECK( u.Creature::get_pain() == 12 );
        REQUIRE( lua_native_hook_test_helpers::call_native_hook(
                     "xedra:chronomancer.damage_reversal", u ) );
        CHECK( u.get_part_hp_cur( body_part_arm_l ) == hp + 4 );
        CHECK( u.Creature::get_pain() == 5 );
    }

    REQUIRE( u.remove_effect( inner ) );
    CHECK( u.get_part_hp_cur( body_part_arm_l ) == rewound_hp );
    CHECK( u.Creature::get_pain() == 12 );
    REQUIRE( lua_native_hook_test_helpers::call_native_hook(
                 "xedra:chronomancer.damage_reversal", u ) );
    CHECK( u.get_part_hp_cur( body_part_arm_l ) == rewound_hp + 6 );
    CHECK( u.Creature::get_pain() == 5 );
    REQUIRE( lua_native_hook_test_helpers::call_native_hook(
                 "xedra:chronomancer.damage_reversal", u ) );
    CHECK( u.get_part_hp_cur( body_part_arm_l ) == rewound_hp + 6 );
    CHECK( u.Creature::get_pain() == 5 );
}

#endif // CATA_ENABLE_LUA_PLATFORM
