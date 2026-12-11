#include "domains/systems/enums.h"
#include <algorithm>
#include <climits>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <initializer_list>
#include <list>
#include <map>
#include <optional>
#include <string>
#include <utility>
#include <vector>
#include "activities/activity_actor_definitions.h"
#include "legacy_frontends/menus/advanced_inv.h"
#include "domains/items/advanced_inv_area.h"
#include "domains/items/advanced_inv_listitem.h"
#include "legacy_frontends/menus/advanced_inv_pane.h"
#include "avatar.h"
#include "domains/systems/calendar.h"
#include "cata_catch.h"
#include "domains/systems/cata_scope_helpers.h"
#include "domains/character/character_attire.h"
#include "domains/systems/coordinates.h"
#include "legacy_frontends/menus/inventory_ui.h"
#include "item.h"
#include "domains/items/item_location.h"
#include "domains/items/itype.h"
#include "legacy_frontends/legacy_world_globals.h"
#include "domains/map/map.h"
#include "domains/map/map_helpers.h"
#include "domains/map/map_selector.h"
#include "options_helpers.h"
#include "player_helpers.h"
#include "domains/items/pocket_type.h"
#include "domains/systems/ret_val.h"
#include "domains/systems/rng.h"
#include "domains/systems/type_id.h"
#include "legacy_frontends/uistate.h"
#include "domains/systems/units.h"
#include "domains/character/char_combat_ops.h"
#include "domains/character/char_inventory_ops.h"
#include "domains/items/item_combat_ops.h"
#include "domains/items/item_crafting_ops.h"
#include "domains/items/item_firearm_ops.h"
#include "domains/items/item_pockets_ops.h"
#include "domains/items/item_reload.h"
#include "domains/map/map_items_ops.h"


static const itype_id itype_9mm( "9mm" );
static const itype_id itype_backpack( "backpack" );
static const itype_id itype_bag_plastic( "bag_plastic" );
static const itype_id itype_debug_backpack( "debug_backpack" );
static const itype_id itype_glockmag( "glockmag" );
static const itype_id itype_knife_combat( "knife_combat" );
static const itype_id itype_salt( "salt" );
static const itype_id itype_steel_chunk( "steel_chunk" );
static const itype_id itype_test_9mm_ammo( "test_9mm_ammo" );
static const itype_id itype_test_heavy_debug_backpack( "test_heavy_debug_backpack" );
static const itype_id itype_water_clean( "water_clean" );

TEST_CASE( "AIM_quantity_counts_items_not_internal_charges", "[items][advanced_inv][stacking]" )
{
    const override_option measure_prefix( "MEASURE_PREFIX", "count" );
    clear_avatar();
    clear_map_without_vision();
    avatar &you = get_avatar();
    map &here = get_map();
    const tripoint_bub_ms pos = you.pos_bub();
    const itype_id type = GENERATE( itype_test_9mm_ammo, itype_steel_chunk,
                                    itype_knife_combat );
    item specimen( type, calendar::turn );
    if( specimen.count_by_charges() ) {
        specimen.charges = 5000;
    }
    item &stored = here.add_item( pos, specimen );
    const item_location loc( map_cursor( here, pos ), &stored );
    const int expected = specimen.count_by_charges() ? 5000 : 1;
    advanced_inv_listitem single( loc, 0, 1, AIM_CENTER, false );
    advanced_inv_listitem grouped( std::vector<item_location> {loc}, 0, AIM_CENTER, false );
    CHECK( single.amount == expected );
    CHECK( grouped.amount == expected );
    CHECK( single.stacks == 1 );
    CHECK( single.weight == stored.weight() );
    CHECK( single.volume == stored.volume() );
    if( specimen.count_by_charges() ) {
        CHECK( stored.display_name( 1, true, false ).find( "5000" ) == std::string::npos );
        inventory_selector_preset preset;
        inventory_entry entry( std::vector<item_location> {loc} );
        CHECK( preset.get_cell_text( entry, 0 ) == ccb::domains::items::display_name_with_count( stored,  expected, true ) );
        CHECK( stored.display_name() == stored.display_name( 1, false, false ) +
               " (" + type->item_measure_prefix( expected ) + ")" );
        CHECK( ccb::domains::items::display_name_with_count( stored,  300000 ).find( "300000" ) != std::string::npos );
        item &extra = here.add_item( pos, item( type, calendar::turn, 7 ) );
        const item_location extra_loc( map_cursor( here, pos ), &extra );
        inventory_entry multiple( std::vector<item_location> {loc, extra_loc} );
        CHECK( preset.get_cell_text( multiple, 0 ) == ccb::domains::items::display_name_with_count( stored,  5007, true ) );
    }
}

TEST_CASE( "quantity_format_preserves_loaded_ammunition", "[items][advanced_inv][stacking]" )
{
    item magazine( itype_glockmag );
    magazine.ammo_set( itype_9mm, 10 );
    REQUIRE_FALSE( magazine.count_by_charges() );
    CHECK( magazine.display_name( 1, true, false ) == magazine.display_name( 1, true ) );
    CHECK( magazine.count() == 1 );
}

TEST_CASE( "quantity_name_respects_measure_prefix_options", "[items][advanced_inv][stacking]" )
{
    const std::string prefix_mode = GENERATE( "count", "unit", "both" );
    const override_option measure_prefix( "MEASURE_PREFIX", prefix_mode );
    for( const itype_id &id : {
             itype_salt, itype_water_clean,
             itype_steel_chunk, itype_test_9mm_ammo
         } ) {
        item resource( id, calendar::turn, 123 );
        REQUIRE( resource.count_by_charges() );
        for( const unsigned int quantity : {
                 1U, 123U
             } ) {
            CAPTURE( prefix_mode, id, quantity );
            CHECK( ccb::domains::items::display_name_with_count( resource,  quantity ) ==
                   resource.display_name( quantity, false, false ) + " (" +
                   resource.type->item_measure_prefix( quantity ) + ")" );
            if( prefix_mode == "count" ) {
                CHECK( ccb::domains::items::display_name_with_count( resource,  quantity ) ==
                       resource.display_name( quantity, false, false ) + " (" +
                       std::to_string( quantity ) + ")" );
            }
        }
    }
}

TEST_CASE( "quantity_name_distinguishes_merged_and_separate_items",
           "[items][advanced_inv][stacking]" )
{
    for( const itype_id &id : {
             itype_salt, itype_water_clean,
             itype_steel_chunk, itype_test_9mm_ammo
         } ) {
        item resource( id, calendar::turn, 123 );
        REQUIRE( resource.count_by_charges() );
        CHECK( ccb::domains::items::display_name_with_count( resource,  123 ) ==
               resource.display_name( 123, false, false ) + " (" +
               resource.type->item_measure_prefix( 123 ) + ")" );
        CHECK( ccb::domains::items::display_name_with_count( resource,  1 ) ==
               resource.display_name( 1, false, false ) + " (" +
               resource.type->item_measure_prefix( 1 ) + ")" );
    }
    item knife( itype_knife_combat );
    REQUIRE_FALSE( knife.count_by_charges() );
    CHECK( ccb::domains::items::display_name_with_count( knife,  123 ) ==
           "123 " + knife.display_name( 123 ) );
    CHECK( ccb::domains::items::display_name_with_count( knife,  1 ) == knife.display_name() );

    item magazine( itype_glockmag );
    magazine.ammo_set( itype_9mm, 10 );
    CHECK( ccb::domains::items::display_name_with_count( magazine,  2 ) == "2 " + magazine.display_name( 2 ) );
}

/*
    --------- AIM testing ----------
    TODO: add more tests
    To setup the panes, call @ref init_panes with the source and destination @ref aim_location you want to test.
    After any changes to the items (spawning in) call @ref recalc_panes.
*/

// the required action to select desired location
static const std::map<aim_location, const std::string> loc_action {
    {aim_location::AIM_INVENTORY, "ITEMS_INVENTORY"},
    {aim_location::AIM_SOUTHWEST, "ITEMS_SW"},
    {aim_location::AIM_SOUTH, "ITEMS_S"},
    {aim_location::AIM_SOUTHEAST, "ITEMS_SE"},
    {aim_location::AIM_WEST, "ITEMS_W"},
    {aim_location::AIM_CENTER, "ITEMS_CE"},
    {aim_location::AIM_EAST, "ITEMS_E"},
    {aim_location::AIM_NORTHWEST, "ITEMS_NW"},
    {aim_location::AIM_NORTH, "ITEMS_N"},
    {aim_location::AIM_NORTHEAST, "ITEMS_NE"},
    {aim_location::AIM_DRAGGED, "ITEMS_DRAGGED_CONTAINER"},
    {aim_location::AIM_ALL, "ITEMS_AROUND"},
    {aim_location::AIM_CONTAINER, "ITEMS_CONTAINER"},
    {aim_location::AIM_PARENT, "ITEMS_PARENT"},
    {aim_location::AIM_WORN, "ITEMS_WORN"}
};


// recalc when anything in the panels changes (item added etc.)
static void recalc_panes( advanced_inventory &advinv )
{
    advinv.recalc_pane( advanced_inventory::side::left );
    advinv.recalc_pane( advanced_inventory::side::right );
}

static void init_panes( advanced_inventory &advinv, aim_location sloc,
                        aim_location dloc )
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

static void do_activity( advanced_inventory &advinv, const std::string &activity )
{
    avatar &u = get_avatar();
    advinv.process_action( activity );
    process_activity( u );
    REQUIRE_FALSE( u.mind().activity );
    recalc_panes( advinv );
}

TEST_CASE( "advanced_inventory_keeps_source_pane_after_moving_one_item",
           "[items][advanced_inv][activity]" )
{
    clear_avatar();
    clear_map();
    restore_on_out_of_scope<advanced_inv_save_state> restore( uistate.transfer_save );
    on_out_of_scope reset_menu( []() {
        uistate.open_menu = nullptr;
        cancel_aim_processing();
    } );
    avatar &you = get_avatar();
    REQUIRE( you.wear_item( item( itype_backpack ) ) );
    get_map().add_item_or_charges( you.pos_bub(), item( itype_knife_combat ) );
    const bool source_left = GENERATE( false, true );
    uistate.transfer_save.active_left = !source_left;

    advanced_inventory advinv;
    advinv.init();
    init_panes( advinv, AIM_CENTER, AIM_INVENTORY );
    REQUIRE( advinv.get_pane( advinv.get_src() ).get_area() == AIM_CENTER );
    do_activity( advinv, "MOVE_SINGLE_ITEM" );
    REQUIRE( you.has_amount( itype_knife_combat, 1 ) );

    advinv.init();
    CHECK( advinv.get_src() == ( source_left ? advanced_inventory::left :
                                 advanced_inventory::right ) );
}

TEST_CASE( "advanced_inventory_keeps_transfer_ui_but_hides_during_consumption",
           "[items][advanced_inv][activity][ui]" )
{
    clear_avatar();
    clear_map();
    restore_on_out_of_scope<advanced_inv_save_state> restore( uistate.transfer_save );
    on_out_of_scope reset_menu( []() {
        get_avatar().cancel_activity();
        uistate.open_menu = nullptr;
        cancel_aim_processing();
    } );
    avatar &you = get_avatar();
    REQUIRE( you.wear_item( item( itype_backpack ) ) );
    get_map().add_item_or_charges( you.pos_bub(), item( itype_knife_combat ) );

    advanced_inventory advinv;
    // Yield before reading input, with the real UI adaptor installed.
    you.set_moves( -1 );
    advinv.display();
    REQUIRE( advinv.is_visible() );
    init_panes( advinv, AIM_CENTER, AIM_INVENTORY );
    const advanced_inventory::side source = advinv.get_src();

    SECTION( "Moving items retains the UI and batch transfer progress" ) {
        advinv.process_action( "MOVE_SINGLE_ITEM" );
        REQUIRE( you.mind().activity );
        uistate.transfer_save.re_enter_move_all = aim_entry::MAP;
        advinv.hide_for_activity();
        CHECK( advinv.is_visible() );
        CHECK( advinv.get_src() == source );
        CHECK( uistate.transfer_save.exit_code == aim_exit::re_entry );
        CHECK( uistate.transfer_save.re_enter_move_all == aim_entry::MAP );
    }

    SECTION( "Consuming hides the UI before the consume menu can take over" ) {
        you.assign_activity( consume_activity_actor( item( itype_water_clean ) ) );
        REQUIRE( you.mind().activity );
        advinv.hide_for_activity();
        CHECK_FALSE( advinv.is_visible() );
        CHECK( advinv.get_src() == source );
        CHECK( uistate.transfer_save.re_enter_move_all == aim_entry::START );
    }
}

/* this should mirror what query_charges returns as max items when transferring to inventory */
static int u_carry_amount( item &it )
{
    int remaining = INT_MAX;
    avatar &player_character = get_avatar();

    ccb::domains::character::can_stash_partial( player_character,  it, remaining );
    int amount = INT_MAX - remaining;

    const units::mass unitweight = it.weight() / ( it.count_by_charges() ? it.charges : 1 );
    if( unitweight > 0_gram ) {
        const units::mass overburden_capacity = ccb::domains::character::max_pickup_capacity( player_character ) -
                                                player_character.weight_carried();

        // TODO: have it consider pocket weight_multiplier
        const int weightmax = overburden_capacity / unitweight;
        if( weightmax <= 0 ) {
            return 0;
        }
        amount = std::min( weightmax, amount );
    }
    return amount;
}

TEST_CASE( "AIM_unload_nested_container_from_container_view", "[items][advanced_inv]" )
{
    avatar &u = get_avatar();
    clear_avatar();
    clear_map_without_vision();

    // Give unloaded contents somewhere to go instead of dropping at the avatar's feet.
    u.inventory_state().worn.wear_item( u, item( itype_debug_backpack ), false, false );

    item inner_container( itype_bag_plastic );
    REQUIRE( inner_container.put_in( item( itype_test_9mm_ammo ),
                                     pocket_type::CONTAINER ).success() );
    item outer_container( itype_backpack );
    REQUIRE( outer_container.put_in( inner_container, pocket_type::CONTAINER ).success() );

    map &here = get_map();
    const tripoint_bub_ms pos = u.pos_bub();
    item &outer_on_map = here.add_item_or_charges( pos, outer_container );

    advanced_inventory advinv;
    advinv.init();
    init_panes( advinv, aim_location::AIM_CENTER, aim_location::AIM_INVENTORY );

    advanced_inventory_pane &spane = advinv.get_pane( advinv.get_src() );
    REQUIRE( spane.get_cur_item_ptr() );
    REQUIRE( spane.get_cur_item_ptr()->items.front().get_item() == &outer_on_map );

    advinv.process_action( "ITEMS_CONTAINER" );
    recalc_panes( advinv );

    REQUIRE( spane.get_area() == aim_location::AIM_CONTAINER );
    REQUIRE( spane.get_cur_item_ptr() );
    REQUIRE( spane.get_cur_item_ptr()->items.front()->typeId() == itype_bag_plastic );
    REQUIRE_FALSE( ccb::domains::items::empty_container( *(spane.get_cur_item_ptr()->items.front()) ) );

    advinv.process_action( "UNLOAD_CONTAINER" );
    REQUIRE( u.mind().activity );
    process_activity( u );

    REQUIRE_FALSE( u.mind().activity );
    REQUIRE( u.has_amount( itype_test_9mm_ammo, 1 ) );
    REQUIRE( ccb::domains::items::empty_container( *(outer_on_map.all_items_top().front()) ) );
}


TEST_CASE( "AIM_basic_move_items", "[items][advanced_inv]" )
{

    avatar &u = get_avatar();
    clear_avatar();
    clear_map_without_vision();
    advanced_inventory advinv;

    advinv.init();

    map &here = get_map();
    tripoint_bub_ms pos = u.pos_bub();

    item backpack( itype_backpack );
    item debug_heavy_backpack( itype_debug_backpack );
    item debug_backpack( itype_test_heavy_debug_backpack );
    item knife_combat( itype_knife_combat );
    item i_9mm_ammo( itype_test_9mm_ammo );

    SECTION( "from ground to inv" ) {
        init_panes( advinv, aim_location::AIM_CENTER, aim_location::AIM_INVENTORY );
        advanced_inventory::side src = advinv.get_src();
        advanced_inventory_pane &spane = advinv.get_pane( src );

        GIVEN( "a single item on the ground" ) {
            item &knife_combat_map = here.add_item_or_charges( pos, knife_combat );

            recalc_panes( advinv );
            REQUIRE_FALSE( here.i_at( pos ).empty() );
            REQUIRE_FALSE( advinv.get_pane( advinv.get_src() ).items.empty() );
            REQUIRE( spane.get_cur_item_ptr() );

            std::string knife_combat_uid = random_string( 10 );
            knife_combat_map.set_var( "uid", knife_combat_uid );

            GIVEN( "there is not enough space in the inventory" ) {
                REQUIRE_FALSE( ccb::domains::character::can_stash( u,  knife_combat_map ) );

                WHEN( "trying to move the item" ) {
                    THEN( "item does not get transferred" ) {
                        CHECK_FALSE( player_has_item_of_type( itype_knife_combat ) );
                    }

                    AND_THEN( "Item is still on the ground" ) {
                        CHECK_FALSE( spane.items.empty() );
                    }
                }
            }

            AND_GIVEN( "there is enough space in the inventory for some" ) {
                AND_GIVEN( "there is enough space in the inventory for some" ) {
                    u.inventory_state().worn.wear_item( u, backpack, false, false );
                    REQUIRE( ccb::domains::character::can_stash( u,  knife_combat_map ) );

                    WHEN( "trying to move the item" ) {
                        do_activity( advinv, "MOVE_SINGLE_ITEM" );

                        THEN( "item is in player inventory" ) {
                            CHECK( character_has_item_with_var_val( u, "uid",
                                                                    knife_combat_uid ) );
                        }

                        AND_THEN( "item is no longer on the ground" ) {
                            CHECK( spane.items.empty() );
                        }
                    }
                }
            }
        }

        GIVEN( "multiple items in stack on the ground" ) {
            GIVEN( "items are not charges" ) {
                const int limit = INT_MAX;
                int remaining_map = INT_MAX;
                const int map_count_limit = here.i_at( pos ).count_limit();
                const int map_volume_limit = here.i_at( pos ).amount_can_fit( knife_combat );
                const int expected_map_count = std::min( map_count_limit, map_volume_limit );
                item &knife_combat_map = here.add_item_or_charges( pos, knife_combat,
                                         remaining_map,
                                         false );
                const int num_items = limit - remaining_map;
                REQUIRE( num_items > 0 );
                REQUIRE( num_items <= here.i_at( pos ).count_limit() );
                int remaining_stash = num_items;

                AND_GIVEN( "all items got placed" ) {
                    REQUIRE( here.i_at( pos ).size() == static_cast<size_t>( num_items ) );
                }

                REQUIRE( num_items == expected_map_count );
                recalc_panes( advinv );

                AND_GIVEN( "items are stacked properly" ) {
                    REQUIRE( spane.items.size() == 1 );
                    REQUIRE( spane.get_cur_item_ptr()->stacks == num_items );
                }

                // TODO: allow different limiting factors, without exploding in code size
                AND_GIVEN( "there is enough space for some, but not all items" ) {
                    u.inventory_state().worn.wear_item( u, backpack, false, false );

                    const int expected_transfered = u_carry_amount( knife_combat_map );
                    CAPTURE( expected_transfered );

                    // Returns false if it cannot contain ALL items
                    REQUIRE_FALSE( ccb::domains::character::can_stash_partial( u,  knife_combat_map, remaining_stash ) );
                    CAPTURE( remaining_stash );
                    REQUIRE( remaining_stash > 0 );
                    REQUIRE( expected_transfered < num_items );
                    const int expected_remaining = num_items - expected_transfered;

                    WHEN( "transfering single item" ) {
                        do_activity( advinv, "MOVE_SINGLE_ITEM" );
                        THEN( "a single item is in inventory" ) {
                            CHECK( u.has_amount( itype_knife_combat, 1 ) );
                        }
                        AND_THEN( "a single item is removed from src" ) {
                            CHECK( spane.get_cur_item_ptr()->stacks == num_items - 1 );
                        }
                    }
                    WHEN( "transfering variable items" ) {
                        CAPTURE( expected_transfered );
                        // because we can't input an amount, it will transfer max_possible
                        do_activity( advinv, "MOVE_VARIABLE_ITEM" );

                        THEN( "an amount of items should be transfered" ) {
                            CHECK( u.amount_of( itype_knife_combat ) == expected_transfered );
                        }
                        AND_THEN( "adding an item would not overburden you" ) {
                            CHECK( ccb::domains::character::max_pickup_capacity( u ) > u.weight_carried() + knife_combat.weight() );
                        }

                        // you are volume restricted, not overburden restricted
                        AND_THEN( "you cannot fit more" ) {
                            CHECK_FALSE( ccb::domains::character::can_stash( u,  knife_combat ) );
                        }
                    }

                    WHEN( "transfering item stack" ) {
                        // because we can't input an amount, it will transfer max_possible
                        do_activity( advinv, "MOVE_VARIABLE_ITEM" );

                        THEN( "you have that amount of items are in inventory" ) {
                            CHECK( u.amount_of( itype_knife_combat ) == expected_transfered );
                        }
                        AND_THEN( "some items are removed from src" ) {
                            CHECK( spane.get_cur_item_ptr()->stacks == expected_remaining );
                        }
                        AND_THEN( "you are not overburdened" ) {
                            CHECK( ccb::domains::character::max_pickup_capacity( u ) > u.weight_carried() );
                        }
                        AND_THEN( "no more items can be transfered" ) {
                            CHECK_FALSE( ccb::domains::character::can_stash( u,  knife_combat, 1 ) );
                            CHECK_FALSE( u.try_add( knife_combat, /**avoid=*/ nullptr,
                                                    /**original_inventory_item=*/ nullptr, /*allow_wield=*/ false ) );
                        }
                    }
                }

                GIVEN( "there is enough space for all items" ) {
                    u.inventory_state().worn.wear_item( u, debug_backpack, false, false );
                    REQUIRE( ccb::domains::character::can_stash_partial( u,  knife_combat_map, remaining_stash ) );
                    REQUIRE( remaining_stash == 0 );

                    int can_carry = u_carry_amount( knife_combat );

                    // TODO: currently pocket weight_multiplier do not get considered for overburden
                    // when that changes please reverse this
                    REQUIRE( can_carry < num_items );

                    WHEN( "transfering item stack" ) {
                        // because we can't input an amount, it will transfer max_possible
                        do_activity( advinv, "MOVE_VARIABLE_ITEM" );

                        THEN( "some items are in inventory" ) {
                            CHECK( u.amount_of( itype_knife_combat ) > 1 );
                        }
                        AND_THEN( "some items are removed from src" ) {
                            CHECK( spane.items.size() < static_cast<size_t>( num_items ) );
                        }
                        AND_THEN( "you are not overburdened" ) {
                            CHECK( ccb::domains::character::max_pickup_capacity( u ) > u.weight_carried() );
                        }
                    }
                }
            }

            GIVEN( "items are charges" ) {
                const int num_charges = std::min( ccb::domains::items::charges_per_volume( i_9mm_ammo,  ccb::domains::maps::free_volume( here,  pos ) ),
                                                  ccb::domains::items::charges_per_weight( i_9mm_ammo,  units::mass::max() ) );
                i_9mm_ammo.charges = num_charges;
                item &map_i_9mm_ammo = here.add_item_or_charges( pos, i_9mm_ammo );
                recalc_panes( advinv );

                REQUIRE( map_i_9mm_ammo.count_by_charges() );
                REQUIRE( map_i_9mm_ammo.charges == num_charges );

                const units::mass unitweight = i_9mm_ammo.weight() / i_9mm_ammo.charges;
                REQUIRE( unitweight > 0_gram );
                int left_over = num_charges;

                GIVEN( "there is enough space for some, but not all items" ) {

                    GIVEN( "pocket weight capacity is the limiting factor" ) {
                        u.inventory_state().worn.wear_item( u, backpack, false, false );
                        const int expected_transfered = u_carry_amount( map_i_9mm_ammo );
                        REQUIRE( expected_transfered < num_charges );
                        const int expected_remaining = num_charges - expected_transfered;
                        ccb::domains::character::can_stash_partial( u,  i_9mm_ammo, left_over );
                        REQUIRE( left_over > 0 );

                        // they should behave exactly the same for charges (atleast until you can enter an amount in query_charges)
                        for( std::string activity : {
                                 "MOVE_SINGLE_ITEM", "MOVE_VARIABLE_ITEM", "MOVE_ITEM_STACK"
                             } ) {
                            WHEN( "transfering " + activity ) {
                                do_activity( advinv, "MOVE_SINGLE_ITEM" );
                                THEN( "number of charges are in inventory" ) {
                                    CHECK( u.has_charges( itype_test_9mm_ammo, expected_transfered ) );
                                }
                                AND_THEN( "number of charges are removed from src" ) {
                                    CHECK( spane.get_cur_item_ptr()->items.front()->charges ==
                                           expected_remaining );
                                    CHECK( map_i_9mm_ammo.charges == expected_remaining );
                                }
                            }
                        }
                    }

                    GIVEN( "overburden is the constraining factor" ) {
                        // has to be an item that fits all items and has a higher pocket weight capacity then the character,
                        // but still transfers weight to character. No current item fits that, so make a custom one.
                        u.inventory_state().worn.wear_item( u, debug_heavy_backpack, false, false );
                        const int expected_transfered = u_carry_amount( map_i_9mm_ammo );
                        REQUIRE( ccb::domains::character::can_stash_partial( u,  i_9mm_ammo, left_over ) );
                        // can stash all items ignoring overburden
                        REQUIRE( left_over == 0 );

                        const units::mass overburden_capacity = ccb::domains::character::max_pickup_capacity( u ) -
                                                                u.weight_carried();
                        REQUIRE( map_i_9mm_ammo.weight() > overburden_capacity );
                        const int num_until_overburden = ccb::domains::items::charges_per_weight( map_i_9mm_ammo,  overburden_capacity );

                        // sanity check that u_carry_amount considers overburdening
                        REQUIRE( num_until_overburden == expected_transfered );
                        REQUIRE( num_until_overburden < num_charges - left_over );

                        WHEN( "transfering all" ) {
                            do_activity( advinv, "MOVE_ITEM_STACK" );

                            THEN( std::to_string( expected_transfered ) + " items get transfered" ) {
                                CHECK( u.has_charges( itype_test_9mm_ammo, expected_transfered ) );
                                CHECK_FALSE( u.has_charges( itype_test_9mm_ammo, expected_transfered + 1 ) );
                            }
                        }
                    }

                    // TODO: other limiting factors
                }

                GIVEN( "you can fit all items" ) {
                    // debug backpack has weight_multiplier of 0.01, so overburden is not the constraining factor
                    u.inventory_state().worn.wear_item( u, debug_backpack, false, false );

                    // still need to reduce the number of charges.
                    const int num_can_fit = u_carry_amount( map_i_9mm_ammo );
                    map_i_9mm_ammo.charges = num_can_fit;
                    left_over = num_can_fit;

                    recalc_panes( advinv );
                    ccb::domains::character::can_stash_partial( u,  i_9mm_ammo, left_over );
                    REQUIRE( left_over == 0 );

                    WHEN( "transfering all" ) {

                        do_activity( advinv, "MOVE_ITEM_STACK" );

                        THEN( std::to_string( num_can_fit ) + " items get transfered" ) {
                            CHECK( u.has_charges( itype_test_9mm_ammo, num_can_fit ) );
                        }
                        AND_THEN( "no items are left on the ground" ) {
                            if( !here.i_at( pos ).empty() ) {
                                item &it = here.i_at( pos ).only_item();
                                CAPTURE( it.charges );
                            }

                            REQUIRE( here.i_at( pos ).empty() );
                        }
                    }
                }
            }
        }
    }
}

TEST_CASE( "advanced_inventory_precomputed_sort_keys_follow_live_items", "[items][advanced_inv]" )
{
    clear_avatar();
    clear_map();
    restore_on_out_of_scope<advanced_inv_save_state> restore( uistate.transfer_save );
    on_out_of_scope reset_menu( []() {
        uistate.open_menu = nullptr;
        cancel_aim_processing();
    } );
    avatar &you = get_avatar();
    for( const itype_id &id : { itype_knife_combat, itype_steel_chunk, itype_test_9mm_ammo } ) {
        get_map().add_item_or_charges( you.pos_bub(), item( id ) );
    }
    advanced_inventory menu;
    menu.init();
    init_panes( menu, AIM_CENTER, AIM_INVENTORY );
    advanced_inventory_pane &pane = menu.get_pane( menu.get_src() );
    const advanced_inv_sortby mode = GENERATE( SORTBY_DAMAGE, SORTBY_AMMO, SORTBY_PRICE,
                                            SORTBY_PRICEPERVOLUME, SORTBY_PRICEPERWEIGHT, SORTBY_SPOILAGE );
    pane.sortby = mode;
    menu.recalc_pane( menu.get_src() );
    REQUIRE( pane.items.size() > 1 );
    for( const advanced_inv_listitem &entry : pane.items ) {
        const item &it = *entry.items.front();
        switch( mode ) {
            case SORTBY_DAMAGE:
                CHECK( entry.sort_value == Approx( ccb::domains::items::average_dps( it, you ) ) );
                break;
            case SORTBY_AMMO:
                CHECK( entry.sort_ammo_name == ccb::domains::items::ammo_sort_name( it ) );
                break;
            case SORTBY_PRICE:
                CHECK( entry.sort_value == ccb::domains::items::price( it, true ) );
                break;
            case SORTBY_PRICEPERVOLUME:
                CHECK( entry.sort_value == Approx( static_cast<double>( ccb::domains::items::price( it, true ) ) /
                                                  std::max( 1, it.volume().value() ) ) );
                break;
            case SORTBY_PRICEPERWEIGHT:
                CHECK( entry.sort_value == Approx( static_cast<double>( ccb::domains::items::price( it, true ) ) /
                                                  std::max<std::int64_t>( 1, it.weight().value() ) ) );
                break;
            case SORTBY_SPOILAGE:
                CHECK( entry.sort_value == ccb::domains::items::spoilage_sort_order(
                           it, entry.items.front().spoil_multiplier() ) );
                break;
            default:
                break;
        }
    }
}
