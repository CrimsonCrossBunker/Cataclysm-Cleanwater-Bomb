#include <string>

#include "avatar.h"
#include "domains/character/avatar_action.h"
#include "domains/character/bodypart.h"
#include "domains/systems/calendar.h"
#include "domains/systems/cata_scope_helpers.h"
#include "cata_catch.h"
#include "domains/systems/coordinates.h"
#include "domains/creatures/monster.h"
#include "domains/game/world_ops.h"
#include "domains/items/flag.h"
#include "item.h"
#include "legacy_frontends/legacy_world_globals.h"
#include "domains/map/map.h"
#include "domains/map/map_helpers.h"
#include "map_helpers_tests.h"
#include "player_helpers.h"
#include "domains/systems/type_id.h"
#include "domains/character/char_inventory_ops.h"
#include "domains/character/char_movement_ops.h"
#include "domains/character/char_progression_social_ops.h"

// Test cases related to movement cost
//
// Functions:
// - Character::run_cost - Modified base movement cost, with effects of mutations and footwear
//
// Mutation fields:
// - movecost_obstacle_modifier
// - movecost_modifier
// - movecost_flatground_modifier
// - stamina_move_cost_mod
//
// TODO:
// - Shoe only on one foot
// - Mycus on fungus

static const character_modifier_id
character_modifier_limb_footing_movecost_mod( "limb_footing_movecost_mod" );
static const character_modifier_id character_modifier_limb_run_cost_mod( "limb_run_cost_mod" );
static const character_modifier_id
character_modifier_limb_speed_movecost_mod( "limb_speed_movecost_mod" );

static const efftype_id effect_downed( "downed" );

static const itype_id itype_roller_blades( "roller_blades" );
static const itype_id itype_roller_shoes_on( "roller_shoes_on" );
static const itype_id itype_rollerskates( "rollerskates" );
static const itype_id itype_sneakers( "sneakers" );
static const itype_id itype_swim_fins( "swim_fins" );
static const itype_id itype_test_briefcase( "test_briefcase" );
static const itype_id itype_test_hazmat_suit( "test_hazmat_suit" );

static const move_mode_id move_mode_crouch( "crouch" );
static const move_mode_id move_mode_prone( "prone" );
static const move_mode_id move_mode_run( "run" );
static const move_mode_id move_mode_walk( "walk" );

static const ter_str_id ter_t_grass( "t_grass" );
static const ter_str_id ter_t_pavement( "t_pavement" );

static const trait_id trait_200_MOVE_COST_REDUCTION( "200_MOVE_COST_REDUCTION" );
static const trait_id trait_HOOVES( "HOOVES" );
static const trait_id trait_LEG_TENTACLES( "LEG_TENTACLES" );
static const trait_id trait_TOUGH_FEET( "TOUGH_FEET" );

TEST_CASE( "being_knocked_down_triples_movement_cost", "[move_cost][downed]" )
{
    avatar &ava = get_avatar();
    clear_avatar();

    // Put on sneakers to normalize run cost to 100
    ava.wear_item( item( itype_sneakers ) );
    REQUIRE( ccb::domains::character::run_cost( ava,  100 ) == 100 );

    ava.add_effect( effect_downed, 1_turns );
    CHECK( ccb::domains::character::run_cost( ava,  100 ) == 300 );
    CHECK( ccb::domains::character::run_cost( ava,  200 ) == 600 );
    CHECK( ccb::domains::character::run_cost( ava,  300 ) == 900 );
    CHECK( ccb::domains::character::run_cost( ava,  400 ) == 1200 );
}

TEST_CASE( "footwear_may_affect_movement_cost", "[move_cost][shoes]" )
{
    avatar &ava = get_avatar();
    map &here = get_map();
    clear_avatar();
    clear_map_without_vision();

    // Ensure expected base modifiers
    REQUIRE( ccb::domains::character::get_modifier( ava,  character_modifier_limb_run_cost_mod ) == 1 );
    REQUIRE( ccb::domains::character::get_modifier( ava,
             character_modifier_limb_speed_movecost_mod ) == 1 );
    REQUIRE( ccb::domains::character::get_modifier( ava,
             character_modifier_limb_footing_movecost_mod ) == 1 );

    SECTION( "without shoes" ) {
        ccb::domains::character::clear_worn( ava );
        REQUIRE_FALSE( ccb::domains::character::is_wearing_shoes( ava ) );
        // Having no shoes adds +8 per foot to base run cost
        CHECK( ccb::domains::character::run_cost( ava,  100 ) == 116 );
    }

    SECTION( "wearing sneakers" ) {
        ccb::domains::character::clear_worn( ava );
        ava.wear_item( item( itype_sneakers ) );
        REQUIRE( ccb::domains::character::is_wearing_shoes( ava ) );
        REQUIRE( ccb::domains::character::get_modifier( ava,
                 character_modifier_limb_run_cost_mod ) == Approx( 1.0 ) );
        // Sneakers eliminate the no-shoes penalty
        CHECK( ccb::domains::character::run_cost( ava,  100 ) == 100 );
    }

    SECTION( "wearing swim fins" ) {
        ccb::domains::character::clear_worn( ava );
        ava.wear_item( item( itype_swim_fins ) );
        REQUIRE( ccb::domains::character::is_wearing_shoes( ava ) );
        REQUIRE( ccb::domains::character::get_modifier( ava,
                 character_modifier_limb_run_cost_mod ) == Approx( 1.11696 ) );
        // Swim fins multiply cost by 1.5
        CHECK( ccb::domains::character::run_cost( ava,  100 ) == 167 );
    }

    GIVEN( "wearing rollerblades (ROLLER_INLINE)" ) {
        ccb::domains::character::clear_worn( ava );
        ava.wear_item( item( itype_roller_blades ) );
        REQUIRE( ava.worn_with_flag( flag_ROLLER_INLINE ) );
        REQUIRE( ccb::domains::character::get_modifier( ava,
                 character_modifier_limb_run_cost_mod ) == Approx( 1.11696 ) );
        WHEN( "on pavement and running" ) {
            ava.set_movement_mode( move_mode_run );
            here.ter_set( ava.pos_bub(), ter_t_pavement );
            THEN( "much faster than sneakers" ) {
                CHECK( ccb::domains::character::run_cost( ava,  100 ) == 27 );
            }
        }
        WHEN( "on grass" ) {
            here.ter_set( ava.pos_bub(), ter_t_grass );
            THEN( "much slower than sneakers" ) {
                CHECK( ccb::domains::character::run_cost( ava,  100 ) == 167 );
            }
        }
    }

    GIVEN( "wearing roller skates (ROLLER_QUAD)" ) {
        ccb::domains::character::clear_worn( ava );
        ava.wear_item( item( itype_rollerskates ) );
        REQUIRE( ava.worn_with_flag( flag_ROLLER_QUAD ) );
        REQUIRE( ccb::domains::character::get_modifier( ava,
                 character_modifier_limb_run_cost_mod ) == Approx( 1.11696 ) );
        WHEN( "on pavement and running" ) {
            ava.set_movement_mode( move_mode_run );
            here.ter_set( ava.pos_bub(), ter_t_pavement );
            THEN( "faster than sneakers" ) {
                CHECK( ccb::domains::character::run_cost( ava,  100 ) == 39 );
            }
        }
        WHEN( "on grass" ) {
            here.ter_set( ava.pos_bub(), ter_t_grass );
            THEN( "slower than sneakers" ) {
                CHECK( ccb::domains::character::run_cost( ava,  100 ) == 145 );
            }
        }
    }

    GIVEN( "wearing heelys (ROLLER_ONE)" ) {
        ccb::domains::character::clear_worn( ava );
        ava.wear_item( item( itype_roller_shoes_on ) );
        REQUIRE( ava.worn_with_flag( flag_ROLLER_ONE ) );
        REQUIRE( ccb::domains::character::get_modifier( ava,
                 character_modifier_limb_run_cost_mod ) == Approx( 1.0 ) );
        WHEN( "on pavement and running" ) {
            ava.set_movement_mode( move_mode_run );
            here.ter_set( ava.pos_bub(), ter_t_pavement );
            THEN( "slightly faster than sneakers" ) {
                CHECK( ccb::domains::character::run_cost( ava,  100 ) == 42 );
            }
        }
        WHEN( "on grass" ) {
            here.ter_set( ava.pos_bub(), ter_t_grass );
            THEN( "slightly slower than sneakers" ) {
                CHECK( ccb::domains::character::run_cost( ava,  100 ) == 110 );
            }
        }
    }
}

TEST_CASE( "mutations_may_affect_movement_cost", "[move_cost][mutation]" )
{
    avatar &ava = get_avatar();
    clear_avatar();

    // Base movement cost for relative comparisons
    // This is the speed of an unmutated character wearing sneakers on both feet
    const int base_cost = 100;

    GIVEN( "no mutations" ) {
        THEN( "wearing sneakers gives baseline 100 movement speed" ) {
            ccb::domains::character::clear_worn( ava );
            ava.wear_item( item( itype_sneakers ) );
            CHECK( ccb::domains::character::run_cost( ava,  100 ) == Approx( base_cost ) );
        }
        THEN( "being barefoot gives a +16 movement cost penalty" ) {
            ccb::domains::character::clear_worn( ava );
            CHECK( ccb::domains::character::run_cost( ava,  100 ) == Approx( base_cost + 16 ) );
        }
    }

    GIVEN( "infinite movecost reduction from enchantments" ) {
        ava.toggle_trait( trait_200_MOVE_COST_REDUCTION );
        THEN( "there is still a minimum cost" ) {
            ccb::domains::character::clear_worn( ava );
            CHECK( ccb::domains::character::run_cost( ava,  100 ) > 0 );
        }
    }

    GIVEN( "LEG_TENTACLES" ) {
        ava.toggle_trait( trait_LEG_TENTACLES );
        THEN( "barefoot penalty does not apply, but movement is slower" ) {
            ccb::domains::character::clear_worn( ava );
            CHECK( ccb::domains::character::run_cost( ava,  100 ) == Approx( 1.21 * base_cost ) );
        }
    }

    GIVEN( "HOOVES" ) {
        ava.toggle_trait( trait_HOOVES );
        THEN( "barefoot penalty does not apply" ) {
            ccb::domains::character::clear_worn( ava );
            CHECK( ccb::domains::character::run_cost( ava,  100 ) == Approx( base_cost ) );
        }
    }

    GIVEN( "TOUGH_FEET" ) {
        ava.toggle_trait( trait_TOUGH_FEET );
        THEN( "barefoot penalty does not apply" ) {
            ccb::domains::character::clear_worn( ava );
            CHECK( ccb::domains::character::run_cost( ava,  100 ) == Approx( base_cost ) );
        }
    }
}

TEST_CASE( "Crawl_score_effects_on_movement_cost", "[move_cost]" )
{
    // No limb damage
    GIVEN( "Character is uninjured and unencumbered" ) {
        avatar &u = get_avatar();
        clear_avatar();
        clear_map_without_vision();
        u.wear_item( item( itype_sneakers ) );
        u.set_moves( 0 );

        WHEN( "is walking" ) {
            u.set_movement_mode( move_mode_walk );
            REQUIRE( u.get_moves() == 0 );
            THEN( "no crawling modifier" ) {
                CHECK( ccb::domains::character::run_cost( u,  100 ) == 100 );
                avatar_action::move( u, get_map(), tripoint_rel_ms::south );
                CHECK( u.get_moves() == -100 );
            }
        }
        WHEN( "is crouching" ) {
            u.set_movement_mode( move_mode_crouch );
            REQUIRE( u.get_moves() == 0 );
            THEN( "no crawling modifier" ) {
                CHECK( ccb::domains::character::run_cost( u,  100 ) == 200 );
                avatar_action::move( u, get_map(), tripoint_rel_ms::south );
                CHECK( u.get_moves() == -200 );
            }
        }
        WHEN( "is prone" ) {
            u.set_movement_mode( move_mode_prone );
            REQUIRE( u.get_moves() == 0 );
            THEN( "apply crawling modifier" ) {
                CHECK( ccb::domains::character::run_cost( u,  100 ) == 600 );
                avatar_action::move( u, get_map(), tripoint_rel_ms::south );
                CHECK( u.get_moves() == -600 );
            }
        }
    }
    GIVEN( "Character is uninjured and has 30 arm encumbrance" ) {
        avatar &u = get_avatar();
        clear_avatar();
        u.wear_item( item( itype_sneakers ) );
        u.wear_item( item( itype_test_briefcase ) );
        u.set_moves( 0 );

        WHEN( "is walking" ) {
            u.set_movement_mode( move_mode_walk );
            REQUIRE( u.get_moves() == 0 );
            THEN( "no crawling modifier" ) {
                CHECK( ccb::domains::character::run_cost( u,  100 ) == 100 );
                avatar_action::move( u, get_map(), tripoint_rel_ms::south );
                CHECK( u.get_moves() == -100 );
            }
        }
        WHEN( "is crouching" ) {
            u.set_movement_mode( move_mode_crouch );
            REQUIRE( u.get_moves() == 0 );
            THEN( "no crawling modifier" ) {
                CHECK( ccb::domains::character::run_cost( u,  100 ) == 200 );
                avatar_action::move( u, get_map(), tripoint_rel_ms::south );
                CHECK( u.get_moves() == -200 );
            }
        }
        WHEN( "is prone" ) {
            u.set_movement_mode( move_mode_prone );
            REQUIRE( u.get_moves() == 0 );
            THEN( "apply crawling modifier" ) {
                CHECK( ccb::domains::character::run_cost( u,  100 ) == 660 );
                avatar_action::move( u, get_map(), tripoint_rel_ms::south );
                CHECK( u.get_moves() == -660 );
            }
        }
    }
    GIVEN( "Character is uninjured and has 37 encumbrance, all limbs" ) {
        avatar &u = get_avatar();
        clear_avatar();
        u.wear_item( item( itype_test_hazmat_suit ) );
        u.set_moves( 0 );

        WHEN( "is walking" ) {
            u.set_movement_mode( move_mode_walk );
            REQUIRE( u.get_moves() == 0 );
            THEN( "no crawling modifier" ) {
                CHECK( ccb::domains::character::run_cost( u,  100 ) == 154 );
                avatar_action::move( u, get_map(), tripoint_rel_ms::south );
                CHECK( u.get_moves() == -154 );
            }
        }
        WHEN( "is crouching" ) {
            u.set_movement_mode( move_mode_crouch );
            REQUIRE( u.get_moves() == 0 );
            THEN( "no crawling modifier" ) {
                CHECK( ccb::domains::character::run_cost( u,  100 ) == 309 );
                avatar_action::move( u, get_map(), tripoint_rel_ms::south );
                CHECK( u.get_moves() == -309 );
            }
        }
        WHEN( "is prone" ) {
            u.set_movement_mode( move_mode_prone );
            REQUIRE( u.get_moves() == 0 );
            THEN( "apply crawling modifier" ) {
                CHECK( ccb::domains::character::run_cost( u,  100 ) == 932 );
                avatar_action::move( u, get_map(), tripoint_rel_ms::south );
                CHECK( u.get_moves() == -932 );
            }
        }
    }
    // Damaged arm
    GIVEN( "Character has damaged arm and is unencumbered" ) {
        avatar &u = get_avatar();
        clear_avatar();
        u.wear_item( item( itype_sneakers ) );
        u.set_part_hp_cur( body_part_arm_l, 10 );
        u.set_moves( 0 );

        WHEN( "is walking" ) {
            u.set_movement_mode( move_mode_walk );
            REQUIRE( u.get_moves() == 0 );
            THEN( "no crawling modifier" ) {
                CHECK( ccb::domains::character::run_cost( u,  100 ) == 100 );
                avatar_action::move( u, get_map(), tripoint_rel_ms::south );
                CHECK( u.get_moves() == -100 );
            }
        }
        WHEN( "is crouching" ) {
            u.set_movement_mode( move_mode_crouch );
            REQUIRE( u.get_moves() == 0 );
            THEN( "no crawling modifier" ) {
                CHECK( ccb::domains::character::run_cost( u,  100 ) == 200 );
                avatar_action::move( u, get_map(), tripoint_rel_ms::south );
                CHECK( u.get_moves() == -200 );
            }
        }
        WHEN( "is prone" ) {
            u.set_movement_mode( move_mode_prone );
            REQUIRE( u.get_moves() == 0 );
            THEN( "apply crawling modifier" ) {
                CHECK( ccb::domains::character::run_cost( u,  100 ) == 803 );
                avatar_action::move( u, get_map(), tripoint_rel_ms::south );
                CHECK( u.get_moves() == -803 );
            }
        }
    }
    GIVEN( "Character has damaged arm and 30 arm encumbrance" ) {
        avatar &u = get_avatar();
        clear_avatar();
        u.wear_item( item( itype_sneakers ) );
        u.wear_item( item( itype_test_briefcase ) );
        u.set_part_hp_cur( body_part_arm_l, 10 );
        u.set_moves( 0 );

        WHEN( "is walking" ) {
            u.set_movement_mode( move_mode_walk );
            REQUIRE( u.get_moves() == 0 );
            THEN( "no crawling modifier" ) {
                CHECK( ccb::domains::character::run_cost( u,  100 ) == 100 );
                avatar_action::move( u, get_map(), tripoint_rel_ms::south );
                CHECK( u.get_moves() == -100 );
            }
        }
        WHEN( "is crouching" ) {
            u.set_movement_mode( move_mode_crouch );
            REQUIRE( u.get_moves() == 0 );
            THEN( "no crawling modifier" ) {
                CHECK( ccb::domains::character::run_cost( u,  100 ) == 200 );
                avatar_action::move( u, get_map(), tripoint_rel_ms::south );
                CHECK( u.get_moves() == -200 );
            }
        }
        WHEN( "is prone" ) {
            u.set_movement_mode( move_mode_prone );
            REQUIRE( u.get_moves() == 0 );
            THEN( "apply crawling modifier" ) {
                CHECK( ccb::domains::character::run_cost( u,  100 ) == 818 );
                avatar_action::move( u, get_map(), tripoint_rel_ms::south );
                CHECK( u.get_moves() == -818 );
            }
        }
    }
    GIVEN( "Character has damaged arm and 37 encumbrance, all limbs" ) {
        avatar &u = get_avatar();
        clear_avatar();
        u.wear_item( item( itype_test_hazmat_suit ) );
        u.set_part_hp_cur( body_part_arm_l, 10 );
        u.set_moves( 0 );

        WHEN( "is walking" ) {
            u.set_movement_mode( move_mode_walk );
            REQUIRE( u.get_moves() == 0 );
            THEN( "no crawling modifier" ) {
                CHECK( ccb::domains::character::run_cost( u,  100 ) == 154 );
                avatar_action::move( u, get_map(), tripoint_rel_ms::south );
                CHECK( u.get_moves() == -154 );
            }
        }
        WHEN( "is crouching" ) {
            u.set_movement_mode( move_mode_crouch );
            REQUIRE( u.get_moves() == 0 );
            THEN( "no crawling modifier" ) {
                CHECK( ccb::domains::character::run_cost( u,  100 ) == 309 );
                avatar_action::move( u, get_map(), tripoint_rel_ms::south );
                CHECK( u.get_moves() == -309 );
            }
        }
        WHEN( "is prone" ) {
            u.set_movement_mode( move_mode_prone );
            REQUIRE( u.get_moves() == 0 );
            THEN( "apply crawling modifier" ) {
                CHECK( ccb::domains::character::run_cost( u,  100 ) == 1246 );
                avatar_action::move( u, get_map(), tripoint_rel_ms::south );
                CHECK( u.get_moves() == -1246 );
            }
        }
    }
    // Broken legs
    GIVEN( "Character has 2 broken legs and is unencumbered" ) {
        avatar &u = get_avatar();
        clear_avatar();
        u.wear_item( item( itype_sneakers ) );
        u.set_part_hp_cur( body_part_leg_l, 0 );
        u.set_part_hp_cur( body_part_leg_r, 0 );
        u.set_moves( 0 );

        // Can't walk or couch w/ broken legs
        WHEN( "is prone" ) {
            u.set_movement_mode( move_mode_prone );
            REQUIRE( u.get_moves() == 0 );
            THEN( "apply crawling modifier" ) {
                CHECK( ccb::domains::character::run_cost( u,  100 ) == 1000 );
                avatar_action::move( u, get_map(), tripoint_rel_ms::south );
                CHECK( u.get_moves() == -1000 );
            }
        }
    }
    GIVEN( "Character has 2 broken legs arm and 30 arm encumbrance" ) {
        avatar &u = get_avatar();
        clear_avatar();
        u.wear_item( item( itype_sneakers ) );
        u.wear_item( item( itype_test_briefcase ) );
        u.set_part_hp_cur( body_part_leg_l, 0 );
        u.set_part_hp_cur( body_part_leg_r, 0 );
        u.set_moves( 0 );

        // Can't walk or couch w/ broken legs
        WHEN( "is prone" ) {
            u.set_movement_mode( move_mode_prone );
            REQUIRE( u.get_moves() == 0 );
            THEN( "apply crawling modifier" ) {
                CHECK( ccb::domains::character::run_cost( u,  100 ) == 1179 );
                avatar_action::move( u, get_map(), tripoint_rel_ms::south );
                CHECK( u.get_moves() == -1179 );
            }
        }
    }
    GIVEN( "Character has 2 broken legs and 37 encumbrance, all limbs" ) {
        avatar &u = get_avatar();
        clear_avatar();
        u.wear_item( item( itype_test_hazmat_suit ) );
        u.set_part_hp_cur( body_part_leg_l, 0 );
        u.set_part_hp_cur( body_part_leg_r, 0 );
        u.set_moves( 0 );

        // Can't walk or couch w/ broken legs
        WHEN( "is prone" ) {
            u.set_movement_mode( move_mode_prone );
            REQUIRE( u.get_moves() == 0 );
            THEN( "apply crawling modifier" ) {
                CHECK( ccb::domains::character::run_cost( u,  100 ) == 1561 );
                avatar_action::move( u, get_map(), tripoint_rel_ms::south );
                CHECK( u.get_moves() == -1561 );
            }
        }
    }
}

TEST_CASE( "automatic_standing_waits_for_leg_support", "[move_cost][prone]" )
{
    namespace moves = ccb::domains::character;
    using ccb::domains::game::apply_desired_move_mode_before_action;
    clear_map_without_vision();
    clear_avatar();
    avatar &u = get_avatar();
    u.set_part_hp_cur( body_part_leg_l, 0 );
    u.set_movement_mode( move_mode_prone );
    moves::set_desired_movement_mode( u, move_mode_walk );
    SECTION( "successive steps only charge for crawling" ) {
        u.wear_item( item( itype_sneakers ) );
        u.set_part_hp_cur( body_part_leg_r, 0 );
        u.set_moves( 3000 );
        for( int step = 0; step < 2; ++step ) {
            const int before = u.get_moves();
            const int crawl = moves::run_cost( u, 100 );
            const tripoint_bub_ms dest = u.pos_bub() + tripoint_rel_ms::south;
            CHECK( apply_desired_move_mode_before_action( *u.world(), false ) == 0 );
            avatar_action::move( u, get_map(), tripoint_rel_ms::south );
            REQUIRE( u.pos_bub() == dest );
            CHECK( u.is_prone() );
            CHECK( u.get_moves() == before - crawl );
        }
    }
    SECTION( "recovery costs one stance change" ) {
        u.set_moves( 500 );
        CHECK( apply_desired_move_mode_before_action( *u.world(), false ) == 0 );
        CHECK( u.get_moves() == 500 );
        CHECK( u.is_prone() );
        CHECK( moves::get_desired_move_mode( u ) == move_mode_walk );
        SECTION( "a healed leg restores support" ) {
            u.set_part_hp_cur( body_part_leg_l, u.get_part_hp_max( body_part_leg_l ) );
        }
        SECTION( "wielded crutches support two injured legs" ) {
            u.set_part_hp_cur( body_part_leg_r, 0 );
            u.set_wielded_item( item( itype_id( "crutches" ) ) );
        }
        const int cost = moves::move_mode_switch_cost( u, move_mode_prone, move_mode_walk );
        REQUIRE( cost > 0 );
        CHECK( apply_desired_move_mode_before_action( *u.world(), true ) == 0 );
        CHECK( u.get_moves() == 500 );
        CHECK( u.is_prone() );
        CHECK( apply_desired_move_mode_before_action( *u.world(), false ) == cost );
        CHECK( u.current_movement_mode() == move_mode_walk );
        CHECK_FALSE( u.is_on_ground() );
        CHECK( apply_desired_move_mode_before_action( *u.world(), false ) == 0 );
        CHECK( u.get_moves() == 500 - cost );
    }
}

TEST_CASE( "supported_melee_does_not_force_an_injured_actor_prone", "[move_cost][prone][melee]" )
{
    clear_map_without_vision();
    clear_avatar();
    avatar &u = get_avatar();
    u.set_part_hp_cur( body_part_leg_l, 0 );
    u.set_movement_mode( move_mode_walk );
    const on_out_of_scope cleanup( [&]() {
        if( u.is_mounted() ) {
            ccb::domains::character::forced_dismount( u );
        }
    } );
    SECTION( "wielded crutches" ) {
        u.set_wielded_item( item( itype_id( "crutches" ) ) );
        REQUIRE_FALSE( u.is_on_ground() );
    }
    SECTION( "mounted rider" ) {
        monster &horse = spawn_test_monster( "mon_horse_police", u.pos_bub() + tripoint_rel_ms::east );
        horse.friendly = -1;
        ccb::domains::character::mount_creature( u, horse );
        REQUIRE( u.is_mounted() );
    }
    monster &zed = spawn_test_monster( "mon_zombie", u.pos_bub() + tripoint_rel_ms::east );
    const int before = u.get_moves();
    CHECK( u.melee_attack( zed, false ) );
    CHECK( u.get_moves() < before );
    CHECK_FALSE( u.is_prone() );
}
