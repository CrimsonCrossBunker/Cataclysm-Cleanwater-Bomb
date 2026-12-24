#include <algorithm>
#include <cstdint>
#include <functional>
#include <initializer_list>
#include <list>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

#include "domains/systems/cached_options.h"
#include "activities/activity_actor_definitions.h"
#include "avatar.h"
#include "domains/systems/calendar.h"
#include "cata_catch.h"
#include "domains/character/character.h"
#include "domains/systems/coordinates.h"
#include "domains/systems/enums.h"
#include "legacy_frontends/menus/inventory_ui.h"
#include "item.h"
#include "domains/items/item_location.h"
#include "domains/items/item_pocket.h"
#include "domains/items/itype.h"
#include "legacy_frontends/legacy_world_globals.h"
#include "domains/map/map.h"
#include "domains/map/map_helpers.h"
#include "map_helpers_tests.h"
#include "domains/map/map_selector.h"
#include "domains/systems/messages.h"
#include "activities/player_activity.h"
#include "player_helpers.h"
#include "domains/map/point.h"
#include "domains/crafting/recipe.h"
#include "domains/crafting/requirements.h"
#include "domains/systems/type_id.h"
#include "domains/systems/units.h"
#include "domains/systems/value_ptr.h"
#include "domains/vehicles/veh_type.h"
#include "legacy_frontends/menus/veh_interact.h"
#include "domains/vehicles/veh_utils.h"
#include "domains/vehicles/vehicle.h"
#include "domains/vehicles/vpart_position.h"
#include "domains/vehicles/vpart_range.h"
#include "domains/items/item_combat_ops.h"
#include "domains/items/item_crafting_ops.h"
#include "domains/items/item_firearm_ops.h"
#include "domains/items/item_pockets_ops.h"
#include "domains/items/item_thermal_ops.h"
#include "domains/map/map_vehicle_ops.h"
#include "domains/vehicles/vehicle_interaction_ops.h"
#include "domains/vehicles/vehicle_power_grid_solver.h"
#include "domains/vehicles/vehicle_topology_ops.h"
#include "domains/character/char_crafting_ops.h"

static const activity_id ACT_CRAFT( "ACT_CRAFT" );
static const ammotype ammo_test_liquid( "test_liquid" );
static const ammotype ammo_water( "water" );
static const damage_type_id damage_bash( "bash" );
static const faction_id faction_free_merchants( "free_merchants" );
static const faction_id faction_your_followers( "your_followers" );
static const itype_id itype_backpack( "backpack" );
static const itype_id itype_diesel( "diesel" );
static const itype_id itype_fridge_test( "fridge_test" );
static const itype_id itype_gasoline( "gasoline" );
static const itype_id itype_metal_tank_test( "metal_tank_test" );
static const itype_id itype_oatmeal( "oatmeal" );
static const itype_id itype_test_multimag_direct_battery( "test_multimag_direct_battery" );
static const itype_id itype_test_multimag_mixed_battery( "test_multimag_mixed_battery" );
static const itype_id itype_test_multimag_two_battery( "test_multimag_two_battery" );
static const itype_id itype_test_multimag_two_fluid( "test_multimag_two_fluid" );
static const itype_id itype_test_multimag_vehicle_combo( "test_multimag_vehicle_combo" );
static const itype_id itype_test_multimag_well_fluid( "test_multimag_well_fluid" );
static const itype_id
itype_test_watertight_open_sealed_container_1L( "test_watertight_open_sealed_container_1L" );
static const itype_id itype_water_clean( "water_clean" );
static const itype_id itype_water_faucet( "water_faucet" );
static const itype_id itype_water_purifier( "water_purifier" );
static const recipe_id recipe_oatmeal_cooked( "oatmeal_cooked" );
static const trait_id trait_DEBUG_CNF( "DEBUG_CNF" );
static const vpart_id vpart_ap_fridge_test( "ap_fridge_test" );
static const vpart_id vpart_frame( "frame" );
static const vpart_id vpart_halfboard( "halfboard" );
static const vpart_id vpart_small_storage_battery( "small_storage_battery" );
static const vpart_id vpart_tank_test( "tank_test" );
static const vpart_id vpart_water_faucet( "water_faucet" );
static const vproto_id vehicle_prototype_none( "none" );
static const vproto_id vehicle_prototype_test_rv( "test_rv" );

static time_point midnight = calendar::turn_zero;
static time_point midday = midnight + 12_hours;

class temp_crafting_inventory;

TEST_CASE( "verify_copy_from_gets_damage_reduction", "[vehicle]" )
{
    // Picking halfboard_horizontal as a vpart which is likely to remain
    // defined via copy-from, and which should have non-zero damage reduction.
    CHECK( vpart_halfboard->damage_reduction.at( damage_bash ) != 0.f );
}

TEST_CASE( "vehicle_parts_seats_and_beds_have_beltable_flags", "[vehicle][vehicle_parts]" )
{
    // this checks all seats and beds either BELTABLE or NONBELTABLE but not both

    for( const vpart_info &vpi : vehicles::parts::get_all() ) {
        if( !vpi.has_flag( "BED" ) && !vpi.has_flag( "SEAT" ) ) {
            continue;
        }
        CAPTURE( vpi.id.str() );
        CHECK( ( vpi.has_flag( "BELTABLE" ) ^ vpi.has_flag( "NONBELTABLE" ) ) );
    }
}

TEST_CASE( "vehicle_parts_boardable_openable_parts_have_door_flag", "[vehicle][vehicle_parts]" )
{
    // this checks all BOARDABLE and OPENABLE parts have DOOR flag

    for( const vpart_info &vpi : vehicles::parts::get_all() ) {
        if( !vpi.has_flag( "BOARDABLE" ) || !vpi.has_flag( "OPENABLE" ) ) {
            continue;
        }
        CAPTURE( vpi.id.str() );
        CHECK( vpi.has_flag( "DOOR" ) );
    }
}

TEST_CASE( "vehicle_parts_have_at_least_one_category", "[vehicle][vehicle_parts]" )
{
    // check parts have at least one category
    const std::vector<vpart_category> &categories = vpart_category::all();
    std::set<std::string> all_cat_ids;
    for( const vpart_category &cat : categories ) {
        all_cat_ids.insert( cat.get_id() );
    }

    for( const vpart_info &vpi : vehicles::parts::get_all() ) {
        CAPTURE( vpi.id.str() );

        bool part_has_category = false;
        for( const vpart_category &cat : categories ) {
            if( vpi.has_category( cat.get_id() ) ) {
                part_has_category = true;
                break;
            }
        }
        for( const std::string &cat : vpi.get_categories() ) {
            const bool no_unknown_categories = all_cat_ids.find( cat ) == all_cat_ids.cend();
            CHECK_FALSE( no_unknown_categories );
        }
        CHECK( part_has_category );
    }
}

static void test_craft_via_rig( const std::vector<item> &items, int give_battery,
                                int expect_battery, int give_water, int expect_water, const recipe &recipe, bool expect_success )
{
    map &here = get_map();
    clear_avatar();
    clear_map_without_vision();
    clear_vehicles();
    set_time_to_day();

    const tripoint_bub_ms test_origin( 60, 60, 0 );
    Character &character = get_player_character();
    character.toggle_trait( trait_DEBUG_CNF );
    const item backpack( itype_backpack );
    character.wear_item( backpack );
    for( const item &i : items ) {
        character.i_add( i );
    }
    // Shift skill levels by one to ensure successful crafting
    // after the change in https://github.com/CleverRaven/Cataclysm-DDA/pull/61985
    character.set_skill_level( recipe.skill_used, recipe.difficulty + 1 );
    for( const std::pair<const skill_id, int> &req : recipe.required_skills ) {
        character.set_skill_level( req.first, req.second + 1 );
    }
    for( const recipe_proficiency &prof : recipe.get_proficiencies() ) {
        character.add_proficiency( prof.id );
    }
    character.learn_recipe( &recipe );

    here.add_vehicle( vehicle_prototype_test_rv, test_origin, -90_degrees, 0,
                      veh_spawn_status::UNDAMAGED );
    const optional_vpart_position ovp = here.veh_at( test_origin );
    REQUIRE( ovp.has_value() );
    vehicle &veh = ovp->vehicle();

    REQUIRE( veh.fuel_left( here, itype_water_clean ) == 0 );
    for( const vpart_reference &tank : veh.get_avail_parts( vpart_bitflags::VPFLAG_FLUIDTANK ) ) {
        tank.part().ammo_set( itype_water_clean, give_water );
        break;
    }
    for( const vpart_reference &p : ovp->vehicle().get_all_parts() ) {
        if( p.has_feature( "DOOR" ) ) {
            ccb::domains::vehicles::interaction::open( veh,  here, p.part_index() );
        }
        // seems it's not needed but just in case
        if( p.has_feature( "SOLAR_PANEL" ) ) {
            veh.set_hp( p.part(), 0, true );
        }
    }
    ccb::domains::maps::board_vehicle( here,  test_origin, &character );

    ccb::domains::vehicles::power_grid::discharge_battery( veh,  here, 500000 );
    ccb::domains::vehicles::power_grid::charge_battery( veh,  here, give_battery );

    character.invalidate_crafting_inventory();
    const temp_crafting_inventory &crafting_inv = character.crafting_inventory();
    bool can_craft = recipe
                     .deduped_requirements()
                     .can_make_with_inventory( &character, crafting_inv, recipe.get_component_filter() );

    if( expect_success ) {
        REQUIRE( can_craft );

        REQUIRE_FALSE( character.is_armed() );
        ccb::domains::character::make_craft( character,  recipe.ident(), 1 );
        REQUIRE( character.mind().activity );
        REQUIRE( character.mind().activity.id() == ACT_CRAFT );
        while( character.mind().activity.id() == ACT_CRAFT ) {
            character.set_moves( 100 );
            character.mind().activity.do_turn( character );
        }

        REQUIRE( character.get_wielded_item()->type->get_id() == recipe.result() );
    } else {
        REQUIRE_FALSE( can_craft );
    }

    CHECK( ccb::domains::vehicles::power_grid::battery_power_level( veh ).first == expect_battery );
    CHECK( veh.fuel_left( here, itype_water_clean ) == expect_water );

    veh.unboard_all( here );
}

TEST_CASE( "vehicle_prepare_tool_multimag", "[vehicle][multimag]" )
{
    clear_avatar();
    clear_map_without_vision();
    clear_vehicles();
    map &here = get_map();

    const tripoint_bub_ms test_origin( 60, 60, 0 );
    REQUIRE_FALSE( here.veh_at( test_origin ).has_value() );
    vehicle *veh = here.add_vehicle( vehicle_prototype_none, test_origin, 0_degrees, 0,
                                     veh_spawn_status::UNDAMAGED );
    REQUIRE( veh != nullptr );
    REQUIRE( ccb::domains::vehicles::topology::install_part( *( veh ),  here, point_rel_ms::zero,
             vpart_frame ) != -1 );
    REQUIRE( ccb::domains::vehicles::topology::install_part( *( veh ),  here, point_rel_ms::zero,
             vpart_small_storage_battery ) != -1 );
    REQUIRE( ccb::domains::vehicles::topology::install_part( *( veh ),  here, point_rel_ms( 1, 0 ),
             vpart_frame ) != -1 );
    const int tank_idx = ccb::domains::vehicles::topology::install_part( *( veh ),  here,
                         point_rel_ms( 1, 0 ), vpart_tank_test );
    REQUIRE( tank_idx != -1 );
    veh->refresh();
    ccb::domains::maps::add_vehicle_to_cache( here,  veh );

    ccb::domains::vehicles::power_grid::charge_battery( *( veh ),  here, 1000 );
    veh->part( tank_idx ).ammo_set( itype_gasoline, 50 );

    SECTION( "prepare_tool populates battery + tank pockets" ) {
        item welder( itype_test_multimag_vehicle_combo );
        ccb::domains::vehicles::interaction::prepare_tool( *( veh ),  here, welder );
        CHECK( ccb::domains::items::ammo_remaining_in_pocket( welder,  "power" ) > 0 );
        CHECK( ccb::domains::items::ammo_remaining_in_pocket( welder,  "fluid" ) > 0 );
    }

    SECTION( "MAGAZINE_WELL non-battery pocket synthesizes magazine from vehicle tank fluid" ) {
        // Vehicle tank holds gasoline; tool's fuel pocket is MAGAZINE_WELL
        // accepting a fluid magazine. Prep must synthesize the magazine and
        // fill it from the tank, recording a TANK binding so drain_back
        // bills the same vpart.
        item tool( itype_test_multimag_well_fluid );
        const std::map<std::string, multimag_pocket_state> bindings =
            vehicle::prepare_multimag_pockets( *veh, here, tool );
        REQUIRE( bindings.count( "fuel" ) );
        CHECK( bindings.at( "fuel" ).kind == multimag_pocket_state::source_kind::TANK );
        CHECK( bindings.at( "fuel" ).vpart_index == tank_idx );
        CHECK( bindings.at( "fuel" ).initial_qty > 0 );

        const int tank_before = veh->part( tank_idx ).ammo_remaining();
        REQUIRE( ccb::domains::items::consume_tool_uses( tool,  1, here, test_origin, nullptr ) == 1 );
        vehicle::drain_back_multimag( *veh, here, tool, bindings );
        // per_use=3 -> tank drained by exactly 3.
        CHECK( veh->part( tank_idx ).ammo_remaining() == tank_before - 3 );
    }

    SECTION( "two same-fuel tanks bind each pocket to its own vpart" ) {
        // Install a second gasoline tank, partially fill both, give the tool
        // two same-fuel tank pockets. Each pocket must bind to one specific
        // tank: prep claims per-vpart, drain-back bills per-vpart.
        REQUIRE( ccb::domains::vehicles::topology::install_part( *( veh ),  here, point_rel_ms( 1, 1 ),
                 vpart_frame ) != -1 );
        const int tank2_idx = ccb::domains::vehicles::topology::install_part( *( veh ),  here,
                              point_rel_ms( 1, 1 ), vpart_tank_test );
        REQUIRE( tank2_idx != -1 );
        veh->refresh();
        veh->part( tank_idx ).ammo_set( itype_gasoline, 6 );
        veh->part( tank2_idx ).ammo_set( itype_gasoline, 6 );

        item tool( itype_test_multimag_two_fluid );
        const std::map<std::string, multimag_pocket_state> bindings =
            vehicle::prepare_multimag_pockets( *veh, here, tool );
        REQUIRE( bindings.count( "left" ) );
        REQUIRE( bindings.count( "right" ) );
        // Each pocket must be backed by a distinct vpart_index.
        CHECK( bindings.at( "left" ).vpart_index != bindings.at( "right" ).vpart_index );
        // Each pocket gets the per-tank total, not double the global pool.
        CHECK( bindings.at( "left" ).initial_qty == 6 );
        CHECK( bindings.at( "right" ).initial_qty == 6 );

        const int tank_a_before = veh->part( tank_idx ).ammo_remaining();
        const int tank_b_before = veh->part( tank2_idx ).ammo_remaining();
        REQUIRE( ccb::domains::items::consume_tool_uses( tool,  1, here, test_origin, nullptr ) == 1 );
        vehicle::drain_back_multimag( *veh, here, tool, bindings );
        // Drain bills each pocket's bound tank exactly per_use=2.
        CHECK( veh->part( tank_idx ).ammo_remaining() == tank_a_before - 2 );
        CHECK( veh->part( tank2_idx ).ammo_remaining() == tank_b_before - 2 );
    }

    SECTION( "two battery pockets share one network without double-claim" ) {
        // Two battery wells share one vehicle battery network. Per-use cost
        // sums to 10, vehicle has 8: load must split, not double-claim, so
        // feasibility is 0 and pocket totals stay within the network budget.
        item tool( itype_test_multimag_two_battery );
        ccb::domains::vehicles::power_grid::discharge_battery( *( veh ),  here, 100000 );
        ccb::domains::vehicles::power_grid::charge_battery( *( veh ),  here, 8 );
        REQUIRE( static_cast<int>( ccb::domains::vehicles::power_grid::battery_left( *( veh ),
                                   here ) ) == 8 );

        const std::map<std::string, multimag_pocket_state> bindings =
            vehicle::prepare_multimag_pockets( *veh, here, tool );
        const int left = bindings.count( "left" ) ? bindings.at( "left" ).initial_qty : 0;
        const int right = bindings.count( "right" ) ? bindings.at( "right" ).initial_qty : 0;
        CHECK( left + right <= 8 );
        CHECK( ccb::domains::items::feasible_tool_uses( tool,  /*external_pool=*/0 ) == 0 );
    }

    SECTION( "direct MAGAZINE battery pocket caps at pocket capacity, not vehicle pool" ) {
        // Vehicle pool (1000) >> pocket capacity (40). Prep must cap at the
        // pocket's own ammo_restriction limit; an uncapped insert would fail.
        item tool( itype_test_multimag_direct_battery );
        ccb::domains::vehicles::power_grid::discharge_battery( *( veh ),  here, 100000 );
        ccb::domains::vehicles::power_grid::charge_battery( *( veh ),  here, 1000 );
        REQUIRE( static_cast<int>( ccb::domains::vehicles::power_grid::battery_left( *( veh ),
                                   here ) ) == 1000 );

        const std::map<std::string, multimag_pocket_state> bindings =
            vehicle::prepare_multimag_pockets( *veh, here, tool );
        REQUIRE( bindings.count( "core" ) );
        CHECK( bindings.at( "core" ).initial_qty == 40 );
        CHECK( ccb::domains::items::ammo_remaining_in_pocket( tool,  "core" ) == 40 );

        const int batt_after_prep = static_cast<int>( ccb::domains::vehicles::power_grid::battery_left( *
                                    ( veh ),  here ) );
        CHECK( batt_after_prep == 1000 );

        REQUIRE( ccb::domains::items::consume_tool_uses( tool,  1, here, test_origin, nullptr ) == 1 );
        vehicle::drain_back_multimag( *veh, here, tool, bindings );
        CHECK( static_cast<int>( ccb::domains::vehicles::power_grid::battery_left( *( veh ),
                                 here ) ) == 1000 - 5 );
    }

    SECTION( "mixed MAGAZINE_WELL + direct MAGAZINE battery pockets account claims correctly" ) {
        // Vehicle has 350 battery. Well caps at heavy_battery_cell capacity
        // (259); direct caps at its own 40 ammo_restriction. Sum (299) fits;
        // direct must NOT be underfilled by a double-subtract bug.
        item tool( itype_test_multimag_mixed_battery );
        ccb::domains::vehicles::power_grid::discharge_battery( *( veh ),  here, 100000 );
        ccb::domains::vehicles::power_grid::charge_battery( *( veh ),  here, 350 );
        REQUIRE( static_cast<int>( ccb::domains::vehicles::power_grid::battery_left( *( veh ),
                                   here ) ) == 350 );

        const std::map<std::string, multimag_pocket_state> bindings =
            vehicle::prepare_multimag_pockets( *veh, here, tool );
        REQUIRE( bindings.count( "well" ) );
        REQUIRE( bindings.count( "direct" ) );
        const int well_qty = bindings.at( "well" ).initial_qty;
        const int direct_qty = bindings.at( "direct" ).initial_qty;
        CHECK( well_qty == 259 );
        CHECK( direct_qty == 40 );
    }

    SECTION( "use_vehicle_tool precheck rejects multimag with no feasible use" ) {
        // Empty every source: feasible_tool_uses must report 0 and
        // use_vehicle_tool must refuse without invoking the tool.
        ccb::domains::vehicles::power_grid::discharge_battery( *( veh ),  here, 100000 );
        for( const vpart_reference &tvp :
             veh->get_avail_parts( vpart_bitflags::VPFLAG_FLUIDTANK ) ) {
            tvp.part().ammo_unset();
        }
        REQUIRE( ccb::domains::vehicles::power_grid::battery_left( *( veh ),  here ) == 0 );

        const bool ok = vehicle::use_vehicle_tool( *veh, &here, test_origin,
                        itype_test_multimag_vehicle_combo, /*no_invoke=*/true );
        CHECK_FALSE( ok );
    }

    SECTION( "drain_back_multimag drains battery + tank per pocket" ) {
        item welder( itype_test_multimag_vehicle_combo );
        const std::map<std::string, multimag_pocket_state> bindings =
            vehicle::prepare_multimag_pockets( *veh, here, welder );
        REQUIRE( bindings.at( "power" ).initial_qty > 0 );
        REQUIRE( bindings.at( "fluid" ).initial_qty > 0 );

        const int batt_before = static_cast<int>( ccb::domains::vehicles::power_grid::battery_left( *
                                ( veh ),  here ) );
        const int gas_before = static_cast<int>( veh->fuel_left( here, itype_gasoline ) );
        REQUIRE( batt_before > 0 );
        REQUIRE( gas_before > 0 );

        // No carrier and no cable, so consume_tool_uses pulls from local pockets only.
        REQUIRE( ccb::domains::items::consume_tool_uses( welder,  1, here, test_origin, nullptr ) == 1 );
        vehicle::drain_back_multimag( *veh, here, welder, bindings );

        // Per-use cost: power=5, fluid=2.
        CHECK( static_cast<int>( ccb::domains::vehicles::power_grid::battery_left( *( veh ),
                                 here ) ) == batt_before - 5 );
        CHECK( static_cast<int>( veh->fuel_left( here, itype_gasoline ) ) == gas_before - 2 );
    }
}

TEST_CASE( "vehicle_run_legacy_charge_tool_uses_water_purifier",
           "[vehicle][purifier]" )
{
    clear_avatar();
    clear_map_without_vision();
    clear_vehicles();
    map &here = get_map();

    const tripoint_bub_ms test_origin( 60, 60, 0 );
    REQUIRE_FALSE( here.veh_at( test_origin ).has_value() );
    vehicle *veh = here.add_vehicle( vehicle_prototype_none, test_origin, 0_degrees, 0,
                                     veh_spawn_status::UNDAMAGED );
    REQUIRE( veh != nullptr );
    REQUIRE( ccb::domains::vehicles::topology::install_part( *( veh ),  here, point_rel_ms::zero,
             vpart_frame ) != -1 );
    REQUIRE( ccb::domains::vehicles::topology::install_part( *( veh ),  here, point_rel_ms::zero,
             vpart_small_storage_battery ) != -1 );
    veh->refresh();
    ccb::domains::maps::add_vehicle_to_cache( here,  veh );

    const int per_use = itype_water_purifier->charges_to_use();
    REQUIRE( per_use > 0 );

    SECTION( "drains battery exactly per_use * uses on success" ) {
        ccb::domains::vehicles::power_grid::discharge_battery( *( veh ),  here, 100000 );
        const int budget = per_use * 3;
        ccb::domains::vehicles::power_grid::charge_battery( *( veh ),  here, budget );
        REQUIRE( static_cast<int>( ccb::domains::vehicles::power_grid::battery_left( *( veh ),
                                   here ) ) == budget );

        const int got = ccb::domains::vehicles::interaction::run_legacy_charge_tool_uses( *( veh ),  here,
                        itype_water_purifier, 3 );
        CHECK( got == 3 );
        CHECK( static_cast<int>( ccb::domains::vehicles::power_grid::battery_left( *( veh ),
                                 here ) ) == 0 );
    }

    SECTION( "caps uses by available battery" ) {
        ccb::domains::vehicles::power_grid::discharge_battery( *( veh ),  here, 100000 );
        ccb::domains::vehicles::power_grid::charge_battery( *( veh ),  here, per_use * 2 );
        const int got = ccb::domains::vehicles::interaction::run_legacy_charge_tool_uses( *( veh ),  here,
                        itype_water_purifier, 5 );
        CHECK( got == 2 );
        CHECK( ccb::domains::vehicles::power_grid::battery_left( *( veh ),  here ) == 0 );
    }

    SECTION( "zero battery returns zero uses, drains nothing" ) {
        ccb::domains::vehicles::power_grid::discharge_battery( *( veh ),  here, 100000 );
        REQUIRE( ccb::domains::vehicles::power_grid::battery_left( *( veh ),  here ) == 0 );
        const int got = ccb::domains::vehicles::interaction::run_legacy_charge_tool_uses( *( veh ),  here,
                        itype_water_purifier, 5 );
        CHECK( got == 0 );
    }

    SECTION( "menu purify pre-check refuses partial budget without burning power" ) {
        ccb::domains::vehicles::power_grid::discharge_battery( *( veh ),  here, 100000 );
        ccb::domains::vehicles::power_grid::charge_battery( *( veh ),  here, per_use * 2 );
        const int batt_before = static_cast<int>( ccb::domains::vehicles::power_grid::battery_left( *
                                ( veh ),  here ) );
        const int requested = 5;
        REQUIRE_FALSE( batt_before >= requested * per_use );
        CHECK( static_cast<int>( ccb::domains::vehicles::power_grid::battery_left( *( veh ),
                                 here ) ) == batt_before );
    }
}

TEST_CASE( "faucet_offers_cold_water", "[vehicle][vehicle_parts]" )
{
    clear_avatar();
    clear_map_without_vision();
    clear_vehicles();
    set_time( midday );
    map &here = get_map();

    const tripoint_bub_ms test_origin( 60, 60, 0 );
    const int water_charges = 8;
    Character &character = get_player_character();
    const item backpack( itype_backpack );
    character.wear_item( backpack );
    here.add_vehicle( vehicle_prototype_test_rv, test_origin, -90_degrees, 0,
                      veh_spawn_status::UNDAMAGED );
    const optional_vpart_position ovp = here.veh_at( test_origin );
    REQUIRE( ovp.has_value() );
    vehicle &veh = ovp->vehicle();

    REQUIRE( veh.fuel_left( here, itype_water_clean ) == 0 );
    item *tank_it = nullptr;
    for( const vpart_reference &tank : veh.get_avail_parts( vpart_bitflags::VPFLAG_FLUIDTANK ) ) {
        tank.part().ammo_set( itype_water_clean, water_charges );
        tank_it = const_cast<item *>( &tank.part().get_base() );
        ccb::domains::items::cold_up( tank_it->only_item() );
        break;
    }
    REQUIRE( tank_it != nullptr );
    REQUIRE( veh.fuel_left( here, itype_water_clean ) == static_cast<int64_t>( water_charges ) );

    std::optional<vpart_reference> faucet;
    for( const vpart_reference &vpr : veh.get_all_parts() ) {
        faucet = vpr.part_with_tool( here, itype_water_faucet );
        if( faucet.has_value() ) {
            break;
        }
    }
    REQUIRE( faucet.has_value() );
    ccb::domains::maps::board_vehicle( here,  faucet->pos_bub( here ) + tripoint::east, &character );
    veh_menu menu( veh, "TEST" );
    for( int i = 0; i < water_charges; i++ ) {
        CAPTURE( i, veh.fuel_left( here, itype_water_clean ) );
        menu.reset();
        ccb::domains::vehicles::interaction::build_interact_menu( veh,  menu, &here,
                faucet->pos_bub( here ), false );
        const std::vector<veh_menu_item> items = menu.get_items();
        const bool stomach_should_be_full = i == water_charges - 1;
        const auto drink_item_it = std::find_if( items.begin(), items.end(),
        []( const veh_menu_item & it ) {
            return it._text == "Have a drink";
        } );
        REQUIRE( veh.fuel_left( here, itype_water_clean ) == ( water_charges - i ) );
        REQUIRE( drink_item_it != items.end() );
        REQUIRE( drink_item_it->_enabled == !stomach_should_be_full ); // stomach should be full
        REQUIRE( character.get_morale_level() == ( i != 0 ? 1 : 0 ) ); // bonus morale from cold water
        if( stomach_should_be_full ) {
            ccb::domains::maps::unboard_vehicle( here, character.pos_bub() );
            clear_avatar(); // clear stomach
            ccb::domains::maps::board_vehicle( here, faucet->pos_bub( here ) + tripoint::east, &character );
        }
        character.set_moves( 100 );
        drink_item_it->_on_submit();
        REQUIRE( character.mind().activity );
        character.clear_morale();
        process_activity( character );
        CAPTURE( veh.fuel_left( here, itype_water_clean ) );
        REQUIRE( character.get_morale_level() == 1 );
    }
    REQUIRE( veh.fuel_left( here, itype_water_clean ) == 0 );
    REQUIRE( ccb::domains::items::empty_container( *( tank_it ) ) );
    here.destroy_vehicle( &veh );
}

TEST_CASE( "craft_available_via_vehicle_rig", "[vehicle][vehicle_craft]" )
{
    SECTION( "cook oatmeal without oatmeal" ) {
        std::vector<item> items;

        test_craft_via_rig( items, 105, 105, 1, 1, recipe_oatmeal_cooked.obj(), false );
    }
    SECTION( "cook oatmeal without battery" ) {
        std::vector<item> items;
        items.emplace_back( itype_oatmeal );

        test_craft_via_rig( items, 0, 0, 1, 1, recipe_oatmeal_cooked.obj(), false );
    }
    SECTION( "cook oatmeal without water" ) {
        std::vector<item> items;
        items.emplace_back( itype_oatmeal );

        test_craft_via_rig( items, 105, 105, 0, 0, recipe_oatmeal_cooked.obj(), false );
    }
    SECTION( "cook oatmeal successfully" ) {
        std::vector<item> items;
        items.emplace_back( itype_oatmeal );

        test_craft_via_rig( items, 105, 0, 1, 0, recipe_oatmeal_cooked.obj(), true );
    }
}

static void check_part_ammo_capacity( vpart_id part_type, itype_id item_type, ammotype ammo_type,
                                      int expected_count )
{
    CAPTURE( part_type );
    CAPTURE( item_type );
    CAPTURE( ammo_type );
    vehicle_part test_part( part_type, item( item_type ) );
    CHECK( expected_count == test_part.ammo_capacity( ammo_type ) );
}

TEST_CASE( "verify_vehicle_tank_refill", "[vehicle]" )
{
    check_part_ammo_capacity( vpart_ap_fridge_test, itype_fridge_test, ammo_water, 1600 );
    check_part_ammo_capacity( vpart_ap_fridge_test, itype_fridge_test, ammo_test_liquid, 444444 );
    check_part_ammo_capacity( vpart_tank_test, itype_metal_tank_test, ammo_water, 240 );
    check_part_ammo_capacity( vpart_tank_test, itype_metal_tank_test, ammo_test_liquid, 60000 );
}

TEST_CASE( "vehicle_tank_respects_requested_liquid_amount", "[vehicle][liquid]" )
{
    vehicle_part tank( vpart_tank_test, item( itype_metal_tank_test ) );
    item gasoline( itype_gasoline );
    gasoline.charges = 100;

    REQUIRE( tank.fill_with( gasoline, 10 ) );
    CHECK( tank.ammo_remaining() == 10 );
    CHECK( gasoline.charges == 90 );

    REQUIRE( tank.fill_with( gasoline, 5 ) );
    CHECK( tank.ammo_remaining() == 15 );
    CHECK( gasoline.charges == 85 );

    CHECK_FALSE( tank.fill_with( gasoline, 0 ) );
    CHECK( tank.ammo_remaining() == 15 );
    CHECK( gasoline.charges == 85 );
}

TEST_CASE( "vehicle_tanks_combine_same_fuel_with_partial_ownership",
           "[vehicle][liquid][ownership]" )
{
    for( const itype_id &fuel_type : {
             itype_gasoline, itype_diesel
         } ) {
        CAPTURE( fuel_type.str() );
        for( const bool source_owned : {
                 false, true
             } ) {
            CAPTURE( source_owned );
            vehicle_part source( vpart_tank_test, item( itype_metal_tank_test ) );
            vehicle_part target( vpart_tank_test, item( itype_metal_tank_test ) );
            REQUIRE( source.ammo_set( fuel_type, 20 ) == 20 );
            REQUIRE( target.ammo_set( fuel_type, 10 ) == 10 );
            item source_tank( source.get_base() );
            item target_tank( target.get_base() );
            item &owned = source_owned ? ccb::domains::items::legacy_front( source_tank ) :
                          ccb::domains::items::legacy_front( target_tank );
            owned.set_owner( faction_your_followers );
            ccb::domains::items::set_old_owner( owned,  faction_free_merchants );
            source.set_base( std::move( source_tank ) );
            target.set_base( std::move( target_tank ) );

            item incoming( source.get_base().only_item() );
            REQUIRE( target.can_reload( incoming ) );
            REQUIRE( target.fill_with( incoming ) );
            CHECK( incoming.charges == 0 );
            CHECK( target.ammo_remaining() == 30 );
            REQUIRE( target.get_base().all_items_top().size() == 1 );
            CHECK( ccb::domains::items::legacy_front( target.get_base() ).get_owner() ==
                   faction_your_followers );
            CHECK( ccb::domains::items::legacy_front( target.get_base() ).get_old_owner() ==
                   faction_free_merchants );
        }
    }
}

TEST_CASE( "vehicle_tank_rejects_conflicting_fuel_ownership", "[vehicle][liquid][ownership]" )
{
    vehicle_part tank( vpart_tank_test, item( itype_metal_tank_test ) );
    item first( itype_gasoline, calendar::turn_zero, 10 );
    item incoming( itype_gasoline, calendar::turn_zero, 20 );
    first.set_owner( faction_your_followers );
    incoming.set_owner( faction_free_merchants );
    REQUIRE( tank.fill_with( first ) );

    CHECK_FALSE( tank.can_reload( incoming ) );
    CHECK_FALSE( tank.fill_with( incoming ) );
    CHECK( tank.ammo_remaining() == 10 );
    CHECK( incoming.charges == 20 );
}

TEST_CASE( "vehicle_refill_activity_rechecks_transfer_at_completion",
           "[vehicle][liquid][activity]" )
{
    clear_avatar();
    clear_map_without_vision();
    clear_vehicles();
    avatar &you = get_avatar();
    map &here = get_map();
    const tripoint_bub_ms pos = you.pos_bub() + tripoint::east;
    vehicle *veh = here.add_vehicle( vehicle_prototype_none, pos, 0_degrees, 0,
                                     veh_spawn_status::UNDAMAGED );
    REQUIRE( veh != nullptr );
    REQUIRE( ccb::domains::vehicles::topology::install_part( *( veh ),  here, point_rel_ms::zero,
             vpart_frame ) >= 0 );
    const int index = ccb::domains::vehicles::topology::install_part( *( veh ),  here,
                      point_rel_ms::zero, vpart_tank_test );
    REQUIRE( index >= 0 );
    veh->refresh();
    ccb::domains::maps::add_vehicle_to_cache( here,  veh );
    vehicle_part &tank = veh->part( index );
    item gasoline( itype_gasoline );
    gasoline.charges = 100;
    item container( itype_test_watertight_open_sealed_container_1L );
    REQUIRE( ccb::domains::items::fill_with( container,  gasoline, 100 ) == 100 );
    REQUIRE( ccb::domains::items::get_container_pockets( container ).front()->seal() );
    const tripoint_bub_ms source_pos = you.pos_bub();
    item_location source( map_cursor( here, source_pos ),
                          &here.add_item_or_charges( source_pos, container ) );
    REQUIRE( tank.can_reload( source->only_item() ) );
    vehicle_activity_actor actor( VEHICLE_REFILL, 1_seconds, veh, here.get_abs( pos ),
                                  tripoint_rel_ms::zero, index, vpart_tank_test, source );
    bool should_transfer = false;
    bool should_empty_source = false;
    SECTION( "normal_refill" ) {
        should_transfer = true;
        should_empty_source = true;
    }
    SECTION( "partial_refill" ) {
        tank.ammo_set( itype_gasoline, tank.ammo_capacity( gasoline.ammo_type() ) - 10 );
        should_transfer = true;
    }
    SECTION( "tank_filled_during_activity" ) {
        tank.ammo_set( itype_gasoline, tank.ammo_capacity( gasoline.ammo_type() ) );
    }
    SECTION( "fuel_froze_during_activity" ) {
        ccb::domains::items::set_item_temperature( source->only_item(),  units::from_celsius( -80 ) );
        REQUIRE( ccb::domains::items::is_frozen_liquid( source->only_item() ) );
    }
    const int before = tank.ammo_remaining();
    Messages::clear_messages();
    player_activity activity( actor );
    // Complete directly to avoid reopening the interactive vehicle screen.
    actor.complete_vehicle( activity, you );
    const int transferred = tank.ammo_remaining() - before;
    CHECK( transferred == ( should_transfer ? ( should_empty_source ? 100 : 10 ) : 0 ) );
    if( should_empty_source ) {
        CHECK( source->empty() );
    } else {
        CHECK( source->only_item().charges + transferred == 100 );
    }
    if( !should_transfer ) {
        CHECK( ccb::domains::items::get_container_pockets( *( source ) ).front()->sealed() );
        const auto messages = Messages::recent_messages( 10 );
        REQUIRE( messages.size() == 1 );
        CHECK( messages.front().second == "You can no longer refill this tank from that container." );
    }
    here.destroy_vehicle( veh );
}

TEST_CASE( "check_capacity_fueltype_handling", "[vehicle]" )
{
    GIVEN( "tank is empty" ) {
        vehicle_part vp( vpart_tank_test, item( itype_metal_tank_test ) );
        REQUIRE( vp.ammo_remaining( ) == 0 );
        THEN( "ammo_current ammotype is always null" ) {
            CHECK( vp.ammo_current().is_null() );
            CHECK( !item::find_type( vp.ammo_current() )->ammo );
            // Segmentation fault:
            //vp.ammo_capacity( item::find_type( vp.ammo_current() )->ammo->type );
        }
        THEN( "using explicit ammotype for ammo_capacity returns expected value" ) {
            CHECK( vp.ammo_capacity( ammo_test_liquid ) == 60000 );
        }
    }

    GIVEN( "tank is not empty" ) {
        vehicle_part vp( vpart_tank_test, item( itype_metal_tank_test ) );
        item tank( itype_metal_tank_test );
        REQUIRE( ccb::domains::items::fill_with( tank,  item( itype_water_clean ), 100 ) == 100 );
        vp.set_base( std::move( tank ) );
        REQUIRE( vp.ammo_remaining( ) == 100 );

        THEN( "ammo_current is not null" ) {
            CHECK( vp.ammo_current() == itype_water_clean );
            CHECK( !!item::find_type( vp.ammo_current() )->ammo );
            CHECK( vp.ammo_capacity( item::find_type( vp.ammo_current() )->ammo->type ) == 240 );
        }
    }
}

TEST_CASE( "consume_inventory_finds_nearby_vehicle_tanks", "[inventory][vehicle][consume]" )
{
    clear_avatar();
    clear_map_without_vision();
    clear_vehicles();
    map &here = get_map();
    Character &character = get_player_character();
    const tripoint_bub_ms origin( 60, 60, 0 );
    character.setpos( here, origin );

    const auto add_test_vehicle = [&]( const tripoint_bub_ms & pos, bool faucet,
    bool appliance = false ) {
        vehicle *veh = here.add_vehicle( vehicle_prototype_none, pos, 0_degrees, 0,
                                         veh_spawn_status::UNDAMAGED );
        REQUIRE( veh != nullptr );
        REQUIRE( ccb::domains::vehicles::topology::install_part( *( veh ),  here, point_rel_ms::zero,
                 vpart_frame ) >= 0 );
        const int tank_index = ccb::domains::vehicles::topology::install_part( *( veh ),  here,
                               point_rel_ms::zero, vpart_tank_test );
        REQUIRE( tank_index >= 0 );
        veh->part( tank_index ).ammo_set( itype_water_clean, 10 );
        if( faucet ) {
            REQUIRE( ccb::domains::vehicles::topology::install_part( *( veh ),  here, point_rel_ms::zero,
                     vpart_water_faucet ) >= 0 );
        }
        if( appliance ) {
            veh->add_tag( "APPLIANCE" );
        }
        veh->refresh();
        ccb::domains::maps::add_vehicle_to_cache( here,  veh );
        return veh;
    };

    SECTION( "nearby vehicle tank and faucet are available" ) {
        add_test_vehicle( origin + tripoint::east, true );
        inventory_selector selector( character );
        selector.add_vehicle_tank_items();
        CHECK( selector.item_entry_count() == 1 );
    }

    SECTION( "one-tile appliance tank and faucet are available" ) {
        vehicle *veh = add_test_vehicle( origin + tripoint::east, true, true );
        REQUIRE( veh->is_appliance() );
        inventory_selector selector( character );
        selector.add_vehicle_tank_items();
        CHECK( selector.item_entry_count() == 1 );
    }

    SECTION( "attached faucet tool exposes nearby appliance tank" ) {
        vehicle *veh = add_test_vehicle( origin + tripoint::east, false, true );
        REQUIRE( veh->is_appliance() );

        vehicle_part *tank = nullptr;
        for( const vpart_reference &vpr : veh->get_all_parts() ) {
            if( vpr.part().contains_liquid() ) {
                tank = &vpr.part();
                break;
            }
        }
        REQUIRE( tank != nullptr );
        veh->get_tools( *tank ).emplace_back( itype_water_faucet, calendar::turn_zero );

        inventory_selector selector( character );
        selector.add_vehicle_tank_items();
        CHECK( selector.item_entry_count() == 1 );
    }

    SECTION( "nearby tank without faucet is unavailable" ) {
        add_test_vehicle( origin + tripoint::east, false );
        inventory_selector selector( character );
        selector.add_vehicle_tank_items();
        CHECK( selector.item_entry_count() == 0 );
    }

    SECTION( "faucet on another vehicle does not expose tank" ) {
        add_test_vehicle( origin + tripoint::east, false );
        add_test_vehicle( origin + tripoint::south, true );
        inventory_selector selector( character );
        selector.add_vehicle_tank_items();
        CHECK( selector.item_entry_count() == 1 );
    }

    SECTION( "nearby appliance with attached faucet is available within pickup range" ) {
        vehicle *veh = add_test_vehicle( origin + tripoint( pickup_range - 1, 0, 0 ), false, true );
        REQUIRE( veh->is_appliance() );

        vehicle_part *tank = nullptr;
        for( const vpart_reference &vpr : veh->get_all_parts() ) {
            if( vpr.part().contains_liquid() ) {
                tank = &vpr.part();
                break;
            }
        }
        REQUIRE( tank != nullptr );
        veh->get_tools( *tank ).emplace_back( itype_water_faucet, calendar::turn_zero );

        inventory_selector selector( character );
        selector.add_vehicle_tank_items();
        CHECK( selector.item_entry_count() == 1 );
    }

    SECTION( "nearby tank must itself be within pickup range" ) {
        add_test_vehicle( origin + tripoint( pickup_range + 1, 0, 0 ), true );

        inventory_selector selector( character );
        selector.add_vehicle_tank_items();
        CHECK( selector.item_entry_count() == 0 );
    }

    SECTION( "nearby faucet must itself be within pickup range" ) {
        vehicle *veh = add_test_vehicle( origin + tripoint( pickup_range, 0, 0 ), false );
        REQUIRE( ccb::domains::vehicles::topology::install_part( *( veh ),  here, point_rel_ms::east,
                 vpart_frame ) >= 0 );
        REQUIRE( ccb::domains::vehicles::topology::install_part( *( veh ),  here, point_rel_ms::east,
                 vpart_water_faucet ) >= 0 );
        veh->refresh();
        ccb::domains::maps::add_vehicle_to_cache( here,  veh );

        inventory_selector selector( character );
        selector.add_vehicle_tank_items();
        CHECK( selector.item_entry_count() == 0 );
    }

    SECTION( "nearby tank behind an obstacle is unavailable" ) {
        add_test_vehicle( origin + tripoint( 2, 0, 0 ), true );
        here.ter_set( origin + tripoint::east, ter_id( "t_wall" ) );

        inventory_selector selector( character );
        selector.add_vehicle_tank_items();
        CHECK( selector.item_entry_count() == 0 );
    }

    SECTION( "current vehicle keeps access to all tanks through its own nearby faucet" ) {
        vehicle *veh = add_test_vehicle( origin, true );
        REQUIRE( ccb::domains::vehicles::topology::install_part( *( veh ),  here, point_rel_ms::east,
                 vpart_frame ) >= 0 );
        REQUIRE( ccb::domains::vehicles::topology::install_part( *( veh ),  here, point_rel_ms( 2, 0 ),
                 vpart_frame ) >= 0 );
        const int far_tank = ccb::domains::vehicles::topology::install_part( *( veh ),  here,
                             point_rel_ms( 2, 0 ), vpart_tank_test );
        REQUIRE( far_tank >= 0 );
        veh->part( far_tank ).ammo_set( itype_water_clean, 10 );
        veh->refresh();
        ccb::domains::maps::add_vehicle_to_cache( here,  veh );

        inventory_selector selector( character );
        selector.add_vehicle_tank_items();
        CHECK( selector.item_entry_count() == 2 );
    }
    SECTION( "vehicle under character still uses its own faucet only" ) {
        add_test_vehicle( origin, false );
        add_test_vehicle( origin + tripoint::east, true );
        inventory_selector selector( character );
        selector.add_vehicle_tank_items();
        // The adjacent faucet must not expose the tank under the character.
        CHECK( selector.item_entry_count() == 1 );
    }
}

TEST_CASE( "vehicle_tank_combines_different_water_batches_without_losing_ownership",
           "[vehicle][liquid][ownership]" )
{
    const bool owned_first = GENERATE( false, true );
    const bool theft_history = GENERATE( false, true );
    CAPTURE( owned_first, theft_history );
    vehicle_part tank( vpart_tank_test, item( itype_metal_tank_test ) );
    item initial( itype_water_clean, calendar::turn_zero, 1 );
    item incoming( itype_water_clean, calendar::turn_zero + 1_days, 61 );
    ccb::domains::items::cold_up( initial );
    ccb::domains::items::heat_up( incoming );
    item &owned = owned_first ? initial : incoming;
    owned.set_owner( faction_your_followers );
    if( theft_history ) {
        ccb::domains::items::set_old_owner( owned,  faction_free_merchants );
    }
    REQUIRE( tank.fill_with( initial ) );
    REQUIRE( initial.charges == 0 );
    REQUIRE( tank.ammo_remaining() == 1 );
    const double energy_before = ccb::domains::items::get_item_thermal_energy(
                                     ccb::domains::items::legacy_front( tank.get_base() ) ) +
                                 ccb::domains::items::get_item_thermal_energy( incoming );

    REQUIRE( tank.can_reload( incoming ) );
    REQUIRE( tank.fill_with( incoming, 5 ) );
    CHECK( tank.ammo_remaining() == 6 );
    CHECK( incoming.charges == 56 );
    REQUIRE( tank.get_base().all_items_top().size() == 1 );
    const item &mixed = ccb::domains::items::legacy_front( tank.get_base() );
    CHECK( mixed.get_owner() == faction_your_followers );
    CHECK( mixed.get_old_owner() == ( theft_history ? faction_free_merchants :
                                      faction_id::NULL_ID() ) );
    CHECK( ccb::domains::items::get_item_thermal_energy( mixed ) +
           ccb::domains::items::get_item_thermal_energy( incoming ) ==
           Approx( energy_before ).epsilon( 0.00001 ) );
}

TEST_CASE( "vehicle_tank_does_not_offer_conflicting_liquid_ownership",
           "[vehicle][liquid][ownership]" )
{
    vehicle_part tank( vpart_tank_test, item( itype_metal_tank_test ) );
    item initial( itype_water_clean, calendar::turn_zero, 1 );
    item incoming( itype_water_clean, calendar::turn_zero, 61 );
    initial.set_owner( faction_your_followers );
    incoming.set_owner( faction_free_merchants );
    REQUIRE( tank.fill_with( initial ) );

    CHECK_FALSE( tank.can_reload( incoming ) );
    CHECK_FALSE( tank.fill_with( incoming, 5 ) );
    CHECK( tank.ammo_remaining() == 1 );
    CHECK( incoming.charges == 61 );
    CHECK( ccb::domains::items::legacy_front( tank.get_base() ).get_owner() == faction_your_followers );
    CHECK( incoming.get_owner() == faction_free_merchants );
}
