#include "domains/character/addiction.h"

#include <algorithm>
#include <map>
#include <memory>

#include "cata_catch.h"
#include "domains/character/character.h"
#include "domains/systems/enums.h"
#include "item.h"
#include "domains/items/itype.h"
#include "legacy_frontends/legacy_world_globals.h"
#include "player_helpers.h"
#include "domains/systems/value_ptr.h"
#include "domains/character/char_health_ops.h"
#include "domains/character/char_progression_social_ops.h"

static const addiction_id addiction_alcohol( "alcohol" );
static const addiction_id addiction_amphetamine( "amphetamine" );
static const addiction_id addiction_caffeine( "caffeine" );
static const addiction_id addiction_cocaine( "cocaine" );
static const addiction_id addiction_crack( "crack" );
static const addiction_id addiction_diazepam( "diazepam" );
static const addiction_id addiction_marloss_b( "marloss_b" );
static const addiction_id addiction_marloss_r( "marloss_r" );
static const addiction_id addiction_marloss_y( "marloss_y" );
static const addiction_id addiction_mutagen( "mutagen" );
static const addiction_id addiction_nicotine( "nicotine" );
static const addiction_id addiction_opiate( "opiate" );
static const addiction_id addiction_test_nicotine( "test_nicotine" );

static const efftype_id effect_hallu( "hallu" );
static const efftype_id effect_shakes( "shakes" );

static const itype_id itype_test_whiskey_caffenated( "test_whiskey_caffenated" );

static const trait_id trait_MUT_JUNKIE( "MUT_JUNKIE" );

static constexpr int max_iters = 100000;

namespace
{
struct addict_effect_totals {
    int sleepiness = 0;
    int morale = 0;
    int stim = 0;
    int str_bonus = 0;
    int dex_bonus = 0;
    int per_bonus = 0;
    int int_bonus = 0;
    int health_mod = 0;
    int shakes = 0;
    int hallu = 0;
    int pkiller = 0;
    int pain = 0;
    int focus = 0;

    void after_update( Character &u ) {
        sleepiness += u.get_sleepiness();
        morale += u.get_morale_level();
        stim += u.get_stim();
        str_bonus += u.get_str();
        dex_bonus += u.get_dex();
        per_bonus += u.get_per();
        int_bonus += u.get_int();
        health_mod += u.get_daily_health();
        pkiller += u.get_painkiller();
        pain += u.get_pain();
        focus += u.get_focus();
        shakes += u.has_effect( effect_shakes ) ? 1 : 0;
        hallu += u.has_effect( effect_hallu ) ? 1 : 0;
    }
};
} // namespace

static void clear_addictions( Character &u )
{
    u.metabolism().addictions.clear();
    u.clear_effects();
    u.set_moves( u.get_speed() );
    u.set_daily_health( 0 );
    u.set_str_base( 8 );
    u.set_dex_base( 8 );
    u.set_int_base( 8 );
    u.set_per_base( 8 );
    u.set_str_bonus( 0 );
    u.set_dex_bonus( 0 );
    u.set_int_bonus( 0 );
    u.set_per_bonus( 0 );
    u.clear_morale();
    u.set_sleepiness( 0 );
    u.set_stim( 0 );
    u.set_painkiller( 0 );
    u.set_pain( 0 );
    ccb::domains::character::set_focus( u,  100 );

    REQUIRE( u.get_sleepiness() == 0 );
    REQUIRE( u.get_morale_level() == 0 );
    REQUIRE( u.get_stim() == 0 );
    REQUIRE( !u.has_effect( effect_hallu ) );
    REQUIRE( !u.has_effect( effect_shakes ) );
}

static int suffer_addiction( const addiction_id &aid, const int intens, Character &u, int iters,
                             addict_effect_totals &totals )
{
    int ret = 0;
    while( iters-- > 0 ) {
        clear_addictions( u );
        REQUIRE( u.metabolism().addictions.empty() );
        u.metabolism().addictions.emplace_back( aid, intens );
        REQUIRE( ccb::domains::character::addiction_level( u,  aid ) == intens );
        auto add = std::find_if( u.metabolism().addictions.begin(), u.metabolism().addictions.end(), [&aid]( const addiction & a ) {
            return a.type == aid;
        } );
        REQUIRE( add != u.metabolism().addictions.end() );
        if( add->run_effect( u ) ) {
            ret++;
        }
        totals.after_update( u );
    }
    return ret;
}

TEST_CASE( "hardcoded_and_json_addictions", "[addiction]" )
{
    REQUIRE( addiction_test_nicotine->get_effect().is_null() );
    REQUIRE( !addiction_test_nicotine->get_builtin().empty() );

    Character &u = get_player_character();
    clear_character( u );
    clear_addictions( u );

    addict_effect_totals totals;

    SECTION( "nicotine hardcoded test, intensity 5" ) {
        int res = suffer_addiction( addiction_test_nicotine, 5, u, max_iters, totals );
        CHECK( res == Approx( 60 ).margin( 40 ) );
        CHECK( totals.sleepiness >= 0 );
        CHECK( totals.morale <= 0 );
        CHECK( totals.stim <= 0 );
    }

    SECTION( "nicotine hardcoded test, intensity 20" ) {
        int res = suffer_addiction( addiction_test_nicotine, 20, u, max_iters, totals );
        CHECK( res == Approx( 70 ).margin( 40 ) );
        CHECK( totals.sleepiness == Approx( 70 ).margin( 35 ) );
        CHECK( totals.morale <= 0 );
        CHECK( totals.stim <= 0 );
    }
}

TEST_CASE( "check_caffeine_addiction_effects", "[addiction]" )
{
    Character &u = get_player_character();
    clear_character( u );
    clear_addictions( u );

    addict_effect_totals totals;

    SECTION( "intensity 5" ) {
        int res = suffer_addiction( addiction_caffeine, 5, u, max_iters, totals );
        CHECK( res == Approx( 50 ).margin( 40 ) );
        CHECK( totals.health_mod == 0 );
        CHECK( totals.sleepiness == 0 );
        CHECK( totals.morale <= 0 );
        CHECK( totals.stim <= 0 );
        CHECK( totals.pkiller == 0 );
        CHECK( totals.pain == 0 );
        CHECK( totals.focus == max_iters * 100 );
        CHECK( totals.str_bonus == max_iters * 8 );
        CHECK( totals.dex_bonus == max_iters * 8 );
        CHECK( totals.per_bonus == max_iters * 8 );
        CHECK( totals.int_bonus == max_iters * 8 );
        CHECK( totals.shakes == 0 );
        CHECK( totals.hallu == 0 );
    }

    SECTION( "intensity 20" ) {
        int res = suffer_addiction( addiction_caffeine, 20, u, max_iters, totals );
        CHECK( res == Approx( 50 ).margin( 40 ) );
        CHECK( totals.health_mod == 0 );
        CHECK( totals.sleepiness == 0 );
        CHECK( totals.morale <= 0 );
        CHECK( totals.stim <= 0 );
        CHECK( totals.pkiller == 0 );
        CHECK( totals.pain == 0 );
        CHECK( totals.focus == max_iters * 100 );
        CHECK( totals.str_bonus == max_iters * 8 );
        CHECK( totals.dex_bonus == max_iters * 8 );
        CHECK( totals.per_bonus == max_iters * 8 );
        CHECK( totals.int_bonus == max_iters * 8 );
        CHECK( totals.shakes >= 0 );
        CHECK( totals.hallu == 0 );
    }
}

TEST_CASE( "check_nicotine_addiction_effects", "[addiction]" )
{
    Character &u = get_player_character();
    clear_character( u );
    clear_addictions( u );

    addict_effect_totals totals;

    SECTION( "intensity 5" ) {
        int res = suffer_addiction( addiction_nicotine, 5, u, max_iters, totals );
        CHECK( res == Approx( 60 ).margin( 40 ) );
        CHECK( totals.health_mod == 0 );
        CHECK( totals.sleepiness >= 0 );
        CHECK( totals.morale <= 0 );
        CHECK( totals.stim <= 0 );
        CHECK( totals.pkiller == 0 );
        CHECK( totals.pain == 0 );
        CHECK( totals.focus == max_iters * 100 );
        CHECK( totals.str_bonus == max_iters * 8 );
        CHECK( totals.dex_bonus == max_iters * 8 );
        CHECK( totals.per_bonus == max_iters * 8 );
        CHECK( totals.int_bonus == max_iters * 8 );
        CHECK( totals.shakes == 0 );
        CHECK( totals.hallu == 0 );
    }

    SECTION( "intensity 20" ) {
        int res = suffer_addiction( addiction_nicotine, 20, u, max_iters, totals );
        CHECK( res == Approx( 70 ).margin( 40 ) );
        CHECK( totals.health_mod == 0 );
        CHECK( totals.sleepiness == Approx( 70 ).margin( 35 ) );
        CHECK( totals.morale <= 0 );
        CHECK( totals.stim <= 0 );
        CHECK( totals.pkiller == 0 );
        CHECK( totals.pain == 0 );
        CHECK( totals.focus == max_iters * 100 );
        CHECK( totals.str_bonus == max_iters * 8 );
        CHECK( totals.dex_bonus == max_iters * 8 );
        CHECK( totals.per_bonus == max_iters * 8 );
        CHECK( totals.int_bonus == max_iters * 8 );
        CHECK( totals.shakes == 0 );
        CHECK( totals.hallu == 0 );
    }
}

TEST_CASE( "check_alcohol_addiction_effects", "[addiction]" )
{
    Character &u = get_player_character();
    clear_character( u );
    clear_addictions( u );

    addict_effect_totals totals;

    SECTION( "intensity 5" ) {
        int res = suffer_addiction( addiction_alcohol, 5, u, max_iters, totals );
        CHECK( res == Approx( 1300 ).margin( 500 ) );
        CHECK( totals.health_mod < 0 );
        CHECK( totals.sleepiness == 0 );
        CHECK( totals.morale == Approx( -40000 ).margin( 20000 ) );
        CHECK( totals.stim == 0 );
        CHECK( totals.pkiller == 0 );
        CHECK( totals.pain == 0 );
        CHECK( totals.focus == max_iters * 100 );
        CHECK( totals.str_bonus == max_iters * 8 );
        CHECK( totals.dex_bonus == max_iters * 8 );
        CHECK( totals.per_bonus == max_iters * 7 );
        CHECK( totals.int_bonus == max_iters * 7 );
        CHECK( totals.shakes == 0 );
        CHECK( totals.hallu == 0 );
    }

    SECTION( "intensity 20" ) {
        int res = suffer_addiction( addiction_alcohol, 20, u, max_iters, totals );
        CHECK( res == Approx( 9000 ).margin( 2000 ) );
        CHECK( totals.health_mod < 0 );
        CHECK( totals.sleepiness == 0 );
        CHECK( totals.morale == Approx( -300000 ).margin( 100000 ) );
        CHECK( totals.stim == 0 );
        CHECK( totals.pkiller == 0 );
        CHECK( totals.pain == 0 );
        CHECK( totals.focus == max_iters * 100 );
        CHECK( totals.str_bonus == max_iters * 8 );
        CHECK( totals.dex_bonus == max_iters * 8 );
        CHECK( totals.per_bonus == max_iters * 7 );
        CHECK( totals.int_bonus == max_iters * 7 );
        CHECK( totals.shakes > 0 );
        CHECK( totals.hallu > 0 );
    }
}

TEST_CASE( "check_diazepam_addiction_effects", "[addiction]" )
{
    Character &u = get_player_character();
    clear_character( u );
    clear_addictions( u );

    addict_effect_totals totals;

    SECTION( "intensity 5" ) {
        int res = suffer_addiction( addiction_diazepam, 5, u, max_iters, totals );
        CHECK( res == Approx( 1300 ).margin( 500 ) );
        CHECK( totals.health_mod < 0 );
        CHECK( totals.sleepiness == 0 );
        CHECK( totals.morale == Approx( -40000 ).margin( 20000 ) );
        CHECK( totals.stim == 0 );
        CHECK( totals.pkiller == 0 );
        CHECK( totals.pain == 0 );
        CHECK( totals.focus == max_iters * 100 );
        CHECK( totals.str_bonus == max_iters * 8 );
        CHECK( totals.dex_bonus == max_iters * 8 );
        CHECK( totals.per_bonus == max_iters * 7 );
        CHECK( totals.int_bonus == max_iters * 7 );
        CHECK( totals.shakes == 0 );
        CHECK( totals.hallu == 0 );
    }

    SECTION( "intensity 20" ) {
        int res = suffer_addiction( addiction_diazepam, 20, u, max_iters, totals );
        CHECK( res == Approx( 9000 ).margin( 2000 ) );
        CHECK( totals.health_mod < 0 );
        CHECK( totals.sleepiness == 0 );
        CHECK( totals.morale == Approx( -300000 ).margin( 100000 ) );
        CHECK( totals.stim == 0 );
        CHECK( totals.pkiller == 0 );
        CHECK( totals.pain == 0 );
        CHECK( totals.focus == max_iters * 100 );
        CHECK( totals.str_bonus == max_iters * 8 );
        CHECK( totals.dex_bonus == max_iters * 8 );
        CHECK( totals.per_bonus == max_iters * 7 );
        CHECK( totals.int_bonus == max_iters * 7 );
        CHECK( totals.shakes > 0 );
        CHECK( totals.hallu > 0 );
    }
}

TEST_CASE( "check_opiate_addiction_effects", "[addiction]" )
{
    Character &u = get_player_character();
    clear_character( u );
    clear_addictions( u );

    addict_effect_totals totals;

    SECTION( "intensity 5" ) {
        int res = suffer_addiction( addiction_opiate, 5, u, max_iters, totals );
        CHECK( res == max_iters );
        CHECK( totals.health_mod < 0 );
        CHECK( totals.sleepiness == 0 );
        CHECK( totals.morale < 0 );
        CHECK( totals.stim == 0 );
        CHECK( totals.pkiller == 0 );
        CHECK( totals.pain == max_iters );
        CHECK( totals.focus == max_iters * 100 );
        CHECK( totals.str_bonus == max_iters * 7 );
        CHECK( totals.dex_bonus == max_iters * 7 );
        CHECK( totals.per_bonus == max_iters * 7 );
        CHECK( totals.int_bonus == max_iters * 8 );
        CHECK( totals.shakes > 0 );
        CHECK( totals.hallu == 0 );
    }

    SECTION( "intensity 20" ) {
        int res = suffer_addiction( addiction_opiate, 20, u, max_iters, totals );
        CHECK( res == max_iters );
        CHECK( totals.health_mod < 0 );
        CHECK( totals.sleepiness == 0 );
        CHECK( totals.morale < 0 );
        CHECK( totals.stim == 0 );
        CHECK( totals.pkiller == 0 );
        CHECK( totals.pain == max_iters );
        CHECK( totals.focus == max_iters * 100 );
        CHECK( totals.str_bonus == max_iters * 7 );
        CHECK( totals.dex_bonus == max_iters * 7 );
        CHECK( totals.per_bonus == max_iters * 7 );
        CHECK( totals.int_bonus == max_iters * 8 );
        CHECK( totals.shakes > 0 );
        CHECK( totals.hallu == 0 );
    }
}

TEST_CASE( "check_amphetamine_addiction_effects", "[addiction]" )
{
    Character &u = get_player_character();
    clear_character( u );
    clear_addictions( u );

    addict_effect_totals totals;

    SECTION( "intensity 5" ) {
        int res = suffer_addiction( addiction_amphetamine, 5, u, max_iters, totals );
        CHECK( res == Approx( 30000 ).margin( 10000 ) );
        CHECK( totals.health_mod < 0 );
        CHECK( totals.sleepiness == 0 );
        CHECK( totals.morale < 0 );
        CHECK( totals.stim < 0 );
        CHECK( totals.pkiller == 0 );
        CHECK( totals.pain == 0 );
        CHECK( totals.focus == max_iters * 100 );
        CHECK( totals.str_bonus == max_iters * 7 );
        CHECK( totals.dex_bonus == max_iters * 8 );
        CHECK( totals.per_bonus == max_iters * 8 );
        CHECK( totals.int_bonus == max_iters * 7 );
        CHECK( totals.shakes >= 0 );
        CHECK( totals.hallu == 0 );
    }

    SECTION( "intensity 20" ) {
        int res = suffer_addiction( addiction_amphetamine, 20, u, max_iters, totals );
        CHECK( res == max_iters );
        CHECK( totals.health_mod < 0 );
        CHECK( totals.sleepiness == 0 );
        CHECK( totals.morale < 0 );
        CHECK( totals.stim == -max_iters );
        CHECK( totals.pkiller == 0 );
        CHECK( totals.pain == 0 );
        CHECK( totals.focus == max_iters * 100 );
        CHECK( totals.str_bonus == max_iters * 7 );
        CHECK( totals.dex_bonus == max_iters * 8 );
        CHECK( totals.per_bonus == max_iters * 8 );
        CHECK( totals.int_bonus == max_iters * 7 );
        CHECK( totals.shakes > 0 );
        CHECK( totals.hallu > 0 );
    }
}

TEST_CASE( "check_cocaine_addiction_effects", "[addiction]" )
{
    Character &u = get_player_character();
    clear_character( u );
    clear_addictions( u );

    addict_effect_totals totals;

    SECTION( "intensity 5" ) {
        int res = suffer_addiction( addiction_cocaine, 5, u, max_iters, totals );
        CHECK( res == Approx( 300 ).margin( 100 ) );
        CHECK( totals.health_mod == 0 );
        CHECK( totals.sleepiness == 0 );
        CHECK( totals.morale < 0 );
        CHECK( totals.stim < 0 );
        CHECK( totals.pkiller == 0 );
        CHECK( totals.pain == 0 );
        CHECK( totals.focus == max_iters * 100 );
        CHECK( totals.str_bonus == max_iters * 8 );
        CHECK( totals.dex_bonus == max_iters * 8 );
        CHECK( totals.per_bonus == max_iters * 7 );
        CHECK( totals.int_bonus == max_iters * 7 );
        CHECK( totals.shakes == 0 );
        CHECK( totals.hallu == 0 );
    }

    SECTION( "intensity 20" ) {
        int res = suffer_addiction( addiction_cocaine, 20, u, max_iters, totals );
        CHECK( res == Approx( 3000 ).margin( 1000 ) );
        CHECK( totals.health_mod == 0 );
        CHECK( totals.sleepiness == 0 );
        CHECK( totals.morale < 0 );
        CHECK( totals.stim < 0 );
        CHECK( totals.pkiller == 0 );
        CHECK( totals.pain == 0 );
        CHECK( totals.focus == max_iters * 100 );
        CHECK( totals.str_bonus == max_iters * 8 );
        CHECK( totals.dex_bonus == max_iters * 8 );
        CHECK( totals.per_bonus == max_iters * 7 );
        CHECK( totals.int_bonus == max_iters * 7 );
        CHECK( totals.shakes == 0 );
        CHECK( totals.hallu == 0 );
    }
}

TEST_CASE( "check_crack_addiction_effects", "[addiction]" )
{
    Character &u = get_player_character();
    clear_character( u );
    clear_addictions( u );

    addict_effect_totals totals;

    SECTION( "intensity 5" ) {
        int res = suffer_addiction( addiction_crack, 5, u, max_iters, totals );
        CHECK( res == Approx( 300 ).margin( 100 ) );
        CHECK( totals.health_mod == 0 );
        CHECK( totals.sleepiness == 0 );
        CHECK( totals.morale < 0 );
        CHECK( totals.stim < 0 );
        CHECK( totals.pkiller == 0 );
        CHECK( totals.pain == 0 );
        CHECK( totals.focus == max_iters * 100 );
        CHECK( totals.str_bonus == max_iters * 8 );
        CHECK( totals.dex_bonus == max_iters * 8 );
        CHECK( totals.per_bonus == max_iters * 7 );
        CHECK( totals.int_bonus == max_iters * 7 );
        CHECK( totals.shakes == 0 );
        CHECK( totals.hallu == 0 );
    }

    SECTION( "intensity 20" ) {
        int res = suffer_addiction( addiction_crack, 20, u, max_iters, totals );
        CHECK( res == Approx( 3000 ).margin( 1000 ) );
        CHECK( totals.health_mod == 0 );
        CHECK( totals.sleepiness == 0 );
        CHECK( totals.morale < 0 );
        CHECK( totals.stim < 0 );
        CHECK( totals.pkiller == 0 );
        CHECK( totals.pain == 0 );
        CHECK( totals.focus == max_iters * 100 );
        CHECK( totals.str_bonus == max_iters * 8 );
        CHECK( totals.dex_bonus == max_iters * 8 );
        CHECK( totals.per_bonus == max_iters * 7 );
        CHECK( totals.int_bonus == max_iters * 7 );
        CHECK( totals.shakes == 0 );
        CHECK( totals.hallu == 0 );
    }
}

TEST_CASE( "check_mutagen_addiction_effects", "[addiction]" )
{
    Character &u = get_player_character();
    clear_character( u );
    clear_addictions( u );

    addict_effect_totals totals;

    SECTION( "intensity 5" ) {
        int res = suffer_addiction( addiction_mutagen, 5, u, max_iters, totals );
        CHECK( res == 0 );
        CHECK( totals.health_mod == 0 );
        CHECK( totals.sleepiness == 0 );
        CHECK( totals.morale < 0 );
        CHECK( totals.stim == 0 );
        CHECK( totals.pkiller == 0 );
        CHECK( totals.pain == 0 );
        CHECK( totals.focus == max_iters * 100 );
        CHECK( totals.str_bonus == max_iters * 8 );
        CHECK( totals.dex_bonus == max_iters * 8 );
        CHECK( totals.per_bonus == max_iters * 8 );
        CHECK( totals.int_bonus == max_iters * 8 );
        CHECK( totals.shakes == 0 );
        CHECK( totals.hallu == 0 );
    }

    SECTION( "intensity 20" ) {
        int res = suffer_addiction( addiction_mutagen, 20, u, max_iters, totals );
        CHECK( res == 0 );
        CHECK( totals.health_mod == 0 );
        CHECK( totals.sleepiness == 0 );
        CHECK( totals.morale < 0 );
        CHECK( totals.stim == 0 );
        CHECK( totals.pkiller == 0 );
        CHECK( totals.pain == 0 );
        CHECK( totals.focus == max_iters * 100 );
        CHECK( totals.str_bonus == max_iters * 8 );
        CHECK( totals.dex_bonus == max_iters * 8 );
        CHECK( totals.per_bonus == max_iters * 8 );
        CHECK( totals.int_bonus == max_iters * 8 );
        CHECK( totals.shakes == 0 );
        CHECK( totals.hallu == 0 );
    }

    SECTION( "intensity 5, with MUT_JUNKIE" ) {
        u.toggle_trait( trait_MUT_JUNKIE );
        REQUIRE( u.has_trait( trait_MUT_JUNKIE ) );
        int res = suffer_addiction( addiction_mutagen, 5, u, max_iters, totals );
        CHECK( res == max_iters );
        CHECK( totals.health_mod == 0 );
        CHECK( totals.sleepiness == 0 );
        CHECK( totals.morale < 0 );
        CHECK( totals.stim == 0 );
        CHECK( totals.pkiller == 0 );
        CHECK( totals.pain == 0 );
        CHECK( max_iters * 100 - totals.focus == Approx( 1000 ).margin( 800 ) );
        CHECK( totals.str_bonus == max_iters * 8 );
        CHECK( totals.dex_bonus == max_iters * 8 );
        CHECK( totals.per_bonus == max_iters * 8 );
        CHECK( totals.int_bonus == max_iters * 8 );
        CHECK( totals.shakes == 0 );
        CHECK( totals.hallu == 0 );
    }

    SECTION( "intensity 20, with MUT_JUNKIE" ) {
        u.toggle_trait( trait_MUT_JUNKIE );
        REQUIRE( u.has_trait( trait_MUT_JUNKIE ) );
        int res = suffer_addiction( addiction_mutagen, 20, u, max_iters, totals );
        CHECK( res == max_iters );
        CHECK( totals.health_mod == 0 );
        CHECK( totals.sleepiness == 0 );
        CHECK( totals.morale < 0 );
        CHECK( totals.stim == 0 );
        CHECK( totals.pkiller == 0 );
        CHECK( totals.pain == 0 );
        CHECK( max_iters * 100 - totals.focus == Approx( 5000 ).margin( 2000 ) );
        CHECK( totals.str_bonus == max_iters * 8 );
        CHECK( totals.dex_bonus == max_iters * 8 );
        CHECK( totals.per_bonus == max_iters * 8 );
        CHECK( totals.int_bonus == max_iters * 8 );
        CHECK( totals.shakes == 0 );
        CHECK( totals.hallu == 0 );
    }
}

TEST_CASE( "check_marloss_addiction_effects", "[addiction]" )
{
    Character &u = get_player_character();
    clear_character( u );
    clear_addictions( u );

    addict_effect_totals totals;

    SECTION( "intensity 5, RED" ) {
        int res = suffer_addiction( addiction_marloss_r, 5, u, max_iters, totals );
        CHECK( res == Approx( 120 ).margin( 100 ) );
        CHECK( totals.health_mod == 0 );
        CHECK( totals.sleepiness == 0 );
        CHECK( totals.morale < 0 );
        CHECK( totals.stim == 0 );
        CHECK( totals.pkiller == 0 );
        CHECK( totals.pain == 0 );
        CHECK( max_iters * 100 - totals.focus > 0 );
        CHECK( totals.str_bonus == max_iters * 8 );
        CHECK( totals.dex_bonus == max_iters * 8 );
        CHECK( totals.per_bonus == max_iters * 8 );
        CHECK( totals.int_bonus == max_iters * 8 );
        CHECK( totals.shakes == 0 );
        CHECK( totals.hallu == 0 );
    }

    SECTION( "intensity 20, RED" ) {
        int res = suffer_addiction( addiction_marloss_r, 20, u, max_iters, totals );
        CHECK( res == Approx( 250 ).margin( 150 ) );
        CHECK( totals.health_mod == 0 );
        CHECK( totals.sleepiness == 0 );
        CHECK( totals.morale < 0 );
        CHECK( totals.stim == 0 );
        CHECK( totals.pkiller == 0 );
        CHECK( totals.pain == 0 );
        CHECK( max_iters * 100 - totals.focus > 0 );
        CHECK( totals.str_bonus == max_iters * 8 );
        CHECK( totals.dex_bonus == max_iters * 8 );
        CHECK( totals.per_bonus == max_iters * 8 );
        CHECK( totals.int_bonus == max_iters * 8 );
        CHECK( totals.shakes == 0 );
        CHECK( totals.hallu == 0 );
    }

    SECTION( "intensity 5, BLUE" ) {
        int res = suffer_addiction( addiction_marloss_b, 5, u, max_iters, totals );
        CHECK( res == Approx( 120 ).margin( 100 ) );
        CHECK( totals.health_mod == 0 );
        CHECK( totals.sleepiness == 0 );
        CHECK( totals.morale < 0 );
        CHECK( totals.stim == 0 );
        CHECK( totals.pkiller == 0 );
        CHECK( totals.pain == 0 );
        CHECK( max_iters * 100 - totals.focus > 0 );
        CHECK( totals.str_bonus == max_iters * 8 );
        CHECK( totals.dex_bonus == max_iters * 8 );
        CHECK( totals.per_bonus == max_iters * 8 );
        CHECK( totals.int_bonus == max_iters * 8 );
        CHECK( totals.shakes == 0 );
        CHECK( totals.hallu == 0 );
    }

    SECTION( "intensity 20, BLUE" ) {
        int res = suffer_addiction( addiction_marloss_b, 20, u, max_iters, totals );
        CHECK( res == Approx( 250 ).margin( 150 ) );
        CHECK( totals.health_mod == 0 );
        CHECK( totals.sleepiness == 0 );
        CHECK( totals.morale < 0 );
        CHECK( totals.stim == 0 );
        CHECK( totals.pkiller == 0 );
        CHECK( totals.pain == 0 );
        CHECK( max_iters * 100 - totals.focus > 0 );
        CHECK( totals.str_bonus == max_iters * 8 );
        CHECK( totals.dex_bonus == max_iters * 8 );
        CHECK( totals.per_bonus == max_iters * 8 );
        CHECK( totals.int_bonus == max_iters * 8 );
        CHECK( totals.shakes == 0 );
        CHECK( totals.hallu == 0 );
    }

    SECTION( "intensity 5, YELLOW" ) {
        int res = suffer_addiction( addiction_marloss_y, 5, u, max_iters, totals );
        CHECK( res == Approx( 120 ).margin( 100 ) );
        CHECK( totals.health_mod == 0 );
        CHECK( totals.sleepiness == 0 );
        CHECK( totals.morale < 0 );
        CHECK( totals.stim == 0 );
        CHECK( totals.pkiller == 0 );
        CHECK( totals.pain == 0 );
        CHECK( max_iters * 100 - totals.focus > 0 );
        CHECK( totals.str_bonus == max_iters * 8 );
        CHECK( totals.dex_bonus == max_iters * 8 );
        CHECK( totals.per_bonus == max_iters * 8 );
        CHECK( totals.int_bonus == max_iters * 8 );
        CHECK( totals.shakes == 0 );
        CHECK( totals.hallu == 0 );
    }

    SECTION( "intensity 20, YELLOW" ) {
        int res = suffer_addiction( addiction_marloss_y, 20, u, max_iters, totals );
        CHECK( res == Approx( 250 ).margin( 150 ) );
        CHECK( totals.health_mod == 0 );
        CHECK( totals.sleepiness == 0 );
        CHECK( totals.morale < 0 );
        CHECK( totals.stim == 0 );
        CHECK( totals.pkiller == 0 );
        CHECK( totals.pain == 0 );
        CHECK( max_iters * 100 - totals.focus > 0 );
        CHECK( totals.str_bonus == max_iters * 8 );
        CHECK( totals.dex_bonus == max_iters * 8 );
        CHECK( totals.per_bonus == max_iters * 8 );
        CHECK( totals.int_bonus == max_iters * 8 );
        CHECK( totals.shakes == 0 );
        CHECK( totals.hallu == 0 );
    }
}

TEST_CASE( "check_that_items_can_inflict_multiple_addictions", "[addiction]" )
{
    item addict_itm( itype_test_whiskey_caffenated );
    REQUIRE( addict_itm.is_comestible() );
    REQUIRE( addict_itm.get_comestible()->addictions.size() == 2 );
    CHECK( addict_itm.get_comestible()->addictions.at( addiction_alcohol ) == 101 );
    CHECK( addict_itm.get_comestible()->addictions.at( addiction_caffeine ) == 102 );

    Character &victim = get_player_character();
    clear_character( victim );
    REQUIRE( !ccb::domains::character::has_addiction( victim,  addiction_alcohol ) );
    REQUIRE( !ccb::domains::character::has_addiction( victim,  addiction_caffeine ) );
    for( int i = 0; i < MIN_ADDICTION_LEVEL; i++ ) {
        item addict_itm = item( itype_test_whiskey_caffenated );
        REQUIRE( ccb::domains::character::consume( victim,  addict_itm, true ) != trinary::NONE );
    }
    CHECK( ccb::domains::character::has_addiction( victim,  addiction_alcohol ) );
    CHECK( ccb::domains::character::has_addiction( victim,  addiction_caffeine ) );
}
