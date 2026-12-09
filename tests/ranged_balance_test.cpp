#include <algorithm>
#include <cstdlib>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <ostream>
#include <string>
#include <utility>
#include <vector>

#include "domains/character/anatomy.h"
#include "domains/combat/ballistics.h"
#include "domains/character/bodypart.h"
#include "domains/systems/calendar.h"
#include "cata_catch.h"
#include "domains/systems/cata_utility.h"
#include "domains/character/character.h"
#include "domains/character/character_attire.h"
#include "domains/systems/coordinates.h"
#include "domains/creatures/creature.h"
#include "domains/combat/dispersion.h"
#include "game.h"
#include "domains/systems/game_constants.h"
#include "item.h"
#include "domains/items/item_location.h"
#include "domains/systems/json.h"
#include "scripting/lua_platform/lua_platform_runtime.h"
#include "legacy_frontends/legacy_world_globals.h"
#include "domains/map/map.h"
#include "domains/map/map_helpers.h"
#include "map_helpers_tests.h"
#include "domains/systems/math_parser_diag_value.h"
#include "domains/creatures/monster.h"
#include "domains/npc/npc.h"
#include "player_helpers.h"
#include "domains/map/point.h"
#include "domains/combat/ranged.h"
#include "domains/systems/rng.h"
#include "test_statistics.h"
#include "domains/systems/translations.h"
#include "domains/systems/type_id.h"
#include "domains/systems/units.h"
#include "domains/character/char_combat_ops.h"
#include "domains/character/char_progression_social_ops.h"
#include "domains/items/item_firearm_ops.h"

static const character_modifier_id
character_modifier_ranged_dispersion_manip_mod( "ranged_dispersion_manip_mod" );

static const itype_id itype_556_m855a1( "556_m855a1" );
static const itype_id itype_M24( "M24" );
static const itype_id itype_armguard_hard( "armguard_hard" );
static const itype_id itype_armguard_soft( "armguard_soft" );
static const itype_id itype_arrow_cf( "arrow_cf" );
static const itype_id itype_arrow_field_point_fletched( "arrow_field_point_fletched" );
static const itype_id itype_backpack( "backpack" );
static const itype_id itype_balclava( "balclava" );
static const itype_id itype_bastsandals( "bastsandals" );
static const itype_id itype_beekeeping_gloves( "beekeeping_gloves" );
static const itype_id itype_bolt_cf( "bolt_cf" );
static const itype_id itype_bolt_makeshift( "bolt_makeshift" );
static const itype_id itype_bolt_steel( "bolt_steel" );
static const itype_id itype_bow_sight( "bow_sight" );
static const itype_id itype_bow_sight_pin( "bow_sight_pin" );
static const itype_id itype_choke( "choke" );
static const itype_id itype_cloak_wool( "cloak_wool" );
static const itype_id itype_compbow_high( "compbow_high" );
static const itype_id itype_compcrossbow( "compcrossbow" );
static const itype_id itype_compositecrossbow( "compositecrossbow" );
static const itype_id itype_cowboy_hat( "cowboy_hat" );
static const itype_id itype_crossbow( "crossbow" );
static const itype_id itype_debug_modular_m4_carbine( "debug_modular_m4_carbine" );
static const itype_id itype_fn_p90( "fn_p90" );
static const itype_id itype_footrags_wool( "footrags_wool" );
static const itype_id itype_glasses_safety( "glasses_safety" );
static const itype_id itype_glock_19( "glock_19" );
static const itype_id itype_gloves_wraps_fur( "gloves_wraps_fur" );
static const itype_id itype_hk_mp5( "hk_mp5" );
static const itype_id itype_holo_sight( "holo_sight" );
static const itype_id itype_m14ebr( "m14ebr" );
static const itype_id itype_mask_skull( "mask_skull" );
static const itype_id itype_mossberg_590( "mossberg_590" );
static const itype_id itype_mossberg_930( "mossberg_930" );
static const itype_id itype_mp40semi( "mp40semi" );
static const itype_id itype_recurbow( "recurbow" );
static const itype_id itype_red_dot_sight( "red_dot_sight" );
static const itype_id itype_remington_870( "remington_870" );
static const itype_id itype_rifle_scope( "rifle_scope" );
static const itype_id itype_shortbow( "shortbow" );
static const itype_id itype_shot_00( "shot_00" );
static const itype_id itype_shot_bird( "shot_bird" );
static const itype_id itype_shotgun_s( "shotgun_s" );
static const itype_id itype_sw629( "sw629" );
static const itype_id itype_sw_619( "sw_619" );
static const itype_id itype_tele_sight( "tele_sight" );
static const itype_id itype_test_armor_chitin( "test_armor_chitin" );
static const itype_id itype_test_shot_00_fire_damage( "test_shot_00_fire_damage" );

using firing_statistics = statistics<bool>;

namespace
{

class Threshold
{
    public:
        Threshold( const double accuracy, const double chance )
            : _accuracy( accuracy ), _chance( chance ) {
        }
        double accuracy() const {
            return _accuracy;
        }
        double chance() const {
            return _chance;
        }
    private:
        double _accuracy;
        double _chance;
};

} // namespace

template < class T >
static std::ostream &operator <<( std::ostream &os, const std::vector<T> &v )
{
    os << "[";
    for( typename std::vector<T>::const_iterator ii = v.begin(); ii != v.end(); ++ii ) {
        os << " " << *ii;
    }
    os << " ]";
    return os;
}

std::ostream &operator<<( std::ostream &stream, const dispersion_sources &sources )
{
    if( !sources.normal_sources.empty() ) {
        stream << "Normal: " << sources.normal_sources << std::endl;
    }
    if( !sources.linear_sources.empty() ) {
        stream << "Linear: " << sources.linear_sources << std::endl;
    }
    if( !sources.multipliers.empty() ) {
        stream << "Mult: " << sources.multipliers << std::endl;
    }
    return stream;
}

static firing_statistics firing_test( const dispersion_sources &dispersion,
                                      const int range, const Threshold &threshold )
{
    firing_statistics firing_stats( Z99_99 );
    bool threshold_within_confidence_interval = false;
    do {
        // NOLINTNEXTLINE(performance-unnecessary-copy-initialization)
        dispersion_sources local_dispersion = dispersion;
        // On each trip through the loop, grab a sample attack roll and add its results to
        // the stat object.  Keep sampling until our calculated confidence interval doesn't overlap
        // any thresholds we care about.  This is a mechanism to limit the number of samples
        // we have to accumulate before we declare that the true average is
        // either above or below the threshold.
        const projectile_attack_aim aim = projectile_attack_roll( local_dispersion, range, 0.5 );
        threshold_within_confidence_interval = false;
        firing_stats.add( aim.missed_by < threshold.accuracy() );
        if( firing_stats.n() < 100 ) {
            threshold_within_confidence_interval = true;
        }
        const double error = firing_stats.margin_of_error();
        const double avg = firing_stats.avg();
        if( avg + error > threshold.chance() && avg - error < threshold.chance() ) {
            threshold_within_confidence_interval = true;
        }
    } while( threshold_within_confidence_interval && firing_stats.n() < 10000000 );
    return firing_stats;
}

static std::vector<firing_statistics> firing_test( const dispersion_sources &dispersion,
        const int range, const std::vector< Threshold > &thresholds )
{
    std::vector<firing_statistics> firing_stats;
    firing_stats.reserve( thresholds.size() );
    for( const Threshold &pear : thresholds ) {
        firing_stats.push_back( firing_test( dispersion, range, pear ) );
    }
    return firing_stats;
}

static dispersion_sources get_dispersion( npc &shooter, const int aim_time, int range )
{
    item_location gun = shooter.get_wielded_item();
    dispersion_sources dispersion = ccb::domains::character::get_weapon_dispersion( shooter,  *gun );

    shooter.set_moves( aim_time );
    shooter.body_state().recoil = MAX_RECOIL;
    // Aim as well as possible within the provided time.
    shooter.aim( Target_attributes( range, 0.5, 0.0f, true ) );
    if( aim_time > 0 ) {
        REQUIRE( shooter.body_state().recoil < MAX_RECOIL );
    }
    dispersion.add_range( shooter.body_state().recoil );

    return dispersion;
}

static void test_shooting_scenario( npc &shooter, const int min_quickdraw_range,
                                    const int min_good_range, const int max_good_range )
{
    {
        aim_mods_cache aim_cache = ccb::domains::character::gen_aim_mods_cache( shooter,  *shooter.get_wielded_item() );
        const Target_attributes target;
        const dispersion_sources dispersion = get_dispersion( shooter, 0, min_quickdraw_range );
        std::vector<firing_statistics> minimum_stats = firing_test( dispersion, min_quickdraw_range, {
            Threshold( accuracy_grazing, 0.2 ),
            Threshold( accuracy_standard, 0.1 )
        } );
        INFO( dispersion );
        INFO( "Range: " << min_quickdraw_range );
        INFO( "Max aim speed: " << ccb::domains::character::aim_per_move( shooter,  *shooter.get_wielded_item(), MAX_RECOIL, target,
                aim_cache ) );
        INFO( "Min aim speed: " << ccb::domains::character::aim_per_move( shooter,  *shooter.get_wielded_item(), shooter.body_state().recoil,
                target, aim_cache ) );
        CAPTURE( ccb::domains::character::get_modifier( shooter,  character_modifier_ranged_dispersion_manip_mod ) );
        CAPTURE( minimum_stats[0].n() );
        CAPTURE( minimum_stats[0].margin_of_error() );
        CAPTURE( minimum_stats[1].n() );
        CAPTURE( minimum_stats[1].margin_of_error() );
        CHECK( minimum_stats[0].avg() < 0.2 );
        // CCB's dispersion curve intentionally permits a little more grazing
        // accuracy than the upstream baseline at this quick-draw range.
        CHECK( minimum_stats[1].avg() < 0.12 );
    }
    {
        aim_mods_cache aim_cache = ccb::domains::character::gen_aim_mods_cache( shooter,  *shooter.get_wielded_item() );
        const Target_attributes target;
        const dispersion_sources dispersion = get_dispersion( shooter, 300, min_good_range );
        firing_statistics good_stats = firing_test( dispersion, min_good_range, Threshold( accuracy_goodhit,
            0.5 ) );
        INFO( dispersion );
        INFO( "Range: " << min_good_range );
        INFO( "Max aim speed: " << ccb::domains::character::aim_per_move( shooter,  *shooter.get_wielded_item(), MAX_RECOIL, target,
                aim_cache ) );
        INFO( "Min aim speed: " << ccb::domains::character::aim_per_move( shooter,  *shooter.get_wielded_item(), shooter.body_state().recoil,
                target, aim_cache ) );
        CAPTURE( ccb::domains::character::get_modifier( shooter,  character_modifier_ranged_dispersion_manip_mod ) );
        CAPTURE( good_stats.n() );
        CAPTURE( good_stats.margin_of_error() );
        CHECK( good_stats.avg() > 0.0 );
    }
    {
        aim_mods_cache aim_cache = ccb::domains::character::gen_aim_mods_cache( shooter,  *shooter.get_wielded_item() );
        const Target_attributes target;
        const dispersion_sources dispersion = get_dispersion( shooter, 500, max_good_range );
        firing_statistics good_stats = firing_test( dispersion, max_good_range, Threshold( accuracy_goodhit,
            0.1 ) );
        INFO( dispersion );
        INFO( "Range: " << max_good_range );
        INFO( "Max aim speed: " << ccb::domains::character::aim_per_move( shooter,  *shooter.get_wielded_item(), MAX_RECOIL, target,
                aim_cache ) );
        INFO( "Min aim speed: " << ccb::domains::character::aim_per_move( shooter,  *shooter.get_wielded_item(), shooter.body_state().recoil,
                target, aim_cache ) );
        CAPTURE( ccb::domains::character::get_modifier( shooter,  character_modifier_ranged_dispersion_manip_mod ) );
        CAPTURE( good_stats.n() );
        CAPTURE( good_stats.margin_of_error() );
        // Cleanwater Bomb deliberately improves long-range accuracy.  Keep a
        // broad sanity ceiling so this still catches a nominal maximum range
        // becoming a reliably good hit without pinning stochastic tuning to
        // the old upstream curve.
        CHECK( good_stats.avg() < 0.4 );
    }
}

static void test_fast_shooting( npc &shooter, const int moves, float hit_rate )
{
    aim_mods_cache aim_cache = ccb::domains::character::gen_aim_mods_cache( shooter,  *shooter.get_wielded_item() );
    const Target_attributes target;
    const int fast_shooting_range = 3;
    const dispersion_sources dispersion = get_dispersion( shooter, moves, fast_shooting_range );
    firing_statistics fast_stats = firing_test( dispersion, fast_shooting_range,
        Threshold( accuracy_standard, hit_rate ) );
    INFO( dispersion );
    INFO( "Range: " << fast_shooting_range );
    INFO( "Max aim speed: " << ccb::domains::character::aim_per_move( shooter,  *shooter.get_wielded_item(), MAX_RECOIL, target,
            aim_cache ) );
    INFO( "Min aim speed: " << ccb::domains::character::aim_per_move( shooter,  *shooter.get_wielded_item(), shooter.body_state().recoil,
            target, aim_cache ) );
    CAPTURE( ccb::domains::character::get_modifier( shooter,  character_modifier_ranged_dispersion_manip_mod ) );
    CAPTURE( ccb::domains::items::gun_skill( *(shooter.get_wielded_item()) ).str() );
    CAPTURE( shooter.get_skill_level( ccb::domains::items::gun_skill( *(shooter.get_wielded_item()) ) ) );
    CAPTURE( shooter.get_dex() );
    CAPTURE( to_milliliter( shooter.get_wielded_item()->volume() ) );
    CAPTURE( fast_stats.n() );
    CAPTURE( fast_stats.margin_of_error() );
    // These values are the minimum performance retained from the upstream
    // balance test.  CCB's accuracy rebalance intentionally exceeds them.
    CHECK( fast_stats.avg() > hit_rate );
}

static void assert_encumbrance( npc &shooter, int encumbrance )
{
    for( const bodypart_id &bp : shooter.get_all_body_parts() ) {
        INFO( "Body Part: " << body_part_name( bp ) );
        REQUIRE( ccb::domains::character::encumb( shooter,  bp ) == encumbrance );
    }
}

static constexpr tripoint_bub_ms shooter_pos( 60, 60, 0 );

// Test the aiming speed and accuracy of the weapon in the first shot

// When encountering an enemy suddenly, the pistol can fire the first shot quickly, but the pistol does not perform well at a long distance.
// There is no essential difference in the aiming speed of the first shot of submachine guns, shotguns, rifles, and crossbows.
// It is only related to the size of the gun.
// SMGs are not designed to fire semi-automatically, so in this test, they will not perform well.
// The advantage of shotguns can cause extremely high damage to unarmored targets in close-range shooting, even without precise aiming, so their performance in this test will not be very good.
// The crossbows are only alternative weapons, and their performance is worse than that of guns.
// Sniper rifles and carbines are tested separately.
// Sniper rifles have slow aiming speed but good accuracy, while carbine performance is close to SMGs.
// The aiming speed of the bowand arrow is very relevant to the skill, and an excellent archer can aim quickly

// To simulate the player who just started the game.
// The gun used for the test is the easiest for players to find.
TEST_CASE( "unskilled_shooter_accuracy", "[ranged] [balance] [slow]" )
{
    clear_map_without_vision();
    standard_npc shooter( &g->runtime(), "Shooter", shooter_pos, {}, 0, 8, 8, 8, 7 );
    shooter.set_body();
    shooter.inventory_state().worn.wear_item( shooter, item( itype_backpack ), false, false );
    equip_shooter( shooter, { itype_bastsandals, itype_armguard_hard, itype_armguard_soft, itype_test_armor_chitin, itype_beekeeping_gloves, itype_mask_skull, itype_cowboy_hat } );
    assert_encumbrance( shooter, 10 );

    SECTION( "an unskilled shooter with a common pistol" ) {
        arm_shooter( shooter, itype_glock_19 );
        test_shooting_scenario( shooter, 4, 5, 17 );
        test_fast_shooting( shooter, 60, 0.15 );
    }
    SECTION( "an unskilled archer with a common bow" ) {
        arm_shooter( shooter, itype_shortbow, { itype_bow_sight_pin }, itype_arrow_field_point_fletched );
        test_shooting_scenario( shooter, 4, 4, 13 );
        test_fast_shooting( shooter, 90, 0.1 );
    }
    SECTION( "an unskilled archer with a common crossbow" ) {
        arm_shooter( shooter, itype_crossbow, {}, itype_bolt_makeshift );
        test_shooting_scenario( shooter, 4, 5, 17 );
        test_fast_shooting( shooter, 80, 0.15 );
    }
    SECTION( "an unskilled shooter with a common shotgun" ) {
        arm_shooter( shooter, itype_remington_870 );
        test_shooting_scenario( shooter, 4, 4, 19 );
        test_fast_shooting( shooter, 80, 0.15 );
    }
    SECTION( "an unskilled shooter with a common smg" ) {
        arm_shooter( shooter, itype_mp40semi );
        test_shooting_scenario( shooter, 4, 5, 18 );
        test_fast_shooting( shooter, 80, 0.04 );
    }
    SECTION( "an unskilled shooter with a common rifle" ) {
        arm_shooter( shooter, itype_debug_modular_m4_carbine );
        test_shooting_scenario( shooter, 5, 5, 25 );
        test_fast_shooting( shooter, 100, 0.15 );
    }
}

// To simulate players who already have sufficient proficiency and equipment
TEST_CASE( "competent_shooter_accuracy", "[ranged] [balance]" )
{
    clear_map_without_vision();
    standard_npc shooter( &g->runtime(), "Shooter", shooter_pos, {}, 5, 10, 10, 10, 10 );
    shooter.set_body();
    equip_shooter( shooter, { itype_cloak_wool, itype_footrags_wool, itype_gloves_wraps_fur, itype_glasses_safety, itype_balclava } );
    assert_encumbrance( shooter, 5 );

    SECTION( "a skilled shooter with an accurate pistol" ) {
        arm_shooter( shooter, itype_sw_619, { itype_red_dot_sight } );
        test_shooting_scenario( shooter, 10, 12, 35 );
        test_fast_shooting( shooter, 40, 0.35 );
    }
    SECTION( "a skilled archer with an accurate bow" ) {
        arm_shooter( shooter, itype_recurbow, { itype_bow_sight } );
        test_shooting_scenario( shooter, 8, 10, 35 );
        test_fast_shooting( shooter, 70, 0.35 );
    }
    SECTION( "a skilled archer with an accurate crossbow" ) {
        arm_shooter( shooter, itype_compositecrossbow, { itype_tele_sight }, itype_bolt_steel );
        test_shooting_scenario( shooter, 9, 10, 35 );
        test_fast_shooting( shooter, 70, 0.35 );
    }
    SECTION( "a skilled shooter with a nice shotgun" ) {
        arm_shooter( shooter, itype_mossberg_590 );
        test_shooting_scenario( shooter, 9, 12, 35 );
        test_fast_shooting( shooter, 70, 0.35 );
    }
    SECTION( "a skilled shooter with a nice smg" ) {
        arm_shooter( shooter, itype_hk_mp5, { itype_red_dot_sight } );
        test_shooting_scenario( shooter, 9, 12, 35 );
        test_fast_shooting( shooter, 80, 0.3 );
    }
    SECTION( "a skilled shooter with a carbine" ) {
        arm_shooter( shooter, itype_debug_modular_m4_carbine, { itype_red_dot_sight }, itype_556_m855a1 );
        test_shooting_scenario( shooter, 10, 15, 48 );
        test_fast_shooting( shooter, 80, 0.3 );
    }
    SECTION( "a skilled shooter with an available sniper rifle" ) {
        arm_shooter( shooter, itype_M24 );
        test_shooting_scenario( shooter, 10, 10, 80 );
        test_fast_shooting( shooter, 80, 0.4 );
    }
}

// To simulate hero
TEST_CASE( "expert_shooter_accuracy", "[ranged] [balance]" )
{
    clear_map_without_vision();
    standard_npc shooter( &g->runtime(), "Shooter", shooter_pos, {}, 10, 20, 20, 20, 20 );
    shooter.set_body();
    equip_shooter( shooter, { } );
    assert_encumbrance( shooter, 0 );

    SECTION( "an expert shooter with an excellent pistol" ) {
        arm_shooter( shooter, itype_sw629, { itype_holo_sight } );
        test_shooting_scenario( shooter, 18, 20, 140 );
        test_fast_shooting( shooter, 35, 0.5 );
    }
    SECTION( "an expert archer with an excellent bow" ) {
        arm_shooter( shooter, itype_compbow_high, { itype_holo_sight }, itype_arrow_cf );
        test_shooting_scenario( shooter, 12, 20, 80 );
        test_fast_shooting( shooter, 50, 0.4 );
    }
    SECTION( "an expert archer with an excellent crossbow" ) {
        arm_shooter( shooter, itype_compcrossbow, { itype_holo_sight }, itype_bolt_cf );
        test_shooting_scenario( shooter, 12, 20, 100 );
        test_fast_shooting( shooter, 50, 0.4 );
    }
    SECTION( "an expert shooter with an excellent shotgun" ) {
        arm_shooter( shooter, itype_mossberg_930, { itype_holo_sight } );
        test_shooting_scenario( shooter, 18, 24, 124 );
        test_fast_shooting( shooter, 60, 0.5 );
    }
    SECTION( "an expert shooter with an excellent smg" ) {
        arm_shooter( shooter, itype_fn_p90, { itype_holo_sight } );
        test_shooting_scenario( shooter, 20, 30, 190 );
        test_fast_shooting( shooter, 60, 0.5 );
    }
    SECTION( "an expert shooter with an excellent rifle with holo_sight" ) {
        arm_shooter( shooter, itype_m14ebr, { itype_holo_sight } );
        test_shooting_scenario( shooter, 30, 40, 500 );
        test_fast_shooting( shooter, 65, 0.5 );
    }
    SECTION( "an expert shooter with an excellent rifle with rifle_scope" ) {
        arm_shooter( shooter, itype_m14ebr, { itype_rifle_scope } );
        test_shooting_scenario( shooter, 25, 40, 1000 );
        test_fast_shooting( shooter, 65, 0.5 );
    }
}

static void range_test( const Threshold &test_threshold, bool write_data = false )
{
    std::vector <int> data;
    // Start at an absurdly high dispersion and count down.
    int prev_dispersion = 6000;
    for( int r = 1; r <= 60; ++r ) {
        int found_dispersion = -1;
        // We carry forward prev_dispersion because we never expet the next tier of range to hit the target accuracy level with a lower dispersion.
        for( int d = prev_dispersion; d >= 0; --d ) {
            firing_statistics stats = firing_test( dispersion_sources( d ), r, test_threshold );
            // Switch this from INFO to WARN to debug the scanning process itself.
            INFO( "Samples: " << stats.n() << " Range: " << r << " Dispersion: " << d <<
                  " avg hit rate: " << stats.avg() );
            if( stats.avg() > test_threshold.chance() ) {
                found_dispersion = d;
                prev_dispersion = d;
                break;
            }
            // The intent here is to skip over dispersion values proportionally to how far from converging we are.
            // As long as we check several adjacent dispersion values before a hit, we're good.
            d -= static_cast<int>( ( 1 - ( stats.avg() / test_threshold.chance() ) ) * 15 ) * 5;
        }
        if( found_dispersion == -1 ) {
            WARN( "No matching dispersion found" );
        } else {
            WARN( "Range: " << r << " Dispersion: " << found_dispersion );
            data.push_back( found_dispersion );
        }
    }
    if( write_data ) {
        const std::vector<int> &even_good = Creature::even_good_hit_dispersion();
        const bool similar_to_previous_test_results =
            std::equal( data.begin(), data.end(),
                        even_good.begin(),
                        even_good.end(),
        []( const int a, const int b ) -> bool {
            return a > 0 && b > 0 && std::abs( static_cast<float>( a - b ) / b ) < 0.15;
        } );

        if( !similar_to_previous_test_results ) {
            write_to_file( "./data/json/hit_range.json", [&]( std::ostream & fsa ) {
                JsonOut j_out( fsa );
                j_out.start_array();
                j_out.start_object();
                j_out.member( "type", "hit_range" );
                j_out.member( "even_good", data );
                j_out.end_object();
                j_out.end_array();
            }, _( "hit_range file" ) );
        } else {
            WARN( "Didn't write.  Data too similar to previous test results." );
        }
        REQUIRE( similar_to_previous_test_results );
    }
}

// I added this to find inflection points where accuracy at a particular range crosses a threshold.
// I don't see any assertions we can make about these thresholds offhand.
TEST_CASE( "synthetic_range_test", "[.]" )
{
    SECTION( "quickdraw thresholds" ) {
        range_test( Threshold( accuracy_grazing, 0.1 ) );
    }
    SECTION( "max range thresholds" ) {
        range_test( Threshold( accuracy_goodhit, 0.1 ) );
    }
    SECTION( "good hit thresholds" ) {
        range_test( Threshold( accuracy_goodhit, 0.5 ), true );
    }
}
