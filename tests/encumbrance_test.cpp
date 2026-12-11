#include <functional>
#include <map>
#include <string>
#include <vector>

#include "domains/character/bodypart.h"
#include "cata_catch.h"
#include "domains/character/character.h"
#include "domains/character/character_attire.h"
#include "domains/systems/debug.h"
#include "domains/systems/display.h"
#include "item.h"
#include "domains/items/item_contents.h"
#include "legacy_frontends/legacy_world_globals.h"
#include "domains/npc/npc.h"
#include "domains/items/pocket_type.h"
#include "domains/systems/type_id.h"
#include "domains/character/char_inventory_ops.h"
#include "domains/character/char_progression_social_ops.h"
#include "domains/items/item_pockets_ops.h"

static const flag_id json_flag_UNDERSIZE( "UNDERSIZE" );

static const itype_id itype_holster( "holster" );
static const itype_id itype_test_ballistic_vest( "test_ballistic_vest" );
static const itype_id itype_test_complex_phase( "test_complex_phase" );
static const itype_id itype_test_ghost_vest( "test_ghost_vest" );
static const itype_id itype_test_jacket_jean( "test_jacket_jean" );
static const itype_id itype_test_load_bearing_vest( "test_load_bearing_vest" );
static const itype_id itype_test_longshirt( "test_longshirt" );
static const itype_id itype_test_plate( "test_plate" );
static const itype_id itype_test_plate_skirt( "test_plate_skirt" );
static const itype_id itype_test_postman_shirt( "test_postman_shirt" );

TEST_CASE( "encumbrance_description_requires_a_bodypart", "[encumbrance][display]" )
{
    npc example_npc;
    REQUIRE( example_npc.get_body().empty() );

    std::vector<std::string> description;
    const std::string diagnostics = capture_debugmsg_during( [&]() {
        description = display::get_encumbrance_description( example_npc, bodypart_id( "torso" ) );
    } );
    CHECK( description.empty() );
    CHECK( diagnostics.find( "Could not find bodypart torso" ) != std::string::npos );

    example_npc.set_body();
    REQUIRE_FALSE( example_npc.get_body().empty() );
    for( const bodypart_id &part_id : example_npc.get_all_body_parts() ) {
        CAPTURE( part_id );
        CHECK_FALSE( display::get_encumbrance_description( example_npc, part_id ).empty() );
    }
}

static void test_encumbrance_on(
    Character &p,
    const std::vector<item> &clothing,
    const std::string &body_part,
    int expected_encumbrance,
    const std::function<void( Character & )> &tweak_player = {}
)
{
    CAPTURE( body_part );
    p.set_body();
    ccb::domains::character::clear_mutations( p );
    ccb::domains::character::clear_worn( p );
    if( tweak_player ) {
        tweak_player( p );
    }
    for( const item &i : clothing ) {
        p.inventory_state().worn.wear_item( p, i, false, false, false );
    }
    //if the character is made TINY their stored kcal means they are now obese and have penalties
    p.set_stored_kcal( p.get_healthy_kcal() );
    p.calc_encumbrance();
    CHECK( p.get_part_encumbrance( bodypart_id( body_part ) )  == expected_encumbrance );
}

static void test_encumbrance_items(
    const std::vector<item> &clothing,
    const std::string &body_part,
    const int expected_encumbrance,
    const std::function<void( Character & )> &tweak_player = {}
)
{
    // Test NPC first because NPC code can accidentally end up using properties
    // of g->u, and such bugs are hidden if we test the other way around.
    SECTION( "testing on npc" ) {
        npc example_npc;
        test_encumbrance_on( example_npc, clothing, body_part, expected_encumbrance, tweak_player );
    }
    SECTION( "testing on player" ) {
        test_encumbrance_on( get_player_character(), clothing, body_part, expected_encumbrance,
                             tweak_player );
    }
}

static void test_encumbrance(
    const std::vector<itype_id> &clothing_types,
    const std::string &body_part,
    const int expected_encumbrance
)
{
    CAPTURE( clothing_types );
    std::vector<item> clothing;
    clothing.reserve( clothing_types.size() );
    for( const itype_id &type : clothing_types ) {
        clothing.emplace_back( type );
    }
    test_encumbrance_items( clothing, body_part, expected_encumbrance );
}

namespace
{
struct add_trait {
    explicit add_trait( const std::string &t ) : trait( t ) {}
    explicit add_trait( const trait_id &t ) : trait( t ) {}

    void operator()( Character &p ) const {
        p.toggle_trait( trait );
    }

    trait_id trait;
};
} // namespace

static constexpr int postman_shirt_e = 0;
static constexpr int longshirt_e = 3;
static constexpr int jacket_jean_e = 9;
static constexpr int ballistic = 6;
static constexpr int load_bearing = 2;
static constexpr int plate = 2;
static constexpr int complex_phase = 10;

TEST_CASE( "regular_clothing_encumbrance", "[encumbrance]" )
{
    test_encumbrance( { itype_test_postman_shirt }, "torso", postman_shirt_e );
    test_encumbrance( { itype_test_longshirt }, "torso", longshirt_e );
    test_encumbrance( { itype_test_jacket_jean }, "torso", jacket_jean_e );
    test_encumbrance( { itype_test_ballistic_vest }, "torso", ballistic );
    test_encumbrance( { itype_test_load_bearing_vest }, "torso", load_bearing );
}

TEST_CASE( "plate_encumbrance", "[encumbrance]" )
{
    item with_plates( itype_test_ballistic_vest );
    ccb::domains::items::force_insert_item( with_plates,  item( itype_test_plate ), pocket_type::CONTAINER );
    test_encumbrance_items( { with_plates }, "torso", ballistic + plate );
}

TEST_CASE( "off_limb_ablative_encumbrance", "[encumbrance]" )
{
    item with_plates( itype_test_ghost_vest );
    ccb::domains::items::force_insert_item( with_plates,  item( itype_test_plate_skirt ), pocket_type::CONTAINER );
    test_encumbrance_items( { with_plates }, "leg_l", plate );
}

TEST_CASE( "separate_layer_encumbrance", "[encumbrance]" )
{
    test_encumbrance( { itype_test_longshirt, itype_test_jacket_jean }, "torso",
                      longshirt_e + jacket_jean_e );
    test_encumbrance( { itype_test_longshirt, itype_test_ballistic_vest }, "torso",
                      longshirt_e + ballistic );
    test_encumbrance( { itype_test_longshirt, itype_test_load_bearing_vest }, "torso",
                      longshirt_e + load_bearing );
}

TEST_CASE( "Complicated_with_split_layers_no_conflict", "[encumbrance]" )
{
    test_encumbrance( { itype_test_complex_phase, itype_test_ballistic_vest }, "torso",
                      ballistic + complex_phase );
}

// make sure ordering still works with pockets
TEST_CASE( "additional_pockets_encumbrance", "[encumbrance]" )
{
    item addition_vest( itype_test_load_bearing_vest );
    item undershirt( itype_test_longshirt );
    addition_vest.get_contents().add_pocket( item( itype_holster ) );

    test_encumbrance_items( { undershirt, addition_vest }, "torso", longshirt_e + load_bearing );
}

TEST_CASE( "out_of_order_encumbrance", "[encumbrance]" )
{
    test_encumbrance( { itype_test_jacket_jean, itype_test_longshirt }, "torso",
                      longshirt_e * 2 + jacket_jean_e );
}

TEST_CASE( "same_layer_encumbrance", "[encumbrance]" )
{
    // When stacking within a layer, encumbrance for additional items is
    // counted twice
    test_encumbrance( { itype_test_longshirt, itype_test_longshirt }, "torso",
                      longshirt_e * 2 + longshirt_e );
    // ... with a minimum of 2
    test_encumbrance( { itype_test_postman_shirt, itype_test_postman_shirt }, "torso",
                      postman_shirt_e * 2 + 2 );
    // ... and a maximum of 10
    test_encumbrance( { itype_test_jacket_jean, itype_test_jacket_jean }, "torso",
                      jacket_jean_e * 2 + 10 );
}

TEST_CASE( "tiny_clothing", "[encumbrance]" )
{
    item i( itype_test_longshirt );
    i.set_flag( json_flag_UNDERSIZE );
    test_encumbrance_items( { i }, "torso", longshirt_e * 3 );
}

TEST_CASE( "tiny_character", "[encumbrance]" )
{
    item i( itype_test_longshirt );
    SECTION( "regular shirt" ) {
        test_encumbrance_items( { i }, "torso", longshirt_e * 2, add_trait( "SMALL2" ) );
    }
    SECTION( "undersize shrt" ) {
        i.set_flag( json_flag_UNDERSIZE );
        test_encumbrance_items( { i }, "torso", longshirt_e, add_trait( "SMALL2" ) );
    }
}
