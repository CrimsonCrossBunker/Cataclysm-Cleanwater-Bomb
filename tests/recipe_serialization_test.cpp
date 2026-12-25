#include <array>
#include <cstddef>
#include <optional>
#include <set>
#include <sstream>
#include <string>
#include <vector>

#include "activities/activity_actor_definitions.h"
#include "activities/player_activity.h"
#include "avatar.h"
#include "cata_catch.h"
#include "domains/character/char_crafting_ops.h"
#include "domains/character/character_attire.h"
#include "domains/crafting/recipe.h"
#include "domains/crafting/recipe_dictionary.h"
#include "domains/crafting/requirements.h"
#include "domains/items/item_crafting_ops.h"
#include "domains/map/map.h"
#include "domains/map/map_helpers.h"
#include "domains/map/map_vision_ops.h"
#include "domains/systems/coordinates.h"
#include "domains/systems/flexbuffer_json.h"
#include "domains/systems/json.h"
#include "domains/systems/json_loader.h"
#include "domains/systems/type_id.h"
#include "game.h"
#include "item.h"
#include "legacy_frontends/legacy_world_globals.h"
#include "legacy_frontends/menus/crafting_gui_helpers.h"
#include "map_helpers_tests.h"
#include "player_helpers.h"
#include "protocol/command.h"
#include "sim/world/choice_session.h"
#include "sim/world/world_runtime.h"

static std::string saved_recipes( const recipe_subset &value )
{
    std::ostringstream stream;
    JsonOut out( stream );
    serialize( value, out );
    return stream.str();
}

TEST_CASE( "recipe_subset_save_is_independent_of_object_addresses", "[recipe][save][replay]" )
{
    // Arrays give the same IDs two deliberately different address orders.
    // Merely reversing insertion into a pointer-ordered set cannot test this.
    const std::array<recipe, 3> ascending = {
        recipe_id( "bandana" ).obj(), recipe_id( "meat_cooked" ).obj(),
        recipe_id( "water_clean" ).obj()
    };
    const std::array<recipe, 3> descending = { ascending[2], ascending[1], ascending[0] };
    recipe_subset first;
    recipe_subset second;
    for( const recipe &entry : ascending ) {
        first.include( &entry );
    }
    for( const recipe &entry : descending ) {
        second.include( &entry );
    }
    const std::string expected = R"(["bandana","meat_cooked","water_clean"])";
    CHECK( saved_recipes( first ) == expected );
    CHECK( saved_recipes( second ) == expected );
    CHECK( saved_recipes( first ) == saved_recipes( second ) );

    recipe_subset loaded;
    deserialize( loaded, json_loader::from_string( saved_recipes( second ) ).get_array() );
    REQUIRE( loaded.size() == ascending.size() );
    for( const recipe &entry : ascending ) {
        CHECK( loaded.contains( &entry ) );
    }
    CHECK( saved_recipes( loaded ) == expected );
}

TEST_CASE( "recipe_subset_load_accepts_legacy_unsorted_ids", "[recipe][save][replay]" )
{
    recipe_subset loaded;
    deserialize( loaded, json_loader::from_string(
                     R"(["water_clean","bandana","meat_cooked","bandana"])" ).get_array() );
    CHECK( loaded.size() == 3 );
    CHECK( saved_recipes( loaded ) == R"(["bandana","meat_cooked","water_clean"])" );
    loaded.clear();
    CHECK( saved_recipes( loaded ) == "[]" );
    deserialize( loaded, json_loader::from_string( "[]" ).get_array() );
    CHECK( loaded.size() == 0 );
}

TEST_CASE( "recipe_subset_contains_lazy_component_and_remove_invariants", "[recipe][crafting]" )
{
    const recipe &cudgel = recipe_id( "cudgel_test_no_tools" ).obj();
    const recipe &tallow = recipe_id( "test_tallow" ).obj();
    const recipe cudgel_copy = cudgel;
    REQUIRE_FALSE( cudgel.is_null() );
    REQUIRE_FALSE( tallow.is_null() );

    recipe_subset subset;
    CHECK_FALSE( subset.contains( nullptr ) );
    CHECK_FALSE( subset.contains( &cudgel ) );
    CHECK_FALSE( subset.has_category( cudgel.category ) );

    subset.include( &cudgel );
    CHECK( subset.contains( &cudgel ) );
    CHECK( subset.contains( &cudgel_copy ) );
    CHECK_FALSE( subset.contains( &tallow ) );
    CHECK( subset.has_category( cudgel.category ) );
    CHECK( subset.in_category_set( cudgel.category ).count( &cudgel ) == 1 );

    // Lazy component index builds on demand and survives copies without sharing stale data.
    const itype_id comp_type = cudgel.simple_requirements().get_components().front().front().type;
    const recipe_subset copied( subset );
    CHECK( copied.contains( &cudgel ) );
    CHECK( copied.of_component( comp_type ).count( &cudgel ) == 1 );
    CHECK( subset.of_component( comp_type ).count( &cudgel ) == 1 );

    subset.remove( &cudgel );
    CHECK_FALSE( subset.contains( &cudgel ) );
    CHECK_FALSE( subset.contains( &cudgel_copy ) );
    CHECK_FALSE( subset.has_category( cudgel.category ) );
    CHECK( subset.of_component( comp_type ).empty() );
    CHECK( copied.contains( &cudgel ) );
}

TEST_CASE( "deduped_requirement_overlapping_components_flag", "[recipe][crafting]" )
{
    const recipe &simple_rec = recipe_id( "cudgel_test_no_tools" ).obj();
    REQUIRE_FALSE( simple_rec.is_null() );
    CHECK_FALSE( simple_rec.deduped_requirements().has_overlapping_components() );

    const itype_id rock_id( "rock" );
    const requirement_data overlapping_req(
        {},
    {},
    { { item_comp( rock_id, 1 ) }, { item_comp( rock_id, 1 ) } } );
    const deduped_requirement_data deduped( overlapping_req, recipe_id::NULL_ID() );
    CHECK( deduped.has_overlapping_components() );
}

TEST_CASE( "craft_choice_defers_options_for_rich_ui_and_caches_for_headless",
           "[recipe][crafting][choice]" )
{
    static const activity_id ACT_CRAFT( "ACT_CRAFT" );
    static const itype_id itype_2x4( "2x4" );
    static const itype_id itype_debug_backpack( "debug_backpack" );
    static const recipe_id recipe_cudgel( "cudgel_test_no_tools" );

    clear_avatar();
    clear_map_without_vision();
    set_time_to_day();
    avatar &you = get_avatar();
    map &here = get_map();
    const tripoint_bub_ms center( 60, 60, 0 );
    you.setpos( here, center );
    you.set_moves( 100 );
    ccb::domains::maps::build_map_cache( here, center.z(), false );
    here.update_visibility_cache( center.z() );
    you.inventory_state().worn.wear_item( you, item( itype_debug_backpack ), false, false );
    you.i_add( item( itype_2x4 ) );
    you.i_add( item( itype_2x4 ) );
    you.invalidate_crafting_inventory();
    for( const auto &entry : recipe_dict ) {
        you.learn_recipe( &entry.second );
    }
    REQUIRE( ccb::domains::character::get_learned_recipes( you ).size() > 100 );

    SECTION( "rich_ui_skips_option_enumeration_and_forwards_goto_recipe" ) {
        bool handler_called = false;
        std::size_t option_count = 999;
        std::string seen_filter;
        std::string seen_goto;
        const ccb::sim::ScopedInteractiveChoiceHandler handler(
            g->runtime(),
        [&]( const ccb::protocol::ChoiceSpec & spec ) {
            handler_called = true;
            option_count = spec.options.size();
            seen_filter = spec.prompt_key;
            seen_goto = spec.default_text;
            ccb::protocol::ChoiceAnswer ans;
            ans.choice_id = spec.choice_id;
            ans.confirmed = true;
            ans.selected_id = recipe_cudgel.str();
            ans.int_value = 2;
            return ans;
        }, /*rich_ui=*/true );

        ccb::domains::character::craft( you, std::nullopt, recipe_cudgel, "cudgel" );
        CHECK( handler_called );
        CHECK( option_count == 0 );
        CHECK( seen_filter == "cudgel" );
        CHECK( seen_goto == recipe_cudgel.str() );
        REQUIRE( you.mind().activity.id() == ACT_CRAFT );
        const auto *craft_actor =
            dynamic_cast<const craft_activity_actor *>( you.mind().activity.actor.get() );
        REQUIRE( craft_actor != nullptr );
        REQUIRE( craft_actor->target() );
        CHECK( ccb::domains::items::get_making_batch_size( *craft_actor->target() ) == 2 );
    }

    SECTION( "non_rich_handler_receives_populated_options" ) {
        std::size_t option_count = 0;
        bool saw_craftable_cudgel = false;
        const ccb::sim::ScopedInteractiveChoiceHandler handler(
            g->runtime(),
        [&]( const ccb::protocol::ChoiceSpec & spec ) {
            option_count = spec.options.size();
            for( const ccb::protocol::ChoiceOption &opt : spec.options ) {
                if( opt.id == recipe_cudgel.str() ) {
                    saw_craftable_cudgel = opt.enabled;
                }
            }
            ccb::protocol::ChoiceAnswer ans;
            ans.choice_id = spec.choice_id;
            ans.cancelled = true;
            return ans;
        } );

        ccb::domains::character::craft( you, std::nullopt, recipe_cudgel );
        CHECK( option_count == 1 );
        CHECK( saw_craftable_cudgel );
    }

    SECTION( "prebuilt_choice_session_answer_starts_craft" ) {
        ccb::protocol::ChoiceAnswer preset;
        preset.choice_id = "crafting::select_recipe";
        preset.confirmed = true;
        preset.selected_id = recipe_cudgel.str();
        preset.int_value = 1;
        const std::vector<ccb::protocol::ChoiceAnswer> answers = { preset };
        ccb::sim::ChoiceSession session( answers );
        const ccb::sim::ScopedChoiceSession scoped_session( g->runtime(), &session );

        ccb::domains::character::craft( you );
        REQUIRE( you.mind().activity.id() == ACT_CRAFT );
    }
}

TEST_CASE( "crafting_info_panel_state_preserves_expanded_groups_in_batch_mode",
           "[crafting][gui]" )
{
    const recipe *const rec_a = &recipe_id( "cudgel_test_no_tools" ).obj();
    const recipe *const rec_b = &recipe_id( "test_tallow" ).obj();
    REQUIRE( rec_a != rec_b );

    crafting_info_panel_state panel;
    CHECK( panel.sync_displayed_recipe( rec_a ) );
    panel.expanded_comp_groups.insert( 0 );
    panel.expanded_tool_groups.insert( 1 );
    panel.info_nav_active = true;
    panel.info_nav_cursor = 2;

    // Non-batch keys remain handled inside info navigation.
    CHECK_FALSE( panel.release_info_nav_for_action( "DOWN" ) );
    CHECK( panel.info_nav_active );

    // Pressing b (CYCLE_BATCH) or SET_BATCH_SIZE exits detail nav without collapsing groups.
    CHECK( panel.release_info_nav_for_action( "CYCLE_BATCH" ) );
    CHECK_FALSE( panel.info_nav_active );
    CHECK( panel.expanded_comp_groups == std::set<int> { 0 } );
    CHECK( panel.expanded_tool_groups == std::set<int> { 1 } );

    // Entering batch mode, stepping across batch counts (1x..50x), and exiting batch mode
    // keep the same recipe displayed, so expanded component/tool groups persist.
    CHECK_FALSE( panel.sync_displayed_recipe( rec_a ) );
    CHECK_FALSE( panel.sync_displayed_recipe( rec_a ) );
    CHECK( panel.expanded_comp_groups == std::set<int> { 0 } );
    CHECK( panel.expanded_tool_groups == std::set<int> { 1 } );

    // Switching to another recipe resets expansion and navigation state.
    panel.info_nav_active = true;
    panel.info_nav_cursor = 1;
    CHECK( panel.sync_displayed_recipe( rec_b ) );
    CHECK( panel.displayed_recipe == rec_b );
    CHECK( panel.expanded_comp_groups.empty() );
    CHECK( panel.expanded_tool_groups.empty() );
    CHECK_FALSE( panel.info_nav_active );
    CHECK( panel.info_nav_cursor == 0 );
}
