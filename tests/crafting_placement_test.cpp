#include <optional>
#include <string>
#include <vector>

#include "activities/player_activity.h"
#include "avatar.h"
#include "domains/systems/calendar.h"
#include "cata_catch.h"
#include "domains/systems/cata_scope_helpers.h"
#include "domains/systems/coordinates.h"
#include "domains/crafting/craft_command.h"
#include "domains/crafting/crafting.h"
#include "game.h"
#include "item.h"
#include "domains/items/item_components.h"
#include "domains/items/item_crafting_ops.h"
#include "domains/items/item_reload.h"
#include "domains/items/item_types.h"
#include "legacy_frontends/legacy_world_globals.h"
#include "domains/map/map.h"
#include "domains/map/map_helpers.h"
#include "map_helpers_tests.h"
#include "player_helpers.h"
#include "domains/map/point.h"
#include "domains/crafting/requirements.h"
#include "domains/systems/type_id.h"
#include "domains/systems/units.h"
#include "domains/vehicles/vehicle.h"
#include "domains/worldgen/weather.h"
#include "domains/map/map_items_ops.h"
#include "domains/map/map_vehicle_ops.h"
#include "domains/vehicles/vehicle_topology_ops.h"
#include "domains/character/char_crafting_ops.h"

class recipe;

static const activity_id ACT_CRAFT( "ACT_CRAFT" );
static const furn_str_id furn_f_cupboard( "f_cupboard" );
static const furn_str_id furn_f_sample_freezer( "f_sample_freezer" );
static const furn_str_id furn_f_workbench( "f_workbench" );
static const itype_id itype_2x4( "2x4" );
static const itype_id itype_soldering_iron_portable( "soldering_iron_portable" );
static const itype_id itype_test_rot_a( "test_rot_a" );
static const itype_id itype_test_rot_b( "test_rot_b" );
static const itype_id itype_test_rot_result_short( "test_rot_result_short" );
static const recipe_id recipe_cudgel_test_charged_fast_stepless(
    "cudgel_test_charged_fast_stepless" );
static const recipe_id recipe_test_rot_result_short_rot_auto_gate(
    "test_rot_result_short_rot_auto_gate" );
static const skill_id skill_fabrication( "fabrication" );
static const ter_str_id ter_t_pavement( "t_pavement" );
static const ter_str_id ter_t_rock( "t_rock" );
static const trait_id trait_DEBUG_CNF( "DEBUG_CNF" );
static const trait_id trait_DEBUG_HS( "DEBUG_HS" );
static const vpart_id vpart_cargo_space( "cargo_space" );
static const vpart_id vpart_frame( "frame" );
static const vproto_id vehicle_prototype_none( "none" );

// Item volume overrides use units of 250 ml.  Two separate boards can fit on
// nearby tiles while their combined in-progress craft exceeds one tile.
static item board_with_volume( int quarter_liters )
{
    item board( itype_2x4 );
    board.set_var( "volume", quarter_liters );
    return board;
}

TEST_CASE( "craft_placement_is_checked_before_material_and_tool_debits",
           "[crafting][placement]" )
{
    clear_avatar();
    clear_map_without_vision();
    map &here = get_map();
    avatar &you = get_avatar();
    const tripoint_bub_ms origin( 60, 60, 0 );
    you.setpos( here, origin );
    you.toggle_trait( trait_DEBUG_CNF );
    you.set_skill_level( skill_fabrication, 10 );
    const recipe &rec = recipe_cudgel_test_charged_fast_stepless.obj();
    you.learn_recipe( &rec );

    int board_volume = 2000;
    bool fits = true;
    SECTION( "exactly_one_thousand_liters" ) {}
    SECTION( "one_thousand_liters_plus_half_a_liter" ) {
        board_volume = 2001;
        fits = false;
    }
    SECTION( "oversized_batch" ) {
        board_volume = 2400;
        fits = false;
    }
    const tripoint_bub_ms supply_a = origin + tripoint( 3, 0, 0 );
    const tripoint_bub_ms supply_b = origin + tripoint( -3, 0, 0 );
    const tripoint_bub_ms tool_pos = origin + tripoint( 0, 3, 0 );
    REQUIRE_FALSE( here.add_item_or_charges( supply_a, board_with_volume( board_volume ) ).is_null() );
    REQUIRE_FALSE( here.add_item_or_charges( supply_b, board_with_volume( board_volume ) ).is_null() );
    item &tool = here.add_item_or_charges( tool_pos,
                                           tool_with_ammo( itype_soldering_iron_portable, 100 ) );
    item &second_tool = here.add_item_or_charges( tool_pos,
                        tool_with_ammo( itype_soldering_iron_portable, 100 ) );
    const auto remaining_charges = [&]() {
        return tool.ammo_remaining() + second_tool.ammo_remaining();
    };
    const int initial_charges = remaining_charges();
    REQUIRE( initial_charges >= 60 );
    REQUIRE_FALSE( you.has_trait( trait_DEBUG_HS ) );
    REQUIRE( you.can_make( &rec, 2 ) );
    REQUIRE( ccb::domains::maps::max_volume( here,  origin ) == 1000_liter );

    craft_command command( &rec, 2, false, &you, origin );
    command.execute( true );
    item craft = command.create_in_progress_craft();
    CHECK( craft.is_null() == !fits );
    CHECK( here.i_at( supply_a ).empty() == fits );
    CHECK( here.i_at( supply_b ).empty() == fits );
    if( fits ) {
        CHECK( remaining_charges() < initial_charges );
        REQUIRE( craft.is_craft() );
        CHECK( craft.volume() == 1000_liter );
        CHECK_FALSE( here.add_item_or_charges( origin, craft, false ).is_null() );
    } else {
        CHECK( remaining_charges() == initial_charges );
        if( !craft.is_null() ) {
            return;
        }
        // A rejected large batch must leave its inputs usable for a smaller one.
        craft_command retry( &rec, 1, false, &you, origin );
        retry.execute( true );
        item smaller = retry.create_in_progress_craft();
        REQUIRE( smaller.is_craft() );
        CHECK( smaller.volume() == board_volume * 250_ml );
        CHECK_FALSE( here.add_item_or_charges( origin, smaller, false ).is_null() );
    }
}

TEST_CASE( "craft_placement_checks_ground_and_vehicle_destinations", "[crafting][placement]" )
{
    clear_avatar();
    clear_map_without_vision();
    map &here = get_map();
    avatar &you = get_avatar();
    const tripoint_bub_ms origin( 60, 60, 0 );
    you.setpos( here, origin );
    item_components components;
    item board = board_with_volume( 200 );
    components.add( board );
    item craft( &recipe_cudgel_test_charged_fast_stepless.obj(), 1, components,
                std::vector<item_comp> {}, false );
    REQUIRE( craft.volume() == 50_liter );

    for( const tripoint_bub_ms &p : here.points_in_radius( origin, 2 ) ) {
        here.ter_set( p, ter_t_rock );
    }
    SECTION( "blocked_ground_does_not_accept_a_craft" ) {
        CHECK_FALSE( can_place_craft( you, craft, origin, false ) );
        CHECK_FALSE( can_place_craft( you, craft, std::nullopt, true ) );
    }
    SECTION( "nearby_workbench_overrides_the_supplied_target" ) {
        const tripoint_bub_ms distant_target = origin + tripoint( 10, 0, 0 );
        for( const tripoint_bub_ms &p : here.points_in_radius( distant_target, 2 ) ) {
            here.ter_set( p, ter_t_rock );
        }
        const tripoint_bub_ms bench = origin + tripoint::east;
        here.ter_set( bench, ter_t_pavement );
        here.furn_set( bench, furn_f_workbench );
        CHECK( can_place_craft( you, craft, distant_target, false ) );
    }
    SECTION( "forced_ground_placement_ignores_a_distant_target" ) {
        const tripoint_bub_ms distant_target = origin + tripoint( 10, 0, 0 );
        CHECK( can_place_craft( you, craft, distant_target, false ) );
        CHECK_FALSE( can_place_craft( you, craft, distant_target, true ) );
    }
    SECTION( "empty_hands_do_not_need_ground_space" ) {
        REQUIRE_FALSE( you.is_armed() );
        CHECK( can_place_craft( you, craft, std::nullopt, false ) );
    }
    SECTION( "vehicle_cargo_can_hold_a_craft_when_ground_cannot" ) {
        // Restore the mounting tile before creating the vehicle.
        here.ter_set( origin, ter_t_pavement );
        vehicle *veh = here.add_vehicle( vehicle_prototype_none, origin, 0_degrees, 0 );
        REQUIRE( veh != nullptr );
        REQUIRE( ccb::domains::vehicles::topology::install_part( *( veh ),  here, point_rel_ms::zero,
                 vpart_frame ) >= 0 );
        const int cargo = ccb::domains::vehicles::topology::install_part( *( veh ),  here,
                          point_rel_ms::zero, vpart_cargo_space );
        REQUIRE( cargo >= 0 );
        ccb::domains::maps::add_vehicle_to_cache( here,  veh );
        here.ter_set( origin, ter_t_rock );
        CHECK( can_place_craft( you, craft, origin, false ) );
        REQUIRE( veh->add_item( here, veh->part( cargo ), board_with_volume( 4000 ) ) );
        CHECK_FALSE( can_place_craft( you, craft, origin, false ) );
    }
}

TEST_CASE( "craft_placement_uses_destination_capacity_instead_of_a_fixed_volume_limit",
           "[crafting][placement]" )
{
    clear_avatar();
    clear_map_without_vision();
    map &here = get_map();
    avatar &you = get_avatar();
    const tripoint_bub_ms origin( 60, 60, 0 );
    you.setpos( here, origin );
    item_components components;
    item board = board_with_volume( 4800 );
    components.add( board );
    item craft( &recipe_cudgel_test_charged_fast_stepless.obj(), 1, components,
                std::vector<item_comp> {}, false );
    REQUIRE( craft.volume() == 1200_liter );
    CHECK_FALSE( can_place_craft( you, craft, origin, false ) );
    here.furn_set( origin, furn_f_sample_freezer );
    REQUIRE( ccb::domains::maps::free_volume( here,  origin ) > craft.volume() );
    CHECK( can_place_craft( you, craft, origin, false ) );
    CHECK_FALSE( here.add_item_or_charges( origin, craft, false ).is_null() );
}

TEST_CASE( "perishable_craft_on_workbench_uses_current_world_time",
           "[crafting][placement][rot]" )
{
    clear_avatar();
    clear_map_without_vision();

    const time_point old_calendar = calendar::turn;
    const time_point old_runtime_now = calendar::now( g->runtime() );
    const on_out_of_scope restore_time( [&]() {
        calendar::set_now( g->runtime(), old_runtime_now );
        set_time( old_calendar );
    } );
    const restore_on_out_of_scope restore_temp( get_weather().forced_temperature );

    const time_point day61 = calendar::turn_zero + 60_days + 12_hours;
    calendar::set_now( g->runtime(), day61 );
    set_time( day61 );
    get_weather().forced_temperature = units::from_celsius( 21 );

    map &here = get_map();
    avatar &you = get_avatar();
    const tripoint_bub_ms origin( 60, 60, 0 );
    const tripoint_bub_ms bench = origin + tripoint::east;
    here.ter_set( origin, ter_t_pavement );
    here.ter_set( bench, ter_t_pavement );
    here.furn_set( bench, furn_f_cupboard );
    you.setpos( here, origin );
    you.toggle_trait( trait_DEBUG_CNF );

    you.i_add( item( itype_test_rot_a, day61, 1 ) );
    you.i_add( item( itype_test_rot_b, day61, 1 ) );
    you.learn_recipe( &recipe_test_rot_result_short_rot_auto_gate.obj() );

    ccb::domains::character::make_craft( you,  recipe_test_rot_result_short_rot_auto_gate, 1 );
    REQUIRE( you.mind().activity.id() == ACT_CRAFT );
    REQUIRE( here.i_at( bench ).size() == 1 );
    const item &placed_craft = here.i_at( bench ).only_item();
    REQUIRE( placed_craft.is_craft() );
    CHECK( ccb::domains::items::birthday( placed_craft ) == day61 );
    CHECK( placed_craft.runtime_state().last_temp_check == day61 );
    CHECK( ccb::domains::items::get_rot( placed_craft ) == 0_turns );

    const time_point first_tick = day61 + 1_seconds;
    calendar::set_now( g->runtime(), first_tick );
    set_time( first_tick );
    ccb::domains::maps::process_items( here );
    REQUIRE( here.i_at( bench ).size() == 1 );
    REQUIRE( here.i_at( bench ).only_item().is_craft() );

    int turns = 0;
    while( you.mind().activity.id() == ACT_CRAFT && turns < 200 ) {
        ++turns;
        const time_point step = first_tick + time_duration::from_seconds( turns );
        calendar::set_now( g->runtime(), step );
        set_time( step );
        you.set_moves( 100 );
        you.mind().activity.do_turn( you );
        ccb::domains::maps::process_items( here );
    }

    CHECK_FALSE( you.mind().activity );
    REQUIRE( here.i_at( bench ).size() == 1 );
    CHECK( here.i_at( bench ).only_item().typeId() == itype_test_rot_result_short );
}

TEST_CASE( "debug_hammerspace_and_master_crafter_complete_and_resume_tool_craft",
           "[crafting][debug_hs]" )
{
    clear_avatar();
    clear_map_without_vision();

    const time_point old_calendar = calendar::turn;
    const time_point old_runtime_now = calendar::now( g->runtime() );
    const on_out_of_scope restore_time( [&]() {
        calendar::set_now( g->runtime(), old_runtime_now );
        set_time( old_calendar );
    } );
    const time_point noon = calendar::turn_zero + 12_hours;
    calendar::set_now( g->runtime(), noon );
    set_time( noon );

    map &here = get_map();
    avatar &you = get_avatar();
    const tripoint_bub_ms origin( 60, 60, 0 );
    here.ter_set( origin, ter_t_pavement );
    you.setpos( here, origin );
    you.toggle_trait( trait_DEBUG_HS );
    you.toggle_trait( trait_DEBUG_CNF );
    you.learn_recipe( &recipe_cudgel_test_charged_fast_stepless.obj() );

    REQUIRE_FALSE( you.has_amount( itype_soldering_iron_portable, 1 ) );
    REQUIRE_FALSE( you.has_amount( itype_2x4, 1 ) );

    SECTION( "fresh_start_completes_without_physical_tools" ) {
        ccb::domains::character::make_craft( you, recipe_cudgel_test_charged_fast_stepless, 1 );
        REQUIRE( you.mind().activity.id() == ACT_CRAFT );
        REQUIRE( you.get_wielded_item() );
        REQUIRE( you.get_wielded_item()->is_craft() );
        CHECK( ccb::domains::items::has_tools_to_continue( *you.get_wielded_item() ) );

        int turns = 0;
        while( you.mind().activity.id() == ACT_CRAFT && turns < 2000 ) {
            ++turns;
            you.set_moves( 100 );
            you.mind().activity.do_turn( you );
        }
        CHECK_FALSE( you.mind().activity );
        REQUIRE( you.get_wielded_item() );
        CHECK( you.get_wielded_item()->typeId() == itype_id( "cudgel" ) );
    }

    SECTION( "legacy_in_progress_craft_without_tools_to_continue_resumes_and_completes" ) {
        item legacy_craft( &recipe_cudgel_test_charged_fast_stepless.obj(), 1,
                           item_components{}, std::vector<item_comp> {}, false );
        ccb::domains::items::set_tools_to_continue( legacy_craft, false );
        REQUIRE( you.wield( legacy_craft ) );
        item_location craft_loc = you.get_wielded_item();
        REQUIRE( craft_loc );
        REQUIRE_FALSE( ccb::domains::items::has_tools_to_continue( *craft_loc ) );

        you.use( craft_loc );
        REQUIRE( you.mind().activity.id() == ACT_CRAFT );
        CHECK( ccb::domains::items::has_tools_to_continue( *craft_loc ) );

        int turns = 0;
        while( you.mind().activity.id() == ACT_CRAFT && turns < 2000 ) {
            ++turns;
            you.set_moves( 100 );
            you.mind().activity.do_turn( you );
        }
        CHECK_FALSE( you.mind().activity );
        REQUIRE( you.get_wielded_item() );
        CHECK( you.get_wielded_item()->typeId() == itype_id( "cudgel" ) );
    }
}
