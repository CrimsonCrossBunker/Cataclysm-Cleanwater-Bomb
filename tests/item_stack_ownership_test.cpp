#include <initializer_list>
#include <string>

#include "cata_catch.h"
#include "domains/systems/calendar.h"
#include "item.h"
#include "legacy_frontends/legacy_world_globals.h"
#include "domains/systems/type_id.h"
#include "domains/items/item_crafting_ops.h"
#include "domains/items/item_pockets_ops.h"

static const faction_id faction_free_merchants( "free_merchants" );
static const faction_id faction_your_followers( "your_followers" );

static const itype_id itype_9mm( "9mm" );
static const itype_id itype_diesel( "diesel" );
static const itype_id itype_gasoline( "gasoline" );
static const itype_id itype_water_clean( "water_clean" );

TEST_CASE( "stacking_preserves_ownership", "[item][stacking][ownership]" )
{
    item lhs( itype_9mm, calendar::turn, 10 );
    item rhs = lhs;

    SECTION( "same_owner_and_history_can_merge" ) {
        lhs.set_owner( faction_your_followers );
        rhs.set_owner( faction_your_followers );
        ccb::domains::items::set_old_owner( lhs,  faction_free_merchants );
        ccb::domains::items::set_old_owner( rhs,  faction_free_merchants );
        REQUIRE( lhs.stacks_with( rhs ) );
        REQUIRE( ccb::domains::items::merge_charges( lhs,  rhs ) );
        CHECK( lhs.charges == 20 );
        return;
    }
    SECTION( "owned_and_unowned" ) {
        lhs.set_owner( faction_your_followers );
    }
    SECTION( "different_owners" ) {
        lhs.set_owner( faction_your_followers );
        rhs.set_owner( faction_free_merchants );
    }
    SECTION( "different_theft_history" ) {
        lhs.set_owner( faction_your_followers );
        rhs.set_owner( faction_your_followers );
        ccb::domains::items::set_old_owner( rhs,  faction_free_merchants );
    }
    CHECK_FALSE( lhs.stacks_with( rhs ) );
    CHECK_FALSE( rhs.stacks_with( lhs ) );
    CHECK_FALSE( ccb::domains::items::same_for_rle( lhs,  rhs ) );
    CHECK_FALSE( ccb::domains::items::can_combine( lhs,  rhs ) );
    CHECK_FALSE( ccb::domains::items::merge_charges( lhs,  rhs ) );
    CHECK( lhs.charges == 10 );
    CHECK( rhs.charges == 10 );
}

TEST_CASE( "mixing_fuel_keeps_available_ownership", "[item][liquid][ownership]" )
{
    for( const itype_id &fuel_type : {
             itype_gasoline, itype_diesel
         } ) {
        CAPTURE( fuel_type.str() );
        for( const bool owned_first : {
                 false, true
             } ) {
            CAPTURE( owned_first );
            item first( fuel_type, calendar::turn_zero, 10 );
            item second( fuel_type, calendar::turn_zero, 20 );
            item &owned = owned_first ? first : second;
            owned.set_owner( faction_your_followers );
            ccb::domains::items::set_old_owner( owned,  faction_free_merchants );

            CHECK_FALSE( first.stacks_with( second ) );
            REQUIRE( ccb::domains::items::can_combine( first,  second ) );
            REQUIRE( ccb::domains::items::combine( first,  second ) );
            CHECK( first.charges == 30 );
            CHECK( first.get_owner() == faction_your_followers );
            CHECK( first.get_old_owner() == faction_free_merchants );
        }
    }
}

TEST_CASE( "mixing_fuel_rejects_conflicting_ownership", "[item][liquid][ownership]" )
{
    item first( itype_gasoline, calendar::turn_zero, 10 );
    item second( itype_gasoline, calendar::turn_zero, 20 );
    first.set_owner( faction_your_followers );
    second.set_owner( faction_free_merchants );

    CHECK_FALSE( ccb::domains::items::can_combine( first,  second ) );
    CHECK_FALSE( ccb::domains::items::combine( first,  second ) );
    CHECK( first.charges == 10 );
    CHECK( second.charges == 20 );
}

TEST_CASE( "liquid_mixing_retains_the_available_ownership_record",
           "[item][stacking][ownership][liquid]" )
{
    const bool owned_first = GENERATE( false, true );
    const bool theft_history = GENERATE( false, true );
    CAPTURE( owned_first, theft_history );
    item lhs( itype_water_clean, calendar::turn_zero, 10 );
    item rhs( itype_water_clean, calendar::turn_zero + 1_days, 20 );
    item &owned = owned_first ? lhs : rhs;
    owned.set_owner( faction_your_followers );
    if( theft_history ) {
        ccb::domains::items::set_old_owner( owned,  faction_free_merchants );
    }

    CHECK_FALSE( lhs.stacks_with( rhs ) );
    CHECK_FALSE( ccb::domains::items::same_for_rle( lhs,  rhs ) );
    REQUIRE( ccb::domains::items::can_combine( lhs,  rhs ) );
    REQUIRE( ccb::domains::items::can_combine( rhs,  lhs ) );
    REQUIRE( ccb::domains::items::combine( lhs,  rhs ) );
    CHECK( lhs.charges == 30 );
    CHECK( rhs.charges == 20 );
    CHECK( lhs.get_owner() == faction_your_followers );
    CHECK( lhs.get_old_owner() == ( theft_history ? faction_free_merchants : faction_id::NULL_ID() ) );
}

TEST_CASE( "liquid_mixing_keeps_conflicting_ownership_records_separate",
           "[item][stacking][ownership][liquid]" )
{
    item lhs( itype_water_clean, calendar::turn_zero, 10 );
    item rhs( itype_water_clean, calendar::turn_zero, 20 );
    lhs.set_owner( faction_your_followers );
    SECTION( "different_current_owners" ) {
        rhs.set_owner( faction_free_merchants );
    }
    SECTION( "different_theft_histories" ) {
        rhs.set_owner( faction_your_followers );
        ccb::domains::items::set_old_owner( lhs,  faction_your_followers );
        ccb::domains::items::set_old_owner( rhs,  faction_free_merchants );
    }
    const faction_id lhs_owner = lhs.get_owner();
    const faction_id rhs_owner = rhs.get_owner();
    const faction_id lhs_history = lhs.get_old_owner();
    const faction_id rhs_history = rhs.get_old_owner();
    CHECK_FALSE( ccb::domains::items::can_combine( lhs,  rhs ) );
    CHECK_FALSE( ccb::domains::items::combine( lhs,  rhs ) );
    CHECK( lhs.charges == 10 );
    CHECK( rhs.charges == 20 );
    CHECK( lhs.get_owner() == lhs_owner );
    CHECK( rhs.get_owner() == rhs_owner );
    CHECK( lhs.get_old_owner() == lhs_history );
    CHECK( rhs.get_old_owner() == rhs_history );
}
