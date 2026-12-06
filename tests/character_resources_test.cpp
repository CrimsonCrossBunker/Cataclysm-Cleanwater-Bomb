#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "avatar.h"
#include "cata_catch.h"
#include "domains/character/character.h"
#include "item.h"
#include "legacy_frontends/legacy_world_globals.h"
#include "domains/systems/magic.h"
#include "domains/character/pimpl.h"
#include "player_helpers.h"
#include "domains/crafting/recipe.h"
#include "domains/systems/type_id.h"
#include "domains/character/vitamin.h"
#include "domains/character/char_crafting_ops.h"

static const itype_id itype_stick( "stick" );

static const recipe_id
recipe_cudgel_character_resources_child( "cudgel_character_resources_child" );
static const recipe_id
recipe_cudgel_character_resources_combined( "cudgel_character_resources_combined" );

static const vitamin_id vitamin_blood( "blood" );

static void set_vitamin_level( Character &who, const vitamin_id &vitamin, int value )
{
    who.vitamin_mod( vitamin, value - who.vitamin_get( vitamin ) );
}

static item make_test_craft( const recipe &rec, int batch = 1 )
{
    item component( itype_stick );
    return item( &rec, batch, component );
}

TEST_CASE( "recipe_character_resources_load_and_replace_inherited_costs",
           "[recipe][crafting][character_resources]" )
{
    SECTION( "different resource kinds can be combined" ) {
        const recipe &rec = recipe_cudgel_character_resources_combined.obj();

        const character_resource_costs &resources = rec.get_character_resources();

        CHECK( resources.mana == 1000 );
        CHECK( resources.stamina == 1000 );

        REQUIRE( resources.vitamins.size() == 1 );
        CHECK( resources.vitamins.front().vitamin == vitamin_blood );
        CHECK( resources.vitamins.front().value == 10000 );
        REQUIRE( resources.vitamins.front().safe_level.has_value() );
        CHECK( *resources.vitamins.front().safe_level == -20000 );
    }

    SECTION( "a child object replaces the entire inherited resource block" ) {
        const recipe &rec = recipe_cudgel_character_resources_child.obj();

        const character_resource_costs &resources = rec.get_character_resources();

        CHECK( resources.mana == 0 );
        CHECK( resources.stamina == 0 );
        REQUIRE( resources.vitamins.size() == 1 );
        CHECK( resources.vitamins.front().vitamin == vitamin_blood );
        CHECK( resources.vitamins.front().value == 10000 );
        REQUIRE( resources.vitamins.front().safe_level.has_value() );
        CHECK( *resources.vitamins.front().safe_level == -20000 );
    }
}

TEST_CASE( "craft_character_resources_follow_progress_and_batch_size",
           "[crafting][character_resources]" )
{
    avatar &you = get_avatar();
    clear_avatar();

    const recipe &rec = recipe_cudgel_character_resources_combined.obj();

    const int initial_mana = you.progression().magic->max_mana( you );
    const int initial_stamina = you.get_stamina_max();
    you.progression().magic->set_mana( initial_mana );
    you.set_stamina( initial_stamina );
    set_vitamin_level( you, vitamin_blood, 0 );

    item craft = make_test_craft( rec, 2 );

    SECTION( "a dry run checks availability without changing state" ) {
        CHECK( ccb::domains::character::craft_consume_character_resources( you,  craft, 2500000, false ) );
        CHECK( you.progression().magic->available_mana() == initial_mana );
        CHECK( you.get_stamina() == initial_stamina );
        CHECK( you.vitamin_get( vitamin_blood ) == 0 );
    }

    SECTION( "only the newly reached fraction is consumed" ) {
        REQUIRE( ccb::domains::character::craft_consume_character_resources( you,  craft, 2500000 ) );
        CHECK( you.progression().magic->available_mana() == initial_mana - 500 );
        CHECK( you.get_stamina() == initial_stamina - 500 );
        CHECK( you.vitamin_get( vitamin_blood ) == -5000 );

        // Repeating the same target must not charge the craft twice.
        REQUIRE( ccb::domains::character::craft_consume_character_resources( you,  craft, 2500000 ) );
        CHECK( you.progression().magic->available_mana() == initial_mana - 500 );
        CHECK( you.get_stamina() == initial_stamina - 500 );
        CHECK( you.vitamin_get( vitamin_blood ) == -5000 );

        REQUIRE( ccb::domains::character::craft_consume_character_resources( you,  craft, 5000000 ) );
        CHECK( you.progression().magic->available_mana() == initial_mana - 1000 );
        CHECK( you.get_stamina() == initial_stamina - 1000 );
        CHECK( you.vitamin_get( vitamin_blood ) == -10000 );
    }
}

TEST_CASE( "craft_character_resource_debits_are_atomic",
           "[crafting][character_resources]" )
{
    avatar &you = get_avatar();
    clear_avatar();

    const recipe &rec = recipe_cudgel_character_resources_combined.obj();

    you.progression().magic->set_mana( 1000 );
    you.set_stamina( 999 );
    set_vitamin_level( you, vitamin_blood, 0 );

    item craft = make_test_craft( rec );

    CHECK_FALSE( ccb::domains::character::craft_consume_character_resources( you,  craft, 10000000 ) );
    CHECK( you.progression().magic->available_mana() == 1000 );
    CHECK( you.get_stamina() == 999 );
    CHECK( you.vitamin_get( vitamin_blood ) == 0 );
}

TEST_CASE( "craft_vitamin_availability_respects_the_safe_floor",
           "[crafting][character_resources]" )
{
    avatar &you = get_avatar();
    clear_avatar();
    set_vitamin_level( you, vitamin_blood, -15000 );

    vitamin_resource_cost resource;
    resource.vitamin = vitamin_blood;

    SECTION( "an explicit safe level is used" ) {
        resource.safe_level = -20000;
        CHECK( ccb::domains::character::craft_vitamin_available( you,  resource ) == 5000 );
    }

    SECTION( "the vitamin minimum is the default safe level" ) {
        resource.safe_level.reset();
        CHECK( ccb::domains::character::craft_vitamin_available( you,  resource ) ==
               you.vitamin_get( vitamin_blood ) - vitamin_blood->min() );
    }

    SECTION( "nothing is available below the selected floor" ) {
        resource.safe_level = -10000;
        CHECK( ccb::domains::character::craft_vitamin_available( you,  resource ) == 0 );
    }
}