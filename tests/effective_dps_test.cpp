#include <algorithm>
#include <cstdlib>
#include <initializer_list>
#include <map>
#include <memory>
#include <string>
#include <unordered_set>
#include <utility>
#include <vector>

#include "avatar.h"
#include "cata_catch.h"
#include "domains/combat/damage.h"
#include "domains/items/flag.h"
#include "item.h"
#include "domains/items/item_factory.h"
#include "domains/items/item_location.h"
#include "domains/items/itype.h"
#include "legacy_frontends/legacy_world_globals.h"
#include "domains/combat/melee.h"
#include "domains/creatures/monster.h"
#include "player_helpers.h"
#include "domains/systems/ret_val.h"
#include "domains/systems/sounds.h"
#include "domains/systems/string_formatter.h"
#include "domains/systems/test_data.h"
#include "domains/systems/type_id.h"
#include "domains/character/char_combat_ops.h"
#include "domains/character/char_progression_social_ops.h"
#include "domains/items/item_firearm_ops.h"

static const damage_type_id damage_cut( "cut" );

static const itype_id itype_katana( "katana" );
static const itype_id itype_test_balanced_sword( "test_balanced_sword" );
static const itype_id itype_test_clumsy_sword( "test_clumsy_sword" );
static const itype_id itype_test_normal_sword( "test_normal_sword" );

static const mtype_id mon_zombie_smoker_no_weakpoints( "mon_zombie_smoker_no_weakpoints" );
static const mtype_id mon_zombie_soldier_no_weakpoints( "mon_zombie_soldier_no_weakpoints" );
static const mtype_id mon_zombie_survivor_no_weakpoints( "mon_zombie_survivor_no_weakpoints" );
static const mtype_id pseudo_debug_mon( "pseudo_debug_mon" );

static const skill_id skill_bashing( "bashing" );
static const skill_id skill_cutting( "cutting" );
static const skill_id skill_melee( "melee" );
static const skill_id skill_stabbing( "stabbing" );
static const skill_id skill_unarmed( "unarmed" );

// Run a large number of trials of a player attacking a monster with a given weapon,
// and return the average damage done per second.
static double weapon_dps_trials( avatar &attacker, monster &defender, item &weapon )
{
    constexpr int trials = 1000;

    int total_damage = 0;
    int total_moves = 0;

    clear_character( attacker );
    REQUIRE( attacker.can_wield( weapon ).success() );
    attacker.wield( weapon );
    REQUIRE( !!attacker.used_weapon() );
    REQUIRE( attacker.used_weapon()->type == weapon.type );

    const int healthy_kcal = attacker.get_healthy_kcal();
    melee::clear_stats();
    melee_statistic_data melee_stats = melee::combat_stats();
    for( int i = 0; i < 10 && melee_stats.actual_crit_count < 100;
         i++, melee_stats = melee::combat_stats() ) {
        for( int j = 0; j < trials; j++ ) {
            ccb::domains::character::empty_skills( attacker );
            attacker.set_stamina( attacker.get_stamina_max() );
            attacker.set_stored_kcal( healthy_kcal );
            attacker.set_thirst( 0 );
            attacker.set_hunger( 0 );
            attacker.set_pain( 0 );
            attacker.set_str_bonus( 0 );
            attacker.set_dex_bonus( 0 );
            attacker.set_int_bonus( 0 );
            attacker.set_per_bonus( 0 );
            attacker.reset_bonuses();
            attacker.clear_effects();
            ccb::domains::character::clear_miss_reasons( attacker );
            attacker.set_moves( 0 );
            // CCB melee wear can add faults independently of ordinary damage.
            // Restore the original weapon, not just its damage indicator.
            attacker.remove_weapon();
            attacker.wield( weapon );

            int before_moves = attacker.get_moves();

            // Keep the defender at maximum health
            const int starting_hp = defender.get_hp_max();
            defender.set_hp( starting_hp );

            // Attack once
            ccb::domains::character::melee_attack_abstract( attacker,  defender, false, matec_id( "" ) );

            // Tally total damage and moves
            total_damage += std::max( 0, starting_hp - defender.get_hp() );
            total_moves += std::abs( attacker.get_moves() - before_moves );

            // Every hit or miss enqueues a new sound
            // Ideally, we'd have sound vector get cleared after every test, but it's not easy
            sounds::reset_sounds();
        }
    }

    // Scale damage-per-move to damage-per-second
    // 1 second == 100 moves
    return 100.0f * total_damage / total_moves;
}

// Compare actual DPS with estimated effective DPS for an attacker/defender/weapon combo.
static void check_actual_dps( avatar &attacker, monster &defender, item &weapon )
{
    clear_character( attacker );
    double expect_dps = ccb::domains::items::effective_dps( weapon,  attacker, defender );
    double actual_dps = weapon_dps_trials( attacker, defender, weapon );
    CHECK( actual_dps == Approx( expect_dps ).epsilon( 0.2f ) );
}

static void check_accuracy_dps( avatar &attacker, monster &defender, item &wpn1, item &wpn2,
                                item &wpn3 )
{
    clear_character( attacker );
    melee::clear_stats();
    double dps_wpn1 = weapon_dps_trials( attacker, defender, wpn1 );
    const melee_statistic_data wpn1_stats = melee::combat_stats();
    melee::clear_stats();
    double dps_wpn2 = weapon_dps_trials( attacker, defender, wpn2 );
    const melee_statistic_data wpn2_stats = melee::combat_stats();
    melee::clear_stats();
    double dps_wpn3 = weapon_dps_trials( attacker, defender, wpn3 );
    const melee_statistic_data wpn3_stats = melee::combat_stats();
    REQUIRE( wpn1_stats.hit_count > 0 );
    REQUIRE( wpn2_stats.hit_count > 0 );
    REQUIRE( wpn3_stats.hit_count > 0 );
    CAPTURE( wpn1_stats.attack_count );
    CAPTURE( wpn2_stats.attack_count );
    CAPTURE( wpn3_stats.attack_count );
    double wpn1_hit_rate = static_cast<double>( wpn1_stats.hit_count ) / wpn1_stats.attack_count;
    double wpn2_hit_rate = static_cast<double>( wpn2_stats.hit_count ) / wpn2_stats.attack_count;
    double wpn3_hit_rate = static_cast<double>( wpn3_stats.hit_count ) / wpn3_stats.attack_count;
    CHECK( wpn2_hit_rate > wpn1_hit_rate );
    CHECK( wpn3_hit_rate > wpn2_hit_rate );
    CHECK( dps_wpn2 > dps_wpn1 );
    CHECK( dps_wpn3 > dps_wpn2 );
}
TEST_CASE( "effective_damage_per_second", "[effective][dps]" )
{
    avatar &dummy = get_avatar();
    clear_character( dummy );

    item clumsy_sword( itype_test_clumsy_sword );
    item normal_sword( itype_test_normal_sword );
    item good_sword( itype_test_balanced_sword );

    SECTION( "against a debug monster with no armor or dodge" ) {
        monster mummy( pseudo_debug_mon );

        CHECK( ccb::domains::items::effective_dps( clumsy_sword,  dummy, mummy ) == Approx( 25.0f ).epsilon( 0.15f ) );
        CHECK( ccb::domains::items::effective_dps( good_sword,  dummy, mummy ) == Approx( 38.0f ).epsilon( 0.15f ) );
    }

    SECTION( "against an agile target" ) {
        monster smoker( mon_zombie_smoker_no_weakpoints );
        REQUIRE( smoker.get_dodge() >= 4 );

        CHECK( ccb::domains::items::effective_dps( clumsy_sword,  dummy, smoker ) == Approx( 11.0f ).epsilon( 0.15f ) );
        CHECK( ccb::domains::items::effective_dps( good_sword,  dummy, smoker ) == Approx( 25.0f ).epsilon( 0.15f ) );
    }

    SECTION( "against an armored target" ) {
        monster soldier( mon_zombie_soldier_no_weakpoints );

        CHECK( ccb::domains::items::effective_dps( clumsy_sword,  dummy, soldier ) == Approx( 8.0f ).epsilon( 0.15f ) );
        CHECK( ccb::domains::items::effective_dps( good_sword,  dummy, soldier ) == Approx( 15.0f ).epsilon( 0.15f ) );
    }

    SECTION( "effect of STR and DEX on damage per second" ) {
        monster mummy( pseudo_debug_mon );

        SECTION( "STR 6, DEX 6" ) {
            dummy.set_str_base( 6 );
            dummy.set_dex_base( 6 );

            CHECK( ccb::domains::items::effective_dps( clumsy_sword,  dummy, mummy ) == Approx( 20.0f ).epsilon( 0.15f ) );
            CHECK( ccb::domains::items::effective_dps( normal_sword,  dummy, mummy ) == Approx( 26.0f ).epsilon( 0.15f ) );
            CHECK( ccb::domains::items::effective_dps( good_sword,  dummy, mummy ) == Approx( 33.0f ).epsilon( 0.15f ) );
        }

        SECTION( "STR 8, DEX 10" ) {
            dummy.set_str_base( 8 );
            dummy.set_dex_base( 10 );

            CHECK( ccb::domains::items::effective_dps( clumsy_sword,  dummy, mummy ) == Approx( 25.0f ).epsilon( 0.15f ) );
            CHECK( ccb::domains::items::effective_dps( normal_sword,  dummy, mummy ) == Approx( 32.0f ).epsilon( 0.15f ) );
            CHECK( ccb::domains::items::effective_dps( good_sword,  dummy, mummy ) == Approx( 38.0f ).epsilon( 0.15f ) );
        }

        SECTION( "STR 10, DEX 10" ) {
            dummy.set_str_base( 10 );
            dummy.set_dex_base( 10 );

            CHECK( ccb::domains::items::effective_dps( clumsy_sword,  dummy, mummy ) == Approx( 27.0f ).epsilon( 0.15f ) );
            CHECK( ccb::domains::items::effective_dps( normal_sword,  dummy, mummy ) == Approx( 34.0f ).epsilon( 0.15f ) );
            CHECK( ccb::domains::items::effective_dps( good_sword,  dummy, mummy ) == Approx( 41.0f ).epsilon( 0.15f ) );
        }
    }
}

TEST_CASE( "effective_vs_actual_damage_per_second", "[actual][dps][!mayfail]" )
{
    avatar &dummy = get_avatar();
    clear_character( dummy );

    monster soldier( mon_zombie_soldier_no_weakpoints );
    monster smoker( mon_zombie_smoker_no_weakpoints );
    monster survivor( mon_zombie_survivor_no_weakpoints );

    item clumsy_sword( itype_test_clumsy_sword );
    item normal_sword( itype_test_normal_sword );
    item good_sword( itype_test_balanced_sword );

    SECTION( "soldier zombie" ) {
        check_actual_dps( dummy, soldier, clumsy_sword );
        check_actual_dps( dummy, soldier, normal_sword );
        check_actual_dps( dummy, soldier, good_sword );
    }

    SECTION( "smoker zombie" ) {
        check_actual_dps( dummy, smoker, clumsy_sword );
        check_actual_dps( dummy, smoker, normal_sword );
        check_actual_dps( dummy, smoker, good_sword );
    }

    SECTION( "survivor zombie" ) {
        check_actual_dps( dummy, survivor, clumsy_sword );
        check_actual_dps( dummy, survivor, normal_sword );
        check_actual_dps( dummy, survivor, good_sword );
    }
}

TEST_CASE( "accuracy_increases_success", "[accuracy][dps]" )
{
    avatar &dummy = get_avatar();
    clear_character( dummy );

    monster soldier( mon_zombie_soldier_no_weakpoints );
    monster smoker( mon_zombie_smoker_no_weakpoints );
    monster survivor( mon_zombie_survivor_no_weakpoints );

    item clumsy_sword( itype_test_clumsy_sword );
    item normal_sword( itype_test_normal_sword );
    item good_sword( itype_test_balanced_sword );

    SECTION( "soldier zombie" ) {
        check_accuracy_dps( dummy, soldier, clumsy_sword, normal_sword, good_sword );
    }

    SECTION( "smoker zombie" ) {
        check_accuracy_dps( dummy, smoker, clumsy_sword, normal_sword, good_sword );
    }

    SECTION( "survivor zombie" ) {
        check_accuracy_dps( dummy, survivor, clumsy_sword, normal_sword, good_sword );
    }
}

static void make_experienced_tester( avatar &test_guy )
{
    clear_character( test_guy );
    test_guy.set_str_base( 10 );
    test_guy.set_dex_base( 10 );
    test_guy.set_int_base( 10 );
    test_guy.set_per_base( 10 );
    test_guy.set_str_bonus( 0 );
    test_guy.set_dex_bonus( 0 );
    test_guy.set_int_bonus( 0 );
    test_guy.set_per_bonus( 0 );
    test_guy.reset_bonuses();
    test_guy.set_speed_base( 100 );
    test_guy.set_speed_bonus( 0 );
    test_guy.set_body();
    test_guy.set_all_parts_hp_to_max();

    test_guy.set_skill_level( skill_bashing, 4 );
    test_guy.set_skill_level( skill_cutting, 4 );
    test_guy.set_skill_level( skill_stabbing, 4 );
    test_guy.set_skill_level( skill_unarmed, 4 );
    test_guy.set_skill_level( skill_melee, 4 );

    REQUIRE( test_guy.get_str() == 10 );
    REQUIRE( test_guy.get_dex() == 10 );
    REQUIRE( test_guy.get_per() == 10 );
    REQUIRE( static_cast<int>( test_guy.get_skill_level( skill_bashing ) ) == 4 );
    REQUIRE( static_cast<int>( test_guy.get_skill_level( skill_cutting ) ) == 4 );
    REQUIRE( static_cast<int>( test_guy.get_skill_level( skill_stabbing ) ) == 4 );
    REQUIRE( static_cast<int>( test_guy.get_skill_level( skill_unarmed ) ) == 4 );
    REQUIRE( static_cast<int>( test_guy.get_skill_level( skill_melee ) ) == 4 );
}

/*
 * A super tedious set of test cases to make sure that weapon values do not drift too far out
 * of range without anyone noticing them and adjusting them.
 * The weapons that *must* be enumerated include anything with a DPS over 25,
 * essentially candidates for pushing into the top tier of weapons.
 * Additionally we want to test a bunch of misc makeshift items to get coverage of
 * shifts in the lwer tiers of weapons.
 * Used expected_dps(), which should make actual dps because of the calculations above.
 */
TEST_CASE( "cutting_critical_bonus_respects_armor_and_stat_boundaries", "[melee][dps]" )
{
    avatar &attacker = get_avatar();
    make_experienced_tester( attacker );
    const item weapon( itype_katana );
    const float raw_damage = ccb::domains::items::damage_melee( weapon,  damage_cut );
    REQUIRE( raw_damage > 0 );

    for( const std::pair<int, int> &stats : std::vector<std::pair<int, int>> {
    { 8, 8 }, { 8, 40 }, { 40, 8 }, { 10, 10 }, { 28, 28 }, { 40, 40 }
} ) {
        attacker.set_str_base( stats.first );
        attacker.set_dex_base( stats.second );
        CAPTURE( stats.first, stats.second );
        for( const bool critical : {
                 false, true
             } ) {
            const auto damage_at_armor = [&]( const float armor ) {
                damage_instance damage;
                ccb::domains::character::roll_damage( attacker,  damage_cut, critical, damage, true, weapon,
                                      attack_vector_id::NULL_ID(), sub_bodypart_str_id::NULL_ID(), 1.0f, armor );
                return damage.type_damage( damage_cut );
            };
            const float threshold = raw_damage / 2.5f;
            const float unboosted = damage_at_armor( threshold + 1.0f );
            const float boosted = damage_at_armor( threshold );
            REQUIRE( unboosted > 0 );
            CAPTURE( critical );
            CHECK( damage_at_armor( 0 ) == Approx( boosted ) );
            if( !critical || stats.first <= 8 || stats.second <= 8 ) {
                CHECK( boosted == Approx( unboosted ) );
            } else if( stats.first + stats.second >= 56 ) {
                CHECK( boosted == Approx( unboosted * 1.5f ) );
            } else {
                CHECK( boosted > unboosted );
                CHECK( boosted < unboosted * 1.5f );
            }
        }
    }
}

TEST_CASE( "expected_weapon_dps", "[expected][dps]" )
{
    avatar &test_guy = get_avatar();
    make_experienced_tester( test_guy );

    REQUIRE_FALSE( test_data::expected_dps.empty() );

    const auto calc_expected_dps = [&test_guy]( const itype_id & weapon_id ) {
        item weapon( weapon_id );
        return Approx( ccb::domains::character::melee_value( test_guy,  weapon ) ).margin( 0.5 );
    };

    std::unordered_set<itype_id> tested;
    for( std::pair<const itype_id, double> &weap : test_data::expected_dps ) {
        if( weap.first->src.empty() || weap.first->src.back().second.str() != "ccb" ) {
            continue;
        }
        tested.emplace( weap.first );
        INFO( string_format( "%s's dps changed, if it's intended replace the value in the respective file in data/mods/TEST_DATA/expected_dps_data.",
                             weap.first.str() ) );
        CHECK( calc_expected_dps( weap.first ) == weap.second );
    }

    for( const itype *it : item_controller->all() ) {
        if( it->src.empty() || it->src.back().second.str() != "ccb" ) {
            continue;
        }
        if( it->has_flag( flag_PSEUDO ) ) {
            continue;
        }
        if( !item( it ).is_melee() ) {
            continue;
        }
        if( tested.find( it->get_id() ) != tested.end() ) {
            continue;
        }
        INFO( string_format( "'%s' is a weapon, but is not included in DPS tests.  Please place it in the appropriate file in data/mods/TEST_DATA/expected_dps_data.",
                             it->get_id().str() ) );
        CHECK( calc_expected_dps( it->get_id() ) <= 25.0 );
    }
}
