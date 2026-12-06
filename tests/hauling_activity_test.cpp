#include <vector>

#include "activities/activity_actor_definitions.h"
#include "avatar.h"
#include "domains/systems/calendar.h"
#include "cata_catch.h"
#include "domains/systems/cata_scope_helpers.h"
#include "domains/systems/debug.h"
#include "item.h"
#include "domains/items/item_location.h"
#include "legacy_frontends/legacy_world_globals.h"
#include "domains/map/map.h"
#include "domains/map/map_helpers.h"
#include "domains/map/map_iterator.h"
#include "activities/player_activity.h"
#include "player_helpers.h"
#include "domains/map/point.h"
#include "domains/systems/type_id.h"
#include "domains/character/char_inventory_ops.h"
#include "domains/map/map_items_ops.h"

static const itype_id itype_test_rock( "test_rock" );

TEST_CASE( "hauling_keeps_one_location_per_item", "[activity][hauling]" )
{
    clear_avatar();
    clear_map_without_vision();
    avatar &you = get_avatar();
    map &here = get_map();
    restore_on_out_of_scope restore_haul_list( you.inventory_state().haul_list );
    const tripoint_bub_ms pos = you.pos_bub();
    item &rock = here.add_item_or_charges( pos, item( itype_test_rock, calendar::turn ) );
    const item_location location( map_cursor( here, pos ), &rock );

    you.inventory_state().haul_list = { location, location };
    CHECK_FALSE( ccb::domains::character::trim_haul_list( you,  ccb::domains::maps::get_haulable_items( here,  pos ) ) );
    REQUIRE( you.inventory_state().haul_list.size() == 1 );
    CHECK( you.inventory_state().haul_list.front() == location );
}

TEST_CASE( "autohauling_skips_a_target_already_moved", "[activity][hauling]" )
{
    clear_avatar();
    clear_map_without_vision();
    avatar &you = get_avatar();
    map &here = get_map();
    restore_on_out_of_scope restore_haul_list( you.inventory_state().haul_list );
    const tripoint_bub_ms dest = you.pos_bub();
    const tripoint_bub_ms src = dest + tripoint_rel_ms::west;
    item &rock = here.add_item_or_charges( src, item( itype_test_rock, calendar::turn ) );
    const item_location location( map_cursor( here, src ), &rock );

    you.inventory_state().haul_list.clear();
    you.set_moves( 100000 );
    player_activity activity( move_items_activity_actor( { location, location }, { 0, 0 },
            false, tripoint_rel_ms::zero, true ) );
    CHECK( capture_debugmsg_during( [&]() {
        activity.do_turn( you );
    } ).empty() );
    CHECK( ccb::domains::maps::get_haulable_items( here,  src ).empty() );
    CHECK( ccb::domains::maps::get_haulable_items( here,  dest ).size() == 1 );
}
