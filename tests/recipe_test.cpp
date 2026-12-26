#include <array>
#include <cstdlib>
#include <initializer_list>
#include <sstream>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

#include "domains/crafting/build_reqs.h"
#include "domains/systems/calendar.h"
#include "cata_catch.h"
#include "domains/items/itype.h"
#include "item.h"
#include "domains/systems/json.h"
#include "legacy_frontends/legacy_world_globals.h"
#include "domains/systems/mapgendata.h"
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
