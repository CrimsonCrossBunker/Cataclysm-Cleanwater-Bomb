#include <cstddef>
#include <functional>
#include <map>
#include <string>
#include <utility>
#include <vector>

#include "avatar.h"
#include "domains/crafting/butchery.h"
#include "domains/crafting/butchery_requirements.h"
#include "cata_catch.h"
#include "domains/systems/cata_utility.h"
#include "domains/systems/color.h"
#include "domains/creatures/creature.h"
#include "game.h"
#include "domains/items/harvest.h"
#include "item.h"
#include "legacy_frontends/legacy_world_globals.h"
#include "domains/npc/npc.h"
#include "player_helpers.h"
#include "domains/crafting/requirements.h"
#include "domains/crafting/temp_crafting_inventory.h"
#include "domains/systems/type_id.h"

static const butchery_requirements_id butchery_requirements_default( "default" );

static const itype_id itype_ash( "ash" );
static const itype_id itype_chem_sulphuric_acid( "chem_sulphuric_acid" );
static const itype_id itype_cooked_cured_meat( "cooked_cured_meat" );
static const itype_id itype_debug_backpack( "debug_backpack" );
static const itype_id itype_demihuman_cooked( "demihuman_cooked" );
static const itype_id itype_demihuman_flesh( "demihuman_flesh" );
static const itype_id itype_demihuman_meat_scrap( "demihuman_meat_scrap" );
static const itype_id itype_hammer( "hammer" );
static const itype_id itype_human_cooked( "human_cooked" );
static const itype_id itype_human_flesh( "human_flesh" );
static const itype_id itype_human_meat_scrap( "human_meat_scrap" );
static const itype_id itype_lye( "lye" );
static const itype_id itype_meat( "meat" );
static const itype_id itype_meat_cooked( "meat_cooked" );
static const itype_id itype_meat_fatty_cooked( "meat_fatty_cooked" );
static const itype_id itype_meat_fried( "meat_fried" );
static const itype_id itype_meat_pickled( "meat_pickled" );
static const itype_id itype_meat_scrap( "meat_scrap" );
static const itype_id itype_meat_scrap_cooked( "meat_scrap_cooked" );
static const itype_id itype_meat_smoked( "meat_smoked" );
static const itype_id itype_metal_tank_test( "metal_tank_test" );
static const itype_id itype_mutant_human_cooked( "mutant_human_cooked" );
static const itype_id itype_mutant_human_flesh( "mutant_human_flesh" );
static const itype_id itype_mutant_meat( "mutant_meat" );
static const itype_id itype_mutant_meat_cooked( "mutant_meat_cooked" );
static const itype_id itype_mutant_meat_scrap( "mutant_meat_scrap" );
static const itype_id itype_mutant_meat_scrap_cooked( "mutant_meat_scrap_cooked" );
static const itype_id itype_porkbelly( "porkbelly" );
static const itype_id itype_rehydrated_meat( "rehydrated_meat" );
static const itype_id itype_rock( "rock" );
static const itype_id itype_soap( "soap" );
static const itype_id itype_test_egg( "test_egg" );
static const itype_id itype_test_glass_pipe_mostly_glass( "test_glass_pipe_mostly_glass" );
static const itype_id itype_test_glass_pipe_mostly_steel( "test_glass_pipe_mostly_steel" );
static const itype_id itype_test_pipe( "test_pipe" );
static const itype_id itype_washed_cured_meat( "washed_cured_meat" );
static const itype_id itype_yarn( "yarn" );

static const quality_id qual_BUTCHER( "BUTCHER" );
static const quality_id qual_HAMMER( "HAMMER" );

static const requirement_id requirement_data_eggs_bird( "eggs_bird" );
static const requirement_id
requirement_data_explosives_casting_standard( "explosives_casting_standard" );
static const requirement_id requirement_data_meat_red_raw( "meat_red_raw" );
static const requirement_id requirement_data_meat_red_raw_curable( "meat_red_raw_curable" );
static const requirement_id requirement_data_meat_vacuum_packable( "meat_vacuum_packable" );

static const trait_id trait_DEBUG_HS( "DEBUG_HS" );
static const trait_id trait_MANDIBLES( "MANDIBLES" );

static std::map<itype_id, int> component_counts( const requirement_data &requirement )
{
    std::map<itype_id, int> counts;
    for( const std::vector<item_comp> &group : requirement.get_components() ) {
        for( const item_comp &component : group ) {
            counts[component.type] = component.count;
        }
    }
    return counts;
}

static void test_requirement_deduplication(
    const requirement_data::alter_item_comp_vector &before,
    std::vector<requirement_data::alter_item_comp_vector> after
)
{
    requirement_data in( {}, {}, before );
    deduped_requirement_data out( in, recipe_id::NULL_ID() );
    CHECK( out.alternatives().size() == after.size() );
    while( after.size() < out.alternatives().size() ) {
        after.emplace_back();
    }

    for( size_t i = 0; i < out.alternatives().size(); ++i ) {
        CAPTURE( i );
        requirement_data this_expected( {}, {}, after[i] );
        CHECK( out.alternatives()[i].list_all() == this_expected.list_all() );
    }
}

TEST_CASE( "simple_requirements_dont_multiply", "[requirement]" )
{
    test_requirement_deduplication( { { { itype_rock, 1 } } }, { { { { itype_rock, 1 } } } } );
}

TEST_CASE( "survivor_telescope_inspired_example", "[requirement]" )
{
    test_requirement_deduplication(
    { { { itype_rock, 1 }, { itype_soap, 1 } }, { { itype_rock, 1 } } }, {
        { { { itype_soap, 1 } }, { { itype_rock, 1 } } },
        { { { itype_rock, 2 } } }
    } );
}

TEST_CASE( "survivor_telescope_inspired_example_2", "[requirement]" )
{
    test_requirement_deduplication(
    { { { itype_ash, 1 } }, { { itype_rock, 1 }, { itype_soap, 1 } }, { { itype_rock, 1 } }, { { itype_lye, 1 } } }, {
        { { { itype_ash, 1 } }, { { itype_soap, 1 } }, { { itype_rock, 1 } }, { { itype_lye, 1 } } },
        { { { itype_ash, 1 } }, { { itype_rock, 2 } }, { { itype_lye, 1 } } }
    } );
}

TEST_CASE( "woods_soup_inspired_example", "[requirement]" )
{
    test_requirement_deduplication(
    { { { itype_rock, 1 }, { itype_soap, 1 } }, { { itype_rock, 1 }, { itype_yarn, 1 } } }, {
        { { { itype_soap, 1 } }, { { itype_rock, 1 }, { itype_yarn, 1 } } },
        { { { itype_rock, 1 } }, { { itype_yarn, 1 } } },
        { { { itype_rock, 2 } } }
    } );
}

TEST_CASE( "triple_overlap_1", "[requirement]" )
{
    test_requirement_deduplication( {
        { { itype_rock, 1 }, { itype_soap, 1 } },
        { { itype_rock, 1 } },
        { { itype_soap, 1 } }
    }, {
        { { { itype_rock, 1 } }, { { itype_soap, 2 } } },
        { { { itype_rock, 2 } }, { { itype_soap, 1 } } },
    } );
}

TEST_CASE( "triple_overlap_2", "[requirement]" )
{
    test_requirement_deduplication( {
        { { itype_rock, 1 }, { itype_soap, 1 } },
        { { itype_rock, 1 }, { itype_yarn, 1 } },
        { { itype_soap, 1 }, { itype_chem_sulphuric_acid, 1 } }
    }, {
        { { { itype_soap, 1 } }, { { itype_rock, 1 }, { itype_yarn, 1 } }, { { itype_chem_sulphuric_acid, 1 } } },
        { { { itype_rock, 1 }, { itype_yarn, 1 } }, { { itype_soap, 2 } } },
        { { { itype_rock, 1 } }, { { itype_yarn, 1 } }, { { itype_chem_sulphuric_acid, 1 }, { itype_soap, 1 } } },
        { { { itype_rock, 2 } }, { { itype_chem_sulphuric_acid, 1 }, { itype_soap, 1 } } },
    } );
}

TEST_CASE( "triple_overlap_3", "[requirement]" )
{
    test_requirement_deduplication( {
        { { itype_rock, 1 }, { itype_soap, 1 } },
        { { itype_rock, 1 }, { itype_yarn, 1 } },
        { { itype_soap, 1 }, { itype_yarn, 1 } }
    }, {
        // These results are not ideal.  Two of them are equivalent and
        // another two could be merged.  But they are correct, and that
        // seems good enough for now.  I don't anticipate any real recipes
        // being as complicated to resolve as this one.
        { { { itype_soap, 1 } }, { { itype_rock, 1 } }, { { itype_yarn, 1 } } },
        { { { itype_soap, 1 } }, { { itype_yarn, 2 } } },
        { { { itype_rock, 1 }, { itype_yarn, 1 } }, { { itype_soap, 2 } } },
        { { { itype_rock, 1 } }, { { itype_yarn, 1 } }, { { itype_soap, 1 } } },
        { { { itype_rock, 1 } }, { { itype_yarn, 2 } } },
        { { { itype_rock, 2 } }, { { itype_yarn, 1 }, { itype_soap, 1 } } },
    } );
}

TEST_CASE( "deduplicate_repeated_requirements", "[requirement]" )
{
    test_requirement_deduplication( {
        { { itype_rock, 1 } }, { { itype_yarn, 1 } }, { { itype_rock, 1 } }, { { itype_yarn, 1 } }
    }, {
        { { { itype_rock, 2 } }, { { itype_yarn, 2 } } },
    } );
}

TEST_CASE( "requirement_extension", "[requirement]" )
{
    SECTION( "basic_component_extension" ) {
        const std::vector<std::vector<item_comp>> &req_comp = requirement_data_eggs_bird->get_components();

        REQUIRE( !req_comp.empty() );
        REQUIRE( req_comp.size() == 1 );
        REQUIRE( req_comp.front().size() > 1 );

        bool found_extended_comp = false;
        for( const item_comp &comp : req_comp[0] ) {
            if( comp.type == itype_test_egg ) {
                found_extended_comp = true;
                CHECK( comp.count == 2 );
            }
        }
        CHECK( found_extended_comp );
    }

    SECTION( "multigroup_tool_extension" ) {
        const std::vector<std::vector<tool_comp>> &req_tool =
                requirement_data_explosives_casting_standard->get_tools();

        REQUIRE( !req_tool.empty() );
        REQUIRE( req_tool.size() == 2 );
        REQUIRE( req_tool[0].size() > 1 );
        REQUIRE( req_tool[1].size() > 3 );

        std::vector<std::map<const itype_id, bool>> found_itype_maps = {
            {
                { itype_metal_tank_test, false }
            },
            {
                { itype_test_pipe, false },
                { itype_test_glass_pipe_mostly_steel, false },
                { itype_test_glass_pipe_mostly_glass, false }
            }
        };

        for( int i = 0; i < static_cast<int>( req_tool.size() ); i++ ) {
            for( const tool_comp &tool : req_tool[i] ) {
                for( std::pair<const itype_id, bool> &f : found_itype_maps[i] ) {
                    if( tool.type == f.first ) {
                        f.second = true;
                    }
                }
            }
        }

        for( const std::map<const itype_id, bool> &f : found_itype_maps ) {
            for( const std::pair<const itype_id, bool> &found : f ) {
                CAPTURE( found.first.c_str() );
                CHECK( found.second );
            }
        }
    }
}

TEST_CASE( "red_meat_preservation_requirements", "[requirement][curing]" )
{
    const std::map<itype_id, int> expected_curable = {
        { itype_demihuman_flesh, 1 },
        { itype_demihuman_meat_scrap, 10 },
        { itype_human_flesh, 1 },
        { itype_human_meat_scrap, 10 },
        { itype_meat, 1 },
        { itype_meat_scrap, 10 },
        { itype_mutant_human_flesh, 1 },
        { itype_mutant_meat, 1 },
        { itype_mutant_meat_scrap, 10 },
        { itype_porkbelly, 1 }
    };
    CHECK( component_counts( requirement_data_meat_red_raw_curable.obj() ) == expected_curable );

    std::map<itype_id, int> expected_raw = expected_curable;
    expected_raw.emplace( itype_washed_cured_meat, 1 );
    CHECK( component_counts( requirement_data_meat_red_raw.obj() ) == expected_raw );

    const std::map<itype_id, int> expected_vacuum_packable = {
        { itype_cooked_cured_meat, 1 },
        { itype_demihuman_cooked, 1 },
        { itype_human_cooked, 1 },
        { itype_meat_cooked, 1 },
        { itype_meat_fatty_cooked, 1 },
        { itype_meat_fried, 1 },
        { itype_meat_pickled, 1 },
        { itype_meat_scrap_cooked, 10 },
        { itype_meat_smoked, 1 },
        { itype_mutant_human_cooked, 1 },
        { itype_mutant_meat_cooked, 1 },
        { itype_mutant_meat_scrap_cooked, 10 },
        { itype_rehydrated_meat, 1 }
    };
    CHECK( component_counts( requirement_data_meat_vacuum_packable.obj() ) ==
           expected_vacuum_packable );
}

TEST_CASE( "disassembly_requirements_remove_empty_quality_groups", "[requirement][disassembly]" )
{
    requirement_data original;
    SECTION( "no original tool qualities" ) {}
    SECTION( "knitting quality is no longer required" ) {
        original = requirement_data( {}, { { quality_requirement( quality_id( "KNIT" ), 1, 1 ) } }, {} );
    }
    SECTION( "glare protection is no longer required" ) {
        original = requirement_data( {}, { { quality_requirement( quality_id( "GLARE" ), 1, 1 ) } }, {} );
    }
    const requirement_data disassembly = original.disassembly_requirements();
    CHECK( disassembly.get_qualities().empty() );
    CHECK( disassembly.can_make_with_inventory( nullptr, temp_crafting_inventory(),
            return_true<item> ) );
}

TEST_CASE( "disassembly_requirements_preserve_required_qualities", "[requirement][disassembly]" )
{
    requirement_data original;
    quality_id expected;
    SECTION( "an unchanged quality" ) {
        expected = qual_HAMMER;
        original = requirement_data( {}, { { quality_requirement( expected, 1, 1 ) } }, {} );
    }
    SECTION( "sewing is replaced by cutting" ) {
        expected = quality_id( "CUT" );
        original = requirement_data( {}, { { quality_requirement( quality_id( "SEW" ), 1, 1 ) } }, {} );
    }
    const requirement_data disassembly = original.disassembly_requirements();
    REQUIRE( disassembly.get_qualities().size() == 1 );
    REQUIRE( disassembly.get_qualities().front().size() == 1 );
    CHECK( disassembly.get_qualities().front().front().type == expected );
    CHECK_FALSE( disassembly.can_make_with_inventory( nullptr, temp_crafting_inventory(),
                 return_true<item> ) );
}

TEST_CASE( "requirement_checks_follow_their_actor_mode", "[requirement]" )
{
    clear_avatar();
    avatar &u = get_avatar();
    const temp_crafting_inventory empty_inv;

    GIVEN( "a requirement demanding a quality, a tool and a component" ) {
        const requirement_data req( { { tool_comp( itype_hammer, -1 ) } },
        { { quality_requirement( qual_HAMMER, 1, 1 ) } },
        { { item_comp( itype_rock, 1 ) } } );
        const quality_requirement qual_req( qual_HAMMER, 1, 1 );
        const tool_comp tool_req( itype_hammer, -1 );
        const item_comp comp_req( itype_rock, 1 );

        WHEN( "the avatar carries a qualifying tool and the component" ) {
            u.wear_item( item( itype_debug_backpack ) );
            u.i_add( item( itype_hammer ) );
            u.i_add( item( itype_rock ) );

            THEN( "an inventory-only check is decided on the passed inventory alone" ) {
                CHECK_FALSE( req.can_make_with_inventory( nullptr, empty_inv,
                             return_true<item> ) );
                CHECK_FALSE( qual_req.has( nullptr, empty_inv, return_true<item> ) );
            }
        }

        WHEN( "the avatar has debug hammerspace" ) {
            u.set_mutation( trait_DEBUG_HS );

            THEN( "an inventory-only check grants none of it, at any level" ) {
                CHECK_FALSE( req.can_make_with_inventory( nullptr, empty_inv,
                             return_true<item> ) );
                CHECK_FALSE( qual_req.has( nullptr, empty_inv, return_true<item> ) );
                CHECK_FALSE( tool_req.has( nullptr, empty_inv, return_true<item> ) );
                CHECK_FALSE( comp_req.has( nullptr, empty_inv, return_true<item> ) );
            }

            THEN( "the display path agrees with the refusal" ) {
                CHECK( qual_req.get_color( nullptr, false, empty_inv,
                                           return_true<item> ) != c_green );
            }

            THEN( "the same check for the avatar as actor is granted" ) {
                CHECK( req.can_make_with_inventory( &u, empty_inv, return_true<item> ) );
            }
        }

        WHEN( "an NPC without the trait stands beside a hammerspace avatar" ) {
            u.set_mutation( trait_DEBUG_HS );
            standard_npc guy( &g->runtime(), "ModeTester" );

            THEN( "the NPC is not granted the avatar's hammerspace" ) {
                CHECK_FALSE( req.can_make_with_inventory( &guy, empty_inv,
                             return_true<item> ) );
            }

            THEN( "the NPC's own trait is what grants it" ) {
                guy.set_mutation( trait_DEBUG_HS );
                CHECK( req.can_make_with_inventory( &guy, empty_inv, return_true<item> ) );
            }
        }
    }

    GIVEN( "a crafter whose only butchering quality is a mutation grant" ) {
        u.set_mutation( trait_MANDIBLES );
        const quality_requirement butcher_req( qual_BUTCHER, 1, 1 );

        THEN( "the actor-aware check reaches the intrinsic grant" ) {
            CHECK( butcher_req.has( &u, empty_inv, return_true<item> ) );
        }

        THEN( "the inventory-only check has no actor to reach it through" ) {
            CHECK_FALSE( butcher_req.has( nullptr, empty_inv, return_true<item> ) );
        }
    }

    GIVEN( "the default butchery ladder, whose tiers differ in speed" ) {
        u.set_mutation( trait_DEBUG_HS );
        standard_npc guy( &g->runtime(), "ModeTester" );

        THEN( "the actor decides which tier is reachable" ) {
            // The hammerspace avatar satisfies the first tier; the bare NPC falls
            // through to the fastest-tier fallback, so the pairs differ.  Depends on
            // the "default" ladder carrying more than one speed tier.
            const std::pair<float, requirement_id> for_avatar =
                butchery_requirements_default.obj().get_fastest_requirements(
                    &u, empty_inv, creature_size::medium, butcher_type::FULL );
            const std::pair<float, requirement_id> for_npc =
                butchery_requirements_default.obj().get_fastest_requirements(
                    &guy, empty_inv, creature_size::medium, butcher_type::FULL );
            CHECK( for_avatar != for_npc );
        }
    }
}
