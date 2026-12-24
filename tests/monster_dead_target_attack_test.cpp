#include <string>

#include "cata_catch.h"
#include "domains/character/bodypart.h"
#include "domains/character/character.h"
#include "domains/character/effect.h"
#include "domains/creatures/mattack_common.h"
#include "domains/creatures/monster.h"
#include "domains/creatures/mtype.h"
#include "domains/map/map.h"
#include "domains/map/map_helpers.h"
#include "domains/map/point.h"
#include "domains/systems/calendar.h"
#include "domains/systems/coordinates.h"
#include "domains/systems/debug.h"
#include "domains/systems/type_id.h"
#include "legacy_frontends/legacy_world_globals.h"
#include "map_helpers_tests.h"
#include "player_helpers.h"

static const bodypart_id bodypart_head( "head" );
static const efftype_id effect_grabbed( "grabbed" );
static const efftype_id effect_grabbing( "grabbing" );
static constexpr tripoint_bub_ms test_attacker_pos{ 65, 65, 0 };

TEST_CASE( "monster_skips_dead_target_and_dead_attacker_for_lua_attacks",
           "[monster][attack][lua][mattack][dead]" )
{
    clear_avatar();
    clear_map();
    clear_creatures();
    map &here = get_map();
    Character &you = get_player_character();
    you.setpos( here, test_attacker_pos + tripoint::east );

    monster &brute = spawn_test_monster( "mon_zombie_brute_shocker", test_attacker_pos );
    REQUIRE( brute.type->special_attacks.count( "bite_humanoid" ) == 1 );
    const mattack_actor &bite = *brute.type->special_attacks.at( "bite_humanoid" );
    brute.set_dest( you.pos_abs() );
    brute.set_moves( 100 );
    brute.add_effect( effect_grabbing, 1_days );
    you.add_effect( effect_grabbed, 1_days );

    SECTION( "dead_target_is_not_targeted_or_evaluated_by_lua" ) {
        you.set_part_hp_cur( bodypart_head, 0 );
        REQUIRE( you.is_dead_state() );

        CHECK( brute.attack_target() == nullptr );
        bool attack_result = true;
        const std::string diagnostics = capture_debugmsg_during( [&]() {
            attack_result = bite.call( brute );
        } );
        CHECK_FALSE( attack_result );
        CHECK( diagnostics.empty() );
    }

    SECTION( "dead_attacker_does_not_evaluate_lua_attack" ) {
        brute.set_hp( 0 );
        REQUIRE( brute.is_dead_state() );

        bool attack_result = true;
        const std::string diagnostics = capture_debugmsg_during( [&]() {
            attack_result = bite.call( brute );
        } );
        CHECK_FALSE( attack_result );
        CHECK( diagnostics.empty() );
    }
}
