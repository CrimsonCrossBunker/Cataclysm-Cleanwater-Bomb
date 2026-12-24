#include <functional>
#include <string>
#include <vector>

#include "activities/activity_actor_definitions.h"
#include "avatar.h"
#include "domains/character/bodypart.h"
#include "domains/systems/calendar.h"
#include "cata_catch.h"
#include "domains/character/character.h"
#include "domains/systems/coordinates.h"
#include "domains/systems/debug.h"
#include "item.h"
#include "domains/items/item_location.h"
#include "domains/items/itype.h"
#include "legacy_frontends/legacy_world_globals.h"
#include "domains/map/map_helpers.h"
#include "map_helpers_tests.h"
#include "domains/npc/npc.h"
#include "activities/player_activity.h"
#include "player_helpers.h"
#include "domains/map/point.h"
#include "domains/systems/type_id.h"

static const activity_id ACT_FIRSTAID( "ACT_FIRSTAID" );

static const efftype_id effect_bandaged( "bandaged" );

static const flag_id json_flag_FILTHY( "FILTHY" );

static const itype_id itype_bandages( "bandages" );

static const skill_id skill_firstaid( "firstaid" );

static void process_activity_interrupt( Character &guy, const int interrupt_time )
{
    do {
        guy.mod_moves( guy.get_speed() );
        while( guy.get_moves() > 0 && guy.has_activity( ACT_FIRSTAID ) ) {
            guy.mind().activity.do_turn( guy );
            if( guy.mind().activity.moves_total - guy.mind().activity.moves_left >= interrupt_time ) {
                // Assume the player confirms the option to cancel the activity when getting interrupted,
                // as in Character::react_to_felt_pain()
                guy.cancel_activity();
            }
        }
    } while( guy.has_activity( ACT_FIRSTAID ) );
}

TEST_CASE( "avatar_does_healing", "[activity][firstaid][avatar]" )
{
    avatar &dummy = get_avatar();
    clear_avatar();
    clear_map_without_vision();
    const bodypart_id right_arm( "arm_r" );
    npc &dunsel = spawn_npc( point_bub_ms( point::east ), "test_talker" );
    set_time( calendar::turn_zero + 12_hours );
    dunsel.pos_bub() = dummy.pos_bub() + point::east;
    dummy.set_skill_level( skill_firstaid, 10 );
    int moves = 500;
    const int supplied_bandages = GENERATE( 1, 3 );
    item_location bandages = dummy.i_add( item( itype_bandages, calendar::turn, supplied_bandages ) );
    const int start_bandage_count = dummy.charges_of( itype_bandages );
    REQUIRE( dummy.has_item( *bandages ) );
    GIVEN( "avatar has a damaged right arm" ) {
        dummy.apply_damage( nullptr, right_arm, 20 );
        WHEN( "avatar bandages self" ) {
            dummy.assign_activity( firstaid_activity_actor( moves, bandages->tname(), dummy.getID() ) );
            dummy.mind().activity.targets.emplace_back( bandages );
            dummy.mind().activity.str_values.emplace_back( right_arm.id().c_str() );
            process_activity( dummy );
            THEN( "Check that bandage was consumed and arm is bandaged" ) {
                CHECK( start_bandage_count - dummy.charges_of( itype_bandages ) == 1 );
                CHECK( dummy.has_effect( effect_bandaged, right_arm ) );
            }
        }
    }
    GIVEN( "avatar has a damaged right arm" ) {
        dummy.apply_damage( nullptr, right_arm, 20 );
        WHEN( "avatar bandages self and is interrupted before finishing" ) {
            dummy.assign_activity( firstaid_activity_actor( moves, bandages->tname(), dummy.getID() ) );
            dummy.mind().activity.targets.emplace_back( bandages );
            dummy.mind().activity.str_values.emplace_back( right_arm.id().c_str() );
            process_activity_interrupt( dummy, moves / 2 );
            THEN( "Check that bandage was not consumed and arm is not bandaged" ) {
                CHECK( start_bandage_count - dummy.charges_of( itype_bandages ) == 0 );
                CHECK( !dummy.has_effect( effect_bandaged, right_arm ) );
            }
        }
    }
    GIVEN( "npc has a damaged right arm" ) {
        dunsel.apply_damage( nullptr, right_arm, 20 );
        WHEN( "avatar bandages npc" ) {
            dummy.assign_activity( firstaid_activity_actor( moves, bandages->tname(), dunsel.getID() ) );
            dummy.mind().activity.targets.emplace_back( bandages );
            dummy.mind().activity.str_values.emplace_back( right_arm.id().c_str() );
            process_activity( dummy );
            THEN( "Check that bandage was consumed and npc's arm is bandaged" ) {
                CHECK( start_bandage_count - dummy.charges_of( itype_bandages ) == 1 );
                CHECK( dunsel.has_effect( effect_bandaged, right_arm ) );
            }
        }
    }
}

TEST_CASE( "npc_does_healing", "[activity][firstaid][npc]" )
{
    avatar &dummy = get_avatar();
    clear_avatar();
    clear_map_without_vision();
    const bodypart_id right_arm( "arm_r" );
    npc &dunsel = spawn_npc( point_bub_ms( point::east ), "test_talker" );
    set_time( calendar::turn_zero + 12_hours );
    dunsel.pos_bub() = dummy.pos_bub() + point::east;
    dunsel.set_skill_level( skill_firstaid, 10 );
    int moves = 500;
    const int supplied_bandages = GENERATE( 1, 3 );
    item_location bandages = dunsel.i_add( item( itype_bandages, calendar::turn,
                                           supplied_bandages ) );
    const int start_bandage_count = dunsel.charges_of( itype_bandages );
    REQUIRE( dunsel.has_item( *bandages ) );
    GIVEN( "npc has a damaged right arm" ) {
        dunsel.apply_damage( nullptr, right_arm, 20 );
        WHEN( "npc bandages self" ) {
            // See npc::heal_self()
            bandages->type->invoke( &dunsel, *bandages, dunsel.pos_bub(), "heal" );
            process_activity( dunsel );
            THEN( "Check that bandage was consumed and arm is bandaged" ) {
                CHECK( start_bandage_count - dunsel.charges_of( itype_bandages ) == 1 );
                CHECK( dunsel.has_effect( effect_bandaged, right_arm ) );
            }
        }
    }
    GIVEN( "npc has a damaged right arm" ) {
        dunsel.apply_damage( nullptr, right_arm, 20 );
        WHEN( "npc bandages self and is interrupted before finishing" ) {
            // See npc::heal_self()
            bandages->type->invoke( &dunsel, *bandages, dunsel.pos_bub(), "heal" );
            process_activity_interrupt( dunsel, moves / 2 );
            THEN( "Check that bandage was not consumed and arm is not bandaged" ) {
                CHECK( start_bandage_count - dunsel.charges_of( itype_bandages ) == 0 );
                CHECK( !dunsel.has_effect( effect_bandaged, right_arm ) );
            }
        }
    }
    GIVEN( "avatar has a damaged right arm" ) {
        dummy.apply_damage( nullptr, right_arm, 20 );
        WHEN( "npc bandages avatar" ) {
            // See npc::heal_player
            bandages->type->invoke( &dunsel, *bandages, dummy.pos_bub(), "heal" );
            process_activity( dunsel );
            THEN( "Check that bandage was consumed and avatar's arm is bandaged" ) {
                CHECK( start_bandage_count - dunsel.charges_of( itype_bandages ) == 1 );
                CHECK( dummy.has_effect( effect_bandaged, right_arm ) );
            }
        }
    }
}

TEST_CASE( "npc_firstaid_progresses_and_skips_filthy_items", "[activity][firstaid][npc]" )
{
    avatar &dummy = get_avatar();
    clear_avatar();
    clear_map_without_vision();
    const bodypart_id right_arm( "arm_r" );
    npc &dunsel = spawn_npc( dummy.pos_bub().xy() + point::east, "test_talker" );
    clear_character( dunsel, true );
    set_time( calendar::turn_zero + 12_hours );
    dunsel.set_skill_level( skill_firstaid, 10 );
    dunsel.set_mission( NPC_MISSION_SHELTER );
    dunsel.set_attitude( NPCATT_NULL );
    dunsel.apply_damage( nullptr, right_arm, 40 );

    item filthy_bandage( itype_bandages, calendar::turn, 1 );
    filthy_bandage.set_flag( json_flag_FILTHY );
    dunsel.i_add( filthy_bandage );
    const healing_options needed = dunsel.patient_assessment( dunsel );
    REQUIRE( needed.bandage );
    CHECK_FALSE( dunsel.has_healing_options( needed ).any_true() );
    CHECK( dunsel.get_healing_item( needed ).is_null() );

    item_location bandages = dunsel.i_add( item( itype_bandages, calendar::turn, 1 ) );
    REQUIRE( dunsel.has_healing_options( needed ).bandage );
    const std::string diagnostic = capture_debugmsg_during( [&]() {
        bandages->type->invoke( &dunsel, *bandages, dunsel.pos_bub(), "heal" );
        REQUIRE( dunsel.Character::has_activity( ACT_FIRSTAID ) );
        dunsel.set_moves( dunsel.get_speed() );
        const int moves_before_heal = dunsel.get_moves();
        dunsel.heal_self();
        CHECK( dunsel.get_moves() < moves_before_heal );
        for( int step = 0; step < 120 && dunsel.Character::has_activity( ACT_FIRSTAID ); ++step ) {
            dunsel.set_moves( dunsel.get_speed() );
            const int moves_before_move = dunsel.get_moves();
            dunsel.move();
            CHECK( dunsel.get_moves() < moves_before_move );
        }
    } );
    CHECK( diagnostic.empty() );
    CHECK_FALSE( dunsel.Character::has_activity( ACT_FIRSTAID ) );
    CHECK( dunsel.has_effect( effect_bandaged, right_arm ) );
    CHECK( dunsel.mission == NPC_MISSION_SHELTER );
    CHECK( dunsel.get_attitude() == NPCATT_NULL );
}
