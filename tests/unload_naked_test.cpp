#include <functional>
#include <vector>

#include "avatar.h"
#include "cata_catch.h"
#include "domains/character/character.h"
#include "item.h"
#include "domains/items/item_location.h"
#include "legacy_frontends/legacy_world_globals.h"
#include "domains/map/map_helpers.h"
#include "activities/player_activity.h"
#include "player_helpers.h"
#include "domains/systems/type_id.h"
#include "domains/character/char_inventory_ops.h"
#include "domains/items/item_firearm_ops.h"

static const itype_id itype_sw629( "sw629" );

/**
 * When a player has no open inventory to place unloaded bullets, but there is room in the gun being
 * unloaded the bullets are dropped.
 * issue# 29839
 */

TEST_CASE( "unload_revolver_naked_one_bullet", "[unload][nonmagzine]" )
{
    clear_avatar();
    clear_map_without_vision();

    Character &dummy = get_player_character();
    avatar &player_character = get_avatar();

    // revolver with only one of six bullets
    item revolver( itype_sw629 );
    revolver.ammo_set( revolver.ammo_default(), 1 );

    // wield the revolver
    REQUIRE( !player_character.is_armed( ) );
    REQUIRE( player_character.wield( revolver ) );
    REQUIRE( player_character.is_armed( ) );

    CHECK( player_character.get_wielded_item()->ammo_remaining( ) == 1 );

    // Unload weapon
    item_location revo_loc = player_character.get_wielded_item();
    player_character.set_moves( 200 );
    REQUIRE( ccb::domains::character::unload( player_character,  revo_loc ) );
    player_character.mind().activity.do_turn( player_character );

    // No bullets in wielded gun
    CHECK( player_character.get_wielded_item()->ammo_remaining( ) == 0 );

    // No bullets in inventory
    const std::vector<item *> bullets = dummy.items_with( []( const item & item ) {
        return item.is_ammo();
    } );
    CHECK( bullets.empty() );
}

TEST_CASE( "unload_revolver_naked_fully_loaded", "[unload][nonmagzine]" )
{
    clear_avatar();
    clear_map_without_vision();

    Character &dummy = get_player_character();
    avatar &player_character = get_avatar();

    // revolver fully loaded
    item revolver( itype_sw629 );
    revolver.ammo_set( revolver.ammo_default(), ccb::domains::items::remaining_ammo_capacity( revolver ) );

    // wield the revolver
    REQUIRE( !player_character.is_armed( ) );
    REQUIRE( player_character.wield( revolver ) );
    REQUIRE( player_character.is_armed( ) );

    CHECK( ccb::domains::items::remaining_ammo_capacity( *(player_character.get_wielded_item()) ) == 0 );

    // Unload weapon
    item_location revo_loc = player_character.get_wielded_item();
    player_character.set_moves( 200 );
    REQUIRE( ccb::domains::character::unload( player_character,  revo_loc ) );
    while( player_character.mind().activity ) {
        player_character.set_moves( 200 );
        player_character.mind().activity.do_turn( player_character );
    }

    // No bullets in wielded gun
    CHECK( player_character.get_wielded_item()->ammo_remaining( ) == 0 );

    // No bullets in inventory
    const std::vector<item *> bullets = dummy.items_with( []( const item & item ) {
        return item.is_ammo();
    } );
    CHECK( bullets.empty() );
}
