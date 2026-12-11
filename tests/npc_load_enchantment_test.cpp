#include <cstdint>
#include <functional>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

#include "cata_catch.h"
#include "domains/systems/coordinates.h"
#include "domains/map/current_map.h"
#include "domains/systems/debug.h"
#include "domains/systems/flexbuffer_json.h"
#include "game.h"
#include "item.h"
#include "domains/items/item_location.h"
#include "domains/items/item_uid.h"
#include "domains/systems/json.h"
#include "domains/systems/json_loader.h"
#include "domains/map/map.h"
#include "domains/map/map_helpers.h"
#include "domains/map/map_selector.h"
#include "domains/npc/npc.h"
#include "domains/map/point.h"
#include "domains/systems/type_id.h"
#include "legacy_frontends/legacy_world_globals.h"

static const itype_id itype_hammer( "hammer" );

static const trait_id trait_TEST_ENCH_MUTATION( "TEST_ENCH_MUTATION" );

TEST_CASE( "npc_save_preserves_unresolved_activity_item_locations",
           "[npc][item_location][save][regression]" )
{
    clear_map_without_vision();
    map &here = get_map();
    const tripoint_bub_ms position( 60, 60, 0 );
    here.i_clear( position );
    item &target = here.add_item( position, item( itype_hammer ) );
    const int64_t target_uid = target.uid().get_value();
    std::ostringstream saved_item;
    JsonOut item_out( saved_item );
    target.serialize( item_out );
    std::ostringstream saved_location;
    JsonOut location_out( saved_location );
    item_location( map_cursor( here, position ), &target ).serialize( location_out );
    here.i_clear( position );

    npc original;
    original.bind_world( &g->runtime() );
    original.randomize();
    original.set_pos_abs_only( here.get_abs( position ) );
    item_location pending;
    pending.deserialize( json_loader::from_string( saved_location.str() ).get_object(),
                         &g->runtime() );
    original.inventory_state().may_activity_occupancy_after_end_items_loc.push_back( pending );
    std::ostringstream saved_npc;
    const std::string errors = capture_debugmsg_during( [&]() {
        JsonOut npc_out( saved_npc );
        original.serialize( npc_out );
    } );
    INFO( errors );
    CHECK( errors.empty() );

    npc restored;
    restored.bind_world( &g->runtime() );
    restored.deserialize( json_loader::from_string( saved_npc.str() ).get_object() );
    item restored_item;
    restored_item.deserialize( json_loader::from_string( saved_item.str() ).get_object() );
    here.add_item( position, std::move( restored_item ) );
    REQUIRE( restored.inventory_state().may_activity_occupancy_after_end_items_loc.size() == 1 );
    REQUIRE( restored.inventory_state().may_activity_occupancy_after_end_items_loc.front() );
    CHECK( restored.inventory_state().may_activity_occupancy_after_end_items_loc.front()->uid().get_value() ==
           target_uid );
    REQUIRE( pending );
    CHECK( pending->uid().get_value() == target_uid );
}

