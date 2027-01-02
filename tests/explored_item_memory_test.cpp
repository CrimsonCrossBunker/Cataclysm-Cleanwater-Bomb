#include <algorithm>
#include <sstream>
#include <string>
#include <vector>

#include "avatar.h"
#include "cata_catch.h"
#include "domains/character/player_session_state.h"
#include "domains/items/explored_item_memory.h"
#include "domains/items/item_location.h"
#include "domains/map/coordinate_conversions.h"
#include "domains/map/map.h"
#include "domains/map/map_helpers.h"
#include "domains/map/map_selector.h"
#include "domains/map/map_vision_ops.h"
#include "domains/map/point.h"
#include "domains/map/submap.h"
#include "domains/systems/calendar.h"
#include "domains/systems/coordinates.h"
#include "domains/systems/flexbuffer_json.h"
#include "domains/systems/json.h"
#include "domains/systems/json_loader.h"
#include "domains/systems/type_id.h"
#include "item.h"
#include "legacy_frontends/legacy_world_globals.h"
#include "legacy_frontends/menus/surroundings_menu.h"
#include "legacy_frontends/uistate.h"
#include "map_helpers_tests.h"
#include "options_helpers.h"
#include "player_helpers.h"

namespace
{
const ter_str_id ter_t_floor( "t_floor" );
const ter_str_id ter_t_wall( "t_wall" );
const furn_str_id furn_f_cupboard( "f_cupboard" );
const itype_id itype_wrench( "wrench" );
const itype_id itype_hammer( "hammer" );
const itype_id itype_welder( "welder" );
} // namespace

TEST_CASE( "explored_item_memory_tracks_visible_items_and_integrates_with_surroundings_and_overmap",
           "[items][map_memory][overmap]" )
{
    clear_avatar();
    clear_map_without_vision();
    build_test_map( ter_t_floor.id() );
    set_time_to_day();

    avatar &you = get_avatar();
    map &here = get_map();
    ccb::domains::character::clear_map_memory( you );
    uistate.list_item_filter.clear();
    uistate.list_item_filter_active = false;

    const tripoint_bub_ms player_pos( 60, 60, 0 );
    const tripoint_bub_ms item_pos( 64, 60, 0 );
    you.setpos( here, player_pos );

    here.add_item_or_charges( item_pos, item( itype_wrench, calendar::turn_zero ) );
    here.add_item_or_charges( item_pos, item( itype_wrench, calendar::turn_zero ) );
    here.add_item_or_charges( item_pos, item( itype_welder, calendar::turn_zero ) );

    ccb::domains::items::refresh_visible_explored_items( you, here );
    const tripoint_abs_ms abs_item_pos = here.get_abs( item_pos );
    REQUIRE( ccb::domains::items::has_explored_items_at( you, abs_item_pos ) );

    // Block line-of-sight between player and item_pos with a solid wall.
    for( int dy = -3; dy <= 3; ++dy ) {
        here.ter_set( tripoint_bub_ms( 62, 60 + dy, 0 ), ter_t_wall );
    }
    here.invalidate_map_cache( 0 );
    ccb::domains::maps::build_map_cache( here, 0, true );
    here.update_visibility_cache( 0 );
    REQUIRE_FALSE( you.sees( here, item_pos ) );

    // V-menu item_tab_data surfaces out-of-sight explored items in remembered_stacks.
    {
        item_tab_data tab;
        tab.init( you, here );
        CHECK( tab.remembered_stacks.size() == 2 );
        CHECK( tab.filtered_list.size() == 2 );

        uistate.list_item_filter = "wrench";
        uistate.list_item_filter_active = true;
        item_tab_data filtered_tab;
        filtered_tab.init( you, here );
        REQUIRE( filtered_tab.filtered_list.size() == 1 );
        CHECK( filtered_tab.remembered_stacks.count( filtered_tab.filtered_list.front() ) == 1 );
        CHECK( filtered_tab.filtered_list.front()->totalcount == 2 );
        REQUIRE( filtered_tab.get_selected_pos().has_value() );
        CHECK( *filtered_tab.get_selected_pos() == item_pos - player_pos );
        uistate.list_item_filter.clear();
        uistate.list_item_filter_active = false;
    }

    // Overmap search finds the OMT by item name and respects negative exclusions.
    const tripoint_abs_omt item_omt = project_to<coords::omt>( abs_item_pos );
    {
        const auto hits = ccb::domains::items::search_explored_items_overmap(
                              you, you.pos_abs_omt(), "wrench", 20 );
        REQUIRE( hits.size() == 1 );
        CHECK( hits.front().omt == item_omt );
        REQUIRE( hits.front().matched_items.size() == 1 );
        CHECK( hits.front().matched_items.front().type == itype_wrench );
        CHECK( hits.front().matched_items.front().count == 2 );

        const auto excluded = ccb::domains::items::search_explored_items_overmap(
                                  you, you.pos_abs_omt(), "wrench,-wrench", 20 );
        CHECK( excluded.empty() );
    }

    // Disabling EXPLORED_ITEM_SEARCH hides remembered results without crashing.
    {
        const override_option opt( "EXPLORED_ITEM_SEARCH", "false" );
        CHECK_FALSE( ccb::domains::items::has_explored_items_at( you, abs_item_pos ) );
        CHECK( ccb::domains::items::search_explored_items_overmap(
                   you, you.pos_abs_omt(), "wrench", 20 ).empty() );
        item_tab_data tab;
        tab.init( you, here );
        CHECK( tab.filtered_list.empty() );
    }

    // Re-opening sight after items are gone removes the stale memory entry.
    for( int dy = -3; dy <= 3; ++dy ) {
        here.ter_set( tripoint_bub_ms( 62, 60 + dy, 0 ), ter_t_floor );
    }
    here.i_clear( item_pos );
    here.invalidate_map_cache( 0 );
    ccb::domains::items::refresh_visible_explored_items( you, here );
    CHECK_FALSE( ccb::domains::items::has_explored_items_at( you, abs_item_pos ) );
    CHECK( ccb::domains::items::search_explored_items_overmap(
               you, you.pos_abs_omt(), "wrench", 20 ).empty() );
}

TEST_CASE( "explored_item_memory_respects_closed_container_adjacency_and_roundtrips_json",
           "[items][map_memory][save]" )
{
    clear_avatar();
    clear_map_without_vision();
    build_test_map( ter_t_floor.id() );
    set_time_to_day();

    avatar &you = get_avatar();
    map &here = get_map();
    ccb::domains::character::clear_map_memory( you );

    const tripoint_bub_ms far_pos( 60, 60, 0 );
    const tripoint_bub_ms cupboard_pos( 65, 60, 0 );
    const tripoint_bub_ms adj_pos( 64, 60, 0 );
    here.furn_set( cupboard_pos, furn_f_cupboard );
    here.add_item_or_charges( cupboard_pos, item( itype_hammer, calendar::turn_zero ) );
    const tripoint_abs_ms abs_cupboard = here.get_abs( cupboard_pos );

    // From 5 tiles away, closed CONTAINER hides items: must NOT X-ray its contents.
    you.setpos( here, far_pos );
    ccb::domains::items::refresh_visible_explored_items( you, here );
    CHECK_FALSE( ccb::domains::items::has_explored_items_at( you, abs_cupboard ) );

    // Standing adjacent reveals container contents and records them.
    you.setpos( here, adj_pos );
    ccb::domains::items::refresh_visible_explored_items( you, here );
    REQUIRE( ccb::domains::items::has_explored_items_at( you, abs_cupboard ) );

    // Stepping back to 5 tiles away (still in LOS, could_see_items == false) preserves memory!
    you.setpos( here, far_pos );
    ccb::domains::items::refresh_visible_explored_items( you, here );
    CHECK( ccb::domains::items::has_explored_items_at( you, abs_cupboard ) );

    // Also add a basement (-1 Z) explored item and verify dictionary JSON round-trip + cross-Z search.
    ccb::domains::items::ExploredItemMemory &mem =
        *ccb::domains::character::player_session( you ).explored_items;
    const tripoint_abs_ms basement_pos = abs_cupboard + tripoint( 48, 24, -1 );
    mem.set_tile_items( basement_pos, { { itype_welder, 1 } } );

    std::ostringstream os;
    JsonOut jsout( os );
    jsout.start_object();
    mem.serialize( jsout );
    jsout.end_object();

    JsonValue parsed = json_loader::from_string( os.str() );
    JsonObject jo = parsed.get_object();
    ccb::domains::items::ExploredItemMemory restored;
    restored.deserialize( jo );

    CHECK( restored.has_tile( abs_cupboard ) );
    CHECK( restored.has_tile( basement_pos ) );
    *ccb::domains::character::player_session( you ).explored_items = restored;

    const auto basement_hits = ccb::domains::items::search_explored_items_overmap(
                                   you, you.pos_abs_omt(), "welder", 20 );
    REQUIRE( basement_hits.size() == 1 );
    CHECK( basement_hits.front().omt == project_to<coords::omt>( basement_pos ) );
    CHECK( basement_hits.front().omt.z() == -1 );

    // Standing adjacent to the emptied cupboard clears its memory cleanly.
    here.i_clear( cupboard_pos );
    you.setpos( here, adj_pos );
    ccb::domains::items::refresh_visible_explored_items( you, here );
    CHECK_FALSE( ccb::domains::items::has_explored_items_at( you, abs_cupboard ) );
    ccb::domains::character::clear_map_memory( you );
}

TEST_CASE( "update_map_memory_incrementally_tracks_explored_items_via_dirty_cache",
           "[items][map_memory]" )
{
    clear_avatar();
    clear_map_without_vision();
    build_test_map( ter_t_floor.id() );
    set_time_to_day();

    avatar &you = get_avatar();
    map &here = get_map();
    ccb::domains::character::clear_map_memory( you );

    const tripoint_bub_ms start_pos( 60, 60, 0 );
    const tripoint_bub_ms item_pos( 63, 60, 0 );
    const tripoint_bub_ms cupboard_pos( 66, 60, 0 );
    const tripoint_bub_ms uniform_probe( 24, 24, 0 );
    you.setpos( here, start_pos );

    // Uniform submap in open FOV must stay uniform (read-only observation).
    submap *const uniform_sm = here.get_submap_at( uniform_probe );
    REQUIRE( uniform_sm != nullptr );
    uniform_sm->make_uniform( ter_t_floor.id() );
    REQUIRE( uniform_sm->is_uniform() );

    // When EXPLORED_ITEM_SEARCH starts false, dirty bits stay unsynced until enabled.
    here.add_item_or_charges( item_pos, item( itype_wrench, calendar::turn_zero ) );
    const tripoint_abs_ms abs_item_pos = here.get_abs( item_pos );
    {
        const override_option opt( "EXPLORED_ITEM_SEARCH", "false" );
        ccb::domains::maps::update_map_memory( here, you );
        CHECK( ccb::domains::maps::memory_cache_itm_is_dirty( here, item_pos ) );
    }

    // Enabling the option without moving triggers an immediate dirty-tile sync.
    ccb::domains::maps::update_map_memory( here, you );
    CHECK_FALSE( ccb::domains::maps::memory_cache_itm_is_dirty( here, item_pos ) );
    CHECK( ccb::domains::items::has_explored_items_at( you, abs_item_pos ) );
    CHECK( uniform_sm->is_uniform() );

    // Adding another item to an already-clean visible tile re-dirties only that tile and updates count.
    here.add_item_or_charges( item_pos, item( itype_welder, calendar::turn_zero ) );
    CHECK( ccb::domains::maps::memory_cache_itm_is_dirty( here, item_pos ) );
    ccb::domains::maps::update_map_memory( here, you );
    CHECK_FALSE( ccb::domains::maps::memory_cache_itm_is_dirty( here, item_pos ) );
    {
        const auto entries = ccb::domains::items::query_explored_items_in_radius(
                                 you, here.get_abs( start_pos ), 10 );
        REQUIRE( entries.size() == 1 );
        CHECK( entries.front().items.size() == 2 );
    }

    // Removing via item_location/map_cursor re-dirties and updates explored item memory.
    {
        map_stack stk = here.i_at( item_pos );
        REQUIRE( stk.size() == 2 );
        item_location loc( map_cursor( here, item_pos ), &*stk.begin() );
        loc.remove_item();
    }
    CHECK( ccb::domains::maps::memory_cache_itm_is_dirty( here, item_pos ) );
    ccb::domains::maps::update_map_memory( here, you );
    {
        const auto entries = ccb::domains::items::query_explored_items_in_radius(
                                 you, here.get_abs( start_pos ), 10 );
        REQUIRE( entries.size() == 1 );
        CHECK( entries.front().items.size() == 1 );
    }

    // Step-by-step walk toward a closed CONTAINER via update_map_memory (3x3 adjacency probe).
    here.furn_set( cupboard_pos, furn_f_cupboard );
    here.add_item_or_charges( cupboard_pos, item( itype_hammer, calendar::turn_zero ) );
    const tripoint_abs_ms abs_cupboard = here.get_abs( cupboard_pos );
    ccb::domains::maps::update_map_memory( here, you );
    CHECK_FALSE( ccb::domains::items::has_explored_items_at( you, abs_cupboard ) );

    for( int x = 61; x <= 64; ++x ) {
        you.setpos( here, tripoint_bub_ms( x, 60, 0 ) );
        ccb::domains::maps::update_map_memory( here, you );
        CHECK_FALSE( ccb::domains::items::has_explored_items_at( you, abs_cupboard ) );
    }

    // Stepping to x=65 (adjacent to cupboard at x=66) reveals and records hammer.
    you.setpos( here, tripoint_bub_ms( 65, 60, 0 ) );
    ccb::domains::maps::update_map_memory( here, you );
    CHECK( ccb::domains::items::has_explored_items_at( you, abs_cupboard ) );

    // Stepping back away preserves memory; emptying and re-approaching clears it.
    you.setpos( here, start_pos );
    ccb::domains::maps::update_map_memory( here, you );
    CHECK( ccb::domains::items::has_explored_items_at( you, abs_cupboard ) );

    here.i_clear( cupboard_pos );
    ccb::domains::maps::update_map_memory( here, you );
    // Still 6 tiles away from closed cupboard: cannot see inside yet, so memory stays until adjacent.
    CHECK( ccb::domains::items::has_explored_items_at( you, abs_cupboard ) );

    you.setpos( here, tripoint_bub_ms( 65, 60, 0 ) );
    ccb::domains::maps::update_map_memory( here, you );
    CHECK_FALSE( ccb::domains::items::has_explored_items_at( you, abs_cupboard ) );

    ccb::domains::character::clear_map_memory( you );
}
