#include <set>

#include "domains/systems/calendar.h"
#include "cata_catch.h"
#include "domains/systems/coordinates.h"
#include "item.h"
#include "legacy_frontends/legacy_world_globals.h"
#include "domains/map/map.h"
#include "domains/map/map_helpers.h"
#include "domains/map/map_scale_constants.h"
#include "domains/map/point.h"
#include "domains/systems/type_id.h"
#include "domains/map/map_items_ops.h"
#include "domains/map/map_world_ops.h"

static const itype_id itype_firecracker_act( "firecracker_act" );

TEST_CASE( "place_active_item_at_various_coordinates", "[item]" )
{
    clear_map( -OVERMAP_DEPTH, OVERMAP_HEIGHT );
    map &here = get_map();
    REQUIRE( here.get_submaps_with_active_items().empty() );
    // An arbitrary active item.
    item active( itype_firecracker_act, calendar::turn_zero, item::default_charges_tag() );
    active.activate();

    // For each space in a wide area place the item and check if the cache has been updated.
    int z = 0;
    for( int x = 0; x < MAPSIZE_X; ++x ) {
        for( int y = 0; y < MAPSIZE_Y; ++y ) {
            REQUIRE( here.i_at( tripoint_bub_ms{ x, y, z } ).empty() );
            CAPTURE( x, y, z );
            tripoint_abs_sm abs_loc = here.get_abs_sub() + tripoint( x / SEEX, y / SEEY, z );
            CAPTURE( abs_loc );
            REQUIRE( here.get_submaps_with_active_items().empty() );
            REQUIRE( here.get_submaps_with_active_items().find( abs_loc ) ==
                     here.get_submaps_with_active_items().end() );
            item &item_ref = here.add_item( tripoint_bub_ms( x, y, z ), active );
            ccb::domains::maps::update_submaps_with_active_items( here );
            REQUIRE( item_ref.active );
            REQUIRE_FALSE( here.get_submaps_with_active_items().empty() );
            REQUIRE( here.get_submaps_with_active_items().find( abs_loc ) !=
                     here.get_submaps_with_active_items().end() );
            REQUIRE_FALSE( here.i_at( tripoint_bub_ms{ x, y, z } ).empty() );
            here.i_clear( tripoint_bub_ms{ x, y, z } );
            ccb::domains::maps::process_items( here );
        }
    }
}
