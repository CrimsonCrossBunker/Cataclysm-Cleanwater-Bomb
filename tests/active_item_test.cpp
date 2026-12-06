#include <list>
#include <algorithm>
#include <memory>
#include <optional>
#include <string>

#include "avatar.h"
#include "domains/systems/calendar.h"
#include "cata_catch.h"
#include "domains/systems/coordinates.h"
#include "domains/systems/enums.h"
#include "item.h"
#include "domains/items/item_location.h"
#include "domains/items/itype.h"
#include "legacy_frontends/legacy_world_globals.h"
#include "domains/map/map.h"
#include "domains/map/map_helpers.h"
#include "player_helpers.h"
#include "domains/items/pocket_type.h"
#include "domains/map/point.h"
#include "domains/systems/ret_val.h"
#include "domains/systems/type_id.h"
#include "domains/systems/units.h"
#include "domains/systems/value_ptr.h"
#include "domains/vehicles/vehicle.h"
#include "domains/vehicles/vpart_position.h"
#include "domains/character/char_inventory_ops.h"
#include "domains/items/item_firearm_ops.h"
#include "domains/items/item_thermal_ops.h"
#include "domains/map/map_items_ops.h"

static const itype_id itype_chainsaw_on( "chainsaw_on" );
static const itype_id itype_debug_backpack( "debug_backpack" );
static const itype_id itype_flashlight_on( "flashlight_on" );
static const itype_id itype_gasoline_lantern_on( "gasoline_lantern_on" );
static const itype_id itype_medium_battery_cell( "medium_battery_cell" );

static const vproto_id vehicle_prototype_test_shopping_cart( "test_shopping_cart" );

TEST_CASE( "active_items_processed_regularly", "[active_item]" )
{
    clear_avatar();
    clear_map_without_vision();
    avatar &player_character = get_avatar();
    map &here = get_map();
    // An arbitrary active item that ticks every turn.
    item active_item( itype_chainsaw_on );
    active_item.active = true;

    item storage( itype_debug_backpack, calendar::turn_zero );
    std::optional<std::list<item>::iterator> wear_success = player_character.wear_item( storage );
    REQUIRE( wear_success );

    item_location inventory_item = player_character.try_add( active_item );
    REQUIRE( inventory_item != item_location::nowhere );

    bool wield_success = player_character.wield( active_item );
    REQUIRE( wield_success );

    here.add_item( player_character.pos_bub(), active_item );

    tripoint_bub_ms vehicle_pos = player_character.pos_bub() + tripoint::east;
    REQUIRE( here.add_vehicle( vehicle_prototype_test_shopping_cart, vehicle_pos, 0_degrees, 0,
                               veh_spawn_status::UNDAMAGED ) );
    std::optional<vpart_reference> cargo = here.veh_at( here.get_abs( vehicle_pos ) ).cargo();
    REQUIRE( cargo );
    item vehicle_active_item( itype_chainsaw_on );
    vehicle_active_item.active = true;
    cargo->vehicle().add_item( here, cargo->part(), vehicle_active_item );

    // Call item processing entry points.
    ccb::domains::maps::process_items( here );
    ccb::domains::character::process_items( player_character,  &here );

    // Each chainsaw was processed and turned off from lack of fuel
    CHECK( inventory_item->typeId().str() == "chainsaw_off" );
    CHECK( player_character.get_wielded_item()->typeId().str() == "chainsaw_off" );
    CHECK( here.i_at( player_character.pos_bub() ).only_item().typeId().str() == "chainsaw_off" );

    const vehicle_stack &vehicle_items = cargo->vehicle().get_items( cargo->part() );
    const auto it = std::find_if( vehicle_items.begin(), vehicle_items.end(), []( const item & it ) {
        return it.typeId().str() == "chainsaw_off";
    } );
    CHECK( it != vehicle_items.end() );
}

TEST_CASE( "non_energy_tool_power_consumption_rate", "[active_item]" )
{
    // Gasoline lantern without a battery, using gasoline instead
    item test_lantern( itype_gasoline_lantern_on );
    const itype_id &default_ammo = test_lantern.ammo_default();
    const int ammo_capacity = ccb::domains::items::ammo_capacity( test_lantern,  default_ammo->ammo->type );
    test_lantern.ammo_set( default_ammo, ammo_capacity );
    REQUIRE_FALSE( ccb::domains::items::uses_energy( test_lantern ) );

    test_lantern.active = true;

    // Now process the tool until it runs out of fuel.
    int seconds_active = 0;
    map &here = get_map();
    // Must be captured before it's inactive and transforms
    int turns_per_charge = test_lantern.type->tool->turns_per_charge;
    REQUIRE( test_lantern.ammo_remaining( ) == ammo_capacity );
    do {
        calendar::turn += 1_seconds;
        ccb::domains::items::process( test_lantern,  here, nullptr, tripoint_bub_ms::zero );
        seconds_active++;
    } while( test_lantern.active );
    REQUIRE( test_lantern.ammo_remaining( ) == 0 );
    // Runtime vaguely in the bounds we expect.
    CHECK( seconds_active > ( turns_per_charge - 1 ) * ammo_capacity );
    CHECK( seconds_active < ( turns_per_charge + 1 ) * ammo_capacity );
}

TEST_CASE( "tool_power_consumption_rate", "[active_item]" )
{
    // Give the flashlight a fully charged battery, 56 kJ
    item test_battery( itype_medium_battery_cell );
    test_battery.ammo_set( test_battery.ammo_default(), 56 );
    REQUIRE( ccb::domains::items::energy_remaining( test_battery ) == 56_kJ );

    item tool( itype_flashlight_on );
    tool.put_in( test_battery, pocket_type::MAGAZINE_WELL );
    REQUIRE( ccb::domains::items::energy_remaining( tool ) == 56_kJ );
    tool.active = true;

    // Now process the tool until it runs out of battery power, which should be about 10h.
    int seconds_of_discharge = 0;
    map &here = get_map();
    // Capture now because after the loop the tool will be an inactive tool with no power draw.
    units::energy minimum_energy = tool.type->tool->power_draw * 1_seconds;
    do {
        ccb::domains::items::process( tool,  here, nullptr, tripoint_bub_ms::zero );
        seconds_of_discharge++;
    } while( tool.active );
    REQUIRE( ccb::domains::items::energy_remaining( tool ) < minimum_energy );
    // Just a loose check, 9 - 10 hours runtime, based on the product page.
    CHECK( seconds_of_discharge > to_seconds<int>( 9_hours + 30_minutes ) );
    CHECK( seconds_of_discharge < to_seconds<int>( 10_hours ) );
}

TEST_CASE( "tanning_countdown_produces_one_material", "[active_item][tanning][stackable]" )
{
    clear_map_without_vision();
    map &here = get_map();
    const std::string source = GENERATE( "tanning_hide_active", "tanning_pelt_active" );
    const itype_id target( source == "tanning_hide_active" ? "tanned_hide" : "tanned_pelt" );
    item hide( itype_id( source ), calendar::turn );
    REQUIRE_FALSE( hide.count_by_charges() );
    REQUIRE( hide.active );
    hide.countdown_point = calendar::turn;

    CHECK_FALSE( ccb::domains::items::process( hide,  here, nullptr, tripoint_bub_ms::zero ) );

    REQUIRE( hide.typeId() == target );
    CHECK( hide.count() == 1 );
    CHECK( hide.weight() == item( target ).weight() );
    CHECK( hide.volume() == item( target ).volume() );
}

TEST_CASE( "converting_stackable_material_preserves_quantity", "[item][convert][stackable]" )
{
    item hide( itype_id( "tanned_hide" ), calendar::turn, 10 );
    hide.convert( itype_id( "tanned_pelt" ) );
    CHECK( hide.count() == 10 );
}
