#include <algorithm>
#include <cstddef>
#include <map>
#include <string>
#include <utility>
#include <vector>

#include "avatar.h"
#include "cata_catch.h"
#include "domains/items/advanced_inv_area.h"
#include "domains/items/advanced_inv_listitem.h"
#include "domains/items/item_location.h"
#include "domains/map/map.h"
#include "domains/map/map_helpers.h"
#include "domains/systems/calendar.h"
#include "domains/systems/cata_scope_helpers.h"
#include "domains/systems/coordinates.h"
#include "domains/systems/type_id.h"
#include "item.h"
#include "legacy_frontends/curses/cursesdef.h"
#include "legacy_frontends/curses/cursesport.h"
#include "legacy_frontends/legacy_world_globals.h"
#include "legacy_frontends/menus/advanced_inv.h"
#include "legacy_frontends/menus/advanced_inv_pane.h"
#include "legacy_frontends/output.h"
#include "legacy_frontends/uistate.h"
#include "player_helpers.h"

namespace
{

const itype_id itype_debug_backpack( "debug_backpack" );
const itype_id itype_knife_combat( "knife_combat" );

const std::map<aim_location, const std::string> loc_action {
    { aim_location::AIM_INVENTORY, "ITEMS_INVENTORY" },
    { aim_location::AIM_CENTER, "ITEMS_CE" },
    { aim_location::AIM_NORTHEAST, "ITEMS_NE" },
    { aim_location::AIM_ALL, "ITEMS_AROUND" }
};

void recalc_panes( advanced_inventory &advinv )
{
    advinv.recalc_pane( advanced_inventory::side::left );
    advinv.recalc_pane( advanced_inventory::side::right );
}

void init_panes( advanced_inventory &advinv, aim_location sloc, aim_location dloc )
{
    advanced_inventory::side src = advinv.get_src();
    if( advinv.get_pane( src ).get_area() != dloc ) {
        advinv.process_action( loc_action.at( dloc ) );
        REQUIRE( advinv.get_pane( src ).get_area() == dloc );
    }
    advinv.process_action( "TOGGLE_TAB" );
    src = advinv.get_src();
    if( advinv.get_pane( src ).get_area() != sloc ) {
        advinv.process_action( loc_action.at( sloc ) );
        REQUIRE( advinv.get_pane( src ).get_area() == sloc );
    }
    recalc_panes( advinv );
}

item make_named_knife( const std::string &name )
{
    item it( itype_knife_combat, calendar::turn );
    it.set_var( "name", name );
    return it;
}

std::string cur_item_name( advanced_inventory_pane &pane )
{
    advanced_inv_listitem *cur = pane.get_cur_item_ptr();
    REQUIRE( cur != nullptr );
    REQUIRE_FALSE( cur->items.empty() );
    return cur->items.front()->type_name( 1 );
}

void do_move_and_recalc( advanced_inventory &advinv )
{
    avatar &you = get_avatar();
    advinv.process_action( "MOVE_SINGLE_ITEM" );
    process_activity( you );
    REQUIRE_FALSE( you.mind().activity );
    recalc_panes( advinv );
}

} // namespace

TEST_CASE( "AIM_cursor_follows_next_item_when_rows_above_split",
           "[items][advanced_inv][activity]" )
{
    clear_avatar();
    clear_map_without_vision();
    restore_on_out_of_scope<advanced_inv_save_state> restore( uistate.transfer_save );
    on_out_of_scope reset_menu( []() {
        get_avatar().cancel_activity();
        uistate.open_menu = nullptr;
        cancel_aim_processing();
    } );

    avatar &you = get_avatar();
    map &here = get_map();
    REQUIRE( you.wear_item( item( itype_debug_backpack ) ) );
    const tripoint_bub_ms ne_pos = you.pos_bub() + tripoint_rel_ms::north_east;

    here.add_item( ne_pos, make_named_knife( "01_stack_a" ) );
    item &split_a = here.add_item( ne_pos, make_named_knife( "01_stack_a" ) );
    here.add_item( ne_pos, make_named_knife( "02_stack_b" ) );
    item &split_b = here.add_item( ne_pos, make_named_knife( "02_stack_b" ) );
    here.add_item( ne_pos, make_named_knife( "03_move_me" ) );
    here.add_item( ne_pos, make_named_knife( "04_next_item" ) );

    advanced_inventory advinv;
    advinv.init();
    init_panes( advinv, AIM_ALL, AIM_INVENTORY );
    advanced_inventory_pane &spane = advinv.get_pane( advinv.get_src() );
    spane.sortby = SORTBY_NAME;
    recalc_panes( advinv );

    REQUIRE( spane.items.size() == 4 );
    spane.index = 2;
    REQUIRE( cur_item_name( spane ) == "03_move_me" );

    advinv.process_action( "MOVE_SINGLE_ITEM" );
    process_activity( you );
    REQUIRE_FALSE( you.mind().activity );

    // Split both stacks above the moved row so two new rows appear before 04_next_item.
    split_a.set_var( "split_marker", "1" );
    split_b.set_var( "split_marker", "1" );
    recalc_panes( advinv );

    REQUIRE( spane.items.size() == 5 );
    CHECK( spane.index == 4 );
    CHECK( cur_item_name( spane ) == "04_next_item" );
}

TEST_CASE( "AIM_cursor_advances_forward_then_upward_and_handles_partial_and_fallback",
           "[items][advanced_inv][activity]" )
{
    clear_avatar();
    clear_map_without_vision();
    restore_on_out_of_scope<advanced_inv_save_state> restore( uistate.transfer_save );
    on_out_of_scope reset_menu( []() {
        get_avatar().cancel_activity();
        uistate.open_menu = nullptr;
        cancel_aim_processing();
    } );

    avatar &you = get_avatar();
    map &here = get_map();
    REQUIRE( you.wear_item( item( itype_debug_backpack ) ) );
    const tripoint_bub_ms pos = you.pos_bub();

    SECTION( "moving from middle drains forward then walks upward from tail" ) {
        here.add_item( pos, make_named_knife( "01_a" ) );
        here.add_item( pos, make_named_knife( "02_b" ) );
        here.add_item( pos, make_named_knife( "03_c" ) );
        here.add_item( pos, make_named_knife( "04_d" ) );

        advanced_inventory advinv;
        advinv.init();
        init_panes( advinv, AIM_CENTER, AIM_INVENTORY );
        advanced_inventory_pane &spane = advinv.get_pane( advinv.get_src() );
        spane.sortby = SORTBY_NAME;
        recalc_panes( advinv );

        spane.index = 2;
        REQUIRE( cur_item_name( spane ) == "03_c" );

        do_move_and_recalc( advinv );
        CHECK( cur_item_name( spane ) == "04_d" );

        do_move_and_recalc( advinv );
        CHECK( cur_item_name( spane ) == "02_b" );

        do_move_and_recalc( advinv );
        CHECK( cur_item_name( spane ) == "01_a" );
    }

    SECTION( "partial non-charge stack move keeps cursor on remaining stack" ) {
        here.add_item( pos, make_named_knife( "01_stack" ) );
        here.add_item( pos, make_named_knife( "01_stack" ) );
        here.add_item( pos, make_named_knife( "01_stack" ) );
        here.add_item( pos, make_named_knife( "02_after" ) );

        advanced_inventory advinv;
        advinv.init();
        init_panes( advinv, AIM_CENTER, AIM_INVENTORY );
        advanced_inventory_pane &spane = advinv.get_pane( advinv.get_src() );
        spane.sortby = SORTBY_NAME;
        recalc_panes( advinv );

        spane.index = 0;
        REQUIRE( spane.items[0].stacks == 3 );

        advinv.process_action( "MOVE_SINGLE_ITEM" );
        process_activity( you );
        REQUIRE_FALSE( you.mind().activity );
        here.add_item( pos, make_named_knife( "00_inserted" ) );
        recalc_panes( advinv );

        CHECK( spane.index == 1 );
        CHECK( cur_item_name( spane ) == "01_stack" );
        CHECK( spane.items[spane.index].stacks == 2 );
    }

    SECTION( "fallback target is used when next item disappears during move" ) {
        here.add_item( pos, make_named_knife( "01_prev" ) );
        here.add_item( pos, make_named_knife( "02_moved" ) );
        item &next_it = here.add_item( pos, make_named_knife( "03_gone" ) );

        advanced_inventory advinv;
        advinv.init();
        init_panes( advinv, AIM_CENTER, AIM_INVENTORY );
        advanced_inventory_pane &spane = advinv.get_pane( advinv.get_src() );
        spane.sortby = SORTBY_NAME;
        recalc_panes( advinv );

        spane.index = 1;
        REQUIRE( cur_item_name( spane ) == "02_moved" );

        advinv.process_action( "MOVE_SINGLE_ITEM" );
        process_activity( you );
        REQUIRE_FALSE( you.mind().activity );
        here.i_rem( pos, &next_it );
        recalc_panes( advinv );

        CHECK( cur_item_name( spane ) == "01_prev" );
        CHECK_FALSE( spane.target_item_after_recalc );
        CHECK_FALSE( spane.fallback_target_item_after_recalc );
    }
}

TEST_CASE( "AIM_only_active_pane_highlights_selected_row",
           "[items][advanced_inv][ui]" )
{
    clear_avatar();
    clear_map_without_vision();
    restore_on_out_of_scope<advanced_inv_save_state> restore( uistate.transfer_save );
    on_out_of_scope reset_menu( []() {
        get_avatar().cancel_activity();
        uistate.open_menu = nullptr;
        cancel_aim_processing();
    } );

    const restore_on_out_of_scope<int> restore_termx( TERMX );
    const restore_on_out_of_scope<int> restore_termy( TERMY );
    TERMX = 120;
    TERMY = 40;
    avatar &you = get_avatar();
    REQUIRE( you.wear_item( item( itype_debug_backpack ) ) );
    REQUIRE( you.i_add( make_named_knife( "inv_item" ) ) );
    get_map().add_item( you.pos_bub(), make_named_knife( "ground_item" ) );

    advanced_inventory advinv;
    advinv.init();
    init_panes( advinv, AIM_CENTER, AIM_INVENTORY );
    advinv.layout_windows();
    advinv.redraw_pane( advanced_inventory::side::left );
    advinv.redraw_pane( advanced_inventory::side::right );

#if !defined(TUI)
    const auto row_is_highlighted = []( const catacurses::window & w ) {
        const auto *win = static_cast<const cata_cursesport::WINDOW *>( w.get() );
        REQUIRE( win != nullptr );
        REQUIRE( win->line.size() > 6 );
        const auto &chars = win->line[6].chars;
        REQUIRE( chars.size() > 2 );
        const bool non_black_bg = chars[1].BG != catacurses::base_color::black;
        const bool has_arrows = chars[1].ch == ">" && chars[2].ch == ">";
        return std::pair<bool, bool> { non_black_bg, has_arrows };
    };

    const auto src_before = row_is_highlighted( advinv.get_pane( advinv.get_src() ).window );
    const auto dst_before = row_is_highlighted( advinv.get_pane( advinv.get_dest() ).window );
    CHECK( src_before.first );
    CHECK_FALSE( dst_before.first );
    CHECK_FALSE( dst_before.second );
    if( TERMX > 100 ) {
        CHECK( src_before.second );
    }

    advinv.process_action( "TOGGLE_TAB" );
    advinv.redraw_pane( advanced_inventory::side::left );
    advinv.redraw_pane( advanced_inventory::side::right );

    const auto src_after = row_is_highlighted( advinv.get_pane( advinv.get_src() ).window );
    const auto dst_after = row_is_highlighted( advinv.get_pane( advinv.get_dest() ).window );
    CHECK( src_after.first );
    CHECK_FALSE( dst_after.first );
    CHECK_FALSE( dst_after.second );
    if( TERMX > 100 ) {
        CHECK( src_after.second );
    }
#endif
}

TEST_CASE( "item_stacks_with_ignores_unordered_item_vars_bucket_order",
           "[items][stacking]" )
{
    item a( itype_knife_combat, calendar::turn );
    item b( itype_knife_combat, calendar::turn );

    const std::vector<std::pair<std::string, std::string>> keys = {
        { "alpha", "1" },
        { "beta", "2" },
        { "gamma", "3" },
        { "delta", "4" },
        { "epsilon", "5" },
        { "zeta", "6" }
    };

    for( const auto &kv : keys ) {
        a.set_var( kv.first, kv.second );
    }
    a.set_var( "shot_counter", 10 );

    for( int i = 0; i < 48; ++i ) {
        b.set_var( "tmp_rehash_" + std::to_string( i ), i );
    }
    for( int i = 0; i < 48; ++i ) {
        b.erase_var( "tmp_rehash_" + std::to_string( i ) );
    }
    for( auto it = keys.rbegin(); it != keys.rend(); ++it ) {
        b.set_var( it->first, it->second );
    }
    b.set_var( "shot_counter", 25 );

    CHECK( a.stacks_with( b ) );
    CHECK( b.stacks_with( a ) );

    b.set_var( "gamma", "different" );
    CHECK_FALSE( a.stacks_with( b ) );
    CHECK_FALSE( b.stacks_with( a ) );
}

TEST_CASE( "AIM_cursor_does_not_skip_row_when_redrawn_during_move_activity",
           "[items][advanced_inv][activity]" )
{
    clear_avatar();
    clear_map_without_vision();
    restore_on_out_of_scope<advanced_inv_save_state> restore( uistate.transfer_save );
    on_out_of_scope reset_menu( []() {
        get_avatar().cancel_activity();
        uistate.open_menu = nullptr;
        cancel_aim_processing();
    } );
    const restore_on_out_of_scope<int> restore_termx( TERMX );
    const restore_on_out_of_scope<int> restore_termy( TERMY );
    TERMX = 120;
    TERMY = 40;

    avatar &you = get_avatar();
    map &here = get_map();
    REQUIRE( you.wear_item( item( itype_debug_backpack ) ) );
    const tripoint_bub_ms pos = you.pos_bub();
    here.add_item( pos, make_named_knife( "01_a" ) );
    here.add_item( pos, make_named_knife( "02_b" ) );
    here.add_item( pos, make_named_knife( "03_c" ) );
    here.add_item( pos, make_named_knife( "04_d" ) );

    advanced_inventory advinv;
    advinv.init();
    init_panes( advinv, AIM_CENTER, AIM_INVENTORY );
    advinv.layout_windows();
    advanced_inventory_pane &spane = advinv.get_pane( advinv.get_src() );
    spane.sortby = SORTBY_NAME;
    recalc_panes( advinv );
    spane.index = 0;
    REQUIRE( cur_item_name( spane ) == "01_a" );

    SECTION( "mid-activity redraw does not consume target or skip a row" ) {
        advinv.process_action( "MOVE_SINGLE_ITEM" );
        REQUIRE( you.mind().activity );
        advinv.redraw_pane( advanced_inventory::side::left );
        advinv.redraw_pane( advanced_inventory::side::right );
        CHECK( spane.index == 0 );
        CHECK( spane.target_item_after_recalc );
        CHECK( spane.expected_removed_item_after_recalc );

        process_activity( you );
        REQUIRE_FALSE( you.mind().activity );
        advinv.redraw_pane( advanced_inventory::side::left );
        advinv.redraw_pane( advanced_inventory::side::right );
        CHECK( spane.index == 0 );
        CHECK( cur_item_name( spane ) == "02_b" );
        CHECK_FALSE( spane.target_item_after_recalc );
        CHECK_FALSE( spane.fallback_target_item_after_recalc );
        CHECK_FALSE( spane.expected_removed_item_after_recalc );
    }

    SECTION( "cancelled move keeps cursor on the unmoved item" ) {
        advinv.process_action( "MOVE_SINGLE_ITEM" );
        REQUIRE( you.mind().activity );
        you.cancel_activity();
        recalc_panes( advinv );
        CHECK( spane.index == 0 );
        CHECK( cur_item_name( spane ) == "01_a" );
        CHECK_FALSE( spane.target_item_after_recalc );
        CHECK_FALSE( spane.fallback_target_item_after_recalc );
        CHECK_FALSE( spane.expected_removed_item_after_recalc );
    }
}
