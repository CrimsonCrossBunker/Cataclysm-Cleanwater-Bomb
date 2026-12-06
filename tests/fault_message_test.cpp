#include <list>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "avatar.h"
#include "cata_catch.h"
#include "domains/items/fault.h"
#include "game.h"
#include "item.h"
#include "domains/items/item_location.h"
#include "legacy_frontends/legacy_world_globals.h"
#include "domains/map/map_helpers.h"
#include "domains/systems/messages.h"
#include "domains/npc/npc.h"
#include "player_helpers.h"
#include "domains/systems/string_formatter.h"
#include "domains/systems/type_id.h"
#include "domains/items/item_crafting_ops.h"

static const fault_id fault_cotton_torn( "fault_cotton_torn" );

static const itype_id itype_jacket_leather( "jacket_leather" );

TEST_CASE( "fault_message_substitution_and_gating", "[fault][item][degrade]" )
{
    clear_avatar();
    clear_map();
    avatar &av = get_avatar();
    Messages::clear_messages();

    item jacket( itype_jacket_leather );

    SECTION( "ground item with no holder is silent" ) {
        ccb::domains::items::set_fault( jacket,  fault_cotton_torn, true, nullptr );
        CHECK( Messages::size() == 0 );
    }

    SECTION( "avatar-worn item emits substituted message" ) {
        std::optional<std::list<item>::iterator> worn_it =
            av.wear_item( jacket, false );
        REQUIRE( worn_it.has_value() );
        item &worn = **worn_it;
        REQUIRE( av.has_item( worn ) );
        Messages::clear_messages();

        ccb::domains::items::set_fault( worn,  fault_cotton_torn, true, &av );

        REQUIRE( Messages::size() == 1 );
        const std::string expected =
            string_format( fault_cotton_torn->message(), worn.tname() );
        CHECK( Messages::recent_messages( 1 ).back().second == expected );
        // %s must have been substituted; raw "%s" should not appear.
        CHECK( expected.find( "%s" ) == std::string::npos );
    }

    SECTION( "avatar passed but item not carried is silent" ) {
        // Same item instance, never added to avatar inventory.
        item lone_jacket( itype_jacket_leather );
        REQUIRE_FALSE( av.has_item( lone_jacket ) );
        Messages::clear_messages();

        ccb::domains::items::set_fault( lone_jacket,  fault_cotton_torn, true, &av );
        CHECK( Messages::size() == 0 );
    }

    SECTION( "npc-held item does not spam avatar log" ) {
        standard_npc dude( &g->runtime(), "TestDude" );
        item_location npc_jacket = dude.i_add( item( itype_jacket_leather ) );
        REQUIRE( npc_jacket );
        Messages::clear_messages();

        ccb::domains::items::set_fault( *(npc_jacket.get_item()),  fault_cotton_torn, true, &dude );
        CHECK( Messages::size() == 0 );
    }
}
