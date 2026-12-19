#include <functional>
#include <optional>
#include <string>
#include <vector>

#include "domains/systems/calendar.h"
#include "cata_catch.h"
#include "domains/systems/cata_scope_helpers.h"
#include "domains/character/character.h"
#include "domains/systems/coordinates.h"
#include "domains/systems/debug.h"
#include "game.h"
#include "domains/iexamine/iexamine.h"
#include "domains/iexamine/iexamine_internal.h"
#include "item.h"
#include "legacy_frontends/legacy_world_globals.h"
#include "domains/map/map.h"
#include "domains/map/map_helpers.h"
#include "domains/map/mapdata.h"
#include "domains/crafting/mill.h"
#include "domains/worldgen/plant_climate.h"
#include "player_helpers.h"
#include "domains/map/point.h"
#include "protocol/command.h"
#include "sim/world/choice_session.h"
#include "domains/character/stomach.h"
#include "domains/systems/translation.h"
#include "domains/systems/type_id.h"
#include "domains/character/char_health_ops.h"
#include "domains/items/item_crafting_ops.h"

static const furn_str_id furn_f_dahlia( "f_dahlia" );
static const furn_str_id furn_f_flower_marloss( "f_flower_marloss" );

static const itype_id itype_acorns_cooked( "acorns_cooked" );
static const itype_id itype_dry_rice( "dry_rice" );
static const itype_id itype_dry_wheat_stalks( "dry_wheat_stalks" );
static const itype_id itype_fermentable_liquid_mixture( "fermentable_liquid_mixture" );
static const itype_id itype_flour_wheat_free( "flour_wheat_free" );
static const itype_id itype_wheat_stalks( "wheat_stalks" );

TEST_CASE( "mapdata_examine" )
{
    ter_t data;
    data.set_examine( iexamine_functions{iexamine::always_true, iexamine::water_source, no_translation( "test water source" ) } );

    CHECK( data.has_examine( iexamine::water_source ) );
    CHECK_FALSE( data.has_examine( iexamine::fungus ) );
    CHECK_FALSE( data.has_examine( iexamine::dirtmound ) );
    CHECK_FALSE( data.has_examine( iexamine::none ) );
}

TEST_CASE( "flower_examine_handlers_remain_distinct", "[iexamine]" )
{
    const iexamine_examine_function handlers[] = {
        iexamine::flower_poppy, iexamine::flower_cactus,
        iexamine::flower_dahlia, iexamine::flower_marloss
    };
    for( const iexamine_examine_function expected : handlers ) {
        furn_t flower;
        flower.set_examine( iexamine_functions{ iexamine::always_true, expected,
                                                no_translation( "test flower" ) } );
        for( const iexamine_examine_function candidate : handlers ) {
            CHECK( flower.has_examine( candidate ) == ( candidate == expected ) );
        }
    }
    CHECK_FALSE( furn_f_dahlia->has_examine( iexamine::flower_poppy ) );
    CHECK_FALSE( furn_f_flower_marloss->has_examine( iexamine::flower_dahlia ) );
}

TEST_CASE( "examine_bush" )
{
    restore_on_out_of_scope restore_turn( calendar::turn );
    clear_map_without_vision();
    map &m = get_map();
    const tripoint_bub_ms &pine_loc = tripoint_bub_ms::zero;
    const tripoint_bub_ms &elderberry_loc = pine_loc + tripoint::east;

    m.ter_set( pine_loc, ter_id( "t_tree_pine" ) );
    m.ter_set( elderberry_loc, ter_id( "t_tree_elderberry" ) );

    CHECK( m.ter( pine_loc )->has_examine( iexamine::harvest_ter ) );
    CHECK( m.ter( elderberry_loc )->has_examine( iexamine::harvest_ter_nectar ) );

    const auto &fruit = m.ter( elderberry_loc )->fruit_climate;
    REQUIRE( fruit );
    REQUIRE( has_local_fruit_climate( m.world(), m.get_abs( elderberry_loc ) ) );
    bool ripe_seen = false;
    bool unripe_seen = false;
    for( time_duration elapsed = 0_days; elapsed < calendar::year_length(); elapsed += 1_days ) {
        calendar::turn = calendar::turn_zero + elapsed;
        const bool ripe = local_fruit_is_ripe( m.world(), *fruit, m.get_abs( elderberry_loc ),
                                               calendar::turn );
        CAPTURE( calendar::turn, ripe );
        CHECK( m.ter( pine_loc )->can_examine( m, pine_loc ) );
        CHECK( m.ter( elderberry_loc )->can_examine( m, elderberry_loc ) == ripe );
        ripe_seen = ripe_seen || ripe;
        unripe_seen = unripe_seen || !ripe;
    }
    CHECK( ripe_seen );
    CHECK( unripe_seen );
}

TEST_CASE( "mill_finalize_counts_stackable_food_by_charges", "[iexamine][mill][stackable]" )
{
    clear_map_without_vision();
    map &here = get_map();
    Character &you = get_player_character();
    const tripoint_bub_ms mill_pos = tripoint_bub_ms::zero;
    const furn_id wind_mill( "f_wind_mill" );
    const furn_id wind_mill_active( "f_wind_mill_active" );

    here.furn_set( mill_pos, wind_mill_active );
    item rice( itype_dry_rice, calendar::turn_zero );
    REQUIRE( rice.count_by_charges() );
    rice.charges = 240;
    here.add_item( mill_pos, rice );

    mill::finish( here, mill_pos );

    int rice_count = 0;
    int flour_count = 0;
    for( const item &it : here.i_at( mill_pos ) ) {
        if( it.typeId() == itype_dry_rice ) {
            rice_count += it.count();
        } else if( it.typeId() == itype_flour_wheat_free ) {
            flour_count += it.count();
            CHECK( ccb::domains::character::compute_effective_nutrients( you,  it ).kcal() == 65 );
        }
    }

    CHECK( here.furn( mill_pos ) == wind_mill );
    CHECK( rice_count == 0 );
    CHECK( flour_count == 960 );
}

TEST_CASE( "mill_finalize_leaves_incomplete_charge_batch", "[iexamine][mill][stackable]" )
{
    clear_map_without_vision();
    map &here = get_map();
    const tripoint_bub_ms mill_pos = tripoint_bub_ms::zero;
    const furn_id wind_mill( "f_wind_mill" );
    const furn_id wind_mill_active( "f_wind_mill_active" );

    here.furn_set( mill_pos, wind_mill_active );
    item acorns( itype_acorns_cooked, calendar::turn_zero );
    REQUIRE( acorns.count_by_charges() );
    acorns.charges = 3;
    here.add_item( mill_pos, acorns );

    mill::finish( here, mill_pos );

    int acorn_count = 0;
    int flour_count = 0;
    for( const item &it : here.i_at( mill_pos ) ) {
        if( it.typeId() == itype_acorns_cooked ) {
            acorn_count += it.count();
        } else if( it.typeId() == itype_flour_wheat_free ) {
            flour_count += it.count();
        }
    }

    CHECK( here.furn( mill_pos ) == wind_mill );
    CHECK( acorn_count == 1 );
    CHECK( flour_count == 3 );
}

TEST_CASE( "empty_compost_tank_recovers_after_liquid_removal", "[iexamine][compost]" )
{
    clear_map_without_vision();
    map &here = get_map();
    const tripoint_bub_ms pos = tripoint_bub_ms::zero;
    Character &you = get_player_character();
    clear_character( you );
    you.setpos( here, pos );
    you.set_moves( 100 );
    here.furn_set( pos, furn_id( "f_compost_full" ) );
    REQUIRE( here.i_at( pos ).empty() );
    const std::string debug_message = capture_debugmsg_during( [&] {
        iexamine::compost_full( you, pos );
    } );
    CHECK( debug_message.empty() );
    CHECK( here.furn( pos ) == furn_id( "f_compost_empty" ) );
}

TEST_CASE( "compost_fermentation_preserves_biomass_age", "[iexamine][compost]" )
{
    restore_on_out_of_scope restore_turn( calendar::turn );
    calendar::turn = calendar::turn_zero + 20_days;
    clear_map_without_vision();
    map &here = get_map();
    const tripoint_bub_ms pos = tripoint_bub_ms::zero;
    Character &you = get_player_character();
    clear_character( you );
    you.setpos( here, pos );
    you.set_moves( 100 );
    here.furn_set( pos, furn_id( "f_compost_full" ) );
    item biomass( itype_fermentable_liquid_mixture, calendar::turn );
    biomass.charges = 10;
    ccb::domains::items::set_age( biomass,  10_days, calendar::turn );
    REQUIRE( ccb::domains::items::age( biomass, calendar::turn ) == 10_days );
    here.add_item( pos, biomass );
    REQUIRE( here.i_at( pos ).size() == 1 );
    const std::string debug_message = capture_debugmsg_during( [&] {
        iexamine::compost_full( you, pos );
    } );
    CHECK( debug_message.empty() );
    REQUIRE( here.i_at( pos ).size() == 1 );
    CHECK( ccb::domains::items::age( here.i_at( pos ).only_item(), calendar::turn ) == 10_days );
    CHECK( here.i_at( pos ).only_item().charges == 10 );
    CHECK( here.furn( pos ) == furn_id( "f_compost_full" ) );
}

TEST_CASE( "stook_preserves_grain_quantity_and_nutrients", "[iexamine][stook][stackable]" )
{
    clear_map_without_vision();
    map &here = get_map();
    Character &you = get_player_character();
    clear_character( you );
    const tripoint_bub_ms pos = tripoint_bub_ms::zero;
    you.setpos( here, pos );
    you.set_moves( 100 );
    const int count = GENERATE( 1, 10 );
    here.furn_set( pos, furn_id( "f_stook_full" ) );
    item grain( itype_wheat_stalks, calendar::turn - 336_hours, count );
    const int kcal = ccb::domains::character::compute_effective_nutrients( you,  grain ).kcal();
    REQUIRE( grain.count() == count );
    here.add_item( pos, grain );

    iexamine::stook_full( you, pos );

    int dried_count = 0;
    for( const item &it : here.i_at( pos ) ) {
        REQUIRE( it.typeId() == itype_dry_wheat_stalks );
        dried_count += it.count();
        CHECK( ccb::domains::character::compute_effective_nutrients( you,  it ).kcal() == kcal );
    }
    CHECK( dried_count == count );
    CHECK( here.furn( pos ) == furn_str_id::NULL_ID() );
}

TEST_CASE( "iexamine_query_menu_id_returns_selected_option_without_use_after_move",
           "[iexamine][choice][regression]" )
{
    std::vector<ccb::protocol::ChoiceAnswer> answers;
    ccb::sim::ChoiceSession session( answers );
    const ccb::sim::ScopedChoiceSession bind_choices( g->runtime(), &session );

    const std::string long_id = "workbench_option_identifier_exceeding_sso_capacity_0123456789";
    const auto make_options = [&]() {
        return std::vector<ccb::protocol::ChoiceOption> {
            { "start_craft", "Craft items", true },
            { long_id, "Long identifier option", true },
            { "disabled_opt", "Disabled option", false },
        };
    };

    SECTION( "selected_index resolves option id" ) {
        ccb::protocol::ChoiceAnswer ans;
        ans.choice_id = "iexamine::workbench";
        ans.selected_index = 1;
        session.push_answer( ans );
        CHECK( ccb::internal::iexamine_split::query_menu_id(
                   &g->runtime(), "iexamine::workbench", "Prompt", make_options(), true ) == long_id );
    }

    SECTION( "selected_id resolves enabled option id" ) {
        ccb::protocol::ChoiceAnswer ans;
        ans.choice_id = "iexamine::workbench";
        ans.selected_id = "start_craft";
        session.push_answer( ans );
        CHECK( ccb::internal::iexamine_split::query_menu_id(
                   &g->runtime(), "iexamine::workbench", "Prompt", make_options(), true ) == "start_craft" );
    }

    SECTION( "disabled and cancelled answers return empty string" ) {
        ccb::protocol::ChoiceAnswer disabled;
        disabled.choice_id = "iexamine::workbench";
        disabled.selected_index = 2;
        session.push_answer( disabled );
        CHECK( ccb::internal::iexamine_split::query_menu_id(
                   &g->runtime(), "iexamine::workbench", "Prompt", make_options(), true ).empty() );

        ccb::protocol::ChoiceAnswer cancelled;
        cancelled.choice_id = "iexamine::workbench";
        cancelled.cancelled = true;
        session.push_answer( cancelled );
        CHECK( ccb::internal::iexamine_split::query_menu_id(
                   &g->runtime(), "iexamine::workbench", "Prompt", make_options(), true ).empty() );
    }

    SECTION( "workbench_internal handles disabled and cancelled menu selections cleanly" ) {
        clear_map_without_vision();
        map &here = get_map();
        const tripoint_bub_ms pos( 60, 60, 0 );
        here.furn_set( pos, furn_id( "f_workbench" ) );
        Character &you = get_player_character();
        clear_character( you );
        you.setpos( here, pos );

        ccb::protocol::ChoiceAnswer pick_disabled_craft;
        pick_disabled_craft.choice_id = "iexamine::workbench";
        pick_disabled_craft.selected_index = 3;
        session.push_answer( pick_disabled_craft );
        iexamine::workbench_internal( you, pos, std::nullopt );

        ccb::protocol::ChoiceAnswer cancel_menu;
        cancel_menu.choice_id = "iexamine::workbench";
        cancel_menu.cancelled = true;
        session.push_answer( cancel_menu );
        iexamine::workbench_internal( you, pos, std::nullopt );
        SUCCEED();
    }
}
