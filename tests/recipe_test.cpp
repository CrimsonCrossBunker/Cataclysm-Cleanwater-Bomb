#include <array>
#include <cstdlib>
#include <initializer_list>
#include <sstream>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

#include "activities/player_activity.h"
#include "avatar.h"
#include "domains/crafting/build_reqs.h"
#include "domains/crafting/recipe_tracking.h"
#include "domains/items/flag.h"
#include "domains/items/pickup.h"
#include "domains/map/map.h"
#include "domains/map/map_helpers.h"
#include "domains/systems/calendar.h"
#include "cata_catch.h"
#include "domains/items/itype.h"
#include "domains/systems/json_loader.h"
#include "game.h"
#include "item.h"
#include "domains/systems/json.h"
#include "legacy_frontends/input/input_context.h"
#include "legacy_frontends/legacy_world_globals.h"
#include "legacy_frontends/menus/surroundings_menu.h"
#include "legacy_frontends/uistate.h"
#include "domains/systems/mapgendata.h"
#include "map_helpers_tests.h"
#include "options_helpers.h"
#include "player_helpers.h"
#include "domains/crafting/recipe.h"
#include "domains/crafting/recipe_dictionary.h"
#include "domains/crafting/requirements.h"
#include "domains/crafting/temp_crafting_inventory.h"
#include "domains/systems/type_id.h"
#include "domains/systems/units.h"

static const itype_id itype_splinter( "splinter" );

static std::string reqs_to_json_string( const requirement_data &reqs )
{
    std::ostringstream os;
    JsonOut jsout( os );
    reqs.dump( jsout );
    return os.str();
}

static const build_reqs &get_default_build_reqs( const recipe_id rec )
{
    const std::unordered_map<mapgen_arguments, build_reqs> &all_reqs =
        rec->blueprint_build_reqs().reqs_by_parameters;

    REQUIRE( all_reqs.size() == 1 );
    auto it = all_reqs.find( {} );
    REQUIRE( it != all_reqs.end() );
    return it->second;
}

TEST_CASE( "blueprint_autocalc_only", "[recipe][blueprint]" )
{
    recipe_id stove_1( "test_base_stove_1" );
    recipe_id stove_2( "test_base_stove_2" );
    recipe_id stove_3( "test_base_stove_3" );

    const build_reqs &stove_1_reqs = get_default_build_reqs( stove_1 );
    const build_reqs &stove_2_reqs = get_default_build_reqs( stove_2 );
    const build_reqs &stove_3_reqs = get_default_build_reqs( stove_3 );

    CHECK( stove_1_reqs.time == to_moves<int>( 1_hours ) );
    CHECK( stove_1_reqs.time == stove_2_reqs.time );
    CHECK( stove_3_reqs.time == 0 );

    CHECK( stove_1->required_all_skills_string( stove_1_reqs.skills ) ==
           "<color_white>fabrication (5)</color> and <color_white>mechanics (3)</color>" );
    CHECK( stove_1->required_all_skills_string( stove_1_reqs.skills ) ==
           stove_2->required_all_skills_string( stove_2_reqs.skills ) );
    CHECK( stove_3->required_all_skills_string( stove_3_reqs.skills ) ==
           "<color_cyan>none</color>" );

    CHECK( reqs_to_json_string( stove_1_reqs.consolidated_reqs ) ==
           R"({"tools":[],"qualities":[[{"id":"SAW_M"}]],)"
           R"("components":[[["metal_tank",1]],[["pipe",1]]]})" );
    CHECK( stove_1_reqs.consolidated_reqs.has_same_requirements_as(
               stove_2_reqs.consolidated_reqs ) );
    CHECK( reqs_to_json_string( stove_3_reqs.consolidated_reqs ) ==
           R"({"tools":[],"qualities":[],"components":[]})" );
}

TEST_CASE( "blueprint_autocalc_with_components", "[recipe][blueprint]" )
{
    recipe_id stove_1( "test_base_stove_plus_pipe_1" );
    recipe_id stove_2( "test_base_stove_plus_pipe_2" );
    recipe_id stove_3( "test_base_stove_plus_pipe_3" );
    recipe_id stove_4( "test_base_stove_plus_pipe_4" );

    const build_reqs &stove_1_reqs = get_default_build_reqs( stove_1 );
    const build_reqs &stove_2_reqs = get_default_build_reqs( stove_2 );
    const build_reqs &stove_3_reqs = get_default_build_reqs( stove_3 );
    const build_reqs &stove_4_reqs = get_default_build_reqs( stove_4 );

    CHECK( stove_1_reqs.time == to_moves<int>( 1_hours + 20_minutes ) );
    CHECK( stove_1_reqs.time == stove_2_reqs.time );
    CHECK( stove_3_reqs.time == to_moves<int>( 20_minutes ) );
    CHECK( stove_4_reqs.time == stove_3_reqs.time );

    CHECK( stove_1->required_all_skills_string( stove_1_reqs.skills ) ==
           "<color_white>fabrication (5)</color> and <color_white>mechanics (3)</color>" );
    CHECK( stove_1->required_all_skills_string( stove_1_reqs.skills ) ==
           stove_2->required_all_skills_string( stove_2_reqs.skills ) );
    CHECK( stove_3->required_all_skills_string( stove_3_reqs.skills ) ==
           "<color_cyan>none</color>" );
    CHECK( stove_3->required_all_skills_string( stove_3_reqs.skills ) ==
           stove_4->required_all_skills_string( stove_4_reqs.skills ) );

    CHECK( reqs_to_json_string( stove_1_reqs.consolidated_reqs ) ==
           R"({"tools":[],"qualities":[[{"id":"CUT","level":2}],[{"id":"SAW_M"}]],)"
           R"("components":[[["metal_tank",1]],[["pipe",3]]]})" );
    CAPTURE( reqs_to_json_string( stove_2->simple_requirements() ) );
    CHECK( stove_1_reqs.consolidated_reqs.has_same_requirements_as(
               stove_2_reqs.consolidated_reqs ) );
    CHECK( reqs_to_json_string( stove_3_reqs.consolidated_reqs ) ==
           R"({"tools":[],"qualities":[[{"id":"CUT","level":2}]],"components":[[["pipe",2],["scrap",1]]]})" );
    CHECK( stove_3_reqs.consolidated_reqs.has_same_requirements_as(
               stove_4_reqs.consolidated_reqs ) );
}

TEST_CASE( "woodworking_recipes_recover_offcuts_without_creating_mass",
           "[recipe][crafting][woodworking]" )
{
    struct woodworking_case {
        const char *recipe_name;
        const char *material_name;
        int material_count;
        int splinter_count;
    };
    static constexpr std::array<woodworking_case, 8> cases = {{
            { "wood_beam_from logs", "log", 2, 74 },
            { "wood_beam_with_planer", "log", 2, 74 },
            { "2x4_from logs", "log", 1, 69 },
            { "2x4_from logs with powertools", "log", 1, 69 },
            { "wood_panel_from nailed planks", "2x4", 8, 50 },
            { "plank_long", "wood_beam", 1, 65 },
            { "wooden_post_long", "wood_beam", 1, 22 },
            { "giant_wood_screw_from wooden beams", "wood_beam", 1, 225 }
        }
    };
    const units::mass splinter_mass = item( itype_splinter, calendar::turn ).weight();

    for( const woodworking_case &expectation : cases ) {
        const recipe_id recipe_entry( expectation.recipe_name );
        CAPTURE( expectation.recipe_name );
        REQUIRE( recipe_entry.is_valid() );
        const recipe &crafting_recipe = recipe_entry.obj();
        CHECK_FALSE( crafting_recipe.is_reversible() );

        for( const int batch : {
                 1, 3
             } ) {
            CAPTURE( batch );
            int splinter_count = 0;
            units::mass output_mass = 0_gram;
            const std::vector<item> byproducts = crafting_recipe.create_byproducts( batch );
            for( const item &byproduct : byproducts ) {
                CHECK( byproduct.typeId() == itype_splinter );
                splinter_count += byproduct.count();
                output_mass += byproduct.weight();
            }
            CHECK( splinter_count == expectation.splinter_count * batch );

            const std::vector<item> results = crafting_recipe.create_results( batch );
            for( const item &result : results ) {
                output_mass += result.weight();
            }
            const item material( itype_id( expectation.material_name ), calendar::turn );
            const units::mass input_mass = material.weight() * expectation.material_count * batch;
            CHECK( output_mass <= input_mass );
            CHECK( input_mass - output_mass < splinter_mass * batch );
        }
    }
}

TEST_CASE( "quenching_and_washing_recipes_require_water_by_charges", "[recipe][crafting]" )
{
    const itype_id itype_water( "water" );
    const auto find_water_tool = [&]( const recipe & rec ) -> const tool_comp * {
        for( const auto &alt : rec.simple_requirements().get_tools() )
        {
            for( const tool_comp &tc : alt ) {
                if( tc.type == itype_water ) {
                    return &tc;
                }
            }
        }
        return nullptr;
    };

    struct water_case {
        const char *id;
        int charges;
        int byproduct_charges;
    };
    static constexpr std::array<water_case, 5> cases = {{
            { "armor_qt_light_chestplate", 120, 120 },
            { "armor_qt_lightplate", 240, 240 },
            { "prac_quenching", 120, 120 },
            { "survivor_machete_qt", 80, 80 },
            { "migo_plate", 10, 0 },
        }
    };

    for( const water_case &expectation : cases ) {
        const recipe_id rec_id( expectation.id );
        CAPTURE( expectation.id );
        REQUIRE( rec_id.is_valid() );
        const tool_comp *const tc = find_water_tool( rec_id.obj() );
        REQUIRE( tc != nullptr );
        CHECK( tc->by_charges() );
        CHECK( tc->count == expectation.charges );
        CHECK( tc->to_string( 1 ).find( std::to_string( expectation.charges ) ) != std::string::npos );

        int water_byproduct = 0;
        for( const item &byproduct : rec_id.obj().create_byproducts( 1 ) ) {
            if( byproduct.typeId() == itype_water ) {
                water_byproduct += byproduct.count();
            }
        }
        CHECK( water_byproduct == expectation.byproduct_charges );
    }

    temp_crafting_inventory inv;
    item water_stack( itype_water, calendar::turn, 120 );
    inv.add_item_ref( water_stack );
    const tool_comp *const chestplate_water =
        find_water_tool( recipe_id( "armor_qt_light_chestplate" ).obj() );
    REQUIRE( chestplate_water != nullptr );
    CHECK( chestplate_water->has( nullptr, inv, []( const item & ) {
        return true;
    } ) );

    for( const auto &entry : recipe_dict ) {
        const recipe &rec = entry.second;
        for( const auto &alt : rec.simple_requirements().get_tools() ) {
            for( const tool_comp &tc : alt ) {
                if( tc.type.is_valid() && tc.type->count_by_charges() && !tc.by_charges() ) {
                    CAPTURE( rec.ident().str(), tc.type.str(), tc.count );
                    CHECK( std::abs( tc.count ) <= 1 );
                }
            }
        }
    }
}

TEST_CASE( "crafting_keybindings_keep_priority_and_batch_keys_distinct", "[recipe][crafting]" )
{
    input_context ctxt( "CRAFTING" );
    ctxt.register_action( "BATCH_SIZE_UP" );
    ctxt.register_action( "BATCH_SIZE_DOWN" );
    ctxt.register_action( "TRACK_RECIPE" );
    ctxt.register_action( "TOGGLE_TRACKED_RECIPE_AUTOPICKUP" );
    ctxt.register_action( "PRIORITIZE_MISSING_COMPONENTS" );
    ctxt.register_action( "DEPRIORITIZE_COMPONENTS" );

    const auto prio_plus = ctxt.keys_bound_to( "PRIORITIZE_MISSING_COMPONENTS" );
    const auto prio_minus = ctxt.keys_bound_to( "DEPRIORITIZE_COMPONENTS" );
    const auto batch_up = ctxt.keys_bound_to( "BATCH_SIZE_UP" );
    const auto batch_down = ctxt.keys_bound_to( "BATCH_SIZE_DOWN" );
    const auto track_keys = ctxt.keys_bound_to( "TRACK_RECIPE" );
    const auto track_ap_keys = ctxt.keys_bound_to( "TOGGLE_TRACKED_RECIPE_AUTOPICKUP" );

    CHECK_FALSE( prio_plus.empty() );
    CHECK_FALSE( prio_minus.empty() );
    CHECK_FALSE( batch_up.empty() );
    CHECK_FALSE( batch_down.empty() );
    CHECK_FALSE( track_keys.empty() );
    CHECK_FALSE( track_ap_keys.empty() );

    for( const input_event &ev : prio_plus ) {
        CHECK( std::find( batch_up.begin(), batch_up.end(), ev ) == batch_up.end() );
    }
    for( const input_event &ev : prio_minus ) {
        CHECK( std::find( batch_down.begin(), batch_down.end(), ev ) == batch_down.end() );
    }
}

TEST_CASE( "unsatisfied_recipe_items_skip_fulfilled_or_groups", "[recipe][crafting][tracking]" )
{
    clear_avatar();
    avatar &you = get_avatar();
    const recipe_id rec_nailboard( "nailboard" );
    REQUIRE( rec_nailboard.is_valid() );

    // nailboard requires 1x 2x4 AND (6x nail OR 6x bronze_nail).
    temp_crafting_inventory empty_inv;
    const std::vector<itype_id> missing_all =
        ccb::domains::crafting::collect_unsatisfied_recipe_items(
            rec_nailboard.obj(), you, empty_inv, 1 );
    CHECK( std::find( missing_all.begin(), missing_all.end(), itype_id( "2x4" ) ) !=
           missing_all.end() );
    CHECK( std::find( missing_all.begin(), missing_all.end(), itype_id( "nail" ) ) !=
           missing_all.end() );
    CHECK( std::find( missing_all.begin(), missing_all.end(), itype_id( "bronze_nail" ) ) !=
           missing_all.end() );

    // Carrying 6 nails satisfies the entire nails OR group: bronze_nail must NOT be reported.
    temp_crafting_inventory partial_inv;
    item six_nails( itype_id( "nail" ), calendar::turn, 6 );
    partial_inv.add_item_ref( six_nails );
    const std::vector<itype_id> missing_partial =
        ccb::domains::crafting::collect_unsatisfied_recipe_items(
            rec_nailboard.obj(), you, partial_inv, 1 );
    REQUIRE( missing_partial.size() == 1 );
    CHECK( missing_partial.front() == itype_id( "2x4" ) );

    item one_plank( itype_id( "2x4" ), calendar::turn );
    partial_inv.add_item_ref( one_plank );
    CHECK( ccb::domains::crafting::collect_unsatisfied_recipe_items(
               rec_nailboard.obj(), you, partial_inv, 1 ).empty() );
}

TEST_CASE( "recipe_tracking_vmenu_priority_quantitative_autopickup_and_craft_clear",
           "[recipe][crafting][tracking][autopickup]" )
{
    clear_avatar();
    clear_map_without_vision();
    override_option disable_global_ap( "AUTO_PICKUP", "false" );

    avatar &you = get_avatar();
    map &here = get_map();
    REQUIRE( you.wear_item( item( itype_id( "debug_backpack" ) ), false ) );
    ccb::domains::crafting::clear_tracked_recipes( you );
    uistate.list_item_priority.clear();
    uistate.list_item_priority_active = false;
    uistate.list_item_filter_active = false;
    uistate.list_item_downvote_active = false;

    const recipe_id rec_nailboard( "nailboard" );
    REQUIRE( rec_nailboard.is_valid() );

    // Track 2x nailboard -> requires 2x 2x4, 12x nail (from nails OR group), and 1x HAMMER>=1.
    ccb::domains::crafting::track_recipe( you, rec_nailboard, 2, true );
    REQUIRE( ccb::domains::crafting::has_autopickup_tracked_recipes( you ) );

    const tripoint_bub_ms loot_pos = you.pos_bub() + tripoint::east;
    here.i_clear( loot_pos );
    here.add_item_or_charges( loot_pos, item( itype_id( "rock" ), calendar::turn ) );
    here.add_item_or_charges( loot_pos, item( itype_id( "glass_shard" ), calendar::turn ) );
    here.add_item_or_charges( loot_pos, item( itype_id( "nail" ), calendar::turn, 100 ) );
    for( int i = 0; i < 5; ++i ) {
        here.add_item( loot_pos, item( itype_id( "2x4" ), calendar::turn ) );
    }
    here.add_item_or_charges( loot_pos, item( itype_id( "bronze_nail" ), calendar::turn, 30 ) );
    for( int i = 0; i < 3; ++i ) {
        here.add_item( loot_pos, item( itype_id( "hammer" ), calendar::turn ) );
    }

    // V-menu (item_tab_data) promotes tracked missing items above untracked glass_shard.
    item_tab_data vtab;
    vtab.init( you, here );
    CHECK( vtab.priority_plus_end >= 2 );
    CHECK_FALSE( vtab.tracked_stacks.empty() );
    for( int idx = 0; idx <= vtab.priority_plus_end; ++idx ) {
        CHECK( vtab.tracked_stacks.count( vtab.filtered_list[idx] ) > 0 );
        CHECK( vtab.filtered_list[idx]->get_selected_entity()->typeId() !=
               itype_id( "glass_shard" ) );
    }

    // Save/load round-trip preserves tracked recipe batch_size and auto_pickup flag.
    {
        std::ostringstream saved;
        JsonOut jsout( saved );
        you.serialize( jsout );

        avatar reloaded;
        reloaded.bind_world( &g->runtime() );
        JsonValue jsin = json_loader::from_string( saved.str() );
        reloaded.deserialize( jsin.get_object() );
        const auto *entry =
            ccb::domains::crafting::find_tracked_recipe( reloaded, rec_nailboard );
        REQUIRE( entry != nullptr );
        CHECK( entry->batch_size == 2 );
        CHECK( entry->auto_pickup );
    }

    // Quantitative auto-pickup grabs ONLY 12 nails, 2 planks, 0 copper nails (OR satisfied),
    // and 1 hammer/rock (HAMMER>=1 satisfied), leaving the excess on the ground.
    you.setpos( here, loot_pos );
    Pickup::autopickup( g->runtime(), loot_pos, /*include_rules=*/false );
    process_activity( you );
    REQUIRE_FALSE( static_cast<bool>( you.mind().activity ) );

    temp_crafting_inventory carried;
    carried.add_all_ref( you );
    CHECK( carried.charges_of( itype_id( "nail" ) ) == 12 );
    CHECK( carried.count_item( itype_id( "2x4" ) ) == 2 );
    CHECK( carried.charges_of( itype_id( "bronze_nail" ) ) == 0 );
    const int hammers_taken = carried.amount_of( itype_id( "hammer" ), false ) +
                              carried.amount_of( itype_id( "rock" ), false );
    CHECK( hammers_taken == 1 );
    CHECK( carried.amount_of( itype_id( "glass_shard" ), false ) == 0 );

    // Ground still holds the remaining 88 nails and 3 planks; second pass picks up nothing.
    CHECK_FALSE( ccb::domains::crafting::item_matches_tracked_recipes(
                     you, carried, item( itype_id( "nail" ), calendar::turn, 10 ) ) );
    Pickup::autopickup( g->runtime(), loot_pos, /*include_rules=*/false );
    CHECK_FALSE( static_cast<bool>( you.mind().activity ) );

    // Crafting completion decrements remaining batches and clears tracking at 0.
    ccb::domains::crafting::on_recipe_crafted( you, rec_nailboard, 1 );
    REQUIRE( ccb::domains::crafting::find_tracked_recipe( you, rec_nailboard ) != nullptr );
    CHECK( ccb::domains::crafting::find_tracked_recipe( you, rec_nailboard )->batch_size == 1 );

    ccb::domains::crafting::on_recipe_crafted( you, rec_nailboard, 1 );
    CHECK_FALSE( ccb::domains::crafting::is_recipe_tracked( you, rec_nailboard ) );
}

TEST_CASE( "recipe_tracking_includes_washable_filthy_components_without_relaxing_crafting",
           "[recipe][crafting][tracking][autopickup]" )
{
    clear_avatar();
    clear_map_without_vision();
    override_option disable_global_ap( "AUTO_PICKUP", "false" );

    avatar &you = get_avatar();
    map &here = get_map();
    REQUIRE( you.wear_item( item( itype_id( "debug_backpack" ) ), false ) );
    you.i_add( item( itype_id( "knife_hunting" ), calendar::turn ) );
    ccb::domains::crafting::clear_tracked_recipes( you );

    const recipe_id rec_cut( "tshirt_cutting" );
    REQUIRE( rec_cut.is_valid() );
    ccb::domains::crafting::track_recipe( you, rec_cut, 1, true );

    item filthy_shirt( itype_id( "longshirt" ), calendar::turn );
    filthy_shirt.set_flag( flag_FILTHY );
    item uncurable_filthy_shirt( filthy_shirt );
    uncurable_filthy_shirt.set_flag( flag_NO_CLEAN );
    item clean_shirt( itype_id( "longshirt" ), calendar::turn );

    // Actual crafting filter must continue rejecting filthy garments.
    CHECK_FALSE( rec_cut->get_component_filter()( filthy_shirt ) );
    CHECK( rec_cut->get_component_filter()( clean_shirt ) );

    temp_crafting_inventory carried;
    carried.add_all_ref( you );

    // Washable filthy garment is tracked and eligible for quantitative auto-pickup; NO_CLEAN is not.
    CHECK( ccb::domains::crafting::item_matches_tracked_recipes( you, carried, filthy_shirt ) );
    CHECK( ccb::domains::crafting::tracked_autopickup_quantity( you, carried, filthy_shirt ) == 1 );
    CHECK_FALSE( ccb::domains::crafting::item_matches_tracked_recipes(
                     you, carried, uncurable_filthy_shirt ) );
    CHECK( ccb::domains::crafting::tracked_autopickup_quantity(
               you, carried, uncurable_filthy_shirt ) == 0 );

    // Put two filthy shirts on the ground: auto-pickup only takes 1 to fill the washable deficit.
    const tripoint_bub_ms loot_pos = you.pos_bub() + tripoint::east;
    here.i_clear( loot_pos );
    here.add_item( loot_pos, filthy_shirt );
    here.add_item( loot_pos, filthy_shirt );

    you.setpos( here, loot_pos );
    Pickup::autopickup( g->runtime(), loot_pos, /*include_rules=*/false );
    process_activity( you );
    REQUIRE_FALSE( static_cast<bool>( you.mind().activity ) );
    CHECK( here.i_at( loot_pos ).size() == 1 );

    // Holding 1 filthy shirt stops tracking further filthy shirts, but still tracks a clean shirt.
    carried.clear();
    carried.add_all_ref( you );
    CHECK_FALSE( ccb::domains::crafting::item_matches_tracked_recipes(
                     you, carried, filthy_shirt ) );
    CHECK( ccb::domains::crafting::tracked_autopickup_quantity( you, carried, filthy_shirt ) == 0 );
    CHECK( ccb::domains::crafting::item_matches_tracked_recipes( you, carried, clean_shirt ) );
    CHECK( ccb::domains::crafting::tracked_autopickup_quantity( you, carried, clean_shirt ) == 1 );

    // Once a clean shirt is acquired, neither clean nor filthy shirts remain tracked.
    you.i_add( clean_shirt );
    carried.clear();
    carried.add_all_ref( you );
    CHECK_FALSE( ccb::domains::crafting::item_matches_tracked_recipes( you, carried, clean_shirt ) );
    CHECK_FALSE( ccb::domains::crafting::item_matches_tracked_recipes(
                     you, carried, filthy_shirt ) );
    CHECK( ccb::domains::crafting::tracked_autopickup_quantity( you, carried, clean_shirt ) == 0 );
}
