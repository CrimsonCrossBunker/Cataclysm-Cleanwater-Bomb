#include <initializer_list>
#include <list>
#include <string>
#include <utility>
#include <vector>


#include "avatar.h"
#include "domains/systems/cached_options.h"
#include "domains/systems/calendar.h"
#include "cata_catch.h"
#include "domains/systems/cata_scope_helpers.h"
#include "domains/systems/cata_utility.h"
#include "domains/systems/coordinates.h"
#include "domains/systems/enums.h"
#include "domains/items/flag.h"
#include "domains/systems/flexbuffer_json.h"
#include "domains/items/handle_liquid.h"
#include "item.h"
#include "domains/items/item_location.h"
#include "domains/items/item_pocket.h"
#include "legacy_frontends/legacy_world_globals.h"
#include "domains/map/map.h"
#include "domains/map/map_helpers.h"
#include "domains/map/map_selector.h"
#include "domains/systems/messages.h"
#include "player_helpers.h"
#include "domains/items/pocket_type.h"
#include "domains/map/point.h"
#include "domains/systems/ret_val.h"
#include "domains/character/stomach.h"
#include "domains/systems/type_id.h"
#include "domains/systems/units.h"
#include "domains/character/char_inventory_ops.h"
#include "domains/items/item_combat_ops.h"
#include "domains/items/item_crafting_ops.h"
#include "domains/items/item_firearm_ops.h"
#include "domains/items/item_pockets_ops.h"
#include "domains/items/item_thermal_ops.h"

// *INDENT-OFF*
static const itype_id itype_avgas( "avgas" );
static const itype_id itype_biodiesel( "biodiesel" );
static const itype_id itype_crude_lamp_oil( "crude_lamp_oil" );
static const itype_id itype_crude_oil( "crude_oil" );
static const itype_id itype_debug_backpack( "debug_backpack" );
static const itype_id itype_diesel( "diesel" );
static const itype_id itype_flamethrower_fuel( "flamethrower_fuel" );
static const itype_id itype_gasoline( "gasoline" );
static const itype_id itype_gelled_gasoline( "gelled_gasoline" );
static const itype_id itype_jackhammer_mining( "jackhammer_mining" );
static const itype_id itype_jerrycan_big( "jerrycan_big" );
static const itype_id itype_jp8( "jp8" );
static const itype_id itype_lamp_oil( "lamp_oil" );
static const itype_id itype_motor_oil( "motor_oil" );
static const itype_id itype_napalm( "napalm" );
static const itype_id itype_small_squeeze_tube( "small_squeeze_tube" );
static const itype_id itype_test_liquid_1ml( "test_liquid_1ml" );
static const itype_id itype_test_watertight_open_sealed_container_250ml( "test_watertight_open_sealed_container_250ml" );
static const itype_id itype_test_watertight_open_sealed_multipocket_container_2x250ml( "test_watertight_open_sealed_multipocket_container_2x250ml" );
static const itype_id itype_water_clean( "water_clean" );
// *INDENT-ON*

static item_location place_fuel_item( item obj, const bool carried, const tripoint_bub_ms &pos )
{
    if( carried ) {
        return get_avatar().i_add( std::move( obj ) );
    }
    return item_location( map_cursor( get_map(), pos ), &get_map().add_item_or_charges( pos, obj ) );
}

TEST_CASE( "gasoline_pours_from_tool_into_filled_can_on_ground_or_in_inventory",
           "[liquid][handler][ownership]" )
{
    const bool tool_carried = GENERATE( false, true );
    const bool can_carried = GENERATE( false, true );
    CAPTURE( tool_carried, can_carried );
    clear_avatar();
    clear_map_without_vision();
    avatar &you = get_avatar();
    REQUIRE( you.wear_item( item( itype_debug_backpack ) ) );

    item tool( itype_jackhammer_mining );
    tool.ammo_set( itype_gasoline, 97 );
    item can( itype_jerrycan_big );
    item fuel( itype_gasoline, calendar::turn_zero, 6147 );
    REQUIRE( ccb::domains::items::fill_with( can,  fuel, fuel.charges ) == 6147 );
    item_location tool_loc = place_fuel_item( std::move( tool ), tool_carried,
                             you.pos_bub() + tripoint::east );
    item_location can_loc = place_fuel_item( std::move( can ), can_carried,
                            you.pos_bub() + tripoint::west );
    REQUIRE( tool_loc );
    REQUIRE( can_loc );
    REQUIRE( tool_loc.held_by( you ) == tool_carried );
    REQUIRE( can_loc.held_by( you ) == can_carried );
    CHECK( ccb::domains::items::first_ammo( *(tool_loc) ).get_owner().is_null() == !tool_carried );
    CHECK( can_loc->only_item().get_owner().is_null() == !can_carried );

    liquid_dest_opt target;
    target.dest_opt = LD_ITEM;
    target.item_loc = can_loc;
    REQUIRE( liquid_handler::handle_liquid( you, ccb::domains::items::first_ammo( *(tool_loc) ), target, &*tool_loc, 0 ) );
    CHECK( tool_loc->ammo_remaining() == 0 );
    CHECK( can_loc->only_item().charges == 6244 );
    CHECK( can_loc->only_item().volume() == 6244_ml );
    CHECK( can_loc->only_item().get_owner().is_null() == !( tool_carried || can_carried ) );
    CHECK( can_loc->only_item().get_old_owner().is_null() );
}

TEST_CASE( "partly_filled_gasoline_tool_reloads_from_ground_or_inventory",
           "[liquid][handler][ownership][reload]" )
{
    const bool tool_carried = GENERATE( false, true );
    const bool can_carried = GENERATE( false, true );
    const int requested = GENERATE( 5, 6147 );
    CAPTURE( tool_carried, can_carried, requested );
    clear_avatar();
    clear_map_without_vision();
    avatar &you = get_avatar();
    REQUIRE( you.wear_item( item( itype_debug_backpack ) ) );

    item tool( itype_jackhammer_mining );
    tool.ammo_set( itype_gasoline, 97 );
    item can( itype_jerrycan_big );
    item fuel( itype_gasoline, calendar::turn_zero, 6147 );
    REQUIRE( ccb::domains::items::fill_with( can,  fuel, fuel.charges ) == 6147 );
    item_location tool_loc = place_fuel_item( std::move( tool ), tool_carried,
                             you.pos_bub() + tripoint::east );
    item_location can_loc = place_fuel_item( std::move( can ), can_carried,
                            you.pos_bub() + tripoint::west );
    REQUIRE( tool_loc );
    REQUIRE( can_loc );
    REQUIRE( tool_loc.held_by( you ) == tool_carried );
    REQUIRE( can_loc.held_by( you ) == can_carried );
    item_location ammo( can_loc, &can_loc->only_item() );
    REQUIRE( ccb::domains::items::can_reload_with( *(tool_loc),  *ammo, true ) );
    // The old reload gate offered the tool even when insertion would emit
    // "can't mix liquid with contained item" after removing the source fuel.
    REQUIRE( ccb::domains::items::can_contain_partial( *(tool_loc),  *ammo ).success() );
    REQUIRE( ccb::domains::items::reload( *(tool_loc),  you, ammo, requested ) );

    const int transferred = requested == 5 ? 5 : 1103;
    CHECK( tool_loc->ammo_remaining() == 97 + transferred );
    CHECK( ammo->charges == 6147 - transferred );
    CHECK( tool_loc->ammo_remaining() + ammo->charges == 6244 );
    CHECK( ccb::domains::items::first_ammo( *(tool_loc) ).get_owner().is_null() == !( tool_carried || can_carried ) );
    CHECK( ccb::domains::items::first_ammo( *(tool_loc) ).get_old_owner().is_null() );
}

TEST_CASE( "temporary_liquid_drinks_apply_each_serving", "[liquid][handler]" )
{
    clear_avatar();
    clear_map_without_vision();
    avatar &you = get_avatar();
    you.set_thirst( 500 );
    item water{ itype_water_clean };
    water.charges = 3;
    for( int remaining = 2; remaining >= 0; --remaining ) {
        liquid_dest_opt target;
        target.dest_opt = LD_CONSUME;
        const units::volume before = you.metabolism().stomach.get_water();
        const int moves = you.get_moves();
        REQUIRE( liquid_handler::handle_liquid( you, water, target, nullptr, 0 ) );
        CHECK( water.charges == remaining );
        CHECK( you.metabolism().stomach.get_water() > before );
        CHECK( you.get_moves() < moves );
    }
}

// handle_liquid should return false when a pre-set LD_ITEM target is full
// and pour_into fails. Before the fix, handle_item_target unconditionally
// returned true, causing infinite loops in callers like handle_liquid_or_spill.
TEST_CASE( "handle_liquid_returns_false_when_target_container_is_full",
           "[liquid][handler]" )
{
    avatar &dummy = get_avatar();
    map &here = get_map();

    clear_avatar();
    clear_map_without_vision();

    const tripoint_bub_ms player_pos = dummy.pos_bub();
    const tripoint_bub_ms container_pos = player_pos + tripoint::east;

    // Create a container and fill it to capacity
    item container( itype_test_watertight_open_sealed_container_250ml );
    item filler( itype_test_liquid_1ml );
    filler.charges = 250;
    REQUIRE( ccb::domains::items::fill_with( container,  filler, 250 ) > 0 );
    // Verify it's actually full
    REQUIRE( ccb::domains::items::get_remaining_capacity_for_liquid( container,  item( itype_test_liquid_1ml ), true ) == 0 );

    // Place the full container on the map and get an item_location for it
    here.add_item_or_charges( container_pos, container );
    map_stack items_at = here.i_at( container_pos );
    REQUIRE( !items_at.empty() );
    item_location cont_loc( map_cursor( here, container_pos ), &items_at.only_item() );
    REQUIRE( cont_loc.get_item() != nullptr );

    // Create liquid to pour
    item liquid( itype_test_liquid_1ml );
    liquid.charges = 10;

    // Pre-set the liquid target to the full container
    liquid_dest_opt target;
    target.dest_opt = LD_ITEM;
    target.item_loc = cont_loc;

    const int moves_before = dummy.get_moves();
    const int charges_before = liquid.charges;

    bool result = liquid_handler::handle_liquid( dummy, liquid, target, nullptr, 0 );

    CHECK_FALSE( result );
    CHECK( liquid.charges == charges_before );
    CHECK( dummy.get_moves() == moves_before );
}

TEST_CASE( "no_reload_container_rejects_poured_liquid", "[liquid][handler]" )
{
    clear_avatar();
    clear_map_without_vision();
    avatar &you = get_avatar();
    map &here = get_map();
    const tripoint_bub_ms pos = you.pos_bub() + tripoint::east;

    item container( itype_test_watertight_open_sealed_container_250ml );
    item liquid( itype_test_liquid_1ml );
    liquid.charges = 10;
    REQUIRE( ccb::domains::items::get_remaining_capacity_for_liquid( container,  liquid, true ) > 0 );
    container.set_flag( flag_NO_RELOAD );
    rem_cap_return error = rem_cap_return::SUCCESS;
    CHECK( ccb::domains::items::get_remaining_capacity_for_liquid( container,  liquid, true, &error ) == 0 );
    CHECK( error == rem_cap_return::CANNOT_REFILL );
    container.set_flag( flag_VEHICLE );
    CHECK( ccb::domains::items::get_remaining_capacity_for_liquid( container,  liquid, true ) > 0 );
    container.unset_flag( flag_VEHICLE );
    here.add_item_or_charges( pos, container );
    item_location target_loc( map_cursor( here, pos ), &here.i_at( pos ).only_item() );
    liquid_dest_opt target;
    target.dest_opt = LD_ITEM;
    target.item_loc = target_loc;

    CHECK_FALSE( liquid_handler::handle_liquid( you, liquid, target, nullptr, 0 ) );
    CHECK( liquid.charges == 10 );
    CHECK( target_loc->empty() );
}

TEST_CASE( "pouring_only_fills_the_selected_container", "[liquid][handler]" )
{
    clear_avatar();
    clear_map_without_vision();
    avatar &you = get_avatar();
    map &here = get_map();
    const tripoint_bub_ms pos = you.pos_bub() + tripoint::east;
    item outer( itype_test_watertight_open_sealed_multipocket_container_2x250ml );
    item inner( itype_small_squeeze_tube );
    REQUIRE( inner.has_flag( flag_NO_RELOAD ) );
    // The nested tube would win automatic pocket selection, despite NO_RELOAD.
    ccb::domains::items::get_container_pockets( inner ).front()->settings.set_priority( 100 );
    REQUIRE( outer.put_in( inner, pocket_type::CONTAINER ).success() );
    item_location target( map_cursor( here, pos ), &here.add_item_or_charges( pos, outer ) );
    item *nested = &target->only_item();
    item liquid( itype_gasoline );
    liquid.charges = 10;
    REQUIRE( ccb::domains::items::get_remaining_capacity_for_liquid( *(target),  liquid, you ) > 0 );

    REQUIRE( ccb::domains::character::pour_into( you,  target, liquid, true, true ) );
    CHECK( liquid.charges == 0 );
    CHECK( nested->empty() );
    int directly_poured = 0;
    for( const item *content : target->all_items_top() ) {
        if( content->typeId() == itype_gasoline ) {
            directly_poured += content->charges;
        }
    }
    CHECK( directly_poured == 10 );
}

TEST_CASE( "pouring_requires_actual_liquid_transfer", "[liquid][handler]" )
{
    clear_avatar();
    clear_map_without_vision();
    avatar &you = get_avatar();
    map &here = get_map();
    const tripoint_bub_ms pos = you.pos_bub() + tripoint::east;
    item container( itype_test_watertight_open_sealed_container_250ml );
    item gasoline( itype_gasoline );
    gasoline.charges = 100;
    REQUIRE( ccb::domains::items::fill_with( container,  gasoline, 1 ) == 1 );
    item_location target( map_cursor( here, pos ), &here.add_item_or_charges( pos, container ) );

    SECTION( "sealed_pocket_has_capacity_but_cannot_receive_liquid" ) {
        REQUIRE( ccb::domains::items::get_container_pockets( *(target) ).front()->seal() );
    }
    SECTION( "pocket_settings_reject_liquid" ) {
        ccb::domains::items::get_container_pockets( *(target) ).front()->settings.blacklist_item( itype_gasoline );
    }
    REQUIRE( ccb::domains::items::get_remaining_capacity_for_liquid( *(target),  gasoline, you ) > 0 );
    Messages::clear_messages();
    CHECK_FALSE( ccb::domains::character::pour_into( you,  target, gasoline, false, false ) );
    CHECK( gasoline.charges == 100 );
    CHECK( target->only_item().charges == 1 );
    CHECK( Messages::size() == 0 );
}

TEST_CASE( "frozen_fuel_cannot_be_poured_directly", "[liquid][handler]" )
{
    clear_avatar();
    clear_map_without_vision();
    avatar &you = get_avatar();
    map &here = get_map();
    const tripoint_bub_ms pos = you.pos_bub() + tripoint::east;
    item_location target( map_cursor( here, pos ), &here.add_item_or_charges( pos,
                          item( itype_test_watertight_open_sealed_container_250ml ) ) );
    item gasoline( itype_gasoline );
    gasoline.charges = 100;
    ccb::domains::items::set_item_temperature( gasoline,  units::from_celsius( -80 ) );
    REQUIRE( ccb::domains::items::is_frozen_liquid( gasoline ) );
    CHECK_FALSE( ccb::domains::character::pour_into( you,  target, gasoline, false, false ) );
    CHECK( gasoline.charges == 100 );
    CHECK( target->empty() );
}

TEST_CASE( "cold_gasoline_can_be_split_between_containers", "[liquid][handler]" )
{
    clear_avatar();
    clear_map_without_vision();
    avatar &you = get_avatar();
    map &here = get_map();
    item gasoline( itype_gasoline );
    gasoline.charges = 15401;
    ccb::domains::items::set_item_temperature( gasoline,  units::from_celsius( -20 ) );
    REQUIRE( gasoline.made_of( phase_id::LIQUID ) );
    REQUIRE( liquid_handler::can_handle_liquid( gasoline ) );

    item first( itype_test_watertight_open_sealed_container_250ml );
    const int first_amount = ccb::domains::items::get_remaining_capacity_for_liquid( first,  gasoline, true );
    REQUIRE( first_amount > 0 );
    const int first_fill = ccb::domains::items::fill_with( first,  gasoline, first_amount / 2 );
    REQUIRE( first_fill > 0 );
    gasoline.charges -= first_fill;
    const tripoint_bub_ms first_pos = you.pos_bub() + tripoint::east;
    const tripoint_bub_ms second_pos = you.pos_bub() + tripoint::west;
    here.add_item_or_charges( first_pos, first );
    here.add_item_or_charges( second_pos, item( itype_test_watertight_open_sealed_container_250ml ) );
    item_location first_loc( map_cursor( here, first_pos ), &here.i_at( first_pos ).only_item() );
    item_location second_loc( map_cursor( here, second_pos ), &here.i_at( second_pos ).only_item() );

    REQUIRE( ccb::domains::character::pour_into( you,  first_loc, gasoline, true, true ) );
    CHECK( first_loc->only_item().charges > first_fill );
    REQUIRE( ccb::domains::character::pour_into( you,  second_loc, gasoline, true, true ) );
    CHECK( second_loc->only_item().charges > 0 );
    CHECK( gasoline.charges + first_loc->only_item().charges +
           second_loc->only_item().charges == 15401 );
}

TEST_CASE( "saved_frozen_fuel_recovers_its_liquid_phase", "[liquid][save]" )
{
    item gasoline( itype_gasoline );
    gasoline.charges = 15401;
    ccb::domains::items::set_item_temperature( gasoline,  units::from_celsius( -80 ) );
    REQUIRE( ccb::domains::items::is_frozen_liquid( gasoline ) );

    item loaded;
    deserialize_from_string( loaded, serialize( gasoline ) );
    CHECK( loaded.charges == 15401 );
    CHECK_FALSE( ccb::domains::items::is_frozen_liquid( loaded ) );
    CHECK( loaded.made_of( phase_id::LIQUID ) );
    CHECK( liquid_handler::can_handle_liquid( loaded ) );

    gasoline.unset_flag( flag_FROZEN );
    REQUIRE( ccb::domains::items::is_frozen_liquid( gasoline ) );
    deserialize_from_string( loaded, serialize( gasoline ) );
    CHECK( loaded.made_of( phase_id::LIQUID ) );

    item water( itype_water_clean );
    ccb::domains::items::set_item_temperature( water,  units::from_celsius( -20 ) );
    REQUIRE( ccb::domains::items::is_frozen_liquid( water ) );
    item loaded_water;
    deserialize_from_string( loaded_water, serialize( water ) );
    CHECK( ccb::domains::items::is_frozen_liquid( loaded_water ) );
}

TEST_CASE( "hydrocarbon_fuels_remain_liquid_in_cold_weather", "[liquid][temperature]" )
{
    for( const std::pair<itype_id, int> &fuel : {
    std::pair<itype_id, int> { itype_diesel, -20 },
{ itype_jp8, -47 }, { itype_avgas, -58 },
{ itype_biodiesel, -10 }, { itype_gasoline, -60 },
{ itype_lamp_oil, -47 }, { itype_crude_lamp_oil, -40 },
{ itype_motor_oil, -30 }, { itype_crude_oil, -40 },
{ itype_napalm, -40 }, { itype_gelled_gasoline, -60 },
{ itype_flamethrower_fuel, -60 }
     } ) {
        CAPTURE( fuel.first.str() );
        item liquid( fuel.first );
        ccb::domains::items::set_item_temperature( liquid,  units::from_celsius( fuel.second + 10 ) );
        CHECK( liquid.made_of( phase_id::LIQUID ) );
        CHECK( liquid_handler::can_handle_liquid( liquid ) );
        ccb::domains::items::set_item_temperature( liquid,  units::from_celsius( fuel.second - 10 ) );
        CHECK( ccb::domains::items::is_frozen_liquid( liquid ) );
    }
}

// Regression guard: on_pickup with a spillable container should handle all
// liquid without hanging. Exercises the real item_pocket::on_pickup ->
// handle_liquid_or_spill production path.
TEST_CASE( "on_pickup_spillable_container_handles_all_liquid",
           "[liquid][spill]" )
{
    avatar &dummy = get_avatar();
    map &here = get_map();

    clear_avatar();
    clear_map_without_vision();

    restore_on_out_of_scope<test_mode_spilling_action_t> restore_spill( test_mode_spilling_action );
    test_mode_spilling_action = test_mode_spilling_action_t::spill_all;

    // Create a spillable container with liquid
    item container( itype_test_watertight_open_sealed_container_250ml );
    item liquid( itype_test_liquid_1ml );
    liquid.charges = 5;
    REQUIRE( container.put_in( liquid, pocket_type::CONTAINER ).success() );
    REQUIRE( ccb::domains::items::is_bucket_nonempty( container ) );

    // Call the real on_pickup path
    ccb::domains::items::on_pickup( container,  dummy );

    // All liquid should have been handled (spilled to ground in test mode)
    CHECK( ccb::domains::items::is_container_empty( container ) );

    // Liquid should be on the ground at player position
    bool found_liquid = false;
    for( const item &ground_item : here.i_at( dummy.pos_bub() ) ) {
        if( ground_item.typeId() == itype_test_liquid_1ml ) {
            found_liquid = true;
            break;
        }
    }
    CHECK( found_liquid );
}
