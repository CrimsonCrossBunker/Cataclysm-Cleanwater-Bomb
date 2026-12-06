#include <list>
#include <memory>
#include <string>

#include "avatar.h"
#include "domains/systems/calendar.h"
#include "cata_catch.h"
#include "domains/character/character.h"
#include "domains/dialogue/dialogue.h"
#include "item.h"
#include "legacy_frontends/legacy_world_globals.h"
#include "domains/systems/math_parser.h"
#include "player_helpers.h"
#include "domains/dialogue/talker.h"
#include "domains/systems/type_id.h"

static const itype_id itype_butter( "butter" );
static const itype_id itype_ghee( "ghee" );
static const itype_id itype_raw_butter( "raw_butter" );

TEST_CASE( "consumption_count_math_function", "[math_parser][consumption]" )
{
    clear_avatar();
    avatar &guy = get_avatar();
    math_exp testexp;

    dialogue d( get_talker_for( guy ), std::make_unique<talker>() );

    SECTION( "returns 0 with no consumption history" ) {
        guy.metabolism().consumption_history.clear();
        REQUIRE( testexp.parse( "u_consumption_count('butter')" ) );
        CHECK( testexp.eval( d ) == Approx( 0 ) );
    }

    SECTION( "counts matching items in history" ) {
        guy.metabolism().consumption_history.clear();
        item butter( itype_butter );
        guy.metabolism().consumption_history.emplace_back( butter, calendar::turn );
        guy.metabolism().consumption_history.emplace_back( butter, calendar::turn );
        guy.metabolism().consumption_history.emplace_back( butter, calendar::turn );

        REQUIRE( testexp.parse( "u_consumption_count('butter')" ) );
        CHECK( testexp.eval( d ) == Approx( 3 ) );

        // Different item should not count
        REQUIRE( testexp.parse( "u_consumption_count('apple')" ) );
        CHECK( testexp.eval( d ) == Approx( 0 ) );
    }

    SECTION( "hours kwarg filters by time window" ) {
        guy.metabolism().consumption_history.clear();
        item butter( itype_butter );

        // Add a recent event (current turn)
        guy.metabolism().consumption_history.emplace_back( butter, calendar::turn );

        // Add an old event (10 hours ago)
        consumption_event old_event( butter, calendar::turn );
        old_event.time = calendar::turn - 10_hours;
        guy.metabolism().consumption_history.push_back( old_event );

        // Default 48h window should see both
        REQUIRE( testexp.parse( "u_consumption_count('butter')" ) );
        CHECK( testexp.eval( d ) == Approx( 2 ) );

        // 6h window should see only the recent one
        REQUIRE( testexp.parse( "u_consumption_count('butter', 'hours': 6)" ) );
        CHECK( testexp.eval( d ) == Approx( 1 ) );

        // 12h window should see both
        REQUIRE( testexp.parse( "u_consumption_count('butter', 'hours': 12)" ) );
        CHECK( testexp.eval( d ) == Approx( 2 ) );
    }

    SECTION( "eats_like groups related foods together" ) {
        guy.metabolism().consumption_history.clear();
        item butter( itype_butter );
        item ghee( itype_ghee );
        item raw_butter( itype_raw_butter );

        guy.metabolism().consumption_history.emplace_back( butter, calendar::turn );
        guy.metabolism().consumption_history.emplace_back( ghee, calendar::turn );
        guy.metabolism().consumption_history.emplace_back( raw_butter, calendar::turn );

        // All three should count when querying butter (ghee and raw_butter have eats_like: butter)
        REQUIRE( testexp.parse( "u_consumption_count('butter')" ) );
        CHECK( testexp.eval( d ) == Approx( 3 ) );

        // Querying ghee directly should also count all three (resolves to butter)
        REQUIRE( testexp.parse( "u_consumption_count('ghee')" ) );
        CHECK( testexp.eval( d ) == Approx( 3 ) );
    }
}

TEST_CASE( "consumption_count_total_math_function", "[math_parser][consumption]" )
{
    clear_avatar();
    avatar &guy = get_avatar();
    math_exp testexp;

    dialogue d( get_talker_for( guy ), std::make_unique<talker>() );

    SECTION( "returns 0 with no history" ) {
        guy.metabolism().consumption_history.clear();
        REQUIRE( testexp.parse( "u_consumption_count_total()" ) );
        CHECK( testexp.eval( d ) == Approx( 0 ) );
    }

    SECTION( "counts all items regardless of type" ) {
        guy.metabolism().consumption_history.clear();
        item butter( itype_butter );
        item ghee( itype_ghee );
        guy.metabolism().consumption_history.emplace_back( butter, calendar::turn );
        guy.metabolism().consumption_history.emplace_back( butter, calendar::turn );
        guy.metabolism().consumption_history.emplace_back( ghee, calendar::turn );

        REQUIRE( testexp.parse( "u_consumption_count_total()" ) );
        CHECK( testexp.eval( d ) == Approx( 3 ) );
    }

    SECTION( "hours kwarg filters by time window" ) {
        guy.metabolism().consumption_history.clear();
        item butter( itype_butter );

        guy.metabolism().consumption_history.emplace_back( butter, calendar::turn );

        consumption_event old_event( butter, calendar::turn );
        old_event.time = calendar::turn - 10_hours;
        guy.metabolism().consumption_history.push_back( old_event );

        REQUIRE( testexp.parse( "u_consumption_count_total()" ) );
        CHECK( testexp.eval( d ) == Approx( 2 ) );

        REQUIRE( testexp.parse( "u_consumption_count_total('hours': 6)" ) );
        CHECK( testexp.eval( d ) == Approx( 1 ) );
    }
}
