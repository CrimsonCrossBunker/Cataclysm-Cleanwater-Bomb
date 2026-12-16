#include <cstdint>

#include "cata_catch.h"
#include "domains/creatures/monster_disposition.h"

TEST_CASE( "monster_friendliness_invalidates_only_membership_changes", "[monster][disposition]" )
{
    std::uint64_t revision = 0;
    monster_friendliness value( &revision );
    value = -1;
    CHECK( revision == 1 );
    value = 2;
    CHECK( revision == 1 );
    CHECK( value-- == 2 );
    CHECK( revision == 1 );
    --value;
    CHECK( static_cast<int>( value ) == 0 );
    CHECK( revision == 2 );
    value += 10;
    CHECK( revision == 3 );
    monster_friendliness other( &revision );
    other = value;
    CHECK( static_cast<int>( other ) == 10 );
    CHECK( revision == 4 );
    value = monster_friendliness();
    CHECK( revision == 5 );
}

TEST_CASE( "monster_faction_assignment_invalidates_groups", "[monster][disposition]" )
{
    std::uint64_t revision = 0;
    monster_faction value( &revision );
    value = mfaction_id( 5 );
    CHECK( revision == 1 );
    value = mfaction_id( 5 );
    CHECK( revision == 1 );
    monster_faction other( &revision );
    other = value;
    CHECK( other.to_i() == 5 );
    CHECK( revision == 2 );
    const mfaction_id base = other;
    CHECK( base.to_i() == 5 );
}
