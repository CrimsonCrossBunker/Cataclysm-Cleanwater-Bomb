#include <functional>
#include <memory>
#include <string>
#include <vector>

#include "cata_catch.h"
#include "domains/character/character_attire.h"
#include "domains/map/map.h"
#include "domains/map/map_helpers.h"
#include "domains/creatures/monster.h"
#include "domains/npc/npc.h"
#include "domains/map/point.h"
#include "domains/systems/coordinates.h"
#include "domains/systems/type_id.h"
#include "legacy_frontends/legacy_world_globals.h"
#include "map_helpers_tests.h"
#include "player_helpers.h"
#include "scripting/lua_platform/lua_platform_runtime.h"
#include "test_statistics.h"

static const itype_id itype_choke( "choke" );
static const itype_id itype_shot_00( "shot_00" );
static const itype_id itype_shot_bird( "shot_bird" );
static const itype_id itype_shotgun_s( "shotgun_s" );
static const itype_id itype_test_shot_00_fire_damage( "test_shot_00_fire_damage" );

static void shoot_monster( const itype_id &gun_type, const std::vector<itype_id> &mods,
                           const itype_id &ammo_type, int range,
                           int expected_damage, const std::string &monster_type,
                           const std::function<bool ( const standard_npc &, const monster & )> &other_checks = nullptr )
{
    map &here = get_map();
    clear_map_without_vision();
    statistics<int> damage;
    constexpr tripoint_bub_ms shooter_pos{ 60, 60, 0 };
    const tripoint_bub_ms monster_pos = shooter_pos + ( point::east * range );
    std::unique_ptr<standard_npc> shooter = std::make_unique<standard_npc>( &g->runtime(), "Shooter",
        shooter_pos,
        std::vector<itype_id>(), 5, 10, 10, 10, 10 );
    int other_check_success = 0;
    do {
        shooter->set_body();
        arm_shooter( *shooter, gun_type, mods, ammo_type );
        shooter->body_state().recoil = 0;
        monster &mon = spawn_test_monster( monster_type, monster_pos, false );
        const int prev_HP = mon.get_hp();
        shooter->fire_gun( here, monster_pos, 1, *shooter->get_wielded_item() );
        damage.add( prev_HP - mon.get_hp() );
        if( other_checks ) {
            other_check_success += other_checks( *shooter, mon );
        }
        if( damage.margin_of_error() < 0.05 && damage.n() > 500 ) {
            break;
        }
        mon.die( &here, nullptr );
    } while( damage.n() < 1000 ); // In fact, stable results can only be obtained when n reaches 10000
    const double avg = damage.avg();
    CAPTURE( damage.n() );
    CAPTURE( gun_type );
    CAPTURE( mods );
    CAPTURE( ammo_type );
    CAPTURE( range );
    CAPTURE( monster_type );
    CAPTURE( avg );
    CHECK( avg == Approx( expected_damage ).margin( 10 ) );
    if( other_checks ) {
        CHECK( other_check_success == Approx( damage.n() ).margin( 10 ) );
    }
}

TEST_CASE( "shot_features", "[gun]" "[slow]" )
{
    clear_map_without_vision();
    // BIRDSHOT
    // Unarmored target
    // Minor damage at range.
    // More serious damage at close range.
    shoot_monster( itype_shotgun_s, {}, itype_shot_bird, 5, 20, "mon_test_shotgun_0_bullet" );
    // Grevious damage at point blank.
    shoot_monster( itype_shotgun_s, {}, itype_shot_bird, 1, 73, "mon_test_shotgun_0_bullet" );

    // Triviallly armored target (armor_bullet: 1)
    // Can rarely if ever inflict damage at range.
    // shoot_monster( itype_shot_bird, 10, 0, 5, "mon_zombie_tough" );
    // Can barely hurt at close range.
    // Can seriously injure trivially armored enemy at point blank,
    shoot_monster( itype_shotgun_s, {}, itype_shot_bird, 1, 72, "mon_test_shotgun_1_bullet" );

    // Armored target (armor_bullet: 5)
    // Can't hurt at range
    // Can't hurt at close range.
    // Serioualy injure at point blank.
    shoot_monster( itype_shotgun_s, {}, itype_shot_bird, 1, 65, "mon_test_shotgun_5_bullet" );
    // TODO: can't harm heavily armored enemies at point blank

    // Heavily Armored target (armor_bullet: 30)
    // Can't hurt at range,
    shoot_monster( itype_shotgun_s, {}, itype_shot_bird, 12, 0, "mon_test_shotgun_30_bullet" );
    // Can't hurt at close range.
    shoot_monster( itype_shotgun_s, {}, itype_shot_bird, 5, 0, "mon_test_shotgun_30_bullet" );
    // Barely injure at point blank.
    shoot_monster( itype_shotgun_s, {}, itype_shot_bird, 1, 30, "mon_test_shotgun_30_bullet" );
    // TODO: can't harm heavily armored enemies even at point blank.

    // BUCKSHOT
    // Unarmored target
    shoot_monster( itype_shotgun_s, {}, itype_shot_00, 18, 88, "mon_test_shotgun_0_bullet" );
    // Heavy damage at range.
    shoot_monster( itype_shotgun_s, {}, itype_shot_00, 12, 126, "mon_test_shotgun_0_bullet" );
    // More damage at close range.
    shoot_monster( itype_shotgun_s, {}, itype_shot_00, 5, 171, "mon_test_shotgun_0_bullet" );
    // Extreme damage at point blank range.
    shoot_monster( itype_shotgun_s, {}, itype_shot_00, 1, 86, "mon_test_shotgun_0_bullet" );

    // Lightly armored target (armor_bullet: 5)
    // Outcomes for lightly armored enemies are very similar.
    shoot_monster( itype_shotgun_s, {}, itype_shot_00, 18, 57, "mon_test_shotgun_5_bullet" );
    shoot_monster( itype_shotgun_s, {}, itype_shot_00, 12, 77, "mon_test_shotgun_5_bullet" );
    shoot_monster( itype_shotgun_s, {}, itype_shot_00, 5, 113, "mon_test_shotgun_5_bullet" );
    shoot_monster( itype_shotgun_s, {}, itype_shot_00, 1, 81, "mon_test_shotgun_5_bullet" );

    // Armored target (armor_bullet: 10)
    shoot_monster( itype_shotgun_s, {}, itype_shot_00, 18, 22, "mon_test_shotgun_10_bullet" );
    shoot_monster( itype_shotgun_s, {}, itype_shot_00, 12, 35, "mon_test_shotgun_10_bullet" );
    shoot_monster( itype_shotgun_s, {}, itype_shot_00, 5, 55, "mon_test_shotgun_10_bullet" );
    shoot_monster( itype_shotgun_s, {}, itype_shot_00, 1, 75, "mon_test_shotgun_10_bullet" );
}

TEST_CASE( "shot_features_with_choke", "[gun]" "[slow]" )
{
    clear_map_and_put_player_underground();
    // Unarmored target
    // This test result is difficult to converge
    // After more attempts, the average value is about 7
    // shoot_monster( itype_shotgun_s, { itype_choke }, itype_shot_bird, 18, 7, "mon_test_shotgun_0_bullet" );
    shoot_monster( itype_shotgun_s, { itype_choke }, itype_shot_bird, 12, 13,
                   "mon_test_shotgun_0_bullet" );
    shoot_monster( itype_shotgun_s, { itype_choke }, itype_shot_bird, 5, 20,
                   "mon_test_shotgun_0_bullet" );
    // All the results of tests at point blank are abonormal
    shoot_monster( itype_shotgun_s, { itype_choke }, itype_shot_bird, 1, 75,
                   "mon_test_shotgun_0_bullet" );

    // Triviallly armored target (armor_bullet: 1)
    shoot_monster( itype_shotgun_s, { itype_choke }, itype_shot_bird, 1, 74,
                   "mon_test_shotgun_1_bullet" );

    // Armored target (armor_bullet: 5)
    shoot_monster( itype_shotgun_s, { itype_choke }, itype_shot_bird, 1, 67,
                   "mon_test_shotgun_5_bullet" );

    // Unarmored target
    shoot_monster( itype_shotgun_s, { itype_choke }, itype_shot_00, 18, 125,
                   "mon_test_shotgun_0_bullet" );
    shoot_monster( itype_shotgun_s, { itype_choke }, itype_shot_00, 12, 158,
                   "mon_test_shotgun_0_bullet" );
    shoot_monster( itype_shotgun_s, { itype_choke }, itype_shot_00, 5, 182,
                   "mon_test_shotgun_0_bullet" );
    shoot_monster( itype_shotgun_s, { itype_choke }, itype_shot_00, 1, 87,
                   "mon_test_shotgun_0_bullet" );
    // Triviallly armored target (armor_bullet: 1)
    shoot_monster( itype_shotgun_s, { itype_choke }, itype_shot_00, 18, 117,
                   "mon_test_shotgun_1_bullet" );
    shoot_monster( itype_shotgun_s, { itype_choke }, itype_shot_00, 12, 148,
                   "mon_test_shotgun_1_bullet" );
    shoot_monster( itype_shotgun_s, { itype_choke }, itype_shot_00, 5, 170,
                   "mon_test_shotgun_1_bullet" );
    shoot_monster( itype_shotgun_s, { itype_choke }, itype_shot_00, 1, 87,
                   "mon_test_shotgun_1_bullet" );
    // Armored target (armor_bullet: 5)
    shoot_monster( itype_shotgun_s, { itype_choke }, itype_shot_00, 18, 76,
                   "mon_test_shotgun_5_bullet" );
    shoot_monster( itype_shotgun_s, { itype_choke }, itype_shot_00, 12, 105,
                   "mon_test_shotgun_5_bullet" );
    shoot_monster( itype_shotgun_s, { itype_choke }, itype_shot_00, 5, 121,
                   "mon_test_shotgun_5_bullet" );
    shoot_monster( itype_shotgun_s, { itype_choke }, itype_shot_00, 1, 80,
                   "mon_test_shotgun_5_bullet" );
    // Armored target (armor_bullet: 10)
    shoot_monster( itype_shotgun_s, { itype_choke }, itype_shot_00, 18, 30,
                   "mon_test_shotgun_10_bullet" );
    shoot_monster( itype_shotgun_s, { itype_choke }, itype_shot_00, 12, 44,
                   "mon_test_shotgun_10_bullet" );
    shoot_monster( itype_shotgun_s, { itype_choke }, itype_shot_00, 5, 55,
                   "mon_test_shotgun_10_bullet" );
    shoot_monster( itype_shotgun_s, { itype_choke }, itype_shot_00, 1, 73,
                   "mon_test_shotgun_10_bullet" );
}

TEST_CASE( "shot_custom_damage_type", "[gun]" "[slow]" )
{
    cata::lua_platform::runtime_world_ready( true );
    clear_map_without_vision();
    auto check_eocs = []( const standard_npc & src, const monster & tgt ) {
        return src.get_value( "general_dmg_type_test_test_fire" ) == "source" &&
               tgt.get_value( "general_dmg_type_test_test_fire" ) == "target";
    };
    // Check that ballistics damage processes weird damage types and on-hit EOCs
    // note: shotguns can miss one-shot critical hit rarely
    shoot_monster( itype_shotgun_s, {}, itype_test_shot_00_fire_damage, 1, 80,
                   "mon_test_zombie", check_eocs );
    shoot_monster( itype_shotgun_s, {}, itype_test_shot_00_fire_damage, 1, 80,
                   "mon_test_fire_resist", check_eocs );
    shoot_monster( itype_shotgun_s, {}, itype_test_shot_00_fire_damage, 1, 18,
                   "mon_test_fire_vresist", check_eocs );
    shoot_monster( itype_shotgun_s, {}, itype_test_shot_00_fire_damage, 1, 0,
                   "mon_test_fire_immune", check_eocs );
}
