#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "domains/character/body_part_set.h"
#include "domains/character/bodypart.h"
#include "domains/systems/calendar.h"
#include "cata_catch.h"
#include "domains/systems/cata_scope_helpers.h"
#include "domains/character/character.h"
#include "domains/systems/coordinates.h"
#include "domains/items/flag.h"
#include "game.h"
#include "item.h"
#include "domains/items/itype.h"
#include "domains/systems/magic_enchantment.h"
#include "legacy_frontends/legacy_world_globals.h"
#include "domains/map/map.h"
#include "domains/map/map_helpers.h"
#include "map_helpers_tests.h"
#include "domains/npc/npc.h"
#include "domains/npc/npc_opinion.h"
#include "options_helpers.h"
#include "domains/character/pimpl.h"
#include "player_helpers.h"
#include "domains/systems/type_id.h"
#include "domains/systems/units.h"
#include "domains/worldgen/weather.h"
#include "domains/worldgen/weather_gen.h"
#include "domains/worldgen/weather_type.h"
#include "domains/character/char_bionics_ops.h"
#include "domains/character/char_health_ops.h"
#include "domains/character/char_movement_ops.h"
#include "domains/character/char_progression_social_ops.h"
#include "domains/items/item_armor_ops.h"

static const bodypart_str_id body_part_test_alt_arm_l( "test_alt_arm_l" );
static const bodypart_str_id body_part_test_bird_foot_l( "test_bird_foot_l" );
static const bodypart_str_id body_part_test_bird_foot_r( "test_bird_foot_r" );
static const bodypart_str_id body_part_test_bird_wing_l( "test_bird_wing_l" );
static const bodypart_str_id body_part_test_bird_wing_r( "test_bird_wing_r" );
static const bodypart_str_id body_part_test_corvid_beak( "test_corvid_beak" );
static const bodypart_str_id body_part_test_lizard_tail( "test_lizard_tail" );
static const bodypart_str_id body_part_test_partial_wing_l( "test_partial_wing_l" );

static const character_modifier_id character_modifier_liquid_consume_mod( "liquid_consume_mod" );
static const character_modifier_id character_modifier_solid_consume_mod( "solid_consume_mod" );

static const efftype_id effect_mending( "mending" );
static const efftype_id effect_winded_arm( "winded_arm" );

static const enchantment_id enchantment_ENCH_TEST_ALT_ARMS( "ENCH_TEST_ALT_ARMS" );
static const enchantment_id enchantment_ENCH_TEST_BIRD_PARTS( "ENCH_TEST_BIRD_PARTS" );
static const enchantment_id enchantment_ENCH_TEST_LIZARD_TAIL( "ENCH_TEST_LIZARD_TAIL" );

static const itype_id itype_test_bird_boots( "test_bird_boots" );
static const itype_id itype_test_jumpsuit_cotton( "test_jumpsuit_cotton" );
static const itype_id itype_test_liquid( "test_liquid" );
static const itype_id itype_test_longshirt( "test_longshirt" );
static const itype_id itype_test_pine_nuts( "test_pine_nuts" );
static const itype_id itype_test_shackles( "test_shackles" );
static const itype_id itype_test_winglets( "test_winglets" );
static const itype_id itype_test_winglets_left( "test_winglets_left" );

static const json_character_flag json_flag_WALL_CLING( "WALL_CLING" );

static const sub_bodypart_str_id
sub_body_part_sub_limb_test_bird_foot_l( "sub_limb_test_bird_foot_l" );
static const sub_bodypart_str_id
sub_body_part_sub_limb_test_bird_foot_r( "sub_limb_test_bird_foot_r" );

static const ter_str_id ter_t_grass( "t_grass" );
static const trait_id trait_DEBUG_BIG_HEAD( "DEBUG_BIG_HEAD" );
static const trait_id trait_DEBUG_ONLY_HEAD( "DEBUG_ONLY_HEAD" );
static const trait_id trait_DEBUG_TAIL( "DEBUG_TAIL" );

static void create_bird_char( Character &dude )
{
    clear_character( dude, true );

    dude.enchantment_cache->force_add( *enchantment_ENCH_TEST_BIRD_PARTS, dude );
    dude.recalculate_bodyparts();
    REQUIRE( dude.has_part( body_part_test_corvid_beak ) );
    REQUIRE( dude.has_part( body_part_test_bird_wing_l ) );
    REQUIRE( dude.has_part( body_part_test_bird_wing_r ) );
    REQUIRE( dude.has_part( body_part_test_bird_foot_l ) );
    REQUIRE( dude.has_part( body_part_test_bird_foot_r ) );
    REQUIRE( !dude.has_part( body_part_mouth ) );
    REQUIRE( !dude.has_part( body_part_hand_l ) );
    REQUIRE( !dude.has_part( body_part_hand_r ) );
    REQUIRE( !dude.has_part( body_part_foot_l ) );
    REQUIRE( !dude.has_part( body_part_foot_r ) );
}

TEST_CASE( "Gaining_losing_limbs", "[limb]" )
{
    standard_npc dude( &g->runtime(), "Test NPC" );
    clear_character( dude, true );
    static std::vector<bodypart_id> base_parts = dude.get_all_body_parts();
    REQUIRE( base_parts.size() == 12 );
    // Gain a tail and re-check
    dude.toggle_trait( trait_DEBUG_TAIL );
    REQUIRE( dude.has_trait( trait_DEBUG_TAIL ) );
    CHECK( dude.get_all_body_parts().size() == 13 );

    // Lose trait and lose the tail
    dude.toggle_trait( trait_DEBUG_TAIL );
    REQUIRE( !dude.has_trait( trait_DEBUG_TAIL ) );
    CHECK( dude.get_all_body_parts().size() == 12 );

    // Lose every limb aside from the head
    dude.toggle_trait( trait_DEBUG_ONLY_HEAD );
    REQUIRE( dude.has_trait( trait_DEBUG_ONLY_HEAD ) );
    CHECK( dude.get_all_body_parts().size() == 3 );
    REQUIRE( dude.has_part( body_part_head ) );

    // Turn our head into a big head
    dude.toggle_trait( trait_DEBUG_BIG_HEAD );
    CHECK( dude.get_all_body_parts().size() == 3 );
    REQUIRE( !dude.has_part( body_part_head ) );
}

TEST_CASE( "limb_conditional_flags", "[character][encumbrance][limb]" )
{
    standard_npc dude( &g->runtime(), "Test NPC" );
    item wing_cover_left( itype_test_winglets_left );
    create_bird_char( dude );
    // Flags are recognized and counted correctly
    REQUIRE( ccb::domains::character::has_bodypart_with_flag( dude,  json_flag_WALL_CLING ) );
    REQUIRE( ccb::domains::character::count_flag( dude,  json_flag_WALL_CLING ) == 2 );

    // Damage the right wing below its health limit, disabling one instance of the flag
    dude.set_part_hp_cur( body_part_test_bird_wing_r, 10 );
    CHECK( ccb::domains::character::has_bodypart_with_flag( dude,  json_flag_WALL_CLING ) );
    CHECK( ccb::domains::character::count_flag( dude,  json_flag_WALL_CLING ) == 1 );

    // Encumber the left wing above its enc limit, disabling all flags
    dude.wear_item( wing_cover_left, false );
    REQUIRE( dude.get_part_encumbrance( body_part_test_bird_wing_l ) >= 15 );
    CHECK( !ccb::domains::character::has_bodypart_with_flag( dude,  json_flag_WALL_CLING ) );
    CHECK( ccb::domains::character::count_flag( dude,  json_flag_WALL_CLING ) == 0 );

    // Reset our right wing, flag still is enabled again
    dude.set_part_hp_cur( body_part_test_bird_wing_r, 100 );
    CHECK( ccb::domains::character::count_flag( dude,  json_flag_WALL_CLING ) == 1 );
    // Disable it with a windage effect
    dude.add_effect( effect_winded_arm, 1_hours, body_part_test_bird_wing_r, false, 1, true );
    REQUIRE( dude.get_effects_with_flag( flag_EFFECT_LIMB_DISABLE_CONDITIONAL_FLAGS ).size() == 1 );
    CHECK( ccb::domains::character::count_flag( dude,  json_flag_WALL_CLING ) == 0 );

}

TEST_CASE( "Limb_ugliness_calculations", "[character][npc][limb]" )
{
    standard_npc dude( &g->runtime(), "Test NPC" );
    standard_npc beholder( &g->runtime(), "Beholder" );
    item wing_covers( itype_test_winglets );
    // We start at +/- 3 because of being unarmed
    REQUIRE( beholder.get_opinion_values( dude ).fear == -3 );
    REQUIRE( beholder.get_opinion_values( dude ).trust == 3 );

    //Fear gets increased by half of ugliness total, trust decreased by a third
    // But there are knock-on effects from +fear leading to -trust
    create_bird_char( dude );
    CHECK( beholder.get_opinion_values( dude ).fear == 39 );
    CHECK( beholder.get_opinion_values( dude ).trust == -25 );

    // TODO: fix covered ugliness and test it...
}

TEST_CASE( "Healing/mending_bonuses", "[character][limb]" )
{
    standard_npc dude( &g->runtime(), "Test NPC" );
    clear_character( dude, true );
    dude.enchantment_cache->force_add( *enchantment_ENCH_TEST_LIZARD_TAIL, dude );
    dude.recalculate_bodyparts();
    REQUIRE( dude.has_part( body_part_test_lizard_tail ) );
    SECTION( "Heal override and heal bonus" ) {
        dude.set_part_hp_cur( body_part_test_lizard_tail, 10 );
        REQUIRE( dude.get_part_hp_cur( body_part_test_lizard_tail ) < dude.get_part_hp_max(
                     body_part_test_lizard_tail ) );
        ccb::domains::character::regen( dude,  to_turns<int>( 5_minutes ) );
        CHECK( dude.get_part_hp_cur( body_part_test_lizard_tail ) == 11 );
    }
    SECTION( "Mend override" ) {
        dude.set_part_hp_cur( body_part_test_lizard_tail, 0 );
        dude.set_part_hp_cur( body_part_arm_l, 0 );
        REQUIRE( dude.is_limb_broken( body_part_test_lizard_tail ) );
        REQUIRE( dude.is_limb_broken( body_part_arm_l ) );
        ccb::domains::character::mend( dude,  to_turns<int>( 5_minutes ) );
        CHECK( dude.has_effect( effect_mending, body_part_test_lizard_tail ) );
        CHECK( !dude.has_effect( effect_mending, body_part_arm_l ) );
    }
}

TEST_CASE( "drying_rate", "[character][limb]" )
{
    clear_map_without_vision();
    map &here = get_map();
    standard_npc dude( &g->runtime(), "Test NPC" );
    clear_character( dude, true );

    set_time_to_day();
    const weather_manager &weather = get_weather();
    w_point &weather_point = *weather.weather_precise;
    scoped_weather_override weather_clear( WEATHER_CLEAR );
    restore_on_out_of_scope restore_temp( weather_point.temperature );
    weather_point.temperature = units::from_fahrenheit( 65 );
    restore_on_out_of_scope restore_humidity( weather_point.humidity );
    weather_point.humidity = 66.0f;

    CAPTURE( weather.weather_id.c_str() );
    CAPTURE( units::to_fahrenheit( weather_point.temperature ) );
    CAPTURE( weather_point.humidity );

    REQUIRE( here.ter( dude.pos_bub() ).id() == ter_t_grass );
    REQUIRE( here.furn( dude.pos_bub() ).id() == furn_str_id::NULL_ID() );

    REQUIRE( body_part_arm_l->drying_rate == 1.0f );
    ccb::domains::character::drench( dude,  100, dude.get_drenching_body_parts(), false );
    REQUIRE( dude.get_part_wetness( body_part_arm_l ) == 200 );

    // Baseline arm dries in 450ish turns
    int base_dry = 0;
    while( dude.get_part_wetness( body_part_arm_l ) > 0 ) {
        ccb::domains::character::update_body_wetness( dude,  weather_point );
        base_dry++;
    }
    // 200 wetness / (1000 drench cap / ~1800 turns ) = 360
    REQUIRE( base_dry == Approx( 360 ).margin( 120 ) );

    // Birdify, clear water
    clear_character( dude, true );
    create_bird_char( dude );
    REQUIRE( here.ter( dude.pos_bub() ).id() == ter_t_grass );
    REQUIRE( here.furn( dude.pos_bub() ).id() == furn_str_id::NULL_ID() );
    REQUIRE( body_part_test_bird_wing_l->drying_rate == 2.0f );
    REQUIRE( body_part_test_bird_wing_r->drying_rate == 0.5f );
    REQUIRE( dude.get_part_wetness( body_part_test_bird_wing_l ) == 0 );
    REQUIRE( dude.get_part_wetness( body_part_test_bird_wing_r ) == 0 );
    ccb::domains::character::drench( dude,  100, dude.get_drenching_body_parts(), false );
    REQUIRE( dude.get_part_wetness( body_part_test_bird_wing_l ) == 200 );
    REQUIRE( dude.get_part_wetness( body_part_test_bird_wing_r ) == 200 );

    int high_dry = 0;
    int low_dry = 0;
    // Filter on the slower drying limb
    while( dude.get_part_wetness( body_part_test_bird_wing_r ) > 0 ) {
        ccb::domains::character::update_body_wetness( dude,  weather_point );
        if( dude.get_part_wetness( body_part_test_bird_wing_l ) > 0 ) {
            high_dry++;
        }
        low_dry++;
    }

    // A drying rate of 2 should halve the drying time
    // Higher margin for the lower rate to account for the randomness
    // 200 wetness / (1000 drench cap / ~(1800/2) turns) = 180
    CHECK( high_dry == Approx( 180 ).margin( 60 ) );
    // 200 wetness / (1000 drench cap / ~(1800*2) turns) = 720
    CHECK( low_dry == Approx( 720 ).margin( 240 ) );
}

TEST_CASE( "Limb_consumption", "[limb]" )
{
    standard_npc dude( &g->runtime(), "Test NPC" );
    const item solid( itype_test_pine_nuts );
    const item liquid( itype_test_liquid );
    clear_character( dude, true );
    // Normal chars are normal
    REQUIRE( ccb::domains::character::get_modifier( dude,
             character_modifier_liquid_consume_mod ) == 1.0f );
    REQUIRE( ccb::domains::character::get_modifier( dude,
             character_modifier_solid_consume_mod ) == 1.0f );
    const time_duration base_solid = ccb::domains::character::get_consume_time( dude,  solid );
    const time_duration base_liquid = ccb::domains::character::get_consume_time( dude,  liquid );
    create_bird_char( dude );
    // Testbird chars are birdy
    REQUIRE( ccb::domains::character::get_modifier( dude,
             character_modifier_liquid_consume_mod ) == 2.0f );
    REQUIRE( ccb::domains::character::get_modifier( dude,
             character_modifier_solid_consume_mod ) == 0.5f );
    CHECK( ccb::domains::character::get_consume_time( dude,  liquid ) == base_liquid * 2 );
    CHECK( ccb::domains::character::get_consume_time( dude,  solid ) == base_solid / 2 );
}
TEST_CASE( "Limb_armor_coverage", "[character][limb][armor]" )
{
    standard_npc dude( &g->runtime(), "Test NPC" );
    item test_shackles( itype_test_shackles );
    item test_jumpsuit_cotton( itype_test_jumpsuit_cotton );
    item wing_covers( itype_test_winglets );
    item bird_boots( itype_test_bird_boots );

    REQUIRE( ccb::domains::items::covers( test_jumpsuit_cotton,  body_part_arm_l ) );
    REQUIRE( ccb::domains::items::portion_for_bodypart( test_jumpsuit_cotton,
             body_part_arm_l )->coverage == 95 );

    clear_character( dude, true );
    create_bird_char( dude );
    REQUIRE( dude.has_part( body_part_test_bird_wing_l ) );
    REQUIRE( dude.has_part( body_part_test_bird_wing_r ) );
    REQUIRE( body_part_test_bird_wing_l->similar_bodypart.has_value() );
    REQUIRE( body_part_test_bird_wing_r->similar_bodypart.has_value() );

    // Explicitly-defined armor covers custom limbs
    CHECK( ccb::domains::items::covers( wing_covers,  body_part_test_bird_wing_l ) );
    CHECK( ccb::domains::items::portion_for_bodypart( wing_covers,
            body_part_test_bird_wing_l )->coverage == 100 );

    // Armor covering a base BP covers derived bodyparts, but not non-derived ones
    CHECK( ccb::domains::items::covers( test_shackles,  body_part_test_bird_wing_l ) );
    CHECK( ccb::domains::items::covers( test_shackles,  body_part_test_bird_wing_r ) );
    CHECK( ccb::domains::items::portion_for_bodypart( test_shackles,
            body_part_test_bird_wing_l )->coverage == 100 );
    CHECK( ccb::domains::items::portion_for_bodypart( test_shackles,
            body_part_test_bird_wing_r )->coverage == 100 );
    CHECK( !ccb::domains::items::covers( test_jumpsuit_cotton,  body_part_test_bird_wing_l ) );

    // Sublimb substitution works the same
    CHECK( ccb::domains::items::covers( bird_boots,  sub_body_part_sub_limb_test_bird_foot_l ) );
    CHECK( ccb::domains::items::covers( bird_boots,  sub_body_part_sub_limb_test_bird_foot_r ) );
    CHECK( ccb::domains::items::portion_for_bodypart( bird_boots,
            sub_body_part_sub_limb_test_bird_foot_l )->coverage ==
           100 );
    CHECK( ccb::domains::items::portion_for_bodypart( bird_boots,
            sub_body_part_sub_limb_test_bird_foot_r )->coverage ==
           100 );
    // Backwards population of coverage works as well
    CHECK( ccb::domains::items::covers( bird_boots,  body_part_test_bird_foot_l ) );
    CHECK( ccb::domains::items::covers( bird_boots,  body_part_test_bird_foot_r ) );
}

TEST_CASE( "get_avg_coverage_filters_phantom_limbs", "[character][limb][armor]" )
{
    item test_shackles( itype_test_shackles );

    SECTION( "fixture wiring" ) {
        // Partial wing picked up via similar_bodypart with scaled coverage
        REQUIRE( ccb::domains::items::covers( test_shackles,  body_part_test_partial_wing_l ) );
        REQUIRE( ccb::domains::items::portion_for_bodypart( test_shackles,
                 body_part_test_partial_wing_l ) );
        REQUIRE( ccb::domains::items::portion_for_bodypart( test_shackles,
                 body_part_test_partial_wing_l )->coverage == 25 );
    }

    SECTION( "default human sees only own body parts" ) {
        clear_avatar();
        // Default filters by player character (human) - only arm_l/r match
        CHECK( ccb::domains::items::get_avg_coverage( test_shackles, &g->runtime() ) == 100 );

        item longshirt( itype_test_longshirt );
        CHECK( ccb::domains::items::get_avg_coverage( longshirt, &g->runtime() ) == 90 );
    }

    SECTION( "bird character with explicit body_part_set" ) {
        standard_npc dude( &g->runtime(), "Test NPC" );
        create_bird_char( dude );
        body_part_set bird_parts;
        bird_parts.fill( dude.get_all_body_parts() );

        // Bird has arm_l/r(100) and test_bird_wing_l/r(100) from this item
        CHECK( ccb::domains::items::get_avg_coverage( test_shackles,  bird_parts ) == 100 );
    }

    SECTION( "alt-arm character" ) {
        clear_avatar();
        Character &viewer = get_player_character();
        viewer.enchantment_cache->force_add( *enchantment_ENCH_TEST_ALT_ARMS, viewer );
        viewer.recalculate_bodyparts();
        REQUIRE( viewer.has_part( body_part_test_alt_arm_l ) );

        item longshirt( itype_test_longshirt );
        // Default uses player character which now has alt arms
        CHECK( ccb::domains::items::get_avg_coverage( longshirt, &g->runtime() ) == 90 );
    }
}

TEST_CASE( "limb_score_effects_and_zero_alloc_run_cost_preserve_exact_values",
           "[limb][move_cost]" )
{
    clear_map_without_vision();
    clear_avatar();
    Character &u = get_player_character();

    const limb_score_id ls_vision( "vision" );
    const limb_score_id ls_manip( "manip" );
    const limb_score_id ls_footing( "footing" );
    const efftype_id eff_glare( "glare" );
    const efftype_id eff_no_power_leg( "test_no_power_leg_r" );

    const float base_vision = u.get_limb_score( ls_vision );
    const float base_manip = u.get_limb_score( ls_manip );
    const float base_footing = u.get_limb_score( ls_footing );
    REQUIRE( base_vision > 0.0f );
    REQUIRE( base_manip > 0.0f );
    REQUIRE( base_footing > 0.0f );

    // Local effect on a non-vision limb must not scale vision, while eyes glare halves vision.
    u.add_effect( eff_glare, 10_turns, bodypart_str_id( "arm_l" ) );
    CHECK( u.get_limb_score( ls_vision ) == Approx( base_vision ) );

    u.add_effect( eff_glare, 10_turns, bodypart_str_id( "eyes" ) );
    CHECK( u.get_limb_score( ls_vision ) == Approx( base_vision * 0.5f ) );
    u.clear_effects();

    // Global limb-score effect scales footing cleanly.
    u.add_effect( eff_no_power_leg, 10_turns );
    CHECK( u.get_limb_score( ls_footing ) == Approx( base_footing * 0.5f ) );
    u.clear_effects();

    // Zero-allocation run_cost must match run_cost_effects across barefoot, shod, and diagonal steps.
    auto check_run_cost_matches_effects = [&]( int base_cost, bool diag, bool expect_effects ) {
        float fx_cost = static_cast<float>( base_cost );
        if( diag ) {
            fx_cost /= M_SQRT2;
        }
        const std::vector<run_cost_effect> fx =
            ccb::domains::character::run_cost_effects( u, fx_cost );
        CHECK( !fx.empty() == expect_effects );
        if( diag ) {
            fx_cost *= M_SQRT2;
        }
        CHECK( ccb::domains::character::run_cost( u, base_cost, diag ) ==
               static_cast<int>( fx_cost ) );
    };

    check_run_cost_matches_effects( 100, false, true );
    check_run_cost_matches_effects( 141, true, true );

    u.wear_item( item( itype_id( "sneakers" ) ), false );
    check_run_cost_matches_effects( 100, false, false );
    check_run_cost_matches_effects( 141, true, false );

    u.set_part_hp_cur( bodypart_str_id( "leg_l" ), 10 );
    check_run_cost_matches_effects( 100, false, true );
    check_run_cost_matches_effects( 180, false, true );
}
