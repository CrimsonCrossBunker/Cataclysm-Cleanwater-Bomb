#include <set>
#include <string>
#include <utility>
#include <vector>

#include "cata_catch.h"
#include "domains/systems/coordinates.h"
#include "domains/combat/damage.h"
#include "domains/map/fire.h"
#include "game.h"
#include "item.h"
#include "domains/items/item_location.h"
#include "legacy_frontends/legacy_world_globals.h"
#include "domains/map/map_helpers.h"
#include "domains/map/map_scale_constants.h"
#include "domains/items/material.h"
#include "domains/npc/npc.h"
#include "domains/map/point.h"
#include "domains/combat/projectile.h"
#include "domains/systems/string_formatter.h"
#include "domains/systems/type_id.h"
#include "domains/items/item_armor_ops.h"
#include "domains/items/item_crafting_ops.h"

static const ammo_effect_str_id ammo_effect_SHATTER_SELF( "SHATTER_SELF" );

static const damage_type_id damage_acid( "acid" );
static const damage_type_id damage_bash( "bash" );
static const damage_type_id damage_bullet( "bullet" );
static const damage_type_id damage_cut( "cut" );
static const damage_type_id damage_heat( "heat" );
static const damage_type_id damage_stab( "stab" );

static const itype_id itype_test_fire_ax_mostly_steel( "test_fire_ax_mostly_steel" );
static const itype_id itype_test_fire_ax_mostly_wood( "test_fire_ax_mostly_wood" );
static const itype_id itype_test_glass_pipe_mostly_glass( "test_glass_pipe_mostly_glass" );
static const itype_id itype_test_glass_pipe_mostly_steel( "test_glass_pipe_mostly_steel" );
static const itype_id itype_test_shears_mostly_plastic( "test_shears_mostly_plastic" );
static const itype_id itype_test_shears_mostly_steel( "test_shears_mostly_steel" );

static const material_id material_glass( "glass" );
static const material_id material_lycra( "lycra" );
static const material_id material_lycra_resist_override_stab( "lycra_resist_override_stab" );
static const material_id material_plastic( "plastic" );
static const material_id material_steel( "steel" );
static const material_id material_wood( "wood" );

static constexpr int num_iters = 1000;
static constexpr tripoint_bub_ms dude_pos( HALF_MAPSIZE_X, HALF_MAPSIZE_Y, 0 );
static constexpr tripoint_bub_ms target_pos( HALF_MAPSIZE_X - 10, HALF_MAPSIZE_Y, 0 );

static void check_near( const std::string &subject, float prob, const float expected,
                        const float tolerance )
{
    const float low = expected - tolerance;
    const float high = expected + tolerance;
    THEN( string_format( "%s is between %.1f and %.1f", subject, low, high ) ) {
        REQUIRE( prob > low );
        REQUIRE( prob < high );
    }
}

TEST_CASE( "Resistance_vs_material_portions", "[material]" )
{
    const item mostly_steel( itype_test_shears_mostly_steel );
    const item mostly_plastic( itype_test_shears_mostly_plastic );

    REQUIRE( ccb::domains::items::get_base_material( mostly_steel ).id == material_steel );
    REQUIRE( ccb::domains::items::get_base_material( mostly_plastic ).id == material_plastic );

    CHECK( ccb::domains::items::resist( mostly_steel,  damage_cut ) > ccb::domains::items::resist( mostly_plastic,  damage_cut ) );
    CHECK( ccb::domains::items::resist( mostly_steel,  damage_acid ) == ccb::domains::items::resist( mostly_plastic,  damage_acid ) );
    CHECK( ccb::domains::items::resist( mostly_steel,  damage_bash ) > ccb::domains::items::resist( mostly_plastic,  damage_bash ) );
    CHECK( ccb::domains::items::resist( mostly_steel,  damage_heat ) == ccb::domains::items::resist( mostly_plastic,  damage_heat ) );
    CHECK( ccb::domains::items::resist( mostly_steel,  damage_stab ) > ccb::domains::items::resist( mostly_plastic,  damage_stab ) );
    CHECK( ccb::domains::items::resist( mostly_steel,  damage_bullet ) > ccb::domains::items::resist( mostly_plastic,  damage_bullet ) );
    CHECK( ccb::domains::items::chip_resistance( mostly_steel ) > ccb::domains::items::chip_resistance( mostly_plastic ) );
}

TEST_CASE( "Portioned_material_flammability", "[material]" )
{
    const item mostly_steel( itype_test_fire_ax_mostly_steel );
    const item mostly_wood( itype_test_fire_ax_mostly_wood );

    REQUIRE( ccb::domains::items::get_base_material( mostly_steel ).id == material_steel );
    REQUIRE( ccb::domains::items::get_base_material( mostly_wood ).id == material_wood );

    fire_data frd;
    frd.contained = true;
    const float steel_burn = ccb::domains::items::simulate_burn( mostly_steel,  frd );
    frd = fire_data();
    frd.contained = true;
    const float wood_burn = ccb::domains::items::simulate_burn( mostly_wood,  frd );

    CHECK( steel_burn < wood_burn );
}

TEST_CASE( "Glass_portion_breakability", "[material] [slow]" )
{
    clear_creatures();
    standard_npc dude( &g->runtime(), "TestCharacter", dude_pos, {}, 0, 8, 8, 8, 8 );
    item mostly_glass( itype_test_glass_pipe_mostly_glass );
    item mostly_steel( itype_test_glass_pipe_mostly_steel );

    REQUIRE( ccb::domains::items::get_base_material( mostly_glass ).id == material_glass );
    REQUIRE( ccb::domains::items::get_base_material( mostly_steel ).id == material_steel );

    SECTION( "Throwing pipe made mostly of glass, 8 STR" ) {
        REQUIRE( dude.wield( mostly_glass ) );
        int shatter_count = 0;
        for( int i = 0; i < num_iters; i++ ) {
            dealt_projectile_attack atk = dude.throw_item( target_pos, *dude.get_wielded_item() );
            if( atk.proj.proj_effects.find( ammo_effect_SHATTER_SELF ) != atk.proj.proj_effects.end() ) {
                shatter_count++;
            }
        }
        check_near( "Chance of glass breaking", static_cast<float>( shatter_count ) / num_iters, 0.72f,
                    0.08f );
    }

    SECTION( "Throwing pipe made mostly of steel, 8 STR" ) {
        REQUIRE( dude.wield( mostly_steel ) );
        int shatter_count = 0;
        for( int i = 0; i < num_iters; i++ ) {
            dealt_projectile_attack atk = dude.throw_item( target_pos, *dude.get_wielded_item() );
            if( atk.proj.proj_effects.find( ammo_effect_SHATTER_SELF ) != atk.proj.proj_effects.end() ) {
                shatter_count++;
            }
        }
        check_near( "Chance of glass breaking", static_cast<float>( shatter_count ) / num_iters, 0.42f,
                    0.08f );
    }
}

TEST_CASE( "Override_derived_resistance", "[material]" )
{
    // Materials don't store derived resistances, instead they're derived at the item level.
    // Just check that this is still the case.
    REQUIRE( damage_stab->derived_from.first == damage_cut );
    CHECK( material_lycra->resist( damage_cut ) == 1.f );
    CHECK( material_lycra->resist( damage_stab ) == 0.f );
    CHECK( material_lycra_resist_override_stab->resist( damage_cut ) == 2.f );
    CHECK( material_lycra_resist_override_stab->resist( damage_stab ) == 50.f );
}
