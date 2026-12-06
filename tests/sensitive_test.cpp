#include <climits>

#include "avatar.h"
#include "domains/character/bodypart.h"
#include "domains/systems/calendar.h"
#include "cata_catch.h"
#include "domains/character/character.h"
#include "domains/systems/coordinates.h"
#include "domains/character/effect.h"
#include "domains/items/itype.h"
#include "legacy_frontends/legacy_world_globals.h"
#include "domains/map/map_scale_constants.h"
#include "player_helpers.h"
#include "domains/map/point.h"
#include "domains/systems/type_id.h"
#include "domains/character/char_health_ops.h"
#include "domains/character/char_progression_social_ops.h"

struct trap;

static const efftype_id effect_dulled_senses( "dulled_senses" );
static const efftype_id effect_heightened_senses( "heightened_senses" );
static const efftype_id effect_sleep( "sleep" );

static const skill_id skill_dodge( "dodge" );
static const skill_id skill_fabrication( "fabrication" );

// The equilibrium reads live stim, painkiller, and sleep deprivation values,
// and focus recovery is capped by sleepiness; clear whatever other tests have
// left behind on the shared avatar.
static void reset_sensitivity_sources( Character &dude )
{
    dude.set_stim( 0 );
    dude.set_painkiller( 0 );
    dude.set_sleep_deprivation( 0 );
    dude.set_sleepiness( 0 );
}

TEST_CASE( "sensitive_values_are_clamped_to_their_ranges", "[sensitive][character]" )
{
    avatar &dummy = get_avatar();
    clear_character( dummy );
    ccb::domains::character::mod_sensitive( dummy,  -500 );
    CHECK( ccb::domains::character::get_sensitive( dummy ) == 0 );

    // Extreme modifiers must be clamped, not overflow, before being applied.
    ccb::domains::character::mod_sensitive( dummy,  INT_MAX );
    CHECK( ccb::domains::character::get_sensitive( dummy ) == INT_MAX );

    ccb::domains::character::mod_sensitive_mod( dummy,  INT_MAX );
    CHECK( ccb::domains::character::get_sensitive_mod( dummy ) == 500 );

    ccb::domains::character::set_sensitive_mod( dummy,  250 );
    ccb::domains::character::mod_sensitive_mod( dummy,  INT_MIN );
    CHECK( ccb::domains::character::get_sensitive_mod( dummy ) == 0 );
}

TEST_CASE( "sensitive_mod_total_reflects_its_sources", "[sensitive][character]" )
{
    avatar &dummy = get_avatar();
    clear_character( dummy );
    reset_sensitivity_sources( dummy );
    // Neutral baseline with no active sources.
    CHECK( ccb::domains::character::get_sensitive_mod_total( dummy ) == 100 );

    // Stimulants raise and depressants lower the equilibrium: 25 * ln(2) = ~17.3.
    dummy.set_stim( 25 );
    CHECK( ccb::domains::character::get_sensitive_mod_total( dummy ) == 117 );
    dummy.set_stim( -25 );
    CHECK( ccb::domains::character::get_sensitive_mod_total( dummy ) == 83 );
    dummy.set_stim( 0 );

    // Painkillers saturate at -15 around 200 pkill.
    dummy.set_painkiller( 200 );
    CHECK( ccb::domains::character::get_sensitive_mod_total( dummy ) == 85 );

    // When stim and painkillers both dull sensitivity only half of the
    // weaker effect stacks: -15 + (-17.3 / 2).
    dummy.set_stim( -25 );
    CHECK( ccb::domains::character::get_sensitive_mod_total( dummy ) == 76 );
    dummy.set_stim( 0 );
    dummy.set_painkiller( 0 );

    // Sleep deprivation saturates at -10.
    dummy.set_sleep_deprivation( static_cast<int>( SLEEP_DEPRIVATION_MASSIVE ) );
    CHECK( ccb::domains::character::get_sensitive_mod_total( dummy ) == 90 );
    dummy.set_sleep_deprivation( 0 );
    CHECK( ccb::domains::character::get_sensitive_mod_total( dummy ) == 100 );
}

TEST_CASE( "sensitive_drifts_towards_its_equilibrium", "[sensitive][character]" )
{
    avatar &dummy = get_avatar();
    clear_character( dummy );
    reset_sensitivity_sources( dummy );
    // Rising towards the equilibrium, never overshooting it.
    ccb::domains::character::set_sensitive( dummy,  50 );
    for( int i = 0; i < 200 && ccb::domains::character::get_sensitive( dummy ) != 100; ++i ) {
        const int before = ccb::domains::character::get_sensitive( dummy );
        ccb::domains::character::update_sensitive( dummy );
        INFO( "step " << i << ": " << before << " -> " << ccb::domains::character::get_sensitive( dummy ) );
        REQUIRE( ccb::domains::character::get_sensitive( dummy ) > before );
        REQUIRE( ccb::domains::character::get_sensitive( dummy ) <= 100 );
    }
    REQUIRE( ccb::domains::character::get_sensitive( dummy ) == 100 );

    // Falling towards a lower equilibrium.
    ccb::domains::character::set_sensitive_mod( dummy,  40 );
    for( int i = 0; i < 200 && ccb::domains::character::get_sensitive( dummy ) != 40; ++i ) {
        const int before = ccb::domains::character::get_sensitive( dummy );
        ccb::domains::character::update_sensitive( dummy );
        INFO( "step " << i << ": " << before << " -> " << ccb::domains::character::get_sensitive( dummy ) );
        REQUIRE( ccb::domains::character::get_sensitive( dummy ) < before );
        REQUIRE( ccb::domains::character::get_sensitive( dummy ) >= 40 );
    }
    REQUIRE( ccb::domains::character::get_sensitive( dummy ) == 40 );

    // No oscillation once the equilibrium is reached.
    ccb::domains::character::update_sensitive( dummy );
    CHECK( ccb::domains::character::get_sensitive( dummy ) == 40 );
}

TEST_CASE( "threshold_perception_effects_track_sensitivity", "[sensitive][character][effect]" )
{
    avatar &dummy = get_avatar();
    clear_character( dummy );
    ccb::domains::character::update_sensitive_per_effects( dummy );
    CHECK_FALSE( dummy.has_effect( effect_dulled_senses ) );
    CHECK_FALSE( dummy.has_effect( effect_heightened_senses ) );

    // Mild numbness grants one tier of dulled senses.
    ccb::domains::character::set_sensitive( dummy,  60 );
    ccb::domains::character::update_sensitive_per_effects( dummy );
    REQUIRE( dummy.has_effect( effect_dulled_senses ) );
    CHECK( dummy.get_effect_int( effect_dulled_senses ) == 1 );
    CHECK_FALSE( dummy.has_effect( effect_heightened_senses ) );

    // Deepening numbness escalates to the second tier.
    ccb::domains::character::set_sensitive( dummy,  30 );
    ccb::domains::character::update_sensitive_per_effects( dummy );
    REQUIRE( dummy.has_effect( effect_dulled_senses ) );
    CHECK( dummy.get_effect_int( effect_dulled_senses ) == 2 );

    // Sharpening swaps dulled for heightened senses tier by tier.
    ccb::domains::character::set_sensitive( dummy,  300 );
    ccb::domains::character::update_sensitive_per_effects( dummy );
    CHECK_FALSE( dummy.has_effect( effect_dulled_senses ) );
    REQUIRE( dummy.has_effect( effect_heightened_senses ) );
    CHECK( dummy.get_effect_int( effect_heightened_senses ) == 1 );

    ccb::domains::character::set_sensitive( dummy,  450 );
    ccb::domains::character::update_sensitive_per_effects( dummy );
    CHECK( dummy.get_effect_int( effect_heightened_senses ) == 2 );

    // Returning to the neutral band clears both effects.
    ccb::domains::character::set_sensitive( dummy,  100 );
    ccb::domains::character::update_sensitive_per_effects( dummy );
    CHECK_FALSE( dummy.has_effect( effect_dulled_senses ) );
    CHECK_FALSE( dummy.has_effect( effect_heightened_senses ) );
}

TEST_CASE( "gained_pain_scales_with_sensitivity", "[sensitive][character][pain]" )
{
    avatar &dummy = get_avatar();
    clear_character( dummy );
    // Exact anchors of the multiplier curve.
    ccb::domains::character::set_sensitive( dummy,  0 );
    CHECK( ccb::domains::character::sensitive_pain_multiplier( dummy ) == Approx( 0.25 ) );
    ccb::domains::character::set_sensitive( dummy,  50 );
    CHECK( ccb::domains::character::sensitive_pain_multiplier( dummy ) == Approx( 0.75 ) );
    ccb::domains::character::set_sensitive( dummy,  80 );
    CHECK( ccb::domains::character::sensitive_pain_multiplier( dummy ) == Approx( 0.95 ) );
    ccb::domains::character::set_sensitive( dummy,  95 );
    CHECK( ccb::domains::character::sensitive_pain_multiplier( dummy ) == Approx( 1.0 ) );
    ccb::domains::character::set_sensitive( dummy,  120 );
    CHECK( ccb::domains::character::sensitive_pain_multiplier( dummy ) == Approx( 1.0 ) );
    ccb::domains::character::set_sensitive( dummy,  200 );
    CHECK( ccb::domains::character::sensitive_pain_multiplier( dummy ) == Approx( 1.5 ) );
    ccb::domains::character::set_sensitive( dummy,  500 );
    CHECK( ccb::domains::character::sensitive_pain_multiplier( dummy ) == Approx( 2.5 ).epsilon( 0.0001 ) );
    ccb::domains::character::set_sensitive( dummy,  1000 );
    CHECK( ccb::domains::character::sensitive_pain_multiplier( dummy ) == Approx( 2.5 ).epsilon( 0.0001 ) );

    // Numb characters gain proportionally less pain from the same source.
    ccb::domains::character::set_sensitive( dummy,  100 );
    dummy.set_pain( 0 );
    const int neutral_gain = dummy.mod_pain( 20, body_part_torso );
    dummy.set_pain( 0 );
    ccb::domains::character::set_sensitive( dummy,  50 );
    const int numb_gain = dummy.mod_pain( 20, body_part_torso );
    INFO( "neutral gain: " << neutral_gain << ", numb gain: " << numb_gain );
    CHECK( numb_gain > 0 );
    CHECK( numb_gain * 4 == Approx( neutral_gain * 3 ).epsilon( 0.01 ) );
}

TEST_CASE( "sensitivity_shifts_pain_wake_threshold", "[sensitive][character][sleep][pain]" )
{
    avatar &dummy = get_avatar();
    clear_character( dummy );
    auto lay_asleep = [&dummy]() {
        dummy.remove_effect( effect_sleep );
        dummy.add_effect( effect_sleep, 1_hours );
        REQUIRE( dummy.get_effect( effect_sleep ).get_duration() > 0_turns );
    };

    // Extremely numb characters sleep through small pain bursts. The shifted
    // threshold (rng(3..5) plus at least 4) stays above an intensity of 1.
    ccb::domains::character::set_sensitive( dummy,  0 );
    lay_asleep();
    ccb::domains::character::react_to_felt_pain( dummy,  1 );
    CHECK( dummy.get_effect( effect_sleep ).get_duration() > 0_turns );

    // Extremely sensitive characters wake from any pain burst: even the base
    // threshold minus its maximum shift cannot exceed an intensity of 1.
    ccb::domains::character::set_sensitive( dummy,  300 );
    lay_asleep();
    ccb::domains::character::react_to_felt_pain( dummy,  1 );
    CHECK( dummy.get_effect( effect_sleep ).get_duration() == 0_turns );

    // Neutral characters still wake from a large pain burst.
    ccb::domains::character::set_sensitive( dummy,  100 );
    lay_asleep();
    ccb::domains::character::react_to_felt_pain( dummy,  9 );
    CHECK( dummy.get_effect( effect_sleep ).get_duration() == 0_turns );
}

TEST_CASE( "trap_avoidance_shifts_with_sensitivity", "[sensitive][character][trap]" )
{
    avatar &dummy = get_avatar();
    clear_character( dummy );
    dummy.set_dex_base( 8 );
    dummy.set_skill_level( skill_dodge, 8 );

    const trap &glass = *trap_id( "tr_glass" );
    const tripoint_bub_ms pos( HALF_MAPSIZE_X, HALF_MAPSIZE_Y, 0 );

    constexpr int iters = 20000;
    auto avoided_count = [&dummy, &glass, &pos]() {
        int avoided = 0;
        for( int i = 0; i < iters; ++i ) {
            if( dummy.avoid_trap( pos, glass ) ) {
                ++avoided;
            }
        }
        return avoided;
    };

    // Both roll sequences are random, but with 20k samples the expected shift
    // of roughly +10% avoidance dwarfs the sampling noise (~0.35%).
    ccb::domains::character::set_sensitive( dummy,  0 );
    const int numb = avoided_count();
    ccb::domains::character::set_sensitive( dummy,  400 );
    const int sharp = avoided_count();

    INFO( "numb avoided " << numb << "/" << iters << ", sharp avoided " << sharp <<
          "/" << iters );
    CHECK( sharp > numb );
    CHECK( sharp - numb > iters / 25 );
}

TEST_CASE( "focus_recovery_scales_with_sensitivity", "[sensitive][character][focus]" )
{
    avatar &dummy = get_avatar();
    clear_character( dummy );
    reset_sensitivity_sources( dummy );
    // With neutral morale the focus equilibrium is 100. Starting from focus 1
    // leaves a change of 99 points per tick, which survives the pool/1000
    // rounding when read back through get_focus().
    ccb::domains::character::set_sensitive( dummy,  100 );
    ccb::domains::character::set_focus( dummy,  1 );
    ccb::domains::character::update_mental_focus( dummy );
    CHECK( dummy.get_focus() == 1 );

    // Fully numb characters recover at most 75% as fast: 99 * 0.75 = 74.
    ccb::domains::character::set_sensitive( dummy,  0 );
    ccb::domains::character::set_focus( dummy,  1 );
    ccb::domains::character::update_mental_focus( dummy );
    CHECK( dummy.get_focus() == 1 );

    // Highly sensitive characters recover up to 25% faster: 99 * 1.25 = 123.
    ccb::domains::character::set_sensitive( dummy,  500 );
    ccb::domains::character::set_focus( dummy,  1 );
    ccb::domains::character::update_mental_focus( dummy );
    CHECK( dummy.get_focus() == 2 );
}

TEST_CASE( "focus_drain_while_practicing_scales_with_sensitivity",
           "[sensitive][character][focus]" )
{
    avatar &dummy = get_avatar();
    clear_character( dummy );
    dummy.set_skill_level( skill_fabrication, 0 );

    // Large pools keep the drain on its linear branch (>= 1000), so the
    // resulting focus values are exact integers.
    auto drain_to = [&]( int sens ) {
        ccb::domains::character::set_sensitive( dummy,  sens );
        ccb::domains::character::set_focus( dummy,  200 ); // pool = 200000, base drain = max(2000, 1000)
        dummy.practice( skill_fabrication, 1 );
        return dummy.get_focus();
    };

    CHECK( drain_to( 50 ) == 198 );
    // One point below 50 speeds burnout by exactly 1%: 2000 * 1.25 = 2500.
    CHECK( drain_to( 25 ) == 197 );
    CHECK( drain_to( 0 ) == 197 );
    // Every 10 points above 200 slow it by 1%, capped at -50%: 1000 drained.
    CHECK( drain_to( 700 ) == 199 );
}

TEST_CASE( "comestible_sensitive_field_modifies_sensitivity", "[sensitive][character][item]" )
{
    avatar &dummy = get_avatar();
    clear_character( dummy );

    islot_comestible comest;

    comest.sensitive = 10;
    ccb::domains::character::modify_sensitive( dummy,  comest );
    CHECK( ccb::domains::character::get_sensitive( dummy ) == 110 );

    comest.sensitive = -30;
    ccb::domains::character::modify_sensitive( dummy,  comest );
    CHECK( ccb::domains::character::get_sensitive( dummy ) == 80 );

    // Zero is a no-op and the value never drops below zero.
    comest.sensitive = 0;
    ccb::domains::character::modify_sensitive( dummy,  comest );
    CHECK( ccb::domains::character::get_sensitive( dummy ) == 80 );

    comest.sensitive = -500;
    ccb::domains::character::modify_sensitive( dummy,  comest );
    CHECK( ccb::domains::character::get_sensitive( dummy ) == 0 );
}

TEST_CASE( "comestible_sensitivity_has_diminishing_returns_past_thresholds",
           "[sensitive][character][item]" )
{
    avatar &dummy = get_avatar();
    clear_character( dummy );

    islot_comestible comest;

    // Pushing above the equilibrium and past the +50% pain anchor halves the gain.
    ccb::domains::character::set_sensitive( dummy,  250 );
    comest.sensitive = 10;
    ccb::domains::character::modify_sensitive( dummy,  comest );
    CHECK( ccb::domains::character::get_sensitive( dummy ) == 255 );

    // Past the +150% cap only a quarter applies: 10 / 4.
    ccb::domains::character::set_sensitive( dummy,  600 );
    ccb::domains::character::modify_sensitive( dummy,  comest );
    CHECK( ccb::domains::character::get_sensitive( dummy ) == 602 );

    // Rising back towards the equilibrium from below is never diminished.
    ccb::domains::character::set_sensitive_mod( dummy,  300 );
    ccb::domains::character::set_sensitive( dummy,  40 );
    comest.sensitive = 30;
    ccb::domains::character::modify_sensitive( dummy,  comest );
    CHECK( ccb::domains::character::get_sensitive( dummy ) == 70 );

    // Mirror image for dulling agents past the perception thresholds.
    ccb::domains::character::set_sensitive_mod( dummy,  100 );
    ccb::domains::character::set_sensitive( dummy,  80 );
    comest.sensitive = -20;
    ccb::domains::character::modify_sensitive( dummy,  comest );
    CHECK( ccb::domains::character::get_sensitive( dummy ) == 60 );

    ccb::domains::character::set_sensitive( dummy,  60 );
    ccb::domains::character::modify_sensitive( dummy,  comest );
    CHECK( ccb::domains::character::get_sensitive( dummy ) == 50 );

    ccb::domains::character::set_sensitive( dummy,  45 );
    comest.sensitive = -20;
    ccb::domains::character::modify_sensitive( dummy,  comest );
    CHECK( ccb::domains::character::get_sensitive( dummy ) == 40 );
}
