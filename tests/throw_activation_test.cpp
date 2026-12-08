#include <string>

#include "domains/systems/calendar.h"
#include "cata_catch.h"
#include "domains/systems/coordinates.h"
#include "game.h"
#include "item.h"
#include "legacy_frontends/legacy_world_globals.h"
#include "domains/map/map.h"
#include "domains/systems/type_id.h"
#include "domains/items/item_combat_ops.h"

static const field_type_str_id field_fd_acid( "fd_acid" );

static const itype_id itype_acidbomb_test( "acidbomb_test" );

TEST_CASE( "throw_activation", "[item]" )
{
    item acid_bomb( itype_acidbomb_test, calendar::turn, item::default_charges_tag{}, &g->runtime() );

    SECTION( "acid_bomb_hits_ground" ) {
        ccb::domains::items::activate_thrown( acid_bomb,  tripoint_bub_ms::zero );
        get_map().get_field( tripoint_bub_ms::zero, field_fd_acid );
        CHECK( get_map().get_field( tripoint_bub_ms::zero, field_fd_acid ) != nullptr );
    }
}
