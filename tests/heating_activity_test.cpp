#include <algorithm>
#include <functional>
#include <list>
#include <string>
#include <utility>

#include "activities/activity_actor.h"
#include "activities/activity_actor_definitions.h"
#include "avatar.h"
#include "cata_catch.h"
#include "domains/systems/clone_ptr.h"
#include "domains/systems/coordinates.h"
#include "domains/systems/enums.h"
#include "item.h"
#include "domains/items/item_location.h"
#include "domains/items/itype.h"
#include "domains/iuse/iuse.h"
#include "legacy_frontends/legacy_world_globals.h"
#include "domains/map/map.h"
#include "domains/map/map_helpers.h"
#include "domains/map/map_selector.h"
#include "activities/player_activity.h"
#include "player_helpers.h"
#include "domains/map/point.h"
#include "domains/systems/ret_val.h"
#include "domains/systems/type_id.h"
#include "domains/systems/units.h"
#include "domains/vehicles/vehicle.h"
#include "domains/items/item_firearm_ops.h"
#include "domains/map/map_vehicle_ops.h"
#include "domains/vehicles/vehicle_interaction_ops.h"
#include "domains/vehicles/vehicle_topology_ops.h"

static const flag_id json_flag_HOT( "HOT" );

static const itype_id itype_battery( "battery" );
static const itype_id itype_chemistry_set( "chemistry_set" );
static const itype_id itype_hotplate( "hotplate" );
static const itype_id itype_meat_cooked( "meat_cooked" );
static const itype_id itype_propane( "propane" );
static const itype_id itype_propane_cooker( "propane_cooker" );
static const itype_id itype_water_clean( "water_clean" );

static const vpart_id vpart_dashboard( "dashboard" );
static const vpart_id vpart_frame( "frame" );
static const vpart_id vpart_small_pressure_tank( "small_pressure_tank" );
static const vpart_id vpart_small_storage_battery( "small_storage_battery" );

static const vproto_id vehicle_prototype_none( "none" );

TEST_CASE( "chemistry_set_can_heat_with_its_hotplate", "[activity][heating]" )
{
    clear_avatar();
    clear_map_without_vision();
    avatar &you = get_avatar();
    map &here = get_map();
    const tripoint_bub_ms pos( 60, 60, 0 );
    you.setpos( here, pos );
    vehicle *veh = here.add_vehicle( vehicle_prototype_none, pos, 0_degrees, 0,
                                     veh_spawn_status::UNDAMAGED );
    REQUIRE( veh );
    REQUIRE( ccb::domains::vehicles::topology::install_part( *(veh),  here, point_rel_ms::zero, vpart_frame ) >= 0 );
    const int battery = ccb::domains::vehicles::topology::install_part( *(veh),  here, point_rel_ms::zero,
                                           vpart_small_storage_battery );
    REQUIRE( battery >= 0 );
    veh->part( battery ).ammo_set( itype_battery, 100 );
    REQUIRE( ccb::domains::vehicles::topology::install_part( *(veh),  here, point_rel_ms::zero, vpart_dashboard ) >= 0 );
    veh->refresh();
    ccb::domains::maps::add_vehicle_to_cache( here,  veh );
    item_location kit = you.i_add( item( itype_chemistry_set ) );
    REQUIRE( kit );
    REQUIRE( kit->type->get_use( "HEAT_ALL_ITEMS" ) );
    const auto connection = ccb::domains::items::link_to( *(kit),  here.veh_at( pos ), link_state::vehicle_port );
    INFO( connection.str() );
    REQUIRE( connection.success() );
    const heater source = find_heater( &you, kit.get_item(), false );
    CHECK( source.available_heater == 100 );
    CHECK( source.heating_effect == 1 );
    CHECK( source.consume_flag );
    CHECK_FALSE( source.pseudo_flag );
    item_location food( map_cursor( here, pos ), &here.add_item_or_charges( pos,
                        item( itype_meat_cooked ) ) );
    REQUIRE( food );
    heating_requirements cost{ 250_ml, 1, 100 };
    you.assign_activity( heat_activity_actor( { { food, 1 } }, cost, source ) );
    you.mind().activity.actor->finish( you.mind().activity, you );
    CHECK_FALSE( you.mind().activity );
    CHECK( veh->connected_battery_power_level( here ).first == 99 );
    const auto is_heated_food = []( const item & heated ) {
        return heated.typeId() == itype_meat_cooked && heated.has_flag( json_flag_HOT );
    };
    const map_stack ground_items = here.i_at( pos );
    CHECK( ( you.has_item_with( is_heated_food ) ||
             std::any_of( ground_items.begin(), ground_items.end(), is_heated_food ) ) );
}

TEST_CASE( "heating_completion_handles_removed_target", "[activity][heating]" )
{
    clear_avatar();
    clear_map_without_vision();
    avatar &guy = get_avatar();
    map &here = get_map();
    const tripoint_bub_ms pos( 60, 60, 0 );
    item_location water( map_cursor( here, pos ), &here.add_item_or_charges( pos,
                         item( itype_water_clean ) ) );
    REQUIRE( water );
    heating_requirements cost{ 250_ml, 1, 100 };
    heater source{};
    source.consume_flag = false;
    guy.assign_activity( heat_activity_actor( { { water, 1 } }, cost, source ) );
    water.remove_item();
    REQUIRE_FALSE( water );

    guy.mind().activity.actor->finish( guy.mind().activity, guy );

    CHECK_FALSE( guy.mind().activity );
    CHECK( guy.mind().backlog.empty() );
}

TEST_CASE( "heating_completion_handles_removed_heater", "[activity][heating]" )
{
    clear_avatar();
    clear_map_without_vision();
    avatar &guy = get_avatar();
    map &here = get_map();
    const tripoint_bub_ms pos( 60, 60, 0 );
    item_location water( map_cursor( here, pos ), &here.add_item_or_charges( pos,
                         item( itype_water_clean ) ) );
    REQUIRE( water );
    const int charges = water->charges;
    heating_requirements cost{ 250_ml, 1, 100 };
    heater source{};
    source.consume_flag = true;
    // A heater location may become invalid while the activity completes.
    guy.assign_activity( heat_activity_actor( { { water, 1 } }, cost, source ) );

    guy.mind().activity.actor->finish( guy.mind().activity, guy );

    CHECK_FALSE( guy.mind().activity );
    REQUIRE( water );
    CHECK( water->charges == charges );
}

TEST_CASE( "vehicle_heating_uses_the_selected_fuel", "[activity][heating][vehicle]" )
{
    clear_avatar();
    clear_map_without_vision();
    avatar &you = get_avatar();
    map &here = get_map();
    const tripoint_bub_ms pos( 60, 60, 0 );
    vehicle *veh = here.add_vehicle( vehicle_prototype_none, pos, 0_degrees, 0,
                                     veh_spawn_status::UNDAMAGED );
    REQUIRE( veh );
    REQUIRE( ccb::domains::vehicles::topology::install_part( *(veh),  here, point_rel_ms::zero, vpart_frame ) >= 0 );
    const int battery = ccb::domains::vehicles::topology::install_part( *(veh),  here, point_rel_ms::zero,
                                           vpart_small_storage_battery );
    REQUIRE( battery >= 0 );
    const int battery_charge = GENERATE( 0, 100 );
    veh->part( battery ).ammo_set( itype_battery, battery_charge );
    const bool fueled = GENERATE( false, true );
    if( fueled ) {
        const point_rel_ms tank_mount( 1, 0 );
        REQUIRE( ccb::domains::vehicles::topology::install_part( *(veh),  here, tank_mount, vpart_frame ) >= 0 );
        const int tank = ccb::domains::vehicles::topology::install_part( *(veh),  here, tank_mount,
                                            vpart_small_pressure_tank );
        REQUIRE( tank >= 0 );
        veh->part( tank ).ammo_set( itype_propane, 10 );
    }
    veh->refresh();
    ccb::domains::maps::add_vehicle_to_cache( here,  veh );
    if( fueled ) {
        item cooker( itype_propane_cooker );
        REQUIRE( ccb::domains::vehicles::interaction::prepare_tool( *(veh),  here, cooker ) > 0 );
        const heater selected = find_heater( &you, &cooker, true );
        CHECK( selected.available_heater > 0 );
        CHECK( selected.fuel_type == itype_propane );
        const heater indirect = find_vehicle_heater( here, pos, cooker );
        CHECK( indirect.pseudo_flag );
        CHECK( indirect.available_heater == 10 );
        CHECK( indirect.heating_effect == 2 );
        CHECK( indirect.fuel_type == itype_propane );
        CHECK( indirect.vpt == here.get_abs( pos ) );
        const heater electric = find_vehicle_heater( here, pos, item( itype_hotplate ) );
        CHECK( electric.available_heater == battery_charge );
        CHECK( electric.fuel_type == itype_battery );
    }
    heater source{};
    source.consume_flag = true;
    source.pseudo_flag = true;
    source.heating_effect = 2;
    source.fuel_type = itype_propane;
    source.vpt = here.get_abs( pos );
    item_location food = you.i_add( item( itype_meat_cooked ) );
    REQUIRE( food );
    heating_requirements cost{ 250_ml, 1, 100 };
    you.assign_activity( heat_activity_actor( { { food, 1 } }, cost, source ) );

    you.mind().activity.actor->do_turn( you.mind().activity, you );
    CHECK( static_cast<bool>( you.mind().activity ) == fueled );
    if( you.mind().activity ) {
        you.mind().activity.actor->finish( you.mind().activity, you );
    }

    CHECK_FALSE( you.mind().activity );
    CHECK( veh->fuel_left( here, itype_propane ) == ( fueled ? 8 : 0 ) );
    CHECK( veh->fuel_left( here, itype_battery ) == battery_charge );
    if( !fueled ) {
        REQUIRE( food );
        CHECK_FALSE( food->has_flag( json_flag_HOT ) );
    }
}
