#include <sstream>
#include <string>

#include "cata_catch.h"
#include "legacy_frontends/avatar.h"
#include "domains/character/bodypart.h"
#include "domains/character/char_health_ops.h"
#include "domains/character/char_progression_social_ops.h"
#include "domains/character/char_thermal_wounds_ops.h"
#include "domains/character/character_id.h"
#include "domains/character/effect.h"
#include "domains/character/wound.h"
#include "domains/combat/damage.h"
#include "domains/map/map.h"
#include "domains/map/map_helpers.h"
#include "domains/savegame/savegame.h"
#include "domains/systems/calendar.h"
#include "domains/systems/cata_scope_helpers.h"
#include "domains/systems/json.h"
#include "domains/systems/json_loader.h"
#include "domains/systems/magic_enchantment.h"
#include "domains/systems/math_parser_diag_value.h"
#include "domains/systems/type_id.h"
#include "legacy_frontends/legacy_world_globals.h"
#include "lua_native_hook_test_helpers.h"
#include "options_helpers.h"
#include "player_helpers.h"
#include "scripting/lua_platform/lua_platform_hooks.h"

#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM

static const bodypart_str_id body_part_test_alt_arm_l( "test_alt_arm_l" );
static const damage_type_id damage_heat( "heat" );
static const efftype_id effect_lucid_dream( "effect_lucid_dream" );
static const efftype_id effect_onfire( "onfire" );
static const efftype_id effect_xedra_chronomancer_stable_timeloop(
    "effect_xedra_chronomancer_stable_timeloop" );
static const efftype_id effect_xedra_time_freeze( "effect_xedra_time_freeze" );
static const enchantment_id enchantment_ENCH_TEST_ALT_ARMS( "ENCH_TEST_ALT_ARMS" );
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

TEST_CASE( "xedra_lucid_dream_restores_per_limb_hp_with_an_old_save_fallback",
           "[.][mods][xedra_evolved]" )
{
    INFO( "Requires --mods xedra_evolved" );
    REQUIRE( effect_lucid_dream.is_valid() );
    cata::lua_platform::runtime_world_ready( true );
    clear_avatar();
    clear_map_without_vision();
    avatar &u = get_avatar();
    const on_out_of_scope cleanup( [] { clear_avatar(); } );
    u.setpos( get_map(), tripoint_bub_ms( 60, 60, 0 ) );
    u.set_part_hp_cur( body_part_torso, 43 );
    u.set_part_hp_cur( body_part_arm_l, 21 );
    u.set_part_hp_cur( body_part_hand_l, 32 );
    u.set_value( "hp_before_lucid", diag_value( 26 ) );
    u.add_effect( effect_lucid_dream, 5_minutes );
    REQUIRE( u.has_effect( effect_lucid_dream ) );
    CHECK_FALSE( u.maybe_get_value( "hp_before_lucid" ) );
    u.set_all_parts_hp_cur( 12 );

    SECTION( "a dream started in this version uses the native baseline" ) {
        u.set_value( "hp_before_lucid", diag_value( 26 ) );
        REQUIRE( u.remove_effect( effect_lucid_dream ) );
        CHECK( u.get_part_hp_cur( body_part_torso ) == 43 );
        CHECK( u.get_part_hp_cur( body_part_arm_l ) == 21 );
        CHECK( u.get_part_hp_cur( body_part_hand_l ) == 32 );
    }
    SECTION( "a preexisting dream can still restore its saved aggregate HP" ) {
        if( GENERATE( false, true ) ) {
            u.set_value( "thermal_snapshot:xedra_lucid_dream",
                         diag_value( std::string( R"({"thermal_parts":{}})" ) ) );
        } else {
            u.remove_value( "thermal_snapshot:xedra_lucid_dream" );
        }
        REQUIRE( ccb::domains::character::apply_thermal_burn( u, body_part_arm_r, false ) );
        u.set_value( "hp_before_lucid", diag_value( 26 ) );
        REQUIRE( u.remove_effect( effect_lucid_dream ) );
        CHECK( u.get_part_hp_cur( body_part_torso ) == 26 );
        CHECK( u.get_part_hp_cur( body_part_arm_l ) == 26 );
        CHECK( u.get_part_hp_cur( body_part_hand_l ) == 26 );
        CHECK( u.get_part( body_part_arm_r )->has_wound( wound_thermal_blister ) );
    }
}

TEST_CASE( "xedra_lucid_rebirth_prevents_death_without_hurting_a_limb_gained_in_the_dream",
           "[.][mods][xedra_evolved]" )
{
    INFO( "Requires --mods xedra_evolved" );
    REQUIRE( effect_lucid_dream.is_valid() );
    REQUIRE( enchantment_ENCH_TEST_ALT_ARMS.is_valid() );
    cata::lua_platform::runtime_world_ready( true );
    clear_avatar();
    clear_map_without_vision();
    avatar &u = get_avatar();
    const on_out_of_scope cleanup( [] { clear_avatar(); } );
    u.setpos( get_map(), tripoint_bub_ms( 60, 60, 0 ) );
    u.set_part_hp_cur( body_part_torso, 43 );
    u.add_effect( effect_lucid_dream, 5_minutes );
    REQUIRE( u.has_effect( effect_lucid_dream ) );
    REQUIRE_FALSE( u.has_part( body_part_test_alt_arm_l ) );
    u.enchantment_cache->force_add( *enchantment_ENCH_TEST_ALT_ARMS, u );
    u.recalculate_bodyparts();
    REQUIRE( u.has_part( body_part_test_alt_arm_l ) );
    u.set_part_hp_cur( body_part_test_alt_arm_l, 31 );
    u.set_part_hp_cur( body_part_torso, 0 );
    REQUIRE( u.is_dead_state() );

    cata::lua_platform::dispatch_avatar_fatal( u, nullptr );

    CHECK_FALSE( u.is_dead_state() );
    CHECK_FALSE( u.has_effect( effect_lucid_dream ) );
    CHECK( u.get_part_hp_cur( body_part_torso ) == 43 );
    REQUIRE( u.has_part( body_part_test_alt_arm_l ) );
    CHECK( u.get_part_hp_cur( body_part_test_alt_arm_l ) == 31 );
}

TEST_CASE( "xedra_named_legacy_hit_requires_the_original_limb",
           "[.][mods][xedra_evolved]" )
{
    INFO( "Requires --mods xedra_evolved" );
    REQUIRE( effect_lucid_dream.is_valid() );
    REQUIRE( lua_native_hook_test_helpers::has_native_hook( "xedra:chronomancer.damage_reversal" ) );
    cata::lua_platform::runtime_world_ready( true );
    clear_avatar();
    clear_map_without_vision();
    avatar &u = get_avatar();
    const on_out_of_scope cleanup( [] { clear_avatar(); } );
    u.setpos( get_map(), tripoint_bub_ms( 60, 60, 0 ) );
    ccb::domains::character::forget_recent_damage( u );
    u.set_pain( 33 );
    u.set_all_parts_hp_cur( 5 );
    set_legacy_last_damage( u );

    SECTION( "a same-ID replacement cannot receive a legacy hit, even after successful rewind" ) {
        REQUIRE( enchantment_ENCH_TEST_ALT_ARMS.is_valid() );
        u.set_value( "xedra_last_damage_taken_bodypart", diag_value( body_part_arm_l.str() ) );
        u.add_effect( effect_lucid_dream, 5_minutes );
        REQUIRE( u.has_effect( effect_lucid_dream ) );
        const bool replace_after_rewind = GENERATE( false, true );
        if( replace_after_rewind ) {
            REQUIRE( u.remove_effect( effect_lucid_dream ) );
            CHECK_FALSE( u.maybe_get_value( "xedra_last_damage_taken" ) );
        }
        u.enchantment_cache->force_add( *enchantment_ENCH_TEST_ALT_ARMS, u );
        u.recalculate_bodyparts();
        REQUIRE_FALSE( u.has_part( body_part_arm_l ) );
        u.enchantment_cache->clear();
        u.recalculate_bodyparts();
        REQUIRE( u.has_part( body_part_arm_l ) );
        ccb::domains::character::recalc_hp( u );
        u.set_part_hp_cur( body_part_arm_l, 41 );
        if( GENERATE( false, true ) ) {
            const restore_on_out_of_scope restore_version( savegame_loading_version );
            savegame_loading_version = savegame_version;
            std::ostringstream saved;
            JsonOut out( saved );
            u.serialize( out );
            u.clear_values();
            ccb::domains::character::setID( u, character_id(), true );
            u.deserialize( json_loader::from_string( saved.str() ).get_object() );
            REQUIRE( u.has_effect( effect_lucid_dream ) == !replace_after_rewind );
        }

        if( !replace_after_rewind ) {
            REQUIRE( u.remove_effect( effect_lucid_dream ) );
        }
        CHECK_FALSE( u.maybe_get_value( "xedra_last_damage_taken" ) );
        REQUIRE( lua_native_hook_test_helpers::call_native_hook(
                     "xedra:chronomancer.damage_reversal", u ) );
        CHECK( u.get_part_hp_cur( body_part_arm_l ) == 41 );
        CHECK( u.Creature::get_pain() == 33 );
    }
    SECTION( "the captured native hit takes precedence over the legacy hit" ) {
        ccb::domains::character::record_scripted_damage( u, body_part_arm_r, 3, 2 );
        u.add_effect( effect_lucid_dream, 5_minutes );
        REQUIRE( u.has_effect( effect_lucid_dream ) );
        REQUIRE( u.remove_effect( effect_lucid_dream ) );
        CHECK_FALSE( u.maybe_get_value( "xedra_last_damage_taken" ) );
        REQUIRE( lua_native_hook_test_helpers::call_native_hook(
                     "xedra:chronomancer.damage_reversal", u ) );
        CHECK( u.get_part_hp_cur( body_part_arm_r ) == 8 );
        CHECK( u.get_part_hp_cur( body_part_torso ) == 5 );
        CHECK( u.Creature::get_pain() == 31 );
    }
    SECTION( "the original whole-body sentinel still works without a limb identity" ) {
        u.set_value( "xedra_last_damage_taken_bodypart", diag_value( bodypart_str_id::NULL_ID().str() ) );
        u.add_effect( effect_lucid_dream, 5_minutes );
        REQUIRE( u.has_effect( effect_lucid_dream ) );
        REQUIRE( u.remove_effect( effect_lucid_dream ) );
        const int legacy_hp = u.get_hp() + 10;
        REQUIRE( lua_native_hook_test_helpers::call_native_hook(
                     "xedra:chronomancer.damage_reversal", u ) );
        CHECK( u.get_part_hp_cur( body_part_torso ) == legacy_hp );
        CHECK( u.get_part_hp_cur( body_part_arm_l ) == legacy_hp );
        CHECK( u.Creature::get_pain() == 33 );
    }
}

TEST_CASE( "xedra_stable_time_loop_restores_thermal_injuries_by_part",
           "[.][mods][xedra_evolved]" )
{
    INFO( "Requires --mods xedra_evolved" );
    REQUIRE( effect_xedra_chronomancer_stable_timeloop.is_valid() );
    cata::lua_platform::runtime_world_ready( true );
    clear_avatar();
    clear_map_without_vision();
    avatar &u = get_avatar();
    const on_out_of_scope cleanup( [&u] { u.clear_effects(); } );
    const override_option always_wound( "WOUND_CHANCE", "1" );

    const bodypart &left = *u.get_part( body_part_arm_l );
    const bodypart &right = *u.get_part( body_part_arm_r );
    REQUIRE( ccb::domains::character::apply_thermal_burn( u, body_part_hand_l, false ) );
    u.update_wounds( 2_minutes );
    REQUIRE( left.has_wound( wound_thermal_blister ) );
    const wound original = left.get_wounds().front();
    u.set_pain( 7 );
    u.set_thirst( 15 );
    u.add_effect( effect_xedra_chronomancer_stable_timeloop, 1_hours );
    REQUIRE( u.has_effect( effect_xedra_chronomancer_stable_timeloop ) );

    REQUIRE( ccb::domains::character::apply_thermal_burn( u, body_part_hand_l, true ) );
    REQUIRE( deal_one_heat_hit( u, body_part_hand_r, 15 ).type_damage( damage_heat ) == 15 );
    REQUIRE( left.has_wound( wound_thermal_burn ) );
    REQUIRE( right.has_wound( wound_thermal_burn ) );
    u.set_pain( 21 );
    u.set_thirst( 40 );
    SECTION( "rewind restores the saved tier and healing state" ) {
        REQUIRE( u.remove_effect( effect_xedra_chronomancer_stable_timeloop ) );
        CHECK_FALSE( right.has_wounds() );
        REQUIRE( left.get_wounds().size() == 1 );
        const wound &restored = left.get_wounds().front();
        CHECK( restored.type == original.type );
        CHECK( restored.get_healing_progress() == original.get_healing_progress() );
        CHECK( restored.get_healing_time() == original.get_healing_time() );
        CHECK( restored.get_base_pain() == original.get_base_pain() );
        CHECK( u.get_pain() == 7 + original.get_pain() );
    }
    SECTION( "an effect started on an old save has no thermal baseline" ) {
        u.remove_value( "thermal_snapshot:xedra_stable_timeloop" );
        REQUIRE( u.remove_effect( effect_xedra_chronomancer_stable_timeloop ) );
        CHECK( left.has_wound( wound_thermal_burn ) );
        CHECK( right.has_wound( wound_thermal_burn ) );
        CHECK_FALSE( ccb::domains::character::take_recent_damage( u ) );
    }
    CHECK( u.Creature::get_pain() == 7 );
    CHECK( u.get_thirst() == 15 );
}

TEST_CASE( "xedra_stable_time_loop_and_lucid_dream_keep_independent_thermal_snapshots",
           "[.][mods][xedra_evolved]" )
{
    INFO( "Requires --mods xedra_evolved" );
    REQUIRE( effect_xedra_chronomancer_stable_timeloop.is_valid() );
    REQUIRE( effect_lucid_dream.is_valid() );
    cata::lua_platform::runtime_world_ready( true );
    clear_avatar();
    clear_map_without_vision();
    avatar &u = get_avatar();
    const on_out_of_scope cleanup( [] { clear_avatar(); } );
    u.setpos( get_map(), tripoint_bub_ms( 60, 60, 0 ) );
    const bodypart &left = *u.get_part( body_part_arm_l );
    const bodypart &right = *u.get_part( body_part_arm_r );

    REQUIRE( ccb::domains::character::apply_thermal_burn( u, body_part_arm_l, false ) );
    u.update_wounds( 2_minutes );
    u.add_effect( effect_xedra_chronomancer_stable_timeloop, 1_hours );
    REQUIRE( u.has_effect( effect_xedra_chronomancer_stable_timeloop ) );

    REQUIRE( ccb::domains::character::apply_thermal_burn( u, body_part_arm_l, true ) );
    REQUIRE( ccb::domains::character::apply_thermal_burn( u, body_part_arm_r, false ) );
    u.update_wounds( 4_minutes );
    u.add_effect( effect_lucid_dream, 5_minutes );
    REQUIRE( u.has_effect( effect_lucid_dream ) );

    REQUIRE( ccb::domains::character::apply_thermal_burn( u, body_part_arm_r, true ) );
    REQUIRE( ccb::domains::character::apply_thermal_burn( u, body_part_leg_l, false ) );
    u.update_wounds( 1_minutes );

    const auto restore_loop = [&u, &left, &right]() {
        REQUIRE( u.remove_effect( effect_xedra_chronomancer_stable_timeloop ) );
        REQUIRE( left.has_wound( wound_thermal_blister ) );
        CHECK( left.get_wounds().front().get_healing_progress() == 2_minutes );
        CHECK_FALSE( right.has_wounds() );
        CHECK_FALSE( u.get_part( body_part_leg_l )->has_wounds() );
    };
    const auto restore_dream = [&u, &left, &right]() {
        REQUIRE( u.remove_effect( effect_lucid_dream ) );
        REQUIRE( left.has_wound( wound_thermal_burn ) );
        REQUIRE( right.has_wound( wound_thermal_blister ) );
        CHECK( left.get_wounds().front().get_healing_progress() == 4_minutes );
        CHECK( right.get_wounds().front().get_healing_progress() == 4_minutes );
        CHECK_FALSE( u.get_part( body_part_leg_l )->has_wounds() );
    };
    SECTION( "the dream ends before the loop" ) {
        restore_dream();
        restore_loop();
    }
    SECTION( "the loop ends while still dreaming" ) {
        restore_loop();
        restore_dream();
    }
}

TEST_CASE( "xedra_thermal_protection_blocks_burns_but_does_not_cure_them",
           "[.][mods][xedra_evolved]" )
{
    INFO( "Requires --mods xedra_evolved" );
    const efftype_id protection( GENERATE( "effect_flame_immunity", "effect_hidden_flame_immunity",
                                           "effect_hedge_extinguish_fire_spell_self_resistance",
                                           "effect_changeling_summer_ring_of_flames" ) );
    CAPTURE( protection );
    REQUIRE( protection.is_valid() );
    clear_avatar();
    avatar &u = get_avatar();
    const on_out_of_scope cleanup( [&u] { u.clear_effects(); } );

    ccb::domains::character::apply_thermal_burn( u, body_part_arm_l, false );
    u.update_wounds( 2_minutes );
    u.add_effect( protection, 1_minutes );
    ccb::domains::character::apply_thermal_burn( u, body_part_arm_l, true );
    ccb::domains::character::apply_thermal_burn( u, body_part_arm_r, true );

    const bodypart &injured_arm = *u.get_part( body_part_arm_l );
    REQUIRE( injured_arm.get_wounds().size() == 1 );
    CHECK( injured_arm.has_wound( wound_thermal_blister ) );
    CHECK( injured_arm.get_wounds().front().get_healing_progress() == 2_minutes );
    CHECK_FALSE( u.get_part( body_part_arm_r )->has_wounds() );
}

TEST_CASE( "xedra_time_freeze_pauses_thermal_healing_on_real_turns",
           "[.][mods][xedra_evolved]" )
{
    INFO( "Requires --mods xedra_evolved" );
    REQUIRE( effect_xedra_time_freeze.is_valid() );
    cata::lua_platform::runtime_world_ready( true );
    clear_avatar();
    clear_map_without_vision();
    avatar &u = get_avatar();
    const restore_on_out_of_scope restore_turn( calendar::turn );
    const on_out_of_scope cleanup( [&u] { u.clear_effects(); } );

    ccb::domains::character::apply_thermal_burn( u, body_part_arm_l, true );
    u.update_wounds( 2_minutes );
    const bodypart &arm = *u.get_part( body_part_arm_l );
    REQUIRE( arm.has_wound( wound_thermal_burn ) );
    u.add_effect( effect_xedra_time_freeze, 10_turns );
    REQUIRE( u.has_effect( effect_xedra_time_freeze ) );
    calendar::turn += 1_turns;
    u.process_turn();
    CHECK( arm.get_wounds().front().get_healing_progress() == 2_minutes );

    REQUIRE( u.remove_effect( effect_xedra_time_freeze ) );
    calendar::turn += 1_turns;
    u.process_turn();
    CHECK( arm.get_wounds().front().get_healing_progress() == 2_minutes + 1_turns );
}

#endif // CATA_ENABLE_LUA_PLATFORM
