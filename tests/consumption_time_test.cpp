#include <unordered_map>

#include "avatar.h"
#include "domains/systems/calendar.h"
#include "cata_catch.h"
#include "item.h"
#include "domains/systems/type_id.h"
#include "domains/character/char_health_ops.h"

static const itype_id itype_mustard( "mustard" );

TEST_CASE( "characters_with_no_mutations_take_at_least_1_second_to_consume_comestibles",
           "[character][item][food][time]" )
{
    GIVEN( "a character with no mutations and a comestible" ) {
        avatar character;
        REQUIRE( character.body_state().cached_mutations.empty() );

        item mustard( itype_mustard );
        REQUIRE( mustard.is_comestible() );

        WHEN( "character wants to consume it" ) {
            time_duration time_to_consume = ccb::domains::character::get_consume_time( character,  mustard );
            THEN( "it should take the character at least 1 second to do so" ) {
                CHECK( time_to_consume >= 1_seconds );
            }
        }
    }
}
