#include "cata_catch.h"

#include "avatar.h"
#include "domains/systems/calendar.h"
#include "domains/character/character.h"
#include "domains/systems/color.h"
#include "domains/items/inventory.h"
#include "item.h"
#include "domains/items/item_location.h"
#include "legacy_frontends/legacy_world_globals.h"
#include "player_helpers.h"
#include "domains/systems/type_id.h"
#include "domains/character/char_inventory_ops.h"
#include "domains/items/item_crafting_ops.h"
#include "domains/items/item_display_ops.h"
#include "domains/items/item_firearm_ops.h"

static const ammotype ammo_38( "38" );
static const ammotype ammo_9mm( "9mm" );

static const fault_id fault_blade_cracked( "fault_blade_cracked" );
static const fault_id fault_fail_to_feed( "fault_fail_to_feed" );
static const fault_id fault_overheat_melting( "fault_overheat_melting" );
static const fault_id fault_overheat_venting( "fault_overheat_venting" );

static const itype_id itype_38_special( "38_special" );
static const itype_id itype_9mm( "9mm" );
static const itype_id itype_backpack( "backpack" );
static const itype_id itype_glock_19( "glock_19" );
static const itype_id itype_glockmag( "glockmag" );
static const itype_id itype_sw_619( "sw_619" );

static void prepare_avatar( avatar &u )
{
    clear_avatar();
    ccb::domains::character::clear_worn( u );
    u.inventory_state().inv->clear();
    u.remove_weapon();
    u.wear_item( item( itype_backpack ) );
}

TEST_CASE( "full_gun_with_spare_mag_is_green", "[item][color][gun][inventory][reload]" )
{
    avatar &u = get_avatar();
    prepare_avatar( u );

    // Put a fully-loaded gun in the inventory.
    item_location gun = u.i_add( item( itype_glock_19 ) );
    item_location mag_for_gun = u.i_add( item( itype_glockmag ) );
    const int mag_cap = ccb::domains::items::ammo_capacity( *(mag_for_gun),  ammo_9mm );
    item_location ammo_for_gun = u.i_add( item( itype_9mm, calendar::turn, mag_cap ) );
    REQUIRE( ccb::domains::items::reload( *(mag_for_gun),  u, ammo_for_gun, mag_cap ) );
    REQUIRE( ccb::domains::items::reload( *(gun),  u, mag_for_gun, mag_cap ) );
    REQUIRE( ccb::domains::items::remaining_ammo_capacity( *(gun) ) == 0 );

    // Player also carries a second loaded magazine.
    item_location spare_mag = u.i_add( item( itype_glockmag ) );
    item_location ammo_for_spare = u.i_add( item( itype_9mm, calendar::turn, mag_cap ) );
    REQUIRE( ccb::domains::items::reload( *(spare_mag),  u, ammo_for_spare, mag_cap ) );

    // Gun is full, but the player still possesses a loaded magazine for it,
    // so the display color should signal "equipped" (green), not "missing
    // something" (light red).
    CHECK( ccb::domains::items::color_in_inventory( *(gun),  &u ) == c_green );
}

TEST_CASE( "full_revolver_with_spare_ammo_is_green", "[item][color][gun][inventory][reload]" )
{
    avatar &u = get_avatar();
    prepare_avatar( u );

    item_location gun = u.i_add( item( itype_sw_619 ) );
    const int cylinder_cap = ccb::domains::items::ammo_capacity( *(gun),  ammo_38 );
    REQUIRE( cylinder_cap > 0 );

    // Two cylinders' worth of rounds: one to load the revolver, one to keep.
    item_location ammo =
        u.i_add( item( itype_38_special, calendar::turn, cylinder_cap * 2 ) );
    REQUIRE( ccb::domains::items::reload( *(gun),  u, ammo, cylinder_cap ) );
    REQUIRE( ccb::domains::items::remaining_ammo_capacity( *(gun) ) == 0 );

    // Integral-magazine gun is full but the player still has loose rounds.
    CHECK( ccb::domains::items::color_in_inventory( *(gun),  &u ) == c_green );
}

TEST_CASE( "full_magazine_with_gun_and_spare_ammo_is_green",
           "[item][color][magazine][inventory][reload]" )
{
    avatar &u = get_avatar();
    prepare_avatar( u );

    u.i_add( item( itype_glock_19 ) );
    item_location mag = u.i_add( item( itype_glockmag ) );
    const int mag_cap = ccb::domains::items::ammo_capacity( *(mag),  ammo_9mm );
    item_location ammo = u.i_add( item( itype_9mm, calendar::turn, mag_cap * 2 ) );
    REQUIRE( ccb::domains::items::reload( *(mag),  u, ammo, mag_cap ) );
    REQUIRE( ccb::domains::items::remaining_ammo_capacity( *(mag) ) == 0 );

    // Magazine is full, but the player still has a compatible gun and spare
    // loose rounds, so it should color green.
    CHECK( ccb::domains::items::color_in_inventory( *(mag),  &u ) == c_green );
}

TEST_CASE( "empty_gun_alone_is_uncolored", "[item][color][gun][inventory]" )
{
    avatar &u = get_avatar();
    prepare_avatar( u );

    item_location gun = u.i_add( item( itype_glock_19 ) );
    // No ammo, no magazine in inventory: neither green nor light red (will be default).
    const nc_color c = ccb::domains::items::color_in_inventory( *(gun),  &u );
    CHECK( c != c_green );
    CHECK( c != c_light_red );
}

TEST_CASE( "gun_with_ammo_but_no_mag_is_light_red", "[item][color][gun][inventory]" )
{
    avatar &u = get_avatar();
    prepare_avatar( u );

    item_location gun = u.i_add( item( itype_glock_19 ) );
    u.i_add( item( itype_9mm, calendar::turn, 10 ) );
    // Compatible loose ammo but no magazine -> light red.
    CHECK( ccb::domains::items::color_in_inventory( *(gun),  &u ) == c_light_red );
}

TEST_CASE( "fault_severity_overrides_item_inventory_color", "[item][color][fault][inventory]" )
{
    item gun( itype_glock_19 );

    SECTION( "faults without severity preserve the base color" ) {
        ccb::domains::items::set_fault( gun,  fault_overheat_venting, true, nullptr );
        CHECK( ccb::domains::items::get_fault_color( gun,  c_green ) == c_green );
    }

    SECTION( "minor faults use red text" ) {
        ccb::domains::items::set_fault( gun,  fault_fail_to_feed, true, nullptr );
        CHECK( ccb::domains::items::get_fault_color( gun,  c_green ) == c_light_red );
    }

    SECTION( "major faults preserve the foreground on a red background" ) {
        ccb::domains::items::set_fault( gun,  fault_blade_cracked, true, nullptr );
        CHECK( ccb::domains::items::get_fault_color( gun,  c_green ) == red_background( c_black ) );
    }

    SECTION( "critical faults use a brown background" ) {
        ccb::domains::items::set_fault( gun,  fault_overheat_melting, true, nullptr );
        CHECK( ccb::domains::items::get_fault_color( gun,  c_green ) == yellow_background( c_yellow ) );
    }

    SECTION( "the most severe fault wins" ) {
        ccb::domains::items::set_fault( gun,  fault_fail_to_feed, true, nullptr );
        ccb::domains::items::set_fault( gun,  fault_blade_cracked, true, nullptr );
        ccb::domains::items::set_fault( gun,  fault_overheat_melting, true, nullptr );
        CHECK( ccb::domains::items::get_fault_color( gun,  c_green ) == yellow_background( c_yellow ) );
    }
}
